#!/usr/bin/env python3
"""test/dipcfg.py SET PORT=HEX ... -- MAME's cfg file for SET (to stdout)
with its DIP switch ports set to these values, as the game reads them:
each switch on the port as MAME keeps a change made in its menu, for
tools/mame-compare/mame-dump.sh -cfg.

    test/dipcfg.py galaga DSWA=f5 DSWB=d7 > galaga.cfg

The switches, their masks and MAME's defaults come from `mame -listxml SET`
(it starts no machine; SDL's dummy video driver all the same)."""
import os
import subprocess
import sys
import xml.etree.ElementTree as ET


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    name = sys.argv[1]
    want = {}
    for a in sys.argv[2:]:
        tag, _, v = a.partition("=")
        want[tag.lstrip(":")] = int(v, 16)
    env = dict(os.environ, SDL_VIDEODRIVER="dummy")
    xml = subprocess.run(["mame", "-listxml", name], capture_output=True, text=True, env=env, check=True).stdout
    machine = next((m for m in ET.fromstring(xml) if m.get("name") == name), None)
    if machine is None:
        sys.exit("dipcfg.py: MAME has no set %s" % name)
    lines, seen = [], set()
    for f in machine.iter("dipswitch"):
        tag = f.get("tag").lstrip(":")
        if tag not in want:
            continue
        seen.add(tag)
        mask = int(f.get("mask"))
        default = next((int(v.get("value")) for v in f.iter("dipvalue") if v.get("default") == "yes"), 0)
        lines.append('<port tag=":%s" type="DIPSWITCH" mask="%d" defvalue="%d" value="%d" />'
                     % (tag, mask, default & mask, want[tag] & mask))
    missing = set(want) - seen
    if missing:
        sys.exit("dipcfg.py: %s has no DIP switches on %s" % (name, " ".join(sorted(missing))))
    print('<?xml version="1.0"?>')
    print('<mameconfig version="10"><system name="%s"><input>' % name)
    print("\n".join(lines))
    print("</input></system></mameconfig>")


if __name__ == "__main__":
    main()
