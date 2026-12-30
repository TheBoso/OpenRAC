# Sandbox

A spawn menu for Up Your Arsenal (PAL), inspired by Garry's Mod: open it on any planet and spawn anything
from any level. A mod for OpenRAC.

- **Creatures**: every enemy, boss and Ranger in the game, with all their looks, as enemies, allies or
  neutral. Enemies fight allies, on any planet.
- **Multiplayer creatures**: roller balls, shock droids and their spawners, squad battledrones and the three teams'
  Rangers, on any planet.
- **Ranger Turret**: a mounted turret with a Galactic Ranger at it, as an ally or an enemy, on any planet.
- **Followers**: allies that follow you, fight nearby enemies, and teleport to you when they are too far away
  or stuck. They come with you to the next planet, too.
- **Objects**: characters, vehicles, machines and crates from every level, active or inactive.
- **Scenery**: buildings, rocks and plants from every level, with collision, to build with.
- **Weapons**: any weapon or gadget, at any level.
- **Planets**: travel to any of them.
- **Saves**: save what you spawned as a scene, load it later, or share it as text.
- **Vehicles**: the hovership, the turboslider and the mounted turret, on any planet.
- **Spawners**: spawn points with a faction, an interval, a maximum alive, a total limit and more.
- **Warfare**: a list of NPCs with factions and weights that keep spawning around you and fight.
- **Chaos**: every creature attacks every other creature, and you.
- **Disable all AI**: every creature stops thinking.
- **Play as** Clank or Giant Clank, on any planet.
- **Roguelike Mode**: lose everything, land on a random planet, loot, upgrade, beat the boss, travel on.

## Install

It needs an OpenRAC with mod interface **1.43** that has `moby_fight_all`, and your own PAL disc.
Roguelike Mode also needs `on_moby_hit` and `card_filter` for Up Your Arsenal. Add the
mod's `.zip` on the launcher's Mods page (or drop it there) and turn **Mods** on. It gets on with Annihilation
Creator from its version 0.9.5: the menu stays shut while the editor is open.

## Play

| Key | |
|---|---|
| **Q** | Spawn menu: hold to show it, tap to keep it open |
| **F1** | Spawn menu with the search box active |
| **C** | Grab mode: hold to select and move objects |
| **Z** | Undo |
| **L3** (pad) | Spawn menu; from there Circle starts grab mode |

All of them can be changed in the mod's settings.

### The menu

Click an item to spawn it where you look, or drag it out of the menu to place it. Right click it for more
options: as an ally, with AI disabled, ten at once, at double size, or add it to your favourites. The tabs are
at the top, the categories and planets on the left. You can walk around while the menu is open.

The panel on the right has the spawn settings: faction ("Default" makes Rangers allies and the rest enemies),
size, health, damage and amount. Allies never attack you: with no enemy near they wait. Bosses can be allies too.
Below it are the world settings: god mode, infinite ammo, disable all
AI, chaos and game speed. At the bottom are undo and the remove buttons.

### Utilities

The **Utilities** tab has a list of tools on the left. Click one to open it:

| Tool | |
|---|---|
| **Spawner** | Place spawn points |
| **Warfare** | NPCs spawn around you and fight |
| **Chaos** | Every creature attacks every other creature |
| **Disable AI** | Every creature stops thinking |
| **Vehicles** | Hovership, turboslider, mounted turret |
| **Play as** | Ratchet, Clank or Giant Clank |
| **Roguelike Mode** | A run over random planets, with items, upgrades and bosses |

### Playing as another character

On the **Utilities** tab, under **Play as**, click **Clank** or **Giant Clank**, and you switch on the spot; click **Ratchet** to
switch back. Your choice is kept when you die and when you travel.

| Character | Abilities |
|---|---|
| Ratchet | All your weapons and gadgets |
| Clank | Melee only. Dies after four hits. No weapons |
| Giant Clank | Square: melee, Circle: missiles, Triangle: charged shot (hold). 12x Ratchet's health. No weapons |

