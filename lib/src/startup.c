#include "startup.h"

#include <stdint.h>

#include "reg.h"

/* Crystal oscillator registers. Page 560. */
#define XOSC_BASE 0x40048000u
#define XOSC_CTRL REG(XOSC_BASE + 0x00u)
#define XOSC_STATUS REG(XOSC_BASE + 0x04u)

/* Clock generator registers. Each clock has a CTRL, DIV and SELECTED register. Page 538. */
#define CLOCKS_BASE 0x40010000u
#define CLK_REF_CTRL REG(CLOCKS_BASE + 0x30u)
#define CLK_REF_SELECTED REG(CLOCKS_BASE + 0x38u)
#define CLK_SYS_CTRL REG(CLOCKS_BASE + 0x3cu)
#define CLK_SYS_SELECTED REG(CLOCKS_BASE + 0x44u)
#define CLK_PERI_CTRL REG(CLOCKS_BASE + 0x48u)

/*
 * RP2350 Hazard3 (RV32IMAC) startup.
 *
 * Differences from the Cortex-M33 version of this file:
 *
 *   - No vector table at address 0. Armv8-M hardware loads MSP from word 0 and
 *     PC from word 1 of flash. RISC-V has no such convention: the boot ROM
 *     either jumps to the lowest address of the image, or to an address the
 *     IMAGE_DEF names explicitly. Nothing loads sp for us at reset, so the
 *     entry stub does it in software.
 *   - No VTOR. Trap entry is CSR mtvec, written by software.
 *   - No FPU. Hazard3 is integer-only, so we build -mabi=ilp32 (soft float)
 *     and there is no CPACR-equivalent to unlock.
 *   - gp must be initialised. RISC-V GCC + linker relaxation turn absolute
 *     loads of nearby globals into single gp-relative instructions, which only
 *     works if gp actually holds __global_pointer$.
 */

/*
 * Linker symbols  -  use &sym to get the address, never dereference as a variable.
 * The linker assigns these symbols to specific memory locations defined in linker.ld.
 */
extern uint32_t _data_load;  /* LMA of .data in flash  -  copy source */
extern uint32_t _data_start; /* VMA start of .data in SRAM  -  copy dest */
extern uint32_t _data_end;   /* VMA end of .data in SRAM */
extern uint32_t _bss_start;  /* Start of .bss in SRAM */
extern uint32_t _bss_end;    /* End of .bss in SRAM */
extern uint32_t _stack_top;  /* Top of SRAM; loaded into sp by the entry stub */
extern uint32_t _heap_limit; /* Maximum address heap can grow before interfering with stack */

void _reset_handler(void);
void _start_c(void);
void _trap_entry(void);
int main(void);

/*
 * RP2350 IMAGE_DEF boot block  -  the boot ROM scans the first 4KB of flash for this
 * marker sequence before handing control to user code. Without it the chip enters
 * BOOTSEL (USB mass storage) mode instead of running the binary.
 *
 * RISC-V IMAGE_DEF, extended with an explicit entry point (datasheet 5.9.5.2 for
 * the minimum block, 5.9.3.4 for the ENTRY_POINT item):
 *
 *  Word  Value       Meaning
 *  0     0xffffded3  PICOBIN_BLOCK_MARKER_START
 *  1     0x11010142  IMAGE_TYPE item, 1 word: EXE, RISC-V, RP2350
 *                      byte 0 = 0x42  item type IMAGE_TYPE, 1-byte size field
 *                      byte 1 = 0x01  item is 1 word long
 *                      byte 2-3 = 0x1101  nibbles: [chip=1 RP2350][cpu=1 RISC-V]
 *                                                 [security=0 unspecified][type=1 EXE]
 *  2     0x00000344  ENTRY_POINT item, 3 words
 *                      byte 0 = 0x44  item type ENTRY_POINT
 *                      byte 1 = 0x03  item is 3 words long (header + pc + sp)
 *  3     &_reset_handler  initial pc
 *  4     &_stack_top      initial sp
 *  5     0x000004ff  BLOCK_ITEM_LAST; the 16-bit size field counts the words of
 *                    all preceding items: 1 (IMAGE_TYPE) + 3 (ENTRY_POINT) = 4
 *  6     0x00000000  LINK offset = 0 -> self-referential single-block loop
 *  7     0xab123579  PICOBIN_BLOCK_MARKER_END
 *
 * The Arm build gets away with the 20-byte minimum block because the boot ROM
 * falls back to reading pc/sp out of the Cortex-M vector table. On RISC-V the
 * fallback is "enter at the lowest address in the image", and sp is not set at
 * all  -  hence the explicit item. PICOBIN_BLOCK_ITEM_1BS_VECTOR_TABLE is not a
 * legal item on RISC-V: mtvec is a trap vector, not a program entry point.
 */
__attribute__((section(".boot_block"), used)) static const uint32_t boot_block[8] = {
    0xffffded3u,
    0x11010142u,
    0x00000344u,
    (uint32_t)&_reset_handler,
    (uint32_t)&_stack_top,
    0x000004ffu,
    0x00000000u,
    0xab123579u,
};

