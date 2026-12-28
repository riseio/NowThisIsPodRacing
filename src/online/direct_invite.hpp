#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace racer::online {
struct Endpoint {
    std::string address;
    uint16_t port=0;
    std::string url() const;
    bool operator==(const Endpoint&)const=default;
};
struct DirectInvite {
    std::string host_key,capability;
    std::vector<Endpoint> endpoints;
    std::string encode() const;
    static DirectInvite decode(std::string);
};
struct LocalAddress {std::string address;unsigned prefix=0;bool ipv6=false;};
std::vector<LocalAddress> local_addresses();
bool public_address(const std::string&);
bool same_network(const std::string&,const LocalAddress&);
bool datagram_port_available(uint16_t);
bool stream_port_available(uint16_t);
Endpoint parse_host_address(std::string);
}
