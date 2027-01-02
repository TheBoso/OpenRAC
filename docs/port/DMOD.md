# D-Mod: the other games in Deadlocked's sandbox

D-Mod lets Deadlocked's sandbox use what is on the player's other Ratchet & Clank discs: their
objects, and their creatures, which move and fight with Deadlocked's code. The idea is the mounted
games of Garry's Mod and s&box: a game you own adds its content to the menus, and one you do not own
is only not there.

This page is the design: what the games have in common, how a disc is mounted, how a creature is
described, what changes in the engine and in which order, and what may go wrong. The state of each
part is in [the steps](#the-steps).

## What the other two do

| | Garry's Mod | s&box | D-Mod |
|---|---|---|---|
| Which games | `mount.cfg` and the games installed | a mount class per game (`BaseGameMount`), which says whether it is installed | the games installed in the launcher |
| Content | read from the game's own files, same engine | listed first, each thing converted when it is first used (`ResourceLoader`) | classes converted once, models read when first used |
| Names | the game's own paths | `mount://game/path` | a Deadlocked class number of its own, the same on every PC |
| A game not there | its things are missing or an error model | the mount stays off | nothing of it is listed |

What is taken from them: a list that is cheap to read, work put off until a thing is used, names that do
not change (a saved scene finds its things again), and no error for a game that is missing.

## What the discs say

Measured on a disc of each game (Ratchet & Clank PAL v2.00, Going Commando NTSC v2.00, Up Your Arsenal
PAL, Deadlocked NTSC), every moby class of every level.

| | R&C 1 | R&C 2 | R&C 3 | Deadlocked |
|---|---|---|---|---|
| levels | 19 | 27 | 51 | 47 |
| classes with data | 1196 | 1244 | 1208 | 556 |
| of these with more than one version | 0 | 0 | 9 | 90 |
| size: median, 90 %, biggest | 11 K, 95 K, 1.05 M | 13 K, 112 K, 0.61 M | 17 K, 151 K, 1.9 M | 19 K, 137 K, 0.81 M |
| all of them | 44 MB | 51 MB | 73 MB | 31 MB |
| with no joints (most objects) | 618 | 725 | 688 | 332 |
| most joints | 111 | 111 | 112 | 111 |
| animated | 230 | 514 | 493 | 252 |
| with collision | 641 | 744 | 813 | 368 |
| with sounds | 451 | 531 | 577 | 341 |
| with detachable parts (bangles) | 0 | 217 | 336 | 223 |
| with key frames nobody has decoded | 0 | 3 | 1 | 0 |

- **A class is the same in every level of its game** (but for nine of R&C 3). So content does not belong
  to a level, and one copy is enough.
- **The same number is another thing in another game.** R&C 3 and Deadlocked share 130 numbers and no data.
  So each class needs a number of its own in Deadlocked.
- **The collision, the joint lists and the sound rows are the same** in all four games. Deadlocked's own
  conversions of older classes (4248, 6369, 500) show it: 5 of the 28 collision blocks that two games have
  are the same bytes.
- **The skeleton and the key frames are not.** Deadlocked keeps a bind matrix turned and in three rows,
  names a parent by its number, and packs a sequence in rows. `extractor/mount_class.py` writes them anew.
- **Time is the same.** A frame lasts a whole number of ticks of 1/60 s in every game, on PAL discs too.
- **The code is not the same.** What a creature does is in its game's program, and its settings mean
  something else in each. That is why the behaviour here is data, read by Deadlocked's own code.
- **Deadlocked has room.** Below 10240, where its tables end, 9591 numbers are free. It has slots for 240
  classes with data, and a level with its mission uses 171 at most.

### How Deadlocked picks an animation

Every sequence of Deadlocked names a record (the word at `+0x18`) that says what the sequence is for.
`moby_motion_update` reads it: whether it is for standing, walking or the air, which way, which action
it belongs to, how hard a hit it answers, and how fast it moves. Another record of it says how a hit
throws the creature. The three older games have no such record: their code names its sequences by
number. So a creature's definition gives the use of each sequence, and the converter writes the records.

## The parts

```text
 disc ──► extract.py port ──► level_NN/mobys/moby_N.glb       (the launcher does this already)
   └────► mount.py ─────────► mounts/<game>/classes.bin       data in Deadlocked's layout
 extractor/mounts/<game>.tsv ►              mount.json        what there is, and how it behaves
 extractor/mounts/<game>/*  ►
                                   │
                    port/game/common/mounts.cpp               finds the mounts, reads the lists
                                   │
             ┌─────────────────────┼─────────────────────┐
   foreign_class.c          mounted.c                openrac_api
   registers a class        runs a creature          lists the content
   in the loaded level      from its definition      for the spawn menu
```

### A mount

A mount is a folder in Deadlocked's data folder:

```text
<data>/mounts/rac3/mount.json     the disc's version, its classes, its creatures
<data>/mounts/rac3/classes.bin    the classes' data, one after another
```

`mount.py` makes it from the player's disc. It is made once and is 25 MB for R&C 3. It is game data: it
stays on the player's PC and is never shared ([LEGAL.md](../../LEGAL.md)).

- **Found.** At start the port looks in `mounts/` for each game it knows. The models are those the
  launcher extracted for that game (`active/<game>/data/port/<version>`), so they are not stored
  twice. `mount.json` may name another folder.
- **Checked.** The format, the game and the size of `classes.bin` must fit, and every class must lie inside
  it. A mount that does not fit is left out, with one line in the log.
- **Read late.** At start only `mount.json` is read. A class's data is read when the class is first used, and
  its model when it is first drawn.
- **Missing.** No mount, no entries in the menu. A saved scene with things of it keeps them out and says so.

Each class has a fixed number of Deadlocked's: the games share the longest free runs, a third each (1286
numbers), in the order of their own numbers. Where the sandbox names a class together with its level,
the level of a mounted one is 200 and the game's number: 203 for R&C 3.

