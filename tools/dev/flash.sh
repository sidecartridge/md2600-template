#!/bin/bash
# Build the firmware out of tree, flash it, and confirm the RP runs exactly
# that build.
#
#   tools/dev/flash.sh <release|debug> [--build-only] [--picotool] [--timeout S]
#
# The firmware is rp/src, for the SidecarTridge Multi-device for Atari 2600
# (sidecartridge_vcs_16mb_rp2350b).
#
# Builds into tools/dev/builds/<type> (incremental; never touches build/,
# dist/ or the submodules): release is CMake MinSizeRel without a console,
# debug is CMake Debug with the UART console at 921,600 baud. It builds
# against this repository's pico-sdk submodule as it is checked out, and
# only warns when a submodule is not at the tag it is pinned to (pico-sdk
# 2.3.1, pico-extras sdk-2.3.1, fatfs-sdk v3.6.2): it never checks one out.
# The ELF is kept as tools/dev/builds/elf/rp-<type>-<build id>.elf (the full
# build ID, options included) for the swd.py commands that need symbols, and
# the build folder's compile_commands.json serves tidy.sh.
#
#   tools/dev/flash.sh debug
#   tools/dev/flash.sh release --build-only
#   VCSROM_BOOT_TRACE=1 tools/dev/flash.sh release   # the boot trace (+boottrace;
#                                                    # 2: +boottrace2)
#
# Flashes through the Debug Probe (tools/dev/swd.py program: cores halted, PIO
# and DMA stopped, a watchdog-style reset after). With --picotool it loads the
# UF2 with picotool instead, which needs the board in BOOTSEL first: the
# firmware has no USB, so picotool cannot reboot it into BOOTSEL itself.
# swd.py bootsel puts it there through the Debug Probe, with no button.
# Either way it then checks over SWD, without the firmware's help: the RP runs
# the build just flashed, its flash matches the ELF byte for byte, and it
# carries the new build ID. On failure exits 1 and prints the console since
# the last boot (tools/dev/console.py watch must be running for that).
#
# The boot trace (VCSROM_BOOT_TRACE=1 or 2, rp/src/CMakeLists.txt) builds in
# its own folder, tools/dev/builds/<type>-boottrace[2].
#
# Environment: OPENOCD and PICO_OPENOCD_PATH (see swd.py), RELEASE_DATE
# (default: the last commit's date, so a tree builds the same twice), and
# FLASH_BUILDS_DIR (default tools/dev/builds: where the <type> build
# directories go).
#
# From rp2350-booster-bootloader (github.com/sidecartridge/rp2350-booster-bootloader)
# tools/dev/flash.sh at commit 30b38b0 (unchanged at 417a118), itself from
# vcs-rom-emulator's. Changed: it builds rp/src, the ELF named rp-<type>-...,
# with vcs-rom-emulator's (e8574f6) MinSizeRel for release and its
# DEBUG_MODE, RELEASE_VERSION and RELEASE_DATE in the environment, which
# rp/src/CMakeLists.txt reads. Cut: the bringup firmware's and its stand-ins'
# build options (BRINGUP_*), and the checks of a firmware linked or jumping
# elsewhere; but for the boot trace, as vcs-rom-emulator's VCSROM_BOOT_TRACE.

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
ELF_DIR="$HERE/builds/elf"
PICO_BOARD_NAME=sidecartridge_vcs_16mb_rp2350b

usage() { sed -n '5p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; exit 2; }

[ $# -ge 1 ] || usage
TYPE="$1"; shift
case "$TYPE" in release|debug) ;; *) usage ;; esac
BUILD_ONLY=0; USE_PICOTOOL=0; TIMEOUT=15
while [ $# -gt 0 ]; do
  case "$1" in
    --build-only) BUILD_ONLY=1 ;;
    --picotool) USE_PICOTOOL=1 ;;
    --timeout) shift; TIMEOUT="${1:?}" ;;
    *) usage ;;
  esac
  shift
done

# --- submodule pins -------------------------------------------------------------
# Checked, never changed: this script is for fast iteration and leaves the
# working tree alone.
for pin in "pico-sdk tags/2.3.1" "pico-extras tags/sdk-2.3.1" \
           "fatfs-sdk tags/v3.6.2"; do
  set -- $pin
  if [ "$(git -C "$REPO/$1" rev-parse HEAD 2> /dev/null)" \
       != "$(git -C "$REPO/$1" rev-parse "$2^{commit}" 2> /dev/null)" ]; then
    echo "WARNING: $1 is not at $2" >&2
  fi
