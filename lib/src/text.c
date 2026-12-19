#include "text.h"

#include <stdint.h>

#include "font.h"
#include "oled.h"

#define GLYPH_WIDTH 5u
#define GLYPH_HEIGHT 7u
#define CHAR_ADVANCE (GLYPH_WIDTH + 1u)
#define LINE_HEIGHT (GLYPH_HEIGHT + 1u)

void text_draw_char(uint32_t x0, uint32_t y0, char c) {
    if (c < ' ' || c > '~') return;

    for (uint32_t i = 0; i < GLYPH_WIDTH; i++) {
        for (uint32_t j = 0; j < GLYPH_HEIGHT; j++) {
            uint32_t bit_ = font[c - ' '][i] & (1u << j);
            oled_set_pixel(x0 + i, y0 + j, bit_);
        }
    }
}

void text_draw_string(uint32_t x0, uint32_t y0, const char *str) {
    uint32_t x = x0;
    while (*str != '\0') {
        if (*str == '\n') {
            y0 += LINE_HEIGHT;
            x = x0;
            str++;
            continue;
        }
        if (x + GLYPH_WIDTH > SCREEN_WIDTH) {
            y0 += LINE_HEIGHT;
            x = x0;
        }
        text_draw_char(x, y0, *str++);
        x += CHAR_ADVANCE;
    }
}
