#include "online/direct_invite.hpp"
#include "online/invite_crypto.hpp"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <unistd.h>
#endif
#include <mbedtls/base64.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <cstddef>
#include <charconv>
#include <stdexcept>

namespace racer::online {
namespace {
std::vector<uint8_t> address_bytes(const std::string&address) {
    std::vector<uint8_t> bytes(16);
    if(inet_pton(AF_INET,address.c_str(),bytes.data())==1)bytes.resize(4);
    else if(inet_pton(AF_INET6,address.c_str(),bytes.data())!=1)throw std::invalid_argument("The invite contains an invalid address.");
    if(std::all_of(bytes.begin(),bytes.end(),[](auto b){return b==0;}) || (bytes.size()==4 && bytes[0]>=224) || (bytes.size()==16 && bytes[0]==255))
        throw std::invalid_argument("The invite contains an unusable address.");return bytes;
}
}
std::string Endpoint::url()const {return "ws://"+(address.find(':')!=std::string::npos?"["+address+"]":address)+":"+std::to_string(port);}
Endpoint parse_host_address(std::string text) {
    const auto first=text.find_first_not_of(" \t\r\n"),last=text.find_last_not_of(" \t\r\n");
    if(first==std::string::npos || last-first>=64)throw std::invalid_argument("Enter the host's IP address, optionally followed by :port.");
    text=text.substr(first,last-first+1);Endpoint result;result.port=24872;std::string port;
    if(text.front()=='[') {
        auto end=text.find(']');if(end==std::string::npos)throw std::invalid_argument("Close the IPv6 address with ].");
        result.address=text.substr(1,end-1);
        if(end+1<text.size()) {if(text[end+1]!=':')throw std::invalid_argument("Use [IPv6]:port.");port=text.substr(end+2);if(port.empty())throw std::invalid_argument("Enter a port after the colon.");}
    }else {
        auto colon=text.find(':');
        if(colon!=std::string::npos && colon==text.rfind(':')) {result.address=text.substr(0,colon);port=text.substr(colon+1);if(port.empty())throw std::invalid_argument("Enter a port after the colon.");}
        else result.address=text;
    }
    address_bytes(result.address);
    if(!port.empty()) {
        unsigned value=0;auto [end,error]=std::from_chars(port.data(),port.data()+port.size(),value);
        if(error!=std::errc{} || end!=port.data()+port.size() || !value || value>65535)throw std::invalid_argument("Port must be between 1 and 65535.");
        result.port=uint16_t(value);
    }
    return result;
}
std::string DirectInvite::encode()const {
    if(endpoints.empty() || endpoints.size()>12)throw std::invalid_argument("No usable host address is available.");
    std::vector<uint8_t> bytes{'R','I','V',1};auto key=decode_hex(host_key,32),secret=decode_hex(capability,32);
    bytes.insert(bytes.end(),key.begin(),key.end());bytes.insert(bytes.end(),secret.begin(),secret.end());bytes.push_back(uint8_t(endpoints.size()));
    for(auto&e:endpoints) {
        auto raw=address_bytes(e.address);if(!e.port)throw std::invalid_argument("Invalid invite port.");
        bytes.push_back(uint8_t(raw.size()));bytes.insert(bytes.end(),raw.begin(),raw.end());bytes.push_back(uint8_t(e.port>>8));bytes.push_back(uint8_t(e.port));
    }
    std::string encoded((bytes.size()+2)/3*4+1,'\0');size_t size=0;
    if(mbedtls_base64_encode(reinterpret_cast<uint8_t*>(encoded.data()),encoded.size(),&size,bytes.data(),bytes.size()))throw std::runtime_error("Cannot encode invite.");
    encoded.resize(size);for(auto&c:encoded){if(c=='+')c='-';else if(c=='/')c='_';}while(!encoded.empty()&&encoded.back()=='=')encoded.pop_back();return "racer://"+encoded;
}
DirectInvite DirectInvite::decode(std::string text) {
    auto first=text.find_first_not_of(" \t\r\n"),last=text.find_last_not_of(" \t\r\n");
    if(first==std::string::npos)throw std::invalid_argument("Paste the invite shared by the host.");text=text.substr(first,last-first+1);
    if(text.size()>768 || !text.starts_with("racer://"))throw std::invalid_argument("This is not a Racer invite. Copy a new invite from the host's game.");
    text.erase(0,8);for(auto&c:text){if(c=='-')c='+';else if(c=='_')c='/';else if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')))throw std::invalid_argument("The invite is damaged or incomplete.");}
    while(text.size()%4)text+='=';std::array<uint8_t,512> bytes;size_t size=0;
    if(mbedtls_base64_decode(bytes.data(),bytes.size(),&size,reinterpret_cast<const uint8_t*>(text.data()),text.size()) || size<76 || bytes[0]!='R'||bytes[1]!='I'||bytes[2]!='V'||bytes[3]!=1)
        throw std::invalid_argument("The invite is damaged or uses an unsupported version.");
    DirectInvite result;result.host_key=encode_hex({bytes.data()+4,32});result.capability=encode_hex({bytes.data()+36,32});unsigned count=bytes[68];size_t offset=69;
    if(!count || count>12)throw std::invalid_argument("Invalid host address list.");
    for(unsigned i=0;i<count;++i) {
        if(offset>=size)throw std::invalid_argument("Incomplete invite.");unsigned length=bytes[offset++];
        if((length!=4 && length!=16) || offset+length+2>size)throw std::invalid_argument("Invalid host address.");
        char address[INET6_ADDRSTRLEN];if(!inet_ntop(length==4?AF_INET:AF_INET6,bytes.data()+offset,address,sizeof(address)))throw std::invalid_argument("Invalid host address.");
        address_bytes(address);offset+=length;unsigned port=(unsigned(bytes[offset])<<8)|bytes[offset+1];offset+=2;
        if(!port)throw std::invalid_argument("Invalid host port.");result.endpoints.push_back({address,uint16_t(port)});
    }
    if(offset!=size)throw std::invalid_argument("Unexpected data in invite.");return result;
}
bool public_address(const std::string&address) {
    try {
        auto b=address_bytes(address);
        if(b.size()==16)return (b[0]&0xe0)==0x20 && !(b[0]==0x20 && b[1]==0x01 && b[2]==0 && b[3]==0);
        return b[0]!=0 && b[0]!=10 && b[0]!=127 && !(b[0]==100 && (b[1]&0xc0)==64) &&
            !(b[0]==169 && b[1]==254) && !(b[0]==172 && b[1]>=16 && b[1]<=31) && !(b[0]==192 && b[1]==168) &&
            !(b[0]==192 && b[1]==0 && (b[2]==0 || b[2]==2)) && !(b[0]==198 && (b[1]==18 || b[1]==19)) && b[0]<224;
    }catch(...){return false;}
}
bool same_network(const std::string&address,const LocalAddress&local) {
    try {
        auto a=address_bytes(address),b=address_bytes(local.address);if(a.size()!=b.size() || !local.prefix || local.prefix>a.size()*8)return false;
        for(unsigned i=0;i<local.prefix;++i)if((a[i/8]&(0x80>>(i%8)))!=(b[i/8]&(0x80>>(i%8))))return false;return true;
    }catch(...){return false;}
}
std::vector<LocalAddress> local_addresses() {
    std::vector<LocalAddress> result;
    auto add=[&](const sockaddr*sa,unsigned prefix){
        if(!sa || (sa->sa_family!=AF_INET && sa->sa_family!=AF_INET6))return;
        bool v6=sa->sa_family==AF_INET6;const void*raw=v6?static_cast<const void*>(&reinterpret_cast<const sockaddr_in6*>(sa)->sin6_addr):static_cast<const void*>(&reinterpret_cast<const sockaddr_in*>(sa)->sin_addr);
        char address[INET6_ADDRSTRLEN];if(!inet_ntop(sa->sa_family,raw,address,sizeof(address)))return;std::string value=address;
        if(value=="::1" || value.starts_with("127.") || value.starts_with("169.254.") || (v6 && !public_address(value) && !value.starts_with("fc") && !value.starts_with("fd")))return;
        if(std::none_of(result.begin(),result.end(),[&](auto&a){return a.address==value;}))result.push_back({value,prefix,v6});
    };
#ifdef _WIN32
    WSADATA data;WSAStartup(MAKEWORD(2,2),&data);
    ULONG size=16384;std::vector<uint8_t> buffer(size);ULONG status=GetAdaptersAddresses(AF_UNSPEC,GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER,nullptr,reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()),&size);
    if(status==ERROR_BUFFER_OVERFLOW){buffer.resize(size);status=GetAdaptersAddresses(AF_UNSPEC,GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER,nullptr,reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()),&size);}
    if(status==NO_ERROR)for(auto*a=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());a;a=a->Next)if(a->OperStatus==IfOperStatusUp && a->IfType!=IF_TYPE_SOFTWARE_LOOPBACK)
        for(auto*u=a->FirstUnicastAddress;u;u=u->Next)add(u->Address.lpSockaddr,u->OnLinkPrefixLength);
    WSACleanup();
