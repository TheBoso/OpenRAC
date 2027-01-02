#!/usr/bin/env python3
"""Writes a stub for each creature of a mounted game: what is known of it, and what is to be made.

  mount_stubs.py ISO LEVELS OUT [--kinds enemy,boss] [--class N ...] [--no-pictures]

ISO is your own disc, LEVELS its levels extracted for the port (extract.py port). OUT gets:

    CLASS.md      the creature: its original code, its strength, what each sequence looks like and
                  where the code plays it, a definition with blanks, and what is left to do
    CLASS.png     every sequence, a row each, from its first frame to its last
    README.md     the creatures, those with the least missing first, and what the port lacks for them

The stub decides nothing. Who takes one reads the code it points to, fills in the definition and adds
it as mounts/GAME/CLASS.json (docs/port/DMOD.md, "Making a creature"). The pictures are of the game's
models: never commit or share OUT (LEGAL.md). Going Commando's and Up Your Arsenal's decomps have the
lists this reads.
"""

import argparse
from dataclasses import dataclass, field
import json
import math
from pathlib import Path
import re
import struct
import sys

sys.path.insert(1, str(next(p for p in Path(__file__).resolve().parents if (p / "tools/openrac_common").is_dir()) / "tools"))
from openrac_common import background  # noqa: E402

import errors  # noqa: E402
from disc import Disc  # noqa: E402
from formats import FormatError  # noqa: E402
import gltf_read  # noqa: E402
from mount import HERE, TITLES, class_names, creatures, levels  # noqa: E402
from mount_figure import Figure, Sequence, draw, measure  # noqa: E402
import wads  # noqa: E402

ROOT = HERE.parent
# A word in what the decomp says of a creature -> what the port may not have for it yet.
LACKS = (
    ("lobbed shots", r"\b(missiles?|lobs?|throws?|grenades?|mortars?)\b"),
    ("beams", r"\b(beams?|lasers?|zaps?|flamethrowers?)\b"),
    ("flying", r"\b(fl(y|ies|ying)|hovers?|jetpack|flyer|saucer|airborne)\b"),
    ("water", r"\b(swims?|water|underwater)\b"),
    ("leaps", r"\b(leaps?|jumps?|pounces?)\b"),
    ("burrowing", r"\b(burrows?|digs?|emerges?|underground)\b"),
    ("a second moby", r"\b(rider|upper half|linked object|carries)\b"),
)
ANIM_CALL = re.compile(r"\b\w*(?:anim|seq)\w*\(\s*\w+\s*,\s*(0x[0-9A-Fa-f]+|\d+)\s*[,)]")
FRAME_CALL = re.compile(r"^(?!extern).*\b(?:anim_frame_reached|moby_anim_frame|moby_anim_frame_number|moby_anim_passes|"
                        r"moby_get_anim_value)\w*\(.*$", re.M)
CALL = re.compile(r"\b([A-Za-z_]\w+)\s*\(")
DEFINITION = re.compile(r"^[A-Za-z_][\w \*]*?\b(\w+)\([^;{]*\)\s*\{", re.M)
# Where a decomp keeps what only another release has: every release has the rest. Nearly all of these are the
# same function with the release's own speeds and addresses.
RELEASES = {"ntsc": "us", "ntsc2": "us2", "pal": "pal", "jp": "jp", "kr": "kr"}
STATE_TABLE = re.compile(r"\bstate_table|_state_table\b")
MOST_FUNCTIONS = 60


