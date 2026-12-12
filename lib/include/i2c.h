#pragma once
#include <stdint.h>

/*
 * Bare-metal I2C0 master driver for RP2350.
 *
 * Uses the Synopsys DW APB I2C controller in standard mode (100 kHz) with
 * the XOSC 12 MHz peripheral clock. Pins: GPIO4 = SDA, GPIO5 = SCL.
 *
 * NOTE: unlike AVR TWI or bit-bang drivers, you do NOT send the slave address
 * with i2c_write(). The DW APB I2C hardware generates START + address + R/W
 * automatically from IC_TAR before the first data byte. i2c_write() only
 * queues data bytes. Always call i2c_set_addr() before i2c_start().
 *
 * Typical transaction:
 *   i2c_set_addr(0x3C);   // set slave address once (or on change)
 *   i2c_start();
 *   i2c_write(reg);
 *   i2c_write(value);
 *   i2c_stop();           // transmits the final byte then pulls SDA high
 */

/* Configure I2C0, GPIO pads, and IO mux. Must be called before any other
 * function. Assumes startup.c has already enabled XOSC and CLK_PERI. */
void i2c_init(void);

/* Set the 7-bit slave address for subsequent transactions. Disables the
 * controller briefly to update IC_TAR atomically  -  call between transactions,
 * not mid-transfer. */
void i2c_set_addr(uint8_t addr);

/* Begin a transaction. Clears any previous abort (NACK / arbitration loss).
 * The hardware generates the START condition automatically on the first
 * i2c_write()  -  this call just resets driver state and error flags. */
void i2c_start(void);

/* Queue a byte for transmission. The byte is buffered internally; the actual
 * write to IC_DATA_CMD is deferred so that i2c_stop() can attach the STOP
 * bit to the final byte. Call i2c_stop() to flush and end the transaction. */
void i2c_write(uint8_t data);

/* End the transaction. Flushes the last buffered byte to IC_DATA_CMD with
 * STOP=1, then blocks until the STOP condition appears on the bus. The bus
 * is guaranteed idle when this returns. */
void i2c_stop(void);
