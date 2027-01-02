#!/usr/bin/env python3
"""Makes the mount of another game for Deadlocked's sandbox from your own disc of it.

  mount.py ISO OUT [--levels DIR]

OUT is the mounts' folder in Deadlocked's data folder (mounts/); the game's own folder in it
(mounts/rac3) is replaced. It holds:

    mount.json    which disc it is of, its classes, and how its creatures behave
    classes.bin   the classes' data in Deadlocked's layout (mount_class.py), one after another
    maps.bin      the ground, the sky, the cuboids, the paths and the plan of each of its maps (mount_map.py)

The models are not in it: they are the game's levels extracted for the port (extract.py port), which
the port finds beside the game's own data, or in DIR. docs/port/DMOD.md says how it is used.

Each class has a number of Deadlocked's to go by, one that no class of Deadlocked's discs has: the
number is the same every time, so that a saved scene finds it again. Never commit or share the
output: see LEGAL.md.
"""

import argparse
import json
from pathlib import Path
import shutil
import struct
import sys
import tempfile

sys.path.insert(1, str(next(p for p in Path(__file__).resolve().parents if (p / "tools/openrac_common").is_dir()) / "tools"))
from openrac_common import background  # noqa: E402

import errors  # noqa: E402
from disc import Disc  # noqa: E402
from formats import FormatError, check  # noqa: E402
from level import load_level, load_wad_level  # noqa: E402
from mount_class import HEADER, Spin, Throw, Traits, convert_class, with_body, with_joints  # noqa: E402
from mount_map import map_of, maps  # noqa: E402
from mount_siege import siege_of, with_numbers  # noqa: E402
import wads  # noqa: E402

FORMAT = 1
HERE = Path(__file__).resolve().parent
# The games that can be mounted, in the order of their numbers.
GAMES = ("rac1", "rac2", "rac3")
TITLES = {"rac1": "Ratchet & Clank", "rac2": "Going Commando", "rac3": "Up Your Arsenal"}
# The longest runs of numbers that no class of Deadlocked's 47 levels has, on either disc, and that
# its tables have room for (below 0x2800). Each game has a third of them.
FREE = ((1008, 1321), (1323, 2459), (2461, 2783), (3951, 4201), (4627, 4999), (5026, 5540), (7783, 8075), (8555, 9206))


def numbers(game: str) -> list[int]:
    """Deadlocked's numbers that GAME's classes go by."""
    free = [n for first, last in FREE for n in range(first, last + 1)]
    share = len(free) // len(GAMES)
    at = GAMES.index(game) * share
    return free[at:at + share]


def class_names(game: str) -> dict[int, tuple[str, str]]:
    """Class number -> its kind and its name, in the order of the list."""
    path = HERE / "mounts" / f"{game}.tsv"
    if not path.is_file():
        return {}
    rows = (line.split("\t") for line in path.read_text(encoding="utf-8").splitlines() if line and line[0] != "#")
    return {int(number): (kind.strip("-"), "" if name == "-" else name) for number, kind, name in rows}


def given_numbers(game: str, listed, found) -> dict[int, int]:
    """Class number -> the number it goes by: a class's place in the list, and those the list
    lacks after it. So every disc of a game gives a class the same number."""
    order = list(listed) + sorted(set(found) - set(listed))
    return dict(zip(order, numbers(game)))


def creatures(game: str) -> dict[int, dict]:
    """Class number -> how it behaves (mounts/GAME/CLASS.json), its variants after it."""
    found = {}
    for path in sorted((HERE / "mounts" / game).glob("*.json")):
        creature = json.loads(path.read_text(encoding="utf-8"))
        for each in (creature, *(variant_of(creature, own) for own in creature.get("variants", ()))):
            if each["class"] in found:
                raise FormatError(f"{path.name}: class {each['class']} has a definition already")
            found[each["class"]] = each
    return found


def variant_of(creature: dict, own: dict) -> dict:
    """CREATURE in another skin: what OWN says is its own, with the damage of each attack in its `damages`. Its
    sequences are those of CREATURE's class."""
    made = creature | {k: v for k, v in own.items() if k != "damages"} | {"moves": creature["class"]}
    if "damages" in own:
        if len(own["damages"]) != len(creature["attacks"]):
            raise FormatError(f"{own['class']} has not as many damages as attacks")
        made["attacks"] = [attack | {"damage": hurts} for attack, hurts in zip(creature["attacks"], own["damages"])]
    return made


