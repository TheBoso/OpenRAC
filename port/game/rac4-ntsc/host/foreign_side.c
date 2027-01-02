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
#include "foreign_helpers.h"
#include "foreign_ship.h"
#include "foreign_walker.h"
#include "rac4_game.h"
#include "siege.h"

/* moby_mover_update (libraries.tsv, wrap): a step of a moby toward `goal`, turning to `yaw`. Mode 0 is on
 * the ground. Who stands still takes one too, toward its own place. */
int func_0047F8A0(gaddr moby, __int128 goal, int mode, float speed, float yaw);
int func_0047F8A0__game(gaddr moby, __int128 goal, int mode, float speed, float yaw);

gaddr func_00476690(gaddr moby);    /* moby_get_damage_vars */
void func_L00_006B7048(gaddr hero); /* hero_update_target_listing */
void func_L00_005F15B8(int moby);   /* frame_queue_push */
gaddr rac4_hero_moby(void);

/* squad_get, and what is wrapped of the squad's (libraries.tsv): squad_bot_init, squad_update,
 * squad_set_member_goal and squad_bot_can_shoot_target. */
gaddr func_0047D4E8(void);
int func_L01_004A1F90(gaddr moby);
int func_L01_004A1F90__game(gaddr moby);
void func_L01_005A5A08(void);
void func_L01_005A5A08__game(void);
void func_L01_005A5538(int member, __int128 goal, int a2, int keep_off);
void func_L01_005A5538__game(int member, __int128 goal, int a2, int keep_off);
int func_L01_004A4C48(gaddr moby);
int func_L01_004A4C48__game(gaddr moby);
int func_004A9DE8__game(int mark);
int func_004A9DE8(int mark);
int func_00498918(int row, int column); /* ui_palette_get_color */

enum {
    MOBY_POS = 0x10,
    MOBY_STATE = 0x20,
    MOBY_MODE = 0x34,
    MOBY_LIGHT = 0x38,
    MOBY_SETTINGS = 0xAC,
    MOBY_PARENT = 0xB8
};

#define STATE_DEAD 0x80u
#define MOBYS 0x002213F4u
#define MOBYS_END 0x00221410u
#define MOBY_SIZE 0x100u
#define MODE_HEADER 0x20u
#define MODE_HIDDEN 0x1u
#define HEADER_TARGET 0x0Cu
/* The marks of the radar and the map (map_marks), what each kind looks like, and the rows of the HUD's colours
 * that friends and enemies have there. */
#define MAP_MARKS 0x00308460u
#define MAP_MARK_KINDS 0x003D1848u
enum { MAP_MARK_TEAM = 0x04, MAP_MARK_MOBY = 0x14, MAP_MARK_SIZE = 0x1C, MAP_ROW_ENEMY = 1, MAP_ROW_FRIEND = 2 };

/* In the combat bots' squad: how many places are taken, who is near them, and the places. */
#define SQUAD_COUNT 0x08u
#define SQUAD_MEMBERS 0x1D0u
#define SQUAD_PLACES 4

/* A damage record. */
#define DAMAGE_FLAGS 0x2Cu
#define DAMAGE_TEAM 0x2Eu
/* The kinds of hits that count for it (moby_damage_get takes the bits both have). */
#define DAMAGE_TAKES 0x78u
/* A hero's, in his own record (moby_get_damage_vars). */
#define HERO_DAMAGE 0x1F9Cu
/* Where their body is, and how far off it is put for who may shoot them. */
#define HERO_BODY_CENTER 0xF0u
#define OUT_OF_THE_WAY 1000.0f
/* What a hit is: one on a hero, and one of a hero's on whoever is no hero. */
#define HIT_ON_HERO 0x1
#define HIT_BY_HERO 0x800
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
/* In a siege: a unit's of each side, which are kinds of enemies to the game (it compares some with 0x10
 * alone), and those a hero of each team has beside his own. */
#define UNIT_FLAGS {0x08, 0x810, 0x20, 0}
#define HERO_FLAGS {0x100, 0x200, 0}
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

