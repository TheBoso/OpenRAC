"""The plan of a mounted map, seen from above: what the radar and the menus show (docs/port/DMOD.md, Maps).

It is drawn from the map's ground, in SHADES: 0 where there is none, then the floors from the lowest to the highest,
then what is too steep to stand on, then the lines where one floor ends above another or above nothing."""

import math

import collision

SIZE = 512            # pixels a side
FLOORS = 11           # shades 1 to 11
SLOPE, EDGE, RIM = 12, 13, 15
STEEP, LEAST = 0.64, 0.25  # how much a face looks up to be stood on, and to be seen at all
STEP = 1.5            # what one cannot walk up
SPECK = 60            # the fewest pixels a piece of ground has
NONE = -math.inf


def heights(ground: bytes, rect: tuple[float, float, float], lowest: float,
            without: list[int]) -> tuple[list[float], bytearray]:
    """The highest ground at each pixel of the square RECT (its middle and its side), NONE for none, and whether it
    is a floor. What is under LOWEST or of a surface of WITHOUT is none. The first row is the furthest along y, as in Deadlocked's own."""
    across, along, side = rect
    found, flat = [NONE] * (SIZE * SIZE), bytearray(SIZE * SIZE)
    scale = SIZE / (side * collision.SCALE)
    left, top = (across - side / 2) * collision.SCALE, (along + side / 2) * collision.SCALE
    for a, b, c, kind in collision.decode(ground).triangles:
        if kind & 0x1F in without or max(a[2], b[2], c[2]) < lowest * collision.SCALE:
            continue
        ux, uy, uz = (b[k] - a[k] for k in range(3))
        vx, vy, vz = (c[k] - a[k] for k in range(3))
        nx, ny, nz = uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx
        if nz <= LEAST * math.hypot(nx, ny, nz):
            continue
        floor = nz > STEEP * math.hypot(nx, ny, nz)
        points = [((p[0] - left) * scale - 0.5, (top - p[1]) * scale - 0.5) for p in (a, b, c)]
        x0, y0 = points[0]
        right, down = -nx / nz / scale, ny / nz / scale
        rows = [p[1] for p in points]
        for y in range(max(0, math.ceil(min(rows))), min(SIZE - 1, math.floor(max(rows))) + 1):
            ends = [px + (y - py) * (qx - px) / (qy - py)
                    for (px, py), (qx, qy) in zip(points, points[1:] + points[:1]) if (py <= y) != (qy <= y)]
            if len(ends) != 2:
                continue
            first, last = max(0, math.ceil(min(ends))), min(SIZE - 1, math.floor(max(ends)))
            height = a[2] + (first - x0) * right + (y - y0) * down
            for at in range(y * SIZE + first, y * SIZE + last + 1):
                if height > found[at]:
                    found[at], flat[at] = height, floor
                height += right
    return [h / collision.SCALE for h in found], flat


def around(at: int) -> list[int]:
    """The pixels beside AT."""
    x = at % SIZE
    return ([at - 1] if x else []) + ([at + 1] if x < SIZE - 1 else []) + \
        ([at - SIZE] if at >= SIZE else []) + ([at + SIZE] if at < SIZE * (SIZE - 1) else [])


def whole(found: list[float]) -> None:
    """Takes the specks out of FOUND."""
    seen = bytearray(SIZE * SIZE)
    for first in range(SIZE * SIZE):
        if seen[first] or found[first] == NONE:
            continue
        seen[first] = 1
        piece = [first]
        for at in piece:
            for beside in around(at):
                if not seen[beside] and found[beside] != NONE:
                    seen[beside] = 1
                    piece.append(beside)
        if len(piece) < SPECK:
            for at in piece:
                found[at] = NONE


def plan(ground: bytes, rect: tuple[float, float, float], lowest: float, without: list[int]) -> bytes:
    """The plan of GROUND over RECT as heights() has it, two SHADES a byte, the first in the low half."""
    found, flat = heights(ground, rect, lowest, without)
    whole(found)
    floors = sorted(h for h, is_floor in zip(found, flat) if is_floor and h != NONE)
    low, high = (floors[len(floors) // 50], floors[-1 - len(floors) // 50]) if floors else (0.0, 1.0)
    step = max(high - low, 8.0) / FLOORS
    out = bytearray(SIZE * SIZE)
    for at, height in enumerate(found):
        if height == NONE:
            continue
        least = min(found[beside] for beside in around(at))
        if least == NONE:
            out[at] = RIM
        elif height - least > STEP and flat[at]:
            out[at] = EDGE
        else:
            out[at] = min(FLOORS, max(1, 1 + int((height - low) / step))) if flat[at] else SLOPE
    return bytes(out[at] | out[at + 1] << 4 for at in range(0, len(out), 2))
