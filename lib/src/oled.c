#include "oled.h"
#include <i2c.h>
#include <stdint.h>
#include <string.h>

#define OLED_ADDR 0x3Cu /* 7-bit slave address */
#define OLED_CMD 0x00u  /* Co=0, D/C#=0: command byte follows */
#define OLED_DATA 0x40u /* Co=0, D/C#=1: data stream follows */

/* SSD1306 command bytes (datasheet §9.1). */
#define CMD_DISPLAY_OFF 0xAEu
#define CMD_DISPLAY_ON 0xAFu
#define CMD_SET_CLOCK_DIV 0xD5u
#define CMD_SET_MUX 0xA8u
#define CMD_SET_OFFSET 0xD3u
#define CMD_SET_START_LINE 0x40u
#define CMD_CHARGE_PUMP 0x8Du
#define CMD_SET_MEM_MODE 0x20u
#define CMD_SET_SEG_REMAP 0xA1u /* column address 127 to SEG0 */
#define CMD_SET_COM_SCAN 0xC8u  /* COM[N-1] to COM0 (vertical flip) */
#define CMD_SET_COM_PINS 0xDAu
#define CMD_SET_CONTRAST 0x81u
#define CMD_SET_PRECHARGE 0xD9u
#define CMD_SET_VCOMH 0xDBu
#define CMD_DISPLAY_RAM 0xA4u
#define CMD_NORMAL_DISPLAY 0xA6u
#define CMD_SET_COL_ADDR 0x21u  /* set column address window (horizontal/vertical mode) */
#define CMD_SET_PAGE_ADDR 0x22u /* set page address window  (horizontal/vertical mode) */

static uint8_t framebuffer[TOTAL_BYTES];

/* Busy-wait. CLK_SYS = 12 MHz; volatile loop is about 4 cycles, so about 3000 iters per ms. */
static void delay_ms(uint32_t ms) {
    for (volatile uint32_t i = 0; i < ms * 3000u; i++);
}

static void oled_cmd(uint8_t cmd) {
    i2c_start();
    i2c_write(OLED_CMD);
    i2c_write(cmd);
    i2c_stop();
}

void oled_init(void) {
    delay_ms(100); /* wait for VCC to stabilise after power-on */

    /* IC_TAR = 0x3C for all subsequent transactions. */
    i2c_set_addr(OLED_ADDR);

    oled_cmd(CMD_DISPLAY_OFF);

    oled_cmd(CMD_SET_CLOCK_DIV);
    oled_cmd(0x80u); /* default oscillator freq, divide by 1 */

    oled_cmd(CMD_SET_MUX);
    oled_cmd(0x3Fu); /* 64 COM lines (128x64 panel) */

    oled_cmd(CMD_SET_OFFSET);
    oled_cmd(0x00u); /* no vertical shift */

    oled_cmd(CMD_SET_START_LINE | 0x00u); /* display start line = 0 */

    oled_cmd(CMD_CHARGE_PUMP);
    oled_cmd(0x14u); /* enable internal charge pump (required without external VCC) */

    oled_cmd(CMD_SET_MEM_MODE);
    oled_cmd(0x00u); /* horizontal addressing mode — auto-advances column then page */

    oled_cmd(CMD_SET_SEG_REMAP); /* SEG0 = column 127 (horizontal flip) */
    oled_cmd(CMD_SET_COM_SCAN);  /* scan COM[63] to COM[0] (vertical flip) */

    oled_cmd(CMD_SET_COM_PINS);
    oled_cmd(0x12u); /* alternative COM pin config for 128x64 */

    oled_cmd(CMD_SET_CONTRAST);
    oled_cmd(0xCFu); /* near-maximum brightness */

    oled_cmd(CMD_SET_PRECHARGE);
    oled_cmd(0xF1u); /* phase 2 = 15 DCLKs, phase 1 = 1 DCLK */

    oled_cmd(CMD_SET_VCOMH);
    oled_cmd(0x40u); /* VCOMH deselect = 0.83 times VCC */

    oled_cmd(CMD_DISPLAY_RAM);    /* show GDDRAM contents (not forced-on) */
    oled_cmd(CMD_NORMAL_DISPLAY); /* pixel on when GDDRAM bit = 1 */

    oled_cmd(CMD_DISPLAY_ON);
}

void oled_set_pixel(uint8_t x, uint8_t y, uint8_t on) {
    if (x >= SCREEN_WIDTH || y >= SCREEN_HEIGHT) return;
    uint16_t index = (uint16_t)x + ((uint16_t)(y / 8u) * SCREEN_WIDTH);
    uint8_t bit = y % 8u;
    if (on) framebuffer[index] |= (uint8_t)(1u << bit);
    else framebuffer[index] &= (uint8_t)~(1u << bit);
}

void oled_set_buffer(const uint8_t *buf) {
    memcpy(framebuffer, buf, TOTAL_BYTES);
}

void oled_clear(void) {
    memset(framebuffer, 0x00u, TOTAL_BYTES);
}

void oled_fill(void) {
    memset(framebuffer, 0xFFu, TOTAL_BYTES);
}

void oled_blit(void) {
    /* Set column and page windows to full display, then stream all 1024 bytes in
     * one I2C transaction. Horizontal addressing auto-advances column, then page. */
    oled_cmd(CMD_SET_COL_ADDR);
    oled_cmd(0x00u);
    oled_cmd(0x7Fu); /* cols 0-127 */
    oled_cmd(CMD_SET_PAGE_ADDR);
    oled_cmd(0x00u);
    oled_cmd(0x07u); /* pages 0-7 */
    i2c_start();
    i2c_write(OLED_DATA);
    for (uint16_t i = 0; i < TOTAL_BYTES; i++) i2c_write(framebuffer[i]);
    i2c_stop();
}
