#include "online/directory.hpp"
#include "online/transport.hpp"
#include <rtc/rtc.hpp>
#include <nlohmann/json.hpp>
#include <psa/crypto.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <map>
#include <mutex>
#include <stdexcept>

namespace racer::online {
namespace {
using Json=nlohmann::json;
using Clock=std::chrono::steady_clock;
std::string random_text(unsigned count,bool letters=false) {
    std::string result;
    while(result.size()<count) {
        uint8_t value;
        if(psa_generate_random(&value,1)!=PSA_SUCCESS) throw std::runtime_error("Network identity generation failed");
        if(letters) {if(value<234) result+=char('A'+value%26);}
        else {result+="0123456789abcdef"[value>>4];result+="0123456789abcdef"[value&15];}
    }
    result.resize(count);return result;
}
std::string identity_for_token(const std::string&token) {
    uint8_t digest[32];size_t size=0;
    if(psa_hash_compute(PSA_ALG_SHA_256,reinterpret_cast<const uint8_t*>(token.data()),token.size(),digest,sizeof(digest),&size)!=PSA_SUCCESS || size!=32)
        throw std::runtime_error("Network identity hashing failed");
    std::string result;for(unsigned i=0;i<8;++i) {result+="0123456789abcdef"[digest[i]>>4];result+="0123456789abcdef"[digest[i]&15];}return result;
}
bool text(const Json&j,const char*key,unsigned limit,bool empty=false) {
    return j.contains(key) && j[key].is_string() && j[key].get_ref<const std::string&>().size()<=limit &&
        (empty || !j[key].get_ref<const std::string&>().empty());
}
bool boolean(const Json&j,const char*key) {return j.contains(key) && j[key].is_boolean();}
bool display_text(const Json&j,const char*key,unsigned limit) {
    if(!text(j,key,limit)) return false;
    const auto&value=j[key].get_ref<const std::string&>();
    return std::all_of(value.begin(),value.end(),[](unsigned char c){return c>=32 && c!=127;});
}
}

struct Directory::State:std::enable_shared_from_this<State> {
    struct Client {
        std::shared_ptr<rtc::WebSocket> socket;
        std::string token;
        double budget=64;
        Clock::time_point last=Clock::now();
        std::unique_ptr<InviteCipher> cipher;
    };
    struct Session {
        std::string id,name,content,room,connection;
        unsigned slot=0;
        bool spectator=false;
        Clock::time_point seen=Clock::now();
    };
    struct Hosted {
        std::string code,name,owner,content;
        bool listed=true,spectators=false,started=false;
        std::vector<std::string> members;
        std::array<std::string,max_racers> race_roster;
    };
    std::recursive_mutex mutex;
    std::unique_ptr<rtc::WebSocketServer> server;
    std::map<std::string,Client> clients;
    std::map<std::string,Session> sessions;
    std::map<std::string,Hosted> rooms;
    std::vector<std::string> ice_servers;
    std::vector<std::shared_ptr<rtc::WebSocket>> pending_close;
    bool stopped=false;
    std::shared_ptr<InviteKey> host_key;
    std::string capability,owner_token;
    bool allow_address_join=false;

