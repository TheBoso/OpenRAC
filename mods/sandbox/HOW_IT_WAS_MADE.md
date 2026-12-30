# How the sandbox was made

For whoever wants a spawn menu like this one in another of OpenRAC's games, people and AI assistants alike. It
says what the parts are, in what order to build them, what the engine has to be able to do, how all of it was
tested, and every trap that cost time. What the mod does for a player is in the [README](README.md).

Up Your Arsenal PAL is the game here. Addresses, class numbers and struct offsets are its own: **never copy one
into another game**. The method carries over, and so do most of the files.

## Contents

1. [The idea in one page](#1-the-idea-in-one-page)
2. [What it needs from OpenRAC, and which game has it](#2-what-it-needs-from-openrac-and-which-game-has-it)
3. [The order to build it in](#3-the-order-to-build-it-in)
4. [The files](#4-the-files)
5. [The engine: a class of another level](#5-the-engine-a-class-of-another-level)
6. [The catalogue: what there is to spawn](#6-the-catalogue-what-there-is-to-spawn)
7. [The menu](#7-the-menu)
8. [Making something and having it work](#8-making-something-and-having-it-work)
9. [Taking it away again](#9-taking-it-away-again)
10. [Picking things up](#10-picking-things-up)
11. [Friends who follow](#11-friends-who-follow)
12. [Travel, death and scenes](#12-travel-death-and-scenes)
13. [Testing without a window](#13-testing-without-a-window)
14. [Traps, by what you see](#14-traps-by-what-you-see)
15. [Plans for the other games](#15-plans-for-the-other-games)
16. [Rules that are not up for debate](#16-rules-that-are-not-up-for-debate)

## 1. The idea in one page

The console game loads one level at a time. A level is a **program** (an overlay with its own copy of the shared
code, and the code of its own creatures) and **data** (models, textures, placements). A creature, called a moby,
belongs to a **class**. Level A's program does not have level B's classes: no model, no code.

So a sandbox is four problems, and only the first is hard:

| Problem | Answer |
|---|---|
| Put a class of level B into level A, alive | The port reads B's data from the player's disc, registers the class in A, and for each update of that moby swaps B's program in and out again |
| Know what there is, by name | A table made once by a tool from the class tables on the disc, with names written by hand |
| A menu that feels like Garry's Mod | Drawn by the mod over the game, with the game's own font and colours |
| Everything around it | Undo, scenes, following, picking up, travel: plain work on top of the first three |

Split along the same line. What needs the game is thin and what does not is testable on its own:

```
 no game, plain C++, host tests          the running game
 ------------------------------          ----------------
 shelf    what is on each page           mod       keys, pad, frame, orders
 spawnmenu the menu: hands in,           toybox    makes, runs and removes things
          orders and a slate out         follow    friends who come along
 slate    a list of things to draw       hand      picking up
 toy      what a thing is, scenes        armoury   weapons and ammo
 letters  the game's font                brush     paints a slate
 figure   a model to a picture           portraits pictures, on a thread
 folder   files                          -> openrac.h -> the port -> the game
```

`SpawnMenu` never touches the game. It gets `Hands` (pointer, buttons, wheel, typed letters, pad steps) and
`Facts`, writes a `Slate`, and returns `Order`s ("put this", "travel to 4"). `mod.cpp` carries the orders out.
Keep that split: it is why the menu could be tested with random input in a second, with no game running.

## 2. What it needs from OpenRAC, and which game has it

From [sdk/docs/reference/by-area.md](../../sdk/docs/reference/by-area.md), which says it for every call. Look
there again before you start: this is as of mod interface 1.43.

**In all three games**: `on_tick_boundary`, `on_pad`, `on_overlay`, `input`, `capture_mouse`, `overlay_image_create`,
`hero_pose`, `play_status`, `play_travel`, `time_stretch`, `moby_kill`, `moby_set_joints`, `moby_joint_position`,
`prop_create`, `prop_pose`, `guest_block`, `levels_folder`, `clipboard_set`, `bolts`, `data_dir`, `memory`.
That is the menu, the pictures, the planets, the saves and solid props. **All of that ports without engine work.**

**Not everywhere**:

| Call | rac1 | rac2 | rac3 | What to do without it |
|---|---|---|---|---|
| `moby_spawn_from` | no | no | PAL | The big one: [section 5](#5-the-engine-a-class-of-another-level) |
| `moby_damage_set` | no | no | PAL | Leave the damage slider out at first |
| `moby_maker` | no | no | PAL | Comes nearly free with `moby_spawn_from`: note whose update runs while a moby is made |
| `moby_follow` | no | no | PAL | Teleport only, until creatures can be sent somewhere |
| `level_block` | part | part | yes | Needed for solid scenery and for imported classes' data |
| `camera_view` | yes | no | yes | Needed to put things where the player looks. rac2 needs it first |
| `hero_place` | yes | no | no | rac3 calls the game's own `hero_teleport` instead |
| `moby_spawn` | yes | yes | part | Makes a class **the level has**, driven by the mod, not alive by itself |
| `moby_spawn_live` | no | yes | no | rac2's shots, run by the game |
| `moby_copy` | part | yes | part | rac2: a second one of an enemy the level placed, alive |
| `hero_body_set` | no | no | PAL | Leave "play as" out: [section 12](#12-travel-death-and-scenes) says what it took |
| `collision_line` | yes | part | part | Where the pointer meets the ground. rac3 calls the game's own `coll_line` |

A call can exist in the header and do nothing in your game. `hero_place` was used here for "Go to it" and answered
"no" every time on rac3; nobody noticed until somebody checked the column. **List every SDK call your mod makes
and look each one up for your game.** A regular expression over `mod_.name(` and `by-area.md` does it.

## 3. The order to build it in

Each step gives something to look at. Do not build the menu's last ten features before step 4 works.

1. **Branch, and an empty mod** that loads and logs. Start from [sdk/template](../../sdk/template).
2. **A way to drive the game with no window** ([section 13](#13-testing-without-a-window)). Do this second, not
   last: every step after it leans on it.
3. **Spawn one known class of the loaded level** at the hero's feet on a key press. Take it away again. This finds
   the moby struct, the list and its end, the state byte that means dead, and the collision query.
4. **Spawn one class of another level.** By far the biggest step if the port cannot do it yet. Without it, go on with
   what the level has: the rest of the list still holds.
5. **The catalogue tool**, so that you have names and not numbers.
6. **The menu**, with tiles that have no pictures yet. Host test at once.
7. **Undo, remove all, and "what did it make".** Before you spawn everything, be able to clean up.
8. **The survey**: a script that spawns every single entry, one after another, and writes down what happened. It
   finds most of the bugs in this document. Run it again after each engine change.
9. **Pictures, weapons, planets, scenes, picking up, following**, in any order.
10. **Travel to every level**, with things spawned and a friend that follows. Finds what a level start breaks.

## 4. The files

`src/` here, and what is shared from [../annihilation-creator/src](../annihilation-creator/src) (the CMakeLists has
the list).

| File | What it is | To another game |
|---|---|---|
| `spawnmenu.*`, `slate.hpp` | The whole menu. No game, no SDK | Take it as it is; change the colours |
| `shelf.*` | Pages, kinds, search, favourites | As it is, with your catalogue behind it |
| `toy.*`, `folder.*` | What a thing is, its code (`one5821:4`), scenes as JSON, files | As it is, with your kinds of pieces |
| `portraits.*` | Makes pictures on a thread, keeps 180 of them | As it is |
| `figure.*` | Poses a skinned `.glb` and draws it to a picture | As it is where the levels are extracted as `.glb` |
| `brush.*` | Paints a slate through the overlay | As it is |
| `letters.*` | Reads the game's font out of its memory | The idea; the layout of the font is per game |
| `mod.cpp` | Keys, pad, mouse, the frame, orders | Mostly as it is |
| `hand.*` | Picking up, and the list on a right click | As it is |
| `toybox.*` | The heart: makes, runs and removes | The structure; every offset is per game |
| `spawner.cpp` | Places that go on making things | As it is |
| `war.*`, `warfare.cpp` | Warfare: the list, and who comes when | As it is; what no one can stand on is per game |
| `walk.*` | Where the player could walk to, for somebody to appear there | As it is |
| `rogue.*` | Roguelike Mode's rules: items, weapons, enemies, prices, luck, unlocks. No game, no SDK | As it is; the lists of weapons, enemies and planets are per game |
| `rogueview.*`, `roguepage.cpp` | What a run shows, and its page in the menu | As it is |
| `survey.*` | All the ground there is to walk on, for chests and enemies | As it is |
| `roguerun.*`, `summon.cpp` | A run in the running game | The structure; death, hits and travel are per game |
| `loadout.*` | Takes the player's things and gives them back | The idea; every address is per game |
| `chaos.cpp` | Everybody against everybody | The idea; the engine has to know it |
| `gunners.*` | The turret with a Ranger at it: his two halves, whom it shoots, its bolts | Per game, all of it |
| `follow.cpp` | Friends who come along | The structure; the fade effect is per game |
| `armoury.*` | Weapons, levels, ammo | The idea; tables are per game |
| `guise.*` | Who the player is, and being him again after a death or a trip | The structure; the hero's states are per game |
| shared: `catalogue`, `mobys_data.inc`, `tools/gen_mobys.py`, `tools/names.txt` | What there is | The tool's idea; the names are per game |
| shared: `shared.*`, `shared_data.inc`, `tools/gen_functions.py` | Where each level has the game's functions | The same idea |
| shared: `scenery`, `model`, `pixels`, `area` | Reads extracted levels, finds buildings and rocks in them, draws them | As it is |
| shared: `wake`, `bosses`, `turncoats`, `part` | What single classes need to work away from home | Per game, all of it |
| shared: `track` | Objects, building blocks and solid scenery | The structure |

In the port (all in `port/`): `game/rac3-pal/host/foreign_class.c` is the engine's half, with
`foreign_textures.*`, `runtime/guest.cpp` (program swap and finding the same global in two programs) and
`game/common/mod_api/world.cpp`.

### Names in every level

Each level's program has its own copy of the shared functions at another address. The mod keeps one enum
(`Shared::CollLine`) and a generated table: level, then the address of each. `tools/gen_functions.py` makes it
from the decomp's `config/levels/functions.tsv`. Data is easier: `relocate_level(level, address)` tells where the
loaded level has what level N has at an address. Both answer 0 where a level has none: **check for null each
time**. Levels leave out what they do not use.

Use the decomp first, always. Search it for the thing you want ("teleport_fade_start") before reading memory.

## 5. The engine: a class of another level

The header comment of
[foreign_class.c](../../port/game/rac3-pal/host/foreign_class.c) is the best description. In short, a class needs:

| What | Where it comes from |
|---|---|
| Its data (model, skeleton, animations) | The other level's core data on the disc, by its class table. Copied to memory the port adds past the console's own, and registered in the loaded level's class tables |
| Its update | The other level's program. A stand-in is put in the class's update slot. When the game calls it, the port swaps the other program in (`openrac_guest_foreign_enter`), runs the real update, and swaps back |
| Its settings (pvars) | The first placed moby of that class in the other level's gameplay file: placements of a class share a block of numbers. Everything in it that names another moby is cut |
| Its places (zones, paths, volumes) | The settings name them by number, and the numbers mean nothing here. For the call all of them are one **box** the caller gives |
| Its textures and particle sprites | Copied as they are first drawn |
| Its sounds | The other level's sound bank, loaded beside this one's |

Lessons, most expensive first:

**Find what is shared, exactly.** On a swap the engine's globals (hero, camera, moby list, damage queue) must be
carried to where the other program has them, and pointers in them moved. The port finds the pairs by reading both
programs' code side by side. A constant that looks like an address is a false pair, and a false pair overwrites
something unrelated: the bolt counter of one level was destroyed that way, and the game crashed a frame later in
code that had nothing to do with it. The rule that fixed it: `lui` with `addiu` forms an address, `lui` with `ori`
a number.

**Engine tables that sit at different places** per level (lights, targets, particles in use, draw lists) are
carried whole and their inner addresses written again after each swap. When something disappears or goes dark only
while an imported moby is there, look for a table you do not carry.

**A callback outlives the call.** A foreign update leaves function addresses behind: draw callbacks, particle
routines, "call me later". After the swap those addresses are other code. Each kind needs a stand-in that swaps in
again, or has to be freed when the program is left. The port notes every particle made during a foreign call.

**A class spawns classes** (its shot, its shield). `moby_init` is wrapped: a class that is not here is imported on
the spot, from the level that is running.

**Slots run out.** There are 240 for classes with a model, the level's own included. When they are full, the class that was asked
for longest ago and that no moby uses gives up its slot. One about to be used must not be taken: the last eight
asked for are safe.

**An enemy looks for a target through the level's own idea of sides.** For "friend" and "calm", the search
function is wrapped, and who is on which side is noted per moby, not per class.

**Someone has to be the hero.** An enemy that fights another enemy is written to look at the hero's position. For
its update the port stands its target in the hero's place, and puts the hero back after.

**A friend with nobody to fight still has a hero to look at.** Code that only knows the hero never asks for a target, so
the wrapped search does not help: as soon as no enemy is near, it goes for the player. So a friend is never shown the
real hero, from its first update on: with no enemy it gets "nobody", a copy of the hero's moby 1000 units away. Both the
hero's position and the pointer to his moby have to be changed. The arena's own enemies do not wait even then, because
at home somebody is always there; those are held in their idle animation until an enemy comes.

**The loaded level's own classes** are a case of their own: they run natively, so nothing swaps in the box for
them. They need the same places put in and out around their update.

**An imported moby must not touch the save or the story.** Its unique id is -1, death counters are put back,
cutscene starts are ignored.

**Cost.** A swap takes about 0.3 ms. Dozens of mobys each swapping twice is a slideshow. Updates of one level's
mobys that follow each other in the list share one swap, and so do draw callbacks.

## 6. The catalogue: what there is to spawn

`tools/gen_mobys.py` reads every level's class table from the disc: a class is listed for a level when that level
has a **model** for it. The result is numbers and our own names, no game data, so it can be in the repository.

The names are `tools/names.txt`: class, kind, name, by hand, after looking at pictures. Kinds matter as much as
names, because the pages and the rules come from them: enemy, boss, character, vehicle, weapon, pickup, machine,
scenery, shot, **nothing to see**, and **another look of** an enemy. The tool refuses a class that has no name.

Render every model to a contact sheet and name from that. Do not guess from the number, and do not spawn them one
by one to see.

Things worth knowing per class, found by the survey and kept in small tables: hovers so high, needs waking, only
stands there, is two mobys, is a boss that needs an arena, brings its own weapon.

## 7. The menu

What was taken from Garry's Mod ([opening the spawn menu](https://wiki.facepunch.com/gmod/Opening_The_Spawnmenu),
[spawning props](https://wiki.facepunch.com/gmod/Spawning_Props), [its code](https://github.com/Facepunch/garrysmod)):

- **Hold Q and it is there, let go and it is gone.** A tap keeps it open. That needs a tick count: up to 11 ticks
  is a tap. While text is typed or something is dragged, letting go does not close it.
- Tabs on top, categories on the left, a grid of pictures, settings on the right, a search box.
- **Click** puts it where the player looks. **Drag** puts it where you drop it. **Right click** has the variants.
- **C** for the hand (the context menu), **Z** for undo, by group: ten at once are one undo.
- The game goes on, and the player can walk with the menu open.

What was learned:

- Lay it out on a picture 720 high and as wide as the game's own, and take the width from the overlay each frame.
  4:3, 16:9 and wider then need no code of their own, only a check that text fits. Test 4:3.
- Draw into a list (`Slate`) and paint later. The menu can then be tested by asking "where does it say Undo?" and
  clicking there.
- The clip (`within(top, foot)`) belongs to each mark, for scrolling.
- The game's own font makes it look like part of the game. It is in memory while a level runs: find the font
  table in the decomp, read the letters and their widths into one texture. Fall back to OpenRAC's letters where it
  is not found.
- Pad: arrows jump to the nearest thing that can be pointed at in that direction, from the list of zones of the
  last tick. The right stick moves a pointer. One implementation serves mouse and pad.
- The pad counts as in use only after 10 ticks with no key and no mouse, because the port reports keys bound to
  pad buttons as pad buttons.
- While the menu is open, clear the pad report before the game reads it, except the left stick. After it closes,
  swallow buttons until all are up, or the last click fires the weapon.
- The mouse belongs to the game during play. Free it while the menu is open (`capture_mouse(false)`) and give it
  back as it was before.

**Pictures** are the slow part. A thread reads the model from the levels OpenRAC extracted, poses it as it is
at rest, draws it in software, and hands over at most two a tick. What is
wanted is listed anew each tick from what is on screen, so scrolling past something does not hold up the rest. The port allows a limited number of images: the longest
unseen one goes.

At rest is mostly how the first sequence starts, and for one in three it is not: a turret is folded, a slug is on its
way, a scene's character has a T-pose. Those are in a table (`kRests` in `figure.cpp`). Draw every sequence of every
creature on one sheet, choose by eye, and look at the result once more. One without an animation of its own (another look
of somebody, a figure of a scene) stands as a class of the same build does: each of its joints takes the matrix of the
other's joint that is at the same place in the bind pose, so the number of joints need not be the same.

## 8. Making something and having it work

`Toybox::live` is the list of what one needs. In this order:

1. **Where.** From the camera through the pointer to the ground, then from slightly before the hit straight down,
   so that pointing at a wall puts it at the wall's foot. No ground: say so, do not spawn in the void.
2. **The box** it fights in, round where it was put, and flags for its side.
3. **A slot comes round again.** If one of your records has the slot you just got, that thing is dead: drop the
   record, or you will move somebody else later.
4. **Do not touch it before its first update.** A creature sets itself up in it. Health set earlier is
   overwritten. At a level's start that takes many ticks, so wait for the state to leave 0, not for a number.
5. **Wake it.** Many enemies wait at home for a trigger, a leader or a path. `wake.cpp` has a table: class, state
   to put it in, fields to set. Find them by reading the class's update in the decomp for what leaves its first
   state.
6. **Health**, through its damage record, and only if it has one.
7. **What some need more**: the other half (legs and torso are two mobys), the gun its own level gives it, a pilot,
   a crew, for a boss marks to fly between.
8. **Bounds.** Update its bounding ball once by hand, or it is not drawn and not picked until it moves.

A class that only works beside a script of its level is marked "only stands there" and put up as a figure. That is
better than one that is broken, and the menu says so. But read what it waits for before you give up on it. The Phoenix's
VR training bots were figures for a while: they start switched off, a spawner platform calls a function of theirs to send
them out, and the course's controller has to grant each attack. The port calls that function, with a stand-in controller
that always says yes (`k_pooled` in `foreign_class.c`), as it does for the arena's robots. That was all they needed.

Let each fight one that stands still, too. Some attacks are too short for that, since at home the player always moves:
the VR bot with the flame stopped 3.5 units away and its flame is 2 long (`step_in` in `wake.cpp`).

**Sides**: enemies are native. Friends need the search wrapped (section 5). "Calm" is an enemy that the hero is
nobody to. Friends are also entered in the game's list of who can be a target, each tick, or enemies ignore them.

**Light**: a level is lit in parts. A new moby takes the light of the nearest lit moby, or it is black or glowing.

**Freeze** is the update pointer set to 0 and kept. Three reasons can hold it (in hand, frozen itself, everybody
frozen) and it runs again when none is left. Check the class in the slot before you put a pointer back.

## 9. Taking it away again

Harder than it sounds, because **things make things**: shots, chain links, gear, dropped troops, health balls. The
creature's own death takes them away; `moby_kill` does not run that code.

- Know who made what. The port notes whose update was running at each `moby_init` (`moby_maker`). There are more
  ways to be made than an update: the arena's gladiators got their gear in a separate "send out" call, and stayed
  behind until that was noted too.
- Note it **every tick**, while the maker lives. Afterwards its slot is another's.
- Follow it through: what a made thing makes is yours too.
- Remove the made ones first, then the thing, its other half, its gun, and any running effect that would write to
  the slot later (the teleport fade does).
- One object can be two mobys. Keep an id on everything made for it and not one slot.

Test: count the mobys, spawn, wait, remove all, count again, for every entry. When a survey says "left behind",
first check that it is not a new one in the same slot.

## 10. Picking things up

Each moby has a bounding ball. The one whose middle the pointer is nearest to, relative to its size, wins; not the
nearest one, or a big invisible ball in front takes every click. Then ask the collision whether a wall is between,
starting a step in front of the eye: a scripted camera can stand inside a wall and nothing could be picked. Ask it
once, before looking at anybody, and leave out those whose ball begins behind the answer. Asked as far as a middle, the
ground hides everyone pointed at by the feet; asked only for the winner, one behind the wall wins and nobody is picked.

Skip mobys that are hidden, not drawn, the hero, or whose parent is the hero. Leave out classes with nothing to
see, and those that are worn or held: the backpack is a moby of its own whose parent is not the hero, and it could be
pulled off. The level's own can be picked up too, which people like most.

While it is carried its update is stopped and **its own collision is taken out of the ground query**, or it climbs
up the pointer's ray towards the camera. Moving means every part of it by the same amount, then its bounds.

## 11. Friends who follow

One with legs is asked to go to the hero as it would go for an enemy (`moby_follow`), and to fight again when it is
near or an enemy is near it. What it is sent after is a point 45 units past the hero on the same line, not the hero: sent
to him, it strikes as soon as it is in reach. Those that shoot from as far as they see only teleport, like everything else. Distances have gaps between "start" and "stop", or it
flickers between the two.

It teleports when it is too far, when it cannot walk and is quite far, or when it did not get anywhere in three
looks of a second each. The place: ground at the hero's height, a free line from his chest, nobody else there,
behind him first. Not while he is in the air.

The effect is the game's own teleport fade, found in the decomp. It was used as it is and then watched: it ends at
once when it finds nothing to put sparks on, and leaves the opacity and flags changed. So the mod sets the opacity
each tick, checks that it arrived, and puts back what the effect changed. **An effect of the game's assumes the
game's own callers. Read what it leaves behind.**

## 12. Travel, death and scenes

- `play_travel(level)` does the travelling. Compare `play_status().loads`, not the level number, to notice a new
  load: the same level can start again.
- **Forget everything at a load.** Every slot, address and picture of memory is void. What should come back is kept
  as "what and where" (`Stood`), never as a slot.
- **Wait** before you put anything in: 45 ticks of real play. The level places its own first.
- **Death is not always a load.** Here the hero gets up in a level that was reset with the same load count, and
  everything spawned was gone. Watch the health go from 0 to more.
- **Scenes can take your things out** (a take-off). Note that the game was not in play a moment ago before you
  decide that something died.
- Some levels start with something of their own: a mission menu, a skydive, a part played by somebody else. That is
  no bug of yours, but say it in the README.
- A scene file is codes, positions and settings. No slot, no address, nothing of the disc. Read it as if it came
  from an enemy: check each number, limit the count.

### Playing as somebody else

`hero_body_set` runs another level's hero code for the hero: the frame of the level that has Clank, on the hero of the
level you are in. The mod's part is small (`guise.cpp`): ask for the body, remember it, and ask again after a death or a
trip, since the body goes with the level.

- **Say no in time.** Only while he stands or walks by himself. Changed on a ledge, in the water or let down by a ship, the
  old state goes on in a body that has no such state. The mod reads the hero's state and has a range that is fine.
- **Some levels have him as somebody else.** Leave those alone. The body byte that is not zero and not yours says so.
- **There can be more than one copy of a frame.** Most levels share the text of `hero_tick`, but four share another
  and Florana has its own. Where only the common one was taken over, the new body did not move. Try **every** level.
- **Leaving is the hard part.** The code that gives Ratchet back runs in the body's program too: what you put in the way of
  the body's states must let this one through, or he stands with his arms out and cannot walk.
- **The body is also a thing in the world.** Its own level has a Clank who stands there, and the hero becomes him as he comes
  near. A Clank put in by a mod did the same, with the data of a level that was not loaded: a crash.

### Vehicles

A vehicle is an object with an update, so bringing one in is section 5 again. What is new is that its code reaches into
the hero, the camera and the HUD, and it runs in another level's program, where those are somebody else's.

- **The hero's parts.** To seat him the vehicle changes his state, and that sets his animation. His pose buffers and the
  springs on his joints lie at another address in each program. They go into the vehicle's program with him and out
  again, and so does each pointer to them, from his own moby, from Clank on his back and from what he holds. Left out, the
  next frame of the hero reads the other program's memory: a crash one frame later, in code that has nothing to do with it.
- **The camera.** Only the levels that place such a vehicle have its camera's code. So the level's camera goes on as it
  does, the vehicle's is run in its own program on a camera of ours, and its place is written over the level's after its
  frame. Put the level's own back before the next one, and ease between the two.
- **The HUD.** What the vehicle's code builds there is in a HUD that nobody draws, and some of it crashes. Note what it
  asks for, and do it in the loaded level. Look at what the vehicle shows **at home**: the turret has a bar of its own,
  not the hero's health. That was wrong here at first, and only somebody who knew the game saw it.
- **Take him out first.** One that is removed with the hero in it leaves him in a state that points at nothing.
- The mouse knew vehicles by where their settings are. Those of an import are in the port's memory.

### Spawners

`spawner.cpp`. A spawner is a thing like the others that has a `Spawning`: every how many seconds, how many at a time,
how many in all, how far round it, and how near the player has to be. What it makes is made by the same call as a click
in the menu, and knows its spawner's number (`Thing::from`). So the rest follows: count those, take them with the spawner
on an undo, leave them out of a save, and put only the spawner back after a death.

Time begins when there is room for one, not when one was made: a full spawner whose time has long run out would answer
each kill at once. Its pad is an object; its words over it can be pointed at, since what it made stands in front of the pad.

### A Ranger at a turret

At home a Ranger who is told to by the mission walks to the turret and gets on. His code and the mission's are one, and
only that level has them. So `gunners.cpp` keeps the turret's own code and makes up the rest:

- **The turret believes in a gunner.** It asks a moby for a target, by an index into the table of mobys. A block of
  ours, as long as a moby and lying at a whole number of mobys from the table, answers. The turret then aims, fires,
  takes hits and blows up by itself.
- **The Ranger is a picture.** Two mobys without an update or hits, in the pose that the mission's has, put on the
  turret's point 4 each tick. The numbers were measured on the mission's own.
- **Its two barrels shoot side by side**, at home at a crowd. At one enemy both went past. Each new bolt is sent from its
  barrel at the target.
- **As an enemy** it has to be told what hits it, since its code lets go of all that comes from the hero's side: the hit
  is changed in the queue before the turret reads it.
- A slot of the table that was another moby's a moment ago can still have hits waiting for it. A new turret died of them
  before they were cleared.

### Warfare, and ground to stand on

`war.hpp` is the list with no game in it: who, for whom, a weight, how many, how often, how near. `warfare.cpp` makes
one by the same call as a click in the menu, and notes that it is Warfare's (`Thing::war`): to take them all away when it
ends, to leave them out of a save, and to take away whoever is left far behind.

A random place around the player with a floor under it is not good enough: that floor may be the bottom of a pit, the sea,
or a roof. So `walk.cpp` looks for it as somebody on foot would: from the ground under the player in steps of 2 units to
the four sides, each with a floor no more than 1.8 higher or 2.2 lower and nothing solid in between. What it reaches is where
one can come from. On a small platform that is too little, and it looks again with leaps. It takes 48 steps a tick, so
nobody notices, and begins anew when the player has moved 5 units.

What a floor is made of is in the word before the place of the last hit (its low five bits), and the slope two vectors
after it. Water, lava, quicksand, slides, deep liquids and what hurts are no floor, nor is what lies near
`level_death_height`. Before somebody comes there has to be room over the head and floor on all four sides.

It was checked on eighteen levels with 50 at once and nobody thinking: none was in the water and none fell.

### Chaos

Sides are in the engine: who is in the list of targets for whom, and whose hits count. `moby_fight_all` is one call for
one moby: it looks for the nearest of all, and all hits on it and by it count. An enemy that only knows the hero gets
somebody else's place for the time of its update, in the hero's stead. `chaos.cpp` only calls it for each creature there
is, each time a new one comes, and takes it back at the end.

### Creatures of the multiplayer

What runs them in the multiplayer cannot be run in the campaign: a creature there is told what to do in messages
between consoles, walks the map's own paths and looks for players, not for enemies. So only the looks are the
game's. `annihilation-creator/src/online.cpp` is a small driver with the multiplayer's numbers, read from the
decomp, and the mobys come with no update function of their own. That works because the game goes on animating
such a moby, and because nearly all they need is a function that every level has:

| It needs | It comes from |
|---|---|
| Moves | `moby_anim_blend`; the key, the sequence and whether it has ended are bytes of the moby |
| Walls and floors | `coll_line` for ways and ground, `coll_sphere_push` to stay out of walls |
| Hits | `damage_queue_get`: OpenRAC sorts them by side before that |
| Shots | The campaign's Rangers' shot, and the bolt of the shock droids of Daxx, brought in with their own code |
| Sounds | `class_sound_play` with the creature's class |
| The upper half of a Ranger | A second moby, put on the first one's point 0 each tick, with a direction of its own |

Some things to know. A line to somebody ends on that somebody: a hit within reach of the middle is a clear view.
A bolt that is drawn as a curve needs some distance, so the droid stops before it fires. And what an explosion
leaves behind asks for its maker, so a dead one stays for 40 ticks, unseen.

A hit stays on a moby until its update has run. These have none, so one shot counted fifteen times until the driver
took it off (byte 0xA8). And the rule that the same attacker does nothing for 8 frames after a hit is in
`moby_hit_damage`, which each creature calls for itself: whoever drives one has to have it too. The multiplayer's
teams do not hurt each other; here that is a look through the 64 hits each tick.

The Rangers' teams are palettes of one class (byte 0x7E of the moby). OpenRAC read those for the level's own
classes only, and does it for imported ones now.

What teleports in is faded in by an effect that not every level has: the museum has none, and there it was never
seen. Look for a function in each level before you count on it, and say what happens where it is missing.

### Roguelike Mode

A run is Risk of Rain's idea in this game: everything the player has is put aside, and what he finds from then on adds
up without a limit, against enemies that grow with the time. It is in two halves. `rogue.cpp` is all the rules and
needs no game, so `rogue_test` can check it by the thousand. `roguerun.cpp` puts them
into the game.

**What makes each run another one** is all drawn from one seed: the planets, the five families enemies come from, the
bosses, the twists, the places, what each chest has. Each purpose has dice of its own, made from the seed, the planet's
number and the purpose. So one more shot fired does not change what the next chest holds, and a seed told to a friend is
the same run.

Things to know before you build it elsewhere:

- **The ground.** No level says where one can walk. `survey.cpp` starts where the hero stands and goes on in steps of
  2.5 metres, over what he can jump and only where the way back works too. What is placed on that is always reachable.
  A few levels start him on a small island of their own: then the places where the level's own creatures stand are tried, and
  the largest ground wins.
- **Everything is stripped, and the save has to be safe.** The game saves by itself, so a save in the middle of a run
  would keep the empty pockets. `card_filter` keeps every write away for as long as a run is on. That is the first thing to have.
- **The game's own display stays as it is.** Its health, bolts, ammo and experience bars are used, by writing what they
  read (`show_health`, `show_progress`), and only what the game has nothing for is drawn beside them. An own health bar
  in another place was tried and taken out again.
- **Damage.** The game's hits are left to happen, and `on_moby_hit` gives each one another number. A creature's own
  health is only a carrier for the run's. At its end it gets a real hit that kills it, so it dies as it always does.
- **The player's death.** The hook on taking damage keeps his real health up until the run says that he is dead. Then
  the game's own death runs, and `player.death_done` holds back the reload while the summary is read.
- **Everybody fights with what the game gave them.** Shells that the mod lobbed at the player, for those who could not
  reach him and for every boss, were tried and taken out again: they came from nowhere, and told him nothing about who
  he was fighting.
- **Bosses without their arena.** Some raise their own health as they start, for the arena, in a number of 16 bits. Give
  them theirs after that. Before, it ran over at some healths, and the boss fought on while nothing could hit it.
- **Bosses without their partner.** Scorpio and the Twins fight as a pair at home: at two and at one third of its health
  one jumps out of the fight, untouchable, until the other sends it back. Alone, nobody does, so the mod does. Look at
  what a boss waits for at each part of its fight, and fight it to its end, not only until it takes damage.
- **What outlives who made it.** A shell of the Twins looks at her again while it is in the air. She is never gone at
  home; here she is, and her memory was somebody else's by then: a crash. Such things go with her.
- **What a level does by itself**: missions, doors, scenes, ships that take the hero away. Each planet had to be
  tried by itself to see what comes.

Two bugs of OpenRAC itself were found by doing this again and again: a light that went out took a random list of the
memory with it, and a blast's flash left another level's fog. A mode that makes thousands of creatures is a good test
of an engine: run a planet twenty times, not once.

## 13. Testing without a window

The port can be driven from a script: [docs/port/GAME_MCP.md](../../docs/port/GAME_MCP.md). `--control` reads JSON
lines on stdin and answers on stdout: `step` so many ticks with these buttons, `shot` to a PNG, `mobys` near a
point. The game stands still between commands, so runs repeat exactly, and faster than real time.

What was added for this mod, in a local patch that is in no commit: a keyboard and mouse for `step` (keys held,
pointer, wheel), and reading and writing the game's memory. Without them a menu cannot be tested. Keep the player's
own settings and saves away from it: give the test its own `LOCALAPPDATA` and its own cards.

On somebody's PC: hidden window, no sound (`SDL_AUDIODRIVER=dummy`), no focus, low priority, and not all cores.

| Test | What it does | What it found |
|---|---|---|
| `menu_test`, `toy_test` | The menu and scene files, no game, with random input | Layout, bad files |
| Survey | Each entry spawned, watched for 4 seconds, removed. One line each: states, distance moved, what it made, what was left | Nearly all of section 14 |
| Batches | Several at once, all removed, hundreds of kinds in one visit | Slots and memory running out |
| Travel | Every level in turn, with a friend | Bad pairs, mission menus, take-off scenes |
| Allies | Each as a friend beside the player for ten seconds: with no enemy, with one that stands still, and following. Counts the ticks it aims at him and every hit he takes, and by whom | Friends who attack the player |
| Features | A script for each: weapons, death, scenes, pad, 4:3 | The rest |
| Both mods | The sandbox and Annihilation Creator loaded together | Keys used twice |

**Look at the pictures.** "No crash" was also true of a robot that was black, one that hung in the air, and one
facing the wrong way.

When something odd happens in the 40th entry, run the 40th alone, then with the one before it. Half of the
"broken" ones were fine and stood in what the one before had left.

## 14. Traps, by what you see

| You see | It was |
|---|---|
| Crash in unrelated code, one frame after an import | A false address pair, or a callback address of the other program |
| "call to code address 0x44" | A global overwritten by something that was no global |
| It stands still for ever | It waits for a trigger. Wake it, or it is a figure |
| It appears and never fights in the arena level's own case | It waits in a pool for a wave controller. Give it one of its own |
| It is there but invisible | Waiting state, opacity 0, bounds not updated, or its other half is missing |
| It is nearly black, or glows | Light taken from nowhere. Take the nearest lit moby's |
| Health does not stick | Set before its first update |
| It walks off to nowhere | Its paths are another level's numbers |
| Weapons crash at one enemy type | It has no damage record where the engine expects one. Not every enemy is one to the engine |
| Friends stand in a crowd of enemies and do nothing | They are not in the list of targets |
| A friend attacks the player when no enemy is near | Its code only knows the hero. Give it "nobody" in his place |
| It works everywhere but on its own home planets | An address of another level's data was used while the loaded level ran its own code for it. Ask for the address in the loaded level |
| Something stays after "Remove all" | Made by a call you do not note |
| Removing one takes away another | An old slot. Compare class and slot every time |
| Everything is gone after a death | Reset without a load |
| Nothing can be picked | The eye is in a wall, a huge ball is in front, or the ground is asked too far |
| Crash on quitting | The mod gave things back after the sound and front end were gone. Mods are unloaded first now |
| An SDK call always says no | Your game does not have it: see `by-area.md` |
| All creatures stand with their arms out in the pictures | An animation's turns were stored as 16 bit integers, and only floats were read |
| Some are folded up, mid-attack or in a T-pose in the pictures | Their first sequence is not their idle one, or they have none: `kRests` |
| Crash as you walk up to something | It is a trigger, and its code changes the hero |
| Crash in the hero's own code after he used something imported | His pose buffers or joint springs were left pointing into the other program |
| The camera stays behind when he gets into something | The level has no such camera |
| A list that grows for ever, then a crash | A moby with a slot past the lists that the game empties each frame |
| Crash after some seconds with many shooters about, never in the same place | A plain number in the code (0x1E0021) was taken for an address in the word of the moby table's start. So the start was 0 in the imported program, and each shot it made was written over something else |
| A shot of an import crashes when it is drawn | The level has the same shot with code of its own, which was given the address of a table in the other program |
| "No ground there" on some planets, with ground in plain sight | `coll_line` finds nothing along a line that goes below 0. End the line there |
| No room after 250 kinds | Real limit, per visit. Say so in the menu; do not crash |

## 15. Plans for the other games

Checked for what the port has, not tried. Trust the source over this page.

**Ratchet & Clank (rac1).** The nearest. Its port already runs a class of another level inside this one
(`port/game/rac1/host/foreign_class.c`, `openrac_guest_foreign_enter`), but from a pack that OpenRAC Editor writes
in advance. The work is to do it from the disc when asked, as rac3 does, and offer it as `moby_spawn_from`. It has
`camera_view`, `collision_line` and `hero_place`. Its host notes the maker of particles already
(`particle_ids.c`). Friends and sides are likely new work: read how its enemies choose a target before you promise
any.

**Going Commando (rac2).** Two calls exist that rac3 lacks: `moby_copy` makes a living second one of a placed
enemy, and `moby_pool_raise` gives more room for spawned mobys. So a first version, **a sandbox of what the level
has**, is possible soon: enemies of the level by copy, everything else as props from any level. It needs a
`camera_view`. For classes of other levels it needs the whole of section 5; the runtime's half
(`runtime/guest.cpp`) is shared.

**Deadlocked and later.** The port is younger. Look at `by-area.md` and the README's status first. `guest_block`
is not there yet for Deadlocked. Begin with the menu, planets and props.

**Up Your Arsenal NTSC-U.** The same game at other addresses. `foreign_class.c` is left out there (`RAC3_PAL`): its
own addresses have to be looked up for NTSC-U first. The mod's tables are PAL's and need the tools run on that disc.

For all: a **first version worth having** is the menu, all scenery and objects as props, the level's own creatures,
weapons, planets and scenes. That needs no engine work in rac1 and little in rac2.

## 16. Rules that are not up for debate

- **No game data in the repository or in a release**: no models, pictures, fonts, sounds or text of the game.
  Pictures and letters are made on the player's PC from their disc. Tables of numbers and names of our own are fine.
- **Engine changes are commits of their own**, one thing each, that make sense without the mod. A fix found while
  building a mod is worth more upstream than the mod.
- New SDK calls: header, C++ wrapper, port, tests, a note in `sdk/changes`, and the generated reference
  (`sdk/tools`). See [CONTRIBUTING](../../CONTRIBUTING.md) and [docs/port/MODS.md](../../docs/port/MODS.md).
- After a new `wrap` row in `libraries.tsv`, write `asm_interface.json` again
  ([port/trespasser/LINKS.md](../../port/trespasser/LINKS.md)), also for the version you do not play.
- Say what does not work. The menu says it, the README says it, and the commit says what was tested and how.
