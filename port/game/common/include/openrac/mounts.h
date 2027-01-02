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

#define OPENRAC_CREATURE_ATTACKS 4
#define OPENRAC_CREATURE_FIDGETS 4
#define OPENRAC_ATTACK_SHOTS 8
#define OPENRAC_CREATURE_SEQUENCES 128

/* What differs between one that fights the hero and one on the hero's side. */
enum { OPENRAC_SIDE_FOE = 0, OPENRAC_SIDE_FRIEND = 1, OPENRAC_SIDES = 2 };

/* The kinds of attacks. */
enum { OPENRAC_ATTACK_MELEE = 1, OPENRAC_ATTACK_SHOT = 2 };

/* What is left to do of one that is dead, as the game numbers it: it fades, or blows up where it is. */
enum { OPENRAC_DIES_FADES = 1, OPENRAC_DIES_EXPLODES = 2 };

/* An attack of a creature. Lengths are in the world's units, angles in radians, times in frames of its
 * sequence. */
typedef struct openrac_creature_attack {
    int32_t kind;   /* OPENRAC_ATTACK_* */
    int32_t before; /* the action before it, 0 for none */
    int32_t action; /* the action it is */
    int32_t then;   /* the action after it, 0 for none, */
    int32_t taunt;  /* and the one instead when it hit somebody, 0 for the same */
    int32_t joint;  /* the joint that hurts, or that shots come from */
    int32_t held;   /* it is a joint of what the creature holds */
    float near;     /* how far its target is to be at the least, */
    float reach;    /* and at the most, */
    float angle;    /* and how far off straight ahead at the most */
    float damage;   /* of each shot, for shots */
    float back;     /* how fast it goes back in the action after it, a second */
    int32_t rest_least, rest_most; /* the ticks from its end to the next attack */
    /* Melee. */
    float from, to; /* the frames it hurts on */
    float radius;   /* how far from the joint */
    float push;     /* how hard it pushes whom it hits */
    /* Shots. */
    int32_t shot_count;
    float shots[OPENRAC_ATTACK_SHOTS]; /* the frames they are fired on */
    float speed;                       /* how fast they fly, a second */
    float spread;                      /* how far off they go at random, */
    float strays;    /* and how much the last goes where the muzzle points, 0 to 1 */
    int32_t look;    /* the kind of shot of Deadlocked's, 0 to 6 */
    int32_t colour[OPENRAC_SIDES]; /* the team whose colour they have, -1 for their kind's own */
    float flash;     /* how big the flash at the muzzle is, 0 for none, */
    uint32_t light[OPENRAC_SIDES]; /* and its colour */
} openrac_creature_attack;

/* How a creature behaves. Speeds are for a second. */
typedef struct openrac_creature {
    float scale[2]; /* how many times its class's size it is, from and to */
    float health;
    int32_t dies; /* OPENRAC_DIES_* */
    int32_t palette[OPENRAC_SIDES]; /* the palette of its class it is drawn with, 0 for the first */
    float radius, height; /* its body */
    float step, drop;     /* how high a step it climbs, and how deep one it goes down */
    float speed, acceleration;
    float roams; /* its speed when nothing is about */
    float turn, turn_acceleration;
    float keeps; /* how near it goes to whom it fights, 0 for as near as its attacks need */
    float sight, sight_height; /* how far it sees, and how far up and down */
    int32_t holds, holds_joint; /* the class of what it holds, 0 for nothing, and the joint it is at */
    int32_t upper; /* what it holds is its upper half: it stands upright there, and moves as it does, */
    int8_t upper_plays[OPENRAC_CREATURE_SEQUENCES]; /* with this sequence to each of its own, -1 for none */
    int32_t fidget_count, attack_count;
    int32_t fidgets[OPENRAC_CREATURE_FIDGETS]; /* the actions it does when nothing is about */
    openrac_creature_attack attacks[OPENRAC_CREATURE_ATTACKS];
} openrac_creature;

/* A mounted class. Its data and its creature stay for as long as the program runs. */
typedef struct openrac_mounted_class {
    const uint8_t* data;
    uint32_t data_size;
    const openrac_creature* creature; /* NULL for one that only stands there */
} openrac_mounted_class;

/* Finds the class that goes by number `oclass` in the mount of level `level`. Returns 1 and writes it
 * to `out`, or 0: no such mount, no such class, or data that cannot be read. */
int openrac_game_mounted_class(int oclass, int level, openrac_mounted_class* out);

#ifdef __cplusplus
}
#endif

#endif
