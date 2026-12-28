#pragma once
#include "online/transport.hpp"
#include "online/nearby.hpp"
#include "online/host_probe.hpp"
#include <memory>
#include <optional>
namespace racer::online {
struct PlayerOptions {std::string name,content,identity;};
struct JoinedHost {Endpoint endpoint;std::string room,host;};
struct DirectStatus {
    bool hosting=false,busy=false,internet=false;
    uint16_t port=0,udp_port=0;
    std::string invite,address,connection,error;
};
class DirectSession {
    struct State;
    std::unique_ptr<State> state;
public:
    DirectSession();
    ~DirectSession();
    Transport& transport();
    void host(const PlayerOptions&,const RoomOptions&,bool map_router=true,uint16_t port=24872,bool exact_port=false);
    void join(const PlayerOptions&,const std::string&invite,bool spectator=false);
    void join_address(const PlayerOptions&,const std::string&address,bool spectator=false);
    void leave();
    void shutdown();
    void update();
    DirectStatus status()const;
    void browse();
    void refresh_nearby(bool clear_error=true);
    std::vector<NearbyRoom> nearby()const;
    std::string nearby_error()const;
    void set_public_address(std::string address);
    void refresh_invite();
    std::optional<JoinedHost> take_joined_host();
    void probe_hosts(const std::vector<Endpoint>&targets,bool active);
    std::vector<HostProbeResult> probed_hosts()const;
};
}
