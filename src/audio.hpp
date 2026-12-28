#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace racer::audio {
void initialize();
void shutdown();
void queue_samples(int16_t* samples, size_t count);
size_t frames_remaining();
void set_frequency(uint32_t frequency);
struct OutputDevice {uint32_t id;std::string name;};
std::vector<OutputDevice> output_devices();
bool select_output_device(uint32_t id);
void service_output_device();
}
