#include "oled.h"

#include <stdint.h>
#include <string.h>

#include "i2c.h"
#include "utils.h"

#define OLED_ADDR 0x3cu

/* The control byte after the address: whether commands or pixel data follow. */
#define OLED_CMD 0x00u
#define OLED_DATA 0x40u

/* SSD1306 command bytes. A command's arguments are sent as further command bytes. Section 9 of
 * docs/ssd1306.pdf. */
#define CMD_SET_MEM_MODE 0x20u
#define CMD_SET_COL_ADDR 0x21u
#define CMD_SET_PAGE_ADDR 0x22u
#define CMD_SET_START_LINE 0x40u
#define CMD_SET_CONTRAST 0x81u
#define CMD_CHARGE_PUMP 0x8du
#define CMD_SET_SEG_REMAP 0xa1u
#define CMD_DISPLAY_RAM 0xa4u
#define CMD_NORMAL_DISPLAY 0xa6u
#define CMD_SET_MUX 0xa8u
#define CMD_DISPLAY_OFF 0xaeu
#define CMD_DISPLAY_ON 0xafu
#define CMD_SET_COM_SCAN 0xc8u
#define CMD_SET_OFFSET 0xd3u
#define CMD_SET_CLOCK_DIV 0xd5u
#define CMD_SET_PRECHARGE 0xd9u
#define CMD_SET_COM_PINS 0xdau
#define CMD_SET_VCOMH 0xdbu

static uint8_t framebuffer[TOTAL_BYTES];

static void oled_cmd(uint8_t cmd) {
    i2c_start();
    i2c_write(OLED_CMD);
    i2c_write(cmd);
    i2c_stop();
}

void oled_init(void) {
    delay_ms(100); // give the panel's supply time to settle after power-on
    i2c_set_addr(OLED_ADDR);

    oled_cmd(CMD_DISPLAY_OFF); // off while it is set up

    oled_cmd(CMD_SET_CLOCK_DIV);
    oled_cmd(0x80u); // default oscillator frequency, divide by 1

    oled_cmd(CMD_SET_MUX);
    oled_cmd(0x3fu); // 64 rows

    oled_cmd(CMD_SET_OFFSET);
    oled_cmd(0x00u); // no vertical shift

    oled_cmd(CMD_SET_START_LINE | 0x00u); // start at line 0

    oled_cmd(CMD_CHARGE_PUMP);
    oled_cmd(0x14u); // on: the panel's high voltage comes from the 3.3 V supply

    oled_cmd(CMD_SET_MEM_MODE);
    oled_cmd(0x00u); // horizontal: each byte moves one column right, then wraps to the next page

    oled_cmd(CMD_SET_SEG_REMAP); // column 127 is SEG0: mirrors the image horizontally
    oled_cmd(
        CMD_SET_COM_SCAN); // scan COM63 to COM0: mirrors it vertically, so it ends up right way up

    oled_cmd(CMD_SET_COM_PINS);
    oled_cmd(0x12u); // alternative configuration, the one 128x64 panels are wired for

    oled_cmd(CMD_SET_CONTRAST);
    oled_cmd(0xcfu);

    oled_cmd(CMD_SET_PRECHARGE);
    oled_cmd(0xf1u); // phase 1 is 1 clock, phase 2 is 15

    oled_cmd(CMD_SET_VCOMH);
    oled_cmd(0x40u);

    oled_cmd(CMD_DISPLAY_RAM);    // show the RAM contents, not all pixels on
    oled_cmd(CMD_NORMAL_DISPLAY); // a 1 bit is a lit pixel

    oled_cmd(CMD_DISPLAY_ON);
}

void oled_set_pixel(uint8_t x, uint8_t y, uint8_t on) {
    if (x >= SCREEN_WIDTH || y >= SCREEN_HEIGHT) return;
    uint16_t index = x + (y / 8u) * SCREEN_WIDTH; // page y / 8, column x
    uint8_t bit = y % 8u;                         // bit 0 is the top row of the page
    if (on) framebuffer[index] |= (uint8_t)(1u << bit);
    else framebuffer[index] &= (uint8_t)~(1u << bit);
}

void oled_set_buffer(const uint8_t *buf) {
    memcpy(framebuffer, buf, TOTAL_BYTES);
}

void oled_clear(void) {
    memset(framebuffer, 0x00, TOTAL_BYTES);
}

void oled_fill(void) {
    memset(framebuffer, 0xff, TOTAL_BYTES);
}

void oled_blit(void) {
    oled_cmd(CMD_SET_COL_ADDR);
    oled_cmd(0x00u);
    oled_cmd(0x7fu); // columns 0 to 127
    oled_cmd(CMD_SET_PAGE_ADDR);
    oled_cmd(0x00u);
    oled_cmd(0x07u); // pages 0 to 7

    i2c_start();
    i2c_write(OLED_DATA);
    for (uint16_t i = 0; i < TOTAL_BYTES; i++) i2c_write(framebuffer[i]);
    i2c_stop();
}

void oled_test() {
    oled_fill();
    oled_blit();
    delay_ms(500);
    oled_clear();
    oled_blit();
}
