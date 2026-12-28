#pragma once
#include "online/direct_invite.hpp"
#include <memory>
#include <string>
#include <vector>
namespace racer::online {
struct HostProbeResult {
    Endpoint endpoint;
    std::string host_key,room,content;
    unsigned racers=0;
    bool details=false,started=false,spectators=false;
};
class HostProbes {
    struct State;
    std::unique_ptr<State> state;
public:
    static constexpr size_t max_targets=8;
    HostProbes();
    ~HostProbes();
    HostProbes(const HostProbes&)=delete;
    HostProbes& operator=(const HostProbes&)=delete;
    void update(const std::vector<Endpoint>& targets,bool active);
    std::vector<HostProbeResult> available() const;
};
}