def strengths(gameplay: bytes) -> dict[int, tuple[int, int]]:
    """Class number -> the health and the damage of the first of it that a level of Going Commando or Up
    Your Arsenal places, for the classes that take hits. Their settings begin with where their damage
    record is: the health left, the most of it, and at +0x14 what its attacks take."""
    def words(at: int, count: int = 1) -> tuple[int, ...]:
        return struct.unpack_from(f"<{count}I", gameplay, at)

    result: dict[int, tuple[int, int]] = {}
    placed, where, blocks = words(0x4C)[0], *words(0x5C, 2)
    at = placed + 16
    for _ in range(words(placed)[0]):
        size = words(at)[0] & ~3
        if size < 136:
            break
        oclass, settings, flags = (words(at + 4 * n)[0] for n in (10, 26, 28))
        at += size
        if settings >= 0x80000000 or not flags & 0x20 or oclass in result:
            continue
        offset, length = words(where + 8 * settings, 2)
        block = blocks + offset
        if length < 4 or block + length > len(gameplay):
            continue
        record, = words(block)
        if not record or record % 4 or record + 0x18 > length:
            continue
        left, most = struct.unpack_from("<fh", gameplay, block + record)
        if most > 0 and left == most:
            result[oclass] = most, gameplay[block + record + 0x14]
    return result


@dataclass
class Found:
    """A class on the disc: its data, the levels that have it, and its strength by level."""
    data: bytes
    levels: list[int] = field(default_factory=list)
    strength: dict[int, tuple[int, int]] = field(default_factory=dict)


def read_disc(disc: Disc, wanted: set[int], say) -> dict[int, Found]:
    found: dict[int, Found] = {}
    for number, level in levels(disc):
        for entry in level.table(0x18, 32):
            at, oclass = struct.unpack_from("<2i", entry)
            if at and oclass in wanted:
                if oclass not in found:
                    found[oclass] = Found(bytes(level.block(at)))
                found[oclass].levels.append(number)
        for oclass, strength in strengths(level.gameplay).items():
            if oclass in found:
                found[oclass].strength[number] = strength
        say(f"level {number}")
    return found


@dataclass
class Known:
    """What the decomp's pages say of a class."""
    update: str = ""
    placed: int = 0
    text: str = ""
    pages: list[str] = field(default_factory=list)  # parts of pages that are about it


def page_rows(text: str):
    """The rows of a page's tables that begin with class numbers: those, and the other cells."""
    for line in text.splitlines():
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if line.startswith("|") and len(cells) >= 3 and re.fullmatch(r"\d+(, \d+)*", cells[0]):
            yield [int(n) for n in cells[0].split(", ")], cells[1:]


def read_class_list(pages: Path) -> dict[int, Known]:
    """Class number -> what the pages of docs/game/ say of it, for Going Commando: one page lists every class
    with its update, and the pages of the levels say what each does."""
    known: dict[int, Known] = {}
    for numbers, cells in page_rows((pages / "moby-classes.md").read_text(encoding="utf-8")):
        update = re.search(r"`(\w+)`", cells[1])
        placed = re.fullmatch(r"\d+", cells[3])
        known[numbers[0]] = Known(update[1] if update else "", int(placed[0]) if placed else 0)
    for path in (*sorted((pages / "levels").glob("*.md")), pages / "shared-enemies.md", pages / "shared_objects.md"):
        text = path.read_text(encoding="utf-8")
        for numbers, cells in page_rows(text):
            # A row that says what it does, and not only how many there are.
            says = next((c for c in cells if len(c.split()) > 5), "")
            for number in numbers:
                if number in known:
                    known[number].text = known[number].text or says
        for heading in re.findall(r"^##+ (.*)$", text, re.M):
            for number in re.findall(r"\b\d{3,4}\b", heading):
                if int(number) in known:
                    known[int(number)].pages.append(f"docs/game/{path.relative_to(pages).as_posix()}, \"{heading}\"")
    return known