def missiles(game: str) -> dict[int, dict]:
    """Class number -> how it flies, for what creatures fire (mounts/GAME/missiles/CLASS.json)."""
    paths = sorted((HERE / "mounts" / game / "missiles").glob("*.json"))
    found = [json.loads(path.read_text(encoding="utf-8")) for path in paths]
    return {missile["class"]: missile for missile in found}


# What a bolt may say, and each of its layers and puffs: a word written wrong is told, and not left out in silence.
BOLT = {"speeds", "tail", "life", "ends", "size", "stays", "least", "through", "level", "across", "grows", "narrows",
        "shrinks_near", "fades", "swells", "charges", "path", "layers", "leaves", "charge", "muzzle", "impact", "touch",
        "flash", "explosion"}
LAYER = {"shape", "picture", "blend", "from", "to", "at", "width", "size", "flickers", "as_one", "shines", "colour",
         "colour_behind", "scroll", "repeats", "turns", "toward", "times", "corners", "strays", "copies", "tapers",
         "overlaps", "branches", "places", "edges", "swings", "between", "per"}
PUFF = {"picture", "among", "blend", "count", "rate", "on", "at", "along", "ring", "ring_turns", "strays", "colour",
        "colour_end", "life", "quick", "size", "size_end", "spin", "speed", "within", "up", "ahead", "gravity", "near",
        "bursts", "gathers", "after", "ray", "ray_behind"}
SHAPES = ("strip", "ball", "plane", "arc", "trail")
PUFFS = ("leaves", "charge", "muzzle", "impact", "touch")


def pictures(game: str) -> dict[str, tuple[int | str, str]]:
    """Effect picture of GAME, as a definition names it -> Deadlocked's number for it, and how near that is; a
    particle's, LIST.PLACE, -> its list and place there (mounts/GAME/pictures.tsv)."""
    path = HERE / "mounts" / game / "pictures.tsv"
    found = {}
    for line in path.read_text(encoding="utf-8").splitlines() if path.is_file() else ():
        if line and line[0] != "#":
            named, number, how, _ = line.split("\t")
            if "." in named:
                found[named] = (number, how)
                continue
            level, at, last = named.rpartition("/")
            first, _, end = last.partition("-")
            for k in range(int(end or first) - int(first) + 1):
                found[f"{level}{at}{int(first) + k}"] = (int(number) + k, how)
    return found


def explosion(says: dict) -> list[dict]:
    """The particles of the explosion that nearly every shot of Up Your Arsenal ends in (explosion_spawn)."""
    scale, (pairs, comets, rocks) = says["scale"], says["counts"]
    flame, other = says["flames"]
    sparks = says["sparks"]

    def tinted(colour, alpha):
        return [one + alpha for one in colour] if isinstance(colour, list) else colour + alpha

    def burst(picture, count, colour, alpha):
        return {"picture": picture, "count": count, "colour": tinted(colour, alpha), "life": 0.5,
                "size": 3 * scale, "size_end": 4.5 * scale}

    def thrown(picture, count, colour, alpha, least, most, end):
        made = {"picture": picture, "count": count, "colour": tinted(colour, alpha), "colour_end": tinted(colour, alpha),
                "life": [0.5, 0.84], "size": [least * scale, most * scale], "size_end": end * scale, "strays": 0.1 * scale,
                "speed": [9 * scale, 12 * scale], "within": 80, "up": [0, 12 * scale], "gravity": 14.6}
        return made | ({"near": says["near"]} if "near" in says else {})

    made = [burst("5C.0", 1, flame, "64"), burst("5C.0", 1, other, "64"),
            burst("5C.5", 2, flame, "7f"), burst("5C.6", 2, flame, "7f"),
            thrown("61.1", pairs, sparks[0], "7f", 0.6, 1, 0.01), thrown("35.0", pairs, sparks[1], "30", 3.6, 6, 0.02),
            thrown("61.5", comets, sparks[2], "7f", 0.75, 1.5, 0.01), thrown("61.3", rocks, sparks[3], "7f", 0.6, 1, 0.01)]
    return [puff for puff in made if puff["count"]]