### A creature

What is a creature's own is data, in `extractor/mounts/<game>/<class>.json`, a file for each. It is written by
us from what the game does, and holds no game data.

| Part | Says |
|---|---|
| `scale`, `health`, `body` | how big it is, what it stands, its radius and the steps it climbs |
| `faces` | where its front is, in degrees from the model's x axis, when that is not 0 |
| `palette` | which of its class's palettes it is drawn with |
| `parts` | the numbers of the parts of its model that are drawn beside its mesh (a helmet, a shoulder plate), as its code turns them on; `holds` may have it too |
| `dies` | `explodes` for one that blows up where it is; `splashes` for one that bursts, `splash` far and in the colour `splash_light`; else it fades |
| `variants` | the same creature in another skin: its `class`, and what is its own: its `health`, its `damages` (one for each attack), or any other part. It moves with the sequences and the joint lists of the first |
| `flies` | for one that flies: how high over the ground (`height`), how high over the middle of whom it fights when it goes after them up and down (`over`), how many degrees it `leans` at its full speed, and how fast it `rises` where it stands, when that is not its speed |
| `move` | its speed, how fast it speeds up and turns, how near it `keeps` to whom it fights, how fast it `roams` when nothing is about (half its speed, when that is not said), how far it `retreats` after an attack until the next; or it `circles`: it runs from place to place, `near` to `far` from whom it fights, and `waits` at each so many frames, at the least and at the most. One that stands still to shoot does that at each before it goes on |
| `sight` | how far and how high it sees |
| `sequences` | what each of its sequences is for: stand, walk, act, flinch, die |
| `joints` | for a class that is only a model (a tank, a cannon): the places it fires from, `[x, y, z]` at its own size. They are its joints 1, 2 and on, 0 is where it stands. Each of its `sequences` stands still for so many `frames`, and it is hit as an upright cylinder of its `body`. So may a class with joints have `frames`, when it is one that no weapon hits in its own game |
| `holds` | the class of a thing in its hand, and the joint it is at; its `scale`, when it is not its class's size there, and how many degrees a second it `spins` about its own z axis: as it goes about, and as it attacks. More of them are in a list in it, `also`: one that is `above` is at a joint of the first, and `turned` names the axes of the joint that are turned round for it (`yz`). `at` puts it `[x, y, z]` from the joint, along the joint's axes and at the creature's own size; the joint `-1` is where the creature itself is, turned as it is (a pilot in a seat). With a `sequence` it plays that one by itself, over and over. One that `trails` goes after the one before it in the list, the first after the creature, and stays so far behind it: a chain of pieces. `until` is the share of the creature's health under which it is gone. 12 things at the most |
| `sheds` | which of its `parts` come off as it is hurt, and under which share of its health: `{"0": 0.72, "1": 0.44}` |
| `notices` | the `action` it does when it first sees whom it fights, and how `often` it does, 0 to 1 |
| `jumps` | the action it is in when it jumps for a player who goes about as it |
| `fidgets` | the actions it plays when nothing is about |
| `attacks` | each attack: its kind, its actions, from how far, at which joint, how hard. There may be none, and 12 at the most |
| `tints` | its bolts in other colours than their files say (`{"ff2020": "20ff20"}`), a variant's for the most; or a list, of which each creature has one at random |