/* The queue of hits (damage_queue), the place of the next, and in a hit: who hits, what kind of hit it is, how
 * hard, and whom. */
#define HITS 0x002397C0u
#define HIT_NEXT 0x00239754u
#define HITS_MOST 64u
#define HIT_SIZE 0x40u
#define HIT_ATTACKER 0x20u
#define HIT_FLAGS 0x24u
#define HIT_DAMAGE 0x2Cu
#define HIT_MOBY 0x3Cu

int func_00442EC0__game(
    gaddr from, gaddr to, uint32_t flags, uint32_t moby, uint32_t record, gaddr touches
);
int func_00443A38__game(gaddr at, uint32_t flags, uint32_t moby, uint32_t record, float radius);
int func_L00_005A7230__game(gaddr at, uint32_t flags, uint32_t moby, uint32_t record, float radius);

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
    static const int of_hero[] = HERO_FLAGS;
    static uint32_t s_listed;
    const uint32_t now = GREF(uint32_t, FRAME_COUNT);

    if (RAC4_HERE(int32_t, MULTIPLAYER) == 0 || now == s_listed) {
        return;
    }

    s_listed = now;

    for (gaddr i = 0; i < HEROES_MOST; ++i) {
        const gaddr hero = RAC4_HERE(gaddr, HERO_POINTERS + i * 4u);

        if (hero == 0) {
            continue;
        }

        /* This gives him the flag of every hero and no other, so that of his team comes after it. */
        func_L00_006B7048(hero);

        const int team = rac4_siege_team(hero);

        if (team < SIEGE_NEUTRAL) {
            GREF(int16_t, hero + HERO_DAMAGE + DAMAGE_FLAGS) |= (int16_t)of_hero[team];
        }
    }
}

/* The side of a hero or a unit in a siege, or of whom it belongs to: 1 + SIEGE_*, 0 outside of one. */
static int siege_side(gaddr moby) {
    static const int of_hero[] = HERO_FLAGS;

    for (int k = 0; k < MADE_BY && moby != 0; ++k) {
        const rac4_noted_moby* noted = rac4_noted(moby);
        const gaddr damage = func_00476690(moby);

        if (noted != NULL && noted->team != 0) {
            return noted->team;
        }

        for (int team = 0; damage != 0 && team < SIEGE_NEUTRAL; ++team) {
            if ((GREF(int16_t, damage + DAMAGE_FLAGS) & of_hero[team]) != 0) {
                return team + 1;
            }
        }

        moby = noted != NULL && noted->maker != 0 ? noted->maker : GREF(gaddr, moby + MOBY_PARENT);
    }

    return 0;
}

/* Puts a unit of a siege on the side of its team. */
static void apply_siege(gaddr damage, gaddr target, int side) {
    static const int of_unit[] = UNIT_FLAGS, of_hero[] = HERO_FLAGS;
    int kinds = 0;

    for (int team = 0; team < SIEGE_TEAMS; ++team) {
        kinds |= team != side && side != SIEGE_THING ? of_unit[team] | of_hero[team] : 0;
    }

    if (damage != 0) {
        GREF(int16_t, damage + DAMAGE_FLAGS) = (int16_t)of_unit[side];
        GREF(int16_t, damage + DAMAGE_TEAM) = (int16_t)(side >= SIEGE_NEUTRAL ? TEAM_NONE : side);
    }

    if (target != 0) {
        /* Without the bit that only tells the game's own two kinds of enemies apart. */
        GREF(int16_t, target + TARGET_KINDS) = (int16_t)(kinds & ~0x800);
    }
}

