#!/bin/sh
# Pads view builds: sync the two Pads view cave rows in ledger.tsv to the built sizes, build, and write the patched
# file to $1. Usage: tools/pads_rebuild.sh <output BLUEBOX.BIN>
set -e
cd "$(dirname "$0")/.."
B=${ARM_BIN:?set ARM_BIN to the bin folder of Arm GNU Toolchain 13.2.Rel1}
STOCK=${STOCK_BIN:?set STOCK_BIN to the official desktop 1.5.2 BLUEBOX.BIN}
ARM_CC=$B/arm-none-eabi-gcc ARM_OBJCOPY=$B/arm-none-eabi-objcopy ARM_NM=$B/arm-none-eabi-nm ./build.sh "$STOCK" >/dev/null 2>&1 || true
python3 - <<PY
import re, os
s=open('ledger.tsv').read()
for a, f in ((0x8090000,'build/pads7.bin'),(0x8094000,'build/pads4.bin'),(0x80a4000,'build/pads4b.bin'),(0x80a5080,'build/pads7b.bin')):
    s=re.sub(r'(?m)^flash\t%s\t0x[0-9a-f]+\t' % hex(a), 'flash\t%s\t%s\t' % (hex(a), hex(a+os.path.getsize(f))), s)
open('ledger.tsv','w').write(s)
PY
OUT=$(ARM_CC=$B/arm-none-eabi-gcc ARM_OBJCOPY=$B/arm-none-eabi-objcopy ARM_NM=$B/arm-none-eabi-nm ./build.sh "$STOCK" 2>&1) || { echo "$OUT" | tail -20; echo "BUILD FAILED"; exit 1; }
echo "$OUT" | tail -2  # review M-6: a failed build stops here
mkdir -p "$(dirname "$1")"; rm -f "$1"
python3 patch_bluebox.py "$STOCK" --output "$1" | grep SHA