def bolt_of(bolt: dict, names: list[str], known: dict[str, tuple[int, str]]) -> dict:
    """What the port reads of a bolt: its pictures by Deadlocked's numbers, its explosion as particles, and the
    bolt that is its flash by its place in NAMES."""
    def words(says, allowed):
        if set(says) - allowed:
            raise FormatError(f"a bolt says {sorted(set(says) - allowed)}, which is nothing")

    words(bolt, BOLT)
    made = {k: v for k, v in bolt.items() if k != "explosion"}
    made["layers"] = []
    for layer in bolt["layers"]:
        words(layer, LAYER)
        number, how = known.get(str(layer["picture"]), (None, None))
        if number is None:
            raise FormatError(f"picture {layer['picture']} is not in pictures.tsv")
        check(layer["shape"] in SHAPES, f"a layer is a {layer['shape']}, which is nothing")
        made["layers"].append(layer | {"picture": number} | ({"turned": True} if how == "turned" else {}))
    if "explosion" in bolt:
        made["impact"] = explosion(bolt["explosion"]) + bolt.get("impact", [])
        if "dome" in bolt["explosion"]:
            made["dome"] = {"size": 3.5 * bolt["explosion"]["scale"], "colour": bolt["explosion"]["dome"]}
    for which in PUFFS:
        puffs = []
        for puff in made.get(which, ()):
            words(puff, PUFF)
            # A particle's picture is LIST.PLACE: both games have most of them at the same.
            row, _, place = known.get(puff["picture"], (puff["picture"],))[0].partition(".")
            puffs.append(puff | {"picture": [int(row, 16), int(place)]})
        if puffs:
            made[which] = puffs
    if "flash" in bolt:
        made["flash"] = {"bolt": names.index(bolt["flash"]["bolt"]), "size": bolt["flash"].get("size", 1)}
    return made


def bolts(game: str) -> dict[str, dict]:
    """Name -> how what a creature fires is drawn and flies (mounts/GAME/bolts/NAME.json), in order."""
    found = {path.stem: json.loads(path.read_text(encoding="utf-8"))
             for path in sorted((HERE / "mounts" / game / "bolts").glob("*.json"))}
    known = pictures(game)
    return {name: bolt_of(bolt, list(found), known) for name, bolt in found.items()}


def recoloured(bolt: dict, tint: dict[str, str], met: set[str]) -> dict:
    """BOLT with the colours TINT has for its own: for one with its alpha (rrggbbaa), or for one whatever its alpha
    is (rrggbb). Puts those of TINT it has in MET."""
    def other(colour):
        for known, rest in ((colour, ""), (colour[:6], colour[6:])):
            if known in tint:
                met.add(known)
                return tint[known] + rest
        return colour

    def walk(says, tells=False):
        if isinstance(says, dict):
            return {k: walk(v, k.startswith("colour")) for k, v in says.items()}
        if isinstance(says, list):
            return [walk(v, tells) for v in says]
        return other(says) if tells and isinstance(says, str) else says

    return walk(bolt)


def naming_bolts(mind: dict) -> list[dict]:
    """What may name a bolt: a creature's attacks, their sparks, and its blades."""
    attacks = mind.get("attacks", ())
    sparks = [attack["zap"] for attack in attacks if "zap" in attack]
    return [says for says in (*attacks, *sparks, *mind.get("blades", ())) if "bolt" in says]


def tinted(mind: dict, whose: int, looks: dict[str, dict]) -> None:
    """Gives the creature of class WHOSE its bolts in its own `tints`. Each is put in LOOKS once for every tint, one
    after the other: the port takes one of them for each creature."""
    tints = mind["tints"] if isinstance(mind["tints"], list) else [mind["tints"]]
    met = set()
    for says in naming_bolts(mind):
        name = says["bolt"]
        if name not in looks:
            raise FormatError(f"there is no bolt {name!r}")
        for k, tint in enumerate(tints):
            looks[f"{name}/{whose}/{k}"] = recoloured(looks[name], tint, met)
        says["bolt"] = f"{name}/{whose}/0"
    if unknown := {colour for tint in tints for colour in tint} - met:
        raise FormatError(f"its bolts have no colour {sorted(unknown)}")
    mind["tints"] = len(tints)