def read_pages(decomp: Path) -> dict[int, Known]:
    """Class number -> what the pages of docs/game/ say of it."""
    known: dict[int, Known] = {}
    pages = decomp / "docs/game"
    if (pages / "moby-classes.md").is_file():
        return read_class_list(pages)
    for path in (pages / "shared_enemies.md", pages / "shared_objects.md", *sorted((pages / "levels").glob("[0-9]*.md"))):
        for numbers, cells in page_rows(path.read_text(encoding="utf-8")):
            name = re.search(r"`(\w+)`", cells[0])
            if not name:
                continue
            # Only a level's page says how many stand there.
            counts = [] if path.parent == pages else re.findall(r"\d+", cells[1])
            for i, number in enumerate(numbers):
                each = known.setdefault(number, Known())
                each.update = each.update or name[1]
                each.placed += int(counts[i]) if len(counts) == len(numbers) else 0
                if len(cells) > 2:
                    each.text = each.text or cells[-1]
    return known


@dataclass
class Function:
    path: Path
    line: int
    body: str
    matches: bool


class Code:
    """The decomp's C, by function."""

    def __init__(self, decomp: Path, release: str = ""):
        self.root = decomp
        self.functions: dict[str, Function] = {}
        # A function's name -> the file of it that RELEASE, the disc's, has for its own.
        self.others = {path.stem: path.relative_to(decomp).as_posix()
                       for path in sorted((decomp / "src" / release).rglob("*.c"))} if release else {}
        for folder in ("src", "nonmatching"):
            for path in sorted((decomp / folder).rglob("*.c")):
                if path.relative_to(decomp).parts[1] in RELEASES.values():
                    continue
                text = path.read_text(encoding="utf-8", errors="replace")
                starts = [(m.start(), m[1]) for m in DEFINITION.finditer(text)]
                for (start, name), (end, _) in zip(starts, starts[1:] + [(len(text), "")]):
                    if name not in self.functions:
                        line = text.count("\n", 0, start) + 1
                        self.functions[name] = Function(path, line, text[start:end], folder == "src")

    def own(self, update: str) -> list[str]:
        """UPDATE and the functions that belong to it alone: of those it calls, and they call, the
        ones that share its name's stem. Where its states are run from a table in the game's data,
        which is not in the code, every function with the stem is one of them."""
        if update not in self.functions:
            return []
        stem = re.sub(r"(_state_machine|_update|_00[0-9A-Fa-f]{6}|_l\d\d)+$", "", update)
        order, todo = [], [update]
        while todo and len(order) < MOST_FUNCTIONS:
            name = todo.pop(0)
            if name not in order:
                order.append(name)
                todo += [c for c in dict.fromkeys(CALL.findall(self.functions[name].body))
                         if c in self.functions and c.startswith(stem)]
                if STATE_TABLE.search(self.functions[name].body):
                    todo += [c for c in self.functions if c.startswith(stem + "_")]
        return order

    def calls(self, update: str) -> set[str]:
        """The names of all that the code of UPDATE calls."""
        own = self.own(update)
        return set(own).union(*(CALL.findall(self.functions[name].body) for name in own))

    def link(self, name: str, at: int = 0) -> str:
        """Where the function is, or the character AT of it."""
        function = self.functions[name]
        return f"{function.path.relative_to(self.root).as_posix()}:{function.line + function.body.count(chr(10), 0, at)}"

    def plays(self, names: list[str]) -> tuple[dict[int, list[str]], list[str]]:
        """Sequence -> where the code of NAMES plays it; and where it waits for a frame."""
        plays: dict[int, list[str]] = {}
        waits = []
        for name in names:
            body = self.functions[name].body
            for m in ANIM_CALL.finditer(body):
                plays.setdefault(int(m[1], 0), []).append(self.link(name, m.start()))
            waits += [f"{self.link(name, m.start())}: `{m[0].strip()}`" for m in FRAME_CALL.finditer(body)]
        return plays, waits


@dataclass
class Stub:
    """All that goes into a creature's page."""
    oclass: int
    kind: str
    name: str
    found: Found
    known: Known
    sequences: list[Sequence]
    height: float
    same: list[int]
    lacks: list[str]


