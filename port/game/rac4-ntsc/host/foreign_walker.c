/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: the Landstalkers a mod makes, which walk and fight.
 *
 * The enemy Landstalker is a gun (turret_update), which makes its own legs, or a base on the ground when its
 * settings say it has none: then it is an emplaced turret. By itself it only stands there. A second moby with
 * no model (mounted_gun_update), which the level places beside it, names the gun by its place in the moby
 * table, sits in it, and is what looks for targets, steers and fires. Here each gun gets such a gunner. The
 * zones and paths of the gunner's settings are its own level's: it gets a place to walk about in round where
 * it was asked for, and goes round whom it fights, which is the game's own rule for one with no path. */
#include "foreign_walker.h"

#include <math.h>
#include <string.h>

#include "foreign_arena.h"
#include "foreign_class.h"
#include "rac4_game.h"

int32_t rac4_slot_of(gaddr moby);
void func_0046BDD0(gaddr moby);  /* moby_delete */
gaddr func_00476690(gaddr moby); /* moby_get_damage_vars */
int func_00441088(gaddr from, gaddr to, int what, gaddr skip, int extra); /* coll_test_line */

enum {
    MOBY_POS = 0x10,
    MOBY_STATE = 0x20,
    MOBY_MODE = 0x34,
    MOBY_BEHAVIOR = 0x69,
    MOBY_UPDATE = 0xA8,
    MOBY_SETTINGS = 0xAC,
    MOBY_STATE_FLAGS = 0xBE
};

#define STATE_DEAD 0x80u
#define MODE_NO_UPDATE 0x02u
#define STATE_BEGUN 0x01u /* the first update of a state is over (moby_set_state) */

/* In the gun's settings (turret_init, gun_turret_reset): its target record, which its gunner puts in its
 * header, whether it has legs, them, its base, and whether it has a shield, which only an EMP takes down. */
enum { GUN_TARGET = 0xE0, GUN_HAS_LEGS = 0x224, GUN_LEGS = 0x228, GUN_BASE = 0x274, GUN_SHIELD = 0x281 };
#define GUN_BASE_CLASS 0x2738
#define LEGS_CLASS 0x2736
#define FOOT_CLASS 0x2737
#define LEGS_PARTS 0xD0u
#define LEGS_PART_COUNT 4u

/* In a damage record: whose it is, by the first three bits the heroes' (foreign_side.c). */
#define DAMAGE_FLAGS 0x2Cu
#define FLAGS_HEROS 7

/* A target record. */
enum { TARGET_CHOSEN = 0x10, TARGET_ZONE = 0x30, TARGET_RANGE = 0x34, TARGET_HEIGHT = 0x38 };
#define TARGET_FAR 60.0f
#define TARGET_HIGH 30.0f

/* The gunner's settings (mounted_gun_update), its states and its behaviour with nobody to fight. */
enum {
    GUNNER_OWN = 0x128, /* its record for an encounter: of none, ready from the start, in no zones */
    GUNNER_AT_START = 0x129,
    GUNNER_ZONES = 0x130,
    GUNNER_AREA = 0x140,
    GUNNER_WAY = 0x160, /* where it steers, up to 1 long */
    GUNNER_GOAL = 0x180,
    GUNNER_GUN = 0x1C0,
    GUNNER_ZONE_CALM = 0x1C4,
    GUNNER_ZONE_ROUSED = 0x1C8,
    GUNNER_WANDER = 0x1CC, /* a box of the level it walks about in, -1 to stand and look round */
    GUNNER_PATH = 0x1D0,
    GUNNER_BOUNDS = 0x1D4,
    GUNNER_STUCK = 0x1F8 /* updates it was kept from going on; after 20 it picks another goal */
};
enum { GUNNER_WALKS = 4, GUNNER_LOOKS = 5 };
#define GUNNER_CALM 2
#define STUCK_MOST 20

/* The level's boxes (struct Cuboid): see foreign_arena.c. */
#define BOXES 0x00221478u
#define BOX_SIZE 0x80u

/* It walks about so far from its middle, and one that follows the hero so far from them, once they are so far
 * away. */
#define WANDER 9.0f
#define FOLLOW_WANDER 10.0f
#define FOLLOW_FAR 17.0f
/* One that walks is kept from it when it is no further than this in so many updates. */
#define WALK_LEAST 0.5f
#define WALK_EVERY 60

/* Two keep apart from so near, all the more the nearer they are (mounted_gun_steer_apart). */
#define APART 18.0f
#define APART_HEADS 0.5f
/* Nearer than this their feet meet, and they back off. */
#define APART_LEAST 10.0f