A `palette`, and a shot's `colour` and `light`, may be a list: a foe's, and that of one on the hero's side. In a
siege these are red's and blue's, and a third is nobody's.

A creature of two models, legs and an upper half, is the legs, and `holds` the other with `plays`: the upper
half stands upright at that joint and moves as the legs do, with the sequence of the same number, or the one
`plays` names for it (`{"17": 30}`). An attack may be the upper half's alone: with `above` in place of `action` it
turns to its target by itself and plays the sequence `plays`, as often as the attack `repeats`, and `then` another,
while the legs run on. The frames of such an attack are those of that sequence.

A `die` without `highest` and `lands` ends where it is, at the frame `ends`: for one that bursts or blows up at
once. One that has them goes on until it is on the ground.

A walk's `speed` is how fast the class goes at its own size when the sequence plays as it is stored. The games
before Deadlocked play every walk so at the creature's full speed, so it is that speed through its `scale`:
of two walks, `roams` is the slow one's and `speed` the fast one's. Measured at the feet it can be more: those
games let them slide. An act has a `rate` when the class's code plays it slower or
faster than it is stored (`0.75`); the frames of the attack are still those of the sequence. One that it plays
from the last frame to the first is `backwards`, and its frames are counted that way.

A class with one sequence and several uses for it has more in its `sequences`, each with the number of the one it
`plays`. What the class's code turns while a sequence plays (a rotor, a shell that rolls) is its `spins`:
`{"joint": 0, "axis": "z", "turns": -4}` is four turns back in the time of the sequence, and `above` says how
high over the ground the axis is when it is the whole figure that rolls.

An attack has one to three actions: `before`, `action` and `then`. One that `follows` is made right after the one
before it in the list, and never by itself: a burst that goes on as a volley. That one has no `then`. With a `taunt`, one that hit somebody goes
on with that action in place of `then`, or after it when it leaps in that. Of the attacks its target is in reach of,
one is picked at random, each as likely unless one says how many times as `often` it is; `rest` is how many frames go by after it, at the least and at the most. A frame is
1/30 s, as the games count them. With a `start` the attack's own sequence begins on that one of its key frames (not in 1/30 s: as the games' code
says it), when it plays for the first time, and with `ends` it is over on that frame. With `held` the joint
is one of what it holds (or of the thing in `also` whose number it is, from 1; a list of two is for `joint` and `other`), and with `other` there is a second joint: shots take turns with it, and a `melee` hurts all
along the line between the two. With `walks`, a player who goes about as the creature goes on while it attacks. An action that `repeats` is played so many times. With a
`dash` it goes on ahead in it, at a `speed` of its own, `from` a frame `to` another, and after its target when it
`follows`. With a `leap` it leaves the ground in it, and with a `leap_after` in the action `then`: at a `speed`
ahead (back, when under 0) and `aside` to its left, `rise` high, `from` a frame, `highest` on one and down again when it
`lands`; or, in place of a speed, so `near` its target. With a
`step` it goes to its left in the action `before` (to its right, when the `speed` is under 0), `from` a frame `to`
another, with a `step_after` in `then`, and with a `step_in` in the attack itself.

