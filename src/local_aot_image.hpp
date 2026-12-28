#pragma once
#include <cstdint>
#include <span>
#include <vector>

namespace racer::local_aot {
std::vector<uint8_t> complete_image(std::span<const uint8_t> recipe, std::span<const uint8_t> rom);
}
