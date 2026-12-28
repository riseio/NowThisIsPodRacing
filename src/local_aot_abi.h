#pragma once
#include <stddef.h>
#include <stdint.h>
#include "librecomp/sections.h"

enum { RACER_AOT_VERSION = 1 };

typedef struct {
    uint32_t version;
    uint32_t context_size;
    uint32_t section_entry_size;
    uint32_t function_count;
    const char* identity;
    void (*const* functions)(void);
    uint8_t* rsp_dmem;
    uint16_t* rsp_reciprocals;
    uint16_t* rsp_inverse_roots;
    int32_t** section_addresses;
    const uint32_t* base_event_index;
    uint32_t (*read_rounding)(void);
    void (*write_rounding)(uint32_t);
    int32_t (*cvt_w_s)(float);
    int32_t (*cvt_w_d)(double);
    int64_t (*cvt_l_s)(float);
    int64_t (*cvt_l_d)(double);
} RacerAotHost;

typedef struct {
    SectionTableEntry* sections;
    size_t section_count;
    size_t total_sections;
    int* overlays;
    size_t overlay_count;
} RacerAotSections;

typedef struct {
    RacerAotSections cpu;
    SectionTableEntry* patch_sections;
    size_t patch_section_count;
    const FunctionExport* exports;
    const char* const* events;
    const ManualPatchSymbol* manual_symbols;
    const char* patch_image;
    size_t patch_image_size;
    recomp_func_t* entrypoint;
    int (*audio)(uint8_t* rdram, uint32_t microcode);
} RacerAotModule;

typedef int (*RacerAotInitialize)(const RacerAotHost*, RacerAotModule*);
