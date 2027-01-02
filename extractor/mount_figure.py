"""A creature's extracted model posed by its sequences: what each looks like, measured and drawn, for
the stubs of a mounted game's creatures (mount_stubs.py). Standard library only."""

from dataclasses import dataclass
import math
from pathlib import Path
import re

from formats import png
import gltf_read

POSES = 7           # pictures of a sequence
CELL = 104          # pixels of a picture's side
MARGIN = 26         # pixels for the sequence's number
MOST_STEPS = 24     # poses measured of a sequence
BACKGROUND, GROUND, NUMBER = (42, 45, 51), (88, 92, 100), (240, 200, 90)
# 3 by 5 digits, a row of three bits after another.
DIGITS = (0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF)

Point = tuple[float, float, float]


@dataclass
class Sequence:
    """A sequence: what the class's data says of it, and what its poses show (measure)."""
    number: int
    frames: int
    ticks: int
    events: list[tuple[int, int]]  # (sound, frame)
    speed: float = 0.0      # of the feet over the ground, in a second
    lowest: float = 0.0     # how far it leaves the ground
    ends: float = 1.0       # its height at the end, of its height standing
    change: float = 0.0     # how far its joints go from the first frame, of its height
    closes: bool = True     # whether the last frame is beside the first

    def looks_like(self) -> str:
        """A guess at its use, as mounts/GAME/CLASS.json names them."""
        if self.ends < 0.65:
            return "die"
        if self.closes and self.speed > 0.6 and self.change > 0.05:
            return "walk"
        if self.closes and self.change < 0.2:
            return "stand"
        return "act"


class Figure:
    """A class's extracted model (moby_N.glb), in the game's units with the class's SCALE."""

    def __init__(self, path: Path, scale: float):
        file = gltf_read.read(path)
        self.scale, self.nodes = scale, file.list("nodes")
        self.parent = {child: i for i, node in enumerate(self.nodes) for child in node.get("children", ())}
        self.joints, self.inverse = [], []
        for skin in file.list("skins")[:1]:
            self.joints = skin["joints"]
            self.inverse = [list(m) for m in file.accessor(skin["inverseBindMatrices"])]
        self.corners, self.faces = [], []
        for mesh in file.list("meshes"):
            for part in mesh["primitives"]:
                names, base = part["attributes"], len(self.corners)
                if "JOINTS_0" not in names or "indices" not in part or not self.joints:
                    continue
                self.corners += zip(file.accessor(names["POSITION"]), file.accessor(names["JOINTS_0"]),
                                    file.accessor(names["WEIGHTS_0"]))
                index = [row[0] + base for row in file.accessor(part["indices"])]
                self.faces += zip(index[::3], index[1::3], index[2::3])
        self.tracks = {}
        for animation in file.list("animations"):
            number = re.match(r"seq_(\d+)", animation.get("name", ""))
            if number and self.joints:
                samplers = animation["samplers"]
                self.tracks[int(number[1])] = [
                    (c["target"]["node"], c["target"]["path"], [t for t, in file.accessor(samplers[c["sampler"]]["input"])],
                     file.accessor(samplers[c["sampler"]]["output"]))
                    for c in animation["channels"] if c["target"]["path"] in ("translation", "rotation", "scale")]

    def length(self, number: int) -> float:
        return max((times[-1] for _, _, times, _ in self.tracks[number]), default=0.0)

    def pose(self, number: int, time: float) -> list[list[float]]:
        """Each joint's matrix in the model at TIME of sequence NUMBER."""
        now: dict[int, dict] = {}
        for node, path, times, values in self.tracks[number]:
            k = max(0, sum(t <= time for t in times) - 1)
            n = min(k + 1, len(times) - 1)
            part = min(1.0, (time - times[k]) / (times[n] - times[k])) if times[n] > times[k] else 0.0
            mixed = [a + (b - a) * part for a, b in zip(values[k], values[n])]
            if path == "rotation":
                long = math.hypot(*mixed) or 1.0
                mixed = [v / long for v in mixed]
            now.setdefault(node, {})[path] = mixed
        done: dict[int, list[float]] = {}

        def matrix(node: int) -> list[float]:
            if node not in done:
                own = gltf_read.local_matrix({**self.nodes[node], **now.get(node, {})})
                done[node] = gltf_read.multiply(matrix(self.parent[node]), own) if node in self.parent else own
            return done[node]

        return [matrix(j) for j in self.joints]

    def places(self, pose: list[list[float]]) -> list[Point]:
        """Where the joints are."""
        return [tuple(v * self.scale for v in m[12:15]) for m in pose]

    def surface(self, pose: list[list[float]]) -> list[Point]:
        """Where the corners are."""
        skin = [gltf_read.multiply(a, b) for a, b in zip(pose, self.inverse)]
        out = []
        for at, joints, weights in self.corners:
            x = y = z = 0.0
            for j, w in zip(joints, weights):
                if w:
                    p = gltf_read.point(skin[int(j)], at)
                    x, y, z = x + w * p[0], y + w * p[1], z + w * p[2]
            out.append((x * self.scale, y * self.scale, z * self.scale))
        return out


