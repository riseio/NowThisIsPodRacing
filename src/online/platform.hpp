#pragma once
#include "online/transport.hpp"
#include "online/direct.hpp"
#include <vector>
namespace racer::online {
Transport& platform_transport();
DirectSession& platform_session();
void initialize_online_options();
void request_settings();
void update_frontend();
bool queue_connection_request(unsigned command,unsigned flags,std::string text);
bool queue_roster_lock(std::vector<Member> racers);
void queue_peer_reconnect(unsigned slot);
std::vector<unsigned char> connection_status();
}
