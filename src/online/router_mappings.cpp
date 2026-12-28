#include "online/router_mappings.hpp"
#include <plum/plum.h>
#include <array>
#include <chrono>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace racer::online {
class MappingRuntime {
    struct Lease {uint16_t port=0;int tcp=-1,udp=-1;bool retired=false,deferred=false;};
    std::array<Lease,64> leases{};
    std::mutex mutex;
    uint64_t generation=1;
    static bool negotiating(int id) {
        plum_state_t state;
        return id>=0 && !plum_query_mapping(id,&state,nullptr) && state==PLUM_STATE_PENDING;
    }
    static void destroy(int id){if(id>=0)plum_destroy_mapping(id);}
    static bool gone(int id) {
        if(id<0)return true;
        plum_state_t state;
        int result=plum_query_mapping(id,&state,nullptr);
        return result==PLUM_ERR_NOT_AVAIL || (result==PLUM_ERR_SUCCESS && state==PLUM_STATE_DESTROYED);
    }
    void reap() {
        for(auto&lease:leases)if(lease.retired) {
            if(lease.deferred && !negotiating(lease.tcp) && !negotiating(lease.udp)) {
                destroy(lease.tcp);destroy(lease.udp);lease.deferred=false;
            }
            if(lease.deferred)continue;
            if(gone(lease.tcp))lease.tcp=-1;
            if(gone(lease.udp))lease.udp=-1;
            if(lease.tcp<0 && lease.udp<0)lease={};
        }
    }
public:
    MappingRuntime() {
        plum_config_t config{};config.log_level=PLUM_LOG_LEVEL_NONE;config.discover_timeout=4000;config.mapping_timeout=4000;config.recheck_period=15000;
        if(plum_init(&config))throw std::runtime_error("Automatic router setup is unavailable.");
    }
    ~MappingRuntime() {
        auto until=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        for(;;) {
            reap();bool pending=false;for(auto&lease:leases)pending|=lease.port!=0;
            if(!pending || std::chrono::steady_clock::now()>=until)break;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        plum_cleanup();
    }
    int acquire(uint16_t port) {
        std::lock_guard lock(mutex);reap();
        for(auto&lease:leases)if(lease.port==port)return -1;
        for(unsigned i=0;i<leases.size();++i)if(!leases[i].port) {
            auto&lease=leases[i];lease.port=port;
            plum_mapping_t mapping{};mapping.protocol=PLUM_IP_PROTOCOL_TCP;mapping.internal_port=port;mapping.external_port=port;
            lease.tcp=plum_create_mapping(&mapping,nullptr);
            mapping.protocol=PLUM_IP_PROTOCOL_UDP;mapping.internal_port=uint16_t(port+1);mapping.external_port=uint16_t(port+1);
            lease.udp=plum_create_mapping(&mapping,nullptr);
            return int(i);
        }
        return -1;
    }
    void retire(int slot,uint64_t owner) {
        std::lock_guard lock(mutex);if(owner!=generation)return;auto&lease=leases.at(slot);
        lease.retired=true;
        if(negotiating(lease.tcp) || negotiating(lease.udp)) {lease.deferred=true;return;}
        destroy(lease.tcp);destroy(lease.udp);
    }
    uint64_t current_generation(){std::lock_guard lock(mutex);return generation;}
    void service(){std::lock_guard lock(mutex);reap();}
    bool lost(int slot,uint64_t owner) {
        std::lock_guard lock(mutex);if(owner!=generation)return true;
        auto&lease=leases.at(slot);
        return !lease.retired && gone(lease.tcp) && gone(lease.udp);
    }
    void restart() {
        std::lock_guard lock(mutex);
        plum_cleanup();
        leases={};++generation;
        plum_config_t config{};config.log_level=PLUM_LOG_LEVEL_NONE;config.discover_timeout=4000;config.mapping_timeout=4000;config.recheck_period=15000;
        if(plum_init(&config))throw std::runtime_error("Automatic router setup is unavailable.");
    }
    bool pending(int slot,uint64_t owner) {
        std::lock_guard lock(mutex);if(owner!=generation)return true;auto&lease=leases.at(slot);
        return negotiating(lease.tcp) || negotiating(lease.udp);
    }
    std::optional<MappedEndpoint> query(int slot,bool udp,uint64_t owner) {
        std::lock_guard lock(mutex);if(owner!=generation)return {};
        auto&lease=leases.at(slot);int id=udp?lease.udp:lease.tcp;
        plum_state_t state;plum_mapping_t mapping{};
        if(id>=0 && !plum_query_mapping(id,&state,&mapping) && state==PLUM_STATE_SUCCESS)
            return MappedEndpoint{mapping.external_host,mapping.external_port};
        return {};
    }
};
std::shared_ptr<MappingRuntime> mapping_runtime() {
    static std::mutex mutex;static std::weak_ptr<MappingRuntime> current;
    std::lock_guard lock(mutex);auto result=current.lock();
    if(!result){result=std::make_shared<MappingRuntime>();current=result;}
    return result;
}
RouterMappings::RouterMappings(std::shared_ptr<MappingRuntime> context,uint16_t port):runtime(std::move(context)),port(port) {
    if(!port || port==65535)throw std::invalid_argument("Invalid router port pair.");
    update();
}
RouterMappings::~RouterMappings(){if(slot>=0)runtime->retire(slot,generation);}
void service_mappings(const std::shared_ptr<MappingRuntime>&runtime){if(runtime)runtime->service();}
void RouterMappings::update() {
    auto now=std::chrono::steady_clock::now();
    if(slot>=0 && !resolved && !runtime->pending(slot,generation))resolved=true;
    bool stuck=slot>=0 && !resolved && now-acquired>std::chrono::seconds(45);
    if(slot>=0 && (stuck || runtime->lost(slot,generation))) {
        if(generation==runtime->current_generation())runtime->restart();
        slot=-1;confirmed[0]={};confirmed[1]={};
    }
    if(slot<0) {
        generation=runtime->current_generation();slot=runtime->acquire(port);
        acquired=now;resolved=false;
        if(slot>=0) unavailable={};
        else if(unavailable==std::chrono::steady_clock::time_point{}) unavailable=now;
        else if(now-unavailable>std::chrono::seconds(45)) {
            if(generation==runtime->current_generation())runtime->restart();
            unavailable={};generation=runtime->current_generation();slot=runtime->acquire(port);
        }
    }
}
std::optional<MappedEndpoint> RouterMappings::sticky(bool udp)const {
    auto now=std::chrono::steady_clock::now();auto&memory=confirmed[udp?1:0];
    auto live=slot<0?std::nullopt:runtime->query(slot,udp,generation);
    if(live){memory={live,now};return live;}
    if(memory.endpoint && now-memory.at<std::chrono::seconds(90))return memory.endpoint;
    memory={};return std::nullopt;
}
std::optional<MappedEndpoint> RouterMappings::tcp()const{return sticky(false);}
std::optional<MappedEndpoint> RouterMappings::udp()const{return sticky(true);}
bool RouterMappings::pending()const{return slot<0 || runtime->pending(slot,generation);}
}
