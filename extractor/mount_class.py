"""A moby class of another game in Deadlocked's layout, for the games its sandbox mounts.

Deadlocked poses a moby from its class's data: the joints, the key frames, the joint lists and the
collision. The three games before it store the same things in another way (docs/engine/formats/
LATER_GAMES.md, section 2.8), so a class is written anew here and the game then runs it as its own.
The model is not in it: the port draws the class's extracted one (port.py).

What changes:

- the joints' bind matrices are stored turned, three rows instead of four, and a parent is named by
  its number. Bit 7 says that a scale reaches the children, which the others say per record;
- a sequence is one block of rows (moby_anim.packed_keys). Each row here holds one order: whole in
  every frame, or once in the head when no frame changes it. The key frames stay as they are, so a
  frame's number means the same as in the class's own code;
- every sequence names its traits: what it is for, and how fast it moves. Deadlocked's movement
  picks a creature's animation by them. TRAITS gives them, and a sequence without is never picked.

The collision block, the joint lists and the sound rows are the same in all four games.
"""

from dataclasses import dataclass
import math
import struct

from formats import FormatError, check, span, unpack
from moby_anim import CONSTANT, INHERITED, SCRATCHPAD, WHOLE

HEADER = 0x48
NO_PARENT = 0x7F
BIND_ROWS = 48      # bytes of a joint's matrix in Deadlocked
SEQUENCE = 0x20     # a sequence's header
SMALLEST_FRAME = 1  # ticks
NO_SOUND = 0xFF
# The bytes of an order that name a value: bit 7, the row's number modulo 4, the column, the kind.
NAMES, CONSTANT_ROW, WHOLE_ROW = 0x80, 0, 2


@dataclass
class Traits:
    """What a sequence is for (AnimTraits in Deadlocked's moby_motion_pick_anim).

    GAIT 0 is standing, 1 walking, 2 in the air; SIDE 0 forward, 1 back, 2 left and 3 right. ACTION
    is the number of the action it belongs to, 0 for none. REACTION 1 to 4 is how hard a hit it
    answers, 5 dying. SPEED is how far it goes in a second at the class's own scale, TURN how far
    it turns. HIT is how a hit throws the creature. RATE is how many times as fast as it is stored the
    class's own code plays it. ALOFT is one of a creature that flies: the game plays the others only
    on the ground."""
    gait: int = 0
    side: int = 0
    action: int = 0
    reaction: int = 0
    flags: int = 0
    speed: float = 0.0
    turn: float = 0.0
    hit: "Throw | None" = None
    rate: float = 1.0
    aloft: bool = False
    plays: int = -1  # the class's sequence it is, for one more use of that
    spins: "Spin | None" = None
    frames: int = 0  # how long it stands as its sequence begins, in place of playing that
    backwards: bool = False


@dataclass
class Spin:
    """A joint that the class's own code turns while it plays the sequence, which goes round TURNS whole
    times meanwhile: about its own AXIS or, for the whole figure, about that of the ground, ABOVE it."""
    joint: int
    axis: str
    turns: int
    above: float | None = None


@dataclass
class Throw:
    """How a hit throws a creature: its speed along the ground and up, in a second, how fast that
    slows on the way up, down and along, and the frames it is highest, lands and ends at."""
    speed: float = 15.0
    rise: float = 9.0
    up: float = 25.0
    down: float = 35.0
    drag: float = 2.0
    highest: float = 0.0
    lands: float = 0.0
    ends: int = 0


@dataclass
class Key:
    """A key frame: how many ticks it lasts, and each joint's quaternion, scales and translations."""
    ticks: int
    turns: list[tuple[int, int, int, int]]
    scales: dict[int, tuple[int, int, int]]
    moves: dict[int, tuple[int, int, int]]


def align(out: bytearray, to: int = 16) -> int:
    """Pads OUT to a multiple of TO and returns its length."""
    out += bytes(-len(out) % to)
    return len(out)


