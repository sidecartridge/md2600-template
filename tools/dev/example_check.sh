#!/bin/bash
# examples/hello/apply.sh on a copy of the tree: the app it leaves passes its
# checks, and --undo leaves the tree as it was. `make example-check` runs it,
# and `make check` in the template; in an app that has taken the demos out
# there is nothing to check.
#
# The copy, in build/example, has the files git tracks as they are now, and
# this tree's submodules and Stella. Its target checks are not run: the ROMs
# that stay, and their checks, are this tree's.

set -euo pipefail
cd "$(dirname "$0")/../.."
REPO=$PWD
COPY=$REPO/build/example
if [ -f examples/hello/taken-out.txt ]; then
    echo "example-check: the demos are not here: nothing to check"
    exit 0
fi
MODULES=$(git config -f .gitmodules --get-regexp '\.path$' | cut -d' ' -f2)

rm -rf "$COPY"
mkdir -p "$COPY"
git ls-files -z | while IFS= read -r -d '' f; do
    [ ! -f "$f" ] || printf '%s\0' "$f"
done | xargs -0 tar cf - | tar xf - -C "$COPY"
cd "$COPY"
for m in $MODULES; do
    rmdir "$m" 2> /dev/null || true
    ln -s "$REPO/$m" "$m"
done
git init -q
git add -A
git -c user.name=check -c user.email=check@localhost -c commit.gpgsign=false commit -qm "The template"

echo "== apply.sh"
examples/hello/apply.sh > /dev/null
! examples/hello/apply.sh 2> /dev/null || { echo "applied twice"; exit 1; }
git add -A
# What only a demo used is in demos.txt too, or it would stay in every app. The
# text, the list's joystick and the hand-over's ROM stay for the app to use.
KEPT='/(appsettings|budget|digits|effect|leds|sample|sdcard|wifi|fetch|pmod|text|textpage|stream|bitmap|bmpcode|setswap|joystick|(text|textpage|textstream|bitmap|fbsound|hand)(_ntsc)?_firmware)\.h$'
left=$(for f in emu/*.c; do
    git grep -q "$f" -- tests/emu mdfw.ini || echo "$f"
done
for f in rp/src/include/*.h; do
    n=$(basename "$f" .h)
    git grep -qE "include \"(include/)?$n\.h\"" -- rp emu ":!rp/src/$n.c" ":!$f" || echo "$f"
done | grep -vE "$KEPT" || true)
[ -z "$left" ] || { echo "nothing in the app uses these: demos.txt lacks them?"; echo "$left"; exit 1; }
make -C tests/host test > build-host.log 2>&1 || { tail -30 build-host.log; exit 1; }
make -C target/atari2600 -n check TV=NTSC > /dev/null
make emu-check sram-check lint docs

echo "== apply.sh --undo"
echo "// changed" >> rp/src/game.c
! examples/hello/apply.sh --undo 2> /dev/null || { echo "undone over a change"; exit 1; }
git show :rp/src/game.c > rp/src/game.c
echo "// mine" > rp/src/menu.c
! examples/hello/apply.sh --undo 2> /dev/null || { echo "undone over a new file"; exit 1; }
rm rp/src/menu.c
examples/hello/apply.sh --undo > /dev/null
git add -A
git reset -q build-host.log
if ! git diff --cached --quiet HEAD; then
    git diff --cached --stat HEAD
    echo "example-check: --undo did not leave the tree as it was"
    exit 1
fi
echo "example-check: the example's app passes its checks, and the demos come back"
