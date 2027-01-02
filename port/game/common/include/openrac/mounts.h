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

#define OPENRAC_CREATURE_ATTACKS 8
#define OPENRAC_CREATURE_FIDGETS 4
#define OPENRAC_ATTACK_SHOTS 8
#define OPENRAC_CREATURE_SEQUENCES 128

/* What differs between one that fights the hero and one on the hero's side. */
enum { OPENRAC_SIDE_FOE = 0, OPENRAC_SIDE_FRIEND = 1, OPENRAC_SIDES = 2 };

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
    int32_t other;  /* and a second one, which shots take turns with, -1 for none */
    int32_t held;   /* it is a joint of what the creature holds */
    float near;     /* how far its target is to be at the least, */
    float reach;    /* and at the most, */
    float angle;    /* and how far off straight ahead at the most */
    float damage;   /* of each shot, for shots */
    float back;     /* how fast it goes back in the action after it, a second */
    openrac_creature_leap leap, leap_after; /* its leap in it, and in the action after it */
    openrac_creature_step step, step_after; /* its step aside in the action before it, and in the one after it */
    int32_t rest_least, rest_most; /* the ticks from its end to the next attack */
    float dash, dash_gain;     /* how fast it goes on ahead in it, 0 for not at all, how fast it gets so, */
    float dash_from, dash_to;  /* the frames it does so on, */
    int32_t dash_follows;      /* and whether it turns after its target then */
    int32_t repeats;           /* how many times its action plays, each time as if it were the first */
    int32_t often;             /* how many times as likely it is as an attack with 1 here */
    /* Melee. */
    float from, to; /* the frames it hurts on */
    float radius;   /* how far from the joint */
    float zap;      /* how long a spark goes from the joint to its target, and hurts all along, 0 for none, */
    uint32_t zap_colour;
    float push;     /* how hard it pushes whom it hits */
    /* Shots. */
    int32_t shot_count;
    float shots[OPENRAC_ATTACK_SHOTS]; /* the frames they are fired on */
    float speed;                       /* how fast they fly, a second */
    float spread;                      /* how far off they go at random, */
    float strays;    /* and how much the last goes where the muzzle points, 0 to 1 */
    int32_t missile; /* the class that flies, as it goes by here, or OPENRAC_MISSILE_OWN; 0 for a shot: */
    int32_t look;    /* its kind, 0 to 6 */
    int32_t colour[OPENRAC_SIDES]; /* the team whose colour they have, -1 for their kind's own */
    float flash;     /* how big the flash at the muzzle is, 0 for none, */
    uint32_t light[OPENRAC_SIDES]; /* and its colour */
} openrac_creature_attack;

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
    float hover;  /* how high over the ground it flies, */
    float over;   /* and, when it fights, over the middle of whom it fights: with follows_up */
    int32_t follows_up;
    float leans;  /* how far it leans at its full speed */
    float sight, sight_height; /* how far it sees, and how far up and down */
    int32_t holds, holds_joint; /* the class of what it holds, 0 for nothing, and the joint it is at */
    int32_t holds_parts; /* as parts, of what it holds */
    int32_t upper; /* what it holds is its upper half: it stands upright there, and moves as it does, */
    int8_t upper_plays[OPENRAC_CREATURE_SEQUENCES]; /* with this sequence to each of its own, -1 for none */
    int32_t fidget_count, attack_count;
    int32_t fidgets[OPENRAC_CREATURE_FIDGETS]; /* the actions it does when nothing is about */
    openrac_creature_attack attacks[OPENRAC_CREATURE_ATTACKS];
} openrac_creature;

/* What a missile leaves behind. */
enum { OPENRAC_TRAIL_NONE = 0, OPENRAC_TRAIL_SMOKE = 1, OPENRAC_TRAIL_FLAME = 2, OPENRAC_TRAIL_GLOW = 3 };

/* How a class flies that a creature fires: straight on, in an arc with a gravity, or after its target with
 * a turn. Speeds are for a second, angles in radians. */
typedef struct openrac_missile {
    float scale;        /* how many times its class's size it is */
    float size;         /* how near it has to come to what it meets */
    float blast;        /* how far it hurts from where it ends, 0 for only whom it meets */
    float life;         /* the seconds it flies at the most */
    float acceleration; /* for what homes */
    float gravity;
    float lands; /* the seconds an arc takes, 0 for as long as its speed has it */
    float turn;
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
} openrac_missile;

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

#ifdef __cplusplus
}
#endif

#endif
