/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The other games that are mounted (docs/port/DMOD.md), for the game's own host files: the data of a
 * class of theirs in the running game's layout, and how a creature of theirs behaves. */
#ifndef OPENRAC_MOUNTS_H
#define OPENRAC_MOUNTS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Where a class is named together with its level, a mounted one's level is this and its game's number:
 * 203 for Up Your Arsenal. No game has as many levels. */
#define OPENRAC_MOUNT_LEVEL 200

#define OPENRAC_CREATURE_ATTACKS 12
#define OPENRAC_CREATURE_FIDGETS 4
#define OPENRAC_ATTACK_SHOTS 16
#define OPENRAC_ATTACK_BRINGS 4
#define OPENRAC_ATTACK_MARKS 4
#define OPENRAC_CREATURE_SEQUENCES 128
#define OPENRAC_CREATURE_BLADES 4
#define OPENRAC_CREATURE_HELD 12
#define OPENRAC_CREATURE_PARTS 15

/* What differs between one that fights the hero and one on the hero's side. */
enum { OPENRAC_SIDE_FOE = 0, OPENRAC_SIDE_FRIEND = 1, OPENRAC_SIDE_NEUTRAL = 2, OPENRAC_SIDES = 3 };

/* The kinds of attacks. */
enum { OPENRAC_ATTACK_MELEE = 1, OPENRAC_ATTACK_SHOT = 2 };

/* What is left to do of one that is dead, as the game numbers it: it fades, blows up where it is,
 * or splashes. */
enum { OPENRAC_DIES_FADES = 1, OPENRAC_DIES_EXPLODES = 2, OPENRAC_DIES_SPLASHES = 5 };

/* What an attack has for its missile when Deadlocked's own flies: the one its turrets fire. */
#define OPENRAC_MISSILE_OWN 0x1B1E

/* A leap in an action: how fast it goes ahead (back, when under 0), a second, how high it gets, and the frames
 * it leaves the ground on, is highest on, and is down again on. Also how fast it goes to its left then, and how
 * near its target it comes down, 0 for no matter where that is: its speed is what takes it there. */
typedef struct openrac_creature_leap {
    float speed, rise;
    float from, highest, lands; /* lands: 0 for no leap */
    float aside, near;
} openrac_creature_leap;

/* A step to its left in an action, to its right with a speed under 0. Frames as above. */
typedef struct openrac_creature_step {
    float speed;
    float from, to;
} openrac_creature_step;

/* An attack of a creature. Lengths are in the world's units, angles in radians, times in frames of its
 * sequence. */