For one that fights in phases an attack says with how much of its health it is made: `health` is two shares,
`[0.33, 0.66]` for more than a third and up to two thirds. With `at_health` it is made once as the creature comes down
to each of these shares (`[0.66, 0.33]`, 4 at the most), before any other attack, and not at other times. Attacks with a `turn` take
turns: first one of those with 0, then one of those with 1, and so on and round again; a turn none of whose attacks is
for the health it has is left out, and one that has been out of reach for three seconds is passed on. Those without a
`turn` are made at any time. A player who goes about as the creature makes them all.

The kinds:

| Kind | Does | Has |
|---|---|---|
| `melee` | hurts who is near the joint | the frames `from` and `to`, `radius`, `push`; a `zap` for a spark to its target, its `length` and `light`, which glows at the joints until then; or it `bursts`, so big, as it comes to its target or at the frame `from`, and is gone |
| `shot` | fires Deadlocked's shots from the joint when nothing is in the way | the frames of its `shots` (16 at the most; none for one that only aims or waits before what `follows`), `speed`, `spread`, how much the last `strays` to where the muzzle points (along the joint's x axis, or the one `barrel` names: `y`, `-y`), as all of them go with nobody left to hit (then along the axis that points most ahead, when none is named), or how many degrees to the left of it the first and the last go in a fan (`sweeps`, `[40, -40]`), `look`, `colour`, a `flash` with its `light`; or a `missile` in place of `look` and `colour` |

A `shot` that `brings` lets out creatures in place of shots, on its own side: one of `classes` at random each time,
while fewer than `most` of them are about (3). It drops them, or throws them ahead at `speed`, `up` by so many degrees.

A `missile` is a class of the same game that flies: its rocket, its fireball. It has a file of its own,
`mounts/<game>/missiles/<class>.json`, as several creatures may fire it. The attack gives its `speed`,
`damage` and `push`.

| Part | Says |
|---|---|
| `scale`, `faces` | how many times its class's size it is, and where its front is |
| `size`, `blast` | how near it comes to what it meets, and how far it then hurts |
| `life` | the seconds it flies at the most |
| `gravity`, `lands` | it goes in an arc that ends at its target: how fast it falls, and the seconds it takes (without that, as long as its speed has it) |
| `homes` | it goes after its target: how fast it may `turn` (degrees a second), its `acceleration`, how many degrees `up` from where it is aimed it starts, how far above it `climbs`; it `rises` from so near (`within`), at another `speed`, `climbs` and `turn`, and `dives` from so near |
| `drops` | it goes up, out of sight and down on its target, as the Megabot's shells do: the seconds it goes up (`after`), so far `ahead` for each unit up; the seconds its target is marked (`marks`), and how big the `mark` is; `from` how high it comes; how far it `strays` to a side, and how often it comes `straight` on its target instead (0 to 1) |
| `rolls`, `tumbles` | degrees a second about its own axis, and head over heels |
| `trail`, `trail_size`, `trail_light`, `behind` | `smoke`, `flame` or `glow`, how big, its colour, and how far behind its middle that begins |
| `glow`, `light` | the light about it, and its colour |
| `burst` | how big it blows up |
| `splash`, `splash_light` | how far it splashes, and the colour of that |

With neither `gravity`, `homes` nor `drops` it goes straight on. `mounted_missile.c` flies it. The smoke and the flames
are the same functions in both games, so they look as they did. One that hits after its attack has ended still
gives the creature its `taunt`.

With `"missile": "deadlocked"` an attack fires what Deadlocked's own turrets do. That goes after its target by
itself and needs no file.

#### How a shot is drawn

With a `bolt` a shot is drawn as its own game does, and not as Deadlocked's. It is the name of a file in
`mounts/<game>/bolts`, which several creatures may share. A `zap` may have a `bolt` too: the arc from its joint.
A creature's `blades` are bolts that are always there, each `from` a joint `to` another; with a `length`, so far
from the first along the x axis of the second. One that `draws` is out only while it fights, and takes so many
seconds to come out.

Times are in seconds, speeds for a second, angles in degrees, `spin` and `ring_turns` in turns. Widths are half
widths, the `size` of a ball is half its side and that of a particle half its diagonal. A colour is `rrggbbaa`,
where 80 is all of it: a texture is multiplied by it. It may be a list of two, a foe's and that of one on the
hero's side. A value of a particle may be a list of two, the least and the most.

