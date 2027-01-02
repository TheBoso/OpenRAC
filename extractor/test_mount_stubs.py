"""The stubs of a mounted game's creatures: made-up pages, code and poses; no disc data."""

from pathlib import Path
import struct
import tempfile
import unittest

from mount_figure import Sequence, measure
from mount_stubs import Code, Found, Known, Stub, definition, lacks, page, read_pages, strengths

PAGE = """# A level

| Class | Update | Placed (data) | What it does |
|---|---|---|---|
| 5000, 5001 | `biter_update` | 4, 2 | Update of a biter that leaps at you. |
| 5002 | `gunner_update` | by code | Shoots from afar. |
"""
SOURCE = """static inline int near(void) { return 1; }

void biter_bite(struct Moby *moby) {
    if (moby_anim_frame_number(moby) > 4) hurt(moby);
}

void biter_update(struct Moby *moby) {
    moby_anim_blend(moby, 0, 0, 8);
    moby_anim_blend(moby, 0xC, 0, 8);
    biter_bite(moby);
    other_thing(moby);
}

void other_thing(struct Moby *moby) {
    moby_anim_blend(moby, 7, 0, 8);
}
"""


class Walker:
    """A body over a foot that goes back along the ground and comes forward above it."""
    tracks = {0: [], 1: [], 2: []}

    def length(self, number):
        return 1.0

    def pose(self, number, time):
        still, top = (0.0, 0.0, 0.0), (0.0, 0.0, 2.0)
        if number == 0:
            return [still, top, (0.0, 0.0, 0.01 * (time % 1))]
        if number == 2:
            return [still, (0.0, 0.0, 2.0 - 1.8 * time), (time, 0.0, 0.0)]
        time %= 1.0
        foot = (1.0 - 4 * time, 0.0, 0.0) if time < 0.5 else (-1.0 + 4 * (time - 0.5), 0.0, 0.5)
        return [still, top, foot]

    def places(self, pose):
        return pose


class StubTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        for path, text in (("docs/game/levels/01_a.md", PAGE), ("src/levels/shared/biter.c", SOURCE)):
            (self.root / path).parent.mkdir(parents=True, exist_ok=True)
            (self.root / path).write_text(text, encoding="utf-8")
        (self.root / "nonmatching").mkdir()
        for name in ("shared_enemies.md", "shared_objects.md"):
            (self.root / "docs/game" / name).write_text("| 5001 | [`biter_update`](a.c) | 1, 2 | 9 | More. |\n", encoding="utf-8")

    def test_pages(self):
        known = read_pages(self.root)
        self.assertEqual((known[5000].update, known[5000].placed), ("biter_update", 4))
        self.assertEqual((known[5001].placed, known[5001].text), (2, "More."))
        self.assertEqual(known[5002].placed, 0)
        self.assertEqual(lacks(known[5000]), ["leaps"])
        self.assertEqual(lacks(known[5002]), [])
        self.assertEqual(lacks(Known("a_update"), {"a_lob_grenade", "walker_jump_step"}), ["lobbed shots"])

    def test_class_list(self):
        """Going Commando's pages: one list of every class, and what each does on the pages of the levels."""
        pages = self.root / "docs/game"
        (pages / "moby-classes.md").write_text(
            "| Class | Name | Update | Levels | Placed | pvars | Struct |\n|---:|---|---|---|---:|---:|---|\n"
            "| 2859 | Muckdweller | `muckdweller_update` | 1 | 41 | 0x200 |  |\n| 2860 | | | 1 | | | |\n", encoding="utf-8")
        (pages / "levels/oozla.md").write_text(
            "## Muckdweller (2859) and another\n\n| 2859 | Muckdweller | 41 |\n"
            "| 2859 | `muckdweller_update` | It comes up out of the mud and leaps. |\n", encoding="utf-8")
        (pages / "shared-enemies.md").write_text("", encoding="utf-8")
        known = read_pages(self.root)
        self.assertEqual((known[2859].update, known[2859].placed), ("muckdweller_update", 41))
        self.assertIn("out of the mud", known[2859].text)
        self.assertEqual(known[2859].pages, ['docs/game/levels/oozla.md, "Muckdweller (2859) and another"'])
        self.assertEqual((known[2860].update, known[2860].placed), ("", 0))

    def test_code(self):
        code = Code(self.root)
        names = code.own("biter_update")
        self.assertEqual(names, ["biter_update", "biter_bite"])
        played, waits = code.plays(names)
        self.assertEqual(played, {0: ["src/levels/shared/biter.c:8"], 12: ["src/levels/shared/biter.c:9"]})
        self.assertEqual(len(waits), 1)
        self.assertIn("biter.c:4: `if (moby_anim_frame_number(moby) > 4) hurt(moby);`", waits[0])
        self.assertEqual(code.own("not_there"), [])
        self.assertIn("other_thing", code.calls("biter_update"))

    def test_states_in_a_table(self):
        (self.root / "src/levels/shared/gunner.c").write_text(
            "void gunner_update(struct Moby *moby) {\n    moby_state_table_run(moby, gunner_state_table);\n}\n"
            "void gunner_volley(struct Moby *moby) {\n    moby_anim_blend(moby, 6, 0, 8);\n}\n", encoding="utf-8")
        self.assertEqual(Code(self.root).own("gunner_update"), ["gunner_update", "gunner_volley"])

    def test_strengths(self):
        gameplay = bytearray(0x400)
        struct.pack_into("<I", gameplay, 0x4C, 0x80)
        struct.pack_into("<2I", gameplay, 0x5C, 0x200, 0x280)
        struct.pack_into("<I", gameplay, 0x80, 2)
        for i, (oclass, flags) in enumerate(((5000, 0x20), (5001, 0))):
            at = 0x90 + 136 * i
            for word, value in ((0, 136), (10, oclass), (26, 0), (28, flags)):
                struct.pack_into("<I", gameplay, at + 4 * word, value)
        struct.pack_into("<2I", gameplay, 0x200, 0, 0x40)
        struct.pack_into("<I", gameplay, 0x280, 0x10)
        struct.pack_into("<fh", gameplay, 0x290, 7.0, 7)
        gameplay[0x2A4] = 3
        self.assertEqual(strengths(bytes(gameplay)), {5000: (7, 3)})

    def test_measure(self):
        sequences = [Sequence(n, 12, 60, []) for n in range(3)]
        self.assertAlmostEqual(measure(Walker(), sequences), 2.0)
        self.assertEqual([each.looks_like() for each in sequences], ["stand", "walk", "die"])
        self.assertAlmostEqual(sequences[1].speed, 4.0, places=3)

    def test_page(self):
        data = bytearray(0x48)
        struct.pack_into("<f", data, 0x24, 0.5)
        stub = Stub(5000, "enemy", "Biter", Found(bytes(data), [1], {1: (7, 3)}), Known("biter_update", 4, "It bites."),
                    [Sequence(0, 4, 20, []), Sequence(3, 4, 20, []), Sequence(12, 9, 30, [(2, 5)])], 1.5, [5001], ["leaps"])
        code = Code(self.root)
        text = page(stub, code, False, False)
        for part in ("| Its code | `biter_update`, src/levels/shared/biter.c:7 |", "level 1: 7, 3", "2 at 5", "biter_bite"):
            self.assertIn(part, text)
        entry = definition(stub, code.plays(code.own("biter_update"))[0])
        # Only what the code plays, and nothing decided.
        self.assertEqual(sorted(entry["sequences"]), ["0", "12"])
        self.assertIsNone(entry["health"])


if __name__ == "__main__":
    unittest.main()
