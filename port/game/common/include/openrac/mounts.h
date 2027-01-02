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

/* The kinds of attacks. */
enum { OPENRAC_ATTACK_MELEE = 1 };

/* An attack of a creature. Lengths are in the world's units, angles in radians, times in frames of its
 * sequence. */
typedef struct openrac_creature_attack {
    int32_t kind;   /* OPENRAC_ATTACK_* */
    int32_t action; /* the action it is */
    int32_t then;   /* the action after it, 0 for none */
    int32_t joint;  /* the joint that hurts */
    float reach;    /* how near its target is to be, */
    float angle;    /* and how far off straight ahead at the most */
    float from, to; /* the frames it hurts on */
    float radius;   /* how far from the joint */
    float damage;
    float push; /* how hard it pushes whom it hits */
    float back; /* how fast it goes back in the action after it, a second */
} openrac_creature_attack;

/* How a creature behaves. Speeds are for a second. */
typedef struct openrac_creature {
    float scale[2]; /* how many times its class's size it is, from and to */
    float health;
    float radius, height; /* its body */
    float step, drop;     /* how high a step it climbs, and how deep one it goes down */
    float speed, acceleration;
    float turn, turn_acceleration;
    float sight, sight_height; /* how far it sees, and how far up and down */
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
