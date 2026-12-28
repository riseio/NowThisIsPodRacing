#include "recomp.h"
#include "librecomp/helpers.hpp"
#include "librecomp/addresses.hpp"
#include "rt64_raster_lighting.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

extern "C" void recomp_validate_racer_lighting(uint8_t *rdram, recomp_context *context) {
    const auto address = _arg<0, uint32_t>(rdram, context);
    const auto count = _arg<1, uint32_t>(rdram, context);
    constexpr uint32_t bytes = sizeof(RT64RasterLightVolume);
    const bool range = count <= RT64_RASTER_LIGHTING_CATALOG_VOLUMES &&
        !(address & 3) && (address & 0xE0000000U) == 0x80000000U &&
        (address & 0x1FFFFFFFU) >= 0x400U && size_t(count) * bytes <= recomp::mem_size - (address & 0x1FFFFFFFU);
    std::vector<RT64RasterLightVolume> volumes;
    bool valid = false;
    if (range) {
        volumes.resize(count);
        for (uint32_t i = 0; i < count * bytes; i += 4) {
            const uint32_t word = MEM_W(i, (gpr)(int32_t)address);
            std::memcpy(reinterpret_cast<uint8_t *>(volumes.data()) + i, &word, 4);
        }
        valid = RT64::validateRasterLightingVolumes(volumes.data(), count);
    }
    _return(context, valid ? 1 : 0);
}