typedef struct openrac_creature_attack {
    int32_t kind;   /* OPENRAC_ATTACK_* */
    int32_t before; /* the action before it, 0 for none */
    int32_t action; /* the action it is, */
    int32_t above, above_then; /* or only its upper half plays these sequences, the second -1 for none, and
                                * its legs go on: above is -1 for an attack that is an action */
    int32_t follows; /* it is made right after the attack before it in the list, and not by itself */
    int32_t then;   /* the action after it, 0 for none, */
    int32_t taunt;  /* and the one instead when it hit somebody, 0 for the same */
    int32_t joint;  /* the joint that hurts, or that shots come from */
    int32_t other;  /* and a second one, which shots take turns with, and to which all along the line from the
                     * first is hurt by a melee, -1 for none */
    int32_t held[2]; /* they are joints of a thing the creature holds: its place in that list and one, 0 for the
                      * creature itself */
    float near;     /* how far its target is to be at the least, */
    float reach;    /* and at the most, */
    float angle;    /* and how far off straight ahead at the most */
    float damage;   /* of each shot, for shots */
    float back;     /* how fast it goes back in the action after it, a second */
    openrac_creature_leap leap, leap_after; /* its leap in it, and in the action after it */
    openrac_creature_step step, step_after; /* its step aside in the action before it, and in the one after it, */
    openrac_creature_step step_in;          /* and in itself, each time it plays */
    int32_t rest_least, rest_most; /* the ticks from its end to the next attack */
    float dash, dash_gain;     /* how fast it goes on ahead in it, 0 for not at all, how fast it gets so, */
    float dash_from, dash_to;  /* the frames it does so on, */
    int32_t dash_follows;      /* and whether it turns after its target then */
    int32_t repeats;           /* how many times its action plays, each time as if it were the first */
    int32_t often;             /* how many times as likely it is as an attack with 1 here */
    float start;               /* the key frame its action starts on, */
    float ends;                /* and the frame it ends on, 0 for its last */
    int32_t walks;             /* a player who goes about as it goes on meanwhile */
    float health_least, health_most; /* it is made with more than the one share of its health left, and up to the
                                      * other, */
    float marks[OPENRAC_ATTACK_MARKS]; /* or once as it comes down to each of these, and then before any other: */
    int32_t mark_count;                /* 0 for none */
    int32_t turn; /* those that say so take turns: which one, from 0 on, -1 for one that is made at any time */
    /* Melee. */
    float from, to; /* the frames it hurts on */
    float radius;   /* how far from the joint */
    float bursts;   /* how big it blows up as it does, at the first of them or at its target; 0 for not */
    float zap;      /* how long a spark goes from the joint to its target, and hurts all along, 0 for none, */
    uint32_t zap_colour;
    float push;     /* how hard it pushes whom it hits */
    /* Shots. */
    int32_t shot_count;
    float shots[OPENRAC_ATTACK_SHOTS]; /* the frames they are fired on */
    float speed;                       /* how fast they fly, a second */
    float spread;                      /* how far off they go at random, */
    float strays;    /* and how much the last goes where the muzzle points, 0 to 1 */
    float sweeps[2]; /* and how far to the left of it the first and the last go, a fan */
    int32_t barrel;  /* along which axis of the joint that is, 1 to 3, or -1 to -3 against it;
                      * 0 for the one that points most where it looks */
    int32_t missile; /* the class that flies, as it goes by here, or OPENRAC_MISSILE_OWN; 0 for a shot: */
    int32_t brings[OPENRAC_ATTACK_BRINGS]; /* or it lets out creatures, one of these classes for each shot, */
    int32_t brings_count;                  /* 0 for not, */
    int32_t brings_most;                   /* while so many of those it let out are about at the most, */
    float brings_speed, brings_up;         /* thrown ahead so fast and so steeply, or dropped with no speed; */
    int32_t look;    /* its kind, 0 to 6 */
    int32_t colour[OPENRAC_SIDES]; /* the team whose colour they have, -1 for their kind's own */
    float flash;     /* how big the flash at the muzzle is, 0 for none, */
    uint32_t light[OPENRAC_SIDES]; /* and its colour */
    int32_t bolt; /* how what it fires, or its spark, is drawn: openrac_game_bolt's number, -1 for
                   * as above */
} openrac_creature_attack;

/* A blade of light between two of its joints: openrac_game_bolt's number. With a length it goes from the
 * one so far along the x axis of the joint `to`. */
typedef struct openrac_creature_blade {
    int32_t bolt;
    int32_t from, to;
    float length; /* 0: to that joint itself; less: against the axis */
    float draws;  /* out only while it fights, the seconds that takes; 0: always out */
} openrac_creature_blade;

/* A thing at a joint of a creature. It turns about its own z axis, at the second speed while it attacks. */
typedef struct openrac_creature_held {
    int32_t number, joint; /* joint: -1 for where the creature itself is, and turned as it is */
    float at[3];           /* how far from there, along the axes there, at the creature's own size */
    int32_t sequence;      /* what it plays by itself, over and over, -1 for nothing */
    float trails; /* it goes after the one before it in the list, the first after the creature, and stays so far
                   * behind: a chain; 0 for one that is at its joint */
    float until;  /* the share of the creature's health under which it is gone, 0: never */
    int32_t above;  /* that is a joint of the first thing it holds, its upper half */
    int32_t turned; /* the axes of the joint that are turned round for it, a bit for each */
    int32_t parts;
    float scale;    /* how many times its class's size */
    float spins[2]; /* a second */
} openrac_creature_held;

