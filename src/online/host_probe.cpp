#include "online/host_probe.hpp"
#include "online/invite_crypto.hpp"
#include <rtc/rtc.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <mutex>
#include <optional>

namespace racer::online {
namespace {
using Clock=std::chrono::steady_clock;
using Json=nlohmann::json;
constexpr auto attempt_timeout=std::chrono::seconds(3);
constexpr auto retry_interval=std::chrono::seconds(4);
constexpr auto answer_grace=std::chrono::seconds(12);
struct Reply {
    std::mutex mutex;
    std::string nonce;
    bool done=false;
    std::optional<HostProbeResult> result;
    void finish(std::optional<HostProbeResult> value={}) {
        std::lock_guard lock(mutex);
        if(done)return;
        done=true;result=std::move(value);
    }
};
bool display(const std::string&value,size_t limit) {
    return !value.empty() && value.size()<=limit &&
        std::all_of(value.begin(),value.end(),[](unsigned char c){return c>=32 && c!=127;});
}
std::optional<HostProbeResult> parse(const std::string&text,const std::string&nonce) {
    if(text.size()>512)return {};
    auto j=Json::parse(text,nullptr,false);
    if(j.is_discarded() || !j.is_object() || !j.contains("secure") || !j["secure"].is_number_integer() ||
       j["secure"].get<int64_t>()!=1 || !j.contains("nonce") ||
       !j["nonce"].is_string() || j["nonce"].get<std::string>()!=nonce || !j.contains("host") || !j["host"].is_string())return {};
    HostProbeResult result;result.host_key=j["host"].get<std::string>();
    try{decode_hex(result.host_key,32);}catch(...){return {};}
    if(j.contains("room")) {
        if(!j["room"].is_string() || !j.contains("racers") || !j["racers"].is_number_unsigned() ||
           !j.contains("content") || !j["content"].is_string() || !j.contains("started") || !j["started"].is_boolean() ||
           !j.contains("spectators") || !j["spectators"].is_boolean())return result;
        auto room=j["room"].get<std::string>(),content=j["content"].get<std::string>();
        auto racers=j["racers"].get<unsigned>();
        if(!display(room,48) || content.empty() || content.size()>128 || racers>12)return result;
        result.room=std::move(room);result.content=std::move(content);result.racers=racers;
        result.started=j["started"].get<bool>();result.spectators=j["spectators"].get<bool>();result.details=true;
    }
    return result;
}
}
struct HostProbes::State {
    struct Target {
        Endpoint endpoint;
        std::shared_ptr<rtc::WebSocket> socket;
        std::shared_ptr<Reply> reply;
        Clock::time_point started{},next{},answered{};
        std::optional<HostProbeResult> last;
        unsigned failures=0;
    };
    std::vector<Target> targets;
    void start(Target&target,Clock::time_point now) {
        auto reply=std::make_shared<Reply>();reply->nonce=random_secret();
        const auto hello=Json{{"identify",1},{"nonce",reply->nonce}}.dump();
        rtc::WebSocket::Configuration config;
        config.connectionTimeout=std::chrono::milliseconds(2500);
        config.pingInterval=std::chrono::milliseconds(0);
        config.maxMessageSize=4096;
        auto socket=std::make_shared<rtc::WebSocket>(config);
        std::weak_ptr<rtc::WebSocket> weak=socket;
        socket->onOpen([weak,reply,hello] {
            auto self=weak.lock();if(!self){reply->finish();return;}
            try{self->send(hello);}catch(...){reply->finish();}
        });
        socket->onMessage([reply](rtc::message_variant data) {
            if(!std::holds_alternative<std::string>(data)){reply->finish();return;}
            {
                std::optional<HostProbeResult> parsed;
                try{parsed=parse(std::get<std::string>(data),reply->nonce);}catch(...){}
                reply->finish(std::move(parsed));
            }
        });
        socket->onClosed([reply]{reply->finish();});
        socket->onError([reply](std::string){reply->finish();});
        target.socket=socket;target.reply=reply;target.started=now;
        try{socket->open(target.endpoint.url());}
        catch(...){reply->finish();}
    }
};
HostProbes::HostProbes():state(std::make_unique<State>()){}
HostProbes::~HostProbes() {
    std::vector<std::shared_ptr<rtc::WebSocket>> closing;
    for(auto&target:state->targets)if(target.socket)closing.push_back(std::move(target.socket));
    for(auto&socket:closing){socket->resetCallbacks();socket->close();}
}
void HostProbes::update(const std::vector<Endpoint>&wanted,bool active) {
    const auto now=Clock::now();
    std::vector<std::shared_ptr<rtc::WebSocket>> closing;
    auto&targets=state->targets;
    std::vector<Endpoint> limited(wanted.begin(),wanted.begin()+std::min(wanted.size(),max_targets));
    if(active) {
        for(auto it=targets.begin();it!=targets.end();) {
            if(std::find(limited.begin(),limited.end(),it->endpoint)==limited.end()) {
                if(it->socket)closing.push_back(std::move(it->socket));
                it=targets.erase(it);
            }else ++it;
        }
        for(const auto&endpoint:limited)
            if(std::none_of(targets.begin(),targets.end(),[&](auto&t){return t.endpoint==endpoint;}))
                targets.push_back({endpoint});
        std::stable_sort(targets.begin(),targets.end(),[&](auto&a,auto&b) {
            return std::find(limited.begin(),limited.end(),a.endpoint)<std::find(limited.begin(),limited.end(),b.endpoint);
        });
    }
    for(auto&target:targets) {
        if(target.socket) {
            bool done;std::optional<HostProbeResult> result;
            {std::lock_guard lock(target.reply->mutex);done=target.reply->done;result=target.reply->result;}
            if(done || now-target.started>=attempt_timeout || !active) {
                if(result){result->endpoint=target.endpoint;target.last=std::move(result);target.answered=now;target.failures=0;}
                else if(done || now-target.started>=attempt_timeout) {if(++target.failures>=2)target.last.reset();}
                closing.push_back(std::move(target.socket));target.reply.reset();
                target.next=active?now+retry_interval:now;
            }
        }
        if(active && !target.socket && now>=target.next)state->start(target,now);
    }
    for(auto&socket:closing){socket->resetCallbacks();socket->close();}
}
std::vector<HostProbeResult> HostProbes::available() const {
    const auto now=Clock::now();std::vector<HostProbeResult> result;
    for(const auto&target:state->targets)
        if(target.last && now-target.answered<answer_grace)result.push_back(*target.last);
    return result;
}
}
