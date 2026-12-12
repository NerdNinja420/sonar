/*
 * RP2350 linker script — bare-metal RISC-V (Hazard3), no SDK
 *
 * Memory regions (datasheet section 2.2):
 *   FLASH  XIP region at 0x10000000, 2MB on Pico 2
 *   SRAM   striped banks 0-7 at 0x20000000, 512KB
 *          banks 8-9 (non-striped) at 0x20080000, 8KB
 *
 * The memory map is identical to the Arm script — it is a property of the chip,
 * not of the processor socket. What changes is everything to do with entry and
 * addressing:
 *
 *   - no vector table at flash offset 0 (see .text.reset below)
 *   - __global_pointer$ must exist for linker relaxation
 *   - RISC-V GCC emits .sdata/.sbss/.srodata "small data" sections that the Arm
 *     script never has to account for
 */
MEMORY {
    FLASH (rx)  : ORIGIN = 0x10000000, LENGTH = 2048K
    SRAM  (rwx) : ORIGIN = 0x20000000, LENGTH = 512K
}

ENTRY(_reset_handler)

SECTIONS {
    .text : {
        /*
         * Entry stub first.
         *
         * On Armv8-M this slot holds the vector table because the hardware reads
         * the initial SP from [0x10000000+0] and the reset handler from
         * [0x10000000+4]. RISC-V has no such hardware convention. The boot ROM's
         * default rule is "enter the image at its lowest address" (datasheet
         * 5.9.5.2), so the lowest address must be a real instruction.
         *
         * Our IMAGE_DEF also carries an explicit ENTRY_POINT item naming
         * _reset_handler, which takes priority. Pinning the stub here anyway
         * means both paths land in the same place — belt and braces, and it
         * keeps `objdump -d` output starting where you expect.
         */
        KEEP(*(.text.reset))

        /*
         * IMAGE_DEF block must appear within the first 4KB of flash and must be
         * word-aligned (datasheet 5.9.1). Placing it right after the ~14-byte
         * entry stub satisfies both. KEEP prevents --gc-sections from removing
         * it since nothing in the code references it — only the boot ROM reads it.
         */
        . = ALIGN(4);
        KEEP(*(.boot_block))

        *(.text .text.*)
        *(.rodata .rodata.*)

        /*
         * .srodata: read-only constants small enough for gp-relative addressing.
         * Emitted only by the RISC-V back end.
         */
        *(.srodata .srodata.*)

        . = ALIGN(4);
        _text_end = .;
    } > FLASH

    /*
     * .data: initialised globals and static variables.
     *
     * Two addresses matter:
     *   LMA (Load Memory Address) — where the data is stored in flash
     *   VMA (Virtual/Runtime Address) — where the CPU reads it at runtime
     *
     * "AT > FLASH" keeps the LMA consecutive with .text in flash.
     * The startup code copies bytes from LMA to VMA before main() runs.
     */
    .data : {
        . = ALIGN(8);

        /*
         * __global_pointer$ — the anchor for RISC-V linker relaxation.
         *
         * A 32-bit absolute address normally costs two instructions
         * (lui/auipc + addi). If gp holds a known value, the linker can rewrite
         * any access within plus or minus 2KB of gp into one gp-relative instruction. It only
         * performs that rewrite when this exact symbol is defined, and it assumes
         * gp == this symbol's value at runtime — which is why the entry stub
         * loads it before touching anything else.
         *
         * The +0x800 offset centres the plus or minus 2KB window: gp sits 2KB above the start
         * of writable data, so the window covers .sdata and .sbss on both sides.
         */
        __global_pointer$ = . + 0x800;

        _data_start = .;        /* VMA start (SRAM) */
        *(.data .data.*)
        *(.sdata .sdata.*)      /* small initialised data, gp-addressable */
        . = ALIGN(4);
        _data_end = .;          /* VMA end (SRAM) */
    } > SRAM AT > FLASH

    _data_load = LOADADDR(.data);   /* LMA (flash) — source for startup copy */

    /*
     * .bss: uninitialised globals and zero-initialised statics.
     * No flash storage — startup code zeroes this region before main().
     *
     * .sbss comes first so that it stays adjacent to .sdata, keeping both inside
     * the plus or minus 2KB gp window rather than pushed out past a large .bss array.
     */
    .bss (NOLOAD) : {
        _bss_start = .;
        *(.sbss .sbss.*)
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(4);
        _bss_end = .;
    } > SRAM

    /*
     * Stack grows downward from the top of SRAM.
     *
     * On Arm, word 0 of the vector table is loaded into MSP by hardware before
     * any code runs. Nothing does that here: sp is set by `la sp, _stack_top` in
     * the entry stub, and the same value is duplicated into the IMAGE_DEF
     * ENTRY_POINT item so the boot ROM sets it too.
     */
    _stack_top = ORIGIN(SRAM) + LENGTH(SRAM);
    _heap_limit = _stack_top - 16K;

    /*
     * Unwind tables for a freestanding binary that never throws and never
     * unwinds. Dropping them keeps the flash image and the .map readable.
     */
    /DISCARD/ : {
        *(.eh_frame)
        *(.eh_frame_hdr)
    }
}
