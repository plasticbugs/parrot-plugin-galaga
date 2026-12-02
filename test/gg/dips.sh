#!/bin/sh
# test/gg/dips.sh GALAGA_ZIP "A B" [FRAMES] -- the board with these DIP
# switches (DSWA DSWB in hex, as MAME's ports read them; MAME's defaults are
# f7 97) beside MAME 0.288 given the same through a cfg file, as if set in
# its menu (test/dipcfg.py, tools/mame-compare/mame-dump.sh -cfg), frame by
# frame: RAM, the CPUs, the custom chips, the sound's writes and the
# picture. The game is one gg_host's bot plays with those switches (6000
# frames by default), its inputs given to MAME as a script.
#
#   test/gg/dips.sh galaga.zip "f5 d7"      hard, 5 lives
#
# Everything goes under GG_WORK (default $TMPDIR/galaga-dips). MAME runs
# headless (mame-dump.sh).
set -e
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
zip=${1:?usage: test/gg/dips.sh GALAGA_ZIP "DSWA DSWB" [FRAMES]}
# shellcheck disable=SC2086
set -- $2 "${3:-6000}"
a=$1 b=$2 frames=$3
work=${GG_WORK:-${TMPDIR:-/tmp}/galaga-dips}
mkdir -p "$work/mame" "$work/model"
"$here/build.sh" "$work/gg_host"
python3 -I "$repo/test/dipcfg.py" galaga "DSWA=$a" "DSWB=$b" > "$work/galaga.cfg"
"$work/gg_host" "$zip" "$work/model" -frames "$frames" -dsw "$a" "$b" -bot "$work/script.txt"
"$repo/tools/mame-compare/mame-dump.sh" "$here/galaga.desc" "$work/mame" -roms "$zip" -frames "$frames" \
    -pixevery 60 -script "$work/script.txt" -cfg "$work/galaga.cfg" > "$work/mame.log" 2>&1 || { tail "$work/mame.log"; exit 1; }
"$work/gg_host" "$zip" "$work/model" -frames "$frames" -dsw "$a" "$b" -script "$work/script.txt"
python3 -I "$repo/tools/mame-compare/compare.py" "$here/galaga.desc" "$work/mame/mame.dump" "$work/model/model.dump" \
    "$work/mame/mame.pix" "$work/model/model.pix" --taps "$work/mame/mame.taps" "$work/model/model.taps" --strict