/* How a creature behaves. Speeds are for a second. */
typedef struct openrac_creature {
    float scale[2]; /* how many times its class's size it is, from and to */
    float health;
    int32_t dies; /* OPENRAC_DIES_* */
    float splash; /* how far it splashes, and the colour of that */
    uint32_t splash_colour;
    int32_t parts; /* the parts of its model that are drawn beside its mesh, a bit for each */
    int32_t palette[OPENRAC_SIDES]; /* the palette of its class it is drawn with, 0 for the first */
    float radius, height; /* its body */
    float step, drop;     /* how high a step it climbs, and how deep one it goes down */
    float speed, acceleration;
    float roams; /* its speed when nothing is about */
    float turn, turn_acceleration;
    float retreats; /* how far it goes away from whom it fights until its next attack, 0 for not at all */
    float keeps; /* how near it goes to whom it fights, 0 for as near as its attacks need */
    float circles_near, circles_far; /* it runs from place to place this far from whom it fights, 0 for not, */
    int32_t waits_least, waits_most; /* and stays at each for so many ticks, or until it has shot there when none
                                      * of its attacks is its upper half's */
    int32_t flies;
    float rises;  /* its speed up and down where it stands */
    float hover;  /* how high over the ground it flies, */
    float over;   /* and, when it fights, over the middle of whom it fights: with follows_up */
    int32_t follows_up;
    float leans;  /* how far it leans at its full speed */
    float sight, sight_height; /* how far it sees, and how far up and down */
    int32_t held_count;
    openrac_creature_held held[OPENRAC_CREATURE_HELD]; /* the first is what its attacks and `upper` mean */
    float sheds[OPENRAC_CREATURE_PARTS]; /* the share of its health under which each part comes off, 0: never */
    int32_t notices; /* the action it does when it first sees whom it fights, 0 for none, */
    float notices_often; /* and how often, 0 to 1 */
    int32_t jumps; /* the action it is in when it jumps for a player, 0 for none */
    int32_t upper; /* what it holds is its upper half: it stands upright there, and moves as it does, */
    int8_t upper_plays[OPENRAC_CREATURE_SEQUENCES]; /* with this sequence to each of its own, -1 for none */
    int32_t fidget_count, attack_count;
    int32_t fidgets[OPENRAC_CREATURE_FIDGETS]; /* the actions it does when nothing is about */
    openrac_creature_attack attacks[OPENRAC_CREATURE_ATTACKS];
    int32_t tints; /* each of its bolts is so many, one after the other, and it has one of them */
    int32_t blade_count;
    openrac_creature_blade blades[OPENRAC_CREATURE_BLADES];
} openrac_creature;

/* What a missile leaves behind. */
enum { OPENRAC_TRAIL_NONE = 0, OPENRAC_TRAIL_SMOKE = 1, OPENRAC_TRAIL_FLAME = 2, OPENRAC_TRAIL_GLOW = 3 };

/* How a class flies that a creature fires: straight on, in an arc with a gravity, after its target with a
 * turn, or up, out of sight and down on its target. Speeds are for a second, angles in radians. */
typedef struct openrac_missile {
    float scale;        /* how many times its class's size it is */
    float size;         /* how near it has to come to what it meets */
    float blast;        /* how far it hurts from where it ends, 0 for only whom it meets */
    float life;         /* the seconds it flies at the most */
    float acceleration; /* for what homes */
    float gravity;
    float lands; /* the seconds an arc takes, 0 for as long as its speed has it */
    float turn;
    float starts_up;    /* how much steeper it starts than it is aimed, */
    float climbs;       /* how far over its target what homes flies, */
    float rise_within, rise_climbs, rise_speed, rise_turn; /* from how near it climbs to dive, */
    float dive_within, dive_speed;                         /* and from how near it dives */
    float rolls;
    float tumbles; /* head over heels */
    float burst;   /* how big it blows up, 0 for not at all */
    float splash;  /* how far it splashes, 0 for not at all, */
    uint32_t splash_colour;
    int32_t trail; /* OPENRAC_TRAIL_* */
    float trail_size;
    uint32_t trail_colour; /* of a flame */
    float glow; /* how big the light about it is, 0 for none, */
    uint32_t glow_colour;
    float behind; /* and how far behind its middle that is, and its trail begins */
    float drops_from;  /* it comes down from so high over its target, 0 for one that does not: */
    float drops_after; /* the seconds it goes up, smaller and smaller, */
    float drops_ahead; /* so far ahead for each unit up, */
    float drops_marks; /* and those a mark is on the ground before it comes, */
    float drops_size;  /* half as wide as this */
    float drops_strays, drops_straight; /* how far beside its target, and how often right on it, 0 to 1 */
} openrac_missile;

/* ---- Bolts: how what a creature fires is drawn, and how it flies ---- */

