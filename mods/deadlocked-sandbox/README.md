# Sandbox for Deadlocked

A spawn menu for Ratchet: Deadlocked (NTSC-U), inspired by Garry's Mod: open it on any planet or multiplayer map and
spawn anything from any planet. A mod for OpenRAC. Up Your Arsenal has [one of its own](../sandbox).

- **Creatures**: enemies and their stronger variants, ghosts, all five bosses, turrets and Combat Bots, as enemies,
  allies or neutral. Enemies fight allies, on any planet.
- **Followers**: allies that follow you, fight nearby enemies, and teleport to you when they are too far away or
  stuck. They come with you to the next planet, too.
- **Vehicles**: the Puma, the Hoverbike, the Landstalker and the Hovership to drive, and the
  Hover Turret to fire.
- **Objects**: characters, machines, ships, crates and pickups from every planet. The Dropship flies and
  fires its missiles, as an enemy or an ally.
- **Other games**: with a game of yours mounted, its creatures and things, under **By game**. So far Up Your Arsenal;
  most of its creatures only stand there.
- **Scenery**: buildings, rocks and plants from every planet, with collision, to build with.
- **Weapons**: any weapon at any level, and every Alpha and Omega mod.
- **Planets**: travel to any of them, or go there and choose a mission.
- **Flat map**: a wide empty floor to try things on, under **Planets**. Choose it again to leave. With **Start on the flat map** on,
  a game started straight on a level (`OPENRAC_DIRECT=1`, `--level 4`) begins there.
- **Saves**: save what you spawned as a scene, load it later, or share it as text.
- **Spawners**: spawn points with a faction, an interval, a maximum alive, a total limit and more.
- **Warfare**: a list of NPCs with factions and weights that keep spawning around you and fight.
- **Chaos**: every creature attacks every other creature, and you.
- **Disable all AI**, **god mode**, **infinite ammo** and **game speed**.

## Install

It needs an OpenRAC with mod interface **1.44** whose Deadlocked answers `moby_spawn_from`, and your own NTSC-U disc.
Add the mod's `.zip` on the launcher's Mods page (or drop it there) and turn **Mods** on.

## Campaign and multiplayer

In the campaign it works on every planet. In multiplayer it works in **Local Play**, also for one player: choose
Multiplayer, Local Play, a game type and a map, and start the match.

It does not work online. OpenRAC keeps mods that change the game out of online matches, so that everybody there has
the same game.

| | Campaign | Local match |
|---|---|---|
| Creatures, objects, scenery, weapons, scenes, spawners, Warfare, Chaos | Yes | Yes |
| Vehicles | Where the planet supports them, see below | All four, on every map |
| Travel to another planet | Yes | No, leave the match first |

## Play

| Key | |
|---|---|
| **Q** | Spawn menu: hold to show it, tap to keep it open |
| **F1** | Spawn menu with the search box active |
| **C** | Grab mode: hold to select and move objects |
| **Z** | Undo |
| **L3** (pad) | Spawn menu; from there Circle starts grab mode |

All of them can be changed in the mod's settings. While one of the game's own message boxes is open, close that first.

### The menu

Click an item to spawn it where you look, or drag it out of the menu to place it. Right click it for more options:
as an ally, as a follower, with AI disabled, ten at once, at double size, or add it to your favourites. The tabs are
at the top, the categories and planets on the left. You can walk around while the menu is open.

Creatures appear with the game's own blue glow, like the enemies a mission sends out. Those you spawn while the menu
covers the screen appear when you close it.

The panel on the right has the spawn settings: faction ("Default" makes Combat Bots allies and the rest enemies),
size, health, damage and amount. Below it are the world settings, and at the bottom undo and the remove buttons.

On the **Weapons** tab, click a weapon to get it, or right click it to choose its level. Mods are fitted to the weapon
in your hand.

On the **Planets** tab, click a planet to travel there. Right click it and choose **Travel and choose a mission** for
the game's own list of its missions.

### Vehicles

On the **Utilities** tab, under **Vehicles**. **Triangle** beside one gets you in, and out again.

