CC      = riscv64-elf-gcc
OBJCOPY = riscv64-elf-objcopy
SIZE    = riscv64-elf-size
OBJDUMP = riscv64-elf-objdump
GDB     = riscv64-elf-gdb

SRCDIR = src
BUILD  = build
TARGET = main

LIBDIR  = lib
LIBSRCS = $(wildcard $(LIBDIR)/src/*.c)
LIBOBJS = $(LIBSRCS:$(LIBDIR)/src/%.c=$(BUILD)/$(LIBDIR)/%.o)
STARTUP = $(BUILD)/$(LIBDIR)/startup.o

CSRCS  = $(wildcard $(SRCDIR)/*.c)
ASRCS  = $(wildcard $(SRCDIR)/*.S)
OBJS   = $(CSRCS:$(SRCDIR)/%.c=$(BUILD)/%.o) $(ASRCS:$(SRCDIR)/%.S=$(BUILD)/%.o) \
         $(filter-out $(STARTUP),$(LIBOBJS))
DEPS   = $(STARTUP:.o=.d) $(OBJS:.o=.d)

ARCH = \
	-march=rv32imac_zicsr_zifencei \
	-mabi=ilp32 \
	-mcmodel=medany

OPT ?= -Os

CFLAGS = \
	$(ARCH) \
	$(OPT) \
	-Wall -Wextra -Werror -Wno-unused \
	-ffreestanding \
	-ffunction-sections \
	-fdata-sections \
	-MMD -MP \
	-I$(LIBDIR)/include \
	-g3

LDFLAGS = \
	$(ARCH) \
	-T linker.ld \
	-nostartfiles \
	-Wl,--gc-sections \
	-Wl,-Map=$(BUILD)/$(TARGET).map \
	-Wl,--print-memory-usage \
	-specs=nano.specs \
	-u _printf_float \
	-lgcc \
	-g3

OCD       = openocd
OCD_IFACE = interface/cmsis-dap.cfg
OCD_TGT   = target/rp2350-riscv.cfg
OCD_SPEED = 5000
OCD_FLAGS = -f $(OCD_IFACE) -c "adapter speed $(OCD_SPEED)" \
            -c "set USE_CORE 0" -f $(OCD_TGT) \
            -c "riscv set_mem_access sysbus"
OCD_RESET = tools/dm-reset.tcl
GDB_PORT  = 3333

BAUD = 115200
PORT = /dev/ttyACM0

.PHONY: all flash reset gdb gdbserver rescue monitor size disasm clean force

all: $(BUILD)/$(TARGET).elf $(BUILD)/$(TARGET).bin
	@echo "Size report:"
	$(SIZE) $(BUILD)/$(TARGET).elf

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/$(TARGET).elf: $(STARTUP) $(OBJS) | $(BUILD)
	$(CC) $(STARTUP) $(OBJS) $(LDFLAGS) -o $@

$(BUILD)/$(TARGET).bin: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O binary $< $@

OPTSTAMP = $(BUILD)/.optflags

force:

$(OPTSTAMP): force | $(BUILD)
	@[ "$$(cat $@ 2>/dev/null)" = "$(OPT)" ] || echo "$(OPT)" > $@

$(BUILD)/%.o: $(SRCDIR)/%.c $(OPTSTAMP) | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: $(SRCDIR)/%.S $(OPTSTAMP) | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/$(LIBDIR)/%.o: $(LIBDIR)/src/%.c $(OPTSTAMP) | $(BUILD)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

flash: all
	$(OCD) $(OCD_FLAGS) -c "program $(BUILD)/$(TARGET).elf verify exit"
	$(OCD) -c "set ADAPTER_SPEED $(OCD_SPEED); set _ {}" -f $(OCD_RESET)

reset:
	$(OCD) -c "set ADAPTER_SPEED $(OCD_SPEED); set _ {}" -f $(OCD_RESET)

gdbserver:
	$(OCD) $(OCD_FLAGS)

gdb: flash
	$(OCD) $(OCD_FLAGS) >/dev/null 2>&1 & \
	OCD_PID=$$!; \
	trap "kill $$OCD_PID 2>/dev/null" EXIT; \
	python3 -c "import socket;\
[socket.create_connection(('127.0.0.1',$(GDB_PORT)),0.1).close() for _ in iter(int,1)]" 2>/dev/null; \
	$(GDB) -q $(BUILD)/$(TARGET).elf \
		-ex "target extended-remote :$(GDB_PORT)" \
		-ex "python gdb.events.gdb_exiting.connect(lambda e: gdb.execute('monitor resume'))" \
		-ex "monitor reset halt" \
		-ex "maintenance flush register-cache" \
		-ex "layout split" \
		-ex "break main" \
		-ex "continue"

rescue:
	$(OCD) -f $(OCD_IFACE) -c "adapter speed $(OCD_SPEED)" -f target/rp2350-rescue.cfg

monitor:
	picocom -b $(BAUD) $(PORT)

size: $(BUILD)/$(TARGET).elf
	$(SIZE) -A -x $(BUILD)/$(TARGET).elf

FUNC  ?=
COLOR ?= terminal
JUMPS ?= off
disasm: $(BUILD)/$(TARGET).elf
	$(OBJDUMP) -d -S -l --source-comment='  // ' \
		--disassembler-color=$(COLOR) --visualize-jumps=$(JUMPS) \
		$(if $(FUNC),--disassemble=$(FUNC),-j .text) $(BUILD)/$(TARGET).elf

clean:
	rm -rf $(BUILD)

-include $(DEPS)

# Targets
#
#     all        build build/main.elf and build/main.bin
#     flash      program over SWD into the running RISC-V core, then DM reset.
#                No BOOTSEL, no power-cycle. Note the missing `reset` on the
#                openocd line - see tools/dm-reset.tcl.
#     reset      pulse ndmreset and release the Debug Module. Also the unstick
#                button when a run leaves the chip halted in the Arm boot ROM.
#     gdbserver  leave a GDB server on :3333 for an interactive session
#     gdb        flash, start that server, attach GDB, break at main.
#                Depends on `flash`, not `all`, on purpose: gdb reads symbols
#                from the ELF, so the image on the chip must be the same build,
#                and `flash` ends with the DM reset that leaves the chip in a
#                known state. Attaching to a board left halted by an earlier
#                session reports "undefined debug reason 8 (UNDEFINED) - target
#                needs reset"; `monitor reset halt` then does not reset, and
#                since main() runs once at startup a breakpoint on it can never
#                be reached.
#     rescue     CTRL.RESCUE_RESTART in the RP-AP at 0x80000, in the always-on
#                power domain. Halts the boot ROM before flash or USB boot. The
#                "nothing else attaches" button - no reset pin, no BOOTSEL.
#     monitor    picocom on the probe's UART bridge
#     size       per-section sizes in hex
#     disasm     source-interleaved disassembly, coloured (FUNC=name for one
#                function, JUMPS=color for branch arrows)
#     clean      remove build/
#
#
# Source files
#
# C and assembly mix freely in one binary. Use .S with a CAPITAL S: it is run
# through the C preprocessor before the assembler, so #define and #include work.
# A lowercase .s goes straight to the assembler and #define is a syntax error.
# gcc dispatches on the extension - .S goes cpp -> as, and -march/-mabi reach
# the assembler exactly as they reach the compiler.
#
#
# Command reference
#
# riscv64-elf-gcc \
#     -march=rv32imac_zicsr_zifencei
#                         # Hazard3's ISA as used here: RV32I base, M
#                         # (mul/div), A (atomics), C (compressed), plus Zicsr
#                         # (CSR access - needed for mtvec/mie/mstatus, split
#                         # out of the base ISA by the 20191213 spec, so GCC
#                         # rejects csrw without it) and Zifencei.
#                         # RP2350's Hazard3 also implements zba/zbb/zbs/zbkb/
#                         # zcb/zcmp (datasheet 3.8), but there is no matching
#                         # newlib multilib, so the base string is what links
#                         # out of the box.
#     -mabi=ilp32         # soft float; Hazard3 has no FPU, so no -mfpu and no
#                         # -mfloat-abi=hard as on the Cortex-M33 side
#     -mcmodel=medany     # pc-relative (auipc) symbol addressing
#     $(OPT)              # optimisation level, default -Os. Override per
#                         # invocation - `make OPT=-O0` - when you are about to
#                         # step through this code in gdb, or want `make disasm`
#                         # to read in source order: -O0 keeps every C statement
#                         # a contiguous run of instructions, the optimiser does
#                         # not. build/.optflags records the level the objects
#                         # were built at, so switching forces a rebuild on its
#                         # own; `make clean` is never needed to change it.
#     -ffreestanding      # no host stdlib runtime assumptions
#     -ffunction-sections # one ELF section per function (enables --gc-sections)
#     -fdata-sections     # one ELF section per variable  (enables --gc-sections)
#     -MMD -MP            # auto-generate header dependency files
#     -g3                 # maximum DWARF debug info. On at every optimisation
#                         # level, deliberately: DWARF is not a loadable section
#                         # so it costs nothing in flash, and without it gdb and
#                         # objdump -S have no line table to work from - -g0
#                         # leaves `make disasm` printing bare assembly.
#
# riscv64-elf-ld (via gcc) \
#     build/lib/startup.o     # reset stub, boot block, .data/.bss setup, clock
#                             # bring-up, and the cycle-counter timing declared
#                             # in startup.h. Linked first, ahead of main.o and
#                             # the uart, i2c and oled objects, all compiled
#                             # from lib/src/ with the flags above. #include
#                             # <startup.h> for cycles() and delay_ms();
#                             # --gc-sections drops whatever goes uncalled.
#     -T linker.ld            # memory layout script
#     -nostartfiles           # we provide _reset_handler, not crt0
#     --gc-sections           # drop unreferenced functions and data
#     -Map build/main.map     # write symbol map for size inspection
#     --print-memory-usage    # print flash/RAM usage after link
#     -specs=nano.specs       # newlib-nano (small printf / stdlib)
#     -lgcc                 # compiler runtime. Not optional: Hazard3 has no FPU,
#                             # so every float operation becomes a call to
#                             # __addsf3 / __mulsf3 / __fixsfsi and friends, which
#                             # live in libgcc. Also 32-bit div/mod helpers.
#
# openocd \                         # Raspberry Pi's fork: mainline cannot drive
#                                   # a RISC-V DM behind an ADIv6 AP, and
#                                   # probe-rs's RP235x target knows only
#                                   # Armv8-M cores.
#                                   #     yay -S openocd-raspberrypi-git
#     -f interface/cmsis-dap.cfg    # Raspberry Pi Debug Probe is CMSIS-DAPv2.
#                                   # Needs probe firmware >= 2.3.1 (lsusb -v:
#                                   # bcdDevice). 2.3.0 leaves its DAP thread
#                                   # suspended after any USB bus reset - a
#                                   # reboot or sleep with the probe plugged in
#                                   # is enough - while the UART bridge keeps
#                                   # working. Every run then dies on the very
#                                   # first command, "CMSIS-DAP command CMD_INFO
#                                   # failed", and only a replug (power cycle)
#                                   # recovers it; a software usbreset does not.
#                                   # debugprobe issue #201, fixed in 2.3.1.
#     -c "adapter speed 5000"       # SWCLK in kHz
#     -c "set USE_CORE 0"           # single core, and it must be set before the
#                                   # target config below is sourced. That config
#                                   # defaults to USE_CORE=SMP, which puts both
#                                   # harts in an -rtos hwthread group and hands
#                                   # gdb core1 as a second thread. Stepping that
#                                   # thread returns success but never produces a
#                                   # stop, and gdb tracks "is the inferior
#                                   # running" as ONE global flag - so one stray
#                                   # step wedges the session and everything
#                                   # after it answers notStopped. It also spams
#                                   # "core1 halted due to debug-request".
#                                   # startup.c never launches core1.
#     -f target/rp2350-riscv.cfg    # two `riscv` targets on AP 0xa000 plus a
#                                   # rp2040_flash bank at 0x10000000
#     -c "riscv set_mem_access sysbus"
#                                   # route memory reads through the DM's System
#                                   # Bus Access instead of the program buffer:
#                                   # twice as fast, and it silences ~50
#                                   # "Re-reading memory from ..." warnings per
#                                   # verify.
#     -c "program main.elf verify exit"
#
# picocom \
#     -b 115200           # baud rate - must match uart_init() argument
#     /dev/ttyACM0        # USB-CDC serial port exposed by the debug probe
#
# riscv64-elf-size \
#     -A                  # System V format - one line per section
#     -x                  # print sizes and addresses in hex
#     build/main.elf
#
# riscv64-elf-objdump \       # `make disasm` - see each C line next to the
#     -d                      # instructions it compiled to
#     -S                      # interleave the original source
#     -l                      # label it with file:line
#     --source-comment='  // ' # indent the C so it never blurs into the asm
#     --disassembler-color=terminal
#                             # colour mnemonics, registers and immediates, but
#                             # only when stdout is a tty. objdump defaults to
#                             # `off`, which is why a plain `objdump -d` is
#                             # always grey. `make disasm COLOR=on` forces it
#                             # through a pipe - `make disasm | less -R`.
#     --visualize-jumps=off   # ASCII art arrows from each branch to its target,
#                             # which is how you see a loop in a listing. Off by
#                             # default: the arrow gutter indents every line, and
#                             # unlike the colour above it has no tty detection,
#                             # so it would also land in a redirected file. Turn
#                             # it on per invocation - `make disasm JUMPS=color`,
#                             # or JUMPS=on for uncoloured arrows.
#     -j .text                 # whole image, or:
#     --disassemble=main       # one function - `make disasm FUNC=main`
#     build/main.elf
#
#     Needs -O0 and -g3 above. Under -Os the line table still exists, but the
#     optimiser reorders and merges instructions across statements, so the
#     mapping from C line to instruction stops meaning anything.
#
#     Note int64_t on RV32 lives in a register PAIR (a0/a1), so 64-bit
#     arithmetic disassembles into long sltu carry chains. Use int32_t if you
#     want the short textbook listing.
#
#
# Why the boot block matters
# --------------------------
#
# Each processor socket on RP2350 holds either a Cortex-M33 or a Hazard3; the
# other is held in reset with its clocks gated, selected by the ARCHSEL
# register sampled when processor reset is released (datasheet 3.9). ARCHSEL
# defaults to Arm.
#
# The switch is automatic: the boot ROM comes up in Arm mode, scans the first
# 4 kB of flash, finds the IMAGE_DEF in startup.c whose CPU field says RISC-V,
# writes ARCHSEL and warm-resets both cores. On the second pass image and
# processor agree and it launches (datasheet 3.9.1). Break the IMAGE_DEF and
# the chip simply stays Arm and never runs your code.