#define OPENRAC_BOLT_LAYERS 12
#define OPENRAC_BOLT_PUFFS 12
#define OPENRAC_BOLT_SPEEDS 3
#define OPENRAC_BOLT_SWELLS 8
#define OPENRAC_BOLT_POINTS 32 /* of an arc */
#define OPENRAC_BOLT_PLACES 16 /* of a trail */

enum { OPENRAC_MIX_ADD = 0, OPENRAC_MIX_NORMAL = 1, OPENRAC_MIX_FULL = 2, OPENRAC_MIX_EITHER = 3 };

/* A strip along its way that faces the camera, a square that does, four corners fixed to its way, a
 * jagged line, and a ribbon through where a blade was. */
enum {
    OPENRAC_LAYER_STRIP = 0, OPENRAC_LAYER_BALL = 1, OPENRAC_LAYER_PLANE = 2, OPENRAC_LAYER_ARC = 3,
    OPENRAC_LAYER_TRAIL = 4
};

/* Colours are in the game's order with their own alpha, 0x80 for all of it. Two are the front's and
 * the back's. Widths are half widths, and two are so too. */
typedef struct openrac_bolt_layer {
    int32_t shape, picture, blend; /* OPENRAC_LAYER_*, an effect picture, OPENRAC_MIX_* */
    int32_t turned;      /* what goes along the picture is across it */
    int32_t whole;       /* it begins where the bolt does, and not `from` of its head */
    float from, to;      /* of a ball: to is where it is */
    float width[2], flickers[2]; /* and how much wider or thinner it is at random each time */
    int32_t as_one;      /* both ends alike */
    float shines[2];     /* and how bright, of 1 */
    uint32_t colour[OPENRAC_SIDES][2]; /* of a side, at the front and behind */
    float scroll;        /* the picture's way along it a second */
    float repeats;       /* how often it is on it, or on a piece of an arc; 0: a trail's middle */
    float per;           /* of a strip: how often on each unit of its length, 0 for `repeats` */
    float turns;         /* radians a second */
    int32_t turns_any;   /* or another way each time */
    float toward;        /* how far it is moved to the camera */
    int32_t times;       /* drawn so many times over */
    float corners[4][3]; /* ahead, left and up, for the picture's (0,0), (0,1), (1,0) and (1,1) */
    float strays;        /* how far each point of an arc is off, each time */
    int32_t copies, tapers, branches;
    float overlaps;      /* each piece by itself, this much longer at both ends */
    int32_t places;      /* of a trail: how many it remembers, */
    float edges[2];      /* from where to where on the joint's axis; both 0: the whole blade */
    int32_t swings;      /* only in an action */
    int32_t between;     /* and half a tick between each two, so that a fast swing is a curve */
} openrac_bolt_layer;

enum {
    OPENRAC_PUFF_HEAD = 0,
    OPENRAC_PUFF_TAIL = 1,
    OPENRAC_PUFF_ENDS = 2,
    OPENRAC_PUFF_RING = 3,
    OPENRAC_PUFF_WAY = 4,
};
enum { OPENRAC_PUFF_ALWAYS = 0, OPENRAC_PUFF_ON_WALL = 1, OPENRAC_PUFF_ON_SOMEBODY = 2 };

/* Particles that are made together. Two values are the least and the most. */
typedef struct openrac_bolt_puff {
    int32_t list, entry, among; /* their picture: one of so many from `entry` on */
    int32_t blend;
    int32_t count[2];
    float rate;       /* for what goes on: how often a second, 0 for each tick */
    int32_t on, at;   /* OPENRAC_PUFF_* */
    float along[2];   /* ahead of there; on the way, as a share from the tail to the head */
    float ring, ring_turns; /* how far from its way, and radians a second round it */
    float strays;
    uint32_t colour[OPENRAC_SIDES][2]; /* of a side, first and last */
    float life[2];
    float quick;      /* half of its change is done by then, 0 for evenly */
    float size[2], size_end[2]; /* half their diagonal */
    float spin;       /* radians a second */
    float speed[2], within; /* over the ground, so many radians off the way to the camera */
    float bursts[2];  /* any way there is, so many radians at the most off its own */
    float gathers[2]; /* it begins so far off, in such a way, and comes in by its end */
    float after[2];   /* it is there so many seconds later */
    float ray, ray_behind; /* a line so long along its way, its end so many times as wide; 0: none */
    float up[2], ahead[2], gravity;
    float near;       /* only so near the camera, 0 for always */
} openrac_bolt_puff;