/* Its legs climb whatever they are driven against, a cliff too, and the paths of a level keep them from it. So
 * the ground round it is looked at, one way after the other, so far out. A step higher than it is long, or a
 * wall, is no way to go. */
#define WAYS 8
#define WAY_STEP 2.0f
#define WAY_STEPS 2
#define WAY_DEEP 8.0f
#define WAY_TOWARDS 0.38f
#define WAY_LEAST 0.1f
#define WAY_OFF 0.4f
#define LINE_AT 0x480u /* in the gunner's own memory, past its box */
#define LINE_POINT 0x00239760u /* where the last line hit */
#define LINE_GROUND 2
/* Moved by hand so far in one update, it stays where it was put. */
#define MOVED 3.0f

#define WALKERS_MOST 64

typedef struct {
    gaddr gun, gunner; /* 0 for a free row */
    float middle[3];
    float was[3]; /* where it was WALK_EVERY updates ago */
    float last[3];
    int since;
    int way;        /* the next to look at */
    unsigned steep; /* a bit for each way it cannot go */
} Walker;

static Walker s_walkers[WALKERS_MOST];
static uint32_t s_loads;

static int is_of(gaddr moby, int oclass) {
    return moby != 0 && rac4_slot_of(moby) >= 0 && GREF(uint8_t, moby + MOBY_STATE) < STATE_DEAD
           && GREF(int16_t, moby + MOBY_OCLASS) == oclass;
}

/* Another program has other mobys. */
static void forget_old(void) {
    if (s_loads != rac4_program_loads()) {
        s_loads = rac4_program_loads();
        memset(s_walkers, 0, sizeof s_walkers);
    }
}

/* Returns the walker that `moby` is the gun or the gunner of, NULL for none. */
static Walker* walker_of(gaddr moby) {
    forget_old();

    for (int k = 0; moby != 0 && k < WALKERS_MOST; ++k) {
        if (s_walkers[k].gun == moby || s_walkers[k].gunner == moby) {
            return &s_walkers[k];
        }
    }

    return NULL;
}

int rac4_walker_fights(int oclass, uint32_t flags) {
    const uint32_t sides = OPENRAC_GAME_SPAWN_FROM_HOSTILE | OPENRAC_GAME_SPAWN_FROM_FRIENDLY
                           | OPENRAC_GAME_SPAWN_FROM_NO_HERO;

    return oclass == RAC4_WALKER && (flags & sides) != 0;
}

int rac4_walker_make(gaddr gun, gaddr gunner) {
    const gaddr own = GREF(gaddr, gun + MOBY_SETTINGS), settings = GREF(gaddr, gunner + MOBY_SETTINGS);
    const gaddr target = own + GUN_TARGET;
    Walker* w = NULL;

    forget_old();

    for (int k = 0; k < WALKERS_MOST && w == NULL; ++k) {
        w = !is_of(s_walkers[k].gun, RAC4_WALKER) ? &s_walkers[k] : NULL;
    }

    if (w == NULL) {
        return 0;
    }

    memset(w, 0, sizeof *w);
    w->gun = gun;
    w->gunner = gunner;
    memcpy(w->middle, G(gun + MOBY_POS), sizeof w->middle);
    memcpy(w->was, w->middle, sizeof w->was);
    memcpy(w->last, w->middle, sizeof w->last);

    /* Most that a level places are turrets. */
    GREF(uint8_t, own + GUN_HAS_LEGS) = 1;
    GREF(uint8_t, own + GUN_SHIELD) = 0;
    GREF(int32_t, target + TARGET_ZONE) = -1;
    GREF(float, target + TARGET_RANGE) = TARGET_FAR;
    GREF(float, target + TARGET_HEIGHT) = TARGET_HIGH;

    GREF(uint8_t, settings + GUNNER_OWN) = 1;
    GREF(uint8_t, settings + GUNNER_AT_START) = 1;
    GREF(int32_t, settings + GUNNER_ZONES) = -1;
    GREF(int32_t, settings + GUNNER_ZONES + 4u) = -1;
    GREF(int32_t, settings + GUNNER_GUN) = rac4_slot_of(gun);
    GREF(int32_t, settings + GUNNER_AREA) = -1;
    GREF(int32_t, settings + GUNNER_ZONE_CALM) = -1;
    GREF(int32_t, settings + GUNNER_ZONE_ROUSED) = -1;
    GREF(int32_t, settings + GUNNER_WANDER) = -1;
    GREF(int32_t, settings + GUNNER_PATH) = -1;
    GREF(int32_t, settings + GUNNER_BOUNDS) = -1;
    return 1;
}