A particle goes `speed` over the ground, `up` and `ahead`. One that `bursts` goes any way there is, or so far
`within` its own way; one that `gathers` begins so far off in such a way and comes in. It may be there some time
`after` the others. A `ray` is a line so long, `ray_behind` times as wide at its far end, which has `colour_end`, and
gone in its last `quick` seconds.

| Part | Says |
|---|---|
| `layers` | what is drawn, one over the other (below) |
| `speeds` | how fast its `head` and its `tail` go, each `until` a time; without them the head has the attack's speed |
| `tail` | `joint`: its tail stays at the joint. Else it stays where it began, or goes as `speeds` says |
| `life`, `ends` | how long it is there, and whether it then ends as if it hit |
| `size` | how near it has to come to somebody; without it only its line hits |
| `stays`, `least` | a beam: it stops at what it meets and goes on, its tail comes up to `least` from there |
| `across`, `through`, `level` | a bar across its way that gets wider and hurts all along; it goes through walls; so high over the ground |
| `grows`, `narrows`, `fades`, `shrinks_near`, `swells` | how its length, its width and its alpha change with its age, or near the camera |
| `path` | the way of its arcs: `points`, `bow` and `far` at its two ends, `sways` and `swings` to and fro, `strays`, and how long it `holds` |
| `leaves`, `charge`, `muzzle`, `impact`, `touch` | particles: each tick, while it is loaded, as it is fired, where it ends, and while a beam touches something |
| `flash` | another `bolt` that stands at the muzzle, and its `size` |
| `explosion` | the one nearly every shot of R&C 3 ends in: its `scale`, the `counts` of three kinds of sparks, and its colours |

A layer is a `strip` along its way that faces the camera (the whole of it, or `from` so far behind its head), a
`ball` at its head, a `plane` whose four `corners` are fixed to its way, an `arc`, or the `trail` of a blade.
`colour` is at the front and `colour_behind` at the back. `flickers` and `shines` are new at random each time,
`scroll` is how often its picture goes by in a second, and `blend` is `normal` or `full` in place of added light.
The picture of a `trail` goes along it once, the newest end last; with `repeats` 0 it is only the picture's middle.
With `between` a trail has a place more between each two, so that a fast swing is a curve. On a strip the picture
is once, `repeats` times, or `per` times on each unit of its length.

A layer's `picture` is the number of R&C 3's effect picture. `pictures.tsv` says which of Deadlocked's that is:
most are the same picture, some only the nearest. Once its own pictures are mounted only that table changes. A
particle's picture is the list it is in and its place there (`5C.1`): both games have the same ones there, but for
those the table names. Words that mean nothing here are refused by `mount.py`.

`mounted_bolt.c` draws and flies it. It hits as Deadlocked's own shots do.

`health` and `damage` are in Deadlocked's scale. A creature that has 1 health in its own game, in all of its
levels but for a few, has 1 here: one hit ends it. The hero of the sandbox has 10 health, and loses at least
1 a hit. So `damage` is the share of ten that the same hit takes from the hero of the creature's own game, with
the health he has in the first level it is in. A hit that he lives through there takes 9 at the most.

`mounted.c` reads it. It is one state machine for all of them: look about, go to the target, attack, be
hit, die. It is made of Deadlocked's own parts: its target list, its mover, its picking of animations, its
queue of hits, its death. So a mounted creature is on a team, is hit by every weapon, and fights the
creatures of Deadlocked and the other way round, without a line about it.

A creature that the data cannot say gets a small function of its own, named in its definition. The order is:
first the data, then a new kind of attack or movement that others can use too, then a function.

### Making a creature

The meshes, textures and animations of a whole game are converted in one run of `mount.py`. What a creature
does is not on the disc as data: it is code, and has to be read. `mount_stubs.py` prepares that work, and
each creature is then made by hand or by an agent.

```text
python extractor/mount_stubs.py <disc> <extracted levels> <folder outside the repository>
```

1. It writes a page for each creature: its original code in the decomp and the functions that belong to it,
   its health and damage in each level, every sequence measured and drawn, where the code plays it and asks
   for its frames, a definition with blanks, and what is left to do. It decides nothing.
