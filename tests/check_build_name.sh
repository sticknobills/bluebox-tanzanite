#!/bin/sh
# The build names itself by its commit and refuses a release from uncommitted code. Works in a fresh clone of the last
# commit, so this copy is not touched. Needs the Arm compiler (ARM_BIN), the official file (STOCK_BIN), and, for the
# last case, a released file to compare with (RELEASE_BIN, optional; its sources must be those of this commit).
# Usage: tests/check_build_name.sh
set -u
cd "$(dirname "$0")/.."; SRC=$PWD
T=$(mktemp -d "${TMPDIR:-/tmp}/buildname.XXXXXX"); trap 'rm -rf "$T"' EXIT
export ARM_CC=$ARM_BIN/arm-none-eabi-gcc ARM_OBJCOPY=$ARM_BIN/arm-none-eabi-objcopy ARM_NM=$ARM_BIN/arm-none-eabi-nm
git clone -q "$SRC" "$T/r"; cd "$T/r"; FAILS=0; C=$(git rev-parse HEAD | cut -c1-7)
say() { if [ "$1" = 1 ]; then echo "ok   $2"; else echo "FAIL $2"; tail -3 "$T/log"; FAILS=$((FAILS+1)); fi; }
named() { # <what> <expected name> [VAR=1 ...]: builds, and the name must be in the finished file
  w=$1; n=$2; shift 2
  env "$@" ./build.sh "$STOCK_BIN" > "$T/log" 2>&1; rc=$?
  rm -f "$T/out.BIN"; python3 patch_bluebox.py "$STOCK_BIN" --output "$T/out.BIN" >> "$T/log" 2>&1
  got=$(cat build/label.txt 2>/dev/null)
  python3 -c 'import sys;sys.exit(b"\0"+sys.argv[2].encode()+b"\0" not in open(sys.argv[1],"rb").read())' "$T/out.BIN" "$n"; in=$?
  say "$([ $rc = 0 ] && [ "$got" = "$n" ] && [ $in = 0 ] && echo 1)" "$w: name $got"
}
refused() { w=$1; shift; env "$@" ./build.sh "$STOCK_BIN" > "$T/log" 2>&1; rc=$?
  say "$([ $rc != 0 ] && [ ! -f build/label.txt ] && grep -q refused "$T/log" && echo 1)" "$w: refused"; }
named "committed code" "$C"
named "committed code, built twice (its own output files changed)" "$C"
named "committed code with the CPU log" "${C}c" CPULOG=1
refused "release with the CPU log" RELEASE=1 CPULOG=1
named "release" "$(sed -n 's/^#define BUILD_LABEL "\(.*\)"$/\1/p' src/build_label.h)" RELEASE=1
if [ -n "${RELEASE_BIN:-}" ]; then cmp "$T/out.BIN" "$RELEASE_BIN" > "$T/log" 2>&1; say "$([ $? = 0 ] && echo 1)" "the release build equals the released file byte for byte"; fi
echo "/* edit */" >> src/pads_m4.c
named "a changed source file" unsaved
refused "release from a changed source file" RELEASE=1
git checkout -q src; echo "/* new */" > src/new.h
named "a new source file not committed" unsaved
[ $FAILS = 0 ]
