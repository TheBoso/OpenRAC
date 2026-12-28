# Annihilation Creator

Make your own Annihilation Nation challenges, in the game: a mod for OpenRAC's Up Your Arsenal (PAL).

- Rounds of enemies from **any level**, mixed as you like, with the arena's own fighters and bosses.
- Enemies chosen and tried from every planet: Galactic Rangers and their node turrets, turned on you;
  Tyhrranoid dropships that let crews down and fire at you, up to three times each, and gunships whose
  crew jumps out once they are shot down; and bosses (Dr. Nefarious, Courtney Gears, Giant Klunk, the
  Daxx dropship, and the arena's own).
- **Looks**: Tyhrranoids organic, as tigers or as robots; the arena's fighters in both their colours.
- **Allies** who fight beside you: Rangers, node turrets, and any enemy but the bosses. They fade
  in with a blue light.
- **Play as Clank or giant Clank** in place of Ratchet, with the moves they have in Holostar Studios.
- **Or as nobody**: watch your allies fight the enemies, with a camera you move.
- **Courses**: build your own way through the lava canyon, from inside the game, out of the arena's
  floors, traps, walls and crates and any moby of any level. Enemies and allies of any planet wait where
  you put them. The arena's own eight courses can be copied and built on.
- **Other planets**: a course can be on any of them, whole, with the enemies, crates and machines that
  stand there; or take single things from one. Any building, rock or plant of any level, and whole areas, ground and all,
  is there to stand on and to build a level out of.
- **Ranger missions**: 23 of the game's own missions with the Rangers, on their planets, to play again and to
  change; and **objectives** to make missions of your own: go there, defeat them all, hold out.
- **Music** of any level, for rounds and courses.
- Time limit, no damage, draining health, one weapon or a roulette, the arena's machine gun turret,
  and its obstacles fixed, set round by round or at random.
- Challenges are JSON files, and copy and paste as text.

## Install

It needs an OpenRAC with mod interface **1.43** and `moby_spawn_from`, and your own PAL disc. Add the
mod's `.zip` on the launcher's Mods page (or drop it there) and turn **Mods** on.

## Play

Go to Annihilation Nation's terminal. The arena's own Challenges menu has new lines past the game's:
**Create a challenge**, your challenges, and the examples. Up from the first line goes straight to them.
Cross plays one. **R3** or **F6** opens the editor, on the challenge under the cursor or, in any
level, on the list (both can be changed in the mod's settings).

## The editor

It is one of the game's own menus: its frame, lists, fonts, button pictures and sounds, made with the
functions the level's other menus are made with. What the buttons do is at its foot and under the note.

| Button | |
|---|---|
| Arrows or left stick | up and down the list; left and right change a value |
| L1, R1 | ten at a time; on a round, move it up or down |
| Cross, Triangle | choose, back |
| Square | add: a challenge, a round (a copy of the one under the cursor), an enemy; on a list of enemies, search |
| Circle | delete |

The mouse works in it too: click a line to choose it or to change its value (with Shift, the other way),
turn the wheel to go up and down, and right click to go back. Names can be typed on the keyboard. A challenge is saved as you leave its page. A round's page lists
its enemies, then its allies in blue, the items and the obstacles; an enemy's page has its level, its look, how
many, their health, how hard they hit, when they come, their size, and whether they must be defeated.

**Health** starts at what the game gives the enemy on that level, and choosing the line puts that back.
An enemy on your side is no tougher than it was against you: some fall at the first hit, and more health
keeps them there. A Ranger on your side is hurt as you are: his health does not come back in the round.

**Damage** is times what the game has, for all of an enemy's attacks, near and far: x2 hits twice as
hard, and None never hurts. Ratchet loses whole points, so at x0.5 every other hit takes one.

**Music**, among the rules, is any level's, by the planet and where on it it plays, or none. You hear it as
you choose. "The arena's own" leaves it to the arena.

**Hero: None** makes it a fight to watch. The allies and the enemies fight each other, and the last side
standing wins the round; the allies who are left fight the next one too. Nobody can hurt a node turret on
your side, so it helps, but cannot win alone. The camera goes round the
fight by itself until you take it:

| Button | |
|---|---|
| Right stick or mouse | turn |
| Left stick | nearer and farther, round; when flying, move |
| L1, R1 | follow one fighter after another; when flying, down and up |
| Triangle | fly freely, and back |
| Circle, held | stop the fight |

Up to 20 of each ally can come, and "Enemies at once" is for either side. Rules about the hero's health
and weapons do not hold, and the arena's own bosses, who fight a hero only, stay away.

Enemies and allies are chosen from a list:

- **Search**: type on the keyboard and the list follows, or press Square for a page of letters. It
  finds names, looks, kinds and class numbers ("tiger", "ranger turret", "boss", "16BD"), and does not
  mind how "Tyhrranoid" is spelled. Circle takes a letter back, Enter chooses.
- **Show**: those that are known to work in the arena, everything, or one kind.
- **Planet**: only what one level has, taken from there.

A search looks through every moby of the campaign. Those that are not "Tried here" have **not** been
tried: many do nothing, some cannot be hit, and some may stop the game. Say no to "Must be defeated" for
scenery.

### Dropships

A **Tyhrranoid Dropship**, enemy or ally, brings a crew, and you say who is in it:

- **Crew**: up to 6 kinds from any planet and 20 in all, each kind with its own number, health, damage, look and size. As it
  comes it has the crew the game gives it.
- **Brings some**: how often. The next ones come 12 seconds after the last of the crew are beaten. Never: the
  ship only fights.
- **Then leaves**: it flies away once the last of them are out, and nobody waits for it to be shot down.
- **Comes after**: how long it is until it comes.

Shot down early, it takes whoever is still aboard with it. On a course it also has **drop-off points**: it goes
from its place to one after another and lets a share of its crew down at each. **Add another** puts one down
to be moved and turned like anything else, and circles show the way it takes.

## Courses

A course is a challenge with a way to go in place of rounds: from the pad in the canyon to a finish. In the
editor's list, **New course** starts one from a few floors, and **Copy an arena course** (left and right
choose which, at Annihilation Nation only) from one of the game's own. On its page, **Build** goes to
the canyon with an editor around it, made for a mouse and a keyboard:

- **On the left**, all that is on the course. Click a line to select it, then Shift+click another for all between
  them, or Ctrl+click for one more or one less. **All** on a part's own line selects that part. Delete removes
  what is selected, and Ctrl+Z brings it back.
- **At the foot**, what can be put there: the pieces, and enemies, allies and objects of any planet with
  a search. Drag one in, or click it and then where it goes; a floor held down lays a row. Click the open tab to
  fold it away, and any tab to have it back.
- **On the right**, everything about what is selected: health, damage, look, size, tilt, where it is, how far it
  goes to and fro. Click a value and type, or drag it, or turn the wheel on it. With several selected, a
  change is for all of them. With nothing selected, it is the course: place, hero, lives, time limit, weapon,
  music.
- **At the top**, undo, duplicate, delete, **To camera**, the grid, the height things are put at, the course's place,
  **Play here** and **Play from the start**.

While you build, the picture is as wide as the window, whatever shape you play in.

What is there already is moved by dragging it, or by its arrows (one way only) and its ring (turn).

| Mouse and keyboard | |
|---|---|
| Click, Shift+click, drag from nothing | select one, one more, all in a frame |
| Drag a thing | move it, over the floors and the grid; Alt takes it off the grid |
| Arrow keys, Page Up, Page Down | move it a step; higher and lower |
| R, Shift+R | turn it |
| Right button held | look round; with W A S D fly, Q and E down and up, Shift faster |
| Wheel, middle button held | zoom; slide |
| F | look at what is selected, or at the whole course |
| Ctrl+Shift+F | move what is selected to where the camera is |
| 1 to 9 | place a piece |
| Right click, Escape | stop placing; with nothing left to stop, Escape is the pause menu |
| Ctrl+D, C, X, V | duplicate, copy, cut, paste at the pointer |
| Ctrl+Z, Ctrl+Y | undo, redo |
| Ctrl+A, Delete | select everything; remove it |
| G, Ctrl+F, Ctrl+S | grid size, search, save |
| F6, Shift+F6 | play from what is selected, from the start; F6 comes back |
| Tab, B, H | hide the panels; only the one at the foot; all of these keys |

A pad works as well, and takes over as soon as it is used:

| Button | |
|---|---|
| Left stick | the cursor, a step of the grid at a time |
| D-pad | up and down: height; left and right: turn |
| Right stick | look round |
| L2, R2 | farther, nearer |
| Cross | put down what is in hand; on a thing, pick it up |
| Square | take the thing under the cursor in hand, as another of it |
| Circle | remove it |
| L1, R1 | what is in hand: the kinds of piece, whoever you put in before, a checkpoint, the start, the finish |
| L3 | undo |
| Triangle | the menu |

Its menu has what else there is: **Try it from here** or from the start (R3 or F6 comes back), what is in
hand, enemies, allies and objects from the same searchable lists as elsewhere, checkpoints, the finish and
the start, the grid, and a list of all that is on the course, to go to any of it. **Change what is here** is the page of one thing.
What a thing can have is the same with either:

- A floor, block, wall, gate or object can go to and fro, and whoever stands on it goes along.
- A falling floor has how long it holds; a fire floor how long it burns and rests.
- An enemy has its health, damage, look and size, how near you have to be before it **notices** you, and
  how far it **goes about** from its place. **On your side** makes a friend of an enemy, and the other way.
- With **Teleports in** it is not there until you are that near: it comes out of a blue light, as allies do in
  the arena.
- A course can have up to 250 enemies and allies. The game has 30 of them at once: those nearest to you, and
  the others as you come nearer. One that was beaten stays beaten.
- It can come more than **once**, each time a little after the one before is gone, or without end.
- An object is any moby, and only stands there unless "Does what it does" is on. Not everything can here.

A course has checkpoints, and lives if you want them. It is saved as you leave. **After a death** says what
comes then: **Go on** from the last checkpoint, or **Start over** with everything as it was at first. One with
objectives starts over, as the Rangers' missions do, until you say otherwise.

### Objectives

Put an **Objective** on the course and it is a mission: it has no finish any more, and is won with the last
objective. They are done one after another, and an objective's page can move it earlier or later.

| To do | |
|---|---|
| Go there | come near enough to it |
| Defeat them all | everyone who came with it or before, and must be defeated |
| Hold out | stay alive for so long |

What it **says** is what the player reads at the foot of the picture, with how many are left, how long or how
far.

An enemy or an ally can **come with** an objective. It is not there before, and then teleports in once the
player is as near as it notices (up to 100). One without end stops coming when its objective is over. Allies who
came with one do not stay behind: when you are far ahead, they teleport after you. With **Go on** after a death,
that is from where you finished the last objective.

### Ranger missions

**Ranger missions** in the editor's list has those of Veldin, Marcadia, Rilgar, Aridia, Kerwan and Tyhrranosis,
read from your own disc: who came, where, how many and when, what had to be done, and the Rangers with you.
Dropships come as they do there, with the same crews to the same places, the Rangers' own ship stands behind the
start, and the barricades they fight behind, the crates and the objects near the way are there.
They go about as they do there too: they walk and fly the same paths, fight from the same cover, rise out of the
ground and are let down by the same saucers. **Goes about** on the page of one says **As in the mission**, or
**Freely**: straight at whom it fights, from as near and as far as you say. On another planet, or in another's
place, it is freely. A mission you saved before version 0.9.4 has none of this: choose it from the list again.

Choose one to play it, or build on it as on any other course. What the game has only there is left out:

- Turrets, cranks and vehicles only stand there. Such a part is to hold out, or to defeat who is there.
- Five are flown in the Hovership in the game. Here they are on foot, and the editor says which.
- What the characters say, and the scenes between.

### On another planet

The list in the middle of the top bar is the course's **place**: the lava canyon, or any planet of the
campaign. All of the planet is there, to walk on, under its own sky and in its own light, and the start is where its hero
arrives.
The planet comes with those who live there: its enemies stand where they do in the game, with crates and
scenery from round the start, and the finish is where one of them stands, some way off. All of it is yours to
change, move or remove. What else you had put on the course keeps its place round the start. When you choose
another planet, those of the first that you did not change stay behind, and undo brings all of it back.

With nothing selected, the panel on the right brings in more of what the planet has near the middle of the
picture, or what you removed: **its enemies** (10 at a time), **its crates** and **its objects** (40 at a time).
The enemies fight as they do anywhere; the planet's own story and doors that open do not come along (its missions can: see below). Objects stand still.

A few planets have nobody to fight standing about: the Starship Phoenix, or Rilgar and Aridia, where they all
come with the Rangers' missions. Holostar with Clank is mostly machines: bring its objects, and what kills
there kills here, such as the freezing pools of the Thran asteroids.

### Pieces of other planets

Two of the lists at the foot are of what the planets themselves are made of. Choose the planet above the
pictures.

- **Areas** are squares of a planet, 32 units wide: its ground with all that stands on it. Put one down, and
  the panel on the right has pictures of what is round it there: click one and it goes where it belongs,
  without a seam, or **All of them**. The ground is at the height you put it.
- **Scenery** is single buildings, rocks, pipes and plants, the biggest first, to be made larger or smaller.

You can stand on all of it and bump into it, unless "Solid" is off, and it can go to and fro. What has no
floor on its own planet, such as the houses far away, has none here. All of it may reach down into the lava.

It needs the levels extracted from your disc, which OpenRAC has made. A challenge's file says only which
planet and which number: whoever plays it has the scenery from their own disc. The mod puts an area together
the first time it is used and keeps it in its own folder (`areas`), which can be deleted at any time.

## Share

**Export** writes the challenge's file and copies it as text; **Import from the clipboard** takes such
a text. The files are in `%LOCALAPPDATA%\openrac\mod-data\annihilation-creator\challenges`: put one
there, and it is in the list.

```json
{
  "format": "openrac-annihilation-challenge",
  "version": 1,
  "name": "Two Planets",
  "rules": { "hero": "ratchet", "time_limit": 120, "weapon": "Any", "turret": "rounds", "obstacles": "rounds", "max_alive": 12 },
  "rounds": [
    {
      "items": "crates",
      "obstacles": { "centre": "turret", "spinning_traps": true, "shock_traps": false },
      "enemies": [
        { "class": "16BD", "count": 6, "look": "Tiger" },
        { "class": "1625", "level": 5, "count": 2, "delay": 5, "scale": 1.5 }
      ],
      "allies": [ { "class": "1A92", "count": 2 } ]
    }
  ]
}
```

A challenge with a dropship's `crew`, `loads`, `leaves` or `stops` has `"version": 3`. A course has 2, or 3 with
objectives, barricades, `tilt` or `lean`, and a `course` in place of the `rounds`. Places are right, ahead and up from the
middle of the pad where it starts, in the game's units (a floor is 4 wide); `turn` is in degrees to the left.

```json
{
  "format": "openrac-annihilation-challenge",
  "version": 2,
  "name": "Short Walk",
  "rules": { "hero": "ratchet", "music": { "planet": 4, "track": 2 } },
  "course": {
    "lives": 5,
    "start": { "at": [0, 0, 0] },
    "finish": { "at": [0, 30, 2] },
    "checkpoints": [ { "at": [0, 16, 0] } ],
    "pieces": [
      { "piece": "floor", "at": [0, 8, 0] },
      { "piece": "falling floor", "at": [0, 12, 0], "holds": 1 },
      { "piece": "floor", "at": [0, 16, 0] },
      { "piece": "floor", "at": [0, 20, 0], "move": [0, 4, 2], "takes": 3, "waits": 1 },
      { "piece": "scenery", "level": 4, "area": 5863, "at": [0, 60, 0] },
      { "piece": "scenery", "level": 4, "structure": 6500, "at": [-6, 22, 0], "scale": 0.3, "solid": true },
      { "piece": "round floor", "at": [0, 30, 2] }
    ],
    "enemies": [ { "class": "16BD", "at": [0, 32, 2], "turn": 180, "notices": 15, "roams": 2, "teleports": true } ]
  }
}
```

| Member | Values | Left out |
|---|---|---|
| `rules.hero` | `"ratchet"`, `"clank"`, `"giant clank"`, `"none"` to watch | `"ratchet"` |
| `rules.time_limit` | seconds, 0 none, up to 540 | 0 |
| `rules.no_damage`, `health_drain`, `weapon_roulette` | true, false | false |
| `rules.weapon` | a weapon's name as in the editor, `"Any"` | `"Any"` |
| `rules.turret` | `"rounds"`, `"always"`, `"never"` | `"rounds"` |
| `rules.obstacles` | `"rounds"`, `"fixed"`, `"shuffle"`, `"off"` | `"rounds"` |
| `rules.max_alive` | 1 to 24: other levels' enemies at once | 12 |
| `rules.music` | `planet`, a level from 1 to 36, and `track`, which of its pieces from 1 on | the arena's own |
| `items` | `"none"`, `"crates"`, `"special"` | `"none"` |
| `obstacles.centre` | `"off"`, `"pedestal"`, `"turret"` | `"off"` |
| `class` | the moby's class in hexadecimal | needed |
| `level` | 1 to 36 | its usual level |
| `count` | 1 to 40; an ally 1 to 20 | needed |
| `delay` | 0 to 60 seconds after the round starts | 0 |
| `scale` | 0.25 to 4 | 1 |
| `health` | 1 to 30000, `"Default"` as the game has it on that level | `"Default"` |
| `damage` | 0 to 20, times what its attacks do | 1 |
| `look` | a look's name as in the editor, `"Default"` as the game has it | `"Default"` |
| `crew` | of a dropship (`1A90`): a list of whom it brings, each with `class`, `level`, `count`, `scale`, `health`, `damage`, `look` | the game's |
| `loads` | of a dropship: how often it brings them, 0 to 20 | 3 |
| `leaves` | of a dropship: whether it flies away after that | false |
| `required` | whether the round waits for them (enemies only) | true for the tried enemies |

And in a course:

| Member | Values | Left out |
|---|---|---|
| `planet` | the level the course is on, 1 to 36 | the canyon |
| `lives` | 0 to 99, 0 for no end of them | 0 |
| `starts_over` | whether all of it starts over after a death, and not only from the last checkpoint | true with objectives |
| `piece` | `"floor"`, `"round floor"`, `"falling floor"`, `"fire floor"`, `"block"`, `"wall"`, `"gate"`, `"wooden crate"`, `"ammo crate"`, `"nanotech crate"`, `"metal crate"`, `"explosive crate"`, `"barricade"`, `"object"` | needed |
| `at`, `turn` | three numbers; 0 to 359 | needed; 0 |
| `move`, `takes`, `waits` | how far to and fro; seconds one way, and at either end | stands still; 3; 1 |
| `holds` | seconds, of a falling floor | 1 |
| `burns`, `rests`, `late` | seconds, of a fire floor; `late` is how long before it first burns | 1; 1.5; 0 |
| `class`, `level`, `scale`, `runs` | of an object; `runs` lets it do what it does | `runs` false |
| `tilt`, `lean` | of an object: whole degrees it is laid back and over to a side, -180 to 180 | 0; 0 |
| `level` | of a barricade: whose walls it has, 4, 12, 18 or 26 | 4 |
| `notices`, `roams` | of an enemy or ally: 0 to 100, and 0 to 60 units | 25; 6 |
| `teleports` | of an enemy or ally: it comes once you are that near | false |
| `objective` | of an enemy or ally: which objective it comes with, from 1 on; 0 for the start | 0 |
| `stops` | of a dropship: up to 5 more places, each with `at` and `turn`, where it lets some down | none |
| `delay` | of an enemy or ally: 0 to 60 seconds until it comes | 0 |
| `times` | of an enemy or ally: how often it comes, 0 to 99, 0 without end | 1 |
| `marks`, `drops` | of an enemy from a mission: the numbers that say how it goes about on that planet, up to 40, and of a saucer whom it lets down, up to 10 | none |
| `freely` | of one with `marks`: it does as others do all the same | false |
| `objectives` | a list, each with `goal` (`"reach"`, `"defeat"`, `"hold"`) and `at` | none |
| `order` | of an objective: what the player reads, up to 60 letters | what the goal is called |
| `within`, `seconds` | how near to reach it, 2 to 40 units; how long to hold out, up to 600 | 5; 30 |

At most 200 pieces (a round floor counts as two), 250 enemies and allies, 10 checkpoints and 20 objectives. An enemy of a course is only waited for with `"required": true`.

At most 100 rounds, 10 kinds of enemy and 4 of ally in a round. A name the mod does not know is an
error that says where it is.

## What to know

- The arena runs a custom challenge in place of one of its own (number 8), whose record comes back at
  the end. It pays no prize and marks nothing in the save.
- Copying one of the arena's courses reads it from your own game. What you share of it is
  places and class numbers.
- Enemies on a course keep to the floor they stand on, as well as they can.
- The Clanks have no weapons and cannot use the turret, so those rules are Ratchet's.
  - Clank has his four health and loses one a hit, whatever hits him.
  - Giant Clank stands twelve times what Ratchet does. Circle fires his missiles, triangle a charged
    shot, L1 aims, and he crushes what he lands on.
- Enemies of other levels leave no bolts and no experience.
- The arena's fighters come from its pools, so a round has room for only so many (the editor says).
- PAL only: NTSC-U has no table of its levels' classes in the port yet.

## Build

`CMakeLists.txt` says how. `ctest` runs the tests of the file format, the editor, the builder
and its panels, without the game. `tools/names.txt` has the name of every class; `tools/gen_mobys.py` makes
`src/mobys_data.inc` from it and the disc, and `src/health_data.inc`, the enemies' own health.
`tools/gen_gui.py` makes `src/gui_data.inc`, where each level has the game's menu functions.

## Credits

Up Your Arsenal is by Insomniac Games; this holds none of its data. What the arena's code does was read
in [rac3-decomp](https://github.com/OpenRAC/rac3-decomp). `src/json.hpp` and `src/json.cpp` come from
TheBoso's Possession mod. MIT license.