2. Its `README.md` lists them, those with the least missing first, and counts what the port may lack (flying,
   leaps, beams). What many need is made first, for all of them.
3. Who takes a creature reads its code and its picture, fills in the definition, writes it as
   `mounts/<game>/<class>.json`, makes the mount again and tries it on the flat map.
4. Many creatures do something else after an attack that hit than after one that missed: a laugh, a roar, a
   cheer. Look for the flag their code sets when it hits, and give it as the `taunt`. Look too for what it
   writes in `anim_speed`, which is the `rate`.
5. A class whose code another class has too is done with it.

The pages have pictures of the game's models, so the tool refuses to write them in the repository.

### No code per planet

Nothing of this asks which level is loaded. A mounted class is registered in the slots that no level
uses, its data is in the port's own memory, and its update is a function of the port. The functions of
Deadlocked it calls are those of the loaded level's program, which every level has.

### The spawn menu

The sandbox has headings in **Creatures** and **Objects**, and a list by planet. It gets a heading **By
game**, with an entry for Deadlocked and one for each mounted game. The search finds them all. The pages by
kind have a mounted creature once it has a definition; the others only stand there, and are in their game's
page. Without a mount the heading is not there.

The options of a mounted creature (right click in the grab mode) have **Play as moby**: the player goes about as it.
The left stick walks it, Cross makes it jump, Square or R1 is its first attack, Circle, R2, L2 and L1 those after
it, and Triangle leaves it. One that flies goes up with Cross and down with R2, and has no attack there; where the
player lets go it stays. Of one that is bigger than the hero the camera is farther away. The hero is with it, unseen and hurt by nothing, so the camera and the level follow. It
fights on the hero's side meanwhile, and is over when it dies. The mod says what the pad does with `moby_play_as`;
`drive` in `host/mounted.c` does it, with the same attacks, sequences and speeds as it has by itself.

A mod gets the list from `mount_info` and `mount_class`, and the folder of the models from `mount_folder`.

### A map

A level of a mounted game that Deadlocked is played on. Deadlocked needs one of its own levels loaded for its
program, so a map has a **host**: that level is loaded as ever, and each of its files is changed right after it
is unpacked, before the game reads it (`mounted_map.c`).

