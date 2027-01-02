import struct
import unittest

from games import UYA_MOBY
from mount_siege import FIELDS, KINDS, NODE_FIELDS, groups, siege_of, with_numbers

SAYS = {"setup": {"class": 9, "table": 92, "data": 96},
        "match": {"node": {"class": 1, "crank": 2, "as": 11}},
        "siege": {"groups": 80, "computers": 0, "strength": 2, "base": {"groups": [0], "core": 4},
                  "node": {"turrets": 0, "guards": 4, "crank": 8, "turns": ["f", 0], "sends": 4},
                  "units": {"3": {"kind": "computer"}, "4": {"kind": "core", "health": ["h", 0]},
                            "5": {"kind": "turret", "health": ["h", 0], "range": ["f", 4]},
                            "6": {"kind": "ranger", "team": 0, "path": 4}, "7": {"kind": "entrance", "base": 0, "other": 4}}}}


def level_of(placed: list[tuple[int, bytes]]):
    """A level of mobys: of each its class and its variables."""
    table, data, mobys = b"", b"", b""
    for k, (oclass, own) in enumerate(placed):
        named = UYA_MOBY.usual | {n: 0 for n in UYA_MOBY.fields if n not in UYA_MOBY.usual}
        named |= {"class_id": oclass, "x": 10 * k, "scale": 1, "pvar_index": k}
        mobys += struct.pack(UYA_MOBY.layout, *(named[n] for n in UYA_MOBY.fields))
        table += struct.pack("<2i", len(data), len(own))
        data += own
    # Two groups: the turret of the first base, and that of the node; and the guards of it.
    members = [[4], [5], [8, 9]]
    starts, lists = [], b""
    for group in members:
        starts.append(len(lists))
        lists += b"".join(struct.pack("<H", m | (0x8000 if m == group[-1] else 0)) for m in group)
    parts = {0x4C: struct.pack("<4i", len(placed), 0, 0, 0) + mobys, 92: table, 96: data,
             80: struct.pack("<4i", 3, 0, 0, 0) + struct.pack("<3i", *starts) + lists}
    file = bytearray(128)
    for word, part in parts.items():
        struct.pack_into("<I", file, word, len(file))
        file += part
    return type("Level", (), {"game": "rac3", "gameplay": bytes(file)})


class SiegeTest(unittest.TestCase):
    def setUp(self):
        self.level = level_of([
            (3, struct.pack("<2i", 0, 2)), (3, struct.pack("<2i", -1, 3)),   # the bases' computers: group, core
            (4, struct.pack("<h", 100)), (4, struct.pack("<h", 100)),        # the cores
            (5, struct.pack("<hhf", 20, 0, 16.0)), (5, struct.pack("<hhf", 30, 0, 25.0)),  # a base's turret, a node's
            (1, struct.pack("<3i", 1, 7, 10)),                               # a node: turrets, guards, crank
            (8, struct.pack("<2i", 2, 1)),                                   # its list of guards: group, how many
            (6, struct.pack("<2i", 2, 4)), (6, struct.pack("<2i", -1, 5)),   # one there from the start, one that waits
            (2, struct.pack("<f", 4.0)),                                     # the crank
            (7, struct.pack("<2i", 1, 12)), (7, struct.pack("<2i", -1, 11)), # the pads of the second base
            (9, struct.pack("<2i", 0, 1) + struct.pack("<230i", *[-1] * 230)),  # the match's own
        ])

    def units(self):
        return [dict(zip(FIELDS, unit)) for unit in siege_of(self.level, SAYS)["units"]]

    def test_groups(self):
        self.assertEqual(groups(self.level.gameplay, 80), [[4], [5], [8, 9]])

    def test_whose_each_is(self):
        found = [(KINDS[u["kind"]], u["team"], u["node"]) for u in self.units()]
        self.assertEqual(found, [("computer", 0, -1), ("computer", 1, -1), ("core", 0, -1), ("core", 1, -1), ("turret", 0, -1),
                                 ("turret", 2, 0), ("ranger", 2, 0), ("ranger", 3, 0), ("entrance", 1, -1), ("exit", 1, -1)])

    def test_what_each_has(self):
        units = self.units()
        self.assertEqual((units[4]["health"], units[4]["range"], units[5]["x"]), (40, 16.0, 50))
        self.assertEqual((units[6]["path"], units[7]["path"], units[0]["path"]), (4, 5, -1))
        self.assertEqual((units[8]["other"], units[9]["other"]), (9, 8))

    def test_the_node_stands_at_its_crank(self):
        node, = siege_of(self.level, SAYS)["nodes"]
        self.assertEqual(dict(zip(NODE_FIELDS, node)), {"x": 100, "y": 0, "z": 0, "turns": 4.0, "guards": 1})

    def test_without_nodes_there_is_none(self):
        self.assertIsNone(siege_of(level_of([(5, bytes(8))]), SAYS))

    def test_the_mounts_numbers(self):
        siege = siege_of(self.level, SAYS)
        with_numbers(siege, {4: 900})
        self.assertEqual([unit[1] for unit in siege["units"]][:5], [0, 0, 900, 900, 0])
        with_numbers(None, {})


if __name__ == "__main__":
    unittest.main()
