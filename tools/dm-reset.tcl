# Reset the RP2350 processors via the RISC-V Debug Module, then let go.
#
# Why this exists instead of OpenOCD's own `reset`:
#
# `program ... verify reset exit` is flaky on this chip. Its reset asserts
# ndmreset, after which ARCHSEL reverts to its default and the Cortex-M33 comes
# up running the boot ROM, which is supposed to re-read flash, see the RISC-V
# IMAGE_DEF and switch back. But OpenOCD keeps examining the RISC-V harts across
# that window, and roughly one run in five the chip is left halted in the Arm
# boot ROM instead of running RISC-V code:
#
#     Info : [rp2350.dap.core0] unavailable.
#     Error: [rp2350.dap.core0] Examination failed
#
# At that point `probe-rs info` shows a full Cortex-M33 CoreSight tree (DWT,
# FPB, ITM, ETM, TPIU) - the chip really is in Arm mode with the Hazard3s held
# in reset, which is exactly what dmstatus.allunavail=1 reports from the RISC-V
# side.
#
# The architecture switch needs the boot ROM to run undisturbed. So: pulse
# ndmreset, drop dmactive to release the Debug Module completely, and exit. No
# polling, no re-examination, nothing for the boot ROM to trip over.

adapter driver cmsis-dap
if { ![info exists ADAPTER_SPEED] } { set ADAPTER_SPEED 5000 }
adapter speed $ADAPTER_SPEED
transport select swd

swd newdap rp2350 cpu -expected-id 0x4c013477
dap create rp2350.dap -chain-position rp2350.cpu -adiv6
target create rp2350.dm mem_ap -dap rp2350.dap -ap-num 0xa000

init
targets rp2350.dm

proc dmw {a v} { write_memory $a 32 [list $v] }

# dmcontrol: [1] ndmreset, [0] dmactive
dmw 0x40 0x00000001
dmw 0x40 0x00000003
dmw 0x40 0x00000001
dmw 0x40 0x00000000

shutdown
