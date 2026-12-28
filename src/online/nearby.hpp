#pragma once
#include <memory>
#include <optional>
#include <string>
#include <vector>
namespace racer::online {
struct NearbyRoom {
    std::string name,content,invite,key;
    unsigned racers=0;
    bool spectators=false,started=false;
};
class NearbyGames {
    struct State;
    std::unique_ptr<State> state;
public:
    NearbyGames();
    ~NearbyGames();
    void publish(std::optional<NearbyRoom>);
    std::vector<NearbyRoom> rooms()const;
    void refresh();
    std::string error()const;
};
}
