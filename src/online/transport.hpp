#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>
#include <atomic>

namespace racer::online {
constexpr unsigned max_racers=12,max_spectators=16,max_packet=16384;
constexpr unsigned protocol=3;
void validate_ice_servers(std::span<const std::string>);
struct ConnectionOptions {
    std::string directory;
    std::string name="Racer";
    std::string content;
    std::string resume_token;
    std::vector<std::string> ice_servers;
    std::string host_key,capability;
    bool discover_host=false;
    uint16_t ice_port=0;
};
struct RoomOptions {
    std::string name="Pod race";
    bool listed=true,spectators=false;
};
struct Member {
    std::string id,name;
    unsigned slot=0;
    bool spectator=false,connected=false;
};
struct Room {
    std::string code,name,content;
    unsigned racers=0;
    bool spectators=false,started=false;
};
struct Snapshot {
    bool directory_connected=false,host=false,in_room=false,started=false,connecting=false;
    bool listed=true,spectators=false;
    unsigned slot=0;
    std::string code,room_name,error,resume_token;
    std::vector<Member> members;
    std::vector<Room> rooms;
};
enum class Delivery {Reliable,Realtime};
struct Packet {unsigned sender=0;Delivery delivery=Delivery::Reliable;std::vector<uint8_t> bytes;};
class Transport {
public:
    Transport();
    ~Transport();
    Transport(const Transport&)=delete;
    Transport& operator=(const Transport&)=delete;
    void connect(const ConnectionOptions&);
    void reconnect_directory();
    void reconnect_directory_to(std::string endpoint);
    void reconnect_peer(unsigned slot);
    void create(const RoomOptions&);
    void join(std::string code,bool spectator=false);
    void join_host(bool spectator=false);
    void set_mapped_endpoint(std::string address,uint16_t port);
    void list();
    void set_started(bool);
    void set_started(bool,std::span<const Member> expected_racers);
    void allow_spectators(bool);
    void leave();
    void close();
    Snapshot snapshot() const;
    bool send(int destination,Delivery,std::span<const uint8_t>);
    bool receive(Packet&);
private:
    struct State;
    std::atomic<std::shared_ptr<State>> state;
};
}
