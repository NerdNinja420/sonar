#pragma once
#include <stdint.h>

/*
 * Bare-metal SSD1306 OLED driver for RP2350.
 *
 * Requires the DW APB I2C driver (i2c.h). Call i2c_init() before oled_init().
 * The driver uses a 1024-byte framebuffer in SRAM; all pixel writes target the
 * framebuffer only. Call oled_blit() to push the framebuffer to the display.
 *
 * Hardware: 128x64 SSD1306, I2C address 0x3C, GPIO4=SDA, GPIO5=SCL.
 *
 * NOTE: oled_init() calls i2c_set_addr(0x3C) internally. If other I2C devices
 * share the bus, call i2c_set_addr() to restore their address before use.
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
#define NUM_PAGES (SCREEN_HEIGHT / 8u) /* 8 vertical pixels per page-row */
#define TOTAL_BYTES (SCREEN_WIDTH * NUM_PAGES)

/* Initialize the SSD1306 controller. Must be called after i2c_init(). */
void oled_init(void);

/* Set or clear a single pixel in the framebuffer.
 * x: column 0-127, y: row 0-63, on: 1=set, 0=clear. */
void oled_set_pixel(uint8_t x, uint8_t y, uint8_t on);

/* Bulk-copy a 1024-byte buffer into the framebuffer. */
void oled_set_buffer(const uint8_t *buf);

/* Fill the framebuffer with 0x00 (all pixels off). */
void oled_clear(void);

/* Fill the framebuffer with 0xFF (all pixels on). */
void oled_fill(void);

/* Push the framebuffer to the display over I2C. */
void oled_blit(void);
