#include "online/transport.hpp"
#include "online/invite_crypto.hpp"
#include "online/direct_invite.hpp"
#include <rtc/rtc.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <functional>

namespace racer::online {
using Json=nlohmann::json;
void validate_ice_servers(std::span<const std::string> servers) {
    if(servers.size()>3) throw std::invalid_argument("Use at most one STUN and two TURN UDP servers.");
    unsigned stun=0,turn=0;
    for(const auto&url:servers) {
        if(url.empty() || url.size()>2048) throw std::invalid_argument("Invalid ICE server URL.");
        std::optional<rtc::IceServer> server;
        try {server.emplace(url);}catch(...) {throw std::invalid_argument("Invalid ICE server URL.");}
        if(!server->port) throw std::invalid_argument("Invalid ICE server port.");
        if(server->type==rtc::IceServer::Type::Stun) ++stun;
        else {
            ++turn;
            if(server->relayType!=rtc::IceServer::RelayType::TurnUdp)
                throw std::invalid_argument("This build requires a TURN UDP URL.");
        }
    }
    if(stun>1 || turn>2) throw std::invalid_argument("Use at most one STUN and two TURN UDP servers.");
}
struct Transport::State:std::enable_shared_from_this<State> {
    struct Peer {
        std::string id;
        unsigned slot=0;
        bool active=true;
        std::shared_ptr<rtc::PeerConnection> connection;
        std::shared_ptr<rtc::DataChannel> reliable,realtime;
        std::vector<rtc::Candidate> local_candidates;
        std::string paired_host_endpoint;
    };
    mutable std::recursive_mutex mutex;
    ConnectionOptions options;
    std::vector<std::string> directory_ice_servers;
    Snapshot status;
    std::string id,owner;
    std::shared_ptr<rtc::WebSocket> directory;
    std::map<std::string,std::shared_ptr<Peer>> peers;
    std::vector<std::shared_ptr<Peer>> pending_close;
    std::vector<std::function<void()>> pending_operations;
    std::mutex operations_mutex;
    std::deque<Packet> reliable_packets;
    std::map<std::pair<unsigned,uint32_t>,Packet> realtime_packets;
    std::vector<Room> listed_rooms;
    bool alive=true;
    uint64_t directory_epoch=0;
    std::unique_ptr<InviteKey> ephemeral;
    std::unique_ptr<InviteCipher> cipher;
    bool secure_ready=false;
    std::string client_nonce;
    std::string mapped_address;
    uint16_t mapped_port=0;