You cannot switch while you swim, hang, ride or fall, or in levels where the game sets your character (Holostar
Studios, the Vid-Comics).

### Vehicles

On the **Utilities** tab, under **Vehicles**. They stay where you spawn them until you get in.

| Vehicle | Enter | Controls | Fire | Exit |
|---|---|---|---|---|
| Hovership | Triangle, beside it | Move to fly, look to turn, Cross for up and Square for down | R1 or Circle | Triangle |
| Turboslider | Triangle, beside it | Move, or Cross and Square; L1 hops | R1 or Circle | Triangle |
| Mounted turret | Step onto it | Look to aim | Circle | Triangle |

A left click fires as well. Each has its own health, which the game shows at the top.

### Ranger Turret

The mounted turret with a Galactic Ranger at it, as in the Marcadia missions. On the **Creatures** tab, under
**Allies**. It is an ally by default and shoots enemies within 60 units that it has a clear line to. As an enemy its
Ranger is red, and it shoots you and your allies. It does not walk: as a follower, it teleports to you. You cannot
get in; for that, spawn the one under Vehicles.

### Multiplayer creatures

On the **Creatures** tab, under **Multiplayer**. They have the health, damage, speed and range they have in
multiplayer. All factions, spawn settings and utilities work with them.

| Creature | Default faction | |
|---|---|---|
| Roller Ball | Enemy | Rolls at the nearest target and explodes. Explodes by itself after about five seconds |
| Roller Ball Spawner | Enemy | Makes one roller ball at a time. Can be destroyed |
| Shock Droid | Enemy | Patrols, charges and fires one bolt from close up, then retreats |
| Shock Droid Spawner | Enemy | Walks around and makes up to six shock droids. Can be destroyed |
| Squad Battledrone | Ally | Stand beside it and press **Triangle** to add it to your squad |
| Ranger, Blue | Ally | |
| Ranger, Red | Enemy | |
| Ranger, Neutral | Enemy | Attacks everyone: you, your allies and the other enemies |

A squad battledrone flies behind you, attacks enemies within 43 metres and comes with you to the next planet.
Any number can join. To dismiss one, hold C, right click it and choose **Stop following me**.

### Spawners

On the **Utilities** tab, under **Spawner**, choose what to spawn: a creature, an object or a crate. Click it to
place the spawner where you look, or drag it there. The settings are on the right:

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

The spawn settings below that are the size, health and damage of what it spawns.

Hold C and right click a spawner to edit, enable or disable, duplicate or delete it, or to remove what it
spawned. Spawners are saved with a scene, what they spawned is not.

### Warfare

On the **Utilities** tab, under **Warfare**, make a list of NPCs: open **Enemies**, **Bosses**, **Allies** or
**Multiplayer** at the top and click the ones to add. Under **NPC list**, each has a faction and a weight. The
weight is how often it is chosen; the percentage beside it is its chance. Then turn on **Enabled**.

| Setting | |
|---|---|
| **Max alive** | No more than this many are alive at once |
| **Spawn interval** | Seconds between spawns |
| **Per spawn** | How many spawn at once |
| **Min radius**, **Max radius** | How far from you they spawn |

They only spawn on ground that can be reached on foot from where you stand: not in water or lava, not on steep
slopes, not over a drop and not behind walls. "No room within this radius" means that there is no such ground
there. NPCs you leave far behind are removed, and new ones spawn near you.

Turning **Enabled** off removes everything Warfare spawned. So does **Remove all**. The list and the settings are
saved in `warfare.json`, beside the scenes. It is never enabled when you start the game.

### Chaos and Disable all AI

Both are also in the panel on the right of the other tabs, under **World**.

**Chaos** makes every creature ignore factions: enemies attack enemies, allies attack allies, and all of them
attack you. It works on the planet's own creatures and on those you spawned. Turn it off and the factions apply
again.

**Disable all AI** stops every creature where it stands. They can still be damaged. Turn it off and they carry on.

