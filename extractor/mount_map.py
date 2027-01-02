"""The maps of a mounted game (docs/port/DMOD.md, Maps): the ground, the light and the places of each, as
Deadlocked reads them. What is seen of a map is not here: that is its level as it is extracted for the port.

mounts/GAME/maps/maps.json says which levels are maps, which level of Deadlocked's each is loaded in, and what differs
between the two games. A map needs a file of its own, mounts/GAME/maps/LEVEL.json, only for what is particular to it."""

import json
import math
from pathlib import Path
import struct

import collision
import map_plan
from formats import FormatError, check, unpack
from games import FORMATS, LEVEL_NAMES

# The settings both games begin their gameplay file with: the background's and the fog's colours, the fog's four
# numbers and the height a fall ends at. What follows is another in each.
SETTINGS = 0x2C
LOWEST = 0x28   # the height among them
LIGHT = 0x40  # two colours and two ways
LIGHTS = 12   # as many as a level of Deadlocked's has
CUBOID = 0x80
MARGIN = 40.0  # how much a plan shows around the places of a match


def maps(folder: Path) -> dict:
    """What FOLDER, mounts/GAME, says of its game's maps: the levels' own files are with their maps. Empty for none."""
    path = folder / "maps" / "maps.json"
    if not path.is_file():
        return {}
    says = json.loads(path.read_text(encoding="utf-8"))
    for level, own in says["maps"].items():
        file = folder / "maps" / f"{level}.json"
        if file.is_file():
            own |= json.loads(file.read_text(encoding="utf-8"))
    return says


def ground(block: bytes, surfaces: dict[int, int]) -> bytes:
    """Collision BLOCK with each surface of SURFACES as the one Deadlocked has for it."""
    model = collision.parse(block)
    for leaf in model.cells.values():
        leaf.faces = [(corners, kind & ~0x1F | surfaces.get(kind & 0x1F, kind & 0x1F)) for corners, kind in leaf.faces]
    return collision.write(model)