done

# --- build --------------------------------------------------------------------
# PICO_SDK_PATH explicitly: the firmware's CMake takes one from the
# environment when set, and a shell pointing at another SDK would build
# against it.
export PICO_SDK_PATH="$REPO/pico-sdk"
export RELEASE_VERSION="$(tr -d '\r\n ' < "$REPO/version.txt")"
export RELEASE_DATE="${RELEASE_DATE:-$(git -C "$REPO" log -1 --format=%cd --date=format:'%Y-%m-%d %H:%M:%S')}"
JOBS="$(sysctl -n hw.ncpu 2> /dev/null || nproc)"
case "$TYPE" in
  release) debug=0; cmake_type=MinSizeRel ;;
  debug)   debug=1; cmake_type=Debug ;;
esac
export DEBUG_MODE=$debug
BOOT_TRACE="${VCSROM_BOOT_TRACE:-0}"
case "$BOOT_TRACE" in 0|1|2) ;; *) echo "VCSROM_BOOT_TRACE must be 0, 1 or 2" >&2; exit 2 ;; esac
export VCSROM_BOOT_TRACE=$BOOT_TRACE
OUT="${FLASH_BUILDS_DIR:-$HERE/builds}/$TYPE"
[ "$BOOT_TRACE" = 1 ] && OUT="$OUT-boottrace"
[ "$BOOT_TRACE" = 2 ] && OUT="$OUT-boottrace2"
mkdir -p "$OUT" "$ELF_DIR"
echo "Building $TYPE (pico-sdk $(git -C "$REPO/pico-sdk" describe --tags 2> /dev/null || echo '?')) in ${OUT#$REPO/}"
(
  cmake -S "$REPO/rp/src" -B "$OUT" -DCMAKE_BUILD_TYPE=$cmake_type \
    -DPICO_BOARD="$PICO_BOARD_NAME" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    > "$OUT/cmake.log" 2>&1 || { tail -20 "$OUT/cmake.log"; exit 1; }
  cmake --build "$OUT" -j"$JOBS" > "$OUT/make.log" 2>&1 \
    || { grep -m5 -E 'error|Error' "$OUT/make.log"; exit 1; }
) || { echo "build failed (${OUT#$REPO/}/make.log)" >&2; exit 1; }
BUILD_ID="$(sed -n 's/^#define RELEASE_BUILD_ID "\(.*\)"$/\1/p' "$OUT/generated/build_id/build_id.h")"
ELF="$ELF_DIR/rp-$TYPE-$BUILD_ID.elf"
cp "$OUT/rp.elf" "$ELF"
echo "  build $BUILD_ID: ${ELF#$REPO/}"
[ "$BUILD_ONLY" = 1 ] && exit 0

# --- flash and verify -----------------------------------------------------------
fail() {
  echo "FAILED: $1" >&2
  python3 "$HERE/console.py" since-boot 2> /dev/null | tail -40 >&2 || true
  exit 1
}
if [ "$USE_PICOTOOL" = 1 ]; then
  # No -f: the firmware has no USB to reboot it, so the RP must already be in
  # BOOTSEL. -x starts the image once it is written.
  picotool load -x "$OUT/rp.uf2" > "$OUT/picotool.log" 2>&1 \
    || fail "picotool could not load the UF2 ($(grep -m1 -i 'no accessible\|error' "$OUT/picotool.log" || echo "see ${OUT#$REPO/}/picotool.log")): is the board in BOOTSEL (swd.py bootsel)?"
  echo "loaded with picotool"
else
  python3 "$HERE/swd.py" program "$ELF" || fail "programming"
fi
python3 "$HERE/swd.py" running "$ELF" --timeout "$TIMEOUT" \
  || fail "the build just flashed is not running"
python3 "$HERE/swd.py" verify "$ELF" || fail "flash differs from the ELF"
python3 "$HERE/swd.py" build-id "$ELF" || fail "build ID mismatch"
echo "OK: $TYPE $BUILD_ID flashed and verified"
