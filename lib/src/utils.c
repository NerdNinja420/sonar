#include "utils.h"
#include "startup.h"

uint32_t cycles(void) {
    uint32_t c;
    __asm__ volatile("csrr %0, mcycle" : "=r"(c));
    return c;
}

void delay_ms(uint32_t ms) {
    const uint32_t start = cycles();
    const uint32_t target = ms * (CLK_SYS_HZ / 1000u);
    while (cycles() - start < target);
}

void delay_us(uint32_t us) {
    const uint32_t start = cycles();
    const uint32_t target = us * (CLK_SYS_HZ / 1000000u);
    while (cycles() - start < target);
}
