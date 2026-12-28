#include "online/platform.hpp"
#include "online/revision.hpp"
#include "online/invite_crypto.hpp"
#include "online/direct_invite.hpp"
#include "online/mod_content.hpp"
#include "../../patches/online_connection.h"
#include <SDL.h>
#include "recompui/config.h"
#include "recompui/recompui.h"
#include "elements/ui_button.h"
#include "elements/ui_container.h"
#include "elements/ui_label.h"
#include "elements/ui_select.h"
#include "elements/ui_text_input.h"
#include "librecomp/mods.hpp"
#include "librecomp/config.hpp"
#include "librecomp/files.hpp"
#include "librecomp/game.hpp"
#include "ultramodern/ultramodern.hpp"
#include <mbedtls/sha256.h>
#include "json/json.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <mutex>
#include <deque>
#include <optional>
#include <sstream>
#include <stdexcept>

namespace racer::online {
namespace {
using namespace recompui;
std::atomic<bool> settings_requested{false};
std::string connected_configuration,configuration_error;
std::string selected_game_mode() {
    auto id=recomp::mods::get_latest_game_mode_id();
    if(id.empty()) return {};
    auto details=recomp::mods::get_details_for_mod(id);
    return details && details->custom_gamemode &&
        (recomp::mods::is_mod_enabled(id) || recomp::mods::is_mod_auto_enabled(id))?id:std::string{};
}
std::vector<recomp::mods::ModDetails> active_gameplay_mods() {
    const auto mode=selected_game_mode();
    auto mods=recomp::mods::get_all_mod_details("racer");
    std::erase_if(mods,[&](const auto&mod) {
        return (!recomp::mods::is_mod_enabled(mod.mod_id) && !recomp::mods::is_mod_auto_enabled(mod.mod_id)) ||
            (mod.custom_gamemode && mod.mod_id!=mode) ||
            recomp::mods::get_mod_filename(mod.mod_id).extension()==".rtz";
    });
    std::sort(mods.begin(),mods.end(),[](auto&a,auto&b) {
        return recomp::mods::get_mod_order_index(a.mod_id)<recomp::mods::get_mod_order_index(b.mod_id);
    });
    return mods;
}
std::string configuration_signature() {
    nlohmann::json signature=nlohmann::json::array();signature.push_back(selected_game_mode());
    for(auto&mod:active_gameplay_mods()) {
        nlohmann::json entry={mod.mod_id,mod.version.to_string()};
        if(auto*config=recomp::mods::get_mod_config(mod.mod_id)) entry.push_back(config->get_json_config());
        signature.push_back(std::move(entry));
    }
    return signature.dump();
}
std::recursive_mutex settings_mutex;
recomp::config::Config&settings() {return config::get_config("online_settings");}
std::string setting(const char*id) {std::lock_guard lock(settings_mutex);return std::get<std::string>(settings().get_option_value(id));}
std::string content_fingerprint() {
    mbedtls_sha256_context hash;mbedtls_sha256_init(&hash);
    if(mbedtls_sha256_starts(&hash,0)) throw std::runtime_error("Cannot initialize compatibility hash");
    auto add=[&](std::string_view text) {
        if(mbedtls_sha256_update(&hash,reinterpret_cast<const unsigned char*>(text.data()),text.size()) ||
           mbedtls_sha256_update(&hash,reinterpret_cast<const unsigned char*>("\0"),1))
            throw std::runtime_error("Cannot calculate compatibility hash");
    };
    try {
        add("racer.n64.us.1.0/online/2");add(gameplay_revision());add(selected_game_mode());
        for(auto&mod:active_gameplay_mods()) {
            auto path=recomp::mods::get_mod_filename(mod.mod_id);
            add(mod.mod_id);add(mod.version.to_string());
            if(auto*config=recomp::mods::get_mod_config(mod.mod_id)) add(config->get_json_config().dump());
            add(mod_content_fingerprint(path));
        }
        std::array<unsigned char,32> bytes;if(mbedtls_sha256_finish(&hash,bytes.data())) throw std::runtime_error("Cannot finish compatibility hash");
        mbedtls_sha256_free(&hash);std::ostringstream out;out<<std::hex<<std::setfill('0');for(auto byte:bytes) out<<std::setw(2)<<unsigned(byte);return out.str();
    } catch(...) {mbedtls_sha256_free(&hash);throw;}
}
struct ConnectionRequest {unsigned command,flags;std::string text;std::vector<Member> roster;};
std::mutex connection_mutex;
std::deque<ConnectionRequest> connection_requests;
std::vector<unsigned char> connection_wire(sizeof(RacerConnectionStatus));
unsigned connection_serial=0;
unsigned completion_serial[16]{},completion_failed=0;
std::string connection_notice,connection_error;
std::chrono::steady_clock::time_point connection_notice_time{};
std::string pane_configuration_error;
std::vector<NearbyRoom> displayed_rooms;
std::atomic<int64_t> quick_interest_until{0};
bool quick_active=false;
struct RecentHost {std::string address,host,room;uint16_t port=0;int64_t joined=0;};
constexpr size_t max_recent_hosts=8;
std::vector<RecentHost> recent_hosts;
bool recent_loaded=false,recent_preserved=false;
std::filesystem::path recent_hosts_path(){return recomp::get_config_path()/"online"/"recent-hosts.json";}
std::string endpoint_text(const std::string&address,uint16_t port) {
    return (address.find(':')!=std::string::npos?"["+address+"]":address)+":"+std::to_string(port);
}
bool recent_text(const nlohmann::json&j,const char*key,size_t limit) {
    if(!j.contains(key) || !j[key].is_string())return false;
    const auto&value=j[key].get_ref<const std::string&>();
    return value.size()<=limit && std::all_of(value.begin(),value.end(),[](unsigned char c){return c>=32 && c!=127;});
}
void load_recent_hosts() {
    if(recent_loaded)return;recent_loaded=true;
    try {
        std::ifstream file(recent_hosts_path(),std::ios::binary);if(!file)return;
        auto j=nlohmann::json::parse(file,nullptr,false);
        if(j.is_object() && j.contains("version") && j["version"].is_number_unsigned() && j["version"].get<unsigned>()>1) {
            recent_preserved=true;return;
        }
        if(!j.is_object() || j.value("version",0u)!=1u || !j.contains("hosts") || !j["hosts"].is_array()) {
            return;
        }
        for(const auto&entry:j["hosts"]) {
            if(recent_hosts.size()>=max_recent_hosts)break;
            if(!entry.is_object() || !recent_text(entry,"address",45) || !recent_text(entry,"host",48) || !recent_text(entry,"room",48) ||
               !entry.contains("port") || !entry["port"].is_number_unsigned() || !entry.contains("joined") || !entry["joined"].is_number_integer())continue;
            RecentHost host{entry["address"],entry["host"],entry["room"],0,entry["joined"]};
            auto port=entry["port"].get<unsigned>();if(!port || port>65535)continue;host.port=uint16_t(port);
            try{if(parse_host_address(endpoint_text(host.address,host.port))!=Endpoint{host.address,host.port})continue;}catch(...){continue;}
            if(std::any_of(recent_hosts.begin(),recent_hosts.end(),[&](auto&r){return r.address==host.address && r.port==host.port;}))continue;
            recent_hosts.push_back(std::move(host));
        }
    }catch(const std::exception&){}
}
void record_recent_host(const JoinedHost&joined) {
    const auto&address=joined.endpoint.address;
    if(address=="::1" || address.rfind("127.",0)==0 || !joined.endpoint.port)return;
    load_recent_hosts();if(recent_preserved)return;
    std::erase_if(recent_hosts,[&](auto&r){return r.address==address && r.port==joined.endpoint.port;});
    auto clean=[](std::string text){
        std::erase_if(text,[](unsigned char c){return c<32 || c==127;});
        if(text.size()>48){size_t n=48;while(n && (uint8_t(text[n])&0xC0)==0x80)--n;text.resize(n);}
        return text;};
    const int64_t now=std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    recent_hosts.insert(recent_hosts.begin(),RecentHost{address,clean(joined.host),clean(joined.room),joined.endpoint.port,now});
    if(recent_hosts.size()>max_recent_hosts)recent_hosts.resize(max_recent_hosts);
    nlohmann::json list=nlohmann::json::array();
    for(const auto&r:recent_hosts)list.push_back({{"address",r.address},{"port",r.port},{"host",r.host},{"room",r.room},{"joined",r.joined}});
    try {
        const auto path=recent_hosts_path();std::filesystem::create_directories(path.parent_path());
        const auto text=nlohmann::json{{"version",1},{"hosts",list}}.dump(1,' ',false,nlohmann::json::error_handler_t::replace);
        recomp::write_file_atomically(path,text.data(),text.size());
    }catch(const std::exception&){}
}
void update_quick_hosts(bool occupied) {
    const int64_t now=std::chrono::steady_clock::now().time_since_epoch().count();
    const bool active=!occupied && quick_interest_until.load(std::memory_order_acquire)>now;
    auto&session=platform_session();
    if(active && !quick_active)session.refresh_nearby(false);
    if(active) {
        load_recent_hosts();std::vector<Endpoint> targets;
        for(const auto&r:recent_hosts)targets.push_back({r.address,r.port});
        session.probe_hosts(targets,true);
    }else if(quick_active)session.probe_hosts({},false);
    quick_active=active;
}
PlayerOptions player(const std::string&name) {
    std::lock_guard lock(settings_mutex);
    if(!name.empty())settings().update_option_value("name",name.substr(0,48));
    auto identity=setting("player_identity");
    if(identity.empty()) {
        identity=setting("resume_token");
        if(identity.size()!=32 || identity.find_first_not_of("0123456789abcdef")!=std::string::npos)
            identity=random_secret().substr(0,32);
        settings().update_option_value("player_identity",identity);
    }
    auto content=content_fingerprint();connected_configuration=configuration_signature();
    settings().save_config();return {setting("name"),content,identity};
}
void connection_action(const ConnectionRequest&r) {
    connection_error.clear();connection_notice.clear();connection_notice_time={};configuration_error.clear();
    auto&s=platform_session();auto snapshot=platform_transport().snapshot();auto status=s.status();
    const bool occupied=snapshot.in_room || status.hosting || status.busy;
    switch(r.command) {
    case 1:s.browse();s.refresh_nearby();break;
    case 2:
        if(occupied)throw std::runtime_error("Leave the current game before hosting another.");
        {auto split=r.text.find('|');auto options=player(r.text.substr(0,split));
        size_t prefix=std::min(size_t(41),options.name.size());
        while(prefix<options.name.size() && prefix && (uint8_t(options.name[prefix])&0xC0)==0x80)--prefix;
        auto room=split==std::string::npos?options.name.substr(0,prefix)+"'s race":r.text.substr(split+1);
        uint16_t port;{std::lock_guard lock(settings_mutex);port=uint16_t(std::get<double>(settings().get_option_value("host_port")));}
        s.host(options,{room,bool(r.flags&1),bool(r.flags&2)},true,port,true);}break;
    case 3:case 4:{
        if(occupied)throw std::runtime_error("Leave the current game before joining another.");
        std::string invite=r.text;
        if(invite.empty()) {
            char*clipboard=SDL_GetClipboardText();
            if(!clipboard)throw std::runtime_error("Could not read the clipboard.");
            invite=clipboard;SDL_free(clipboard);
        }
        if(invite.size()>768)throw std::runtime_error("Copy the host's IP address or Racer join link.");
        {auto first=invite.find_first_not_of(" \t\r\n"),last=invite.find_last_not_of(" \t\r\n");
         invite=first==std::string::npos?std::string():invite.substr(first,last-first+1);}
        if(invite.starts_with("racer://"))s.join(player({}),invite,r.command==4);
        else s.join_address(player({}),invite,r.command==4);break;
    }
    case 5:{
        if(!snapshot.in_room || !snapshot.host)throw std::runtime_error("Only the host can share this invite.");
        s.refresh_invite();auto invite=s.status().invite;
        if(invite.empty())throw std::runtime_error("The invite is still being prepared.");
        if(SDL_SetClipboardText(invite.c_str()))throw std::runtime_error("Could not copy the invite.");
        connection_notice=s.status().internet?"Join link copied. Friends can use Paste address or link.":"LAN join link copied. Internet hosting is not available on this network.";break;
    }
    case 6:s.leave();connected_configuration.clear();break;
    case 15:
        if(snapshot.in_room && snapshot.host && snapshot.code==r.text)
            platform_transport().set_started(true,r.roster);
        break;
    case 7:case 8:{
        if(occupied)throw std::runtime_error("Leave the current game before joining another.");
        auto found=std::find_if(displayed_rooms.begin(),displayed_rooms.end(),[&](auto&room){return room.key==r.text;});
        if(found==displayed_rooms.end())throw std::runtime_error("This nearby game is no longer available. Refresh the list.");
        auto room=*found;auto options=player({});
        if(room.content!=options.content)throw std::runtime_error("Game version or gameplay mods do not match this host.");
        s.join(options,room.invite,r.command==8);break;
    }
    case 9:
        if(occupied)throw std::runtime_error("Change your player name before joining a game.");
        if(r.text.empty() || r.text.size()>48)throw std::runtime_error("Enter a player name of 1 to 48 characters.");
        {std::lock_guard lock(settings_mutex);settings().update_option_value("name",r.text);settings().save_config();}break;
    case 10:
        connection_notice="The game attempts automatic router setup. ";
        if(status.hosting)connection_notice+="Host ports: TCP "+std::to_string(status.port)+" and UDP "+std::to_string(status.udp_port)+". ";
        connection_notice+="If your network blocks incoming connections, another friend can host. A public address or usable IPv6 may be needed.";break;
    case 11:{
        if(!snapshot.host)throw std::runtime_error("Only the host can update the invite address.");
        std::string address=r.text;
        if(address.empty()) {
            char*clipboard=SDL_GetClipboardText();
            if(!clipboard)throw std::runtime_error("Could not read the clipboard.");
            address=clipboard;SDL_free(clipboard);
            if(address.empty() || address.size()>64)throw std::runtime_error("Copy your public WAN IP address first.");
            address=parse_host_address(address).address;
        }
        s.set_public_address(address);connection_notice="WAN IP set. Forward TCP "+std::to_string(status.port)+" and UDP "+std::to_string(status.udp_port)+" to this PC.";break;
    }
    case 12:
        if(!snapshot.host || r.flags>1)throw std::runtime_error("Only the host can change spectator access.");
        platform_transport().allow_spectators(r.flags!=0);break;
    case 13:
        if(occupied)throw std::runtime_error("Leave the current game before joining another.");
        s.join_address(player({}),r.text,r.flags!=0);break;
    case 14:
        if(!snapshot.in_room || !snapshot.host || status.address.empty())throw std::runtime_error("The host's WAN IP address is unavailable.");
        if(SDL_SetClipboardText(status.address.c_str()))throw std::runtime_error("Could not copy the IP address.");
        connection_notice="WAN IP address copied.";break;
    default:throw std::runtime_error("Unknown connection request.");
    }
}
void publish_connection() {
    auto snapshot=platform_transport().snapshot();auto direct=platform_session().status();
    displayed_rooms=platform_session().nearby();if(displayed_rooms.size()>16)displayed_rooms.resize(16);
    std::vector<unsigned char> out(connection_wire.size());
    auto word=[&](unsigned at,unsigned value){for(int i=0;i<4;++i)out[at+i]=value>>(24-i*8);};
    auto text=[&](unsigned at,unsigned cap,const std::string&value){
        std::fill(out.begin()+at,out.begin()+at+cap,0);
        unsigned n=0;for(unsigned char c:value){if(n+1>=cap)break;if(c>=32 && c!=127 && c!='~')out[at+n++]=c;}
    };
    word(offsetof(RacerConnectionStatus,version),RACER_CONNECTION_VERSION);word(offsetof(RacerConnectionStatus,flags),(direct.busy?1:0)|(snapshot.in_room?2:0)|(snapshot.host?4:0)|
        (snapshot.spectators?8:0)|(snapshot.listed?16:0)|(direct.internet?32:0));
    word(8,unsigned(displayed_rooms.size()));word(12,connection_serial);
    text(16,64,setting("name"));text(80,64,snapshot.room_name);text(144,256,direct.connection);
    const auto nearby_error=platform_session().nearby_error();
    text(400,256,!configuration_error.empty()?configuration_error:!connection_error.empty()?connection_error:!direct.error.empty()?direct.error:
        !snapshot.error.empty()?snapshot.error:nearby_error);
    if(!connection_notice.empty() && connection_notice_time==std::chrono::steady_clock::time_point{})connection_notice_time=std::chrono::steady_clock::now();
    if(!connection_notice.empty() && std::chrono::steady_clock::now()-connection_notice_time>std::chrono::seconds(6)){connection_notice.clear();connection_notice_time={};}
    text(656,256,connection_notice);
    text(offsetof(RacerConnectionStatus,address),sizeof(RacerConnectionStatus::address),direct.address);
    for(unsigned i=0;i<16;++i)word(unsigned(offsetof(RacerConnectionStatus,command_serial)+i*4),completion_serial[i]);
    word(offsetof(RacerConnectionStatus,command_failed),completion_failed);
    const auto probed=quick_active || direct.busy?platform_session().probed_hosts():std::vector<HostProbeResult>{};
    static std::string content,content_configuration;
    if(!displayed_rooms.empty() || std::any_of(probed.begin(),probed.end(),[](auto&p){return p.details;}))try{
        auto signature=configuration_signature();
        if(content.empty() || signature!=content_configuration){content=content_fingerprint();content_configuration=signature;}
    }catch(const std::exception&e){text(400,256,e.what());}
    for(unsigned i=0;i<displayed_rooms.size();++i) {
        auto&r=displayed_rooms[i];unsigned at=offsetof(RacerConnectionStatus,nearby)+i*sizeof(RacerNearbyConnection);
        word(at+offsetof(RacerNearbyConnection,flags),(r.content==content?1:0)|(r.started?2:0)|(r.spectators?4:0));
        word(at+offsetof(RacerNearbyConnection,racers),r.racers);
        text(at+offsetof(RacerNearbyConnection,name),sizeof(RacerNearbyConnection::name),r.name);
        text(at+offsetof(RacerNearbyConnection,key),sizeof(RacerNearbyConnection::key),r.key);
    }
    unsigned recent=0;
    for(const auto&host:recent_hosts) {
        if(recent>=8)break;
        auto found=std::find_if(probed.begin(),probed.end(),[&](auto&p){return p.endpoint==Endpoint{host.address,host.port};});
        if(found==probed.end())continue;
        if(std::any_of(displayed_rooms.begin(),displayed_rooms.end(),[&](auto&room){return room.key==found->host_key;}))continue;
        unsigned at=unsigned(offsetof(RacerConnectionStatus,recent)+recent*sizeof(RacerRecentConnection));
        const bool incompatible=found->details && (content.empty() || found->content!=content);
        word(at+offsetof(RacerRecentConnection,flags),(incompatible?1:0)|(found->started?2:0)|(found->spectators?4:0)|(found->details?8:0));
        word(at+offsetof(RacerRecentConnection,racers),found->racers);
        const auto&name=!found->room.empty()?found->room:!host.room.empty()?host.room:!host.host.empty()?host.host:endpoint_text(host.address,host.port);
        text(at+offsetof(RacerRecentConnection,name),sizeof(RacerRecentConnection::name),name);
        text(at+offsetof(RacerRecentConnection,address),sizeof(RacerRecentConnection::address),endpoint_text(host.address,host.port));
        ++recent;
    }
    word(offsetof(RacerConnectionStatus,recent_count),recent);
    std::lock_guard lock(connection_mutex);connection_wire=std::move(out);pane_configuration_error=configuration_error;
}
class OnlineStatusPane:public Element {
    ContextId context;Label*state,*connection,*members,*error,*ports,*port_feedback;
    TextInput *port_input;
protected:
    void process_event(const Event&e)override {
        if(e.type!=EventType::Update){Element::process_event(e);return;}
        queue_update();auto snapshot=platform_transport().snapshot();auto status=platform_session().status();
        state->set_text(snapshot.in_room?(snapshot.host?"Hosting: ":"Joined: ")+snapshot.room_name:"No active online game");
        connection->set_text(status.connection);
        ports->set_text(status.hosting?"Active ports: TCP "+std::to_string(status.port)+" / UDP "+std::to_string(status.udp_port):"");
        std::string names;for(auto&m:snapshot.members){if(!names.empty())names+='\n';names+=m.name+(m.slot==0?" - Host":m.spectator?" - Spectating":"");}
        std::string configuration;{std::lock_guard lock(connection_mutex);configuration=pane_configuration_error;}
        members->set_text(names);error->set_text(!configuration.empty()?configuration:status.error);
    }
public:
    OnlineStatusPane(ResourceId rid,Element*parent):Element(rid,parent),context(get_current_context()) {
        set_display(Display::Flex);set_flex_direction(FlexDirection::Column);set_gap(16);set_padding(24);set_overflow_y(Overflow::Auto);
        context.create_element<Label>(this,"NETWORK",theme::Typography::Header3);
        context.create_element<Label>(this,"Next host port (TCP)",theme::Typography::LabelMD);
        auto *row=context.create_element<Container>(this,FlexDirection::Row,JustifyContent::FlexStart);
        row->set_gap(16);row->set_align_items(AlignItems::Center);
        port_input=context.create_element<TextInput>(row);port_input->set_width(180);
        {std::lock_guard lock(settings_mutex);port_input->set_text(std::to_string(unsigned(std::get<double>(settings().get_option_value("host_port")))));}
        auto *save=context.create_element<Button>(row,"Save port",ButtonStyle::Secondary,ButtonSize::Medium);
        save->set_width(160);save->set_min_width(160);save->set_flex_shrink(0);
        port_feedback=context.create_element<Label>(this,"",theme::Typography::Body);
        save->add_pressed_callback([this]{
            auto text=port_input->get_text();unsigned port=0;
            if(text.empty() || text.size()>5 || std::any_of(text.begin(),text.end(),[](char c){return c<'0'||c>'9';})) {
                port_feedback->set_text("Enter a port from 1 to 65534.");return;
            }
            for(char c:text)port=port*10+unsigned(c-'0');
            if(!port || port>65534){port_feedback->set_text("Enter a port from 1 to 65534.");return;}
            {std::lock_guard lock(settings_mutex);settings().update_option_value("host_port",double(port));settings().save_config();}
            port_feedback->set_text("Saved: TCP "+std::to_string(port)+" / UDP "+std::to_string(port+1));
        });
        ports=context.create_element<Label>(this,"",theme::Typography::Body);
        state=context.create_element<Label>(this,"",theme::Typography::Body);connection=context.create_element<Label>(this,"",theme::Typography::Body);
        members=context.create_element<Label>(this,"",theme::Typography::Body);error=context.create_element<Label>(this,"",theme::Typography::Body);error->set_color(theme::color::Danger);
        queue_update();
    }
};
}
void initialize_online_options() {
    auto&c=recompui::config::create_config_tab("Online settings","online_settings",false);
    c.add_string_option("name","Player name","","Racer",true);
    c.add_string_option("player_identity","Portable online identity","","",true);
    c.add_string_option("resume_token","Previous online identity","","",true);
    c.add_number_option("host_port","Host port","",1,65534,1,0,false,24872,true);
    recompui::config::set_tab_visible("online_settings",false);
    recompui::config::create_tab("Network","online",[](auto context,auto*parent){context.template create_element<OnlineStatusPane>(parent);});
}
bool queue_connection_request(unsigned command,unsigned flags,std::string text) {
    if(command==RACER_CONNECT_QUICK_HOSTS) {
        if(flags>1 || !text.empty())return false;
        quick_interest_until.store(flags?(std::chrono::steady_clock::now()+std::chrono::seconds(3)).time_since_epoch().count():0,std::memory_order_release);
        return true;
    }
    if(command<1 || command>14 || text.size()>768)return false;
    std::lock_guard lock(connection_mutex);
    if(command==6) connection_requests.clear();
    else if(connection_requests.size()>=4)return false;
    connection_requests.push_back({command,flags,std::move(text)});return true;
}
bool queue_roster_lock(std::vector<Member> racers) {
    auto snapshot=platform_transport().snapshot();
    if(!snapshot.in_room || !snapshot.host || racers.empty() || racers.size()>12)return false;
    std::lock_guard lock(connection_mutex);
    if(connection_requests.size()>=4)return false;
    connection_requests.push_back({15,0,snapshot.code,std::move(racers)});return true;
}
static std::atomic<uint32_t> pending_reconnects{0};
void queue_peer_reconnect(unsigned slot){if(slot<28)pending_reconnects.fetch_or(1u<<slot,std::memory_order_acq_rel);}
std::vector<unsigned char> connection_status(){std::lock_guard lock(connection_mutex);return connection_wire;}
void request_settings(){settings_requested.store(true,std::memory_order_release);}
void update_frontend() {
    if(settings_requested.exchange(false,std::memory_order_acq_rel))recompui::config::open();
    if(const uint32_t reconnect=pending_reconnects.exchange(0,std::memory_order_acq_rel)) {
        for(unsigned slot=0;slot<28;++slot) if(reconnect&(1u<<slot)) {
            try{platform_transport().reconnect_peer(slot);}catch(const std::exception&){}
        }
    }
    static auto next=std::chrono::steady_clock::time_point{};auto now=std::chrono::steady_clock::now();if(now<next)return;next=now+std::chrono::milliseconds(100);
    std::optional<ConnectionRequest> request;
    {std::lock_guard lock(connection_mutex);if(!connection_requests.empty()){request=std::move(connection_requests.front());connection_requests.pop_front();}}
    if(request) {
        bool failed=false;
        try{connection_action(*request);}catch(const std::exception&e){connection_error=e.what();failed=true;}
        ++connection_serial;
        if(request->command<16) {
            completion_serial[request->command]=connection_serial;
            completion_failed=failed?(completion_failed|(1u<<request->command)):(completion_failed&~(1u<<request->command));
        }
    }
    platform_session().update();
    if(auto joined=platform_session().take_joined_host())record_recent_host(*joined);
    auto snapshot=platform_transport().snapshot();auto direct=platform_session().status();
    update_quick_hosts(snapshot.in_room || direct.busy || direct.hosting);
    if((snapshot.directory_connected || snapshot.in_room || direct.busy || direct.hosting) && !connected_configuration.empty()) {
        try{if(configuration_signature()!=connected_configuration){configuration_error="Gameplay mods or game mode changed. Host or join again with matching content.";platform_session().leave();connected_configuration.clear();}}
        catch(const std::exception&e){configuration_error=e.what();platform_session().leave();connected_configuration.clear();}
    }
    publish_connection();
}
}
