#pragma once
#include "graphics.h"

typedef struct {
    unsigned int first, count;
    short left, top, right, bottom, advance;
    unsigned int command_first, command_count;
} RacerFontGlyph;

const RacerFontGlyph *racer_vector_glyph(unsigned int character, unsigned int face);
const Gfx *racer_vector_geometry(const RacerFontGlyph *glyph, float pixel_width, float pixel_height);
float racer_font_resolution_scale(void);
void racer_emit_vector_glyph(Gfx **gfx, const RacerFontGlyph *glyph,
    float left, float top, float right, float bottom, float slant);
