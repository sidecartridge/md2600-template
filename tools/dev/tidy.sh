#!/bin/bash
# clang-tidy on the RP firmware's sources, with the repository's .clang-tidy
# and the compile commands of an out-of-tree build (run
# `tools/dev/flash.sh <type> --build-only` first). The commands are
# arm-none-eabi-gcc's: clang parses them as ARMv8-M, against the toolchain's
# newlib headers (its sysroot), or every C library header goes missing and
# the checks run on a broken parse.
#
#   tools/dev/tidy.sh [--build debug|release] [FILE ...]
#
# FILE is relative to rp/src. Without one, every .c file under rp/src that
# the build compiles is checked (the --md build's files: --build debug-md),
# but boards/, the third-party qrcodegen/ and the files taken from the
# siblings and kept close to their source, so a fix travels by diff
# (SIBLING_COPIES: the SD's, the radio's network and Booster's parsers of
# its settings, Booster's DHCP and DNS servers). Diagnostics are shown
# for the files given and their own headers (include/<name>.h), not for every
# header they include. The exit status is
# clang-tidy's: non-zero when anything was found. From md-rom-emulator.
#
# Environment: CLANG_TIDY (default: clang-tidy on the PATH, else Homebrew's
# llvm); TIDY_DEFINES, macros to define as well, space-separated (NAME=VALUE),
# for code no build of this repository compiles: `TIDY_DEFINES=TXTGEN_QR_BANKS=1
# tools/dev/tidy.sh --build debug-txt txtgen.c`.
#
# From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
# tools/dev/tidy.sh at commit e8574f6. Changed: Booster's files are some
# of the SIBLING_COPIES, and enums take the board's sizes.

set -euo pipefail

REPO="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD=debug
if [ "${1:-}" = "--build" ]; then
    BUILD=$2
    shift 2
fi
FILES=("$@")
CLANG_TIDY=${CLANG_TIDY:-$(command -v clang-tidy || echo /usr/local/opt/llvm/bin/clang-tidy)}
COMMANDS="$REPO/tools/dev/builds/$BUILD"
if [ ! -f "$COMMANDS/compile_commands.json" ]; then
    echo "no $COMMANDS/compile_commands.json: run tools/dev/flash.sh $BUILD --build-only" >&2
    exit 2
fi
SIBLING_COPIES='^(sdcard|hw_config|network|network_parse|wificonf_parse|dhcpserver/dhcpserver|dnsserver/dnsserver|settings/settings|urlparse|httphdr|mbedtls_ms_time)\.c$'
if [ ${#FILES[@]} -eq 0 ]; then
    FILES=()
    while IFS= read -r f; do
        rel="${f#$REPO/rp/src/}"
        [[ "$rel" =~ $SIBLING_COPIES ]] && continue
        grep -qF "/rp/src/$rel\"" "$COMMANDS/compile_commands.json" || continue
        FILES+=("$rel")
    done < <(find "$REPO/rp/src" -name '*.c' -not -path '*/boards/*' \
            -not -path '*/qrcodegen/*' | sort)  # third-party, kept as it is
fi

SYSROOT=$(python3 -c 'import os, sys; print(os.path.realpath(sys.argv[1]))' \
    "$(arm-none-eabi-gcc -print-sysroot)")
GCC_INCLUDE=$(python3 -c 'import os, sys; print(os.path.realpath(sys.argv[1]))' \
    "$(arm-none-eabi-gcc -print-file-name=include)")

# The headers of the files given: include/<name>.h for <name>.c.
names=$(for f in "${FILES[@]}"; do basename "$f" .c; done | paste -sd'|' -)
HEADERS=".*/rp/src/include/($names)\\.h\$"

SOURCES=()
for f in "${FILES[@]}"; do
    SOURCES+=("$REPO/rp/src/$f")
done

DEFINES=()
for d in ${TIDY_DEFINES:-}; do
    DEFINES+=("--extra-arg=-D$d")
done

exec "$CLANG_TIDY" -p "$COMMANDS" --quiet --header-filter="$HEADERS" \
    --extra-arg=--target=armv8m.main-none-eabi \
    --extra-arg=-fshort-enums \
    --extra-arg=--sysroot="$SYSROOT" \
    --extra-arg=-isystem"$GCC_INCLUDE" \
    --extra-arg=-isystem"$SYSROOT/include" \
    ${DEFINES[@]+"${DEFINES[@]}"} \
    "${SOURCES[@]}"