def lacks(known: Known, calls: set[str] = frozenset()) -> list[str]:
    """What the port may lack for a creature, by what the page says and the names its code CALLS. The
    walker that all share has names of its own for steps and jumps."""
    said = " ".join([known.update, known.text, *sorted(c for c in calls if not c.startswith("walker_"))]).replace("_", " ")
    return [what for what, words in LACKS if re.search(words, said, re.I)]


def class_scale(data: bytes) -> float:
    return struct.unpack_from("<f", data, 0x24)[0]


def header_sequences(data: bytes) -> list[Sequence]:
    """What the class's data says of its sequences: their frames, how long they are, their events."""
    joints, count = data[8], data[0xC]
    result = []
    for number, at in enumerate(struct.unpack_from(f"<{count}i", data, 0x48) if joints else ()):
        if at <= 0:
            continue
        frames, _, triggers = struct.unpack_from("<3B", data, at + 0x10)
        override, = struct.unpack_from("<f", data, at + 0x18)
        ticks = 0.0
        for k in range(frames):
            place, = struct.unpack_from("<I", data, at + 0x1C + 4 * k)
            rate = override or struct.unpack_from("<f", data, place & 0x0FFFFFFF)[0]
            ticks += 1 / rate if 0 < rate < math.inf else 0
        events = struct.unpack_from(f"<{triggers}I", data, at + 0x1C + 4 * frames)
        result.append(Sequence(number, frames, round(ticks), [(e & 0xFFFF, e >> 20) for e in events]))
    return result


def definition(stub: Stub, played: dict[int, list[str]]) -> dict:
    """What mounts/GAME/CLASS.json is to say, with null for what somebody must decide. Only the sequences
    the code plays are in it, or all when none is known."""
    def entry(each: Sequence) -> dict:
        use = each.looks_like()
        if use == "walk":
            return {"for": "walk", "speed": round(each.speed, 1)}
        if use == "die":
            return {"for": "die", "highest": None, "lands": None, "ends": each.frames - 1}
        return {"for": use} if use == "stand" else {"for": "act", "action": None}

    shown = [each for each in stub.sequences if each.number in played] or stub.sequences
    return {"class": stub.oclass, "scale": None, "health": None,
            "body": {"radius": None, "height": round(stub.height, 2) or None, "step": 0.5},
            "move": {"speed": None, "acceleration": None, "turn": None, "turn_acceleration": None},
            "sight": {"range": None, "height": None},
            "sequences": {str(each.number): entry(each) for each in shown}, "fidgets": [], "attacks": []}


def definition_text(entry: dict) -> str:
    """ENTRY as mounts/GAME/CLASS.json has it: a part on each line, and a sequence on each."""
    parts = []
    for key, value in entry.items():
        if key == "sequences":
            rows = ",\n".join(f'    "{number}": {json.dumps(use)}' for number, use in value.items())
            parts.append(f'  "sequences": {{\n{rows}\n  }}')
        else:
            parts.append(f"  {json.dumps(key)}: {json.dumps(value)}")
    return "{\n" + ",\n".join(parts) + "\n}"


def facts(stub: Stub, code: Code) -> list[str]:
    """The table at the top of a page."""
    known, found = stub.known, stub.found
    if known.update in code.functions:
        near = "" if code.functions[known.update].matches else ", a near miss: read it with care"
        where = f"`{known.update}`, {code.link(known.update)}{near}"
    else:
        where = f"`{known.update}`, not in C yet" if known.update else "not known"
    strength = "; ".join(f"level {n}: {h}, {d}" for n, (h, d) in sorted(found.strength.items()))
    own = struct.unpack_from("<i", found.data, 0x10)[0] > 0
    rows = [("Kind", stub.kind), ("Levels", ", ".join(map(str, found.levels))),
            ("Placed at the start of a level", known.placed), ("Its code", where),
            ("As this disc has it", code.others.get(known.update, "")),
            ("More of it", "; ".join(known.pages)),
            ("The same code runs", ", ".join(map(str, stub.same))), ("Health and damage there", strength),
            ("Height standing", f"{stub.height:.2f}"), ("Scale of the class", f"{class_scale(found.data):.3f}"),
            ("Collision of its own", "yes" if own else "no"), ("The port may lack", ", ".join(stub.lacks))]
    return ["| | |", "|---|---|"] + [f"| {name} | {value} |" for name, value in rows if value != ""]


