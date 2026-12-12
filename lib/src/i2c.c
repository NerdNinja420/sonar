#include "i2c.h"
#include <stdbool.h>
#include <stdint.h>

/* Base addresses (RP2350 datasheet 2.2.4, Table 13). */
#define RESETS_BASE 0x40020000u
#define IO_BANK0_BASE 0x40028000u
#define PADS_BANK0_BASE 0x40038000u
#define I2C0_BASE 0x40090000u

/* Atomic CLR alias  -  hardware clear, safe from both cores and DMA. */
#define ALIAS_CLR 0x3000u

/* RESETS: RESET[n]=1 holds peripheral in reset; poll RESET_DONE[n] after release. */
#define RESETS_RESET_CLR (*(volatile uint32_t *)(RESETS_BASE + ALIAS_CLR + 0x00u))
#define RESETS_RESET_DONE (*(volatile uint32_t *)(RESETS_BASE + 0x08u))

#define RESET_I2C0 (1u << 4)       /* Table 535: bit 4  = I2C0      */
#define RESET_IO_BANK0 (1u << 6)   /* Table 535: bit 6  = IO_BANK0  */
#define RESET_PADS_BANK0 (1u << 9) /* Table 535: bit 9  = PADS_BANK0 */

/* GPIO_n_CTRL[4:0] = FUNCSEL. FUNCSEL=3 -> GPIO4=I2C0 SDA, GPIO5=I2C0 SCL. */
#define IO_BANK0_GPIO_CTRL(n) (*(volatile uint32_t *)(IO_BANK0_BASE + (n) * 8u + 4u))
#define FUNCSEL_I2C 3u

/*
 * Pad register. Both SDA and SCL need IE=1 (SDA is bidirectional; SCL can be
 * stretched by a slave). PUE enables the internal pull-up  -  external pull-ups
 * of 4.7kohm are recommended on the board but the internal pull-ups work for
 * short buses. No pull-down: I2C lines idle high.
 */
#define PADS_BANK0_GPIO(n) (*(volatile uint32_t *)(PADS_BANK0_BASE + 4u + (n) * 4u))
#define PAD_SCHMITT (1u << 1) /* Schmitt trigger  -  rejects slow/noisy edges */
#define PAD_PUE (1u << 3)     /* pull-up enable */
#define PAD_DRIVE_4 (1u << 4) /* 4 mA drive strength */
#define PAD_IE (1u << 6)      /* input enable */

/*
 * DW APB I2C registers (RP2350 datasheet 13; same macro layout in every
 * RP-series SoC that uses the Synopsys DW APB I2C).
 */
#define I2C0_CON (*(volatile uint32_t *)(I2C0_BASE + 0x000u))
#define I2C0_TAR (*(volatile uint32_t *)(I2C0_BASE + 0x004u))
#define I2C0_DATA_CMD (*(volatile uint32_t *)(I2C0_BASE + 0x010u))
#define I2C0_SS_SCL_HCNT (*(volatile uint32_t *)(I2C0_BASE + 0x014u))
#define I2C0_SS_SCL_LCNT (*(volatile uint32_t *)(I2C0_BASE + 0x018u))
#define I2C0_RAW_INTR_STAT (*(volatile uint32_t *)(I2C0_BASE + 0x034u))
#define I2C0_CLR_TX_ABRT (*(volatile uint32_t *)(I2C0_BASE + 0x054u))
#define I2C0_ENABLE (*(volatile uint32_t *)(I2C0_BASE + 0x06Cu))
#define I2C0_STATUS (*(volatile uint32_t *)(I2C0_BASE + 0x070u))
#define I2C0_CLR_STOP_DET (*(volatile uint32_t *)(I2C0_BASE + 0x0C0u))

/* IC_CON bits */
#define IC_CON_MASTER_MODE (1u << 0)      /* act as I2C master */
#define IC_CON_SPEED_STD (1u << 1)        /* SPEED[1:0]=01  -  standard mode 100kHz */
#define IC_CON_IC_RESTART_EN (1u << 5)    /* allow repeated START */
#define IC_CON_IC_SLAVE_DISABLE (1u << 6) /* disable built-in slave */

/* IC_DATA_CMD bits  -  written to the TX FIFO along with the data byte */
#define IC_DATA_CMD_STOP (1u << 9)     /* issue STOP after this byte */
#define IC_DATA_CMD_RESTART (1u << 10) /* issue RESTART before this byte */

/* IC_STATUS bits */
#define IC_STATUS_TFNF (1u << 1)         /* TX FIFO not full  -  safe to write */
#define IC_STATUS_MST_ACTIVITY (1u << 5) /* master is busy */

/* IC_RAW_INTR_STAT bits */
#define IC_INTR_TX_ABRT (1u << 6)  /* TX was aborted (NACK, arbitration loss) */
#define IC_INTR_STOP_DET (1u << 9) /* STOP condition seen on the bus */

/*
 * SCL timing for 100 kHz standard mode at 12 MHz peripheral clock.
 * Each counter count = 1/12 MHz ~ 83 ns.
 *
 * I2C spec (UM10204 6.1): tHIGH >= 4.0 us -> >= 48 counts
 *                           tLOW  >= 4.7 us -> >= 57 counts
 *
 * Using HCNT=56, LCNT=64: period = (56+64)/12 MHz = 10 us = 100 kHz exactly.
 */
