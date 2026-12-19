#!/bin/sh
set -eu
cd "$(dirname "$0")"
mkdir -p build
CC=${ARM_CC:-arm-none-eabi-gcc}
OBJCOPY=${ARM_OBJCOPY:-arm-none-eabi-objcopy}
NM=${ARM_NM:-arm-none-eabi-nm}
# CPULOG=1 ./build.sh: a test build with the CPU log (one line a second to the card while the transport runs);
# releases have none (2026-12-11).
CPULOG_FLAG=$( [ "${CPULOG:-0}" = 1 ] && echo -DTANZ_CPULOG=1 || echo -DTANZ_CPULOG=0 )
# The name on the Tools page (2026-12-17). RELEASE=1: the release name in src/build_label.h; refused from uncommitted
# code or with the CPU log. Otherwise the first 7 characters of the commit, with "c" after them for the CPU log, or
# "unsaved" from uncommitted code (the card tool refuses that one). Commit first, then build. The files the build
# itself writes do not count as uncommitted code.
rm -f build/label.txt                       # written again only when the build ends
if git rev-parse HEAD >/dev/null 2>&1; then
  DIRTY=$(git status --porcelain --untracked-files=all -- src tools build.sh)
  COMMIT=$(git rev-parse HEAD | cut -c1-7)
else DIRTY="(not a git copy)"; COMMIT=; fi
if [ "${RELEASE:-0}" = 1 ]; then
  [ -z "$DIRTY" ] || { echo "RELEASE=1 refused: uncommitted code:"; echo "$DIRTY"; exit 1; }
  [ "${CPULOG:-0}" = 1 ] && { echo "RELEASE=1 refused: the CPU log is on"; exit 1; }
  LABEL=$(sed -n 's/^#define BUILD_LABEL "\(.*\)"$/\1/p' src/build_label.h)
elif [ -n "$DIRTY" ]; then LABEL=unsaved
elif [ "${CPULOG:-0}" = 1 ]; then LABEL=${COMMIT}c
else LABEL=$COMMIT; fi
[ -n "$LABEL" ] || { echo "no build name"; exit 1; }
echo "Build name on the Tools page: $LABEL"
# Hot DSP loops (tape_fast_m7.c, dsp_fast_m7.c) build at -O2; all other M7
# code stays at -Os. No fast-math: float semantics are unchanged.
M7_FLAGS="-mcpu=cortex-m7 -mfpu=fpv5-d16 -mthumb -mfloat-abi=hard -ffreestanding -nostdlib -fno-builtin -fno-unwind-tables -fno-asynchronous-unwind-tables -Wall -Wextra -Werror"
for core in 7 4; do
  if [ "$core" = 7 ]; then FPU=fpv5-d16; else FPU=fpv4-sp-d16; fi
  "$CC" -mcpu="cortex-m$core" -mfpu="$FPU" -mthumb -mfloat-abi=hard -Os \
    -ffreestanding -nostdlib -fno-builtin -fno-unwind-tables -fno-asynchronous-unwind-tables \
    -Wall -Wextra -Werror -Wl,--build-id=none,-e,0 \
    "-DBUILD_LABEL=\"$LABEL\"" $CPULOG_FLAG -T "src/cm$core.ld" -o "build/cm$core.elf" "src/cm${core}_cpu.c"
  "$OBJCOPY" -O binary -j .cave "build/cm$core.elf" "build/cm$core.bin"
  "$NM" "build/cm$core.elf" > "build/cm$core.symbols"
done
# Pads view (our own code): audio and interface payloads. Built before the PC map
# payload, which calls Pads view's key hooks (scenes: A and B as scene keys).
for core in 7 4; do
  if [ "$core" = 7 ]; then FPU=fpv5-d16; else FPU=fpv4-sp-d16; fi
  "$CC" -mcpu="cortex-m$core" -mfpu="$FPU" -mthumb -mfloat-abi=hard -Os \
    -ffreestanding -nostdlib -fno-builtin -fno-unwind-tables -fno-asynchronous-unwind-tables \
    -Wall -Wextra -Werror -Wl,--build-id=none,-e,0 \
    $( [ "$core" = 4 ] && echo "-Wl,--defsym=theme_knob_pixel=0x$(awk '$3=="theme_knob_pixel"{print $1}' build/cm4.symbols) -Wl,--defsym=theme_knob_line=0x$(awk '$3=="theme_knob_line"{print $1}' build/cm4.symbols)" ) \
    $CPULOG_FLAG -T "src/pads$core.ld" -o "build/pads$core.elf" "src/pads_m$core.c"
  "$OBJCOPY" -O binary -j .cave "build/pads$core.elf" "build/pads$core.bin"
  "$OBJCOPY" -O binary -j .cave2 "build/pads$core.elf" "build/pads${core}b.bin"
  if [ "$core" = 4 ]; then "$OBJCOPY" -O binary -j .cave3 build/pads4.elf build/pads4c.bin; fi
  "$NM" "build/pads$core.elf" > "build/pads$core.symbols"