def frames(data: bytes, at: int, joints: int, inherited: set[int]) -> list[Key]:
    """The key frames of the sequence at AT of a class of the first three games. Adds to INHERITED
    the joints whose scale reaches their children."""
    count, = unpack("<B", data, at + 0x10)
    override, = unpack("<f", data, at + 0x18)
    if not 0 <= override < math.inf:
        raise FormatError("invalid moby sequence rate")
    result = []
    for k in range(count):
        frame, = unpack("<I", data, at + 0x1C + 4 * k)
        if frame >> 28:
            raise FormatError("a sequence of flagged frames, which are not decoded", code="flagged-frames")
        rate, _, _, quat_bytes, scales, moves_at, moves = unpack("<fh5H", data, frame)
        check(quat_bytes == 8 * joints, "unexpected moby frame layout")
        payload = frame + 16
        key = Key(0, [unpack("<4h", data, payload + 8 * j) for j in range(joints)], {}, {})
        for i in range(scales):
            x, y, z, joint, flags = unpack("<3H2B", data, payload + quat_bytes + 8 * i)
            check(joint < joints, "invalid moby scale record")
            key.scales[joint] = tuple(min(v, 0x7FFF) for v in (x, y, z))
            if flags & 0x80:
                inherited.add(joint)
        for i in range(moves):
            x, y, z, joint, _ = unpack("<3h2B", data, payload + moves_at + 8 * i)
            check(joint < joints, "invalid moby translation record")
            key.moves[joint] = (x, y, z)
        step = override or rate
        # A rate of 0 stops the sequence on its last frame; Deadlocked's moby says that itself.
        key.ticks = min(0xFFFF, max(SMALLEST_FRAME, round(1 / step))) if step > 0 else 2
        result.append(key)
    return result


def one_side(keys: list[Key]) -> None:
    """Turns the quaternions so that each is on the side of the one before: between two frames the
    game mixes them as they are."""
    for before, key in zip(keys, keys[1:]):
        key.turns = [tuple(max(-0x7FFF, -v) for v in q) if sum(a * b for a, b in zip(q, p)) < 0 else q
                     for q, p in zip(key.turns, before.turns)]


def at_rate(keys: list[Key], rate: float) -> None:
    """Makes the keys last as long as at RATE times their speed, each to the nearest tick from the first."""
    stored = told = 0
    for key in keys:
        stored += key.ticks
        key.ticks = max(SMALLEST_FRAME, round(stored / rate) - told)
        told += key.ticks


def backwards(keys: list[Key]) -> None:
    """Has the keys play from the last to the first: how long each lasts is the way to the next."""
    ticks = [key.ticks for key in keys]
    keys.reverse()
    for key, last in zip(keys, ticks[-2::-1] + ticks[-1:]):
        key.ticks = last


def turn_roots(keys: list[Key], roots: set[int], rest: list[tuple[int, int, int]], yaw: float) -> None:
    """Turns the whole figure by YAW degrees about the vertical axis: the joints that hang on none."""
    sine, cosine = math.sin(math.radians(yaw)), math.cos(math.radians(yaw))
    s, c = math.sin(math.radians(yaw) / 2), math.cos(math.radians(yaw) / 2)
    for key in keys:
        for j in roots:
            # The games store the inverse of a joint's turn, so the new one comes after it.
            x, y, z, w = key.turns[j]
            turned = (c * x - s * y, c * y + s * x, c * z - s * w, c * w + s * z)
            key.turns[j] = tuple(max(-0x7FFF, min(0x7FFF, round(v))) for v in turned)
            x, y, z = key.moves.get(j, rest[j])
            if x or y:
                key.moves[j] = (round(cosine * x - sine * y), round(sine * x + cosine * y), z)


def times(p: tuple, q: tuple) -> tuple:
    """The product of two quaternions, each with its real part last."""
    (a, b, c, d), (x, y, z, w) = p, q
    return (d * x + a * w + b * z - c * y, d * y - a * z + b * w + c * x, d * z + a * y - b * x + c * w,
            d * w - a * x - b * y - c * z)


