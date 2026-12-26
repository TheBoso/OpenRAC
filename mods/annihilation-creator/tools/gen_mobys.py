#!/usr/bin/env python3
"""Writes src/mobys_data.inc, every moby class of the campaign's levels and the levels that have it, and
src/health_data.inc, the health of those that have any.

    python tools/gen_mobys.py --openrac <OpenRAC checkout> --disc <PAL iso> [--check]

A class is listed for a level when that level's class table on the disc has a model for it, which is
what the port needs to make one somewhere else. The kinds and names are tools/names.txt's, written by
hand; every class must have one.

A class's health on a level is what the port sets one up with elsewhere: that of the first of the class
placed there, or the one that names the fewest other mobys.

The tables hold numbers and our names only, none of the game's own files. --check compares the text with
the files and writes nothing. Standard library only (and OpenRAC's own extractor).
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


def word(data: bytes, at: int) -> int:
    return struct.unpack_from("<I", data, at)[0] if at + 4 <= len(data) else 0


def healths(gameplay: bytes) -> dict[int, int]:
    """class -> its health, from the placed mobys of a gameplay file (foreign_class.c's find_settings)."""
    links: dict[int, int] = {}
    at = word(gameplay, 0x58)
    while at and at + 8 <= len(gameplay) and (number := word(gameplay, at)) < 0x80000000:
        links[number] = links.get(number, 0) + 1
        at += 8
    chosen: dict[int, tuple[int, int, int]] = {}  # class -> links, settings, flags
    at = word(gameplay, 0x4C)
    count = word(gameplay, at)
    at += 16
    for _ in range(count):
        size = word(gameplay, at) & ~3
        if size < 136:
            break
        oclass, settings, flags = (word(gameplay, at + 4 * n) for n in (10, 26, 28))
        named = links.get(settings, 0)
        if oclass not in chosen or named < chosen[oclass][0]:
            chosen[oclass] = named, settings, flags
        at += size
    found: dict[int, int] = {}
    for oclass, (_, settings, flags) in chosen.items():
        # The flag of those that take hits, whose settings begin with where their damage record is.
        if settings >= 0x80000000 or not flags & 0x20:
            continue
        offset, size = struct.unpack_from("<II", gameplay, word(gameplay, 0x5C) + settings * 8)
        block = gameplay[word(gameplay, 0x60) + offset:][:size]
        record = word(block, 0)
        if record and record % 4 == 0 and record + 8 <= size:
            left, most = struct.unpack_from("<fh", block, record)
            if most > 0 and left == most:
                found[oclass] = most
    return found


def classes_on_disc(openrac: Path, iso: Path) -> tuple[dict[int, set[int]], dict[tuple[int, int], int]]:
    """class -> the levels whose class table has a model for it, and (class, level) -> its health."""
    sys.path.insert(0, str(openrac / "extractor"))
    import disc
    import level
    import wads

    opened = disc.Disc(iso)
    wad = wads.WadDisc(opened, wads.identify(opened))
    found: dict[int, set[int]] = {}
    health: dict[tuple[int, int], int] = {}
    for entry in wad.levels():
        if "level" not in entry or entry["id"] not in CAMPAIGN:
            continue
        loaded = level.load_wad_level(wad, entry)
        index = loaded.index
        health.update({(oclass, entry["id"]): most for oclass, most in healths(loaded.gameplay).items()})
        count, table = struct.unpack_from("<II", index, 0x18)
        for row in range(count):
            offset, oclass = struct.unpack_from("<Ii", index, table + row * 32)
            if offset and 0 < oclass < 0x4000:
                found.setdefault(oclass, set()).add(entry["id"])
    return found, health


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
    found, health = classes_on_disc(args.openrac, args.disc)
    for oclass, levels in sorted(found.items()):
        mask = sum(1 << number for number in levels)
        if oclass not in named:
            raise SystemExit(f"tools/names.txt has no name for {oclass:04X}")
        lines.append("{0x%04X, 0x%010XULL, '%s', \"%s\"}," % (oclass, mask, *named[oclass]))
    second = ["// Written by tools/gen_mobys.py: do not edit. {class, level, health}"]
    second += ["{0x%04X, %d, %d}," % (oclass, number, most)
               for (oclass, number), most in sorted(health.items()) if number in found.get(oclass, ())]
    stale = 0
    for name, rows in (("mobys_data.inc", lines), ("health_data.inc", second)):
        text = "\n".join(rows) + "\n"
        target = ROOT / "src" / name
        if args.check:
            if not target.exists() or target.read_text(encoding="utf-8") != text:
                print(f"src/{name} is stale")
                stale = 1
            continue
        target.write_text(text, encoding="utf-8", newline="\n")
        print(f"{name}: {len(rows) - 1} rows")
    return stale


if __name__ == "__main__":
    sys.exit(main())
