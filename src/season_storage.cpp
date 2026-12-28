#include "librecomp/files.hpp"
#include "recomp.h"
#include "librecomp/addresses.hpp"
#include "librecomp/game.hpp"
#include "librecomp/helpers.hpp"
#include "ultramodern/ultramodern.hpp"
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <vector>
#ifdef _WIN32
#include <Windows.h>
#include <io.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace {
std::mutex storage_mutex;
constexpr unsigned int max_save_bytes=65536;
bool valid_buffer(uint32_t address,unsigned int size) {
    auto offset=address&0x1FFFFFFFu;
    return (address&0xE0000000u)==0x80000000u && size && size<=max_save_bytes &&
        offset<recomp::mem_size && size<=recomp::mem_size-offset;
}
enum class Store { Championship,Online,Names };
std::filesystem::path path(Store store) {
    if(store==Store::Names)return recomp::get_config_path()/"profiles"/"names-v1.bin";
    return recomp::get_config_path()/"seasons"/(store==Store::Online?"online-v1.bin":"championship-v1.bin");
}
FILE *open_read(const std::filesystem::path& file) {
#ifdef _WIN32
    return _wfopen(file.c_str(),L"rb");
#else
    return std::fopen(file.c_str(),"rb");
#endif
}
}

static void load_season(uint8_t*rdram,recomp_context*context,Store store) {
    uint32_t output=_arg<0,uint32_t>(rdram,context);auto capacity=_arg<1,unsigned int>(rdram,context);
    if(!valid_buffer(output,capacity)) {_return(context,-2);return;}
    std::lock_guard lock(storage_mutex);
    try {
        auto file=path(store);std::error_code error;
        auto exists=std::filesystem::exists(file,error);
        if(error) {_return(context,-1);return;}
        if(!exists) {_return(context,0);return;}
        auto size=std::filesystem::file_size(file,error);
        if(error || !size || size>capacity) {_return(context,-1);return;}
        std::vector<unsigned char> bytes(size);FILE*in=open_read(file);
        if(!in) {_return(context,-1);return;}
        bool okay=std::fread(bytes.data(),1,size,in)==size && std::fgetc(in)==EOF && !std::ferror(in);
        if(std::fclose(in)) okay=false;
        if(!okay) {_return(context,-1);return;}
        for(unsigned int i=0;i<size;++i) MEM_B(i,(gpr)int32_t(output))=bytes[i];
        _return(context,int(size));
    } catch(...) {_return(context,-1);}
}
static void save_season(uint8_t*rdram,recomp_context*context,Store store) {
    uint32_t input=_arg<0,uint32_t>(rdram,context);auto size=_arg<1,unsigned int>(rdram,context);
    if(!valid_buffer(input,size)) {_return(context,-2);return;}
    std::lock_guard lock(storage_mutex);
    try {
        auto file=path(store);
        std::filesystem::create_directories(file.parent_path());
        std::vector<unsigned char> bytes(size);
        for(unsigned int i=0;i<size;++i) bytes[i]=MEM_BU(i,(gpr)int32_t(input));
        if(store==Store::Names) {
            auto backup=file;backup+=".bak";std::error_code error;
            bool existing=std::filesystem::exists(file,error) && std::filesystem::is_regular_file(file,error);
            if(error) {_return(context,-1);return;}
            if(existing && !std::filesystem::exists(backup,error)) {
                if(error) {_return(context,-1);return;}
                std::vector<unsigned char> previous(std::filesystem::file_size(file));
                FILE*in=open_read(file);
                if(!in) {_return(context,-1);return;}
                bool read=std::fread(previous.data(),1,previous.size(),in)==previous.size();
                if(std::fclose(in)) read=false;
                if(!read || !recomp::write_file_atomically(backup,previous.data(),previous.size())) {_return(context,-1);return;}
            } else if(error || (existing && !std::filesystem::is_regular_file(backup,error)) || error) {
                _return(context,-1);return;
            }
        }
        _return(context,recomp::write_file_atomically(file,bytes.data(),bytes.size()) ? 1:-1);
    } catch(...) {
        _return(context,-1);
    }
}
extern "C" void recomp_load_racer_season(uint8_t*rdram,recomp_context*context) {load_season(rdram,context,Store::Championship);}
extern "C" void recomp_save_racer_season(uint8_t*rdram,recomp_context*context) {save_season(rdram,context,Store::Championship);}
extern "C" void recomp_load_racer_online(uint8_t*rdram,recomp_context*context) {load_season(rdram,context,Store::Online);}
extern "C" void recomp_save_racer_online(uint8_t*rdram,recomp_context*context) {save_season(rdram,context,Store::Online);}
extern "C" void recomp_load_racer_names(uint8_t*rdram,recomp_context*context) {load_season(rdram,context,Store::Names);}
extern "C" void recomp_save_racer_names(uint8_t*rdram,recomp_context*context) {save_season(rdram,context,Store::Names);}
extern "C" void recomp_flush_racer_save(uint8_t*,recomp_context*context) {
    bool okay=ultramodern::flush_save();
    _return(context,okay?1:-1);
}
