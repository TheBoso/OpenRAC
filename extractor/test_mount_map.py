"""The maps of a mounted game: a ground, lights and places of the test's own; no disc data."""

import json
from pathlib import Path
import struct
import tempfile
import unittest

import collision
from mount_map import LIGHT, LIGHTS, ground, lights, maps, places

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


if __name__ == "__main__":
    unittest.main()