def to_do(stub: Stub, in_c: bool) -> list[str]:
    todo = ["Read its code: which states it has, which sequence each plays, when it attacks and how far it sees."
            if in_c else "Its code is not in C. Find it in the level's listing, or go by the picture and say so in the commit.",
            "Look at the picture and give each sequence its use; leave out those nothing plays.",
            "Fill in the blanks. Speeds and distances are the game's (its code counts 50 ticks a second on a PAL disc); "
            "health and damage are in Deadlocked's scale.",
            "See what it does after an attack that hit: many laugh or roar then, and only then (taunt). "
            "See whether its code changes how fast a sequence plays (rate)."]
    todo += [f"Does it need {what}? If a definition cannot say that yet, make it for all creatures first." for what in stub.lacks]
    if stub.same:
        todo.append("Do the classes with the same code together.")
    return todo + ["Write it in extractor/mounts, make the mount, and try it on the flat map: it stands, walks without "
                   "sliding, attacks, is hit, dies, and fights on both sides.", "Say in the commit what it does not do yet."]


def page(stub: Stub, code: Code, picture: bool, made: bool) -> str:
    """A creature's page."""
    names = code.own(stub.known.update)
    played, waits = code.plays(names)
    lines = [f"# {stub.name or 'No name'} ({stub.oclass}, 0x{stub.oclass:04X})", ""]
    if made:
        lines += ["**This one is made**: it has a definition already.", ""]
    lines += [stub.known.text or "The decomp's pages say nothing of it.", "", *facts(stub, code), "", "## Sequences", ""]
    if picture:
        lines += [f"![every sequence, from its first frame to its last]({stub.oclass}.png)", ""]
    lines += ["\"Looks like\" is measured and may be wrong: the picture and the code decide. A frame in the code and in a "
              "definition is 2 ticks, and not one of this table's.", "",
              "| Sequence | Frames | Ticks | Looks like | Feet, a second | Off the ground | Height at the end | Sounds | Played at |",
              "|---:|---:|---:|---|---:|---:|---:|---|---|"]
    for each in stub.sequences:
        where = played.get(each.number, [])
        more = f" and {len(where) - 3} more" if len(where) > 3 else ""
        lines.append(f"| {each.number} | {each.frames} | {each.ticks} | {each.looks_like()} | {each.speed:.1f} | {each.lowest:.2f} "
                     f"| {100 * each.ends:.0f}% | {', '.join(f'{sound} at {frame}' for sound, frame in each.events)} | {', '.join(where[:3])}{more} |")
    if waits:
        lines += ["", "The code asks for the frame here, mostly to hurt, to fire or to make a sound:", ""]
        lines += [f"- {wait}" for wait in waits[:30]]
    if len(names) > 1:
        lines += ["", "## Its other functions", ""] + [f"- `{name}`, {code.link(name)}" for name in names[1:]]
    lines += ["", "## The definition", "", "```json", definition_text(definition(stub, played)), "```", "", "## To do", ""]
    return "\n".join(lines + [f"- [ ] {each}" for each in to_do(stub, bool(names))]) + "\n"