/* Puts the box of `w` round its middle, and returns its number in the program that runs: as far from the
 * level's as it is. */
static int32_t write_box(const Walker* w, float size) {
    const gaddr table = GREF(gaddr, OPENRAC_DATA(BOXES));
    const gaddr from = GREF(gaddr, w->gunner + MOBY_SETTINGS) + RAC4_ARENA_AT;
    const gaddr at = from + ((table - from) & (BOX_SIZE - 1u));

    memset(G(at), 0, BOX_SIZE);

    for (gaddr i = 0; i < 3; ++i) {
        GREF(float, at + i * 0x14u) = size;
        GREF(float, at + 0x40u + i * 0x14u) = 1.0f / size;
        GREF(float, at + 0x30u + i * 4u) = w->middle[i];
    }

    GREF(float, at + 0x3Cu) = 1.0f;
    return (int32_t)(at - table) / (int32_t)BOX_SIZE;
}

/* Flat, from `a` to `b`. */
static float apart(const float a[3], const float b[3]) {
    const float x = b[0] - a[0], y = b[1] - a[1];

    return sqrtf(x * x + y * y);
}

/* Whoever follows the hero walks about near them, and sets out when they are away. */
static void follow_hero(Walker* w, const float at[3]) {
    const gaddr hero = rac4_hero_here(), gunner = w->gunner;

    if (hero == 0) {
        return;
    }

    memcpy(w->middle, G(hero + HERO_POSITION), sizeof w->middle);

    const float far = apart(w->middle, at);
    const int state = GREF(uint8_t, gunner + MOBY_STATE);

    if (far < FOLLOW_FAR || (state != GUNNER_WALKS && state != GUNNER_LOOKS)) {
        return;
    }

    const gaddr goal = GREF(gaddr, gunner + MOBY_SETTINGS) + GUNNER_GOAL;
    const float part = FOLLOW_WANDER / far;

    GREF(uint8_t, gunner + MOBY_STATE) = GUNNER_WALKS;
    GREF(uint8_t, gunner + MOBY_STATE_FLAGS) |= STATE_BEGUN;
    GREF(float, goal) = w->middle[0] + (at[0] - w->middle[0]) * part;
    GREF(float, goal + 4u) = w->middle[1] + (at[1] - w->middle[1]) * part;
    GREF(float, goal + 8u) = w->middle[2];
    GREF(float, goal + 12u) = 1.0f;
}

void rac4_walker_before(gaddr moby) {
    Walker* w = walker_of(moby);

    if (w == NULL || moby != w->gunner || !is_of(w->gun, RAC4_WALKER)) {
        return;
    }

    const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS), own = GREF(gaddr, w->gun + MOBY_SETTINGS);
    const rac4_noted_moby* noted = rac4_noted(w->gun);

    /* A turret stays where it is. */
    if (settings == 0 || own == 0 || noted == NULL || GREF(uint8_t, own + GUN_HAS_LEGS) == 0) {
        return;
    }

    const int follows = noted->follow != 0;

    if (apart(G(w->gun + MOBY_POS), w->last) > MOVED) {
        memcpy(w->middle, G(w->gun + MOBY_POS), sizeof w->middle);
    }

    memcpy(w->last, G(w->gun + MOBY_POS), sizeof w->last);

    GREF(int32_t, settings + GUNNER_WANDER) = write_box(w, follows ? FOLLOW_WANDER : WANDER);

    if (GREF(uint8_t, moby + MOBY_BEHAVIOR) != GUNNER_CALM) {
        w->since = 0;
        memcpy(w->was, G(w->gun + MOBY_POS), sizeof w->was);

        /* Where it fought last it walks about. */
        if (!follows) {
            memcpy(w->middle, w->was, sizeof w->middle);
        }

        return;
    }

    float at[3];

    memcpy(at, G(w->gun + MOBY_POS), sizeof at);

    if (follows) {
        follow_hero(w, at);
    }

    /* A wall, or the edge of the ground, keeps it from its goal. */
    if (++w->since >= WALK_EVERY) {
        if (GREF(uint8_t, moby + MOBY_STATE) == GUNNER_WALKS && apart(at, w->was) < WALK_LEAST) {
            GREF(int16_t, settings + GUNNER_STUCK) = STUCK_MOST + 1;
        }

        w->since = 0;
        memcpy(w->was, at, sizeof w->was);
    }
}

/* Its feet crush whoever they come down on. The game has those of one group of the level keep apart as they
 * walk, by this rule, and these are of none. A level sends out two or three at the most: more of them would
 * come to stand in one place, as all go for the same side of whom they fight. */
