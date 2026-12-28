#pragma once
#include <emmintrin.h>
#include "local_aot_abi.h"

#ifdef _WIN32
#define RACER_PART_TEXT(part) #part
#define RACER_PART_NAME(part) "racer_part_" RACER_PART_TEXT(part)
__asm__(".section .rdata,\"dr\"\n.globl " RACER_PART_NAME(RACER_PART) "\n"
    RACER_PART_NAME(RACER_PART) ":\n.byte 0\n.text\n");
#endif

#ifdef __cplusplus
extern "C" {
#endif
extern const RacerAotHost* racer_aot_host;
#ifdef __cplusplus
}
#endif

static inline int32_t racer_cvt_w_s(float value) {
#ifdef _WIN32
    if (value >= -0x1p31f && value < 0x1p31f) return _mm_cvtss_si32(_mm_set_ss(value));
#else
    if (value >= -0x1p63f && value < 0x1p63f) return (int32_t)_mm_cvtss_si64(_mm_set_ss(value));
#endif
    return racer_aot_host->cvt_w_s(value);
}
static inline int32_t racer_cvt_w_d(double value) {
#ifdef _WIN32
    if (value >= -0x1p31 && value <= 2147483647.0) return _mm_cvtsd_si32(_mm_set_sd(value));
#else
    if (value >= -0x1p63 && value < 0x1p63) return (int32_t)_mm_cvtsd_si64(_mm_set_sd(value));
#endif
    return racer_aot_host->cvt_w_d(value);
}
static inline int64_t racer_cvt_l_s(float value) {
    if (value >= -0x1p63f && value < 0x1p63f) return _mm_cvtss_si64(_mm_set_ss(value));
    return racer_aot_host->cvt_l_s(value);
}
static inline int64_t racer_cvt_l_d(double value) {
    if (value >= -0x1p63 && value < 0x1p63) return _mm_cvtsd_si64(_mm_set_sd(value));
    return racer_aot_host->cvt_l_d(value);
}

#define section_addresses (*racer_aot_host->section_addresses)
#define get_cop1_cs() racer_aot_host->read_rounding()
#define set_cop1_cs(value) racer_aot_host->write_rounding(value)
#undef CVT_W_S
#define CVT_W_S(value) racer_cvt_w_s(value)
#undef CVT_W_D
#define CVT_W_D(value) racer_cvt_w_d(value)
#undef CVT_L_S
#define CVT_L_S(value) racer_cvt_l_s(value)
#undef CVT_L_D
#define CVT_L_D(value) racer_cvt_l_d(value)
