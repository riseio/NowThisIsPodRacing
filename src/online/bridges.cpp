#include "online/platform.hpp"
#include "recomp.h"
#include "librecomp/addresses.hpp"
#include "librecomp/helpers.hpp"
#include <algorithm>
#include <array>
#include <mutex>
#include <charconv>
#include <cstdio>
#include "../../patches/online_connection.h"

namespace racer::online {
DirectSession& platform_session() {static DirectSession session;return session;}
Transport& platform_transport() {return platform_session().transport();}
}
namespace {
bool valid(uint32_t address,unsigned size) {
    unsigned offset=address&0x1FFFFFFFu;
    return (address&0xE0000000u)==0x80000000u && size && size<=32768 &&
        offset<recomp::mem_size && size<=recomp::mem_size-offset;
}
void put_text(uint8_t*rdram,uint32_t output,unsigned offset,unsigned capacity,const std::string&text) {
    unsigned n=0;for(unsigned char c:text) {
        if(n+1>=capacity) break;
        if(c>=32 && c!=127 && c!='~') MEM_B(offset+n++,(gpr)int32_t(output))=c;
    }
    MEM_B(offset+n,(gpr)int32_t(output))=0;
}
}
extern "C" void recomp_racer_network_status(uint8_t*rdram,recomp_context*context) {
    uint32_t out=_arg<0,uint32_t>(rdram,context);unsigned capacity=_arg<1,unsigned>(rdram,context);
    constexpr unsigned size=24+128+28*72;
    if(capacity<size || !valid(out,size)) {_return(context,-2);return;}
    auto s=racer::online::platform_transport().snapshot();
    for(unsigned i=0;i<size;++i) MEM_B(i,(gpr)int32_t(out))=0;
    MEM_W(0,(gpr)int32_t(out))=0x524E5331u;
    MEM_W(4,(gpr)int32_t(out))=(s.directory_connected?1:0)|(s.in_room?2:0)|(s.host?4:0)|(s.started?8:0);
    MEM_W(8,(gpr)int32_t(out))=s.slot;
    unsigned count=unsigned(std::min<size_t>(s.members.size(),28));MEM_W(12,(gpr)int32_t(out))=count;
    put_text(rdram,out,16,8,s.code);put_text(rdram,out,24,128,s.error);
    for(unsigned i=0;i<count;++i) {
        const auto&m=s.members[i];unsigned offset=152+i*72;
        MEM_W(offset,(gpr)int32_t(out))=m.slot;
        MEM_W(offset+4,(gpr)int32_t(out))=(m.spectator?1:0)|(m.connected?2:0);
        for(unsigned word=0;word<2;++word) {
            unsigned id=0;
            if(m.id.size()==16) std::from_chars(m.id.data()+word*8,m.id.data()+word*8+8,id,16);
            MEM_W(offset+8+word*4,(gpr)int32_t(out))=id;
        }
        put_text(rdram,out,offset+16,49,m.name);
    }
    _return(context,int(size));
}
extern "C" void recomp_racer_network_send(uint8_t*rdram,recomp_context*context) {
    int destination=_arg<0,int>(rdram,context);unsigned reliable=_arg<1,unsigned>(rdram,context);
    uint32_t input=_arg<2,uint32_t>(rdram,context);unsigned size=_arg<3,unsigned>(rdram,context);
    if(size>racer::online::max_packet || reliable>1 || !valid(input,size)) {_return(context,-2);return;}
    std::array<uint8_t,racer::online::max_packet> bytes;
    for(unsigned i=0;i<size;++i) bytes[i]=MEM_BU(i,(gpr)int32_t(input));
    bool sent=racer::online::platform_transport().send(destination,reliable?racer::online::Delivery::Reliable:racer::online::Delivery::Realtime,
        std::span<const uint8_t>(bytes.data(),size));_return(context,sent?1:0);
}
extern "C" void recomp_racer_network_receive(uint8_t*rdram,recomp_context*context) {
    uint32_t output=_arg<0,uint32_t>(rdram,context);unsigned capacity=_arg<1,unsigned>(rdram,context);
    if(capacity<racer::online::max_packet+12 || !valid(output,capacity)) {_return(context,-2);return;}
    racer::online::Packet packet;if(!racer::online::platform_transport().receive(packet)) {_return(context,0);return;}
    MEM_W(0,(gpr)int32_t(output))=packet.sender;
    MEM_W(4,(gpr)int32_t(output))=packet.delivery==racer::online::Delivery::Reliable;
    MEM_W(8,(gpr)int32_t(output))=unsigned(packet.bytes.size());
    for(unsigned i=0;i<packet.bytes.size();++i) MEM_B(i+12,(gpr)int32_t(output))=packet.bytes[i];
    _return(context,int(packet.bytes.size()+12));
}
extern "C" void recomp_racer_network_command(uint8_t*rdram,recomp_context*context) {
    unsigned command=_arg<0,unsigned>(rdram,context),value=_arg<1,unsigned>(rdram,context);
    try {
        auto&t=racer::online::platform_transport();
        if(command==1) {if(!racer::online::queue_connection_request(6,0,{})){_return(context,0);return;}}
        else if(command==2 && value<=1) t.set_started(value);
        else if(command==3 && value<28) racer::online::queue_peer_reconnect(value);
        else if(command==4) t.reconnect_directory();
        else if(command==5) {
            if(!valid(value,sizeof(RacerRoomRoster))) {_return(context,-2);return;}
            unsigned count=MEM_W(0,(gpr)int32_t(value));
            if(!count || count>12) {_return(context,-2);return;}
            std::vector<racer::online::Member> roster;unsigned mask=0;
            for(unsigned i=0;i<count;++i) {
                unsigned at=4+i*12,slot=MEM_W(at,(gpr)int32_t(value));
                if(slot>=12 || (mask&(1u<<slot))) {_return(context,-2);return;}
                char identity[17];std::snprintf(identity,sizeof(identity),"%08x%08x",unsigned(MEM_W(at+4,(gpr)int32_t(value))),unsigned(MEM_W(at+8,(gpr)int32_t(value))));
                roster.push_back({identity,{},slot,false,false});mask|=1u<<slot;
            }
            if(!(mask&1)) {_return(context,-2);return;}
            _return(context,racer::online::queue_roster_lock(std::move(roster))?1:0);return;
        }
        else {_return(context,-2);return;}
        _return(context,1);
    } catch(...) {_return(context,-1);}
}
extern "C" void recomp_racer_online_settings(uint8_t*,recomp_context*) {
    racer::online::request_settings();
}
extern "C" void recomp_racer_connection_status(uint8_t*rdram,recomp_context*context) {
    auto bytes=racer::online::connection_status();
    auto out=_arg<0,uint32_t>(rdram,context);auto capacity=_arg<1,unsigned>(rdram,context);
    if(capacity<bytes.size() || !valid(out,unsigned(bytes.size()))) {_return(context,-2);return;}
    for(unsigned i=0;i<bytes.size();++i) MEM_B(i,(gpr)int32_t(out))=bytes[i];
    _return(context,int(bytes.size()));
}
extern "C" void recomp_racer_connection_request(uint8_t*rdram,recomp_context*context) {
    auto op=_arg<0,unsigned>(rdram,context),flags=_arg<1,unsigned>(rdram,context);
    auto input=_arg<2,uint32_t>(rdram,context),size=_arg<3,unsigned>(rdram,context);
    if(size>768 || (size && !valid(input,size))) {_return(context,-2);return;}
    std::string text;for(unsigned i=0;i<size;++i) {
        unsigned char c=MEM_BU(i,(gpr)int32_t(input));if(!c)break;
        if(c<32 || c==127 || c=='~') {_return(context,-2);return;}
        text+=c;
    }
    _return(context,racer::online::queue_connection_request(op,flags,std::move(text))?1:0);
}
