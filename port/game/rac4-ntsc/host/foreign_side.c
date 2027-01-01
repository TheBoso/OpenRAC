/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: whose side the mobys a mod made are on, how hard they hit, and whether they come along
 * with the hero (openrac_api moby_spawn_from's flags, moby_damage_set, moby_follow, moby_fight_all).
 *
 * The game has each in a word of a moby's own records. Its damage record says whose it is: its target
 * flags (the heroes and who fights for them have one of the first three bits) and its team, which spares
 * it the hits of its own. Its target record says which target flags it looks for (target_query_accepts).
 * A class's own code writes them as it starts, so they are written again after its updates. */
#include <math.h>
#include <string.h>

#include "foreign_class.h"
#include "rac4_game.h"

/* moby_mover_update (libraries.tsv, wrap): a step of a moby toward `goal`, turning to `yaw`. Mode 0 is on
 * the ground. Who stands still takes one too, toward its own place. */
int func_0047F8A0(gaddr moby, __int128 goal, int mode, float speed, float yaw);
int func_0047F8A0__game(gaddr moby, __int128 goal, int mode, float speed, float yaw);

gaddr func_00476690(gaddr moby); /* moby_get_damage_vars */
void func_L00_006B7048(gaddr hero); /* hero_update_target_listing */
gaddr rac4_hero_moby(void);

enum {
    MOBY_POS = 0x10,
    MOBY_STATE = 0x20,
    MOBY_MODE = 0x34,
    MOBY_LIGHT = 0x38,
    MOBY_PARENT = 0x8C,
    MOBY_SETTINGS = 0xAC
};

#define STATE_DEAD 0x80u
#define MODE_HEADER 0x20u
#define HEADER_TARGET 0x0Cu

/* A damage record. */
#define DAMAGE_FLAGS 0x2Cu
#define DAMAGE_TEAM 0x2Eu
/* A hero's, in his own record (moby_get_damage_vars). */
#define HERO_DAMAGE 0x1F9Cu
#define HEROES_MOST 10u
/* The ticks (game_frame_count). */
#define FRAME_COUNT 0x0021DDB8u
/* A target record: whom it is after, and the flags it looks for. */
#define TARGET_CHOSEN 0x10u
#define TARGET_MODE 0x16u
#define TARGET_KINDS 0x1Au
#define TARGET_INDEX 0x3Du
/* Those it knows of, and how well it sees each (target_list_update): 0 to 100, of which it wants so much. */
#define TARGET_WANTED 0x4Cu
#define TARGET_SLOTS 0x50u
#define TARGET_SEEN 0x70u
#define TARGET_SLOT_COUNT 8u
/* The mode of one that is after somebody. */
#define MODE_AFTER 2

/* The target flags: the heroes' three, the enemies', and the other enemies' (flyers, turrets). */
#define FLAGS_HERO 1
#define FLAGS_ALLY 2
#define FLAGS_HEROS 7
#define FLAGS_ENEMY 8
#define FLAGS_ENEMIES (FLAGS_ENEMY | 0x10)
/* A team nobody of the game's is on. */
#define TEAM_ENEMIES 9
/* The game's own for no team at all, whose mobys do hit each other (moby_resolve_hit). */
#define TEAM_NONE 10
/* Updates from one look at who is nearest to the next. */
#define LOOK_EVERY 60u

/* How many makers a hit is followed through: a shot of a turret of a carrier. */
#define MADE_BY 4
/* One that follows sets out when the hero is so far, stops this near, and walks this fast a tick at the
 * least. */
#define FOLLOW_NEAR 7.0f
#define FOLLOW_STOP 4.5f
#define FOLLOW_SPEED 0.12f

/* Returns the target record of `moby`, 0 for none. */
static gaddr target_record(gaddr moby) {
    const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS);

    return settings != 0 && (GREF(uint16_t, moby + MOBY_MODE) & MODE_HEADER) != 0
               ? GREF(gaddr, settings + HEADER_TARGET)
               : 0;
}

/* Returns the square of the distance between two mobys. */
static float apart(gaddr a, gaddr b) {
    float sum = 0.0f;

    for (gaddr k = 0; k < 12u; k += 4u) {
        const float d = GREF(float, a + MOBY_POS + k) - GREF(float, b + MOBY_POS + k);

        sum += d * d;
    }

    return sum;
}