static void steer_apart(const Walker* w) {
    const rac4_noted_moby* noted = rac4_noted(w->gun);
    const gaddr hero = noted != NULL && noted->side == RAC4_SIDE_HEROS ? rac4_hero_here() : 0;
    const gaddr way = GREF(gaddr, w->gunner + MOBY_SETTINGS) + GUNNER_WAY;
    const float x = GREF(float, way), y = GREF(float, way + 4u), speed = sqrtf(x * x + y * y);
    const float* at = G(w->gun + MOBY_POS);
    float to_x = x, to_y = y, most = speed;

    /* An ally keeps off the hero too, who comes last. */
    for (int k = 0; k <= WALKERS_MOST; ++k) {
        const gaddr gun = k < WALKERS_MOST ? s_walkers[k].gun : 0;
        const int is_hero = k == WALKERS_MOST && hero != 0;

        if (!is_hero && (gun == w->gun || !is_of(gun, RAC4_WALKER))) {
            continue;
        }

        const float* other = is_hero ? G(hero + HERO_POSITION) : G(gun + MOBY_POS);
        const float far = apart(at, other);

        if (far <= 0.0f || far >= APART) {
            continue;
        }

        const float by_x = (other[0] - at[0]) / far, by_y = (other[1] - at[1]) / far;
        const float near = 2.0f - 2.0f * far * far / (APART * APART);

        if (by_x * x + by_y * y > APART_HEADS) {
            to_x -= by_x * (near < 1.0f ? near : 1.0f) * 0.5f;
            to_y -= by_y * (near < 1.0f ? near : 1.0f) * 0.5f;
        }

        if (far < APART_LEAST) {
            const float back = 2.0f * (1.0f - far / APART_LEAST);

            to_x -= by_x * back;
            to_y -= by_y * back;
            most = back > most ? back : most;
        }
    }

    const float size = sqrtf(to_x * to_x + to_y * to_y);

    most = most < 1.0f ? most : 1.0f;

    if (size > most) {
        to_x *= most / size;
        to_y *= most / size;
    }

    GREF(float, way) = to_x;
    GREF(float, way + 4u) = to_y;
}

/* Whether the game's line between two places hits the ground or a wall. In the loaded program. */
static int line_hits(const Walker* w, const float from[3], const float to[3]) {
    const gaddr line = GREF(gaddr, w->gunner + MOBY_SETTINGS) + RAC4_ARENA_AT + LINE_AT;

    memcpy(G(line), from, 3 * sizeof *from);
    memcpy(G(line + 0x10u), to, 3 * sizeof *to);
    GREF(float, line + 0x0Cu) = 1.0f;
    GREF(float, line + 0x1Cu) = 1.0f;
    return func_00441088(line, line + 0x10u, LINE_GROUND, 0, 0);
}

static void way_of(int way, float* x, float* y) {
    const float angle = (float)way * 6.2831855f / (float)WAYS;

    *x = cosf(angle);
    *y = sinf(angle);
}

/* Looks at the ground of the next way. */
static void look_round(Walker* w) {
    const unsigned bit = 1u << w->way;
    float at[3], down[3], x, y;

    way_of(w->way, &x, &y);
    w->way = (w->way + 1) % WAYS;
    w->steep &= ~bit;
    memcpy(at, G(w->gun + MOBY_POS), sizeof at);

    for (int k = 0; k <= WAY_STEPS; ++k) {
        memcpy(down, at, sizeof down);
        down[2] -= WAY_DEEP;

        /* Where there is no ground its feet do not go. */
        if (!line_hits(w, at, down)) {
            return;
        }

        at[2] = RAC4_HERE(float, LINE_POINT + 8u) + WAY_STEP;

        if (k == WAY_STEPS) {
            return;
        }

        const float next[3] = {at[0] + x * WAY_STEP, at[1] + y * WAY_STEP, at[2]};

        if (line_hits(w, at, next)) {
            w->steep |= bit;
            return;
        }

        memcpy(at, next, sizeof at);
    }
}

