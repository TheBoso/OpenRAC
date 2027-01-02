"""What stands on a map of a mounted game for its siege (docs/port/DMOD.md, Siege): the bases' cores, turrets and
teleporters, the nodes' turrets and guards, and who walks where.

mounts/GAME/maps/maps.json says under `siege` which classes these are and where each has its words. A map without
nodes has no siege."""

from formats import check, unpack
import mount_map

NOBODY = 2    # whose a neutral one is
WAITING = 3   # and one that only comes when its node is taken
LAST = 0x8000  # the last moby of a group has this bit

# What mount.json has of each unit and of each node, in this order.
FIELDS = ("kind", "class", "team", "node", "x", "y", "z", "yaw", "scale", "health", "damage", "range", "vehicles", "path", "other")
NODE_FIELDS = ("x", "y", "z", "turns", "guards")
KINDS = ("computer", "core", "gatling", "turret", "vulcan", "entrance", "exit", "droids", "balls", "ranger")


def groups(gameplay: bytes, word: int) -> list[list[int]]:
    """The level's groups of mobys."""
    at, = unpack("<I", gameplay, word)
    count, = unpack("<I", gameplay, at)
    found = []
    for start in unpack(f"<{count}i", gameplay, at + 16):
        members = []
        while start >= 0:
            value, = unpack("<H", gameplay, at + 16 + 4 * count + start)
            members.append(value & ~LAST)
            start = -1 if value & LAST else start + 2
        found.append(members)
    return found


def siege_of(level, says: dict) -> dict | None:
    """The siege of LEVEL, None for a map without one."""
    siege = says.get("siege")
    mobys = mount_map.mobys(level)
    nodes = [k for k, moby in enumerate(mobys) if moby["class_id"] == says["match"]["node"]["class"]]
    if siege is None or not nodes:
        return None
    of_group = groups(level.gameplay, siege["groups"])
    _, given = mount_map.setup(level, says)
    computers = list(given[siege["computers"]:siege["computers"] + 2])
    check(min(computers) >= 0, "a siege without two bases")

    def word(moby: int, at: int) -> int:
        return mount_map.words(level, says, mobys[moby])[at // 4]

    def value(moby: int, how: list) -> float:
        kind, at = how
        table, = unpack("<I", level.gameplay, says["setup"]["table"])
        data, = unpack("<I", level.gameplay, says["setup"]["data"])
        offset, _ = unpack("<2I", level.gameplay, table + 8 * mobys[moby]["pvar_index"])
        return round(unpack("<" + kind, level.gameplay, data + offset + at)[0], 3)

    def members(moby: int, at: int) -> list[int]:
        group = word(moby, at)
        return of_group[group] if group >= 0 else []

    # Who belongs to whom: a base's computer and a node's column name the groups of what goes with them.
    teams, of_node = {}, {}
    for team, computer in enumerate(computers):
        teams[computer] = team
        teams |= {moby: team for at in siege["base"]["groups"] for moby in members(computer, at)}
        teams[word(computer, siege["base"]["core"])] = team
    stations = []
    for number, node in enumerate(nodes):
        of_node |= {moby: number for moby in members(node, siege["node"]["turrets"])}
        guards, crank = word(node, siege["node"]["guards"]), word(node, siege["node"]["crank"])
        if guards >= 0:
            of_node |= {moby: number for moby in members(guards, 0)}
        # A node of Deadlocked's stands where its crank is (mount_map.match_of).
        stations.append({**{k: round(mobys[crank][k], 3) for k in "xyz"}, "turns": value(crank, siege["node"]["turns"]),
                         "guards": word(guards, siege["node"]["sends"]) if guards >= 0 else 0})

    units, places = [], {}
    for index, moby in enumerate(mobys):
        one = siege["units"].get(str(moby["class_id"]))
        if one is None:
            continue
        team = teams.get(index, NOBODY)
        if "team" in one:
            team = word(index, one["team"])
            team = WAITING if team < 0 else min(team, NOBODY)
        if "base" in one:
            team = teams.get(word(index, one["base"]), NOBODY)
        places[index] = len(units)
        units.append({
            "kind": KINDS.index(one["kind"]), "class": moby["class_id"], "team": team, "node": of_node.get(index, -1),
            **{k: round(moby[k], 3) for k in "xyz"}, "yaw": round(moby["rz"], 4), "scale": round(moby["scale"], 3),
            **{k: round(value(index, one[k]) * says["siege"]["strength"], 3) if k in one else 0 for k in ("health", "damage")},
            **{k: value(index, one[k]) if k in one else 0 for k in ("range", "vehicles")},
            "path": word(index, one["path"]) if "path" in one else -1,
            "other": word(index, one["other"]) if "other" in one else -1,
        })

    for unit in units:
        unit["other"] = places.get(unit["other"], -1)
    # The pad in the room under a base is known by the one it leads to, which is the base's.
    for unit in units:
        if unit["other"] >= 0 and unit["team"] == NOBODY:
            unit |= {"team": units[unit["other"]]["team"], "kind": KINDS.index("exit")}
    return {"nodes": [[one[k] for k in NODE_FIELDS] for one in stations],
            "units": [[unit[k] for k in FIELDS] for unit in units]}


def with_numbers(siege: dict | None, given: dict[int, int]) -> None:
    """Has the units of SIEGE name their classes by the numbers that the mount GIVES them, 0 for one without."""
    for unit in siege["units"] if siege else ():
        unit[FIELDS.index("class")] = given.get(unit[FIELDS.index("class")], 0)
