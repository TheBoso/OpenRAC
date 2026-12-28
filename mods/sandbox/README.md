# Sandbox

A spawn menu for Up Your Arsenal (PAL), after Garry's Mod's: open it on any planet and put in anybody and
anything of any level. A mod for OpenRAC.

- **Creatures**: every enemy, boss and Ranger the game has, in all their looks, as enemies, as friends, or
  calm. Enemies fight friends, on any planet.
- **Friends who follow you**: they walk and run after you, fight what is near, and come through the game's own
  teleport effect when you are too far away or they are stuck. They come along to the next planet, too.
- **Objects**: characters, vehicles, machines and crates of every level, standing or doing what they do at home.
- **Scenery**: the buildings, rocks and plants of every level, solid, to build with.
- **Weapons**: any weapon or gadget, at any level.
- **Planets**: jump to any of them.
- **Saves**: what you put in, as a scene to put back later, or to share as text.
- **Vehicles**: the hovership, the turboslider and the mounted turret, to drive on any planet.
- **Spawners**: places that keep making what you choose, as often and as many as you say.
- **Play as** Clank or giant Clank, on any planet.

## Install

It needs an OpenRAC with mod interface **1.43** that has `moby_spawn_from`, and your own PAL disc. Add the
mod's `.zip` on the launcher's Mods page (or drop it there) and turn **Mods** on. It gets on with Annihilation
Creator from its version 0.9.5: the menu stays shut while the editor is open.

## Play

| Key | |
|---|---|
| **Q** | the spawn menu: hold it to have it while it is down, tap it to leave it open |
| **F1** | the menu, ready to search |
| **C** | pick things up: hold it to point at what is there |
| **Z** | undo |
| **L3** (pad) | the menu; from there Circle picks things up |

All of them can be changed in the mod's settings.

### The menu

Click something and it is put where you look. Or drag it out of the menu to where you want it. Right click
it for more: as a friend, as a statue, ten of them, twice as big, and to have it among your favourites. The
tabs are at the top, the kinds and planets on the left. You can walk about while it is open.

On the right is how new ones are to be: whose side they are on ("Usual" has Rangers as friends and the rest
as enemies), their size, health and damage, and how many at once. Below it, the world: nothing hurts you,
endless ammo, everybody stops, slow motion. At the bottom, undo and clearing up.

### Playing as somebody else

On the **Utilities** tab, under **Play as**, click **Clank** or **Giant Clank**, and you are him where you stand; click **Ratchet** to be
yourself again. You stay who you are when you die and when you travel.

| Who | What he can do |
|---|---|
| Ratchet | All you have |
| Clank | His fists. He takes four hits, whatever hits him. No weapons |
| Giant Clank | Square hits, Circle fires missiles, and Triangle a shot that you hold to charge. He takes twelve times what Ratchet does. No weapons |

It has to wait while you swim, hang, ride or fall. Where the game itself has you as somebody else (Holostar Studios
as Clank, the Vid-Comics) you stay that one.

### Vehicles

On the **Utilities** tab, under **Vehicles**. They stand where you put them until you get in.

| What | Get in | Drive | Fire | Get out |
|---|---|---|---|---|
| Hovership | Triangle, beside it | Move to fly, look to turn, Cross for up and Square for down | R1 or Circle | Triangle |
| Turboslider | Triangle, beside it | Move, or Cross and Square; L1 hops | R1 or Circle | Triangle |
| Mounted turret | Step onto it | Look to aim | Circle | Triangle |

A left click fires as well. Each has its own health, which the game shows at the top.

### Spawners

On the **Utilities** tab, under **Spawners of**, choose what it is to make: a creature, an object or a crate. Click it and
the spawner is put where you look, or drag it there. Set it up on the right:

| | |
|---|---|
| **One every** | The seconds from one to the next |
| **At most at a time** | It waits while this many of them are there |
| **Together** | How many come at once |
| **In all** | It stops after this many, or never: **No end** |
| **How far round it** | They come up somewhere this near |
| **While I am within** | It works only while you are this near, or **Always** |
| **It is on**, **It can be seen** | To stop it for a while, and to hide its pad |

"What they make", below that, is whose side they are on, their size, health and damage.

Hold C and right click one to change it, turn it on or off, or take away what it made. Spawners are saved with
a scene, what they made is not.

### Following

Turn on **Friends follow me** before you put them in, or right click one and choose **As a friend who follows
me**. One that is there already: hold C, right click it, **Have it follow me** or **Have it stay here**.

Those that fight walk to you by themselves. Turrets, vehicles and those with no legs of their own only
teleport. They wait while you are in the air, and stay behind where there is no ground beside you.

### Picking things up

Hold C and drag. The wheel turns it, Shift and the wheel lift it, Ctrl and the wheel change its size. The level's own
crates, enemies and machines can be picked up too. Right click for the rest: take it away, freeze it, another
one, change its side, bring it here, go to it.

## Good to know

- Some creatures only stand there: they are parts of something bigger, or wait for something only their own
  planet has. The menu says so.
- What you put in is gone when you leave the planet, but for friends who follow you. When you die it is put
  back. Save it as a scene to keep it.
- There is room for 300 things. The game draws and moves all of them: many big ones slow it down.
- After about 250 different kinds in one visit a planet has no room for new ones. Travel, there or
  elsewhere, and it has.
- On Rilgar, Aridia, Kerwan Rangers, Tyhrranosis Rangers and Final Boss the game may open its own list of
  missions as you arrive. Take one, or leave the list; then the menu opens.
- Falling platforms and fire work in Annihilation Nation only.

## For other games

[HOW_IT_WAS_MADE.md](HOW_IT_WAS_MADE.md) says how it was built and tested, what went wrong on the way, and what the
other games' ports have and lack for one like it.

## Build

It shares the sources of [Annihilation Creator](../annihilation-creator), which has to be beside it.

    cmake -S mods/sandbox -B build/sandbox -G Ninja
    cmake --build build/sandbox
    python sdk/tools/package_mod.py build/sandbox/package/sandbox

With `-DSANDBOX_BUILD_TESTS=ON`, `ctest` runs the tests that need no game. No game data is in the mod: the
pictures in the menu are made from your own disc's as you scroll.