/*
 * First instructions executed after the boot ROM jumps to us.
 *
 * naked: no prologue, no epilogue. There is no valid stack yet, so the compiler
 * must not be allowed to spill anything. Placed in .text.reset, which linker.ld
 * pins to the lowest flash address so that the boot ROM's default RISC-V entry
 * rule ("enter at the lowest address") lands here too, not just the explicit
 * ENTRY_POINT above.
 *
 *   la gp, __global_pointer$  must be assembled with relaxation off. Relaxation
 *   rewrites `auipc/addi` pairs that target a symbol within 2KB of gp into a
 *   single gp-relative addi  -  applied to this instruction it would produce
 *   `addi gp, gp, 0`, i.e. gp initialising itself from garbage.
 */
__attribute__((naked, section(".text.reset"))) void _reset_handler(void) {
    __asm__ volatile(".option push\n"
                     ".option norelax\n"
                     "la gp, __global_pointer$\n"
                     ".option pop\n"
                     "la sp, _stack_top\n"
                     "j  _start_c\n");
}

/*
 * Trap handler. mtvec is written in DIRECT mode (bit 0 clear), so every
 * exception and interrupt lands here regardless of cause. Spinning with wfi
 * keeps the debug module responsive; read mcause/mepc/mtval in GDB to find out
 * what happened. Hazard3 requires mtvec to be word-aligned in direct mode.
 */
__attribute__((naked, aligned(4))) void _trap_entry(void) {
    __asm__ volatile("1: wfi\n"
                     "   j 1b\n");
}

/*
 * Brings up the C runtime before calling main():
 *
 *   1. mtvec   -  point traps at a handler we own.
 *   2. mie/mstatus  -  interrupts off until something asks for them.
 *   3. .data   -  copy initialised globals from flash (LMA) to SRAM (VMA).
 *   4. .bss    -  zero uninitialised globals (C11 6.7.9p10).
 *   5. clocks  -  XOSC -> CLK_REF -> CLK_SYS -> CLK_PERI; the boot ROM leaves
 *                 CLK_PERI disabled, which prevents UART0 from transmitting.
 *   6. mcycle  -  release the cycle counter so delay_ms() needs no setup.
 */
void _start_c(void) {
    /* 1. mtvec: bits [31:2] = base, bits [1:0] = MODE. 0 = DIRECT. */
    __asm__ volatile("csrw mtvec, %0" ::"r"((uint32_t)&_trap_entry) : "memory");

    /* 2. Machine interrupt-enable bits off; mstatus.MIE (bit 3) off. */
    __asm__ volatile("csrw mie, zero");
    __asm__ volatile("csrci mstatus, 8");

    /* 3. Copy .data from flash LMA to SRAM VMA, word-by-word (linker guarantees alignment). */
    uint32_t *src = &_data_load;
    uint32_t *dst = &_data_start;
    while (dst < &_data_end) *dst++ = *src++;

    /* 4. Zero .bss. */
    dst = &_bss_start;
    while (dst < &_bss_end) *dst++ = 0u;

    /* 5. Clock init. These blocks are in the always-on/APB domain and are
     *    identical for both architectures  -  clocks belong to the chip, not to
     *    the processor socket.
     *
     *   a) XOSC: start the 12 MHz crystal and wait until it is stable. */
    XOSC_CTRL = (0xfabu << 12) |
                0xaa0u; // ENABLE = 0xfab, the only value that turns it on. FREQ_RANGE = 1-15 MHz
    while (!(XOSC_STATUS & (1u << 31))); // STABLE

    /*   b) clk_ref from XOSC. */
    CLK_REF_CTRL = 2u; // SRC = 2: XOSC
    while (!(CLK_REF_SELECTED & (1u << 2)));

    /*   c) clk_sys from clk_ref.
     *
     *      Reset value is SRC=1/AUXSRC=2, i.e. clk_sys off the ring oscillator,
     *      whose frequency is uncalibrated and temperature-dependent. Since
     *      clk_peri is derived from clk_sys below, leaving it on ROSC would make
     *      the UART baud rate a guess. Both are glitchless muxes, hence the poll.
     *      12 MHz is also what the XIP QSPI divider was set up for by the boot
     *      ROM, so instruction fetch from flash keeps working across the switch. */
    CLK_SYS_CTRL = 0u; // SRC = 0: clk_ref
    while (!(CLK_SYS_SELECTED & (1u << 0)));

    /*   d) clk_peri on, from clk_sys. */
    CLK_PERI_CTRL = 1u << 11; // ENABLE. AUXSRC = 0: clk_sys

    /* 6. Start mcycle, the CPU's cycle counter. Bit 0 of mcountinhibit stops it and is set at
     *    reset, so without this delay_ms() would never return. */
    __asm__ volatile("csrci mcountinhibit, 1");

    main();
    while (1) __asm__ volatile("wfi"); /* trap if main() returns */
}

static uint8_t *heap_top = (uint8_t *)&_bss_end;

/*
 * Bump allocator behind malloc(), which newlib's float printing needs. The heap starts right
 * after .bss and stops at _heap_limit, which linker.ld leaves below the stack.
 */
void *_sbrk(int incr) {
    if (heap_top + incr >= (uint8_t *)&_heap_limit) return (void *)-1;
    uint8_t *temp = heap_top;
    heap_top += incr;
    return temp;
}
