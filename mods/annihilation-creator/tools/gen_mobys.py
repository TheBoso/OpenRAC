#!/usr/bin/env python3
"""Writes src/mobys_data.inc: every moby class of the campaign's levels, and the levels that have it.

    python tools/gen_mobys.py --openrac <OpenRAC checkout> --disc <PAL iso> [--check]

A class is listed for a level when that level's class table on the disc has a model for it, which is
what the port needs to make one somewhere else. The kinds and names are tools/names.txt's, written by
hand; every class must have one.

The table holds class numbers and level numbers only, nothing of the game's own data. --check compares
the text with the file and writes nothing. Standard library only (and OpenRAC's own extractor).
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# The campaign's levels: levels.tsv numbers 1 to 36, of which 15 and 25 do not exist.
CAMPAIGN = [n for n in range(1, 37) if n not in (15, 25)]
KINDS = "EBCVWIMSPHL"  # tools/names.txt says what each is


def classes_on_disc(openrac: Path, iso: Path) -> dict[int, set[int]]:
    """class -> the levels whose class table has a model for it."""
    sys.path.insert(0, str(openrac / "extractor"))
    import disc
    import level
    import wads

    opened = disc.Disc(iso)
    wad = wads.WadDisc(opened, wads.identify(opened))
    found: dict[int, set[int]] = {}
    for entry in wad.levels():
        if "level" not in entry or entry["id"] not in CAMPAIGN:
            continue
        index = level.load_wad_level(wad, entry).index
        count, table = struct.unpack_from("<II", index, 0x18)
        for row in range(count):
            offset, oclass = struct.unpack_from("<Ii", index, table + row * 32)
            if offset and 0 < oclass < 0x4000:
                found.setdefault(oclass, set()).add(entry["id"])
    return found


def names() -> dict[int, tuple[str, str]]:
    """class -> its kind and its name, from tools/names.txt."""
    out: dict[int, tuple[str, str]] = {}
    for number, line in enumerate((ROOT / "tools" / "names.txt").read_text(encoding="utf-8").splitlines(), 1):
        if not line or line.startswith("#"):
            continue
        oclass, kind, name = line.split(" ", 2)
        if kind not in KINDS or '"' in name or "\\" in name or int(oclass, 16) in out:
            raise SystemExit(f"tools/names.txt:{number}: {line}")
        out[int(oclass, 16)] = kind, name
    return out


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--openrac", type=Path, required=True)
    parser.add_argument("--disc", type=Path, required=True)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()

    named = names()
    lines = ["// Written by tools/gen_mobys.py: do not edit. {class, levels (bit n: level n), kind, name}"]
    for oclass, levels in sorted(classes_on_disc(args.openrac, args.disc).items()):
        mask = sum(1 << number for number in levels)
        if oclass not in named:
            raise SystemExit(f"tools/names.txt has no name for {oclass:04X}")
        lines.append("{0x%04X, 0x%010XULL, '%s', \"%s\"}," % (oclass, mask, *named[oclass]))
    text = "\n".join(lines) + "\n"
    target = ROOT / "src" / "mobys_data.inc"
    if args.check:
        same = target.exists() and target.read_text(encoding="utf-8") == text
        print("up to date" if same else "src/mobys_data.inc is stale")
        return 0 if same else 1
    target.write_text(text, encoding="utf-8", newline="\n")
    print(f"{len(lines) - 1} classes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