/* Turns `moby` to the nearest it sees of those it knows of. By itself it stays after the first it chose
 * for as long as it sees that one, so in a fight of all against all everyone would stay after the hero. */
static void turn_to_nearest(gaddr moby, gaddr target) {
    float least = 0.0f;
    gaddr best = 0;

    if (GREF(int16_t, target + TARGET_MODE) != MODE_AFTER) {
        return;
    }

    for (gaddr k = 0; k < TARGET_SLOT_COUNT; ++k) {
        const gaddr other = GREF(gaddr, target + TARGET_SLOTS + k * 4u);

        if (other == 0 || GREF(uint8_t, other + MOBY_STATE) >= STATE_DEAD
            || GREF(float, target + TARGET_SEEN + k * 4u) < GREF(float, target + TARGET_WANTED)) {
            continue;
        }

        const float far = apart(moby, other);

        if (best == 0 || far < least) {
            best = other;
            least = far;
            GREF(uint8_t, target + TARGET_INDEX) = (uint8_t)k;
        }
    }

    if (best != 0) {
        GREF(gaddr, target + TARGET_CHOSEN) = best;
    }
}

/* Lists the heroes of a match among those who can be looked for, once a tick, in the loaded program. Their
 * updates do so in the campaign only, as in a match nobody looks for them. */
void rac4_list_heroes(void) {
    static uint32_t s_listed;
    const uint32_t now = GREF(uint32_t, FRAME_COUNT);

    if (RAC4_HERE(int32_t, MULTIPLAYER) == 0 || now == s_listed) {
        return;
    }

    s_listed = now;

    for (gaddr i = 0; i < HEROES_MOST; ++i) {
        const gaddr hero = RAC4_HERE(gaddr, HERO_POINTERS + i * 4u);

        if (hero != 0) {
            func_L00_006B7048(hero);
        }
    }
}

void rac4_apply_side(gaddr moby) {
    rac4_noted_moby* noted = rac4_noted(moby);

    if (noted == NULL || (noted->side == RAC4_SIDE_OWN && !noted->fight_all)
        || GREF(uint8_t, moby + MOBY_STATE) >= STATE_DEAD) {
        return;
    }

    const gaddr damage = func_00476690(moby), target = target_record(moby);
    const gaddr hero = rac4_hero_here();
    int flags = FLAGS_ENEMY, team = TEAM_ENEMIES;
    int kinds = noted->no_hero ? FLAGS_HEROS & ~FLAGS_HERO : FLAGS_HEROS;

    if (noted->side == RAC4_SIDE_HEROS) {
        flags = FLAGS_ALLY;
        team = hero != 0 ? GREF(int16_t, hero + HERO_DAMAGE + DAMAGE_TEAM) : 0;
        kinds = FLAGS_ENEMIES;
    }

    /* Everyone's enemy, and everyone is its. */
    if (noted->fight_all) {
        flags = FLAGS_ENEMY;
        team = TEAM_NONE;
        kinds = FLAGS_HEROS | FLAGS_ENEMIES;
    }

    if (damage != 0) {
        GREF(int16_t, damage + DAMAGE_FLAGS) = (int16_t)flags;
        GREF(int16_t, damage + DAMAGE_TEAM) = (int16_t)team;
    }

    if (target != 0) {
        GREF(int16_t, target + TARGET_KINDS) = (int16_t)kinds;

        if (noted->fight_all && ++noted->looked >= LOOK_EVERY) {
            noted->looked = 0;
            turn_to_nearest(moby, target);
        }
    }
}

/* Returns what `moby` belongs to: who made it, or what it is fastened to; 0 for none. */
static gaddr belongs_to(gaddr moby) {
    const rac4_noted_moby* noted = rac4_noted(moby);

    return noted != NULL && noted->maker != 0 ? noted->maker : GREF(gaddr, moby + MOBY_PARENT);
}