    void write(Client&client,const Json&message) {
        auto text=message.dump();
        if(client.cipher) {auto bytes=client.cipher->seal(text);client.socket->send(reinterpret_cast<const std::byte*>(bytes.data()),bytes.size());}
        else client.socket->send(text);
    }
    void incoming(const std::string&id,rtc::message_variant data) {
        std::string bytes;
        try {
            std::lock_guard lock(mutex);auto found=clients.find(id);if(stopped || found==clients.end())return;auto&client=found->second;
            if(host_key) {
                if(!client.cipher) {
                    if(!std::holds_alternative<std::string>(data))throw std::runtime_error("Missing secure handshake");
                    auto&text=std::get<std::string>(data);if(text.size()>512)throw std::runtime_error("Invalid secure handshake");
                    auto hello=Json::parse(text);
                    if(hello.value("identify",0)==1) {
                        if(!allow_address_join)throw std::runtime_error("Address joining is unavailable");
                        auto nonce=hello.at("nonce").get<std::string>();decode_hex(nonce,32);
                        Json reply{{"secure",1},{"host",host_key->public_key()},{"nonce",nonce}};
                        auto answer=reply.dump();
                        if(!rooms.empty()) {
                            const auto&room=rooms.begin()->second;unsigned racers=0;
                            for(const auto&token:room.members){auto s=sessions.find(token);if(s!=sessions.end() && !s->second.spectator)++racers;}
                            Json hinted=reply;hinted["room"]=room.name;hinted["racers"]=racers;hinted["started"]=room.started;
                            hinted["spectators"]=room.spectators;hinted["content"]=room.content;
                            auto text=hinted.dump(-1,' ',false,Json::error_handler_t::replace);
                            if(text.size()<=500)answer=std::move(text);
                        }
                        client.socket->send(answer);return;
                    }
                    auto key=hello.at("key").get<std::string>(),nonce=hello.at("nonce").get<std::string>();
                    const bool address=hello.value("address",false);
                    if(address && !allow_address_join)throw std::runtime_error("Address joining is unavailable");
                    const auto salt=address?std::string(64,'0'):capability;
                    if(hello.at("secure")!=1 || !same_secret(hello.at("proof").get<std::string>(),invite_proof(salt,host_key->public_key(),key,nonce)))
                        throw std::runtime_error("Invalid invite");
                    auto fresh=random_secret(),combined=connection_nonce(nonce,fresh);
                    client.cipher=std::make_unique<InviteCipher>(*host_key,key,host_key->public_key(),key,combined,salt,true);
                    client.socket->send(Json{{"secure",1},{"nonce",fresh},{"proof",invite_proof(salt,host_key->public_key(),key,combined)}}.dump());
                    write(client,{{"op","secure-ready"}});return;
                }
                if(!std::holds_alternative<rtc::binary>(data))throw std::runtime_error("Unencrypted signaling");
                auto&wire=std::get<rtc::binary>(data);bytes=client.cipher->open({reinterpret_cast<const uint8_t*>(wire.data()),wire.size()});
            } else {
                if(!std::holds_alternative<std::string>(data))return;bytes=std::get<std::string>(data);
            }
        }catch(...) {
            std::lock_guard lock(mutex);auto it=clients.find(id);if(it!=clients.end()) {
                auto session=sessions.find(it->second.token);if(session!=sessions.end() && session->second.connection==id){session->second.connection.clear();session->second.seen=Clock::now();}
                pending_close.push_back(it->second.socket);clients.erase(it);
            }return;
        }
        message(id,bytes);
    }

    void close_retired() {
        std::vector<std::shared_ptr<rtc::WebSocket>> closing;
        {std::lock_guard lock(mutex);closing.swap(pending_close);}
        for(auto&socket:closing) socket->close();
    }