def bolts_by_place(mind: dict, names: list[str]) -> None:
    """Puts the place in NAMES for the name of each bolt a creature's attacks and blades have."""
    for says in naming_bolts(mind):
        if says["bolt"] not in names:
            raise FormatError(f"there is no bolt {says['bolt']!r}")
        says["bolt"] = names.index(says["bolt"])


OWN_MISSILE = 0x1B1E  # What Deadlocked's turrets fire, for a creature whose missile is "deadlocked".


def traits(creature: dict) -> dict[int, Traits]:
    """What each of a creature's sequences is for."""
    result = {}
    repeated = {attack.get("action") for attack in creature.get("attacks", ()) if attack.get("repeats", 1) > 1}
    for number, what in creature["sequences"].items():
        use = what["for"]
        check("rate" not in what or use == "act", "a rate for a sequence that is no act")
        if use == "stand":
            made = Traits()
        elif use == "walk":
            made = Traits(gait=1, flags=0x20, speed=what["speed"])
        elif use == "act":
            # Told of every frame; and, when it repeats, each time it starts over.
            made = Traits(action=what["action"], flags=6 if what["action"] in repeated else 2, rate=what.get("rate", 1.0))
            check(made.rate > 0, "a sequence that is played at no speed")
        elif use == "flinch":
            made = Traits(reaction=what["strength"], hit=Throw(speed=what["speed"], rise=what["rise"], ends=what["ends"]))
        elif use == "die":
            made = Traits(reaction=5, hit=Throw(
                speed=what.get("speed", Throw.speed), rise=what.get("rise", Throw.rise),
                # Without these it ends where it is, and does not wait for the ground.
                highest=what.get("highest", -1), lands=what.get("lands", -1), ends=what["ends"]))
        else:
            raise FormatError(f"a creature's sequence is for {use!r}, which is nothing")
        made.aloft = "flies" in creature
        made.plays = what.get("plays", -1)
        made.backwards = what.get("backwards", False)
        made.spins = Spin(**what["spins"]) if "spins" in what else None
        result[int(number)] = made
    return result


def upper_plays(plays: dict, count: int, held: int) -> list[int]:
    """Which of the HELD sequences of its upper half goes with each of a creature's COUNT: the one of
    the same number where PLAYS names no other, or none."""
    result = [int(plays.get(str(i), i)) for i in range(count)]
    if any(not 0 <= int(number) < held for number in plays.values()):
        raise FormatError("its upper half is to play a sequence it does not have")
    return [number if number < held else -1 for number in result]


def timed(attack: dict, rates: dict[int, float]) -> dict:
    """An attack with its frames where they are once its action is played at its rate of RATES. A definition
    has them as the class's own code does, which counts those of the sequence as it is stored."""
    rate = rates.get(attack.get("action"), 1.0)
    moved = {k: attack[k] / rate for k in ("from", "to", "ends") if k in attack}
    for which, action in (("leap", "action"), ("leap_after", "then"), ("step", "before"), ("step_after", "then"),
                          ("step_in", "action"), ("dash", "action")):
        if which in attack:
            its = rates.get(attack.get(action), 1.0)
            moved[which] = attack[which] | {k: attack[which][k] / its for k in ("from", "to", "highest", "lands")
                                              if k in attack[which]}
    if "shots" in attack:
        moved["shots"] = [frame / rate for frame in attack["shots"]]
    return attack | moved


def thing_held(says: dict, given: dict[int, int]) -> dict:
    """One thing a creature holds, by its number here."""
    return {"number": given[says["class"]], "joint": says["joint"]} | {
        k: says[k] for k in ("parts", "scale", "spins", "above", "turned", "at", "sequence", "trails", "until") if k in says}


