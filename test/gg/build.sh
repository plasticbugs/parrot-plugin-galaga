#!/bin/sh
# test/gg/build.sh OUT -- the board's Mac host (gg_host.c), with this
# repository's lib/, sdk/ and tools/mame-compare. GG_CFLAGS adds options
# (-DGG_NO_IDLE: no wait-loop skips).
set -e
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
kit=$repo
sdk=$kit/sdk/firmware/revc
out=${1:?usage: test/gg/build.sh OUT}
cc -std=c11 -O2 -g -Wall -Wextra -Wno-missing-field-initializers -Wno-unused-function \
    -DGG_HOT= -DGGSND_HOT= -DGGVID_HOT= -DARC_ROMS_NO_CARD ${GG_CFLAGS:-} \
    -I"$repo/src" -I"$kit/lib" -I"$sdk/sdk" -I"$sdk/sdplayer" -I"$kit/tools/mame-compare" \
    "$repo/src/gg.c" "$repo/src/ggsnd.c" "$repo/src/ggvid.c" "$repo/src/ggroms.c" \
    "$kit/lib/wsg/wsg.c" "$kit/lib/resnet/resnet.c" "$kit/lib/arcade/arcroms.c" \
    "$sdk/sdk/swzip.c" "$sdk/sdplayer/fsro.c" "$here/gg_host.c" -lm -o "$out"
