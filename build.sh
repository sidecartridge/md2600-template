#!/bin/bash
#
# Build what Booster installs: the app's UF2 and its descriptor, in dist/.
#
#   ./build.sh <board_type> <build_type> <app_uuid_key>
#   ./build.sh sidecartridge_vcs_16mb_rp2350b release 44444444-4444-4444-8444-444444444444
#
# Leaves dist/<app_uuid>-<version>.uf2 and dist/<app_uuid>.json (desc/app.json
# with the UUID, the version, the binary's address and the UF2's MD5 filled
# in). The 2600 programs are assembled first (make -C target/atari2600), so
# the firmware compiles the headers they write; the firmware is built from an
# empty folder in build/<build_type>. It stops when a submodule is not at the
# tag it is pinned to (it never checks one out), and when the UF2 is not one
# image Booster takes into the app slot (tools/uf2_check.py). Nothing is
# uploaded anywhere.
#
# Environment: RELEASE_DATE (default: now; a fixed one makes two builds of one
# commit byte-identical), APP_BINARY_URL (the descriptor's binary address;
# default the UF2's file name, for a catalogue of one's own).
#
# The shape of md-framebuffer-template's build.sh (github.com/sidecartridge/
# md-framebuffer-template, commit 35c7ef0): its arguments, dist/, the MD5 and
# the descriptor's placeholders.

set -Eeo pipefail
trap 'echo "ERROR: ${BASH_SOURCE[0]}: failed at line ${LINENO}" >&2' ERR

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$REPO"

if [ -z "$1" ] || [ -z "$2" ] || [ -z "$3" ]; then
    echo "Usage: $0 <board_type> <build_type> <app_uuid_key>"
    echo "Example: $0 sidecartridge_vcs_16mb_rp2350b release|debug 44444444-4444-4444-8444-444444444444"
    exit 1
fi
BOARD_TYPE=$1
BUILD_TYPE=$(echo "$2" | tr '[:upper:]' '[:lower:]')
case "$BUILD_TYPE" in
    release) DEBUG_MODE=0; CMAKE_TYPE=MinSizeRel ;;
    debug) DEBUG_MODE=1; CMAKE_TYPE=Debug ;;
    *) echo "ERROR: unknown build type '$2'. Use release or debug."; exit 1 ;;
esac
APP_UUID_KEY=$3
if ! [[ "$APP_UUID_KEY" =~ ^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$ ]]; then
    echo "ERROR: '$APP_UUID_KEY' is not a lower-case UUID"
    exit 1
fi
VERSION=$(tr -d '[:space:]' < version.txt)
export RELEASE_VERSION=$VERSION
export RELEASE_DATE=${RELEASE_DATE:-$(date +"%Y-%m-%d %H:%M:%S")}
export DEBUG_MODE APP_UUID_KEY
export PICO_SDK_PATH="$REPO/pico-sdk"
echo "Version $VERSION, board $BOARD_TYPE, $BUILD_TYPE, app $APP_UUID_KEY, date $RELEASE_DATE"

# The SDKs at the tags they are pinned to.
for pin in "pico-sdk tags/2.3.1" "pico-extras tags/sdk-2.3.1" "fatfs-sdk tags/v3.6.2"; do
    set -- $pin
    if [ "$(git -C "$1" rev-parse HEAD 2> /dev/null)" != "$(git -C "$1" rev-parse "$2^{commit}" 2> /dev/null)" ]; then
        echo "ERROR: $1 is not at $2 (git submodule update --init)"
        exit 1
    fi
done

rm -rf dist
mkdir dist

echo "Assembling the 2600 programs"
make -C target/atari2600 > /dev/null

echo "Building the firmware"
OUT="build/$BUILD_TYPE"
rm -rf "$OUT"
cmake -S rp/src -B "$OUT" -DCMAKE_BUILD_TYPE=$CMAKE_TYPE -DPICO_BOARD="$BOARD_TYPE" > /dev/null
cmake --build "$OUT" -j"$(sysctl -n hw.ncpu 2> /dev/null || nproc)" > /dev/null
python3 tools/uf2_check.py "$OUT/rp.uf2"

UF2="$APP_UUID_KEY-$VERSION.uf2"
cp "$OUT/rp.uf2" "dist/$UF2"
# Stock macOS has md5, not md5sum.
if command -v md5sum > /dev/null 2>&1; then
    MD5_HASH=$(md5sum "dist/$UF2" | cut -d ' ' -f 1)
else
    MD5_HASH=$(md5 -q "dist/$UF2")
fi
APP_BINARY_URL=${APP_BINARY_URL:-$UF2}
sed -e "s|<APP_UUID>|$APP_UUID_KEY|g" -e "s|<APP_VERSION>|$VERSION|g" \
    -e "s|<BINARY_MD5_HASH>|$MD5_HASH|g" -e "s|<APP_BINARY_URL>|$APP_BINARY_URL|g" \
    desc/app.json > "dist/$APP_UUID_KEY.json"
python3 -m json.tool "dist/$APP_UUID_KEY.json" > /dev/null

echo "dist/$UF2 (MD5 $MD5_HASH)"
echo "dist/$APP_UUID_KEY.json:"
cat "dist/$APP_UUID_KEY.json"