typedef struct openrac_bolt_puffs {
    int32_t count;
    openrac_bolt_puff puffs[OPENRAC_BOLT_PUFFS];
} openrac_bolt_puffs;

typedef struct openrac_bolt_speed {
    float until, head, tail; /* until: 0 for the last */
} openrac_bolt_speed;

typedef struct openrac_bolt {
    int32_t speed_count; /* 0 for the attack's speed, and a tail that stays where it began */
    openrac_bolt_speed speeds[OPENRAC_BOLT_SPEEDS];
    int32_t at_joint;    /* its tail stays at the joint */
    float life;          /* seconds, 0 for as its attack has it */
    int32_t ends;        /* it ends then as if it hit */
    float size;          /* how near it has to come to somebody, 0 for a line */
    int32_t stays;       /* a beam: its head stops at what it meets, and it goes on */
    float least;         /* and its tail comes up to so near */
    int32_t through;     /* walls */
    float level;         /* it flies level, so high over the ground, 0 for not */
    int32_t across;      /* a bar across its way, half so long, which hurts all along */
    float across_from, across_speed, across_to;
    float grows_from, grows_speed; /* its layers' lengths, a share of 1; speed 0: at once */
    float narrows_after, narrows_speed, narrows_least; /* their widths; speed 0 for not */
    float near_within, near_to; /* so near the camera it is as small as that */
    float fades;         /* its last seconds */
    float swell_step;    /* of a flash: how big and how clear it is, step by step */
    int32_t swell_count;
    float swells[OPENRAC_BOLT_SWELLS], swell_alphas[OPENRAC_BOLT_SWELLS];
    float charges;       /* the seconds until what is there before it is as big as it gets */
    int32_t points;      /* the way of its arcs: how many, */
    float bow, bow_turns, far; /* how it leaves the tail (up, turned at random) and comes in, */
    float sways[2], swings[2]; /* how far that goes to and fro, and how many radians a second, */
    float path_strays, holds;  /* how far its points are off, and for how long it keeps them */
    int32_t layer_count;
    openrac_bolt_layer layers[OPENRAC_BOLT_LAYERS];
    /* What it leaves each tick, what is there while it is loaded, at the muzzle, where it ends, and
     * where a beam touches, each tick. */
    openrac_bolt_puffs leaves, charge, muzzle, impact, touch;
    int32_t flash;       /* the bolt that is its flash, -1 for none, */
    float flash_size;
    float dome;          /* how big the dome of where it ends is, 0 for none */
    uint32_t dome_colour[OPENRAC_SIDES];
} openrac_bolt;

/* Returns the bolt of number `index` in the mount of level `level`, NULL for none. It stays for as
 * long as the program runs. */
const openrac_bolt* openrac_game_bolt(int level, int index);

/* A mounted class. Its data and its creature stay for as long as the program runs. */
typedef struct openrac_mounted_class {
    const uint8_t* data;
    uint32_t data_size;
    const openrac_creature* creature; /* NULL for one that only stands there */
    const openrac_missile* missile;   /* NULL for one that does not fly */
} openrac_mounted_class;

/* Finds the class that goes by number `oclass` in the mount of level `level`. Returns 1 and writes it
 * to `out`, or 0: no such mount, no such class, or data that cannot be read. */
int openrac_game_mounted_class(int oclass, int level, openrac_mounted_class* out);

/* ---- Maps ---- */

/* A map goes by its mount's level times this and its own number there: 20340 for Up Your Arsenal's
 * level 40. */
#define OPENRAC_MAP_NUMBERS 100

/* A moby that a match on a map has, and a word that it is given: the rest is that of the first moby of
 * its class in the level that the match is loaded in. */
#define OPENRAC_PLAN_SIZE 512 /* the pixels a side */
#define OPENRAC_PLAN_FLOORS 11
#define OPENRAC_PLAN_SLOPE 12
#define OPENRAC_PLAN_EDGE 13
#define OPENRAC_PLAN_RIM 15

typedef struct openrac_map_moby {
    int32_t oclass; /* the running game's */
    float position[3], rotation[3], scale;
    int32_t light, colour[3];
} openrac_map_moby;

