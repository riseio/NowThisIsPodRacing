#include "audio.hpp"
#include <SDL.h>
#include <samplerate.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <limits>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>
#include "recompui/config.h"

namespace racer::audio {
namespace {
constexpr uint32_t output_rate = 48000;
constexpr uint32_t channels = 2;
constexpr uint32_t frame_bytes = channels * sizeof(float);
SDL_AudioDeviceID device = 0;
uint32_t selected_output = 0;
SRC_STATE* stream = nullptr;
bool initialized = false;
uint32_t input_rate = 32000;
std::mutex audio_mutex;
std::vector<float> converted;
std::vector<float> resampled;
uint64_t pending_source_units = 0;
void check(bool success, const char* operation) {
    if (!success) throw std::runtime_error(std::string(operation)+": "+SDL_GetError());
}

void queue_output(float *samples, size_t frames) {
    if (!frames) return;
    const uint64_t consumed = uint64_t(frames) * input_rate;
    pending_source_units -= std::min(pending_source_units, consumed);

    const uint64_t queued_frames = SDL_GetQueuedAudioSize(device) / frame_bytes;
    const uint64_t latency_steps = queued_frames * 1000 / output_rate / 100;
    const size_t stride = size_t{1} << std::min<uint64_t>(latency_steps, 16);
    const size_t frames_to_queue = frames / stride;
    for (size_t frame = 0; stride > 1 && frame < frames_to_queue; ++frame) {
        std::copy_n(samples + frame*stride*channels, channels,
                    samples + frame*channels);
    }
    check(SDL_QueueAudio(device, samples,
                         static_cast<Uint32>(frames_to_queue*frame_bytes)) == 0,
          "Queue game audio");
}

void convert_pcm(const float *samples, size_t frames, bool finish) {
    resampled.resize(4096*channels);
    const float empty[channels]{};
    size_t offset=0;
    for (;;) {
        SRC_DATA data{};
        data.data_in=samples ? samples+offset*channels : empty;
        data.input_frames=static_cast<long>(frames-offset);
        data.data_out=resampled.data();data.output_frames=4096;
        data.src_ratio=double(output_rate)/input_rate;data.end_of_input=finish;
        const int error=src_process(stream,&data);
        if(error)throw std::runtime_error(std::string("Resample game audio: ")+src_strerror(error));
        offset+=data.input_frames_used;
        queue_output(resampled.data(),data.output_frames_gen);
        if(offset==frames && data.output_frames_gen<4096)break;
        if(!data.input_frames_used && !data.output_frames_gen)
            throw std::runtime_error("Audio converter made no progress");
    }
}
}

std::vector<OutputDevice> output_devices() {
    check(SDL_InitSubSystem(SDL_INIT_AUDIO)==0,"Initialize audio devices");
    std::vector<OutputDevice> result{{0,"System default"}};
    for(int i=0;i<SDL_GetNumAudioDevices(0);++i) {
        const char *name=SDL_GetAudioDeviceName(i,0);if(!name)continue;
        uint32_t id=2166136261u;for(const unsigned char c:std::string(name))id=(id^c)*16777619u;
        if(!id || std::any_of(result.begin(),result.end(),[&](auto &d){return d.id==id;}))continue;
        result.push_back({id,name});
    }
    return result;
}
bool select_output_device(uint32_t id) {
    {
        std::lock_guard lock(audio_mutex);
        if(!device){selected_output=id;return true;}
        if(selected_output==id)return true;
    }
    auto devices=output_devices();std::string name;
    if(id) {
        auto found=std::find_if(devices.begin(),devices.end(),[&](auto &d){return d.id==id;});
        if(found==devices.end())return false;
        name=found->name;
    }
    SDL_AudioSpec desired{};desired.freq=output_rate;desired.format=AUDIO_F32SYS;
    desired.channels=channels;desired.samples=256;
    const auto replacement=SDL_OpenAudioDevice(id?name.c_str():nullptr,0,&desired,nullptr,0);
    if(!replacement){return false;}
    SDL_AudioDeviceID old=0;
    {
        std::lock_guard lock(audio_mutex);
        old=device;device=replacement;selected_output=id;
        SDL_PauseAudioDevice(device,0);
    }
    if(old)SDL_CloseAudioDevice(old);
    return true;
}

std::atomic<bool> output_device_lost{false};
int audio_device_event(void*,SDL_Event *event) {
    if(event->type==SDL_AUDIODEVICEREMOVED && !event->adevice.iscapture && device && event->adevice.which==device)
        output_device_lost.store(true,std::memory_order_relaxed);
    return 1;
}
void service_output_device() {
    if(!output_device_lost.exchange(false,std::memory_order_relaxed))return;
    SDL_AudioSpec desired{};desired.freq=output_rate;desired.format=AUDIO_F32SYS;
    desired.channels=channels;desired.samples=256;
    const auto replacement=SDL_OpenAudioDevice(nullptr,0,&desired,nullptr,0);
    if(!replacement){return;}
    SDL_AudioDeviceID old=0;
    {
        std::lock_guard lock(audio_mutex);
        old=device;device=replacement;selected_output=0;
        SDL_PauseAudioDevice(device,0);
    }
    if(old)SDL_CloseAudioDevice(old);
}
void initialize() {
    check(SDL_InitSubSystem(SDL_INIT_AUDIO) == 0, "Initialize audio");
    SDL_AudioSpec desired{};
    desired.freq = output_rate;
    desired.format = AUDIO_F32SYS;
    desired.channels = channels;
    desired.samples = 256;
    auto devices=output_devices();std::string selected_name;
    for(auto &entry:devices)if(entry.id==selected_output)selected_name=entry.name;
    device = SDL_OpenAudioDevice(selected_output && !selected_name.empty()?selected_name.c_str():nullptr, 0, &desired, nullptr, 0);
    if(!device && selected_output){selected_output=0;device=SDL_OpenAudioDevice(nullptr,0,&desired,nullptr,0);}
    check(device != 0, "Open audio device");
    SDL_AddEventWatch(audio_device_event,nullptr);
    set_frequency(input_rate);
    SDL_PauseAudioDevice(device, 0);
}

void shutdown() {
    std::lock_guard lock(audio_mutex);
    if (device) SDL_CloseAudioDevice(device);
    if (stream) src_delete(stream);
    device = 0;
    stream = nullptr;
    initialized = false;
    pending_source_units = 0;
}

void set_frequency_checked(uint32_t frequency);
void queue_samples_checked(int16_t* samples, size_t count);
void set_frequency(uint32_t frequency) {
    try { set_frequency_checked(frequency); }
    catch (const std::exception &) {}
}
void queue_samples(int16_t* samples, size_t count) {
    try { queue_samples_checked(samples, count); }
    catch (const std::exception &) {}
}
void set_frequency_checked(uint32_t frequency) {
    std::lock_guard lock(audio_mutex);
    check(frequency > 0 && frequency <= uint32_t(std::numeric_limits<int>::max()), "Invalid source audio rate");
    check(src_is_valid_ratio(double(output_rate)/frequency)!=0,"Unsupported source audio rate");
    if (initialized && frequency == input_rate) return;
    int error=0;
    std::unique_ptr<SRC_STATE, decltype(&src_delete)> replacement(
        frequency==output_rate ? nullptr : src_new(SRC_SINC_FASTEST,channels,&error),src_delete);
    if (frequency!=output_rate && !replacement)
        throw std::runtime_error(std::string("Create streaming audio converter: ")+src_strerror(error));
    if (stream) {
        convert_pcm(nullptr,0,true);
        src_delete(stream);
    }
    stream = replacement.release();
    input_rate = frequency;
    initialized = true;
    pending_source_units = 0;
}

void queue_samples_checked(int16_t* samples, size_t count) {
    std::lock_guard lock(audio_mutex);
    if (count % channels) throw std::runtime_error("Unpaired stereo audio samples");
    if (!initialized || !device) return;
    if (count > size_t(std::numeric_limits<int>::max()) / sizeof(float))
        throw std::runtime_error("Audio chunk exceeds SDL's size limit");
    converted.resize(count);
    const float gain = static_cast<float>(recompui::config::sound::get_main_volume())
                       / 100.0f * (0.5f / 32768.0f);
    for (size_t i = 0; i < count; i += channels) {
        converted[i] = samples[i+1] * gain;
        converted[i+1] = samples[i] * gain;
    }
    pending_source_units += uint64_t(count / channels) * output_rate;
    if(stream)convert_pcm(converted.data(),count/channels,false);
    else queue_output(converted.data(),count/channels);
}

size_t frames_remaining() {
    std::lock_guard lock(audio_mutex);
    const uint64_t output_frames = SDL_GetQueuedAudioSize(device) / frame_bytes;
    const uint64_t source_frames = (output_frames * input_rate + pending_source_units) / output_rate;
    const uint64_t buffer_offset = input_rate / 60;
    return static_cast<size_t>(source_frames > buffer_offset ? source_frames - buffer_offset : 0);
}
}