def joints_there(creature: dict, own: int, has: dict[int, int]) -> None:
    """Refuses a creature that names a joint its class does not have (OWN: how many it has), or a thing it holds
    does not (HAS, by class): the game would read a matrix from nowhere."""
    def there(number, count, what):
        check(0 <= number < max(count, 1), f"{creature['class']} has no joint {number} for {what}")

    holds = creature.get("holds", {})
    things = [holds, *holds.get("also", ())] if holds else []
    for thing in things:
        if thing["joint"] != -1:
            there(thing["joint"], has[things[0]["class"]] if thing.get("above") else own, "what it holds")
    for attack in creature.get("attacks", ()):
        held = attack.get("held", False)
        for k, which in enumerate(("joint", "other")):
            if which in attack:
                # True is the first thing it holds, a number one of `also`, from 1.
                of = held[k] if isinstance(held, list) else held
                there(attack[which], own if of is False else has[things[int(of) if of is not True else 0]["class"]],
                      "an attack")
    for blade in creature.get("blades", ()):
        for which in ("from", "to"):
            there(blade.get(which, 0), own, "a blade")


def mind_of(creature: dict, given: dict[int, int], sequences: dict[int, int] | None = None,
            looks: dict[str, dict] | None = None) -> dict:
    """What the port reads of a creature: what it holds goes by its number here. SEQUENCES: how many each
    class has. LOOKS: the bolts there are, which get those in colours of its own."""
    mind = {k: v for k, v in creature.items() if k not in ("class", "variants", "moves", "faces", "joints", "sequences")}
    rates = {s["action"]: s["rate"] for s in creature["sequences"].values() if s["for"] == "act" and "rate" in s}
    if "attacks" in mind:
        mind["attacks"] = [timed(attack, rates) for attack in mind["attacks"]]
        for attack in mind["attacks"]:
            if attack.get("missile") == "deadlocked":
                attack["missile"] = OWN_MISSILE
            elif "missile" in attack:
                if attack["missile"] not in given:
                    raise FormatError(f"what it fires, {attack['missile']}, is not on the disc")
                attack["missile"] = given[attack["missile"]]
            if "brings" in attack:
                if not set(attack["brings"]["classes"]) <= set(given):
                    raise FormatError("what it lets out is not on the disc")
                attack["brings"] = attack["brings"] | {"classes": [given[c] for c in attack["brings"]["classes"]]}
    if "holds" in mind:
        held = mind["holds"]
        for thing in (held, *held.get("also", ())):
            if thing["class"] not in given:
                raise FormatError(f"what it holds, {thing['class']}, is not on the disc")
        mind["holds"] = thing_held(held, given)
        if "also" in held:
            mind["holds"]["also"] = [thing_held(thing, given) for thing in held["also"]]
        if "plays" in held:
            mind["holds"]["plays"] = upper_plays(held["plays"], sequences[creature.get("moves", creature["class"])],
                                                sequences[held["class"]])
    if "blades" in mind:
        mind["blades"] = [dict(blade) for blade in mind["blades"]]
    for attack in mind.get("attacks", ()):
        if "zap" in attack:
            attack["zap"] = dict(attack["zap"])
    if "tints" in mind:
        tinted(mind, creature["class"], looks)
    bolts_by_place(mind, list(looks or ()))
    for attack in mind.get("attacks", ()):
        if "above" in attack:
            has = sequences[creature["holds"]["class"]] if "plays" in creature.get("holds", ()) else 0
            if any(not 0 <= number < has for number in attack["above"].values()):
                raise FormatError("its upper half is to attack with a sequence it does not have")
    return mind


def levels(disc: Disc):
    """Each level of the disc with its number, one at a time."""
    later = wads.identify(disc)
    if later is None:
        for entry in disc.survey()["levels"]:
            yield entry["id"], load_level(disc, entry)
        return
    source = wads.WadDisc(disc, later)
    for entry in source.survey()["levels"]:
        if "ranges" in entry:
            yield entry["id"], load_wad_level(source, source.level(entry["id"]))


def collect(disc: Disc, say, chart) -> dict[int, tuple[int, bytes]]:
    """Every moby class with data, by number: the first level that has it, and the data. On these
    discs a class is the same in every level that has it, but for nine of Up Your Arsenal's. CHART
    is given each level."""
    found = {}
    for number, level in levels(disc):
        for entry in level.table(0x18, 32):
            at, oclass = struct.unpack_from("<2i", entry)
            if at and oclass not in found:
                data = bytes(level.block(at))
                if len(data) >= HEADER:
                    found[oclass] = (number, data)
        chart(level)
        say(f"level {number}: {len(found)} classes")
    return found


