#include "i2c.h"

#include <stdbool.h>
#include <stdint.h>

#include "reg.h"

/* I2C0 registers, a Synopsys DW_apb_i2c. Listed on page 1010. */
#define I2C0_BASE 0x40090000u
#define I2C0_CON REG(I2C0_BASE + 0x00u)
#define I2C0_TAR REG(I2C0_BASE + 0x04u)
#define I2C0_DATA_CMD REG(I2C0_BASE + 0x10u)
#define I2C0_SS_SCL_HCNT REG(I2C0_BASE + 0x14u)
#define I2C0_SS_SCL_LCNT REG(I2C0_BASE + 0x18u)
#define I2C0_RAW_INTR_STAT REG(I2C0_BASE + 0x34u)
#define I2C0_CLR_TX_ABRT REG(I2C0_BASE + 0x54u)
#define I2C0_CLR_STOP_DET REG(I2C0_BASE + 0x60u)
#define I2C0_ENABLE REG(I2C0_BASE + 0x6cu)
#define I2C0_STATUS REG(I2C0_BASE + 0x70u)

#define SDA_PIN 4u // GPIO4
#define SCL_PIN 5u // GPIO5

// STOP is bit 9 of a DATA_CMD write, so it has to go out with the last byte. i2c_write() holds each
// byte back until it knows whether another one follows.
static uint8_t pending_byte;
static bool has_pending_byte = false;

static void send_pending(bool stop) {
    while (!(I2C0_STATUS & (1u << 1))); // TFNF: wait for room in the TX FIFO
    I2C0_DATA_CMD = pending_byte | (stop ? 1u << 9 : 0u);
    has_pending_byte = false;
}

void i2c_init(void) {
    // I2C0=4, IO_BANK0=6 and PADS_BANK0=9 all held in reset after power-on, but a debug reset
    // leaves them running.
    const uint32_t mask = (1u << 4) | (1u << 6) | (1u << 9);
    RESETS_RESET |= 1u << 4; // I2C0 may not always be in reset.
    RESETS_RESET &= ~mask;
    while ((RESETS_RESET_DONE & mask) != mask); // wait for reset.

    // I2C idles high, so swap the pad's default pull-down for a pull-up. IE is on for both pins:
    // I2C0 reads ACKs on SDA and clock stretching on SCL. Set IE before clearing ISO, or SDA
    // seems to fall while SCL is high, which is a START.
    PADS_BANK0_GPIO(SDA_PIN) |= (1u << 6) | (1u << 3);    // IE = 1, PUE = 1
    PADS_BANK0_GPIO(SCL_PIN) |= (1u << 6) | (1u << 3);    // IE = 1, PUE = 1
    PADS_BANK0_GPIO(SDA_PIN) &= ~((1u << 8) | (1u << 2)); // ISO = 0, PDE = 0
    PADS_BANK0_GPIO(SCL_PIN) &= ~((1u << 8) | (1u << 2)); // ISO = 0, PDE = 0

    IO_BANK0_CTRL_GPIO(SDA_PIN) = 0x03; // sets FUNCSEL = 3: I2C0 controls the pin
    IO_BANK0_CTRL_GPIO(SCL_PIN) = 0x03; // sets FUNCSEL = 3: I2C0 controls the pin

    I2C0_ENABLE = 0; // CON and the SCL counts may only change while the controller is off

    // MASTER_MODE (bit 0), SPEED = 1: standard mode (bits 2:1), IC_RESTART_EN (bit 5) and
    // IC_SLAVE_DISABLE (bit 6). IC_10BITADDR_MASTER (bit 4) stays 0: 7-bit addresses.
    I2C0_CON = (1u << 0) | (1u << 1) | (1u << 5) | (1u << 6);

    // 100 kHz is 10 us per SCL period, 120 cycles of the 12 MHz clk_peri. The I2C spec asks for at
    // least 4.0 us high (48 cycles) and 4.7 us low (57), so 56 + 64 meets both.
    I2C0_SS_SCL_HCNT = 56u;
    I2C0_SS_SCL_LCNT = 64u;

    I2C0_ENABLE = 1;
}

void i2c_set_addr(uint8_t addr) {
    I2C0_ENABLE = 0; // TAR may only change while the controller is off
    I2C0_TAR = addr & 0x7fu;
    I2C0_ENABLE = 1;
    has_pending_byte = false;
}

void i2c_start(void) {
    (void)I2C0_CLR_TX_ABRT;
    has_pending_byte = false;
}

void i2c_write(uint8_t data) {
    if (has_pending_byte) send_pending(false);
    pending_byte = data;
    has_pending_byte = true;
}

void i2c_stop(void) {
    if (has_pending_byte) send_pending(true);
    while (!(I2C0_RAW_INTR_STAT & (1u << 9))); // STOP_DET: wait for the STOP on the bus
    (void)I2C0_CLR_STOP_DET;
}
