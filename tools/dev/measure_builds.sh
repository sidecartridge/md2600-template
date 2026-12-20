#!/bin/bash
# Measurement builds: release and debug, each built by flash.sh --build-only
# into OUT_DIR with -fstack-usage and -fcallgraph-info=su so
# tools/dev/stackdepth.py can compute worst-case stack depth. Prints each
# ELF's sections and its heap room (__end__ to __HeapLimit).
#
#   tools/dev/measure_builds.sh [OUT_DIR]
#
# Never touches tools/dev/builds/<type>, build/ or the pico-sdk submodule:
# OUT_DIR is wiped and rebuilt from scratch, so the flags reach every file.
# Flags go in through CFLAGS on purpose: passing -DCMAKE_C_FLAGS replaces the
# Pico toolchain's own and nothing assembles. From sidecartos.
#
# From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
# tools/dev/measure_builds.sh at commit e8574f6. Changed: it
# measures rp.elf.

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT="${1:-$(mktemp -d)}"
mkdir -p "$OUT"
export FLASH_BUILDS_DIR="$OUT" CFLAGS="-fstack-usage -fcallgraph-info=su"

for type in release debug; do
  rm -rf "${OUT:?}/$type"
  echo "=== $type ==="
  "$HERE/flash.sh" "$type" --build-only | grep -v '^Building'
  elf="$OUT/$type/rp.elf"
  arm-none-eabi-size -A "$elf" | grep -E '^\.(text|rodata|data|bss)\s' | sed 's/^/  /'
  eval "$(arm-none-eabi-nm "$elf" | awk '$3 == "__end__" {print "end=0x" $1}
                                          $3 == "__HeapLimit" {print "limit=0x" $1}')"
  printf "  heap room (__end__ to __HeapLimit): %d bytes\n" $((limit - end))
done
echo "Outputs in $OUT; stack depth: tools/dev/stackdepth.py $OUT/<type> roots main"