float rac4_damage_times(gaddr attacker) {
    for (int k = 0; k < MADE_BY && attacker != 0; ++k) {
        const rac4_noted_moby* noted = rac4_noted(attacker);

        /* No moby of the table. */
        if (noted == NULL) {
            break;
        }

        if (noted->damage > 0.0f) {
            return noted->damage;
        }

        attacker = belongs_to(attacker);
    }

    return 1.0f;
}

/* One that follows the hero and has nobody to fight goes to the hero and stands by, where its code would
 * have it wander about its own place. */
int func_0047F8A0(gaddr moby, __int128 goal, int mode, float speed, float yaw) {
    rac4_noted_moby* noted = rac4_noted(moby);
    const gaddr target = noted != NULL && noted->follow ? target_record(moby) : 0;
    const gaddr hero = target != 0 ? rac4_hero_here() : 0;

    if (hero != 0 && GREF(gaddr, target + TARGET_CHOSEN) == 0) {
        const float x = GREF(float, hero + HERO_POSITION) - GREF(float, moby + MOBY_POS);
        const float y = GREF(float, hero + HERO_POSITION + 4u) - GREF(float, moby + MOBY_POS + 4u);
        const float near = noted->walks ? FOLLOW_STOP : FOLLOW_NEAR;

        noted->walks = x * x + y * y > near * near;
        goal = noted->walks ? GREF(__int128, hero + HERO_POSITION) : GREF(__int128, moby + MOBY_POS);

        if (noted->walks) {
            speed = speed < FOLLOW_SPEED ? FOLLOW_SPEED : speed;
            yaw = atan2f(y, x);
        }
    }

    return func_0047F8A0__game(moby, goal, mode, speed, yaw);
}

/* ---- openrac_game_play's calls ---- */

/* Returns what is noted of the live moby in `slot`, NULL for none, and the moby to `moby`. */
static rac4_noted_moby* live_noted(int32_t slot, gaddr* moby) {
    if (slot < 0 || !rac4_in_level()) {
        return NULL;
    }

    *moby = rac4_moby_in(slot);
    return *moby != 0 && GREF(uint8_t, *moby + MOBY_STATE) < STATE_DEAD ? rac4_noted(*moby) : NULL;
}

int32_t rac4_moby_damage(int32_t slot, float times) {
    gaddr moby = 0;
    rac4_noted_moby* noted = live_noted(slot, &moby);

    if (noted == NULL) {
        return -1;
    }

    noted->damage = times == 1.0f ? 0.0f : times;
    return 0;
}

int32_t rac4_moby_follow(int32_t slot, int32_t enabled) {
    gaddr moby = 0;
    rac4_noted_moby* noted = live_noted(slot, &moby);
    const gaddr hero = rac4_hero_moby();

    /* One that is no friend goes for the hero by itself, or has nothing to do with them. */
    if (noted == NULL || noted->side != RAC4_SIDE_HEROS) {
        return -1;
    }

    noted->follow = enabled != 0;

    /* Lit as the hero is, where they go. */
    if (enabled && hero != 0) {
        memcpy(G(moby + MOBY_LIGHT), G(hero + MOBY_LIGHT), 8);
    }

    return 0;
}

int32_t rac4_moby_fight_all(int32_t slot, int32_t enabled) {
    gaddr moby = 0;
    rac4_noted_moby* noted = live_noted(slot, &moby);

    if (noted == NULL || target_record(moby) == 0) {
        return -1;
    }

    const gaddr damage = func_00476690(moby), target = target_record(moby);

    /* Its own side, for when it is to fight for that again. */
    if (enabled && !noted->fight_all) {
        noted->own_flags = damage != 0 ? GREF(int16_t, damage + DAMAGE_FLAGS) : 0;
        noted->own_team = damage != 0 ? GREF(int16_t, damage + DAMAGE_TEAM) : 0;
        noted->own_kinds = GREF(int16_t, target + TARGET_KINDS);
    } else if (!enabled && noted->fight_all) {
        if (damage != 0) {
            GREF(int16_t, damage + DAMAGE_FLAGS) = noted->own_flags;
            GREF(int16_t, damage + DAMAGE_TEAM) = noted->own_team;
        }

        GREF(int16_t, target + TARGET_KINDS) = noted->own_kinds;
    }

    noted->fight_all = enabled != 0;
    rac4_apply_side(moby);
    return 0;
}
