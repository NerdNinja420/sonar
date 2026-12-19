#pragma once
#include <stdint.h>

/*
 * Bare-metal driver for a 128x64 SSD1306 OLED at I2C address 0x3c.
 *
 * Every drawing function changes a 1024-byte framebuffer in SRAM. Nothing reaches the screen until
 * oled_blit() sends the framebuffer over I2C.
 *
 * oled_init() sets the I2C address to 0x3c. If other devices share the bus, set theirs again before
 * talking to them.
 *
 * Typical usage:
 *   i2c_init();
 *   oled_init();
 *   oled_clear();
 *   oled_set_pixel(64, 32, 1);
 *   oled_blit();
 */

#define SCREEN_WIDTH 128u
#define SCREEN_HEIGHT 64u

/* The SSD1306 groups rows into pages: one byte holds 8 pixels stacked vertically. */
#define NUM_PAGES (SCREEN_HEIGHT / 8u)

#define TOTAL_BYTES (SCREEN_WIDTH * NUM_PAGES)

/* Set up the SSD1306 and turn it on. Call i2c_init() first. */
void oled_init(void);

/* Turn one pixel on (1) or off (0). x is 0-127, y is 0-63; anything outside is ignored. */
void oled_set_pixel(uint8_t x, uint8_t y, uint8_t on);

/* Copy a whole 1024-byte frame into the framebuffer. */
void oled_set_buffer(const uint8_t *buf);

/* Turn every pixel off. */
void oled_clear(void);

/* `oled_fill`, pause 500 ms then `oled_clear`. Each phase ending with a `oled_blit` */
void oled_test();

/* Turn every pixel on. */
void oled_fill(void);

/* Send the framebuffer to the screen. */
void oled_blit(void);
