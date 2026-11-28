#!/bin/sh
# test/heal.sh LISTS.bin OUT_DIR [HIT_AT]
#
# Does the console's picture put itself right? The lists a run of the
# model sent (test/host/host.c's lists.bin, a back-to-back plugin's) play
# twice on MAME's ColecoVision with the SDK's frame kernel (test/heal.lua):
#
#   clean   as they were sent
#   hit     with what a byte read wrong off the cart's bus does to the VDP
#           at list HIT_AT (default: 600 lists before the end), its border
#           register, a table's address and some VRAM; and from 300 lists
#           before that to the hit, every third frame start getting the last
#           list again, as when the plugin is late
#
# At the end, the hit run's registers must be the kernel's and its VRAM's
# tables (patterns, names, the sprite table's end, colours) the clean run's.
# Prints what differs and exits 1 if anything does.
#
# Needs mame, sjasmplus and the ColecoVision BIOS (MAME_ROMPATH, as
# tools/mame-replay.sh). MAME runs headless, always: no window, no sound,
# and a time limit.
set -e
lists=${1:?usage: test/heal.sh LISTS.bin OUT_DIR [HIT_AT]}
out=${2:?usage: test/heal.sh LISTS.bin OUT_DIR [HIT_AT]}
here=$(cd "$(dirname "$0")" && pwd)
kit=$(cd "$here/.." && pwd)
mkdir -p "$out/clean" "$out/hit" "$out/kernel"
out=$(cd "$out" && pwd)
lists=$(cd "$(dirname "$lists")" && pwd)/$(basename "$lists")
n=$(python3 -I -c 'import sys
d = open(sys.argv[1], "rb").read(); p = k = 0
while p + 9 <= len(d): p += 9 + (d[p + 3] | d[p + 4] << 8); k += 1
print(k)' "$lists")
hit=${3:-$((n - 600))}
[ "$hit" -gt 400 ] || { echo "heal: $n lists: too few for a hit 600 before the end" >&2; exit 1; }
(cd "$out/kernel" && sjasmplus --nologo "$kit/sdk/gbcv/kernel/gbkernel.asm" >/dev/null 2>&1)

mame_run() {        # mame_run DIR [VAR=VALUE ...]
    dir=$1; shift
    env "$@" PC_LISTS="$lists" OUT="$dir" SDL_VIDEODRIVER=dummy mame coleco ${MAME_ROMPATH:+-rompath "$MAME_ROMPATH"} \
        -cart "$out/kernel/gbkernel.bin" \
        -video none -videodriver dummy -window -nomaximize -sound none \
        -nothrottle -frameskip 0 -skip_gameinfo -seconds_to_run 400 \
        -snapshot_directory "$dir" -cfg_directory "$dir/cfg" -nvram_directory "$dir/nvram" \
        -autoboot_script "$here/heal.lua" 2>&1 | grep '^heal:' || true
}
rm -f "$out/clean/vram.bin" "$out/hit/vram.bin"
mame_run "$out/clean"
mame_run "$out/hit" HEAL_HIT="$hit" HEAL_RERUN="$((hit - 300)),$hit,3"
[ -f "$out/clean/vram.bin" ] && [ -f "$out/hit/vram.bin" ] || { echo "heal: MAME left no VRAM (the BIOS? tools/mame-replay.sh says what's missing)" >&2; exit 1; }

python3 -I - "$out" <<'EOF'
import sys
out = sys.argv[1]
clean = open(out + "/clean/vram.bin", "rb").read()
hit = open(out + "/hit/vram.bin", "rb").read()
regs = [int(x, 16) for x in open(out + "/hit/regs.txt").read().split()]
kernel = [0x02, 0xE0, 0x06, 0xFF, 0x03, 0x36, 0x07, 0x01]    # gbkernel.asm's, after its start
bad = 0
for r in range(8):
    if regs[r] != kernel[r]:
        print("heal: register %d is %02X, not %02X" % (r, regs[r], kernel[r])); bad += 1
for name, lo, hi in (("patterns", 0x0000, 0x1800), ("names", 0x1800, 0x1B00), ("sprites' end", 0x1B00, 0x1B01), ("colours", 0x2000, 0x3800)):
    diff = [a for a in range(lo, hi) if clean[a] != hit[a]]
    if diff:
        print("heal: %d bytes of the %s differ (first at $%04X: %02X, not %02X)" % (len(diff), name, diff[0], hit[diff[0]], clean[diff[0]]))
        bad += 1
print("heal: %s" % ("FAIL" if bad else "the hit run's registers and tables are the clean run's"))
sys.exit(1 if bad else 0)
EOF
