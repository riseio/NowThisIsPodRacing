#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace racer::online {
void initialize_network_crypto();
std::string random_secret();
std::string encode_hex(std::span<const uint8_t>);
std::vector<uint8_t> decode_hex(const std::string&, size_t expected);

class InviteKey {
    uint32_t key=0;
public:
    InviteKey();
    ~InviteKey();
    InviteKey(const InviteKey&)=delete;
    InviteKey& operator=(const InviteKey&)=delete;
    std::string public_key() const;
    std::vector<uint8_t> agree(const std::string&) const;
};
class InviteCipher {
    std::array<uint8_t,32> send_key{},receive_key{};
    std::array<uint8_t,4> send_prefix{},receive_prefix{};
    uint64_t sent=0,received=0;
public:
    InviteCipher(const InviteKey&, const std::string&remote_key,
        const std::string&host_key,const std::string&client_key,
        const std::string&nonce,const std::string&capability,bool host);
    ~InviteCipher();
    std::vector<uint8_t> seal(std::string_view);
    std::string open(std::span<const uint8_t>);
};
std::string invite_proof(const std::string&capability,const std::string&host_key,
    const std::string&client_key,const std::string&nonce);
std::string connection_nonce(const std::string&client_nonce,const std::string&host_nonce);
bool same_secret(std::string_view,std::string_view);
}