void rac4_apply_side(gaddr moby) {
    rac4_noted_moby* noted = rac4_noted(moby);
    const gaddr member = rac4_pack_first(moby);

    rac4_appear_updated(moby);

    /* A flying pack's members do not list themselves among those who can be looked for, as everyone else
     * does: nobody would fight back. One at a time does, as the list has few places. */
    if (member != 0) {
        func_L00_005F15B8(member);
    }

    if (noted == NULL || (noted->side == RAC4_SIDE_OWN && !noted->fight_all)
        || GREF(uint8_t, moby + MOBY_STATE) >= STATE_DEAD) {
        return;
    }

    const gaddr damage = func_00476690(moby), target = target_record(moby);
    const gaddr hero = rac4_hero_here();
    int flags = FLAGS_ENEMY, team = TEAM_ENEMIES;

    if (noted->team != 0) {
        apply_siege(damage, target, noted->team - 1);
        return;
    }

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

gaddr rac4_nearest_foe(gaddr moby, float reach) {
    const rac4_noted_moby* noted = rac4_noted(moby);
    const gaddr own = func_00476690(moby), end = GREF(gaddr, OPENRAC_DATA(MOBYS_END));
    float least = reach * reach;
    int kinds = FLAGS_HEROS;
    gaddr best = 0;

    if (noted != NULL && noted->fight_all) {
        kinds = FLAGS_HEROS | FLAGS_ENEMIES;
    } else if (own != 0 && (GREF(int16_t, own + DAMAGE_FLAGS) & FLAGS_HEROS) != 0) {
        kinds = FLAGS_ENEMIES;
    } else if (noted != NULL && noted->no_hero) {
        kinds &= ~FLAGS_HERO;
    }

    for (gaddr m = GREF(gaddr, OPENRAC_DATA(MOBYS)); m != 0 && m < end; m += MOBY_SIZE) {
        if (m == moby || GREF(uint8_t, m + MOBY_STATE) >= STATE_DEAD
            || (GREF(uint16_t, m + MOBY_MODE) & MODE_HIDDEN) != 0) {
            continue;
        }

        const float far = apart(moby, m);
        const gaddr damage = far < least ? func_00476690(m) : 0;

        /* Its health comes first in the record. */
        if (damage != 0 && GREF(float, damage) > 0.0f
            && (GREF(int16_t, damage + DAMAGE_FLAGS) & kinds) != 0) {
            best = m;
            least = far;
        }
    }

    return best;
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

/* Returns the target flags of whom a hit by `attacker` is from, and whether a mod has a say in them (`told`)
 * and has them fight everyone (`all`). */
static int fighter_flags(gaddr attacker, int* told, int* all) {
    int flags = 0;

    for (int k = 0; k < MADE_BY && attacker != 0; ++k) {
        const rac4_noted_moby* noted = rac4_noted(attacker);

        if (noted == NULL) {
            break;
        }

        *told |= noted->side != RAC4_SIDE_OWN || noted->fight_all;
        *all |= noted->fight_all;

        if (flags == 0) {
            const gaddr damage = func_00476690(attacker);

            flags = damage != 0 ? GREF(uint16_t, damage + DAMAGE_FLAGS) : 0;
        }

        attacker = belongs_to(attacker);
    }

    return flags;
}

/* An enemy's attacks are made to hit heroes: the bite of a swarmer is of a kind that counts for a hero alone,
 * and another enemy loses nothing by it. Between two who fight because a mod has them do so it counts as a
 * hit of a hero's. */
int rac4_hit_flags(gaddr moby, gaddr attacker, int flags) {
    const gaddr damage = attacker != 0 && moby != attacker ? func_00476690(moby) : 0;

    if (damage == 0) {
        return flags;
    }

    /* No kind at all: it counts for nobody. */
    if (rac4_walker_spares(moby, attacker)) {
        return 0;
    }

    const int takes = GREF(int32_t, damage + DAMAGE_TAKES);
    int told = 0, all = 0;
    const int side = siege_side(moby), of = side != 0 ? siege_side(attacker) : 0;

    /* In a siege everyone is hit by all who are not of the same side, and by nobody else. */
    if (of != 0) {
        return of == side || rac4_siege_sheltered(moby, attacker) ? 0 : flags | (takes & (HIT_BY_HERO | HIT_ON_HERO));
    }

    if ((flags & takes) != 0 || (flags & HIT_ON_HERO) == 0) {
        return flags;
    }

    const int from = fighter_flags(attacker, &told, &all), to = fighter_flags(moby, &told, &all);

    if (!told || (!all && ((from & FLAGS_HEROS) != 0) == ((to & FLAGS_HEROS) != 0))) {
        return flags;
    }

    return flags | (takes & HIT_BY_HERO);
}

/* Goes over the hits a collision query put in the queue, from place `first` on: the bite of a swarmer and a
 * striker's shot get there that way, past moby_damage_queue (host/mp_hits.c). */
void rac4_told_hits(uint32_t first) {
    const uint32_t end = rac4_hits_next();

    for (uint32_t k = first; k != end; k = (k + 1u) % HITS_MOST) {
        const gaddr hit = OPENRAC_DATA(HITS) + k * HIT_SIZE;
        const gaddr attacker = GREF(gaddr, hit + HIT_ATTACKER);

        GREF(int, hit + HIT_FLAGS) =
            rac4_hit_flags(GREF(gaddr, hit + HIT_MOBY), attacker, GREF(int, hit + HIT_FLAGS));
        GREF(float, hit + HIT_DAMAGE) *= rac4_damage_times(attacker);

        if (attacker != 0) {
            rac4_mounted_hit(attacker, GREF(gaddr, hit + HIT_MOBY));
        }
    }
}

uint32_t rac4_hits_next(void) {
    return GREF(uint32_t, OPENRAC_DATA(HIT_NEXT)) % HITS_MOST;
}

/* coll_test_line_mobys, every moby a line touches, and coll_sphere_mobys, every one a sphere does. */
int func_00442EC0(
    gaddr from, gaddr to, uint32_t flags, uint32_t moby, uint32_t record, gaddr touches
) {
    const uint32_t first = rac4_hits_next();
    const int count = func_00442EC0__game(from, to, flags, moby, record, touches);

    rac4_told_hits(first);
    return count;
}

int func_00443A38(gaddr at, uint32_t flags, uint32_t moby, uint32_t record, float radius) {
    const uint32_t first = rac4_hits_next();
    const int count = func_00443A38__game(at, flags, moby, record, radius);

    rac4_told_hits(first);
    return count;
}

/* The same for a sphere, in a level's program. */
int func_L00_005A7230(gaddr at, uint32_t flags, uint32_t moby, uint32_t record, float radius) {
    const uint32_t first = rac4_hits_next();
    const int count = func_L00_005A7230__game(at, flags, moby, record, radius);

    rac4_told_hits(first);
    return count;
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
        goal =
            noted->walks ? GREF(__int128, hero + HERO_POSITION) : GREF(__int128, moby + MOBY_POS);

        if (noted->walks) {
            speed = speed < FOLLOW_SPEED ? FOLLOW_SPEED : speed;
            yaw = atan2f(y, x);
        }
    }

    return func_0047F8A0__game(moby, goal, mode, speed, yaw);
}

/* Whether `moby` is a combat bot that is about and has place `place` of the squad. */
static int has_place(gaddr moby, int place) {
    const rac4_noted_moby* noted = moby != 0 ? rac4_noted(moby) : NULL;

    return noted != NULL && noted->squad == place + 1 && GREF(uint8_t, moby + MOBY_STATE) < STATE_DEAD;
}

/* squad_bot_init: a combat bot takes the next place of the squad. The game has two bots and never takes one
 * away. A mod makes more and deletes them: one takes a place that is free, and past the four there are it
 * shares one, which its orders and where it stands then come from. */
int func_L01_004A1F90(gaddr moby) {
    const gaddr squad = func_0047D4E8();
    const int count = GREF(int32_t, squad + SQUAD_COUNT);
    rac4_noted_moby* noted = rac4_noted(moby);
    static uint32_t s_shared;
    int place = 0;

    while (place < SQUAD_PLACES
           && has_place(GREF(gaddr, squad + SQUAD_MEMBERS + (gaddr)place * 4u), place)) {
        ++place;
    }

    if (place == SQUAD_PLACES) {
        place = (int)(s_shared++ % SQUAD_PLACES);
    }

    GREF(int32_t, squad + SQUAD_COUNT) = place;

    const int result = func_L01_004A1F90__game(moby);

    /* In a co-op campaign it deletes itself. */
    if (noted != NULL && GREF(int32_t, squad + SQUAD_COUNT) > place) {
        noted->squad = (uint8_t)(place + 1);
    }

    if (GREF(int32_t, squad + SQUAD_COUNT) < count && count <= SQUAD_PLACES) {
        GREF(int32_t, squad + SQUAD_COUNT) = count;
    }

    return result;
}

/* squad_update: a place whose bot is gone goes to another that shares it, or is nobody's. The game would
 * read the next moby in that one's place of the moby table as a bot. */
void func_L01_005A5A08(void) {
    const gaddr squad = func_0047D4E8();
    const gaddr end = GREF(gaddr, OPENRAC_DATA(MOBYS_END));

    for (int place = 0; place < SQUAD_PLACES; ++place) {
        const gaddr at = squad + SQUAD_MEMBERS + (gaddr)place * 4u;

        if (GREF(gaddr, at) == 0 || has_place(GREF(gaddr, at), place)) {
            continue;
        }

        GREF(gaddr, at) = 0;

        for (gaddr m = GREF(gaddr, OPENRAC_DATA(MOBYS)); m != 0 && m < end; m += MOBY_SIZE) {
            if (has_place(m, place)) {
                GREF(gaddr, at) = m;
                break;
            }
        }
    }

    func_L01_005A5A08__game();
}

/* squad_set_member_goal: the place a combat bot goes to. The game's two are always there; of a mod's the
 * first may be gone. */
void func_L01_005A5538(int member, __int128 goal, int a2, int keep_off) {
    if (member >= 0 && member < SQUAD_PLACES
        && GREF(gaddr, func_0047D4E8() + SQUAD_MEMBERS + (gaddr)member * 4u) != 0) {
        func_L01_005A5538__game(member, goal, a2, keep_off);
    }
}

/* squad_bot_can_shoot_target: a combat bot holds its fire while the hero is in the way of it. One that is
 * their enemy does not, and could never fire at them. */
int func_L01_004A4C48(gaddr moby) {
    const rac4_noted_moby* noted = rac4_noted(moby);
    const gaddr hero = rac4_hero();

    if (noted == NULL || (noted->side != RAC4_SIDE_ENEMIES && !noted->fight_all) || noted->no_hero
        || hero == 0) {
        return func_L01_004A4C48__game(moby);
    }

    float* const height = &GREF(float, hero + HERO_BODY_CENTER + 8u);
    const float was = *height;

    *height = was + OUT_OF_THE_WAY;

    const int result = func_L01_004A4C48__game(moby);

    *height = was;
    return result;
}

/* ---- openrac_game_play's calls ---- */

/* Returns what is noted of the live moby in `slot`, NULL for none, and the moby to `moby`. */
/* map_mark_get_color: a mark on the radar and the map has its kind's colour, red for every enemy and green for
 * every combat bot, whoever they fight for. A mod's has its side's. */
int func_004A9DE8(int mark) {
    const gaddr at = OPENRAC_DATA(MAP_MARKS) + (gaddr)mark * MAP_MARK_SIZE;
    const gaddr moby = GREF(gaddr, at + MAP_MARK_MOBY);
    const rac4_noted_moby* noted = moby != 0 ? rac4_noted(moby) : NULL;

    if (noted == NULL || noted->side == RAC4_SIDE_OWN || GREF(int32_t, at + MAP_MARK_TEAM) >= 0) {
        return func_004A9DE8__game(mark);
    }
    return func_00498918(noted->side == RAC4_SIDE_HEROS ? MAP_ROW_FRIEND : MAP_ROW_ENEMY,
                         GREF(uint8_t, OPENRAC_DATA(MAP_MARK_KINDS) + (gaddr)GREF(int16_t, at) * 16 + 5));
}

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

    const gaddr pilot = noted != NULL ? rac4_ship_pilot(moby) : 0;
    /* A ship's pilot does the looking. */
    const gaddr target = noted != NULL ? target_record(pilot != 0 ? pilot : moby) : 0;

    if (target == 0) {
        return -1;
    }

    const gaddr damage = func_00476690(moby);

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
