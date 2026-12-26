#!/bin/bash
#
# Start your own app: take the template's demos and their menu out of the tree,
# and leave a small game of yours in their place (README.md).
#
#   examples/hello/apply.sh          # the first thing, on a clean tree
#   examples/hello/apply.sh --undo   # the demos back, while nothing it wrote
#                                    # has been changed
#
# What it takes out (demos.txt) and what it changes go to demos.bak/, which git
# ignores. The files it puts in are app/'s, each at the same place in the tree,
# and CLAUDE.app.md as CLAUDE.md. taken-out.txt, beside this script, is the list
# of what is gone: the documents' check and `make example-check` read it.

set -Eeuo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$HERE/../.."
BAK=demos.bak
OUT=examples/hello/taken-out.txt

stop() {
    echo "apply.sh: $*" >&2
    exit 1
}
# keep FOLDER FILE...: a copy of each file, in the same place under the folder.
keep() {
    local to=$1 f
    shift
    for f in "$@"; do
        mkdir -p "$to/$(dirname "$f")"
        cp -p "$f" "$to/$f"
    done
}
# edit FILE SED...: the file through sed, with its mode as it was.
edit() {
    local f=$1
    shift
    sed -E "$@" "$BAK/was/$f" > "$BAK/edited"
    cat "$BAK/edited" > "$f"
    rm "$BAK/edited"
}

if [ "${1:-}" = "--undo" ]; then
    [ -d "$BAK/was" ] || stop "nothing to undo: there is no $BAK/"
    changed=$(cd "$BAK/now" && find . -type f | sort | while IFS= read -r f; do
        cmp -s "$f" "../../$f" || echo "  ${f#./}"
    done
    # A file of the developer's own, with the name of one taken out.
    while IFS= read -r f; do [ ! -e "../../$f" ] || echo "  $f"; done < "$OUT")
    [ -z "$changed" ] || stop "changed since, and undoing would lose it:"$'\n'"$changed"
    (cd "$BAK/now" && find . -type f) | while IFS= read -r f; do rm "$f"; done
    cp -Rp "$BAK/was/." .
    rm -rf "$BAK"
    echo "The demos are back."
    exit 0
fi
[ $# -eq 0 ] || stop "unknown: $*"

[ ! -e "$OUT" ] || stop "the demos are out already"
[ ! -e "$BAK" ] || stop "$BAK/ is left from another time: look in it, delete it, and run this again"
DEMOS=$(cat "$HERE/demos.txt")
for f in $DEMOS; do
    [ -f "$f" ] || stop "$f is not here: the demos were taken out, or changed, by hand"
done
LISTS="rp/src/CMakeLists.txt mdfw.ini Makefile"
APP=$(cd "$HERE/app" && find . -type f -not -path '*/__pycache__/*' | sed 's|^\./||')
OVER=CLAUDE.md
for f in $APP; do [ ! -f "$f" ] || OVER="$OVER $f"; done
for f in $LISTS $OVER; do [ -w "$f" ] || stop "$f cannot be written"; done

trap 'echo "apply.sh: stopped half way. Every file as it was is in $BAK/was: copy them back, then delete $BAK" >&2' ERR
keep "$BAK/was" $LISTS $OVER $DEMOS
rm $DEMOS

# The demos' sources and variables out of both builds, and the game's in.
GONE=$(echo "$DEMOS" | sed -nE 's|^rp/src/([a-z]+)\.c$|\1|p' | paste -sd'|' -)
edit rp/src/CMakeLists.txt -e "/^ +($GONE)\.c\$/d" -e 's|^( +)demos\.c$|&\n\1game.c|'
edit mdfw.ini -e "/^ +rp\/src\/($GONE)\.c(: .*)?\$/d" -e 's|^( +)rp/src/demos\.c$|&\n\1rp/src/game.c|'
# The bank switching demo's names, of the code that must be in SRAM.
edit Makefile -e '/^SRAM_ONLY/s/ moveBands//' -e '/^SRAM_DATA/s/ hues//'

(cd "$HERE/app" && tar cf - --exclude __pycache__ .) | tar xf -
cp "$HERE/CLAUDE.app.md" CLAUDE.md
cp "$HERE/demos.txt" "$OUT"
keep "$BAK/now" $LISTS CLAUDE.md "$OUT" $APP
trap - ERR

cat <<'END'
The demos are out, and the app is a small game: rp/src/game.c.

  git add -A && make emu-check             # it plays, on this computer
  emu/emumd2600/tools/mdfw run --tv pal    # play it yourself: the arrows and space

What was taken out is in demos.bak/: examples/hello/apply.sh --undo puts it back.
END
