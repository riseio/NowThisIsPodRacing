#include "online/invite_crypto.hpp"
#include <psa/crypto.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/threading.h>
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>
#include <mutex>
#include <new>

namespace racer::online {
namespace {
void check(psa_status_t result) {if(result!=PSA_SUCCESS) throw std::runtime_error("Secure invitation handshake failed.");}
struct Key {
    psa_key_id_t value=0;
    Key()=default;
    Key(const Key&)=delete;
    Key(Key&&other) noexcept:value(std::exchange(other.value,0)){}
    ~Key(){if(value) psa_destroy_key(value);}
};
Key symmetric(std::span<const uint8_t> bytes,psa_key_type_t type,psa_algorithm_t algorithm,psa_key_usage_t usage) {
    Key key;auto a=psa_key_attributes_init();psa_set_key_type(&a,type);psa_set_key_bits(&a,bytes.size()*8);
    psa_set_key_algorithm(&a,algorithm);psa_set_key_usage_flags(&a,usage);
    check(psa_import_key(&a,bytes.data(),bytes.size(),&key.value));return key;
}
std::string transcript(const std::string&host,const std::string&client,const std::string&nonce) {
    decode_hex(host,32);decode_hex(client,32);decode_hex(nonce,32);
    return "racer.direct.signaling.v1/"+host+"/"+client+"/"+nonce;
}
std::array<uint8_t,12> iv(const std::array<uint8_t,4>&prefix,uint64_t sequence) {
    std::array<uint8_t,12> result;std::copy(prefix.begin(),prefix.end(),result.begin());
    for(unsigned i=0;i<8;++i) result[4+i]=uint8_t(sequence>>(56-8*i));return result;
}
}
void initialize_network_crypto() {
    static std::once_flag once;
    std::call_once(once,[]{
        mbedtls_threading_set_alt(
            [](mbedtls_threading_mutex_t*m){try{m->handle=new std::mutex;}catch(...){m->handle=nullptr;}},
            [](mbedtls_threading_mutex_t*m){delete static_cast<std::mutex*>(m->handle);m->handle=nullptr;},
            [](mbedtls_threading_mutex_t*m)->int{if(!m->handle)return MBEDTLS_ERR_THREADING_BAD_INPUT_DATA;try{static_cast<std::mutex*>(m->handle)->lock();return 0;}catch(...){return MBEDTLS_ERR_THREADING_MUTEX_ERROR;}},
            [](mbedtls_threading_mutex_t*m)->int{if(!m->handle)return MBEDTLS_ERR_THREADING_BAD_INPUT_DATA;try{static_cast<std::mutex*>(m->handle)->unlock();return 0;}catch(...){return MBEDTLS_ERR_THREADING_MUTEX_ERROR;}});
        check(psa_crypto_init());
    });
}
std::string encode_hex(std::span<const uint8_t> bytes) {
    std::string result;result.reserve(bytes.size()*2);
    for(auto b:bytes){result+="0123456789abcdef"[b>>4];result+="0123456789abcdef"[b&15];}return result;
}
std::vector<uint8_t> decode_hex(const std::string&text,size_t expected) {
    if(text.size()!=expected*2) throw std::invalid_argument("Invalid invitation key.");
    auto digit=[](char c)->unsigned {if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;throw std::invalid_argument("Invalid invitation key.");};
    std::vector<uint8_t> result(expected);for(size_t i=0;i<expected;++i)result[i]=uint8_t((digit(text[i*2])<<4)|digit(text[i*2+1]));return result;
}
std::string random_secret() {
    initialize_network_crypto();std::array<uint8_t,32> bytes;check(psa_generate_random(bytes.data(),bytes.size()));return encode_hex(bytes);
}
InviteKey::InviteKey() {
    initialize_network_crypto();auto a=psa_key_attributes_init();
    psa_set_key_type(&a,PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_MONTGOMERY));psa_set_key_bits(&a,255);
    psa_set_key_usage_flags(&a,PSA_KEY_USAGE_DERIVE);psa_set_key_algorithm(&a,PSA_ALG_ECDH);check(psa_generate_key(&a,&key));
}
InviteKey::~InviteKey(){if(key)psa_destroy_key(key);}
std::string InviteKey::public_key() const {
    std::array<uint8_t,32> bytes;size_t size=0;check(psa_export_public_key(key,bytes.data(),bytes.size(),&size));
    if(size!=bytes.size())throw std::runtime_error("Invalid host identity.");return encode_hex(bytes);
}
std::vector<uint8_t> InviteKey::agree(const std::string&remote) const {
    auto bytes=decode_hex(remote,32);std::vector<uint8_t> secret(32);size_t size=0;
    check(psa_raw_key_agreement(PSA_ALG_ECDH,key,bytes.data(),bytes.size(),secret.data(),secret.size(),&size));
    if(size!=32 || std::all_of(secret.begin(),secret.end(),[](auto b){return b==0;}))throw std::runtime_error("Invalid peer identity.");return secret;
}
std::string invite_proof(const std::string&capability,const std::string&host,const std::string&client,const std::string&nonce) {
    auto bytes=decode_hex(capability,32);auto key=symmetric(bytes,PSA_KEY_TYPE_HMAC,PSA_ALG_HMAC(PSA_ALG_SHA_256),PSA_KEY_USAGE_SIGN_MESSAGE);
    auto data=transcript(host,client,nonce);std::array<uint8_t,32> mac;size_t size=0;
    check(psa_mac_compute(key.value,PSA_ALG_HMAC(PSA_ALG_SHA_256),reinterpret_cast<const uint8_t*>(data.data()),data.size(),mac.data(),mac.size(),&size));return encode_hex(mac);
}
bool same_secret(std::string_view a,std::string_view b) {
    if(a.size()!=b.size())return false;unsigned difference=0;for(size_t i=0;i<a.size();++i)difference|=uint8_t(a[i])^uint8_t(b[i]);return difference==0;
}
std::string connection_nonce(const std::string&client,const std::string&host) {
    auto bytes=decode_hex(client+host,64);std::array<uint8_t,32> result;size_t size=0;
    check(psa_hash_compute(PSA_ALG_SHA_256,bytes.data(),bytes.size(),result.data(),result.size(),&size));return encode_hex(result);
}
InviteCipher::InviteCipher(const InviteKey&local,const std::string&remote,const std::string&host_key,
    const std::string&client_key,const std::string&nonce,const std::string&capability,bool host) {
    auto secret=local.agree(remote),salt=decode_hex(capability,32);auto info=transcript(host_key,client_key,nonce);
    psa_key_derivation_operation_t op=PSA_KEY_DERIVATION_OPERATION_INIT;std::array<uint8_t,72> material;
    try {
        check(psa_key_derivation_setup(&op,PSA_ALG_HKDF(PSA_ALG_SHA_256)));
        check(psa_key_derivation_input_bytes(&op,PSA_KEY_DERIVATION_INPUT_SALT,salt.data(),salt.size()));
        check(psa_key_derivation_input_bytes(&op,PSA_KEY_DERIVATION_INPUT_SECRET,secret.data(),secret.size()));
        check(psa_key_derivation_input_bytes(&op,PSA_KEY_DERIVATION_INPUT_INFO,reinterpret_cast<const uint8_t*>(info.data()),info.size()));
        check(psa_key_derivation_output_bytes(&op,material.data(),material.size()));
    }catch(...){psa_key_derivation_abort(&op);mbedtls_platform_zeroize(secret.data(),secret.size());throw;}
    psa_key_derivation_abort(&op);mbedtls_platform_zeroize(secret.data(),secret.size());
    std::copy_n(material.begin()+(host?0:32),32,send_key.begin());std::copy_n(material.begin()+(host?32:0),32,receive_key.begin());
    std::copy_n(material.begin()+(host?64:68),4,send_prefix.begin());std::copy_n(material.begin()+(host?68:64),4,receive_prefix.begin());
    mbedtls_platform_zeroize(material.data(),material.size());
}
InviteCipher::~InviteCipher(){mbedtls_platform_zeroize(send_key.data(),send_key.size());mbedtls_platform_zeroize(receive_key.data(),receive_key.size());}
std::vector<uint8_t> InviteCipher::seal(std::string_view text) {
    if(text.size()>65536 || sent==std::numeric_limits<uint64_t>::max())throw std::runtime_error("Invalid secure message size.");
    std::vector<uint8_t> result(9+text.size()+16);result[0]=1;for(unsigned i=0;i<8;++i)result[1+i]=uint8_t(sent>>(56-i*8));
    auto nonce=iv(send_prefix,sent);auto key=symmetric(send_key,PSA_KEY_TYPE_AES,PSA_ALG_GCM,PSA_KEY_USAGE_ENCRYPT);size_t size=0;
    check(psa_aead_encrypt(key.value,PSA_ALG_GCM,nonce.data(),nonce.size(),result.data(),9,reinterpret_cast<const uint8_t*>(text.data()),text.size(),result.data()+9,result.size()-9,&size));++sent;result.resize(9+size);return result;
}
std::string InviteCipher::open(std::span<const uint8_t> bytes) {
    if(bytes.size()<25 || bytes.size()>65561 || bytes[0]!=1)throw std::runtime_error("Invalid encrypted host message.");
    uint64_t sequence=0;for(unsigned i=0;i<8;++i)sequence=(sequence<<8)|bytes[1+i];
    if(sequence!=received || received==std::numeric_limits<uint64_t>::max())throw std::runtime_error("Secure host message was replayed or reordered.");
    auto nonce=iv(receive_prefix,received);auto key=symmetric(receive_key,PSA_KEY_TYPE_AES,PSA_ALG_GCM,PSA_KEY_USAGE_DECRYPT);
    std::string result(bytes.size()-25,'\0');size_t size=0;
    check(psa_aead_decrypt(key.value,PSA_ALG_GCM,nonce.data(),nonce.size(),bytes.data(),9,bytes.data()+9,bytes.size()-9,reinterpret_cast<uint8_t*>(result.data()),result.size(),&size));++received;result.resize(size);return result;
}
}