| Vehicle | Planets | Controls |
|---|---|---|
| Puma | Sarathos Swamp, Maraxus Prison | R1: guns, L1: turret |
| Hoverbike | Catacrom Graveyard, Sarathos Swamp, Torval Ruins | R1: guns, L1 or Cross: jump, L2 and R2: strafe |
| Landstalker (Vehicle) | All but Valix Lighthouse | R1: guns, hold L1: mortars, Cross: jump, L2 and R2: sidestep |
| Hovership | Dark Cathedral, Valix Lighthouse, Tempus Station, Ghost Station | R1: guns, hold L1 and let go: missiles, R2 and L2: up and down |
| Manned Turret | The multiplayer maps | R1: guns |

A vehicle is driven by its planet's own code, and the other planets do not have it. The menu marks those "Not here".

### Spawners

On the **Utilities** tab, under **Spawner**, choose what to spawn. Click it to place the spawner where you look, or
drag it there. The settings are on the right:

| Setting | |
|---|---|
| **Faction** | Whether what it spawns is an **Enemy**, an **Ally** or **Neutral** |
| **Spawn interval** | Seconds between spawns |
| **Max alive** | It waits while this many are alive |
| **Per spawn** | How many spawn at once |
| **Total limit** | It stops after this many, or **Unlimited** |
| **Spawn radius** | How far from the spawner they appear |
| **Activation range** | It only works while you are this close, or **Always** |
| **Enabled**, **Show pad** | Turns it off, and hides its pad |

Hold C and right click a spawner to edit, enable or disable, duplicate or delete it, or to remove what it spawned.
Spawners are saved with a scene, what they spawned is not.

### Warfare

On the **Utilities** tab, under **Warfare**, make a list of NPCs: open a category at the top and click the ones to
add. Under **NPC list**, each has a faction and a weight, which is how often it is chosen. Then turn on **Enabled**.

They only spawn on ground that can be reached on foot from where you stand. "No room within this radius" means that
there is no such ground there. NPCs you leave far behind are removed, and new ones spawn near you. Turning
**Enabled** off removes everything Warfare spawned. The list is saved in `warfare.json`, beside the scenes. It is
never enabled when you start the game.

### Grab mode

Hold C and drag to move an object. The wheel rotates it, Shift + wheel raises or lowers it, Ctrl + wheel scales it.
Right click for the options: delete, disable AI, duplicate, change faction, bring to me, teleport to.

## Good to know

- A boss fights around the place where you spawn it, and follows when you go further than that. The screen has room
  for one boss's health: with several, it shows one of them.
- One Robot Zombie in ten has no head, as in the game.
- Some enemies come in variants, as the game's missions send them out: the DZ Striker with a jetpack, a rifle, a rocket
  launcher or Blade Balls to throw, the Executioner with grenades, the Tremor in armour, and the Leviathan in armour,
  as one that waits in the ground and comes up once its enemy is some way off, or as the king of them.
- Gleeman Vox drops **Spider Bots** and sends **Vox's Drones** in his fight, and you can spawn both without him.
- There are three Landstalkers: the **Landstalker** under Enemies walks and fights, the **Landstalker Turret** is its
  gun on a base, and the **Landstalker (Vehicle)** is empty until you drive it.
- The Pincer Ray cannot be seen, and the cameras do not attack.
- On the game's radar allies are green and enemies red, Combat Bots too.
- A Combat Bot shows the game's squad orders while it is near.
- Everything you spawned is removed when you leave the planet, except followers. When you die it stays. Save it as a
  scene to keep it.
- The object limit is 300. Many large objects slow the game down.

## Build

    cmake -S mods/deadlocked-sandbox -B build/deadlocked-sandbox -G Ninja
    cmake --build build/deadlocked-sandbox
    python sdk/tools/package_mod.py build/deadlocked-sandbox/package/deadlocked_sandbox

With `-DSANDBOX_BUILD_TESTS=ON`, `ctest` runs the tests that need no game. No game data is in the mod: the pictures in
the menu are made from your own disc's as you scroll. `src/classes.inc` is made by `tools/catalogue.py` of
`tools/names.txt`: a class's number, kind and name, and which planets have it.
