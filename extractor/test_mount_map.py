"""The maps of a mounted game: a ground, lights and places of the test's own; no disc data."""

import json
from pathlib import Path
import struct
import tempfile
import unittest

import collision
from games import UYA_MOBY
from mount_map import LIGHT, LIGHTS, ground, lights, maps, match_of, places

GAMES = Path(__file__).resolve().parent / "mounts"


class MapTests(unittest.TestCase):
    def test_definitions(self):
        for game in GAMES.iterdir():
            says = maps(game) if game.is_dir() else {}
            for level, own in says.get("maps", {}).items():
                with self.subTest(game=game.name, level=level):
                    self.assertTrue(0 <= int(level) < 100)
                    self.assertGreater(own.get("host", says["host"]), 0)
                    self.assertEqual(len(own.get("start", [0] * 4)), 4)

    def test_a_map_of_its_own_file(self):
        with tempfile.TemporaryDirectory() as folder:
            self.assertEqual(maps(Path(folder)), {})
            (Path(folder) / "maps").mkdir()
            (Path(folder) / "maps" / "maps.json").write_text(json.dumps({"host": 4, "maps": {"40": {}, "41": {"host": 5}}}))
            (Path(folder) / "maps" / "41.json").write_text(json.dumps({"start": [1, 2, 3, 0]}))
            self.assertEqual(maps(Path(folder))["maps"], {"40": {}, "41": {"host": 5, "start": [1, 2, 3, 0]}})

    def test_surfaces(self):
        corners = [(0, 0, 0), (64, 0, 0), (0, 64, 0)]
        leaf = collision.Leaf(corners, [((0, 1, 2), 0x25), ((0, 1, 2), 0x02)])
        block = collision.write(collision.Block((0, 1), {0: (0, 1)}, {(0, 0): (0, 1)}, {(0, 0, 0): leaf}, [0], [(0, 0)],
                                                [(0, 0, 0)], None))
        cell, = collision.parse(ground(block, {5: 31})).cells.values()
        self.assertEqual([kind for _, kind in cell.faces], [0x3F, 0x02])

    def test_lights_are_as_many_as_there_is_room_for(self):
        for count in (1, LIGHTS + 2):
            sets = b"".join(bytes([k]) * LIGHT for k in range(count))
            found = lights(struct.pack("<2I", 0, 8) + struct.pack("<4I", count, 0, 0, 0) + sets, 4)
            self.assertEqual(found, b"".join(bytes([k if k < count else 0]) * LIGHT for k in range(LIGHTS)))

    def test_places(self):
        cuboid = (0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 10, 20, 30, 1)
        file = struct.pack("<I", 4) + struct.pack("<4I", 1, 0, 0, 0) + struct.pack("<16f", *cuboid) + bytes(64)
        (x, y, z, yaw), = places(file, 0)
        self.assertEqual((x, y, z), (10, 20, 30))
        self.assertAlmostEqual(yaw, 1.5708, 4)

    def test_a_match(self):
        """A node goes where its crank is, a moby keeps its place, and the two games' lists of places to begin at."""
        says = {"setup": {"class": 9, "table": 92, "data": 96}, "cuboids": 104,
                "match": {"host": 42, "paths": 120, "setup": 19, "keeps": [20], "node": {"class": 1, "crank": 2, "as": 11},
                          "classes": {"3": {"as": 13, "words": {"0": 6}}, "4": {"as": 14, "copies": [4]}}}}
        given = [-1] * 232
        given[0:2], given[8:10], given[128:130] = [5, 6], [7, 8], [3, 4]
        data = struct.pack("<2i", 70, 71) + struct.pack("<232i", *given)

        def moby(oclass, x, row=-1):
            named = UYA_MOBY.usual | {k: 0 for k in UYA_MOBY.fields if k not in UYA_MOBY.usual}
            named |= {"class_id": oclass, "x": x, "scale": 0.5, "pvar_index": row, "light": 40}
            return struct.pack(UYA_MOBY.layout, *(named[k] for k in UYA_MOBY.fields))

        placed = [moby(1, 10), moby(2, 90), moby(2, 13), moby(3, 30), moby(4, 40, 0), moby(5, 50), moby(9, 60, 1)]
        parts = {0x4C: struct.pack("<4i", len(placed), 0, 0, 0) + b"".join(placed),
                 92: struct.pack("<4i", 0, 8, 8, 928), 96: data,
                 104: struct.pack("<4i", 1, 0, 0, 0) + b"c" * 128, 120: struct.pack("<4i", 1, 32, 4, 0) + b"p" * 20 + b"x"}
        file = bytearray(128)
        for word, part in parts.items():
            struct.pack_into("<I", file, word, len(file))
            file += part
        level = type("Level", (), {"game": "rac3", "gameplay": bytes(file)})
        match, cuboids, paths = match_of(level, says)
        self.assertEqual([m[0] for m in match["mobys"]], [11, 13, 14, 19, 20])
        self.assertEqual([m[1] for m in match["mobys"]], [13, 30, 40, 60, 60])
        self.assertEqual([m[7:9] for m in match["mobys"][:2]], [[1.0, 0], [0.5, 0]])
        words = {(k, at): value for k, at, value in match["words"]}
        self.assertEqual((words[1, 0], words[2, 4]), (6, 71))
        self.assertEqual([words[3, 4 * k] for k in range(9)], [5, 5, 5, 6, 6, 6, 7, 8, -1])
        self.assertEqual([words[3, 4 * k] for k in (96, 97, 128, 129, 130)], [0, 0, 3, 4, -1])
        self.assertEqual((match["nodes"], len(cuboids), paths[-20:]), (1, 144, b"p" * 20))


if __name__ == "__main__":
    unittest.main()