    void send(const std::string&token,const Json&message) {
        auto it=sessions.find(token);if(it==sessions.end()) return;
        auto client=clients.find(it->second.connection);
        if(client!=clients.end() && client->second.socket->isOpen()) {
            try {write(client->second,message);}
            catch(const std::exception&) {
                pending_close.push_back(client->second.socket);
            }
        }
    }
    Json member(const std::string&token) {
        const auto&s=sessions.at(token);
        return {{"id",s.id},{"name",s.name},{"slot",s.slot},{"spectator",s.spectator}};
    }
    void publish(Hosted&room) {
        Json members=Json::array();for(auto&token:room.members) members.push_back(member(token));
        for(auto&token:room.members) send(token,{{"op","room"},{"code",room.code},{"name",room.name},
            {"owner",sessions.at(room.owner).id},{"started",room.started},{"listed",room.listed},{"spectators",room.spectators},{"members",members}});
    }
    void leave(const std::string&token) {
        auto it=sessions.find(token);if(it==sessions.end() || it->second.room.empty()) return;
        auto code=it->second.room;auto found=rooms.find(code);it->second.room.clear();
        if(found==rooms.end()) return;
        if(found->second.owner==token) {
            auto members=found->second.members;rooms.erase(found);
            for(auto&other:members) {
                sessions.at(other).room.clear();send(other,{{"op","left"},{"reason","The host closed the room."}});
            }
        } else {
            auto&members=found->second.members;std::erase(members,token);publish(found->second);
            send(token,{{"op","left"},{"reason","Left the room."}});
        }
    }
    void expire() {
        auto now=Clock::now();
        for(auto it=clients.begin();it!=clients.end();) {
            if(it->second.token.empty() && now-it->second.last>std::chrono::seconds(10)){pending_close.push_back(it->second.socket);it=clients.erase(it);}
            else ++it;
        }
        std::vector<std::string> expired;
        for(auto&[token,s]:sessions)
            if(s.connection.empty() && Clock::now()-s.seen>std::chrono::minutes(5)) expired.push_back(token);
        for(auto&token:expired) {leave(token);sessions.erase(token);}
    }
    static bool loopback(const std::shared_ptr<rtc::WebSocket>&socket) {
        const auto address=socket ? socket->remoteAddress() : std::nullopt;
        if(!address) return false;
        const std::string&a=*address;
        return a.rfind("127.",0)==0 || a.rfind("::1",0)==0 || a.rfind("[::1]",0)==0 ||
            a.rfind("::ffff:127.",0)==0 || a.rfind("[::ffff:127.",0)==0;
    }
    void message(const std::string&connection,const std::string&bytes) {
        std::lock_guard lock(mutex);
        expire();
        auto it=clients.find(connection);if(stopped || it==clients.end()) return;
        auto&client=it->second;
        auto error=[&](const char*reason) {write(client,{{"op","error"},{"message",reason}});};
        if(bytes.size()>32768) {error("Directory message is too large.");return;}
        auto j=Json::parse(bytes,nullptr,false);
        if(j.is_discarded() || !j.is_object() || !text(j,"op",24)) {error("Invalid directory message.");return;}
        const auto op=j["op"].get<std::string>();
        auto now=Clock::now();client.budget=std::min(64.0,client.budget+std::chrono::duration<double>(now-client.last).count()*16);
        client.last=now;
        const bool owner=!owner_token.empty() && client.token==owner_token;
        if(op!="leave" && !owner) {if(client.budget<1) {error("Too many directory requests. Please wait.");return;}--client.budget;}
        try {
            if(op=="hello") {
                if(!client.token.empty() || !j.contains("protocol") || j["protocol"]!=protocol ||
                   !display_text(j,"name",48) || j["name"].get_ref<const std::string&>().find('~')!=std::string::npos ||
                   !text(j,"content",128)) {error("Incompatible client or invalid player name.");return;}
                std::string token;
                if(j.contains("resume")) {
                    if(!text(j,"resume",32) || j["resume"].get_ref<const std::string&>().size()!=32 ||
                       j["resume"].get_ref<const std::string&>().find_first_not_of("0123456789abcdef")!=std::string::npos) {
                        error("Invalid saved online identity.");return;
                    }
                    token=j["resume"].get<std::string>();
                    if(!owner_token.empty() && token==owner_token && !loopback(client.socket)) {
                        error("Invalid saved online identity.");return;
                    }
                }
                if(token.empty() || !sessions.contains(token)) {
                    if(sessions.size()>=2048) {error("The directory is full.");return;}
                    std::string identity;
                    auto collision=[&] {return identity=="0000000000000000" || std::any_of(sessions.begin(),sessions.end(),[&](const auto&entry){return entry.second.id==identity;});};
                    if(token.empty()) {
                        do {token=random_text(32);identity=identity_for_token(token);} while(sessions.contains(token) || collision());
                    } else {
                        identity=identity_for_token(token);
                        if(collision()) {error("Online identity collision. This identity cannot join the directory.");return;}
                    }
                    sessions.emplace(token,Session{identity,j["name"],j["content"],"",""});
                } else {
                    auto&prior=sessions.at(token);auto previous=clients.find(prior.connection);
                    if(previous!=clients.end()) {previous->second.token.clear();pending_close.push_back(previous->second.socket);}
                    if(prior.content!=j["content"].get<std::string>()) {
                        leave(token);prior.content=j["content"].get<std::string>();
                    }
                }
                client.token=token;auto&s=sessions.at(token);s.connection=connection;s.seen=now;s.name=j["name"];
                send(token,{{"op","welcome"},{"id",s.id},{"token",token},{"protocol",protocol},{"ice_servers",ice_servers}});
                if(!s.room.empty() && rooms.contains(s.room)) publish(rooms.at(s.room));
                return;
            }
            if(client.token.empty()) {error("Connect before choosing a room.");return;}
            auto token=client.token;auto&s=sessions.at(token);s.seen=now;
            if(op=="list") {
                Json list=Json::array();
                for(auto&[code,r]:rooms) if(r.listed && !sessions.at(r.owner).connection.empty()) {
                    unsigned racers=0;for(auto&m:r.members) if(!sessions.at(m).spectator) ++racers;
                    list.push_back({{"code",code},{"name",r.name},{"content",r.content},{"racers",racers},
                        {"spectators",r.spectators},{"started",r.started}});
                }
                for(unsigned offset=0;;offset+=32) {
                    Json page=Json::array();unsigned end=std::min<unsigned>(offset+32,list.size());
                    for(unsigned i=offset;i<end;++i) page.push_back(list[i]);
                    bool complete=end==list.size();
                    send(token,{{"op","list"},{"offset",offset},{"complete",complete},{"rooms",page}});
                    if(complete) break;
                }
                return;
            }
            if(op=="create") {
                if(host_key && (token!=owner_token || !rooms.empty())) {error("Only this game's host can create its lobby.");return;}
                if(!s.room.empty() || !display_text(j,"name",48) || !boolean(j,"listed") || !boolean(j,"spectators")) {
                    error("Leave the current room before hosting another.");return;
                }
                if(rooms.size()>=256) {error("The directory has no free rooms.");return;}
                std::string code;do {code=random_text(5,true);} while(rooms.contains(code));
                Hosted r{code,j["name"],token,s.content,j["listed"],j["spectators"],false,{token}};
                s.room=code;s.slot=0;s.spectator=false;rooms.emplace(code,std::move(r));publish(rooms.at(code));return;
            }
            if(op=="join") {
                if(!s.room.empty() || !text(j,"code",5,bool(host_key)) || !boolean(j,"spectator")) {error("Invalid join request.");return;}
                auto code=j["code"].get<std::string>();
                auto found=host_key && code.empty() && rooms.size()==1?rooms.begin():rooms.find(code);
                if(found==rooms.end() || sessions.at(found->second.owner).connection.empty()) {error("Room not found.");return;}
                auto&r=found->second;bool spectator=j["spectator"];
                if(r.content!=s.content) {error("Game or gameplay mods do not match this room.");return;}
                if(spectator && !r.spectators) {error("This room is not accepting spectators.");return;}
                bool used[max_racers+max_spectators]{};for(auto&m:r.members) used[sessions.at(m).slot]=true;
                unsigned slot=spectator?max_racers:1,limit=spectator?max_racers+max_spectators:max_racers;
                if(!spectator && r.started) {
                    while(slot<limit && r.race_roster[slot]!=token)++slot;
                    if(slot==limit || used[slot]) {error("This race has started. Only its original racers can rejoin; other players can spectate.");return;}
                } else while(slot<limit && used[slot]) ++slot;
                if(slot==limit) {error("This room is full.");return;}
                s.slot=slot;s.spectator=spectator;s.room=r.code;r.members.push_back(token);publish(r);return;
            }
            if(op=="leave") {leave(token);return;}
            if(s.room.empty() || !rooms.contains(s.room)) {error("Choose a room first.");return;}
            auto&r=rooms.at(s.room);
            if(op=="started" || op=="spectators") {
                if(r.owner!=token || !boolean(j,"value")) {error("Only the host can change room options.");return;}
                if(op=="started") {
                    bool started=j["value"];
                    if(started) {
                        if(!j.contains("racers") || !j["racers"].is_array() || j["racers"].empty() || j["racers"].size()>max_racers) {
                            error("The race roster is invalid.");return;
                        }
                        bool selected[max_racers]{};unsigned humans=0;
                        for(const auto&entry:j["racers"]) {
                            if(!entry.is_object() || !entry.contains("slot") || !entry["slot"].is_number_unsigned() || !text(entry,"id",16)) {
                                error("The race roster is invalid.");return;
                            }
                            if(entry["slot"].get<uint64_t>()>=max_racers) {error("The race roster is invalid.");return;}
                            unsigned slot=entry["slot"].get<unsigned>();bool found=false;
                            if(slot<max_racers && !selected[slot])for(const auto&member:r.members) {
                                const auto&player=sessions.at(member);
                                if(!player.spectator && player.slot==slot && player.id==entry["id"].get_ref<const std::string&>())found=true;
                            }
                            if(!found) {error("Players changed before the room locked. Reconnect the original racers and try again.");return;}
                            selected[slot]=true;++humans;
                        }
                        unsigned present=0;for(const auto&member:r.members)if(!sessions.at(member).spectator)++present;
                        if(!selected[0] || humans!=present) {error("Players changed before the room locked. Reconnect the original racers and try again.");return;}
                    }
                    if(started && !r.started) {
                        r.race_roster.fill({});
                        for(const auto&member:r.members) {auto&entry=sessions.at(member);if(!entry.spectator)r.race_roster[entry.slot]=member;}
                    } else if(!started)r.race_roster.fill({});
                    r.started=started;
                } else r.spectators=j["value"];
                publish(r);return;
            }
            if(op=="signal") {
                if(!text(j,"to",32) || !text(j,"kind",16) || !text(j,"body",24576,true) || !text(j,"mid",32,true)) {
                    error("Invalid connection signal.");return;
                }
                std::string target;for(auto&m:r.members) if(sessions.at(m).id==j["to"].get<std::string>()) target=m;
                if(target.empty() || target==token || (r.owner!=token && target!=r.owner) ||
                   (j["kind"]!="offer" && j["kind"]!="answer" && j["kind"]!="candidate" && j["kind"]!="restart")) {
                    error("Connection signal has no authorized recipient.");return;
                }
                send(target,{{"op","signal"},{"from",s.id},{"kind",j["kind"]},{"body",j["body"]},{"mid",j["mid"]}});return;
            }
            error("Unknown directory request.");
        } catch(const std::exception&) {error("Invalid directory request.");}
    }
    void accept(std::shared_ptr<rtc::WebSocket> socket) {
        std::string id;
        {
            std::lock_guard lock(mutex);expire();if(stopped || clients.size()>=(host_key?64u:256u)) {pending_close.push_back(std::move(socket));return;}
            do {id=random_text(16);} while(clients.contains(id));
            clients.emplace(id,Client{socket});
        }
        auto weak=weak_from_this();
        auto closed=[weak,id] {
            if(auto self=weak.lock()) {
                std::lock_guard lock(self->mutex);auto it=self->clients.find(id);if(it==self->clients.end()) return;
                auto token=it->second.token;
                if(self->sessions.contains(token) && self->sessions.at(token).connection==id) {
                    self->sessions.at(token).connection.clear();self->sessions.at(token).seen=Clock::now();
                }
                self->clients.erase(it);
            }
        };
        socket->onClosed(closed);
        socket->onMessage([weak,id](rtc::message_variant data) {
            if(auto self=weak.lock()) {
                self->incoming(id,std::move(data));self->close_retired();
            }
        });
        if(socket->isClosed()) closed();
    }
};
Directory::Directory(const DirectoryOptions&options):state(std::make_shared<State>()) {
    initialize_network_crypto();
    validate_ice_servers(options.ice_servers);state->ice_servers=options.ice_servers;
    state->host_key=options.host_key;state->capability=options.capability;state->owner_token=options.owner_token;state->allow_address_join=options.allow_address_join;
    if(state->host_key) {decode_hex(state->capability,32);decode_hex(state->owner_token,16);}
    if(psa_crypto_init()!=PSA_SUCCESS) throw std::runtime_error("Network cryptography initialization failed");
    rtc::WebSocketServer::Configuration config;config.port=options.port;if(!options.address.empty())config.bindAddress=options.address;
    config.maxMessageSize=32793;config.connectionTimeout=std::chrono::seconds(10);
    if(!options.certificate.empty() || !options.private_key.empty()) {
        if(options.certificate.empty() || options.private_key.empty()) throw std::invalid_argument("TLS requires both certificate and private key");
        config.enableTls=true;config.certificatePemFile=options.certificate;config.keyPemFile=options.private_key;
    }
    state->server=std::make_unique<rtc::WebSocketServer>(config);
    auto weak=std::weak_ptr(state);state->server->onClient([weak](auto socket) {if(auto s=weak.lock()){s->accept(socket);s->close_retired();}});
}
Directory::~Directory() {
    std::map<std::string,State::Client> clients;
    {std::lock_guard lock(state->mutex);state->stopped=true;clients.swap(state->clients);}
    state->server->stop();for(auto&[id,client]:clients) {client.socket->resetCallbacks();client.socket->close();}
    state->server.reset();
}
uint16_t Directory::port() const {return state->server->port();}
void Directory::close_hosted_room() {
    {std::lock_guard lock(state->mutex);if(state->host_key && !state->stopped)state->leave(state->owner_token);}
    state->close_retired();
}
}
