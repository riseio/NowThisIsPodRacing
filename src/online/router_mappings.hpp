#pragma once
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace racer::online {
struct MappedEndpoint {std::string address;uint16_t port;};
class MappingRuntime;
std::shared_ptr<MappingRuntime> mapping_runtime();
void service_mappings(const std::shared_ptr<MappingRuntime>&);
class RouterMappings {
    std::shared_ptr<MappingRuntime> runtime;
    uint16_t port;
    int slot=-1;
    uint64_t generation=0;
    std::chrono::steady_clock::time_point acquired{};
    std::chrono::steady_clock::time_point unavailable{};
    bool resolved=false;
    struct Confirmed {std::optional<MappedEndpoint> endpoint;std::chrono::steady_clock::time_point at{};};
    mutable Confirmed confirmed[2];
    std::optional<MappedEndpoint> sticky(bool udp)const;
public:
    RouterMappings(std::shared_ptr<MappingRuntime>,uint16_t);
    ~RouterMappings();
    RouterMappings(const RouterMappings&)=delete;
    RouterMappings& operator=(const RouterMappings&)=delete;
    void update();
    bool waiting()const{return slot<0;}
    std::optional<MappedEndpoint> tcp()const;
    std::optional<MappedEndpoint> udp()const;
    bool pending()const;
};
}
