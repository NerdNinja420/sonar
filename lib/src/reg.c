#include "reg.h"

volatile uint32_t *PADS_BANK0_GPIO(uint8_t n) {
    // offset +0 holds reg VOLTAGE_SELECT not a GPIO
    return PADS_BANK0_BASE + 1 + n;
}

volatile uint32_t *IO_BANK0_CTRL_GPIO(uint8_t n) {
    // [STATUS_0][CTRL_0][STATUS_1][CTRL_1]...
    return IO_BANK0_BASE + 1 + 2 * n;
}

volatile uint32_t *IO_BANK0_STATUS_GPIO(uint8_t n) {
    return IO_BANK0_BASE + 2 * n;
}