def lights(gameplay: bytes, word: int) -> bytes:
    """The sets of light a moby or a piece of ground is lit by, LIGHTS of them: past the last one the first again,
    as what stays of Deadlocked's level goes by its own numbers."""
    at, = unpack("<I", gameplay, word)
    count, = unpack("<I", gameplay, at)
    check(count > 0, "a map without lights")
    found = gameplay[at + 16:at + 16 + min(count, LIGHTS) * LIGHT]
    return found + found[:LIGHT] * (LIGHTS - len(found) // LIGHT)


def places(gameplay: bytes, word: int) -> list[tuple[float, float, float, float]]:
    """Where each of the level's cuboids is, and which way it faces."""
    at, = unpack("<I", gameplay, word)
    count, = unpack("<I", gameplay, at)
    found = []
    for k in range(count):
        m = unpack("<16f", gameplay, at + 16 + k * CUBOID)
        found.append((m[12], m[13], m[14], math.atan2(m[1], m[0])))
    return found


def mobys(level) -> list[dict]:
    """The level's placed mobys, by the names games.py has for what a record says."""
    fmt = FORMATS[level.game]
    record = struct.Struct(fmt.moby.layout)
    at, = unpack("<I", level.gameplay, fmt.mobys)
    count, = unpack("<I", level.gameplay, at)
    return [dict(zip(fmt.moby.fields, record.unpack_from(level.gameplay, at + 16 + k * fmt.moby.size)))
            for k in range(count)]


def words(level, says: dict, moby: dict) -> tuple[int, ...]:
    """What MOBY was given by who placed it, as whole numbers."""
    table, = unpack("<I", level.gameplay, says["setup"]["table"])
    data, = unpack("<I", level.gameplay, says["setup"]["data"])
    offset, size = unpack("<2I", level.gameplay, table + 8 * moby["pvar_index"])
    return unpack(f"<{size // 4}i", level.gameplay, data + offset)


def setup(level, says: dict) -> tuple[dict, tuple[int, ...]]:
    """The moby that says where a match's teams begin, and its words."""
    for moby in mobys(level):
        if moby["class_id"] == says["setup"]["class"]:
            return moby, words(level, says, moby)
    raise FormatError("nothing says where one begins on it")


def start(level, says: dict, own: dict) -> list[float]:
    """Where who comes to walk about begins: as the map's own file has it, else where the first team's base is."""
    if "start" in own:
        return own["start"]
    return [round(v, 3) for v in places(level.gameplay, says["cuboids"])[setup(level, says)[1][0]]]


def there(moby: dict) -> tuple[float, float, float]:
    return moby["x"], moby["y"], moby["z"]


def rect_of(points: list[tuple[float, ...]]) -> list[float]:
    """The square that the plan of a map with POINTS shows: its middle and its side."""
    ends = [(min(p[k] for p in points), max(p[k] for p in points)) for k in range(2)]
    return [round(v, 2) for v in (*(sum(end) / 2 for end in ends), max(b - a for a, b in ends) + 2 * MARGIN)]


def match_of(level, says: dict) -> tuple[dict, bytes, bytes, list[float]]:
    """What a match on LEVEL needs: its mobys as Deadlocked's, the tables of its cuboids and paths, which have the
    same layout in both games, and the square it is played in. A moby gets all it does not say here from the host level's first of its class."""
    match, every = says["match"], mobys(level)
    placed, own, nodes = [], [], []
    links, now = [], {}  # words that name other mobys, by their place in this level, and where those are then

    def add(oclass: int, moby: dict, says_words: dict[int, int] | None = None, scale: float | None = None) -> None:
        own.extend([len(placed), at, value] for at, value in (says_words or {}).items())
        placed.append([oclass, *(round(moby[k], 4) for k in ("x", "y", "z", "rx", "ry", "rz")),
                       round(moby["scale"] if scale is None else scale, 4),
                       moby["light"] if moby["light"] < LIGHTS else 0, moby["r"], moby["g"], moby["b"]])

    cranks = [m for m in every if m["class_id"] == match["node"]["crank"]]
    for index, moby in enumerate(every):
        number = moby["class_id"]
        now[index] = len(placed)
        if number == match["node"]["class"]:
            # Deadlocked's node makes its crank where it is; the other game's stands beside its crank.
            nodes.append(len(placed))
            add(match["node"]["as"], min(cranks, key=lambda c: math.dist(there(c), there(moby)), default=moby), scale=1.0)
        elif one := match["classes"].get(str(number)):
            given = words(level, says, moby) if "links" in one else ()
            links.extend((len(placed), k, given[k // 4]) for k in one.get("links", ()))
            add(one["as"], moby, {int(k): v for k, v in one.get("words", {}).items()})
        else:
            del now[index]

    # One that names a moby which is not taken over names none.
    own.extend([moby, at, now.get(index, -1)] for moby, at, index in links)

    # Both games' word lists are those of their own code: three places to begin at for each of Deadlocked's two
    # teams, the nodes' eight, the teams' home nodes, and the 64 places for who plays for nobody.
    place, given = setup(level, says)
    homes, others = [v for v in given[:8] if v >= 0], [v for v in given[8:16] if v >= 0]
    spots = [v for v in given[128:192] if v >= 0]
    check(len(homes) >= 2, "a map without two bases")
    told = [homes[0]] * 3 + [homes[1]] * 3 + (others + [-1] * 8)[:8]
    ends = (nodes[0], nodes[-1]) if nodes else (-1, -1)
    told = dict(enumerate(told)) | dict(zip((96, 97), ends)) | dict(enumerate((spots + [-1] * 64)[:64], 128))
    spawns = places(level.gameplay, says["cuboids"])
    rect = rect_of([one[1:3] for one in placed] + [spawns[v] for v in homes + others + spots])
    add(match["setup"], place, {4 * k: v for k, v in told.items()})
    for number in match["keeps"]:
        add(number, place, scale=1.0)

    def table(word: int) -> tuple[int, tuple[int, int, int]]:
        at, = unpack("<I", level.gameplay, word)
        return at, unpack("<3I", level.gameplay, at)

    at, (count, _, _) = table(says["cuboids"])
    cuboids = level.gameplay[at:at + 16 + count * CUBOID]
    at, (_, data, size) = table(match["paths"])
    return ({"host": match["host"], "nodes": len(nodes), "mobys": placed, "words": own},
            bytes(cuboids), bytes(level.gameplay[at:at + data + size]), rect)


def map_of(level, says: dict) -> tuple[dict, list[bytes]]:
    """What mount.json says of LEVEL as a map, and what maps.bin has of it: its ground, its sky, empty for none,
    the cuboids and the paths a match needs, and its plan."""
    own = says["maps"][str(level.id)]
    surfaces = {int(k): v for k, v in says["surfaces"].items()}
    block = level.block(unpack("<I", level.index, 0x14)[0])
    sky, = unpack("<I", level.index, 0x10)
    settings, = unpack("<I", level.gameplay, 0)
    check(settings > 0, "a map without settings")
    match, cuboids, paths, rect = match_of(level, says)
    lowest, = unpack("<f", level.gameplay, settings + LOWEST)
    plan = map_plan.plan(block, rect, lowest, says["match"]["unseen"])
    parts = [ground(block, surfaces), bytes(level.block(sky)) if sky else b"", cuboids, paths, plan]
    return {
        "level": level.id, "name": own.get("name") or LEVEL_NAMES[level.game][level.id],
        "host": own.get("host", says["host"]),
        "settings": level.gameplay[settings:settings + SETTINGS].hex(),
        "lights": lights(level.gameplay, FORMATS[level.game].lights).hex(),
        "start": start(level, says, own), "plan": rect,
        "parts": [len(part) for part in parts], "match": match,
    }, parts