def measure(figure: Figure, sequences: list[Sequence]) -> float:
    """Fills in what the poses of SEQUENCES show, and returns the height the creature stands at: that
    of the first frame of its first sequence."""
    def height(places: list[Point]) -> float:
        return max(p[2] for p in places)

    poses = {}
    for each in sequences:
        if each.number in figure.tracks:
            end, steps = figure.length(each.number), max(2, min(MOST_STEPS, each.frames))
            poses[each.number] = end / steps, [figure.places(figure.pose(each.number, end * k / steps)) for k in range(steps + 1)]
    if not poses:
        return 0.0
    stands = max(1e-6, height(poses[min(poses)][1][0]))
    for each in sequences:
        if each.number not in poses:
            continue
        step, row = poses[each.number]
        last = row[-2]  # The model's last key is its first again.
        each.ends = height(last) / stands
        each.change = max(math.dist(a, b) for places in row for a, b in zip(places, row[0])) / stands
        strides = [max(math.dist(a, b) for a, b in zip(one, two)) for one, two in zip(row[:-1], row[1:-1])]
        each.closes = max(math.dist(a, b) for a, b in zip(last, row[0])) < 1.3 * max(strides) + 0.02 * stands
        # Joints that never move are only there for the code: they stay on the ground.
        limbs = [j for j in range(len(row[0])) if any(math.dist(places[j], row[0][j]) > 1e-3 * stands for places in row)]
        if not limbs:
            continue
        row = [[places[j] for j in limbs] for places in row]
        floor = min(p[2] for places in row for p in places)
        each.lowest = max(min(p[2] for p in places) for places in row) - floor
        # A foot on the ground goes back as fast as the body goes on; some of these are about to leave it.
        back = sorted(math.dist(a[:2], b[:2]) / step for one, two in zip(row, row[1:]) for a, b in zip(one, two)
                      if step > 0 and max(a[2], b[2]) < floor + 0.06 * stands)
        each.speed = back[len(back) * 3 // 4] if len(back) >= 3 else 0.0
    return stands


def draw(figure: Figure, sequences: list[Sequence]) -> bytes:
    """A PNG with a row for each sequence, POSES times from its start to its end, seen from in front
    and a little from the side and above. The line is the ground."""
    rows = [each for each in sequences if each.number in figure.tracks]
    turn, tilt = math.radians(35), math.radians(12)
    ct, st, cu, su = math.cos(turn), math.sin(turn), math.cos(tilt), math.sin(tilt)

    def seen(p: Point) -> Point:
        """Across, up and towards the eye; the creature looks along +x."""
        ahead, aside = p[0] * ct - p[1] * st, p[0] * st + p[1] * ct
        return aside, p[2] * cu - ahead * su, ahead * cu + p[2] * su

    shapes = []
    for each in rows:
        end = figure.length(each.number) * (1 - 1 / max(2, each.frames))
        times = [end * k / (POSES - 1) for k in range(POSES)]
        shapes.append([[seen(p) for p in figure.surface(figure.pose(each.number, t))] for t in times])
    # Scaled by how each starts, so that one that flies off does not make the rest small.
    first = [p for row in shapes for p in row[0]]
    tall, wide = max(p[1] for p in first) - min(p[1] for p in first), max(abs(p[0]) for p in first)
    zoom = 0.62 * CELL / max(tall, 2 * wide, 1e-6)

    width, height = MARGIN + CELL * POSES, CELL * len(rows)
    picture = bytearray(bytes(BACKGROUND) * (width * height))

    def dot(x: int, y: int, colour) -> None:
        at = 3 * (y * width + x)
        picture[at:at + 3] = bytes(colour)

    for r, (each, row) in enumerate(zip(rows, shapes)):
        ground = round(CELL * (r + 0.84))
        for x in range(MARGIN, width):
            dot(x, ground, GROUND)
        for i, digit in enumerate(str(each.number)[:2]):
            for bit in range(15):
                if DIGITS[int(digit)] >> (14 - bit) & 1:
                    for pixel in range(9):
                        dot(2 + 11 * i + bit % 3 * 3 + pixel % 3, CELL * r + 8 + bit // 3 * 3 + pixel // 3, NUMBER)
        for k, shape in enumerate(row):
            left, top = MARGIN + CELL * k, CELL * r
            flat = [(left + CELL / 2 + p[0] * zoom, ground - p[1] * zoom, p[2] * zoom) for p in shape]
            depth: dict[tuple[int, int], tuple[float, float]] = {}
            for a, b, c in figure.faces:
                triangle(flat[a], flat[b], flat[c], left, top, depth)
            for (x, y), (_, light) in depth.items():
                dot(x, y, (int(70 + 165 * light), int(74 + 168 * light), int(82 + 173 * light)))
    return png(width, height, 2, bytes(picture))


def triangle(a: Point, b: Point, c: Point, left: int, top: int, depth: dict) -> None:
    """Puts a triangle in DEPTH, pixel -> how near and how light, inside its own picture."""
    area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    if abs(area) < 1e-6:
        return
    u, v = [q - p for p, q in zip(a, b)], [q - p for p, q in zip(a, c)]
    normal = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    light = abs(normal[0] * -0.35 + normal[1] * -0.55 + normal[2] * 0.76) / (math.hypot(*normal) or 1.0)
    light = min(1.0, light)
    xs = range(max(left, math.ceil(min(a[0], b[0], c[0]))), min(left + CELL - 1, int(max(a[0], b[0], c[0]))) + 1)
    for y in range(max(top, math.ceil(min(a[1], b[1], c[1]))), min(top + CELL - 1, int(max(a[1], b[1], c[1]))) + 1):
        for x in xs:
            s = ((x - a[0]) * v[1] - (y - a[1]) * v[0]) / area
            t = (u[0] * (y - a[1]) - u[1] * (x - a[0])) / area
            if s >= 0 and t >= 0 and s + t <= 1:
                near = a[2] + s * u[2] + t * v[2]
                if (x, y) not in depth or near > depth[x, y][0]:
                    depth[x, y] = near, light
