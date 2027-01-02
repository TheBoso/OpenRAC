"""src/classes.inc of tools/names.txt and the SDK's list of Deadlocked's classes.

  python tools/catalogue.py [the SDK's folder]
"""
import pathlib
import re
import sys

here = pathlib.Path(__file__).resolve().parent
sdk = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else here.parents[2] / "sdk"

levels = {}
for line in (sdk / "catalogue/rac4/classes.tsv").read_text(encoding="utf-8").splitlines():
    if line and not line.startswith("#"):
        cells = line.split("\t")
        # Not the menu's own program, nor a split screen's copy of a level.
        levels[int(cells[0])] = [n for n in map(int, cells[2].split(",")) if 1 <= n <= 15 or 41 <= n <= 54]

rows, seen = [], set()
for line in (here / "names.txt").read_text(encoding="utf-8").splitlines():
    if not line or line.startswith("#"):
        continue
    number, kind, name = line.split(" ", 2)
    number, _, only = number.partition("@")
    number, _, of = number.partition(":")
    number, _, kit = number.partition("+")
    number = int(number) + sum(int(ability) << 16 + 4 * i for i, ability in enumerate(re.findall(r"\d+", kit)))
    assert number not in seen, f"{number} is named twice"
    seen.add(number)
    has = levels.get(number % 65536)
    assert has, f"{number} is in no level"
    there = [n for n in has if (not of or n in levels[int(of)]) and (not only or str(n) in only.split(","))]
    assert there, f"{number} is in no level with {of}"
    mask = sum(1 << n for n in there)
    rows.append(f'    {{{number}, Kind::{kind}, "{name}", 0x{mask:X}ull}},')
(here.parent / "src/classes.inc").write_text(
    "// Made by tools/catalogue.py of tools/names.txt: a class, its kind, its name and a bit for each level that has it.\n" + "\n".join(rows) + "\n",
    encoding="utf-8", newline="\n")
print(len(rows), "classes")