typedef struct openrac_map_word {
    int32_t moby, offset, value; /* which of the map's mobys, where in its variables, and the word */
} openrac_map_word;

/* A level of a mounted game that the running one can be played on. It stays for as long as the program
 * runs, but for its ground: until another map is asked for. */
typedef struct openrac_mounted_map {
    int32_t number;
    int32_t host;     /* the level of the running game it is loaded in the place of the ground of, */
    const char* name;
    const char* scenery; /* and the extracted level it is drawn as */
    const uint8_t* ground; /* its collision, as the running game reads it */
    uint32_t ground_size;
    const uint8_t* sky; /* and its sky, which has the same layout in both */
    uint32_t sky_size;  /* 0 for none */
    const uint8_t* settings; /* what its level's settings begin with */
    uint32_t settings_size;
    const uint8_t* lights; /* its sets of light, 64 bytes each */
    uint32_t lights_size;
    float start[4]; /* where one begins: x, y, z, and the way one faces */
    const int32_t* keeps; /* the classes of the running game's level that stay on it */
    int32_t keep_count;
    int32_t match_host; /* the level a match on it is loaded in, 0 for a map without matches */
    int32_t nodes;      /* and how many nodes to take it has */
    const openrac_map_moby* mobys;
    int32_t moby_count;
    const openrac_map_word* words;
    int32_t word_count;
    const uint8_t* cuboids; /* the tables of its cuboids and paths, which have the same layout in both */
    uint32_t cuboids_size;
    const uint8_t* paths;
    uint32_t paths_size;
    /* How it looks from above, a shade a pixel, two in a byte and the first in the low half, the row furthest
     * along y first: 0 for no ground, then OPENRAC_PLAN_FLOORS floors from the lowest to the highest, a slope,
     * a step, and the ground's end. NULL for none. */
    const uint8_t* plan;
    float plan_square[3]; /* the middle of what it shows, and its side */
} openrac_mounted_map;

/* Finds the map of number `number`. Returns 1 and writes it to `out`, or 0: no such map, or a ground
 * that cannot be read. */
int openrac_game_mounted_map(int number, openrac_mounted_map* out);

/* What stands on a map for its siege: two bases, and what is at the nodes. */
enum {
    OPENRAC_SIEGE_COMPUTER,
    OPENRAC_SIEGE_CORE,
    OPENRAC_SIEGE_GATLING, /* a base is open when it has none left */
    OPENRAC_SIEGE_TURRET,
    OPENRAC_SIEGE_VULCAN,
    OPENRAC_SIEGE_ENTRANCE, /* the pad that leads to a base's core, and the one that leads out */
    OPENRAC_SIEGE_EXIT,
    OPENRAC_SIEGE_DROIDS,
    OPENRAC_SIEGE_BALLS,
    OPENRAC_SIEGE_RANGER
};

/* Whose one is: of one of the two teams, 0 and 1, of nobody, or of whoever takes its node, and not there
 * before. */
#define OPENRAC_SIEGE_NOBODYS 2
#define OPENRAC_SIEGE_WAITS 3
#define OPENRAC_SIEGE_UNITS 128

typedef struct openrac_siege_unit {
    int32_t kind, oclass, team; /* OPENRAC_SIEGE_*, the mounted game's class, and whose it is */
    int32_t node;               /* the node it belongs to, -1 for none */
    float position[3], yaw, scale;
    float health, damage, range; /* 0 for its class's own */
    float vehicles;              /* its range where it is another for vehicles, else 0 */
    int32_t path;                /* the one it walks along, among the map's, -1 for none */
    int32_t other;               /* of a pad: the unit it leads to */
} openrac_siege_unit;

typedef struct openrac_siege_node {
    float position[3];
    float turns;    /* how often its crank goes round from one end to the other */
    int32_t guards; /* how many come for who takes it */
} openrac_siege_node;

typedef struct openrac_siege {
    const openrac_siege_node* nodes;
    int32_t node_count;
    const openrac_siege_unit* units;
    int32_t unit_count;
} openrac_siege;

/* The siege of map `number`, NULL for a map without one. It stays for as long as the program runs. */
const openrac_siege* openrac_game_mounted_siege(int number);

/* The number of the map at `place` in the list of those a match can be played on, 0 past the last. */
int openrac_game_match_map(int place);

#ifdef __cplusplus
}
#endif

#endif