def split(keys: list[Key], parts: int, rest: list[tuple[int, int, int]]) -> list[Key]:
    """The same keys, each in up to PARTS of a tick or more."""
    def between(a: tuple, b: tuple, part: float) -> tuple:
        return tuple(round(v + (w - v) * part) for v, w in zip(a, b))

    result = []
    for key, after in zip(keys, keys[1:] + keys[-1:]):
        count = min(parts, key.ticks)
        for i in range(count):
            part = i / count
            turns = []
            for a, b in zip(key.turns, after.turns):
                mixed = [v + (w - v) * part for v, w in zip(a, b)]
                size = 0x7FFF / (math.hypot(*mixed) or 1)
                turns.append(tuple(round(v * size) for v in mixed) if i else a)
            unit = (4096, 4096, 4096)
            result.append(Key(
                key.ticks * (i + 1) // count - key.ticks * i // count, turns,
                {j: between(key.scales.get(j, unit), after.scales.get(j, unit), part) for j in {*key.scales, *after.scales}},
                {j: between(key.moves.get(j, rest[j]), after.moves.get(j, rest[j]), part) for j in {*key.moves, *after.moves}}))
    return result


def spun(keys: list[Key], spin: Spin, rest: list[tuple[int, int, int]], size: float) -> list[Key]:
    """The keys with a joint turned all the while, no more than a sixth of a turn from one to the next as
    far as their ticks go. SIZE is the class's own, 1024 of its units."""
    check(spin.axis in ("x", "y", "z") and 0 <= spin.joint < len(rest) and spin.turns != 0, "a spin of nothing")
    check(spin.above is None or 0 < size < math.inf, "a moby class of no size")
    high = 0.0 if spin.above is None else spin.above * 1024 / size
    keys = split(keys, math.ceil(6 * abs(spin.turns) / len(keys)), rest)
    whole, told, axis = sum(key.ticks for key in keys), 0, "xyz".index(spin.axis)
    for key in keys:
        angle = math.tau * spin.turns * told / whole
        told += key.ticks
        # The games store the inverse of a joint's turn.
        back = [0.0, 0.0, 0.0, math.cos(angle / 2)]
        back[axis] = -math.sin(angle / 2)
        own = spin.above is None
        q = key.turns[spin.joint]
        turned = times(back, q) if own else times(q, back)
        key.turns[spin.joint] = tuple(max(-0x7FFF, min(0x7FFF, round(v))) for v in turned)
        if not own:
            place = list(key.moves.get(spin.joint, rest[spin.joint]))
            place[2] -= high
            a, b = (axis + 1) % 3, (axis + 2) % 3
            place[a], place[b] = (math.cos(angle) * place[a] - math.sin(angle) * place[b],
                                  math.sin(angle) * place[a] + math.cos(angle) * place[b])
            place[2] += high
            key.moves[spin.joint] = tuple(round(v) for v in place)
    return keys


def channel_data(keys: list[Key], joints: int, rest: list[tuple[int, int, int]]) -> bytes:
    """The rows of a sequence (moby_anim.packed_keys): a head, then the same number for each key."""
    scaled = sorted({j for key in keys for j in key.scales})
    moved = sorted({j for key in keys for j in key.moves})
    turn_pairs = [(j, min(j + 1, joints - 1)) for j in range(0, joints, 2)]
    scale_pairs = [(scaled[i], scaled[min(i + 1, len(scaled) - 1)]) for i in range(0, len(scaled), 2)]
    move_pairs = [(moved[i], moved[min(i + 1, len(moved) - 1)]) for i in range(0, len(moved), 2)]
    rows = [[(*key.turns[a], *key.turns[b]) for key in keys] for a, b in turn_pairs]
    unit = (4096, 4096, 4096)
    rows += [[(*key.scales.get(a, unit), 0, *key.scales.get(b, unit), 0) for key in keys] for a, b in scale_pairs]
    rows += [[(*key.moves.get(a, rest[a]), 0, *key.moves.get(b, rest[b]), 0) for key in keys] for a, b in move_pairs]

    constants, whole, kinds, orders = [], [[] for _ in keys], [], []
    for number, row in enumerate(rows):
        still = all(r == row[0] for r in row)
        place = (len(constants) if still else len(whole[0])) & 3
        kind = CONSTANT_ROW if still else WHOLE_ROW
        names = [NAMES | place << 5 | column << 2 | kind for column in range(8)]
        if number >= len(turn_pairs):  # The fourth byte of each half is the joint.
            names[3], names[7] = (scale_pairs + move_pairs)[number - len(turn_pairs)]
        orders.append(bytes(names))
        kinds.append(CONSTANT if still else WHOLE)
        if still:
            constants.append(row[0])
        else:
            for frame, values in zip(whole, row):
                frame.append(values)

    # An order is made two rows after its own, so two more are read: constant ones nothing names.
    head = struct.pack("<11B5x", 2, 0, len(whole[0]), len(constants), len(rows), len(whole[0]), 0, joints,
                       len(turn_pairs), len(scale_pairs), len(move_pairs))
    out = bytearray(head)
    for row in constants:
        out += struct.pack("<8h", *row)
    out += b"".join(orders) + bytes(kinds) + bytes((CONSTANT, CONSTANT))
    size = align(out) // 16
    check(size < 256 and len(whole[0]) < 256, "a sequence too big for Deadlocked's head")
    out[1] = size
    for frame in whole:
        for row in frame:
            out += struct.pack("<8h", *row)
    return bytes(out)