    void request(Json message) {
        if(directory && directory->isOpen() && (options.host_key.empty() || secure_ready)) {
            auto text=message.dump();
            if(cipher) {auto bytes=cipher->seal(text);directory->send(reinterpret_cast<const std::byte*>(bytes.data()),bytes.size());}
            else directory->send(text);
        }
        else status.error="The lobby directory is disconnected.";
    }
    void hello() {
        Json message{{"op","hello"},{"protocol",protocol},{"name",options.name},{"content",options.content}};
        if(!status.resume_token.empty())message["resume"]=status.resume_token;request(std::move(message));
    }
    void incoming(rtc::message_variant data,uint64_t epoch) {
        std::lock_guard lock(mutex);if(!alive || epoch!=directory_epoch)return;
        try {
            std::string bytes;
            if(options.discover_host && options.host_key.empty()) {
                if(!ephemeral || !std::holds_alternative<std::string>(data))throw std::runtime_error("Invalid host identity");
                const auto &text=std::get<std::string>(data);if(text.size()>512)throw std::runtime_error("Invalid host identity");
                auto identity=Json::parse(text);
                auto host=identity.at("host").get<std::string>();decode_hex(host,32);
                if(identity.at("secure")!=1 || identity.at("nonce")!=client_nonce)throw std::runtime_error("Invalid host identity");
                options.host_key=host;options.capability=std::string(64,'0');
                auto key=ephemeral->public_key();
                directory->send(Json{{"secure",1},{"address",true},{"key",key},{"nonce",client_nonce},
                    {"proof",invite_proof(options.capability,host,key,client_nonce)}}.dump());return;
            }
            if(!options.host_key.empty()) {
                if(!cipher && ephemeral && std::holds_alternative<std::string>(data)) {
                    const auto&text=std::get<std::string>(data);if(text.size()>512)throw std::runtime_error("Invalid host challenge");
                    auto challenge=Json::parse(text);auto combined=connection_nonce(client_nonce,challenge.at("nonce").get<std::string>());
                    auto public_key=ephemeral->public_key();
                    if(challenge.at("secure")!=1 || !same_secret(challenge.at("proof").get<std::string>(),invite_proof(options.capability,options.host_key,public_key,combined)))throw std::runtime_error("Invalid host challenge");
                    cipher=std::make_unique<InviteCipher>(*ephemeral,options.host_key,options.host_key,public_key,combined,options.capability,false);return;
                }
                if(!cipher || !std::holds_alternative<rtc::binary>(data))throw std::runtime_error("Unencrypted host response");
                auto&wire=std::get<rtc::binary>(data);bytes=cipher->open({reinterpret_cast<const uint8_t*>(wire.data()),wire.size()});
                if(!secure_ready) {
                    auto response=Json::parse(bytes);if(response.at("op")!="secure-ready")throw std::runtime_error("Invalid host handshake");
                    secure_ready=true;hello();return;
                }
            }else {if(!std::holds_alternative<std::string>(data))return;bytes=std::get<std::string>(data);}
            message(bytes,epoch);
        }catch(...) {status.connecting=false;status.directory_connected=false;status.error="Host authentication failed. Ask the host for a fresh invite.";}
    }
    void mapped_candidate(const std::shared_ptr<Peer>&peer,const rtc::Candidate&candidate) {
        if(mapped_address.empty() || !mapped_port || candidate.type()!=rtc::Candidate::Type::Host || candidate.transportType()!=rtc::Candidate::TransportType::Udp)return;
        auto mapped=candidate;mapped.changeAddress(mapped_address,mapped_port);
        request({{"op","signal"},{"to",peer->id},{"kind","candidate"},{"body",std::string(mapped)},{"mid",mapped.mid()}});
    }
    bool peer_failure=false;
    void mark(const std::shared_ptr<Peer>&peer,bool connected) {
        for(auto&member:status.members) if(member.id==peer->id) member.connected=connected;
        if(connected && peer_failure && std::all_of(status.members.begin(),status.members.end(),
            [&](auto&m){return m.connected || (!status.host && m.slot!=0);})) {
            status.error.clear();peer_failure=false;
        }
    }
    void fail_peer(const std::shared_ptr<Peer>&peer,const char*reason) {
        mark(peer,false);status.error=reason;peer_failure=true;
    }
    void negotiate(const std::shared_ptr<Peer>&peer,std::function<void(const std::shared_ptr<rtc::PeerConnection>&)> operation) {
        auto weak=weak_from_this();
        pending_operations.emplace_back([weak,peer,operation=std::move(operation)] {
            auto self=weak.lock();if(!self)return;std::shared_ptr<rtc::PeerConnection> connection;
            {std::lock_guard lock(self->mutex);if(!self->alive || !peer->active)return;connection=peer->connection;}
            try{operation(connection);}
            catch(const std::exception&){std::lock_guard lock(self->mutex);if(self->alive && peer->active)self->fail_peer(peer,"A peer could not establish its connection. Rejoin using a current invite.");}
        });
    }
    void arm_channel(const std::shared_ptr<Peer>&peer,const std::shared_ptr<rtc::DataChannel>&channel,Delivery delivery) {
        auto weak=weak_from_this();auto weak_peer=std::weak_ptr(peer);
        auto opened=[weak,weak_peer] {
            if(auto self=weak.lock()) if(auto p=weak_peer.lock()) {
                std::lock_guard lock(self->mutex);if(!self->alive || !p->active) return;
                self->mark(p,p->reliable && p->realtime && p->reliable->isOpen() && p->realtime->isOpen());
            }
        };
        channel->onOpen(opened);
        channel->onClosed([weak,weak_peer] {
            if(auto self=weak.lock()) if(auto p=weak_peer.lock()) {
                std::lock_guard lock(self->mutex);if(self->alive && p->active) self->fail_peer(p,"A peer disconnected. Waiting for reconnection.");
            }
        });
        channel->onError([weak,weak_peer](std::string) {
            if(auto self=weak.lock()) if(auto p=weak_peer.lock()) {
                std::lock_guard lock(self->mutex);if(self->alive && p->active) self->fail_peer(p,"The peer connection failed.");
            }
        });
        channel->onMessage([weak,weak_peer,delivery](rtc::message_variant data) {
            if(auto self=weak.lock()) if(auto p=weak_peer.lock()) {
                std::lock_guard lock(self->mutex);
                if(!self->alive || !p->active || !std::holds_alternative<rtc::binary>(data)) return;
                auto&bytes=std::get<rtc::binary>(data);
                if(bytes.empty() || bytes.size()>max_packet) {self->fail_peer(p,"A peer sent an invalid packet.");p->active=false;return;}
                Packet packet;packet.sender=p->slot;packet.delivery=delivery;packet.bytes.resize(bytes.size());
                std::copy(reinterpret_cast<const uint8_t*>(bytes.data()),reinterpret_cast<const uint8_t*>(bytes.data())+bytes.size(),packet.bytes.begin());
                if(delivery==Delivery::Realtime) {
                    const uint32_t type=packet.bytes.size()>=12 ? uint32_t(packet.bytes[8])<<24|uint32_t(packet.bytes[9])<<16|
                        uint32_t(packet.bytes[10])<<8|packet.bytes[11] : 0;
                    auto queued=self->realtime_packets.find({p->slot,type});
                    const auto sequence=[](const std::vector<uint8_t>&b) {
                        return b.size()>=20 ? uint32_t(b[16])<<24|uint32_t(b[17])<<16|uint32_t(b[18])<<8|b[19] : 0u;
                    };
                    if(queued!=self->realtime_packets.end()) {
                        if(int32_t(sequence(packet.bytes)-sequence(queued->second.bytes))>0) queued->second=std::move(packet);
                    }
                    else if(self->realtime_packets.size()<1024)
                        self->realtime_packets.emplace(std::pair{p->slot,type},std::move(packet));
                }
                else if(self->reliable_packets.size()<512) self->reliable_packets.push_back(std::move(packet));
                else {self->fail_peer(p,"The peer sent too many pending control messages.");p->active=false;}
            }
        });
        if(channel->isOpen()) opened();
    }
    void channel(const std::shared_ptr<Peer>&peer,std::shared_ptr<rtc::DataChannel> channel) {
        auto label=channel->label();
        if((label!="racer.control.v1" && label!="racer.state.v1") ||
           (label=="racer.control.v1"?bool(peer->reliable):bool(peer->realtime))) {
            pending_operations.emplace_back([channel]{channel->close();});return;
        }
        const auto delivery=label=="racer.control.v1"?Delivery::Reliable:Delivery::Realtime;
        if(delivery==Delivery::Reliable) peer->reliable=channel;else peer->realtime=channel;
        auto weak=weak_from_this();auto weak_peer=std::weak_ptr(peer);
        pending_operations.emplace_back([weak,weak_peer,channel,delivery] {
            if(auto self=weak.lock()) if(auto p=weak_peer.lock()) {
                {std::lock_guard lock(self->mutex);if(!self->alive || !p->active)return;}
                self->arm_channel(p,channel,delivery);
            }
        });
    }
    std::shared_ptr<Peer> make_peer(const Member&member,bool offer) {
        rtc::Configuration config;config.maxMessageSize=max_packet;config.disableAutoNegotiation=true;
        if(options.ice_port) {config.enableIceUdpMux=true;config.portRangeBegin=config.portRangeEnd=options.ice_port;}
        const auto&servers=options.ice_servers.empty()?directory_ice_servers:options.ice_servers;
        for(auto&server:servers) config.iceServers.emplace_back(server);
        auto peer=std::make_shared<Peer>();peer->id=member.id;peer->slot=member.slot;
        peer->connection=std::make_shared<rtc::PeerConnection>(config);peers[member.id]=peer;
        auto weak=weak_from_this();auto weak_peer=std::weak_ptr(peer);
        peer->connection->onLocalDescription([weak,weak_peer](rtc::Description description) {
            if(auto self=weak.lock()) if(auto p=weak_peer.lock()) {
                std::lock_guard lock(self->mutex);if(self->alive && p->active)
                    self->request({{"op","signal"},{"to",p->id},{"kind",description.typeString()},
                        {"body",std::string(description)},{"mid",""}});
            }
        });
        peer->connection->onLocalCandidate([weak,weak_peer](rtc::Candidate candidate) {
            if(auto self=weak.lock()) if(auto p=weak_peer.lock()) {
                std::lock_guard lock(self->mutex);if(self->alive && p->active) {
                    self->request({{"op","signal"},{"to",p->id},{"kind","candidate"},
                        {"body",std::string(candidate)},{"mid",candidate.mid()}});
                    p->local_candidates.push_back(candidate);self->mapped_candidate(p,candidate);
                }
            }
        });
        peer->connection->onStateChange([weak,weak_peer](rtc::PeerConnection::State current) {
            if(auto self=weak.lock()) if(auto p=weak_peer.lock()) {
                std::lock_guard lock(self->mutex);if(!self->alive || !p->active) return;
                if(current==rtc::PeerConnection::State::Disconnected || current==rtc::PeerConnection::State::Failed ||
                   current==rtc::PeerConnection::State::Closed) self->fail_peer(p,"A peer disconnected. Waiting for reconnection.");
            }
        });
        peer->connection->onDataChannel([weak,weak_peer](auto incoming) {
            if(auto self=weak.lock()) if(auto p=weak_peer.lock()) {
                {std::lock_guard lock(self->mutex);if(self->alive && p->active) self->channel(p,incoming);}
                self->close_retired();
            }
        });
        if(offer) {
            rtc::DataChannelInit reliable;reliable.protocol="racer/1";
            channel(peer,peer->connection->createDataChannel("racer.control.v1",reliable));
            rtc::DataChannelInit realtime;realtime.protocol="racer/1";realtime.reliability.unordered=true;
            realtime.reliability.maxPacketLifeTime=std::chrono::milliseconds(100);
            channel(peer,peer->connection->createDataChannel("racer.state.v1",realtime));
            negotiate(peer,[](const auto&connection){connection->setLocalDescription();});
        }
        return peer;
    }
    void retire(const std::string&key) {
        auto found=peers.find(key);if(found==peers.end()) return;
        auto p=found->second;p->active=false;mark(p,false);peers.erase(found);
        std::erase_if(reliable_packets,[slot=p->slot](const Packet&packet){return packet.sender==slot;});
        std::erase_if(realtime_packets,[slot=p->slot](const auto&entry){return entry.first.first==slot;});
        pending_close.push_back(p);
    }
    void close_retired() {
        std::unique_lock processing(operations_mutex,std::try_to_lock);if(!processing.owns_lock())return;
        for(;;) {
            std::vector<std::shared_ptr<Peer>> closing;std::vector<std::function<void()>> operations;
            {std::lock_guard lock(mutex);closing.swap(pending_close);operations.swap(pending_operations);
                if(closing.empty() && operations.empty()){processing.unlock();return;}}
            for(auto&p:closing)p->connection->close();
            for(auto&operation:operations)operation();
        }
    }
    void leave_room(const std::string&reason) {
        std::vector<std::string> ids;for(auto&[key,p]:peers) ids.push_back(key);for(auto&key:ids) retire(key);
        status.members.clear();status.in_room=status.host=status.started=false;status.code.clear();status.room_name.clear();
        status.listed=true;status.spectators=false;
        status.error=reason;reliable_packets.clear();realtime_packets.clear();
    }
    void message(const std::string&bytes,uint64_t epoch) {
        std::lock_guard lock(mutex);if(!alive || epoch!=directory_epoch || bytes.size()>65536) return;
        auto j=Json::parse(bytes,nullptr,false);if(j.is_discarded() || !j.is_object()) return;
        try {
            auto op=j.at("op").get<std::string>();
            if(op=="error") {
                status.error=j.at("message").get<std::string>();
                return;
            }
            if(op=="welcome") {
                directory_ice_servers.clear();
                id=j.at("id");status.resume_token=j.at("token");status.directory_connected=true;status.connecting=false;status.error.clear();
                request({{"op","list"}});return;
            }
            if(op=="list") {
                auto offset=j.at("offset").get<unsigned>();bool complete=j.at("complete").get<bool>();
                if(!offset) listed_rooms.clear();
                if(offset!=listed_rooms.size() || !j.at("rooms").is_array() || j.at("rooms").size()>32 ||
                   offset+j.at("rooms").size()>256 || (!complete && j.at("rooms").size()!=32))
                    throw std::invalid_argument("Invalid room-list page");
                for(auto&r:j.at("rooms")) {
                    Room room{r.at("code"),r.at("name"),r.at("content"),r.at("racers"),r.at("spectators"),r.at("started")};
                    if(room.code.size()!=5 || room.name.size()>48 || room.content.size()>128 || room.racers>max_racers)
                        throw std::invalid_argument("Invalid listed room");
                    listed_rooms.push_back(std::move(room));
                }
                if(complete) status.rooms=std::move(listed_rooms);
                return;
            }
            if(op=="left") {
                leave_room(j.at("reason").get<std::string>());return;
            }
            if(op=="room") {
                if(j.at("members").size()>max_racers+max_spectators) return;
                std::vector<Member> members;bool found_self=false;bool slots[max_racers+max_spectators]{};
                for(auto&m:j.at("members")) {
                    Member member{m.at("id"),m.at("name"),m.at("slot"),m.at("spectator"),false};
                    if(member.slot>=max_racers+max_spectators || slots[member.slot] || member.spectator!=(member.slot>=max_racers)) return;
                    slots[member.slot]=true;
                    if(member.id==id) {found_self=true;status.slot=member.slot;member.connected=true;}
                    else if(peers.contains(member.id)) {
                        auto&p=peers.at(member.id);member.connected=p->active && p->reliable && p->realtime && p->reliable->isOpen() && p->realtime->isOpen();
                    }
                    members.push_back(std::move(member));
                }
                if(!found_self) return;
                owner=j.at("owner");status.code=j.at("code");status.host=id==owner;status.in_room=true;
                status.room_name=j.at("name");status.listed=j.at("listed");status.spectators=j.at("spectators");
                status.started=j.at("started");status.members=std::move(members);status.error.clear();
                std::vector<std::string> removed;
                for(auto&[key,p]:peers) if(std::none_of(status.members.begin(),status.members.end(),[&](auto&m){return m.id==key;})) removed.push_back(key);
                for(auto&key:removed) retire(key);
                if(status.host) for(auto&m:status.members) if(m.id!=id && !peers.contains(m.id)) make_peer(m,true);
                return;
            }
            if(op=="signal" && status.in_room) {
                auto from=j.at("from").get<std::string>();
                auto member=std::find_if(status.members.begin(),status.members.end(),[&](auto&m){return m.id==from;});
                if(member==status.members.end() || (!status.host && from!=owner)) return;
                auto kind=j.at("kind").get<std::string>();
                if(kind=="restart") {
                    if(status.host) {retire(from);make_peer(*member,true);}return;
                }
                if(kind=="offer" && peers.contains(from)) retire(from);
                auto peer=peers.contains(from)?peers.at(from):make_peer(*member,false);if(!peer) return;
                if(kind=="offer" || kind=="answer") {
                    auto body=j.at("body").get<std::string>();
                    negotiate(peer,[body=std::move(body),kind](const auto&connection){
                        connection->setRemoteDescription(rtc::Description(body,kind));
                        if(kind=="offer")connection->setLocalDescription();
                    });
                }
                else if(kind=="candidate") {
                    auto body=j.at("body").get<std::string>(),mid=j.at("mid").get<std::string>();
                    rtc::Candidate candidate(body,mid);
                    std::optional<rtc::Candidate> forwarded;
                    if(!status.host && from==owner && !options.host_key.empty() &&
                       options.directory.starts_with("ws://") && peer->paired_host_endpoint!=options.directory &&
                       candidate.type()==rtc::Candidate::Type::Host &&
                       candidate.transportType()==rtc::Candidate::TransportType::Udp && candidate.resolve() &&
                       candidate.family()==rtc::Candidate::Family::Ipv4 && !public_address(*candidate.address())) {
                        auto endpoint=parse_host_address(options.directory.substr(5));
                        if(endpoint.address.find(':')==std::string::npos && public_address(endpoint.address) && endpoint.port<65535) {
                            forwarded=candidate;forwarded->changeAddress(endpoint.address,uint16_t(endpoint.port+1));
                            peer->paired_host_endpoint=options.directory;
                        }
                    }
                    negotiate(peer,[candidate=std::move(candidate),forwarded=std::move(forwarded)](const auto&connection){
                        connection->addRemoteCandidate(candidate);
                        if(forwarded)connection->addRemoteCandidate(*forwarded);
                    });
                }
            }
        } catch(const std::exception&) {status.error="The directory sent an invalid response.";}
    }
    void open_directory() {
        std::unique_lock lock(mutex);if(!alive) return;
        ++directory_epoch;auto epoch=directory_epoch;status.directory_connected=false;status.connecting=true;status.error.clear();listed_rooms.clear();
        ephemeral.reset();cipher.reset();secure_ready=false;
        auto previous=std::move(directory);
        lock.unlock();if(previous) {previous->resetCallbacks();previous->close();}lock.lock();
        if(!alive || epoch!=directory_epoch) return;
        rtc::WebSocket::Configuration config;config.connectionTimeout=std::chrono::seconds(10);
        config.pingInterval=std::chrono::seconds(10);config.maxOutstandingPings=3;config.maxMessageSize=65561;
        directory=std::make_shared<rtc::WebSocket>(config);auto weak=weak_from_this();
        directory->onOpen([weak,epoch] {
            if(auto self=weak.lock()) {
                std::lock_guard lock(self->mutex);if(!self->alive || epoch!=self->directory_epoch) return;
                if(self->options.discover_host && self->options.host_key.empty()) {
                    self->ephemeral=std::make_unique<InviteKey>();self->client_nonce=random_secret();
                    self->directory->send(Json{{"identify",1},{"nonce",self->client_nonce}}.dump());
                }else if(!self->options.host_key.empty()) {
                    self->ephemeral=std::make_unique<InviteKey>();auto key=self->ephemeral->public_key(),nonce=random_secret();self->client_nonce=nonce;
                    self->directory->send(Json{{"secure",1},{"address",self->options.discover_host},{"key",key},{"nonce",nonce},{"proof",invite_proof(self->options.capability,self->options.host_key,key,nonce)}}.dump());
                }else self->hello();
            }
        });
        directory->onMessage([weak,epoch](rtc::message_variant data) {
            if(auto self=weak.lock()) {
                self->incoming(std::move(data),epoch);self->close_retired();
            }
        });
        directory->onClosed([weak,epoch] {
            if(auto self=weak.lock()) {
                std::lock_guard lock(self->mutex);if(self->alive && epoch==self->directory_epoch) {
                    self->status.directory_connected=false;self->status.connecting=false;
                    if(self->status.in_room || self->status.error.empty()) self->status.error="Host connection interrupted.";
                }
            }
        });
        directory->onError([weak,epoch](std::string) {
            if(auto self=weak.lock()) {
                std::lock_guard lock(self->mutex);if(self->alive && epoch==self->directory_epoch) {
                    self->status.connecting=false;self->status.error="Cannot reach the host. Check that the game is still open and the invite is current.";
                }
            }
        });
        directory->open(options.directory);
    }
};

Transport::Transport():state(std::make_shared<State>()) {}
Transport::~Transport() {close();}
void Transport::connect(const ConnectionOptions&options) {
    initialize_network_crypto();
    if(options.name.empty()) throw std::invalid_argument("Enter a player name.");
    if(options.name.size()>48) throw std::invalid_argument("Player name is too long. Use fewer characters.");
    if(std::any_of(options.name.begin(),options.name.end(),[](unsigned char c){return c<32 || c==127 || c=='~';}))
        throw std::invalid_argument("Player names cannot contain control characters or ~.");
    if(!options.resume_token.empty() && (options.resume_token.size()!=32 || options.resume_token.find_first_not_of("0123456789abcdef")!=std::string::npos))
        throw std::invalid_argument("Saved online identity is invalid.");
    if(options.content.empty() || options.content.size()>128 ||
       options.directory.empty() || options.directory.size()>2048) throw std::invalid_argument("Invalid online connection settings");
    if(!options.host_key.empty()){decode_hex(options.host_key,32);decode_hex(options.capability,32);}
    validate_ice_servers(options.ice_servers);
    close();auto next=std::make_shared<State>();next->options=options;next->status.resume_token=options.resume_token;state.store(next);next->open_directory();
}
void Transport::reconnect_directory() {state.load()->open_directory();}
void Transport::reconnect_directory_to(std::string endpoint) {
    auto state=this->state.load();{std::lock_guard lock(state->mutex);state->options.directory=std::move(endpoint);}state->open_directory();
}
void Transport::reconnect_peer(unsigned slot) {
    auto state=this->state.load();
    {
        std::lock_guard lock(state->mutex);
        auto member=std::find_if(state->status.members.begin(),state->status.members.end(),[&](auto&m){return m.slot==slot;});
        if(member==state->status.members.end() || member->id==state->id) return;
        if(state->status.host) {state->retire(member->id);state->make_peer(*member,true);}
        else if(member->id==state->owner) {
            state->retire(member->id);
            state->request({{"op","signal"},{"to",state->owner},{"kind","restart"},{"body",""},{"mid",""}});
        }
    }
    state->close_retired();
}
void Transport::create(const RoomOptions&options) {
    auto state=this->state.load();
    std::lock_guard lock(state->mutex);state->status.error.clear();
    state->request({{"op","create"},{"name",options.name},{"listed",options.listed},{"spectators",options.spectators}});
}
void Transport::join(std::string code,bool spectator) {
    auto state=this->state.load();
    std::lock_guard lock(state->mutex);state->status.error.clear();
    std::transform(code.begin(),code.end(),code.begin(),[](unsigned char c){return char(std::toupper(c));});
    if(code.size()!=5 || !std::all_of(code.begin(),code.end(),[](char c){return c>='A' && c<='Z';})) {
        state->status.error="Enter the room's five-letter code.";return;
    }
    state->request({{"op","join"},{"code",code},{"spectator",spectator}});
}
void Transport::join_host(bool spectator) {
    auto state=this->state.load();std::lock_guard lock(state->mutex);
    if(state->options.host_key.empty())throw std::logic_error("A direct invite is required.");
    state->status.error.clear();state->request({{"op","join"},{"code",""},{"spectator",spectator}});
}
void Transport::set_mapped_endpoint(std::string address,uint16_t port) {
    auto state=this->state.load();std::lock_guard lock(state->mutex);
    if(state->mapped_address==address && state->mapped_port==port)return;
    state->mapped_address=std::move(address);state->mapped_port=port;
    for(auto&[id,p]:state->peers)if(p->active)for(auto&candidate:p->local_candidates)state->mapped_candidate(p,candidate);
}
void Transport::list() {auto state=this->state.load();std::lock_guard lock(state->mutex);state->request({{"op","list"}});}
void Transport::set_started(bool value) {auto current=snapshot();set_started(value,current.members);}
void Transport::set_started(bool value,std::span<const Member> expected) {
    auto state=this->state.load();std::lock_guard lock(state->mutex);
    Json request={{"op","started"},{"value",value}};
    if(value) {
        request["racers"]=Json::array();
        for(const auto&member:expected)if(!member.spectator)request["racers"].push_back({{"slot",member.slot},{"id",member.id}});
    }
    state->request(request);
}
void Transport::allow_spectators(bool value) {auto state=this->state.load();std::lock_guard lock(state->mutex);state->request({{"op","spectators"},{"value",value}});}
void Transport::leave() {
    auto state=this->state.load();
    {
        std::lock_guard lock(state->mutex);
        if(!state->status.in_room) return;
        if(state->directory && state->directory->isOpen()) state->request({{"op","leave"}});
        state->leave_room("Left the room.");
    }
    state->close_retired();
}
Snapshot Transport::snapshot() const {auto state=this->state.load();std::lock_guard lock(state->mutex);return state->status;}
bool Transport::send(int destination,Delivery delivery,std::span<const uint8_t>bytes) {
    auto state=this->state.load();
    std::vector<std::pair<std::shared_ptr<State::Peer>,std::shared_ptr<rtc::DataChannel>>> targets;
    {
        std::lock_guard lock(state->mutex);
        if(!state->alive || !state->status.in_room || bytes.empty() || bytes.size()>max_packet ||
           (destination<0 && !state->status.host) || (!state->status.host && destination!=0)) return false;
        for(auto&[id,p]:state->peers) if(p->active && (destination<0 || destination==int(p->slot)))
            targets.emplace_back(p,delivery==Delivery::Reliable?p->reliable:p->realtime);
    }
    bool sent=false,okay=true;
    for(auto&[p,channel]:targets) {
        const size_t backlog=delivery==Delivery::Reliable?262144:size_t(2)*max_packet;
        try {
            if(!channel || !channel->isOpen() || channel->bufferedAmount()>backlog) {okay=false;continue;}
            if(channel->send(reinterpret_cast<const std::byte*>(bytes.data()),bytes.size())) sent=true;else okay=false;
        }
        catch(const std::exception&) {
            std::lock_guard lock(state->mutex);
            if(state->alive && p->active) state->fail_peer(p,"The peer connection could not send a packet.");
            okay=false;
        }
    }
    return sent && okay;
}
bool Transport::receive(Packet&packet) {
    auto state=this->state.load();
    std::lock_guard lock(state->mutex);
    if(!state->reliable_packets.empty()) {packet=std::move(state->reliable_packets.front());state->reliable_packets.pop_front();return true;}
    if(!state->realtime_packets.empty()) {auto it=state->realtime_packets.begin();packet=std::move(it->second);state->realtime_packets.erase(it);return true;}
    return false;
}
void Transport::close() {
    auto state=this->state.load();
    std::map<std::string,std::shared_ptr<State::Peer>> peers;
    std::vector<std::shared_ptr<State::Peer>> retired;
    std::vector<std::function<void()>> operations;
    std::shared_ptr<rtc::WebSocket> directory;
    {
        std::lock_guard lock(state->mutex);state->alive=false;
        state->status.directory_connected=state->status.in_room=state->status.host=state->status.started=false;
        state->status.connecting=false;
        state->status.error.clear();
        state->status.code.clear();state->status.room_name.clear();state->status.members.clear();state->status.rooms.clear();
        directory=std::move(state->directory);peers.swap(state->peers);retired.swap(state->pending_close);
        operations.swap(state->pending_operations);
    }
    if(directory) {directory->resetCallbacks();directory->close();}
    operations.clear();
    for(auto&[id,p]:peers) retired.push_back(p);
    for(auto&p:retired) {
        if(p->reliable) p->reliable->resetCallbacks();if(p->realtime) p->realtime->resetCallbacks();
        p->connection->resetCallbacks();p->connection->close();
    }
}
}