### Roguelike Mode

On the **Utilities** tab, open **Roguelike Mode**, choose a difficulty and a kit, and press **Start run**. You lose
all weapons and gadgets and are sent to a random planet. On each planet:

1. Fight, and collect bolts. Enemies keep coming, and get stronger the longer the run lasts: the bar at the top
   right shows the difficulty.
2. Spend the bolts. Stand beside something and press **R** (Triangle):

   | | |
   |---|---|
   | **Chest**, **Large chest**, **Legendary chest** | An item. The dearer the chest, the better |
   | **Weapon crate** | Choose one of three: a new weapon, or an upgrade of one you have |
   | **Gadget crate** | A gadget, for **G** (R3) |
   | **Cursed chest** | A strong item with a price of its own. No bolts |
   | **Slot machine** | Pay, and perhaps win an item |
   | **Blood bank** | 40% of your health for bolts |
   | **Ally beacon** | An ally for the rest of the planet |
   | **Combat challenge** | Defeat a wave for an item |
   | **Trophy of the mountain** | One more boss, and one more item |

3. Find the **Teleporter** and start it. The boss comes. Beat it, and stay within the circle until the
   teleporter is charged.
4. Choose your reward and travel on. Items and weapons stay with you.

Clear 5 planets to win: Doctor Nefarious waits on the fifth. Then finish the run, or continue for as long as you
last. When you die, the run is over.

**No two runs are the same.** The planet, its enemies, the boss, where everything stands, what the chests hold and the
planet's twist (Horde, Volatile, Double trouble and more) are different each time. There are 44 items, which add up
without a limit, 6 gadgets, 7 kits and 18 challenges that unlock more of them. Winning on Hard unlocks
**Overcharge**, eight more steps of difficulty.

- **Seed**: Random is a new run each time. Daily is the same run for everybody that day. Custom takes a seed that
  somebody gave you.
- **Elites** glow. Blazing ones burn, Frozen ones slow you, Charged ones discharge, Vampiric ones heal, and Omega
  ones do it all.
- A red circle on the ground is where a shell lands. Leave it.
- Tap **Q** (L3) during a run to see your items and weapons, or to abandon the run.
- Your own weapons, bolts, health and experience are put aside before the run and given back after it. The game
  does not save during a run, so closing it in the middle leaves your save as it was before.
- The rest of the menu is not available during a run.
- Unlocks and records are saved in `roguelike.json`, beside the scenes.

### Followers

Turn on **Allies follow me** before you spawn them, or right click one in the menu and choose **Spawn as
follower**. For one that is already there: hold C, right click it, **Follow me** or **Stop following me**.

Those that can walk do so. Turrets, vehicles and creatures without legs only teleport. They wait while you are
in the air, and stay behind where there is no ground beside you.

### Grab mode

Hold C and drag to move an object. The wheel rotates it, Shift + wheel raises or lowers it, Ctrl + wheel scales
it. The level's own crates, enemies and machines can be moved too. Right click for the options: delete,
freeze, duplicate, change faction, bring to me, teleport to.

## Good to know

- Some creatures have no AI: they are parts of something bigger, or need something only their own planet has.
  The menu says so.
- Nothing from Qwark's Vid-Comics can be spawned: it only works in the Vid-Comics. Their scenery can.
- Everything you spawned is removed when you leave the planet, except followers. When you die it is respawned.
  Save it as a scene to keep it.
- The object limit is 300. Many large objects slow the game down.
- After about 250 different kinds in one visit a planet has no room for new ones. Travel to any planet to
  free it.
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

On a second Windows computer that has this repository and a play folder with its own disc, one command builds the
game and both mods and puts them there. It installs what is missing to build with first:

    python mods/sandbox/tools/build_and_install.py <play folder>

With `-DSANDBOX_BUILD_TESTS=ON`, `ctest` runs the tests that need no game. No game data is in the mod: the
pictures in the menu are made from your own disc's as you scroll.