def traits_block(traits: Traits | None) -> bytes:
    """What the word at +0x18 of a sequence points to: where its throw and its traits are, here
    from the block, for the caller to move. Every sequence has one, as the game reads through it."""
    if traits is None:
        return bytes(8)
    throw = b""
    if traits.hit is not None:
        t = traits.hit
        throw = struct.pack("<4B7f", traits.reaction, 0, t.ends, 0, t.drag, t.speed, t.rise, t.up, t.down,
                            t.highest, t.lands)
    record = struct.pack("<8BI2f", not traits.aloft, 0, 0, traits.gait, traits.side, traits.action, traits.reaction, 0,
                         traits.flags, traits.speed, traits.turn)
    return struct.pack("<2I", 8 if throw else 0, 8 + len(throw)) + throw + record


def sequence(data: bytes, at: int, joints: int, rest: list[tuple[int, int, int]], inherited: set[int],
             traits: Traits | None, roots: set[int], yaw: float, size: float) -> bytes:
    """The sequence at AT of DATA in Deadlocked's layout."""
    keys = frames(data, at, joints, inherited)
    check(bool(keys), "a moby sequence with no frames")
    if yaw:
        turn_roots(keys, roots, rest, yaw)
    if traits is not None and traits.frames:
        check(0 < traits.frames < 256, "a moby sequence of too many frames")
        keys = [Key(2, keys[0].turns, dict(keys[0].scales), dict(keys[0].moves)) for _ in range(traits.frames)]
    if traits is not None and traits.backwards:
        backwards(keys)
    one_side(keys)
    if traits is not None and traits.rate != 1.0:
        at_rate(keys, traits.rate)
    if traits is not None and traits.spins is not None:
        keys = spun(keys, traits.spins, rest, size)
        one_side(keys)
    count, sound, triggers = unpack("<3B", data, at + 0x10)
    check(len(keys) < 256, "a moby sequence of too many frames")
    out = bytearray(span(data, at, 16))
    out += struct.pack("<4B3I", len(keys), sound, triggers, 0, 0, 0, 0)
    tick = 0
    for key in keys:
        out += struct.pack("<2H", key.ticks, tick * 8 & 0xFFFF)
        tick += key.ticks
    if triggers:
        struct.pack_into("<I", out, 0x14, len(out))
        out += span(data, at + 0x1C + 4 * count, 4 * triggers)
    block = len(out)
    struct.pack_into("<I", out, 0x18, block)
    links = bytearray(traits_block(traits))
    for word in (0, 4):
        value, = unpack("<I", links, word)
        struct.pack_into("<I", links, word, block + value if value else 0)
    out += links
    struct.pack_into("<I", out, 0x1C, align(out))
    return bytes(out + channel_data(keys, joints, rest))