/* Takes out of where it steers what goes up a cliff. */
static void keep_off_cliffs(const Walker* w) {
    const gaddr way = GREF(gaddr, w->gunner + MOBY_SETTINGS) + GUNNER_WAY;
    float x = GREF(float, way), y = GREF(float, way + 4u), off_x = 0.0f, off_y = 0.0f;

    /* Twice: along one it may go up the next. */
    for (int k = 0; k < 2 * WAYS; ++k) {
        float to_x, to_y;

        way_of(k % WAYS, &to_x, &to_y);

        const float by = x * to_x + y * to_y;

        if ((w->steep >> (k % WAYS) & 1u) != 0 && by > WAY_TOWARDS * sqrtf(x * x + y * y)) {
            x -= to_x * by;
            y -= to_y * by;
        }

        if (k < WAYS && (w->steep >> k & 1u) != 0) {
            off_x -= to_x;
            off_y -= to_y;
        }
    }

    const float off = sqrtf(off_x * off_x + off_y * off_y);

    /* Put on one, or with nowhere else to go, it comes down from it. */
    if (GREF(uint8_t, w->gunner + MOBY_BEHAVIOR) == GUNNER_CALM
        && GREF(uint8_t, w->gunner + MOBY_STATE) == GUNNER_WALKS && off > 0.1f
        && x * x + y * y < WAY_LEAST * WAY_LEAST) {
        x = off_x / off * WAY_OFF;
        y = off_y / off * WAY_OFF;
    }

    GREF(float, way) = x;
    GREF(float, way + 4u) = y;
}

void rac4_walker_after(gaddr moby) {
    const Walker* w = walker_of(moby);

    /* It writes into the gun's records whom that looks for. */
    if (w != NULL && moby == w->gunner && is_of(w->gun, RAC4_WALKER) && is_of(moby, RAC4_GUNNER)) {
        rac4_apply_side(w->gun);
        steer_apart(w);
        keep_off_cliffs(w);
    }
}

int rac4_walker_spares(gaddr moby, gaddr attacker) {
    const rac4_noted_moby* foot = is_of(attacker, FOOT_CLASS) ? rac4_noted(attacker) : NULL;
    const rac4_noted_moby* of = foot != NULL && is_of(foot->maker, RAC4_WALKER) ? rac4_noted(foot->maker) : NULL;
    const gaddr damage = of != NULL ? func_00476690(moby) : 0;

    if (damage == 0 || of->side == RAC4_SIDE_OWN || of->fight_all) {
        return 0;
    }

    return ((GREF(int16_t, damage + DAMAGE_FLAGS) & FLAGS_HEROS) != 0) == (of->side == RAC4_SIDE_HEROS);
}

void rac4_walker_tick(void) {
    forget_old();

    if (!rac4_in_level()) {
        return;
    }

    for (int k = 0; k < WALKERS_MOST; ++k) {
        Walker* w = &s_walkers[k];

        if (w->gun == 0) {
            continue;
        }

        const int there = is_of(w->gunner, RAC4_GUNNER);

        if (!is_of(w->gun, RAC4_WALKER) || !there) {
            /* Shot down, its gunner goes by itself. Another moby in the gun's place has no gunner. */
            if (there && GREF(uint8_t, w->gun + MOBY_STATE) < STATE_DEAD) {
                func_0046BDD0(w->gunner);
            }

            memset(w, 0, sizeof *w);
            continue;
        }

        /* Who stops a moby stops its update: the gunner goes on by one of its own. */
        if (GREF(gaddr, w->gun + MOBY_UPDATE) == 0) {
            GREF(uint16_t, w->gunner + MOBY_MODE) |= MODE_NO_UPDATE;
        } else {
            GREF(uint16_t, w->gunner + MOBY_MODE) &= (uint16_t)~MODE_NO_UPDATE;
            look_round(w);
        }
    }
}

void rac4_walker_end(gaddr moby) {
    Walker* w = walker_of(moby);
    const gaddr own = is_of(moby, RAC4_WALKER) ? GREF(gaddr, moby + MOBY_SETTINGS) : 0;
    const gaddr legs = own != 0 ? GREF(gaddr, own + GUN_LEGS) : 0;
    const gaddr base = own != 0 ? GREF(gaddr, own + GUN_BASE) : 0;

    if (w != NULL && w->gun == moby) {
        if (is_of(w->gunner, RAC4_GUNNER)) {
            func_0046BDD0(w->gunner);
        }

        memset(w, 0, sizeof *w);
    }

    if (is_of(legs, LEGS_CLASS)) {
        const gaddr parts = GREF(gaddr, legs + MOBY_SETTINGS);

        for (gaddr i = 0; parts != 0 && i < LEGS_PART_COUNT; ++i) {
            const gaddr part = GREF(gaddr, parts + LEGS_PARTS + i * 4u);

            if (part != 0 && rac4_slot_of(part) >= 0 && GREF(uint8_t, part + MOBY_STATE) < STATE_DEAD) {
                func_0046BDD0(part);
            }
        }

        func_0046BDD0(legs);
        GREF(gaddr, own + GUN_LEGS) = 0;
    }

    if (is_of(base, GUN_BASE_CLASS)) {
        func_0046BDD0(base);
        GREF(gaddr, own + GUN_BASE) = 0;
    }
}
