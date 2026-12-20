#pragma once
#include <stdint.h>

#define GLYPH_WIDTH 5u
#define GLYPH_HEIGHT 7u
#define CHAR_ADVANCE (GLYPH_WIDTH + 1u)
#define LINE_HEIGHT (GLYPH_HEIGHT + 1u)

/*
 * Text in a 5x7 font on top of the OLED framebuffer. Like the other drawing functions, nothing
 * shows up on the screen until oled_blit().
 *
 * A character is 6x8 pixels including its gap, so the screen fits 8 lines of 21 characters.
 */

/* Draw one character with its top-left corner at (x0, y0). Anything but ' ' to '~' is ignored. */
void text_draw_char(uint32_t x0, uint32_t y0, char c);

/* Draw a string from (x0, y0). '\n' and the right edge both continue on the next line, at x0. */
void text_draw_string(uint32_t x0, uint32_t y0, const char *str);
