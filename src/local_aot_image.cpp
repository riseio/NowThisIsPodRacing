#include "local_aot_image.hpp"
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace racer::local_aot {
std::vector<uint8_t> complete_image(std::span<const uint8_t> recipe, std::span<const uint8_t> rom) {
    constexpr char magic[] = {'R', 'A', 'C', 'E', 'R', 'I', 'M', '1'};
    const auto check = [](bool okay) {
        if (!okay) throw std::runtime_error("The patch recipe is damaged");
    };
    const auto number = [&](size_t at) {
        return uint32_t(recipe[at]) | uint32_t(recipe[at + 1]) << 8 | uint32_t(recipe[at + 2]) << 16 |
            uint32_t(recipe[at + 3]) << 24;
    };
    check(recipe.size() > 16 && !std::memcmp(recipe.data(), magic, sizeof(magic)));
    const size_t size = number(8), count = number(12);
    check(size && size <= 16u << 20 && count <= 1u << 20 && recipe.size() == 16 + size + 16 * count);
    std::vector<uint8_t> image(recipe.begin() + 16, recipe.begin() + 16 + size);
    size_t previous = 0;
    for (size_t i = 0; i < count; ++i) {
        const size_t entry = 16 + size + 16 * i;
        const size_t offset = number(entry), source = number(entry + 4), words = number(entry + 8);
        const uint32_t mask = number(entry + 12);
        check(words && words <= size / 4 && !(offset % 4) && !(source % 4) && offset >= previous &&
            offset <= size - 4 * words && source <= rom.size() && 4 * words <= rom.size() - source);
        previous = offset + 4 * words;
        for (size_t at = 0; at < 4 * words; ++at)
            image[offset + at] ^= rom[source + at] & uint8_t(mask >> (24 - 8 * (at % 4)));
    }
    return image;
}
}
