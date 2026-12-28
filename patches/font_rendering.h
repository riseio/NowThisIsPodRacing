#pragma once
#include "graphics.h"
#include "vector_font.h"
const RacerFontGlyph *racer_prepare_vector_glyph(int s,int t,int width,int height,
    int tile,int ox,int oy,float ink[5]);
unsigned int racer_glyph_signature(void);