def skeleton(data: bytes, joints: int, inherited: set[int]) -> tuple[bytes, bytes, list[tuple[int, int, int]]]:
    """The bind matrices, the rest translations with each joint's parent, and those translations as
    a key has them."""
    matrices, common = unpack("<2i", data, 0x14)
    check(matrices > 0 and common > 0, "a moby class with joints and no skeleton")
    binds, parents, rest = bytearray(), bytearray(), []
    for j in range(joints):
        rows = [unpack("<3f", data, matrices + 64 * j + 16 * r) for r in range(4)]
        for axis in range(3):
            binds += struct.pack("<4f", *(row[axis] for row in rows))
        x, y, z, word = unpack("<3fI", data, common + 16 * j)
        parent = NO_PARENT | (INHERITED if j in inherited else 0)
        if word != 0:
            check(word >= SCRATCHPAD and (word - SCRATCHPAD) // 64 < j, "invalid moby joint parent")
            parent = (word - SCRATCHPAD) // 64 | (INHERITED if j in inherited else 0)
        parents += struct.pack("<3fI", x, y, z, parent)
        rest.append(tuple(max(-0x8000, min(0x7FFF, round(v))) for v in (x, y, z)))
    return bytes(binds), bytes(parents), rest


def joint_lists(data: bytes, at: int) -> bytes:
    """The class's joint lists: how many, where each is, and each as two counts and its joints. The
    places are from the block, for the caller to move."""
    count, = unpack("<i", data, at)
    check(0 <= count < 256, "a moby class with too many joint lists")
    out = bytearray(4 + 4 * count)
    struct.pack_into("<i", out, 0, count)
    for k in range(count):
        place, = unpack("<i", data, at + 4 + 4 * k)
        near, more = unpack("<2H", data, place)
        struct.pack_into("<i", out, 4 + 4 * k, len(out))
        out += span(data, place, 4 + near + more + 1)  # The last byte ends it.
        align(out, 4)
    return bytes(out)


def collision_block(data: bytes, at: int) -> bytes:
    """The class's collision as it is stored: a head, the shapes, the faces and their points."""
    _, _, shapes, faces, points = unpack("<2H3i", data, at)
    check(min(shapes, faces, points) >= 0, "unexpected moby collision")
    return span(data, at, 16 + shapes + faces + points)


def with_body(data: bytes, body: tuple[float, float]) -> bytes:
    """Class DATA, a thing that no weapon aims at, with what a creature is hit by in place of its collision: an
    upright cylinder of BODY, its radius and height in the world at the class's own size."""
    scale, = unpack("<f", data, 0x24)
    radius, height = (v * 1024 / scale for v in body)
    out = bytearray(data)
    at = align(out)
    out += struct.pack("<2H3i", 0, 0, 0x20, 0, 0)
    out += struct.pack("<2BH7f", 3, 4, 0x8003, height, 0, 0, 0, 0, 0, radius)
    struct.pack_into("<i", out, 0x10, at)
    struct.pack_into("<H", out, 0x44, 0x5000)  # As the creatures have: weapons aim at it,
    out[0x46] = 5                              # as at an enemy.
    return bytes(out)


def with_joints(data: bytes, points: list[list[float]], lengths: dict[int, int], body: tuple[float, float]) -> bytes:
    """Class DATA, which has no joints, with what the game moves, aims, fires and hits a creature by: a root at
    its origin and a joint at each of POINTS, a sequence that stands still for so many frames for each of
    LENGTHS, and in place of its collision an upright cylinder of BODY, its radius and height. All are in the
    world, at the class's own size. It is in the layout of the first three games, as DATA is."""
    scale, = unpack("<f", data, 0x24)
    places = [(0.0, 0.0, 0.0), *(tuple(v * 1024 / scale for v in point) for point in points)]
    check(all(len(place) == 3 and abs(v) < 0x7FFF for place in places for v in place), "a joint too far off")
    check(all(0 < length < 256 for length in lengths.values()), "a sequence too short or too long")
    joints, count = len(places), max(lengths) + 1
    # The table of its sequences takes more room: what follows the header moves down.
    room = -(-4 * count // 16) * 16
    out = bytearray(data[:HEADER] + bytes(room) + data[HEADER:])
    for field in (0x1C, 0x28):
        at, = unpack("<i", data, field)
        if at > 0:
            struct.pack_into("<i", out, field, at + room)

    def put(block: bytes) -> int:
        at = align(out)
        out.extend(block)
        return at

    struct.pack_into("<i", out, 0x14, put(b"".join(
        struct.pack("<16f", 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -x, -y, -z, 1) for x, y, z in places)))
    struct.pack_into("<i", out, 0x18, put(b"".join(
        struct.pack("<3fI", *place, SCRATCHPAD if j else 0) for j, place in enumerate(places))))
    key = put(struct.pack("<fh5H", 0.5, 0, 0, 8 * joints, 0, 8 * joints, 0)
              + struct.pack("<4h", 0, 0, 0, 0x7FFF) * joints)
    for number in range(count):
        length = lengths.get(number, 1)
        struct.pack_into("<i", out, HEADER + 4 * number, put(
            data[0x30:0x40] + struct.pack("<4B2I", length, NO_SOUND, 0, 0, 0, 0) + struct.pack("<I", key) * length))
    out[8], out[0xC] = joints, count
    return with_body(bytes(out), body)


def convert_class(data: bytes, traits: dict[int, Traits] | None = None, faces: float = 0.0,
                  moves: bytes | None = None) -> bytes:
    """Class DATA of one of the first three games as Deadlocked reads it. TRAITS: by sequence. FACES
    is where its front is, in degrees from the x axis, which is where a creature goes. MOVES: the
    class whose sequences it has, when they are not its own. It has that one's joint lists too, as
    what it does says from which of them it fires."""
    traits, moves = traits or {}, moves or data
    joints, count, sounds = data[8], moves[0xC], data[0xD]
    check(moves[8] == joints, "it is to move as a class with other joints")
    check(min(len(data), len(moves) - 4 * count) >= HEADER, "a moby class cut short")
    check(all(0 <= (t.plays if t.plays >= 0 else i) < max(count, 1) for i, t in traits.items()),
          "its definition gives a use to a sequence it does not have")
    collision, = unpack("<i", data, 0x10)
    lists, = unpack("<i", moves, 0x1C)
    rows, = unpack("<i", data, 0x28)
    offsets = list(unpack(f"<{count}i", moves, HEADER)) if joints else []
    for i in range(count, max(traits, default=-1) + 1 if joints else 0):
        offsets.append(offsets[max(traits[i].plays, 0)] if i in traits else 0)
    inherited: set[int] = set()
    size, = unpack("<f", data, 0x24)
    if joints:
        _, parents, rest = skeleton(data, joints, inherited)
        roots = {j for j in range(joints) if unpack("<I", parents, 16 * j + 12)[0] & NO_PARENT == NO_PARENT}
        # The game looks at every sequence of a class: one that is not there is its first once more.
        first = next((at for at in offsets if at > 0), 0)
        made = [sequence(moves, at if at > 0 else first, joints, rest, inherited, traits.get(i), roots, -faces,
                         size)
                for i, at in enumerate(offsets) if first > 0]
    else:
        made = []

    out = bytearray(data[:HEADER])
    out[0:8] = bytes(8)                  # No model of the game's own.
    out[0xA:0xD] = bytes((0, 0, len(made)))
    out[0xF] = 0                         # No shadow shapes.
    out[0x10:0x24] = bytes(20)
    out[0x28:0x30] = bytes(8)
    out[0x46:0x48] = bytes((data[0x46], 0))
    out += bytes(4 * max(1, len(made)))
    align(out)

    def put(field: int, block: bytes) -> int:
        at = align(out)
        struct.pack_into("<i", out, field, at)
        out.extend(block)
        return at

    if collision > 0:
        put(0x10, collision_block(data, collision))
    if joints:
        binds, parents, _ = skeleton(data, joints, inherited)
        put(0x14, binds)
        put(0x18, parents)
    if lists > 0:
        block = joint_lists(moves, lists)
        at = put(0x1C, block)
        for k in range(unpack("<i", block)[0]):
            place, = unpack("<i", block, 4 + 4 * k)
            struct.pack_into("<i", out, at + 4 + 4 * k, at + place)
    if sounds and rows > 0:
        put(0x28, span(data, rows, 0x20 * sounds))
    else:
        out[0xD] = 0
    for i, block in enumerate(made):
        put(HEADER + 4 * i, block)
    align(out)
    return bytes(out)