#else
    ifaddrs*list=nullptr;if(getifaddrs(&list)==0){for(auto*a=list;a;a=a->ifa_next)if(a->ifa_addr && a->ifa_netmask && (a->ifa_flags&IFF_UP) && !(a->ifa_flags&IFF_LOOPBACK)) {
        auto family=a->ifa_addr->sa_family;const uint8_t*mask=family==AF_INET?reinterpret_cast<const uint8_t*>(&reinterpret_cast<sockaddr_in*>(a->ifa_netmask)->sin_addr):family==AF_INET6?reinterpret_cast<const uint8_t*>(&reinterpret_cast<sockaddr_in6*>(a->ifa_netmask)->sin6_addr):nullptr;
        if(!mask)continue;unsigned prefix=0;for(unsigned i=0;i<(family==AF_INET?4u:16u);++i)for(unsigned bit=0;bit<8;++bit)if(mask[i]&(0x80>>bit))++prefix;add(a->ifa_addr,prefix);
    }freeifaddrs(list);}
#endif
    return result;
}
namespace {
#ifdef _WIN32
template<class Table> bool table_port_available(uint16_t port,ULONG family,bool udp) {
    ULONG size=65536,status=ERROR_INSUFFICIENT_BUFFER;std::vector<uint8_t> buffer;
    for(unsigned attempt=0;attempt<3 && status==ERROR_INSUFFICIENT_BUFFER;++attempt) {
        if(size>16*1024*1024)throw std::runtime_error("Could not read local network port usage.");
        buffer.resize(size);
        status=udp?GetExtendedUdpTable(buffer.data(),&size,FALSE,family,UDP_TABLE_OWNER_PID,0):
            GetExtendedTcpTable(buffer.data(),&size,FALSE,family,TCP_TABLE_OWNER_PID_LISTENER,0);
    }
    if(status!=NO_ERROR)throw std::runtime_error("Could not read local network port usage.");
    auto *table=reinterpret_cast<const Table*>(buffer.data());
    if(table->dwNumEntries>(buffer.size()-offsetof(Table,table))/sizeof(table->table[0]))
        throw std::runtime_error("Invalid local network port table.");
    for(DWORD i=0;i<table->dwNumEntries;++i)
        if(ntohs(u_short(table->table[i].dwLocalPort))==port)return false;
    return true;
}
#else
bool native_port_available(uint16_t port,bool udp) {
    bool available=true;
    for(int family:{AF_INET6,AF_INET}) {
        auto handle=::socket(family,udp?SOCK_DGRAM:SOCK_STREAM,udp?IPPROTO_UDP:IPPROTO_TCP);
        if(handle<0){if(family==AF_INET)available=false;continue;}
        const int enabled=1;
        if(!udp && setsockopt(handle,SOL_SOCKET,SO_REUSEADDR,&enabled,sizeof(enabled)))available=false;
        if(family==AF_INET6) {
            if(setsockopt(handle,IPPROTO_IPV6,IPV6_V6ONLY,&enabled,sizeof(enabled)))available=false;
            sockaddr_in6 address{};address.sin6_family=AF_INET6;address.sin6_port=htons(port);
            if(::bind(handle,reinterpret_cast<const sockaddr*>(&address),sizeof(address)))available=false;
        }else {
            sockaddr_in address{};address.sin_family=AF_INET;address.sin_port=htons(port);address.sin_addr.s_addr=INADDR_ANY;
            if(::bind(handle,reinterpret_cast<const sockaddr*>(&address),sizeof(address)))available=false;
        }
        if(available && !udp && ::listen(handle,1))available=false;
        close(handle);
        if(!available)break;
    }
    return available;
}
#endif
}
bool stream_port_available(uint16_t port) {
#ifdef _WIN32
    return table_port_available<MIB_TCPTABLE_OWNER_PID>(port,AF_INET,false) &&
        table_port_available<MIB_TCP6TABLE_OWNER_PID>(port,AF_INET6,false);
#else
    return native_port_available(port,false);
#endif
}
bool datagram_port_available(uint16_t port) {
#ifdef _WIN32
    return table_port_available<MIB_UDPTABLE_OWNER_PID>(port,AF_INET,true) &&
        table_port_available<MIB_UDP6TABLE_OWNER_PID>(port,AF_INET6,true);
#else
    return native_port_available(port,true);
#endif
}
}