| Of the host's level | On a map |
|---|---|
| ground (collision) | the map's: the blocks have the same layout, and some surfaces of R&C 3's get another number (its plain one is 31, and Deadlocked's line test goes through those from 16 on) |
| sky | the map's, the layout is the same |
| terrain, ties, shrubs, occlusion | none; the renderer draws those of the map's extracted level (`openrac_game_set_scenery_dir`) |
| lights, fog, the height a fall ends at | the map's |
| mobys | only the classes in `keeps`, which the level's program does not run without |
| sounds of places | none |

`extractor/mounts/<game>/maps/maps.json` says which levels are maps and what their host is, and
`maps/<level>.json` beside it what one map has for itself (`start`, `host`, `name`). `mount_map.py` makes the
rest, and the grounds and skies are in the mount's `maps.bin`.

A **match** is played on a map in another host, one of the multiplayer maps (`match.host`). Its gameplay file
gets the map's mobys, cuboids and paths (`change_match`): nodes, weapons, vehicles, flags and the places to begin
at. `match.classes` says which class of Deadlocked's stands for each of the other game's, and a moby is a copy of
the host's first one of its class, so nothing of Deadlocked's is in the mount. Classes that are not in the list are
left out. In **Multiplayer**, **Local Play** the maps are in the list behind the disc's eleven (`mounted_match.c`).

The **plan** of a map, for the radar and the menus, is drawn from its ground as seen from above (`map_plan.py`), and
coloured as the disc's are (`mounted_plan.c`). What is of a surface in `match.unseen`, a deadly liquid, is left out.

`OPENRAC_RAC4_MATCH_MAP=20340` has every match in that host played on the map.

A map goes by its mount's level times 100 and its own number: R&C 3's level 40 is 20340. `play_travel` takes
that number, and a mod gets the list from `mount_map`. In the sandbox they are in **Planets**.

### Siege

**Siege (UYA)** is a sixth mode of Local Play, for the six maps that have it. To the game it is a Conquest without
points, upgrades and node turrets (`siege_menu.c`), so nodes, cranks, orbs, weapons and the map are Deadlocked's own.
`siege.c` adds the rest, of what `mount_siege.py` reads from the other game's level: its **units**. Each is a mounted
creature on a side: blue, red, or nobody's, who fights both.

| Part | What it does |
|---|---|
| node | four turns of the crank (or the orb, by **Node Type**); it stays as it is left. Its turrets and Rangers fight for who takes it, and fallen ones are back then |
| Rangers | walk along their paths, and while they fight stay at the point nearest to whom they fight. Those of a base are back after 58 s |
| base turrets | all down, they are back after 30 s, then 40, and so on |
| Gatling turrets | take hits only while they have a target. When both are down the base is open |
| teleporter | triangle; enemies only when the base is open |
| power core | its end is the match's |
| a dead hero | comes back at his base or at the node he chose on the map, after 1.5 s; 3.5 with his base open or its turrets down three times, 7.5 with both |

The two numbers of the HUD are the bases' health, of 100. `siege` in `maps.json` says which classes are what, and where
each has its words. `strength` is how much more health the units have and how much harder they hit: a hero has 15
health there and 50 here, and the first gun does 2 there and 3 here.

Not there yet: Attrition, the squads of drones, vehicles of the nodes, the health and ammo pads that fail with the base,
and bots, and online rooms do not have the mode.

### The playground

A flat level to try things in: **Flat map**, first in the sandbox's **Planets**. The loaded level's own
terrain, objects and creatures are taken away, and a floor of 240 by 240 with walls is put in where the hero
stands; choosing it again puts the level back. Floor and walls are made by the mod, model and collision, so
nothing of it is from a game. The planet's sky stays. It is a mode of the sandbox and not a new level file,
as Deadlocked needs one of its levels loaded for its program.

## What the engine must change

| Change | Where |
|---|---|
| Find and read the mounts | new `port/game/common/mounts.cpp`, C interface `openrac/mounts.h` |
| A class that comes from a mount and not from a level | `foreign_class.c`: one branch where a class is noted |
| Its model from the other game's folder, drawn under its new number | `prop_meshes.cpp` |
| Settings for a creature with none on the disc | new `mounted.c` |
| What it fires, a moby of its own | new `mounted_missile.c` |
| How its shots, arcs and blades are drawn | new `mounted_bolt.c` |
| The creature's update | new `mounted.c` |
| The list for mods | four calls at the end of `openrac_api` |
| The maps | new `mounted_map.c`, called where a file is unpacked (`wad.c`); the scenery of another level in the renderer (`level_load.h`) |

## The steps

1. **Convert a class.** Done for R&C 3: every class but five converts, and its poses are those of the
   source. Four of the five have joints and no skeleton, one has the frames nobody has decoded.
2. **Mount a disc.** `mount.py` and the reader in the port.
3. **One object and one creature** stand in Deadlocked: R&C 3's wooden crate (500) and its one-eyed
   Tyhrranoid (5821).
4. **The creature fights**, in the playground.
5. **The spawn menu** by game.
6. Sounds: the class's own rows with its level's bank, as for a creature of another level.
7. More creatures of R&C 3, from their stubs, and with them leaps and parts that come off. Flying is done.
8. R&C 2 and R&C 1: the converter reads them already, their creatures need their definitions.
9. The launcher makes the mounts when another game is installed.
10. Weapons and gadgets of the other games. Not designed yet.

## What may go wrong

| Risk | What is done |
|---|---|
| A class slot for each kind, 64 at most at once | the slot of a class nobody uses goes to the next, as for the creatures of other levels |
| The port's memory for classes fills up | the biggest class is 1.9 MB; what does not fit is refused with a message |
| A scale of a joint that reaches its children in some sequences only (26 classes of R&C 3) | approximated; only seen when that joint is scaled |
| A number that a later mod or map takes | the numbers are in one table in `mount.py`, and a test checks that no class of Deadlocked has one |
| A creature that feels wrong, as its numbers are for another game's hero | health and damage are in Deadlocked's scale in the definition, the distances and times are the game's |
| The data of one version of a disc used with another | the version is in `mount.json`; the numbers do not depend on it |
| Online play | as for creatures of other levels: not in a match over the network |
