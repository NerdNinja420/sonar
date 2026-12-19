#pragma once
#include <stdint.h>

/*
 * Bare-metal I2C0 master driver for RP2350, at 100 kHz.
 *
 * Pins: GPIO4 = SDA, GPIO5 = SCL, FUNCSEL = 3.
 * Clock: clk_peri at 12 MHz, which startup.c sets up before main().
 *
 * The controller sends START, the address and the R/W bit by itself before the first data byte, so
 * i2c_write() only takes data. Set the address with i2c_set_addr() first.
 *
 * Typical transaction:
 *   i2c_set_addr(0x3c);
 *   i2c_start();
 *   i2c_write(reg);
 *   i2c_write(value);
 *   i2c_stop();
 */

/* Configure I2C0, its pads and the IO mux. Call it before any other function. */
void i2c_init(void);

/* Set the 7-bit address for the next transactions. Call it between transactions, not during one. */
void i2c_set_addr(uint8_t addr);

/* Begin a transaction. Clears a previous abort. The START itself goes out with the first byte. */
void i2c_start(void);

/* Queue a byte. It is held back until the next i2c_write() or i2c_stop(), so the last one can carry
 * the STOP. */
void i2c_write(uint8_t data);

/* Send the last byte with a STOP, and wait until the STOP is on the bus. */
void i2c_stop(void);
