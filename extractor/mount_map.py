"""The maps of a mounted game (docs/port/DMOD.md, Maps): the ground, the light and the places of each, as
Deadlocked reads them. What is seen of a map is not here: that is its level as it is extracted for the port.

mounts/GAME/maps/maps.json says which levels are maps, which level of Deadlocked's each is loaded in, and what differs
between the two games. A map needs a file of its own, mounts/GAME/maps/LEVEL.json, only for what is particular to it."""

import json
import math
from pathlib import Path
import struct

import collision
from formats import FormatError, check, unpack
from games import FORMATS, LEVEL_NAMES

# The settings both games begin their gameplay file with: the background's and the fog's colours, the fog's four
# numbers and the height a fall ends at. What follows is another in each.
SETTINGS = 0x2C
LIGHT = 0x40  # two colours and two ways
LIGHTS = 12   # as many as a level of Deadlocked's has
CUBOID = 0x80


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


def start(level, says: dict, own: dict) -> list[float]:
    """Where who comes to walk about begins: as the map's own file has it, else where the first team's base is."""
    if "start" in own:
        return own["start"]
    fmt = FORMATS[level.game]
    record, number = struct.Struct(fmt.moby.layout), says["setup"]["class"]
    at, = unpack("<I", level.gameplay, fmt.mobys)
    count, = unpack("<I", level.gameplay, at)
    for k in range(count):
        moby = dict(zip(fmt.moby.fields, record.unpack_from(level.gameplay, at + 16 + k * fmt.moby.size)))
        if moby["class_id"] == number:
            table, = unpack("<I", level.gameplay, says["setup"]["table"])
            data, = unpack("<I", level.gameplay, says["setup"]["data"])
            offset, _ = unpack("<2I", level.gameplay, table + 8 * moby["pvar_index"])
            base, = unpack("<i", level.gameplay, data + offset)
            return [round(v, 3) for v in places(level.gameplay, says["cuboids"])[base]]
    raise FormatError("nothing says where one begins on it")


def map_of(level, says: dict) -> tuple[dict, bytes, bytes]:
    """What mount.json says of LEVEL as a map, its ground, and its sky, empty for none."""
    own = says["maps"][str(level.id)]
    surfaces = {int(k): v for k, v in says["surfaces"].items()}
    block = level.block(unpack("<I", level.index, 0x14)[0])
    sky, = unpack("<I", level.index, 0x10)
    settings, = unpack("<I", level.gameplay, 0)
    check(settings > 0, "a map without settings")
    return {
        "level": level.id, "name": own.get("name") or LEVEL_NAMES[level.game][level.id],
        "host": own.get("host", says["host"]),
        "settings": level.gameplay[settings:settings + SETTINGS].hex(),
        "lights": lights(level.gameplay, FORMATS[level.game].lights).hex(),
        "start": start(level, says, own),
    }, ground(block, surfaces), bytes(level.block(sky)) if sky else b""
