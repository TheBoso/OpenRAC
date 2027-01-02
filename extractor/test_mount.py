"""The mounts of other games: a synthetic class written anew, and the numbers; no disc data."""

import math
from pathlib import Path
import re
import struct
import unittest

from formats import FormatError
from mount import (FREE, GAMES, PUFFS, bolt_of, bolts, bolts_by_place, class_names, creatures, given_numbers, joints_there,
                   mind_of, missiles, numbers, pictures, tinted, traits, variant_of)
from mount_class import HEADER, Key, Spin, Throw, Traits, backwards, convert_class, with_body, with_joints
from moby_anim import bind_pose, class_sequences, keys, packed_keys
from test_moby_anim import fixture

ROOT = Path(__file__).resolve().parents[1]


def close(a, b, by=1e-3):
    return all(abs(x - y) < by for x, y in zip(a, b))


def turn(q, v):
    """V turned by the quaternion Q (x, y, z, w)."""
    x, y, z, w = q
    u = (2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]), 2 * (x * v[1] - y * v[0]))
    return (v[0] + w * u[0] + y * u[2] - z * u[1], v[1] + w * u[1] + z * u[0] - x * u[2],
            v[2] + w * u[2] + x * u[1] - y * u[0])


class ConvertTests(unittest.TestCase):
    def test_bind_pose_and_keys(self):
        old, new = fixture(), convert_class(fixture())
        skeleton, common = struct.unpack_from("<2i", old, 0x14)
        joints, rest = bind_pose(old, 2, skeleton, common)
        skeleton, common = struct.unpack_from("<2i", new, 0x14)
        again, rest_again = bind_pose(new, 2, skeleton, common, True)
        for a, b in zip(joints, again):
            self.assertEqual(a.parent, b.parent)
            self.assertTrue(close(a.inverse_bind, b.inverse_bind))
        for (_, _, before), (_, _, after) in zip(class_sequences(old), class_sequences(new), strict=True):
            times, values, loop = keys(old, before, 2, rest)
            packed_times, packed, _ = packed_keys(new, after, 2, rest_again, [False, False])
            self.assertTrue(close(times[:len(packed_times)], packed_times) or not loop)
            for a, b in zip(values, packed):
                self.assertTrue(all(close(a[channel], b[channel]) for channel in a))

    def test_every_sequence_names_its_traits(self):
        new = convert_class(fixture(), {1: Traits(gait=1, speed=3.0), 0: Traits(reaction=5, hit=Throw(ends=9))})
        records = []
        for at in struct.unpack_from("<2i", new, 0x48):
            block = at + struct.unpack_from("<I", new, at + 0x18)[0]
            records.append([at + place if place else 0 for place in struct.unpack_from("<2I", new, block)])
        (throw, dying), (none, walking) = records
        self.assertEqual((new[throw], new[throw + 2], none), (5, 9, 0))
        self.assertEqual((new[dying + 6], new[walking + 3]), (5, 1))
        self.assertEqual(struct.unpack_from("<f", new, walking + 12), (3.0,))
        # A class with none still has the block: the game reads through it.
        plain = convert_class(fixture())
        at, = struct.unpack_from("<i", plain, 0x48)
        block = at + struct.unpack_from("<I", plain, at + 0x18)[0]
        self.assertEqual(struct.unpack_from("<2I", plain, block), (0, 0))

    def test_one_that_flies(self):
        """The game plays a sequence of the ground only on it, which the traits' first byte says."""
        creature = {"sequences": {"0": {"for": "stand"}}}
        for flies, ground in (({}, 1), ({"flies": {}}, 0)):
            new = convert_class(fixture(), traits({**creature, **flies}))
            sequence, = struct.unpack_from("<i", new, 0x48)
            block = sequence + struct.unpack_from("<I", new, sequence + 0x18)[0]
            self.assertEqual(new[sequence + struct.unpack_from("<I", new, block + 4)[0]], ground)

    def test_scale_of_a_root(self):
        """It stays with the root where its class does not say that it goes on."""
        new = convert_class(fixture())
        common, = struct.unpack_from("<i", new, 0x18)
        self.assertEqual(new[common + 12], 0x7F)

    def test_missing_sequence_is_the_first(self):
        data = bytearray(fixture())
        struct.pack_into("<i", data, 0x4C, 0)
        first, second = struct.unpack_from("<2i", convert_class(bytes(data)), 0x48)
        self.assertTrue(first > 0 and second > first)

    def test_moves_as_another(self):
        """A skin with a sequence of its own, or none, has those of the other class."""
        bare = bytearray(fixture())
        bare[0xC] = 1
        self.assertEqual(convert_class(bytes(bare), moves=fixture()), convert_class(fixture()))
        bare[8] = 1
        with self.assertRaises(FormatError):
            convert_class(bytes(bare), moves=fixture())

    def test_one_without_joints(self):
        """It gets a root, a joint at its muzzle, sequences that stand still, and something to hit."""
        bare = bytearray(HEADER)
        struct.pack_into("<f", bare, 0x24, 0.5)
        new = convert_class(with_joints(bytes(bare), [[0.25, 0, 1]], {0: 10, 2: 4}, (1.0, 2.0)))
        self.assertEqual((new[8], new[0xC]), (2, 3))
        skeleton, common = struct.unpack_from("<2i", new, 0x14)
        joints, _ = bind_pose(new, 2, skeleton, common, True)
        self.assertEqual([joint.parent for joint in joints], [None, 0])
        self.assertTrue(close(struct.unpack_from("<3f", new, common + 16), (512, 0, 2048)))
        at, = struct.unpack_from("<i", new, 0x10)
        self.assertEqual(struct.unpack_from("<f", new, at + 20), (4096,))
        with self.assertRaises(FormatError):
            with_joints(bytes(bare), [[100, 0, 0]], {0: 1}, (1.0, 2.0))

    def test_a_body_in_place_of_a_collision(self):
        """A thing that no weapon aims at is hit as a cylinder, and is aimed at as an enemy is."""
        bare = bytearray(HEADER)
        struct.pack_into("<f", bare, 0x24, 0.5)
        new = with_body(bytes(bare), (1.0, 2.0))
        at, = struct.unpack_from("<i", new, 0x10)
        self.assertEqual(struct.unpack_from("<f", new, at + 20), (4096,))
        self.assertEqual(struct.unpack_from("<f", new, at + 44), (2048,))
        self.assertEqual(new[0x46], 5)

    def test_one_sequence_under_two_uses(self):
        """The second has traits of its own and the same keys."""
        new = convert_class(fixture(), {0: Traits(), 2: Traits(action=3, plays=0)})
        self.assertEqual(new[0xC], 3)
        first, _, third = struct.unpack_from("<3i", new, 0x48)
        self.assertEqual(new[first + 0x10], new[third + 0x10])
        with self.assertRaises(FormatError):
            convert_class(fixture(), {2: Traits(action=3, plays=5)})

    def test_a_sequence_played_backwards(self):
        """Each key lasts as long as the way to the next did, and the last goes on to the first as before."""
        keys = [Key(ticks, [(k, 0, 0, 1)], {}, {}) for k, ticks in enumerate((1, 2, 3, 4))]
        backwards(keys)
        self.assertEqual([key.turns[0][0] for key in keys], [3, 2, 1, 0])
        self.assertEqual([key.ticks for key in keys], [3, 2, 1, 4])

    def test_a_spin(self):
        """A figure that rolls ahead about a point above the ground, and a joint that turns in its place."""
        old = bytearray(fixture())
        struct.pack_into("<f", old, 0x24, 0.5)
        new = convert_class(bytes(old), {0: Traits(spins=Spin(0, "y", 1, 0.5)), 1: Traits(spins=Spin(1, "z", -2))})
        skeleton, common = struct.unpack_from("<2i", new, 0x14)
        rest = bind_pose(new, 2, skeleton, common, True)[1]
        rolls, turns = (packed_keys(new, at, 2, rest, [False, False])[1] for _, _, at in class_sequences(new))
        # A quarter round, from half a unit above what it rolls about to as far ahead of it.
        self.assertEqual((len(rolls), len(turns)), (5, 7))
        self.assertTrue(close(rolls[1][(0, "translation")], (0.5, 0.0, 1.0)))
        self.assertTrue(close(turn(rolls[1][(0, "rotation")], (1.0, 0.0, 0.0)), (0.0, 0.0, -1.0)))
        # It is a quarter about z as it is stored; a third of two turns back from there.
        angle = math.radians(90 - 120)
        self.assertTrue(close(turn(turns[1][(1, "rotation")], (1.0, 0.0, 0.0)), (math.cos(angle), math.sin(angle), 0.0)))
        self.assertEqual(rolls[0], rolls[4])

    def test_a_front_elsewhere(self):
        """One that faces y is turned a quarter back: what was at y is at x."""
        old, new = fixture(), convert_class(fixture(), faces=90.0)
        skeleton, common = struct.unpack_from("<2i", new, 0x14)
        rest = bind_pose(new, 2, skeleton, common, True)[1]
        for (_, _, before), (_, _, after) in zip(class_sequences(old), class_sequences(new), strict=True):
            values, turned = keys(old, before, 2, rest)[1], packed_keys(new, after, 2, rest, [False, False])[1]
            for a, b in zip(values, turned):
                x, y, z = a[(0, "translation")]
                self.assertTrue(close(b[(0, "translation")], (y, -x, z), 2e-3))
                for axis in ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)):
                    x, y, z = turn(a[(0, "rotation")], axis)
                    self.assertTrue(close(turn(b[(0, "rotation")], axis), (y, -x, z), 2e-3))
                self.assertTrue(close(a[(1, "rotation")], b[(1, "rotation")]))

    def test_no_model(self):
        new = convert_class(fixture())
        self.assertEqual(new[:8], bytes(8))

    def test_joints_without_skeleton(self):
        data = bytearray(fixture())
        struct.pack_into("<2i", data, 0x14, 0, 0)
        with self.assertRaises(FormatError):
            convert_class(bytes(data))


