#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "online/invite_crypto.hpp"

namespace racer::online {
struct DirectoryOptions {
    std::string address="127.0.0.1";
    uint16_t port=24872;
    std::string certificate,private_key;
    std::vector<std::string> ice_servers;
    std::shared_ptr<InviteKey> host_key;
    std::string capability,owner_token;
    bool allow_address_join=false;
};
class Directory {
public:
    explicit Directory(const DirectoryOptions&);
    ~Directory();
    uint16_t port() const;
    void close_hosted_room();
    Directory(const Directory&)=delete;
    Directory& operator=(const Directory&)=delete;
private:
    struct State;
    std::shared_ptr<State> state;
};
}