def overview(title: str, stubs: list[Stub], made: set[int], code: Code) -> str:
    """The list of the stubs, in the order to take them."""
    def rest(stub: Stub):
        return (stub.oclass in made, stub.known.update not in code.functions, len(stub.lacks), -stub.known.placed, stub.oclass)

    count: dict[str, int] = {}
    for stub in stubs:
        for what in stub.lacks:
            count[what] = count.get(what, 0) + 1
    lines = [f"# {title}: creatures to make", "",
             f"{len(stubs)} creatures, {sum(s.oclass in made for s in stubs)} made, "
             f"{sum(s.known.update in code.functions for s in stubs)} with their code in C. Written by extractor/mount_stubs.py.",
             "", "What the port may lack, and for how many:", ""]
    lines += [f"- {what}: {n}" for what, n in sorted(count.items(), key=lambda each: -each[1])]
    lines += ["", "| Class | Name | Kind | Placed | Code | May lack | Same code |", "|---|---|---|---:|---|---|---|"]
    for stub in sorted(stubs, key=rest):
        state = "made" if stub.oclass in made else "C" if stub.known.update in code.functions else "not in C"
        lines.append(f"| [{stub.oclass}]({stub.oclass}.md) | {stub.name} | {stub.kind} | {stub.known.placed} | {state} "
                     f"| {', '.join(stub.lacks)} | {', '.join(map(str, stub.same))} |")
    return "\n".join(lines) + "\n"


def build(disc: Disc, game: str, version: str, files: Path, out: Path, kinds: set[str], only: set[int], pictures: bool, say) -> int:
    """Writes the stubs in OUT and returns how many."""
    decomp = ROOT / f"games/{game}/decomp"
    names, made = class_names(game), set(creatures(game))
    known, code = read_pages(decomp), Code(decomp, RELEASES.get(version, ""))
    if not known or not code.functions:
        raise FormatError(f"games/{game}/decomp is not there: git submodule update --init games/{game}/decomp")
    found = read_disc(disc, only or {oclass for oclass, (kind, _) in names.items() if kind in kinds}, say)
    stubs = []
    for oclass, each in sorted(found.items()):
        about, sequences = known.get(oclass, Known()), header_sequences(each.data)
        path = next((p for n in each.levels if (p := files / f"level_{n:02}/mobys/moby_{oclass}.glb").is_file()), None)
        figure = Figure(path, class_scale(each.data)) if path is not None and sequences else None
        height = measure(figure, sequences) if figure else 0.0
        same = sorted(n for n, k in known.items() if n != oclass and k.update and k.update == about.update)
        stub = Stub(oclass, *names.get(oclass, ("", "")), each, about, sequences, height, same, lacks(about, code.calls(about.update)))
        picture = pictures and figure is not None and bool(figure.faces and figure.tracks)
        if picture:
            (out / f"{oclass}.png").write_bytes(draw(figure, sequences))
        (out / f"{oclass}.md").write_text(page(stub, code, picture, oclass in made), encoding="utf-8", newline="\n")
        stubs.append(stub)
        say(f"{oclass} {stub.name}")
    (out / "README.md").write_text(overview(TITLES[game], stubs, made, code), encoding="utf-8", newline="\n")
    return len(stubs)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("iso", type=Path)
    parser.add_argument("levels", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--kinds", default="enemy,boss", help="the kinds in mounts/GAME.tsv to write (default: enemy,boss)")
    parser.add_argument("--class", dest="only", type=int, action="append", default=[], help="only this class; may be given again")
    parser.add_argument("--no-pictures", action="store_true")
    args = parser.parse_args()
    background.lower_priority()
    try:
        if args.out.resolve().is_relative_to(ROOT):
            raise FormatError("the stubs have pictures of the game's models: write them outside the repository")
        with Disc(args.iso) as disc:
            later = wads.identify(disc)
            if later is None or later.game not in ("rac2", "rac3"):
                raise FormatError("only the creatures of Going Commando and Up Your Arsenal have stubs so far")
            args.out.mkdir(parents=True, exist_ok=True)
            count = build(disc, later.game, later.key, args.levels, args.out, set(args.kinds.split(",")), set(args.only),
                          not args.no_pictures, lambda text: print(text, flush=True))
        print(f"{args.out}: {count} stubs")
    except (OSError, FormatError, gltf_read.GltfError, struct.error) as exc:
        errors.say(exc)
        parser.exit(1, f"mount_stubs: {exc}\n")


if __name__ == "__main__":
    main()
