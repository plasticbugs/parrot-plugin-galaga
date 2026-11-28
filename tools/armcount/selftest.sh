#!/bin/sh
# tools/armcount/selftest.sh -- armcount's own checks:
#   1. the clocks: clocktest.c's lists wait on them, so each list's count
#      must be the time it waited (and the uncounted lists before --from
#      must end)
#   2. the example bench (bench.c) built for this computer by host.sh, with
#      lib/arcade's ROM loader linked in but never called (it wants the
#      card, which a host bench doesn't have)
# Needs Arm GCC and, for 1, a Python with tools/armcount/requirements.txt:
# ARM_PY (default ~/armcount-venv/bin/python3).
set -e
here=$(cd "$(dirname "$0")" && pwd)
kit=$(cd "$here/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/armcount-selftest.XXXXXX")
trap 'rm -rf "$work"' EXIT
py=${ARM_PY:-$HOME/armcount-venv/bin/python3}
fails=0

# ---- 1. the clocks
"$here/build.sh" "$work/clock.elf" "$here/clocktest.c" -- -Wall -Wextra -Werror
"$py" "$here/armcount.py" "$work/clock.elf" --lists 7 --from 3 --each > "$work/clock.txt"
if awk '/^list/ { n++; c = $3; ok = $2 % 2 ? (c >= 400000 && c <= 400100) : (c >= 449800 && c <= 450100); if (!ok) bad++ }
        END { exit !(n == 5 && !bad) }' "$work/clock.txt"; then
    echo "ok: the clocks: 5 lists, each the time it waited (400,000 cycles, or 3,000 us)"
else
    echo "FAIL: the clocks"; cat "$work/clock.txt"; fails=$((fails + 1))
fi

# ---- 2. a bench built for this computer
"$here/host.sh" "$work/bench" "$here/bench.c" "$kit/sdk/firmware/revc/sdk/cvscale.c" \
    "$kit/lib/arcade/arcroms.c" "$kit/sdk/firmware/revc/sdk/swzip.c" -- -Wall -Wextra -Werror
if BENCH_LISTS=20 "$work/bench" | grep -q "^20 lists in"; then
    echo "ok: host.sh: the example bench runs on this computer, arc_roms_load left out"
else
    echo "FAIL: host.sh's bench"; fails=$((fails + 1))
fi

[ $fails = 0 ] && echo "armcount self-test: all passed" || { echo "armcount self-test: $fails failed"; exit 1; }