done
# PC map experiment: separate M4 payload so Cobalt's cm4 layout is unchanged.
"$CC" -mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mthumb -mfloat-abi=hard -Os \
  -ffreestanding -nostdlib -fno-builtin -fno-unwind-tables -fno-asynchronous-unwind-tables \
  -Wall -Wextra -Werror -Wl,--build-id=none,-e,0 \
  -Wl,--defsym=sat_defs=0x$(awk '$3=="sat_defs"{print $1}' build/cm4.symbols) \
  -Wl,--defsym=cpu_present=0x$(awk '$3=="cpu_present"{print $1}' build/cm4.symbols) \
  -Wl,--defsym=pads_node_event=0x$(awk '$3=="pads_node_event"{print $1}' build/pads4.symbols) \
  -Wl,--defsym=pads_transport_cmd=0x$(awk '$3=="pads_transport_cmd"{print $1}' build/pads4.symbols) \
  -Wl,--defsym=pads_remote=0x$(awk '$3=="pads_remote"{print $1}' build/pads4.symbols) \
  -Wl,--defsym=pads_v_press=0x$(awk '$3=="v_press"{print $1}' build/pads4.symbols) \
  -Wl,--defsym=pads_v_release=0x$(awk '$3=="v_release"{print $1}' build/pads4.symbols) \
  -Wl,--defsym=pads_v_draw=0x$(awk '$3=="v_draw"{print $1}' build/pads4.symbols) \
  -T src/pcm4.ld -o build/pcm4.elf src/pc_m4.c
"$OBJCOPY" -O binary -j .cave build/pcm4.elf build/pcm4.bin
"$NM" build/pcm4.elf > build/pcm4.symbols
# alpha.6 overdub fix: in-place PCM24 loops for the stock 0x081-page bodies.
"$OBJCOPY" -O binary -j .pcmhot build/cm4.elf build/pcmhot.bin
"$OBJCOPY" -O binary -j .pcmdm build/cm4.elf build/pcmdm.bin
"$OBJCOPY" -O binary -j .pcmds build/cm4.elf build/pcmds.bin
"$CC" $M7_FLAGS -Os -c -o build/gr7_main.o src/gr_m7.c
"$CC" $M7_FLAGS -O2 -fno-tree-loop-distribute-patterns -c -o build/gr7_fast.o src/tape_fast_m7.c
"$CC" $M7_FLAGS -Wl,--build-id=none,-e,0 -T src/gr7.ld \
  -o build/gr7.elf build/gr7_main.o build/gr7_fast.o
"$OBJCOPY" -O binary -j .cave build/gr7.elf build/gr7.bin
"$NM" build/gr7.elf > build/gr7.symbols
"$CC" $M7_FLAGS -Os -c -o build/delay7_main.o src/delay_m7.c
"$CC" $M7_FLAGS -O2 -fno-tree-loop-distribute-patterns -c -o build/delay7_fast.o src/dsp_fast_m7.c
"$CC" $M7_FLAGS -Wl,--build-id=none,-e,0 -T src/delay7.ld \
  -o build/delay7.elf build/delay7_main.o build/delay7_fast.o
"$OBJCOPY" -O binary -j .cave build/delay7.elf build/delay7.bin
"$NM" build/delay7.elf > build/delay7.symbols
"$CC" -mcpu=cortex-m7 -mfpu=fpv5-d16 -mthumb -mfloat-abi=hard -Os \
  -ffreestanding -nostdlib -fno-builtin -fno-unwind-tables -fno-asynchronous-unwind-tables \
  -Wall -Wextra -Werror -Wl,--build-id=none,-e,0 -T src/gate7.ld \
  -o build/gate7.elf src/gate_m7.c
"$OBJCOPY" -O binary -j .cave build/gate7.elf build/gate7.bin
"$NM" build/gate7.elf > build/gate7.symbols
"$CC" -mcpu=cortex-m7 -mfpu=fpv5-d16 -mthumb -mfloat-abi=hard -Os \
  -ffreestanding -nostdlib -fno-builtin -fno-unwind-tables -fno-asynchronous-unwind-tables \
  -Wall -Wextra -Werror -Wl,--build-id=none,-e,0 -T src/cue7.ld \
  -o build/cue7.elf src/cue_m7.c
"$OBJCOPY" -O binary -j .cave build/cue7.elf build/cue7.bin
"$NM" build/cue7.elf > build/cue7.symbols
"$CC" -mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mthumb -mfloat-abi=hard -Os   -ffreestanding -nostdlib -fno-builtin -fno-unwind-tables -fno-asynchronous-unwind-tables   -Wall -Wextra -Werror -Wl,--build-id=none,-e,0   -Wl,--defsym=pc_present=0x$(awk '$3=="pc_present"{print $1}' build/pcm4.symbols)   -Wl,--defsym=gate_ui_tick=0x$(awk '$3=="gate_ui_tick"{print $1}' build/cm4.symbols)   -T src/cue4.ld -o build/cue4.elf src/cue_m4.c
"$OBJCOPY" -O binary -j .cave build/cue4.elf build/cue4.bin
"$NM" build/cue4.elf > build/cue4.symbols
# USB controller port retry limiter (ours).
"$CC" -mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mthumb -mfloat-abi=hard -Os \
  -ffreestanding -nostdlib -fno-builtin -fno-unwind-tables -fno-asynchronous-unwind-tables \
  -Wall -Wextra -Werror -Wl,--build-id=none,-e,0 $CPULOG_FLAG -T src/usbh4.ld -o build/usbh4.elf src/usbh_m4.c
"$OBJCOPY" -O binary -j .cave build/usbh4.elf build/usbh4.bin
"$NM" build/usbh4.elf > build/usbh4.symbols
rm -f build/gr7_main.o build/gr7_fast.o build/delay7_main.o build/delay7_fast.o
python3 tools/make_release.py "$@"
echo "$LABEL" > build/label.txt
if [ "${CPULOG:-0}" = 1 ]; then echo "CPULOG=1 test build: ledger check skipped (the ledger records the release layout)"; else python3 tools/ledger.py check; fi