def build(disc: Disc, game: str, version: str, out: Path, found_levels: str | None, say=lambda text: None) -> dict:
    """Writes the mount of DISC in OUT and returns what mount.json says."""
    names, minds, flying, looks = class_names(game), creatures(game), missiles(game), bolts(game)
    classes, left_out, blob = [], [], bytearray()
    atlas, charted, grounds = maps(HERE / "mounts" / game), [], bytearray()

    def chart(level) -> None:
        if str(level.id) in atlas.get("maps", ()):
            entry, parts = map_of(level, atlas)
            charted.append(entry | {"at": len(grounds), "siege": siege_of(level, atlas)})
            grounds.extend(b"".join(parts))

    found = collect(disc, say, chart)
    given = given_numbers(game, names, found)
    for entry in charted:
        with_numbers(entry["siege"], given)
    sequences = {oclass: data[0xC] for oclass, (_, data) in found.items()}
    for oclass, (level, data) in sorted(found.items()):
        number, mind, missile = given.get(oclass), minds.get(oclass), flying.get(oclass)
        if number is None:
            left_out.append({"class": oclass, "why": "no number is left for it"})
            continue
        try:
            moves = found[mind["moves"]][1] if mind and "moves" in mind else None
            uses = traits(mind) if mind else None
            # Its body is as big as it is in the world.
            body = tuple(mind["body"][k] * 2 / sum(mind["scale"]) for k in ("radius", "height")) if mind else None
            if mind and not data[8]:
                lengths = {int(k): use.get("frames", 1) for k, use in mind["sequences"].items()}
                data = with_joints(data, mind.get("joints", []), lengths, body)
            elif mind and any("frames" in use for use in mind["sequences"].values()):
                data = with_body(data, body)
                for k, use in mind["sequences"].items():
                    uses[int(k)].frames = use.get("frames", 0)
            made = convert_class(data, uses, (mind or missile or {}).get("faces", 0.0), moves)
        except (FormatError, struct.error) as why:
            left_out.append({"class": oclass, "why": str(why)})
            continue
        kind, name = names.get(oclass, ("", ""))
        entry = {"class": oclass, "number": number, "level": level, "at": len(blob), "size": len(made),
                 "kind": kind, "name": name, "joints": data[8], "sequences": made[0xC]}
        if mind:
            joints_there(mind, data[8], {number: of[8] for number, (_, of) in found.items()})
            entry["mind"] = mind_of(mind, given, sequences, looks)
        if missile:
            entry["missile"] = {k: v for k, v in missile.items() if k not in ("class", "faces")}
        classes.append(entry)
        blob += made
        blob += bytes(-len(blob) % 16)
    result = {"format": FORMAT, "game": game, "version": version, "title": TITLES[game]}
    if found_levels:
        result["levels"] = found_levels
    result |= {"classes": classes, "left_out": left_out, "bolts": list(looks.values())}
    result |= {"maps": charted, "keeps": atlas.get("keeps", [])}
    (out / "classes.bin").write_bytes(blob)
    (out / "maps.bin").write_bytes(grounds)
    (out / "mount.json").write_text(json.dumps(result, separators=(",", ":")), encoding="utf-8")
    return result


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("iso", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--levels", type=Path, help="the folder of the game's levels extracted for the port")
    args = parser.parse_args()
    background.lower_priority()
    try:
        with Disc(args.iso) as disc:
            later = wads.identify(disc)
            game, version = (later.game, later.key) if later is not None else ("rac1", disc.version.key)
            if game not in GAMES:
                raise FormatError("only the three games before Deadlocked are mounted")
            args.out.mkdir(parents=True, exist_ok=True)
            work = Path(tempfile.mkdtemp(prefix=f".{game}-", dir=args.out))
            try:
                made = build(disc, game, version, work, args.levels.resolve().as_posix() if args.levels else None,
                             lambda text: print(text, flush=True))
                dest = args.out / game
                shutil.rmtree(dest, ignore_errors=True)
                work.rename(dest)
            finally:
                shutil.rmtree(work, ignore_errors=True)
            print(f"{dest}: {len(made['classes'])} classes, {len(made['left_out'])} left out")
    except (OSError, FormatError, struct.error) as exc:
        errors.say(exc)
        parser.exit(1, f"mount: {exc}\n")


if __name__ == "__main__":
    main()