class NumberTests(unittest.TestCase):
    def test_runs_are_free(self):
        every = [n for game in GAMES for n in numbers(game)]
        self.assertEqual(len(every), len(set(every)))
        self.assertTrue(all(0 < n < 0x2800 for n in every))
        # The classes of Deadlocked that its sandbox lists.
        known = set()
        for path in (ROOT / "mods/deadlocked-sandbox/src").glob("*.inc"):
            known |= {int(n) for n in re.findall(r"^\s*\{(\d+),", path.read_text(encoding="utf-8"), re.M)}
        self.assertTrue(known)
        self.assertFalse(known & set(every))

    def test_same_number_on_every_disc(self):
        listed = class_names("rac3")
        few, all_of_them = given_numbers("rac3", listed, [500, 5821]), given_numbers("rac3", listed, [*listed, 9999])
        self.assertEqual((few[500], few[5821]), (all_of_them[500], all_of_them[5821]))
        self.assertNotIn(all_of_them[9999], few.values())
        self.assertLessEqual(len(listed), len(numbers("rac3")))
        self.assertTrue(all(first <= last for first, last in FREE))


class CreatureTests(unittest.TestCase):
    def test_definitions(self):
        for game in GAMES:
            for oclass, creature in creatures(game).items():
                with self.subTest(game=game, oclass=oclass):
                    made = traits(creature)
                    self.assertTrue(any(t.gait == 0 and not t.action and not t.reaction for t in made.values()))
                    self.assertTrue(any(t.reaction == 5 for t in made.values()))
                    actions = {t.action for t in made.values()}
                    self.assertLessEqual(len(creature["attacks"]), 12)
                    for attack in creature["attacks"]:
                        self.assertLessEqual(len(attack.get("at_health", ())), 4)
                        for which in ("before", "action", "then", "taunt"):
                            self.assertIn(attack.get(which, 0), actions | {0})
                        self.assertTrue("above" in attack or attack["action"])
                        self.assertTrue("holds" in creature or not attack.get("held"))
                        if attack["kind"] == "melee":
                            self.assertLessEqual(attack["from"], attack["to"])
                        else:
                            self.assertEqual(attack["kind"], "shot")
                            self.assertLessEqual(len(attack["shots"]), 16)
                            self.assertEqual(attack["shots"], sorted(attack["shots"]))
                            self.assertIn(attack.get("missile", "deadlocked"), {"deadlocked", *missiles(game)})
                    # At its full speed its walk plays about as it is stored, or up to half as fast again, as in its own game.
                    walks = [t.speed for t in made.values() if t.gait == 1]
                    if walks:
                        full = creature["move"]["speed"] / (sum(creature["scale"]) / 2)
                        self.assertTrue(0.8 < full / max(walks) < 1.6, full / max(walks))
                    # It goes near enough for one of its attacks.
                    reach = max((attack["reach"] for attack in creature["attacks"]), default=0)
                    self.assertTrue(not reach or creature["move"].get("keeps", 0) < reach)

    def test_an_action_at_its_own_rate(self):
        """It lasts longer by as much, and its attack's frames are as far into it as before."""
        stored, slow = convert_class(fixture()), convert_class(fixture(), {0: Traits(action=3, rate=0.5)})

        def lasts(data):
            at, = struct.unpack_from("<i", data, 0x48)
            return sum(struct.unpack_from("<H", data, at + 0x20 + 4 * k)[0] for k in range(data[at + 0x10]))

        self.assertEqual(lasts(slow), 2 * lasts(stored))
        creature = {"class": 1, "sequences": {"0": {"for": "act", "action": 3, "rate": 0.5}},
                    "attacks": [{"action": 3, "from": 4, "to": 6, "rest": [5, 9]}, {"action": 2, "shots": [1]}]}
        self.assertEqual(traits(creature)[0].rate, 0.5)
        self.assertEqual(mind_of(creature, {})["attacks"],
                         [{"action": 3, "from": 8, "to": 12, "rest": [5, 9]}, {"action": 2, "shots": [1]}])

    def test_what_it_holds_has_a_number(self):
        creature = {"class": 1, "variants": [{"class": 2}], "health": 5, "sequences": {}, "holds": {"class": 7, "joint": 3}}
        self.assertEqual(mind_of(creature, {7: 5001}), {"health": 5, "holds": {"number": 5001, "joint": 3}})
        creature["holds"]["also"] = [{"class": 7, "joint": 4, "scale": 0.75, "spins": [400, 1250]}]
        self.assertEqual(mind_of(creature, {7: 5001})["holds"]["also"],
                         [{"number": 5001, "joint": 4, "scale": 0.75, "spins": [400, 1250]}])
        with self.assertRaises(FormatError):
            mind_of(creature, {})

    def test_joints_it_does_not_have(self):
        creature = {"class": 1, "holds": {"class": 7, "joint": -1, "also": [{"class": 8, "joint": 4, "above": True}]},
                    "attacks": [{"joint": 2, "other": 1, "held": [False, 1]}, {"joint": 4, "held": True}],
                    "blades": [{"from": 0, "to": 2}]}
        joints_there(creature, 3, {7: 5, 8: 2})
        for own, has in ((2, {7: 5, 8: 2}), (3, {7: 4, 8: 2}), (3, {7: 5, 8: 1})):
            with self.subTest(own=own, has=has), self.assertRaises(FormatError):
                joints_there(creature, own, has)

    def test_variant(self):
        creature = {"class": 1, "health": 5, "scale": [1, 1], "attacks": [{"action": 3, "damage": 2}], "sequences": {}}
        made = variant_of(creature, {"class": 2, "health": 9, "damages": [3]})
        self.assertEqual(mind_of(made, {}), {"health": 9, "scale": [1, 1], "attacks": [{"action": 3, "damage": 3}]})
        self.assertEqual((made["class"], made["moves"], creature["attacks"][0]["damage"]), (2, 1, 2))
        with self.assertRaises(FormatError):
            variant_of(creature, {"class": 2, "damages": [3, 3]})

    def test_what_it_lets_out_has_numbers(self):
        creature = {"class": 5, "sequences": {}, "attacks": [{"kind": "shot", "action": 3, "brings": {"classes": [7, 8]}}]}
        mind = mind_of(creature, {5: 0, 7: 1, 8: 2})
        self.assertEqual(mind["attacks"][0]["brings"], {"classes": [1, 2]})
        with self.assertRaises(FormatError):
            mind_of(creature, {5: 0, 7: 1})

    def test_what_it_fires_has_a_number(self):
        creature = {"class": 1, "sequences": {}, "attacks": [{"action": 3, "shots": [1], "missile": 7}]}
        self.assertEqual(mind_of(creature, {7: 5001})["attacks"][0]["missile"], 5001)
        self.assertEqual(creature["attacks"][0]["missile"], 7)
        with self.assertRaises(FormatError):
            mind_of(creature, {})
        creature["attacks"][0]["missile"] = "deadlocked"
        self.assertEqual(mind_of(creature, {})["attacks"][0]["missile"], 0x1B1E)

    def test_missiles(self):
        """Each goes one way, and lives long enough to get somewhere."""
        for game in GAMES:
            for oclass, missile in missiles(game).items():
                with self.subTest(game=game, oclass=oclass):
                    self.assertLessEqual(len({"homes", "gravity", "drops"} & set(missile)), 1)
                    self.assertGreater(missile["life"], 0)
                    self.assertIn(missile.get("trail", "smoke"), ("smoke", "flame", "glow"))

    def test_bolts(self):
        """Each is made of what the port knows, and each that is named is there."""
        for game in GAMES:
            looks = bolts(game)
            for name, bolt in looks.items():
                with self.subTest(game=game, bolt=name):
                    self.assertLessEqual(len(bolt["layers"]), 12)
                    for which in PUFFS:
                        self.assertLessEqual(len(bolt.get(which, ())), 12)
                    for layer in bolt["layers"]:
                        self.assertEqual(layer["shape"] == "plane", "corners" in layer)
                        self.assertTrue(layer["shape"] != "arc" or "path" in bolt)
                    if "flash" in bolt:
                        self.assertNotIn("flash", list(looks.values())[bolt["flash"]["bolt"]])
            for creature in creatures(game).values():
                attacks = [dict(a) | ({"zap": dict(a["zap"])} if "zap" in a else {}) for a in creature["attacks"]]
                mind = {"attacks": attacks,
                        "blades": [dict(b) for b in creature.get("blades", ())], "tints": creature.get("tints", {})}
                tinted(mind, creature["class"], own := dict(looks))
                bolts_by_place(mind, list(own))

    def test_what_a_bolt_says(self):
        known = {"63": (63, "same"), "6/104": (62, "turned"), "6F.0": ("5A.0", "same")}
        bolt = {"layers": [{"shape": "strip", "picture": 63}, {"shape": "plane", "picture": "6/104"}],
                "leaves": [{"picture": "5C.1"}], "charge": [{"picture": "6F.0", "ray": 2}], "flash": {"bolt": "b"},
                "explosion": {"scale": 0.5, "counts": [5, 0, 5], "flames": [["301010", "10107f"]] * 2, "sparks": ["ff7f40"] * 4,
                              "dome": "0000ff28"}}
        made = bolt_of(bolt, ["a", "b"], known)
        self.assertEqual([(k["picture"], k.get("turned")) for k in made["layers"]], [(63, None), (62, True)])
        self.assertEqual((made["leaves"][0]["picture"], made["flash"]), ([0x5C, 1], {"bolt": 1, "size": 1}))
        self.assertEqual(made["charge"][0]["picture"], [0x5A, 0])
        # Its flames, and the two of its three kinds of sparks that there are, one of them a pair.
        self.assertEqual([p["picture"] for p in made["impact"]],
                         [[0x5C, 0], [0x5C, 0], [0x5C, 5], [0x5C, 6], [0x61, 1], [0x35, 0], [0x61, 3]])
        self.assertEqual(made["impact"][0]["colour"], ["30101064", "10107f64"])
        self.assertEqual(made["dome"], {"size": 1.75, "colour": "0000ff28"})
        for wrong in ({"layers": [{"shape": "strip", "picture": 64}]}, {"layers": [{"shape": "strip", "picture": 63, "widht": 1}]},
                      {"layers": [], "leafs": []}, {"layers": [{"shape": "cube", "picture": 63}]}):
            with self.assertRaises(FormatError):
                bolt_of(wrong, [], known)

    def test_a_bolt_by_its_place(self):
        creature = {"class": 1, "sequences": {}, "attacks": [{"action": 3, "bolt": "b"}, {"action": 3, "zap": {"bolt": "a"}}],
                    "blades": [{"bolt": "b", "from": 0, "to": 1}]}
        mind = mind_of(creature, {}, None, {"a": {}, "b": {}})
        self.assertEqual((mind["attacks"][0]["bolt"], mind["attacks"][1]["zap"]["bolt"], mind["blades"][0]["bolt"]), (1, 0, 1))
        self.assertEqual((creature["attacks"][1]["zap"], creature["blades"][0]["bolt"]), ({"bolt": "a"}, "b"))
        with self.assertRaises(FormatError):
            mind_of(creature, {}, None, {"a": {}})

    def test_a_bolt_in_its_own_colours(self):
        """Two tints are two bolts, one after the other; another creature with the same bolt keeps its own."""
        bolt = {"layers": [{"picture": 5, "colour": ["ff20205f", "20ff205f"], "colour_behind": "ff202000"}],
                "leaves": [{"picture": [53, 0], "colour": "8020207f"}]}
        looks = {"a": bolt, "b": {"layers": []}}
        creature = {"class": 7, "sequences": {}, "attacks": [{"action": 3, "bolt": "a"}, {"action": 3, "bolt": "b"}]}
        mind = mind_of(creature | {"tints": [{}, {"ff2020": "2020ff", "8020207f": "20208040"}]}, {}, None, looks)
        self.assertEqual((mind["tints"], [a["bolt"] for a in mind["attacks"]], len(looks)), (2, [2, 4], 6))
        first, second = list(looks.values())[2:4]
        self.assertEqual(first, bolt)
        self.assertEqual(second["layers"][0],
                         {"picture": 5, "colour": ["2020ff5f", "20ff205f"], "colour_behind": "2020ff00"})
        self.assertEqual(second["leaves"][0]["colour"], "20208040")
        self.assertEqual(mind_of(creature, {}, None, looks)["attacks"][0]["bolt"], 0)
        with self.assertRaises(FormatError):
            mind_of(creature | {"tints": {"ff2021": "2020ff"}}, {}, None, looks)

    def test_pictures(self):
        known = pictures("rac3")
        self.assertEqual((known["19"], known["29"][0], known["8"][0]), ((19, "same"), 29, 17))
        self.assertEqual(known["6/105"], (62, "turned"))
        particles = {named for named in known if "." in named}
        self.assertEqual(known["6F.0"], ("5A.0", "same"))
        self.assertTrue(all(how in ("same", "near", "turned") for _, how in known.values()))
        self.assertTrue(all(0 <= number < 256 for named, (number, _) in known.items() if named not in particles))

    def test_an_upper_half_plays_along(self):
        creature = {"class": 4, "holds": {"class": 7, "joint": 0, "plays": {"1": 4}}, "sequences": {}}
        holds = mind_of(creature, {7: 5001}, {4: 7, 7: 5})["holds"]
        self.assertEqual(holds["plays"], [0, 4, 2, 3, 4, -1, -1])
        with self.assertRaises(FormatError):
            mind_of(creature, {7: 5001}, {4: 7, 7: 3})
        # An attack it makes by itself is a sequence of its own, and no action.
        creature = creature | {"attacks": [{"kind": "shot", "above": {"plays": 4}, "repeats": 2, "shots": [1]}]}
        self.assertEqual(traits(creature), {})
        self.assertEqual(mind_of(creature, {7: 5001}, {4: 7, 7: 5})["attacks"], creature["attacks"])
        creature["attacks"][0]["above"]["then"] = 5
        with self.assertRaises(FormatError):
            mind_of(creature, {7: 5001}, {4: 7, 7: 5})


if __name__ == "__main__":
    unittest.main()