#define SS_SCL_HCNT 56u
#define SS_SCL_LCNT 64u

/*
 * Deferred-STOP state.
 *
 * The DW APB I2C controller does not have a standalone STOP command. The STOP
 * bit is a field in IC_DATA_CMD and must be attached to the last byte of a
 * transfer. To let i2c_stop() decide which byte is last, i2c_write() buffers
 * each byte and flushes the previous one (without STOP) before storing the new
 * one. i2c_stop() then flushes the final buffered byte with STOP=1.
 */
static uint8_t _last_byte = 0;
static bool _has_byte = false;

static void _flush_byte(bool stop) {
    while (!(I2C0_STATUS & IC_STATUS_TFNF)); /* wait for TX FIFO space */
    uint32_t cmd = (uint32_t)_last_byte;
    if (stop) cmd |= IC_DATA_CMD_STOP;
    I2C0_DATA_CMD = cmd;
    _has_byte = false;
}

void i2c_init(void) {
    /* 1. Release I2C0, IO_BANK0, and PADS_BANK0 from reset.
     *
     * Power-on RESETS_RESET = 0x1FFFFFFF  -  every peripheral starts in reset.
     * The atomic CLR alias clears all three bits in a single write. */
    RESETS_RESET_CLR = RESET_I2C0 | RESET_IO_BANK0 | RESET_PADS_BANK0;
    const uint32_t mask = RESET_I2C0 | RESET_IO_BANK0 | RESET_PADS_BANK0;
    while ((RESETS_RESET_DONE & mask) != mask);

    /* 2. Configure GPIO pads for I2C.
     *
     * Both pins are configured identically: Schmitt trigger for noise rejection,
     * internal pull-up to idle both lines high, IE=1 so the SDA state is readable
     * by the controller (clock stretching on SCL also needs the input path live). */
    PADS_BANK0_GPIO(4) = PAD_SCHMITT | PAD_PUE | PAD_DRIVE_4 | PAD_IE; /* SDA */
    PADS_BANK0_GPIO(5) = PAD_SCHMITT | PAD_PUE | PAD_DRIVE_4 | PAD_IE; /* SCL */

    /* 3. Route GPIO4/GPIO5 to I2C0 via the IO mux (FUNCSEL=3, Table 3 1.2.3).
     *
     * The peripheral drives open-drain signaling through the pad  -  it pulls the
     * line low to assert 0 and releases it (high-Z) to let the pull-up assert 1. */
    IO_BANK0_GPIO_CTRL(4) = FUNCSEL_I2C; /* GPIO4 -> I2C0 SDA */
    IO_BANK0_GPIO_CTRL(5) = FUNCSEL_I2C; /* GPIO5 -> I2C0 SCL */

    /* 4. Configure the DW APB I2C controller.
     *
     * IC_ENABLE must be 0 before writing IC_CON or the SCL count registers.
     * Master mode, standard speed (100 kHz), 7-bit addressing, slave disabled,
     * repeated START enabled so we can chain transactions without a STOP. */
    I2C0_ENABLE = 0;
    I2C0_CON =
        IC_CON_MASTER_MODE | IC_CON_SPEED_STD | IC_CON_IC_RESTART_EN | IC_CON_IC_SLAVE_DISABLE;

    /* 5. Set SCL high/low counts for 100 kHz at 12 MHz peripheral clock. */
    I2C0_SS_SCL_HCNT = SS_SCL_HCNT;
    I2C0_SS_SCL_LCNT = SS_SCL_LCNT;

    /* 6. Enable the controller. */
    I2C0_ENABLE = 1;
}

void i2c_set_addr(uint8_t addr) {
    /* IC_TAR holds the 7-bit target slave address for the next transaction.
     * Disable the controller around the write to guarantee no in-flight transfer
     * picks up a half-written address. */
    I2C0_ENABLE = 0;
    I2C0_TAR = addr & 0x7Fu;
    I2C0_ENABLE = 1;
    _has_byte = false;
}

void i2c_start(void) {
    /* The DW APB I2C generates a START automatically on the first write to
     * IC_DATA_CMD. Clear any previous abort (NACK / arbitration loss) so the
     * controller is ready to drive the bus again. */
    (void)I2C0_CLR_TX_ABRT;
    _has_byte = false;
}

void i2c_write(uint8_t data) {
    /* Flush the previously buffered byte without STOP, then buffer this one.
     * The deferred-flush approach lets i2c_stop() attach STOP to the last byte
     * rather than the second-to-last. */
    if (_has_byte) _flush_byte(false);
    _last_byte = data;
    _has_byte = true;
}

void i2c_stop(void) {
    /* Flush the final buffered byte with STOP=1 so the controller issues a STOP
     * condition after it is transmitted, then wait for the STOP to appear on the
     * bus before returning  -  guarantees the bus is idle before the next call. */
    if (_has_byte) _flush_byte(true);
    while (!(I2C0_RAW_INTR_STAT & IC_INTR_STOP_DET));
    (void)I2C0_CLR_STOP_DET;
}
