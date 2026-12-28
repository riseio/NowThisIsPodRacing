#include "online/nearby.hpp"
#include "online/direct_invite.hpp"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
using SOCKET=int;
#define INVALID_SOCKET (-1)
#define closesocket close
#endif
#include <nlohmann/json.hpp>
#include <array>
#include <atomic>
#include <chrono>
#include <map>
#include <mutex>
#include <thread>

namespace racer::online {
using Json=nlohmann::json;
using Clock=std::chrono::steady_clock;
namespace {
constexpr uint16_t port=24871;
constexpr const char*group="239.255.64.64";
struct Socket {SOCKET value=INVALID_SOCKET;~Socket(){if(value!=INVALID_SOCKET)closesocket(value);}};
sockaddr_in address(const char*host,uint16_t number) {sockaddr_in result{};result.sin_family=AF_INET;result.sin_port=htons(number);inet_pton(AF_INET,host,&result.sin_addr);return result;}
void send(SOCKET socket,const sockaddr_in&to,const std::string&bytes) {sendto(socket,bytes.data(),int(bytes.size()),0,reinterpret_cast<const sockaddr*>(&to),sizeof(to));}
}
struct NearbyGames::State {
    mutable std::mutex mutex;
    std::optional<NearbyRoom> advertised;
    struct Entry{NearbyRoom room;Clock::time_point seen;};
    std::map<std::string,Entry> discovered;
    std::atomic<bool> requested{true};
    std::string failure;
    std::jthread worker;
    State():worker([this](std::stop_token stop){run(stop);}){}
    ~State(){worker.request_stop();worker.join();}
    void run(std::stop_token stop) {
#ifdef _WIN32
        WSADATA data;if(WSAStartup(MAKEWORD(2,2),&data)) {std::lock_guard lock(mutex);failure="Nearby discovery is unavailable on this network. You can still join by invite.";return;}
        struct Cleanup{~Cleanup(){WSACleanup();}}cleanup;
#endif
        Socket listener,query;listener.value=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);query.value=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
        if(listener.value==INVALID_SOCKET || query.value==INVALID_SOCKET) {
            std::lock_guard lock(mutex);failure="Nearby discovery is unavailable on this network. You can still join by invite.";return;
        }
        int reuse=1;setsockopt(listener.value,SOL_SOCKET,SO_REUSEADDR,reinterpret_cast<const char*>(&reuse),sizeof(reuse));
        auto bind_address=address("0.0.0.0",port),query_address=address("0.0.0.0",0);
        if(bind(listener.value,reinterpret_cast<sockaddr*>(&bind_address),sizeof(bind_address)) || bind(query.value,reinterpret_cast<sockaddr*>(&query_address),sizeof(query_address))) {
            std::lock_guard lock(mutex);failure="Nearby discovery is unavailable on this network. You can still join by invite.";return;
        }
        unsigned char ttl=1;setsockopt(query.value,IPPROTO_IP,IP_MULTICAST_TTL,reinterpret_cast<const char*>(&ttl),sizeof(ttl));
        auto destination=address(group,port);auto next_query=Clock::time_point{},next_interfaces=Clock::time_point{},next_response=Clock::time_point{};
        std::vector<LocalAddress> interfaces;
        while(!stop.stop_requested()) {
            auto now=Clock::now();
            if(now>=next_interfaces) {
                next_interfaces=now+std::chrono::seconds(10);auto current=local_addresses();
                for(auto&local:current)if(!local.ipv6 && std::none_of(interfaces.begin(),interfaces.end(),[&](auto&a){return a.address==local.address;})) {
                    ip_mreq request{};inet_pton(AF_INET,group,&request.imr_multiaddr);inet_pton(AF_INET,local.address.c_str(),&request.imr_interface);
                    setsockopt(listener.value,IPPROTO_IP,IP_ADD_MEMBERSHIP,reinterpret_cast<const char*>(&request),sizeof(request));
                }
                interfaces=std::move(current);
            }
            if(requested.exchange(false) || now>=next_query) {
                next_query=now+std::chrono::seconds(3);
                for(auto&local:interfaces)if(!local.ipv6) {in_addr source{};inet_pton(AF_INET,local.address.c_str(),&source);
                    setsockopt(query.value,IPPROTO_IP,IP_MULTICAST_IF,reinterpret_cast<const char*>(&source),sizeof(source));send(query.value,destination,"RACER-DISCOVER/1");}
            }
            fd_set read;FD_ZERO(&read);FD_SET(listener.value,&read);FD_SET(query.value,&read);timeval timeout{0,100000};
            if(select(int(std::max(listener.value,query.value))+1,&read,nullptr,nullptr,&timeout)>0)for(auto socket:{listener.value,query.value})if(FD_ISSET(socket,&read)) {
                std::array<char,2049> buffer;auto from=address("0.0.0.0",0);
#ifdef _WIN32
                int length=sizeof(from);
#else
                socklen_t length=sizeof(from);
#endif
                int count=recvfrom(socket,buffer.data(),int(buffer.size()),0,reinterpret_cast<sockaddr*>(&from),&length);
                if(count<=0 || count>2048)continue;char source[INET_ADDRSTRLEN];inet_ntop(AF_INET,&from.sin_addr,source,sizeof(source));
                if(std::none_of(interfaces.begin(),interfaces.end(),[&](auto&a){return same_network(source,a);}))continue;
                std::string bytes(buffer.data(),count);
                try {
                    if(socket==listener.value) {
                        if(bytes!="RACER-DISCOVER/1" || now<next_response)continue;
                        std::optional<NearbyRoom> room;{std::lock_guard lock(mutex);room=advertised;}if(!room)continue;
                        next_response=now+std::chrono::milliseconds(50);
                        auto invite=DirectInvite::decode(room->invite);
                        auto port=invite.endpoints.front().port;
                        Json reply={{"racer",1},{"name",room->name},{"content",room->content},{"key",invite.host_key},{"capability",invite.capability},
                            {"port",port},{"racers",room->racers},{"spectators",room->spectators},{"started",room->started}};send(listener.value,from,reply.dump());
                    }else {
                        auto j=Json::parse(bytes);if(j.at("racer")!=1)continue;
                        NearbyRoom room{j.at("name"),j.at("content"),"",j.at("key"),j.at("racers"),j.at("spectators"),j.at("started")};
                        auto endpoint=j.at("port").get<unsigned>();if(room.name.size()>48 || room.content.size()>128 || room.racers>12 || !endpoint || endpoint>65535)continue;
                        DirectInvite invite{room.key,j.at("capability"),{{source,uint16_t(endpoint)}}};room.invite=invite.encode();
                        std::lock_guard lock(mutex);if(advertised && advertised->key==room.key)continue;
                        auto key=room.key;
                        if(discovered.size()<64 || discovered.contains(key))discovered.insert_or_assign(std::move(key),Entry{std::move(room),now});
                    }
                }catch(...){ }
            }
            std::lock_guard lock(mutex);std::erase_if(discovered,[&](auto&pair){return now-pair.second.seen>std::chrono::seconds(8);});
        }
    }
};
NearbyGames::NearbyGames():state(std::make_unique<State>()){}
NearbyGames::~NearbyGames()=default;
void NearbyGames::publish(std::optional<NearbyRoom>room){std::lock_guard lock(state->mutex);state->advertised=std::move(room);}
void NearbyGames::refresh(){state->requested=true;}
std::vector<NearbyRoom> NearbyGames::rooms()const {std::lock_guard lock(state->mutex);std::vector<NearbyRoom> result;for(auto&[key,entry]:state->discovered)result.push_back(entry.room);return result;}
std::string NearbyGames::error()const {std::lock_guard lock(state->mutex);return state->failure;}
}
