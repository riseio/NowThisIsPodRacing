#include "online/direct.hpp"
#include "online/directory.hpp"
#include "online/direct_invite.hpp"
#include "online/router_mappings.hpp"
#include <plum/plum.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>

namespace racer::online {
namespace {
using Clock=std::chrono::steady_clock;
void validate_player(const PlayerOptions&player) {
    if(player.name.empty() || player.name.size()>48 || player.content.empty() || player.content.size()>128 ||
        std::any_of(player.name.begin(),player.name.end(),[](unsigned char c){return c<32 || c==127 || c=='~';}))throw std::invalid_argument("Enter a valid player name (up to 48 bytes).");
    decode_hex(player.identity,16);
}
}
struct DirectSession::State {
    Transport transport;
    std::shared_ptr<MappingRuntime> mapping_context;
    std::unique_ptr<Directory> directory;
    std::unique_ptr<RouterMappings> mappings;
    std::unique_ptr<NearbyGames> nearby;
    std::shared_ptr<HostProbes> probes;
    std::optional<JoinedHost> joined;
    std::shared_ptr<InviteKey> key;
    DirectInvite invite;
    PlayerOptions player;
    RoomOptions room;
    DirectStatus status;
    size_t endpoint=0;
    bool pending=false,command_sent=false,spectator=false,had_room=false,host_link_seen=false;
    bool address_join=false;
    Clock::time_point attempt{},next_refresh{},next_reconnect{},hosted{},host_absent_since{};
    std::string manual_address;
    std::string router_report;
    bool router_settled=false;
    mutable std::recursive_mutex mutex;
    std::vector<LocalAddress> addresses;
    void refresh_addresses() {
        addresses=local_addresses();char primary[PLUM_MAX_ADDRESS_LEN]{};
        plum_get_local_address(primary,sizeof(primary));
        auto priority=[&](const LocalAddress&a){return public_address(a.address)?0:a.address==primary?1:2;};
        std::stable_sort(addresses.begin(),addresses.end(),[&](auto&a,auto&b){return priority(a)<priority(b);});
    }
    void connect_endpoint() {
        ConnectionOptions options;options.directory=invite.endpoints.at(endpoint).url();options.name=player.name;options.content=player.content;
        options.resume_token=player.identity;options.host_key=invite.host_key;options.capability=invite.capability;
        options.discover_host=address_join;
        if(status.hosting)options.ice_port=status.udp_port;
        transport.connect(options);attempt=Clock::now();command_sent=false;
    }
    void update_invite() {
        std::vector<Endpoint> endpoints;bool internet=false,tcp_mapped=false,udp_mapped=false,ipv6=false;
        std::string mapped_address;uint16_t mapped_port=0;
        std::string router_wan;uint16_t router_port=0;bool router_udp_only=false;
        if(mappings) {
            mappings->update();
            if(!mappings->pending() && Clock::now()-hosted>=std::chrono::seconds(7))router_settled=true;
            auto tcp=mappings->tcp(),udp=mappings->udp();
            if(tcp && public_address(tcp->address)){endpoints.push_back({tcp->address,tcp->port});tcp_mapped=true;router_wan=tcp->address;router_port=tcp->port;}
            if(udp && public_address(udp->address)) {
                mapped_address=udp->address;mapped_port=udp->port;udp_mapped=true;
                if(router_wan.empty()){router_wan=udp->address;router_port=status.port;router_udp_only=true;}
            }
        }
        internet=tcp_mapped && udp_mapped;
        if(!manual_address.empty()){endpoints.insert(endpoints.begin(),{manual_address,status.port});internet=public_address(manual_address);mapped_address=manual_address;mapped_port=status.udp_port;}
        transport.set_mapped_endpoint(std::move(mapped_address),mapped_port);
        for(auto&local:addresses) {
            Endpoint e{local.address,status.port};if(endpoints.size()<12 && std::find(endpoints.begin(),endpoints.end(),e)==endpoints.end())endpoints.push_back(e);
            if(public_address(local.address)){internet=true;if(local.ipv6)ipv6=true;}
        }
        if(endpoints.empty())endpoints.push_back({"127.0.0.1",status.port});
        invite.endpoints=std::move(endpoints);status.invite=invite.encode();
        status.internet=internet;
        status.address.clear();
        auto format=[&](const std::string&address,uint16_t port){
            return (address.find(':')!=std::string::npos?"["+address+"]":address)+":"+std::to_string(port);};
        if(!manual_address.empty())status.address=format(manual_address,status.port);
        else if(!router_wan.empty() && router_wan.find(':')==std::string::npos)status.address=format(router_wan,router_port);
        if(status.address.empty())
            for(const auto &display:invite.endpoints)
                if(public_address(display.address) && display.address.find(':')==std::string::npos) {
                    status.address=format(display.address,display.port);break;
                }
        if(addresses.empty() && !internet)status.connection="No network address is available. Connect to a network and copy a new invite.";
        else if(tcp_mapped && udp_mapped)status.connection="Router setup complete. Share your invite with friends.";
        else if(router_udp_only && manual_address.empty())status.connection="Your router reported a WAN IP but did not map TCP "+std::to_string(status.port)+". Forward it to this PC.";
        else if(tcp_mapped && !udp_mapped && manual_address.empty() && (!mappings || !mappings->pending()))
            status.connection="Your router mapped TCP "+std::to_string(status.port)+" but not UDP "+std::to_string(status.udp_port)+". Forward UDP "+std::to_string(status.udp_port)+" to this PC for races.";
        else if(ipv6)status.connection="A direct IPv6 address is available. Share your invite; your firewall must allow the game.";
        else if(internet)status.connection="A direct host address is available. Share your invite; your firewall must allow the game.";
        else if(mappings && !router_settled && (mappings->pending() || Clock::now()-hosted<std::chrono::seconds(7)) &&
            Clock::now()-hosted<std::chrono::seconds(30))status.connection="Setting up internet connections with your router. Nearby play is available.";
        else status.connection="Your router did not open ports automatically. For internet play, forward TCP "+std::to_string(status.port)+
            " and UDP "+std::to_string(status.udp_port)+" to this PC; friends then join by your public IP.";
    }
};
DirectSession::DirectSession():state(std::make_unique<State>()){}
DirectSession::~DirectSession(){shutdown();}
Transport& DirectSession::transport(){return state->transport;}
void DirectSession::host(const PlayerOptions&player,const RoomOptions&room,bool map_router,uint16_t first_port,bool exact_port) {
    std::lock_guard lock(state->mutex);
    if(exact_port && (!first_port || first_port==65535))throw std::invalid_argument("Choose a host port from 1 to 65534.");
    validate_player(player);
    if(room.name.empty() || room.name.size()>48 || std::any_of(room.name.begin(),room.name.end(),[](unsigned char c){return c<32 || c==127;}))throw std::invalid_argument("Enter a lobby name (up to 48 bytes).");
    decode_hex(player.identity,16);leave();state->player=player;state->room=room;
    state->key=std::make_shared<InviteKey>();state->invite={state->key->public_key(),random_secret(),{}};
    DirectoryOptions options;options.address="";options.host_key=state->key;options.capability=state->invite.capability;options.owner_token=player.identity;
    options.allow_address_join=room.listed;
    const unsigned attempts=exact_port?1:16;
    for(unsigned i=0;i<attempts;++i) {
        unsigned port=first_port?unsigned(first_port)+i*2:0;if(port>=65535)break;options.port=uint16_t(port);
        if(port && !stream_port_available(uint16_t(port)))continue;
        try{state->directory=std::make_unique<Directory>(options);
            if(state->directory->port()<65535 && datagram_port_available(uint16_t(state->directory->port()+1)))break;state->directory.reset();
        }catch(...){if(i+1==attempts)throw;}
    }
    if(!state->directory)throw std::runtime_error("Host port is in use. Choose another port in Network.");
    state->status.hosting=true;state->status.busy=true;state->status.port=state->directory->port();state->status.udp_port=uint16_t(state->status.port+1);
    state->hosted=Clock::now();state->refresh_addresses();
    try{if(map_router){if(!state->mapping_context)state->mapping_context=mapping_runtime();state->mappings=std::make_unique<RouterMappings>(state->mapping_context,state->status.port);}}
    catch(const std::exception&e){state->status.error=e.what();}
    try {
        state->invite.endpoints={{"127.0.0.1",state->status.port}};state->endpoint=0;state->pending=true;state->connect_endpoint();state->update_invite();
        if(room.listed)browse();
    }catch(...){leave();throw;}
}
void DirectSession::join(const PlayerOptions&player,const std::string&text,bool spectator) {
    std::lock_guard lock(state->mutex);
    auto invite=DirectInvite::decode(text);validate_player(player);leave();state->player=player;state->invite=std::move(invite);state->spectator=spectator;
    auto interfaces=local_addresses();bool ipv6=std::any_of(interfaces.begin(),interfaces.end(),[](auto&a){return a.ipv6 && public_address(a.address);});
    auto priority=[&](const Endpoint&e){if(e.address=="127.0.0.1" || e.address=="::1" || std::any_of(interfaces.begin(),interfaces.end(),[&](auto&a){return a.address==e.address;}))return 0;
        if(public_address(e.address))return e.address.find(':')==std::string::npos?2:ipv6?1:4;return 3;};
    std::stable_sort(state->invite.endpoints.begin(),state->invite.endpoints.end(),[&](auto&a,auto&b){return priority(a)<priority(b);});
    state->pending=true;state->status.busy=true;state->status.connection="Connecting to the host…";state->endpoint=0;
    try{state->connect_endpoint();}catch(...){leave();throw;}
}
void DirectSession::join_address(const PlayerOptions&player,const std::string&text,bool spectator) {
    std::lock_guard lock(state->mutex);
    auto endpoint=parse_host_address(text);validate_player(player);leave();state->player=player;
    state->invite={{},{},{endpoint}};state->address_join=true;state->spectator=spectator;
    state->endpoint=0;state->pending=true;state->status.busy=true;state->status.connection="Connecting to "+text;
    try{state->connect_endpoint();}catch(...){leave();throw;}
}
void DirectSession::leave() {
    std::lock_guard lock(state->mutex);
    if(state->directory)state->directory->close_hosted_room();
    state->transport.leave();state->transport.close();if(state->nearby)state->nearby->publish({});
    state->directory.reset();state->mappings.reset();
    state->key.reset();state->invite={};state->status={};state->pending=state->command_sent=state->had_room=false;
    state->host_link_seen=state->address_join=false;state->host_absent_since={};
    state->manual_address.clear();state->router_report.clear();state->router_settled=false;
}
void DirectSession::update() {
    std::lock_guard lock(state->mutex);
    service_mappings(state->mapping_context);
    auto now=Clock::now();auto s=state->transport.snapshot();
    try {
    if(state->pending) {
        if(s.in_room) {
            state->pending=false;state->status.busy=false;state->had_room=true;state->status.error.clear();state->status.connection="Connected to "+s.room_name;
            if(!state->status.hosting && state->endpoint<state->invite.endpoints.size()) {
                std::string host;for(const auto&member:s.members)if(member.slot==0 && !member.spectator){host=member.name;break;}
                state->joined=JoinedHost{state->invite.endpoints[state->endpoint],s.room_name,host};
            }
        }
        else if(s.directory_connected) {
            if(!state->command_sent){state->command_sent=true;if(state->status.hosting)state->transport.create(state->room);else state->transport.join_host(state->spectator);}
            else if(!s.error.empty()){auto reason=s.error;leave();state->status.error=std::move(reason);return;}
        }else {
            const bool last=state->status.hosting || state->endpoint+1>=state->invite.endpoints.size();
            const auto budget=std::chrono::seconds(last?10:4);
            if((!s.connecting && !s.error.empty()) || now-state->attempt>=budget) {
                if(!state->status.hosting && ++state->endpoint<state->invite.endpoints.size())state->connect_endpoint();
                else {
                    const bool hosting=state->status.hosting;leave();
                    state->status.error=hosting?"The game could not open its own lobby. Check your firewall or choose another port in Network.":
                        "Could not join the host. Check the IP address or ask for a fresh join link.";
                    return;
                }
            }
        }
    }
    if(state->had_room && !s.in_room){auto reason=s.error;leave();state->status.error=std::move(reason);return;}
    if(s.in_room && !state->status.hosting) {
        bool connected=std::any_of(s.members.begin(),s.members.end(),[](const auto&member){return member.slot==0 && member.connected;});
        if(connected){state->host_link_seen=true;state->host_absent_since={};}
        else {
            if(state->host_absent_since==Clock::time_point{})state->host_absent_since=now;
            auto timeout=std::chrono::seconds(state->host_link_seen?30:60);
            if(now-state->host_absent_since>=timeout) {
                bool had_link=state->host_link_seen;
                leave();state->status.error=had_link?"The host connection was lost. Rejoin with a current invite.":
                    "The lobby is reachable, but the race connection failed. Check the host's UDP port and firewall.";return;
            }
        }
    }
    if(s.in_room && !s.directory_connected && now>=state->next_reconnect && (!s.connecting || now-state->attempt>=std::chrono::seconds(3))) {
        state->next_reconnect=now+std::chrono::seconds(3);state->attempt=now;
        if(state->status.hosting)state->transport.reconnect_directory_to(Endpoint{"127.0.0.1",state->status.port}.url());
        else {state->endpoint=(state->endpoint+1)%state->invite.endpoints.size();state->transport.reconnect_directory_to(state->invite.endpoints[state->endpoint].url());}
    }
    if(state->status.hosting && now>=state->next_refresh) {
        state->next_refresh=now+std::chrono::seconds(1);state->update_invite();
        if(state->nearby) {
            if(s.in_room && s.listed) {
                auto local=state->invite;local.endpoints={{"127.0.0.1",state->status.port}};
                unsigned count=unsigned(std::count_if(s.members.begin(),s.members.end(),[](auto&m){return !m.spectator;}));
                state->nearby->publish(NearbyRoom{s.room_name,state->player.content,local.encode(),local.host_key,count,s.spectators,s.started});
            }else state->nearby->publish({});
        }
    }
    }catch(const std::exception&e){auto error=std::string(e.what());if(!s.in_room)leave();state->status.error=std::move(error);}
}
void DirectSession::shutdown() {
    std::shared_ptr<HostProbes> probes;
    {std::lock_guard lock(state->mutex);leave();state->nearby.reset();state->mapping_context.reset();probes=std::move(state->probes);}
    probes.reset();
}
DirectStatus DirectSession::status()const{std::lock_guard lock(state->mutex);return state->status;}
void DirectSession::browse(){std::lock_guard lock(state->mutex);if(!state->nearby)state->nearby=std::make_unique<NearbyGames>();}
void DirectSession::refresh_nearby(bool clear_error){
    std::lock_guard lock(state->mutex);browse();
    if(clear_error && !state->pending && !state->had_room && !state->status.hosting)state->status.error.clear();
    state->nearby->refresh();
}
std::vector<NearbyRoom> DirectSession::nearby()const{std::lock_guard lock(state->mutex);return state->nearby?state->nearby->rooms():std::vector<NearbyRoom>{};}
std::string DirectSession::nearby_error()const{std::lock_guard lock(state->mutex);return state->nearby?state->nearby->error():std::string{};}
void DirectSession::set_public_address(std::string address) {
    std::lock_guard lock(state->mutex);
    if(!state->status.hosting)throw std::logic_error("Host a game first.");
    if(!address.empty()){
        if(!public_address(address))throw std::invalid_argument("Enter a public WAN IP address.");
        DirectInvite check{state->invite.host_key,state->invite.capability,{{address,state->status.port}}};check.encode();
    }
    state->manual_address=std::move(address);state->update_invite();
}
std::optional<JoinedHost> DirectSession::take_joined_host() {
    std::lock_guard lock(state->mutex);auto joined=std::move(state->joined);state->joined.reset();return joined;
}
void DirectSession::probe_hosts(const std::vector<Endpoint>&targets,bool active) {
    std::shared_ptr<HostProbes> probes;
    {std::lock_guard lock(state->mutex);if(!state->probes){if(!active)return;state->probes=std::make_shared<HostProbes>();}probes=state->probes;}
    probes->update(targets,active);
}
std::vector<HostProbeResult> DirectSession::probed_hosts()const {
    std::shared_ptr<HostProbes> probes;
    {std::lock_guard lock(state->mutex);probes=state->probes;}
    return probes?probes->available():std::vector<HostProbeResult>{};
}
void DirectSession::refresh_invite() {
    std::lock_guard lock(state->mutex);
    if(!state->status.hosting)throw std::logic_error("Host a game first.");
    state->refresh_addresses();state->update_invite();
}
}
