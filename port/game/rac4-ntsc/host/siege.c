/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: what goes on in a siege of Up Your Arsenal (docs/port/DMOD.md, Siege).
 *
 * The match is a Conquest whose nodes are where that game has them, and whose points are not counted. This
 * adds the rest, from what the mount says of the map (openrac_siege): each unit is a creature of the mounted
 * game on the side of a team. A base falls in this order: its two Gatling turrets are shot down, which opens
 * the teleporter to the room under it, and the core there is shot down, which ends the match. A node that is
 * taken has its turrets again and gets new guards, all of them the new owner's. */
#include "siege.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "foreign_class.h"
#include "mod_calls.h"
#include "mounted_map.h"
#include "openrac/mounts.h"
#include "rac4_game.h"

/* moby_get_damage_vars, moby_delete, hero_teleport, match_host_end, hud_popup_show_message,
 * moby_marker_fill_entry, ui_ranked_list_add and ui_ranked_list_set_priority; and what is wrapped
 * (libraries.tsv): the crank's update, hero_get_spawn_point and moby_is_on_local_team. */
gaddr func_00476690(gaddr moby);
void func_0046BDD0(gaddr moby);
void func_0051FDC0(gaddr hero, gaddr at, gaddr turn, int state, int camera, int pad, int extra, int drop);
void func_00543FB0(int reason);
void func_00496C90(int player, gaddr text);
void func_L00_00631A30(gaddr moby, int kind, int team);
void func_L00_0061E840(int team, int local);
void func_L00_0061E888(int team, int points);
void func_L01_004D0BF8(gaddr crank);
void func_L01_004D0BF8__game(gaddr crank);
void func_005459B8(gaddr hero, gaddr position, gaddr angles, int first);
void func_005459B8__game(gaddr hero, gaddr position, gaddr angles, int first);
int func_0047EC08(int player, gaddr moby);
int func_0047EC08__game(int player, gaddr moby);

enum {
    MOBY_POS = 0x10,
    MOBY_STATE = 0x20,
    MOBY_NEXT = 0x28,
    MOBY_SETTINGS = 0xAC,
    MOBY_TEAMS = 0xBE, /* whose weapons do not look for it, a bit for each of the first two teams */
};

#define STATE_DEAD 0x80u
#define MOBYS 0x002213F4u
#define MOBYS_END 0x00221410u
#define MOBY_SIZE 0x100u

/* A target record in a unit's settings, by its header's word: whom it is after, and how far it sees. */
#define HEADER_TARGET 0x0Cu
#define TARGET_CHOSEN 0x10u
#define TARGET_RANGE 0x34u

/* A node's column, and in its variables its owner: 10 for nobody. */
#define CLASS_NODE 8309
#define NODE_TEAM 0x2E4u
#define NODE_NOBODY 10

/* A crank: who owned the node last, whose the hand on it is, whose turn it is (-1 for nobody's), and how
 * often round it goes from the middle to an end. */
enum { CRANK_TEAM = 0x04, CRANK_OTHER_TEAM = 0x08, CRANK_PLAYER = 0x10, CRANK_TURNS = 0x28 };

/* match_stats: who won, and when it ended; and why, as the game numbers it. */
#define MATCH_WINNER (0x00354630u + 0x10u)
#define MATCH_OVER (0x00354630u + 0x64u)
#define BY_POINTS 4
/* The points of each team, which the HUD shows, and what each gains for its nodes until the next. */
#define MATCH_POINTS (0x00354630u + 0x580u)
#define MATCH_GAINS (0x00354630u + 0x624u)
/* match_rules, the running match's own; and in them where a hero comes back: at a node of his or, with 1,
 * where his team began. */
#define MATCH_RULES 0x0021DFF0u
#define RULE_BACK_AT 0x25u
#define BACK_AT_BASE 1
/* The marks of the map one can choose among to come back. */
#define MARK_BACK 0x10

#define HEROES_MOST 10u
#define HERO_TEAM 0x2F14u
#define HERO_NET_SLOT 0x2FEAu
#define HERO_BACK_AT 0x31E0u /* the node he chose on the map */
#define HERO_BACK_IN 0x3B2u  /* ticks until he comes back */
#define PAD_PRESSED 0x1A4u
#define PAD_TRIANGLE 0x10

#define NODES_MOST 8
#define PUT_A_TICK 4 /* units made at a time, as each may need its class's files */
#define REBUILD_FIRST (30 * 60) /* ticks until a base's turrets are there again, */
#define REBUILD_MORE (10 * 60)  /* and how many more each time */
#define RANGER_BACK (58 * 60)     /* and until a base's ranger is back, with so many more each time */
#define RANGER_BACK_MORE (8 * 60)
#define REBUILT_OFTEN 3 /* from then on the team comes back later */
/* Ticks until a hero comes back: with his base closed, or not rebuilt often, and for each that is otherwise.
 */
#define BACK_CLOSED 90
#define BACK_OPEN 210
#define BACK_LOST 450
/* Ticks from one call that a base, or its core, is under attack to the next, and the share of its health from
 * which on it is in danger. */
#define CALL_BASE (45 * 60)
#define CALL_CORE (10 * 60)
#define CRITICAL 20
#define PATH_NEAR 1.0f
#define PATH_RESTS 120
#define PAD_NEAR 1.8f
#define PAD_HIGH 3.0f

/* A unit: the moby it is, 0 for none now, whose it is, and whether it is to be made. */
typedef struct {
    gaddr moby;
    uint8_t team;
    uint8_t due;
    uint8_t made; /* it was there before */
    uint8_t back; /* on its path: it goes back, */
    int16_t point;  /* to this point, */
    int16_t rested; /* where it has been for so many ticks */
    int16_t back_in; /* ticks until it is there again, 0 for not at all */
    int16_t fell;    /* how often it was */
} Unit;

static struct {
    const openrac_siege* says; /* the siege of the map that is played, NULL for none */
    int map;
    uint32_t load; /* in this program */
    const uint8_t* paths; /* the map's table of paths */
    uint32_t paths_size;
    Unit unit[OPENRAC_SIEGE_UNITS];
    int owner[NODES_MOST];  /* of each node, SIEGE_* */
    int rebuild_at[2];      /* ticks until a base's turrets are there again, 0 for none of it */
    int rebuilt[2];         /* and how often they were */
    uint8_t open[2];        /* the base's teleporter takes its enemies too */
    uint8_t critical[2];    /* it was said that the base is in danger */
    float health[2], core[2];  /* the base's and its core's, as last seen */
    int called[2], called_core[2]; /* ticks until an attack is called again */
    uint8_t dead[HEROES_MOST]; /* the hero's wait was set */
    uint8_t over;
} s_siege;

/* Says something to the player at this console who is `hero`. */
static void say(gaddr hero, const char* text) {
    const gaddr at = openrac_guest_block("openrac", "siege-text", 128u, 16);

    if (at != 0) {
        snprintf(G(at), 128u, "%s", text);
        func_00496C90(GREF(uint8_t, hero + HERO_NET_SLOT), at);
    }
}

/* The local hero in place `k`, 0 for none. */
static gaddr local_hero(uint32_t k) {
    const gaddr hero = RAC4_HERE(gaddr, HERO_POINTERS + k * 4u);

    return hero != 0 && GREF(uint8_t, hero + HERO_LOCAL) != 0 ? hero : 0;
}

/* Says something to the players of `team`, and something to all others; NULL for nothing. */
static void tell(int team, const char* own, const char* others) {
    for (uint32_t k = 0; k < HEROES_MOST; ++k) {
        const gaddr hero = local_hero(k);
        const char* text = hero != 0 && GREF(int32_t, hero + HERO_TEAM) == team ? own : others;

        if (hero != 0 && text != NULL) {
            say(hero, text);
        }
    }
}

/* Whether a unit of `kind` is a thing that nobody fights. */
static int is_thing(int kind) {
    return kind == OPENRAC_SIEGE_COMPUTER || kind == OPENRAC_SIEGE_ENTRANCE || kind == OPENRAC_SIEGE_EXIT;
}

static gaddr target_of(gaddr moby) {
    const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS);

    return settings != 0 ? GREF(gaddr, settings + HEADER_TARGET) : 0;
}

/* Makes unit `k` of `team`. Returns 0 when it cannot be had now. */
static int put(int k, int team) {
    const openrac_siege_unit* says = &s_siege.says->units[k];
    Unit* unit = &s_siege.unit[k];
    openrac_game_spawn_from spawn = {
        .oclass = says->oclass,
        .level = s_siege.map / OPENRAC_MAP_NUMBERS,
        .flags = OPENRAC_GAME_SPAWN_FROM_HOSTILE,
        .yaw = says->yaw,
        .scale = says->scale,
    };

    memcpy(spawn.position, says->position, sizeof spawn.position);

    const int32_t slot = rac4_moby_spawn_from(&spawn);
    const gaddr moby = slot >= 0 ? rac4_moby_in(slot) : 0;
    rac4_noted_moby* noted = moby != 0 ? rac4_noted(moby) : NULL;

    unit->due = 0;

    if (noted == NULL) {
        fprintf(stderr, "[warn] rac4: siege: no unit of class %d\n", says->oclass);
        return 0;
    }

    unit->moby = moby;
    unit->made = 1;
    unit->team = (uint8_t)team;
    noted->team = (uint8_t)((is_thing(says->kind) ? SIEGE_THING : team) + 1);
    noted->unit = (uint8_t)(k + 1);

    if (team < SIEGE_NEUTRAL || is_thing(says->kind)) {
        GREF(uint8_t, moby + MOBY_TEAMS) |= is_thing(says->kind) ? 0x18 : team == SIEGE_BLUE ? 0x10 : 8;
    }

    const gaddr damage = func_00476690(moby), target = target_of(moby);

    /* As hard as the map has it, where its class hits with another strength. */
    openrac_mounted_class of;

    if (says->damage > 0.0f && openrac_game_mounted_class(says->oclass, spawn.level, &of) && of.creature != NULL
        && of.creature->attack_count > 0 && of.creature->attacks[0].damage > 0.0f) {
        noted->damage = says->damage / of.creature->attacks[0].damage;
    }

    if (damage != 0 && says->health > 0.0f) {
        GREF(float, damage) = says->health;
        GREF(int32_t, damage + 4u) = (int32_t)says->health;
    }

    if (target != 0 && says->range > 0.0f) {
        GREF(float, target + TARGET_RANGE) = says->range;
    }

    rac4_apply_side(moby);
    return 1;
}

static void take_away(int k) {
    if (s_siege.unit[k].moby != 0) {
        rac4_delete_parts(s_siege.unit[k].moby);
        func_0046BDD0(s_siege.unit[k].moby);
        s_siege.unit[k].moby = 0;
    }
}

/* Whether unit `k` is about. One that died is dropped. */
static int stands(int k) {
    Unit* unit = &s_siege.unit[k];
    const rac4_noted_moby* noted = unit->moby != 0 ? rac4_noted(unit->moby) : NULL;
    const gaddr damage = noted != NULL && noted->unit == k + 1 ? func_00476690(unit->moby) : 0;

    if (damage == 0 || GREF(uint8_t, unit->moby + MOBY_STATE) >= STATE_DEAD || GREF(float, damage) <= 0.0f) {
        unit->moby = 0;
    }

    return unit->moby != 0;
}

/* How many units of `kind` at base `base` there are, or wait to be made; with `all` also those that fell. */
static int count(int kind, int base, int all) {
    int found = 0;

    for (int k = 0; k < s_siege.says->unit_count; ++k) {
        const openrac_siege_unit* says = &s_siege.says->units[k];

        found += says->kind == kind && says->node < 0 && says->team == base
                 && ((all && s_siege.unit[k].made) || s_siege.unit[k].moby != 0 || s_siege.unit[k].due);
    }

    return found;
}

/* Has the units of `kind` at `node`, or at base `base` with a node under 0, made for `team`. */
static void send(int kind, int node, int base, int team) {
    for (int k = 0; k < s_siege.says->unit_count; ++k) {
        const openrac_siege_unit* says = &s_siege.says->units[k];

        if (says->kind == kind && says->node == node && (node >= 0 || says->team == base)) {
            take_away(k);
            s_siege.unit[k].team = (uint8_t)team;
            s_siege.unit[k].due = 1;
        }
    }
}

/* The points of path `index` of the map, and how many there are. */
static int path_of(int index, const float (**points)[4]) {
    const uint8_t* table = s_siege.paths;
    uint32_t head[2], start;
    int32_t count;

    if (index < 0 || table == NULL || s_siege.paths_size < 16u) {
        return 0;
    }

    /* How many there are and where the first begins, then where from there each begins. */
    memcpy(head, table, sizeof head);

    if ((uint32_t)index >= head[0] || 20u + 4u * (uint32_t)index > s_siege.paths_size) {
        return 0;
    }

    memcpy(&start, table + 16u + 4u * (uint32_t)index, sizeof start);
    start += head[1];

    if (start + 16u > s_siege.paths_size) {
        return 0;
    }

    memcpy(&count, table + start, sizeof count);

    if (count <= 0 || (uint32_t)count > (s_siege.paths_size - start - 16u) / 16u) {
        return 0;
    }

    *points = (const float (*)[4])(const void*)(table + start + 16u);
    return count;
}

/* Returns the node's column nearest to where the map has node `k`, 0 for none. */
static gaddr column(int k) {
    const gaddr end = RAC4_HERE(gaddr, MOBYS_END);
    const float* at = s_siege.says->nodes[k].position;
    float least = 4.0f;
    gaddr found = 0;

    for (gaddr m = RAC4_HERE(gaddr, MOBYS); m != 0 && m < end; m += MOBY_SIZE) {
        if (GREF(int16_t, m + MOBY_OCLASS) != CLASS_NODE || GREF(uint8_t, m + MOBY_STATE) >= STATE_DEAD) {
            continue;
        }

        const float off = hypotf(GREF(float, m + MOBY_POS) - at[0], GREF(float, m + MOBY_POS + 4u) - at[1]);

        if (off < least) {
            least = off;
            found = m;
        }
    }

    return found;
}

/* Node `k` was taken: its turrets stand again, and its guards who are not there come, as many as it has. */
static void taken(int k, int team) {
    int left = s_siege.says->nodes[k].guards;

    send(OPENRAC_SIEGE_TURRET, k, 0, team);
    send(OPENRAC_SIEGE_VULCAN, k, 0, team);

    /* Those that waited come first, and then those that fell. */
    for (int fell = 0; fell < 2; ++fell) {
        for (int i = 0; i < s_siege.says->unit_count && left > 0; ++i) {
            const openrac_siege_unit* says = &s_siege.says->units[i];

            if (says->kind == OPENRAC_SIEGE_RANGER && says->node == k && s_siege.unit[i].moby == 0
                && !s_siege.unit[i].due && (says->team != OPENRAC_SIEGE_WAITS) == fell) {
                s_siege.unit[i].team = (uint8_t)team;
                s_siege.unit[i].due = 1;
                --left;
            }
        }
    }
}

static void tick_nodes(void) {
    for (int k = 0; k < s_siege.says->node_count && k < NODES_MOST; ++k) {
        const gaddr node = column(k);
        const gaddr own = node != 0 ? GREF(gaddr, node + MOBY_SETTINGS) : 0;
        const int team = own != 0 ? GREF(uint8_t, own + NODE_TEAM) : NODE_NOBODY;

        if (team < SIEGE_NEUTRAL && team != s_siege.owner[k]) {
            s_siege.owner[k] = team;
            taken(k, team);
        }
    }
}

/* Counts a base's health, for the HUD and to tell its team of attacks. */
static void tick_health(int base) {
    float left = 0.0f, whole = 0.0f, core = 0.0f;

    for (int k = 0; k < s_siege.says->unit_count; ++k) {
        const openrac_siege_unit* says = &s_siege.says->units[k];
        const Unit* unit = &s_siege.unit[k];

        if ((says->kind != OPENRAC_SIEGE_GATLING && says->kind != OPENRAC_SIEGE_CORE) || says->team != base) {
            continue;
        }

        const float now = unit->moby != 0 ? GREF(float, func_00476690(unit->moby)) : unit->due ? says->health : 0.0f;

        whole += says->health;
        left += now;
        core += says->kind == OPENRAC_SIEGE_CORE ? now : 0.0f;
    }

    const int share = whole > 0.0f ? (int)ceilf(100.0f * left / whole) : 0;

    RAC4_HERE(int16_t, MATCH_POINTS + 2u * (uint32_t)base) = (int16_t)share;
    RAC4_HERE(float, MATCH_GAINS + 4u * (uint32_t)base) = 0.0f;

    /* The game itself shows only the teams that have players. */
    func_L00_0061E840(base, 0);
    func_L00_0061E888(base, share);

    s_siege.called[base] -= s_siege.called[base] > 0;
    s_siege.called_core[base] -= s_siege.called_core[base] > 0;

    if (core < s_siege.core[base] && s_siege.called_core[base] == 0) {
        s_siege.called_core[base] = CALL_CORE;
        tell(base, "Your power core is under attack!", NULL);
    } else if (left < s_siege.health[base] && share <= CRITICAL && !s_siege.critical[base]) {
        s_siege.critical[base] = 1;
        tell(base, "Base health critical!", NULL);
    } else if (left < s_siege.health[base] && core == s_siege.core[base] && s_siege.called[base] == 0) {
        s_siege.called[base] = CALL_BASE;
        tell(base, "Your base is under attack!", NULL);
    }

    s_siege.health[base] = left;
    s_siege.core[base] = core;
}

/* The rangers of a base come back by themselves. */
static void tick_rangers(void) {
    for (int k = 0; k < s_siege.says->unit_count; ++k) {
        Unit* unit = &s_siege.unit[k];

        if (s_siege.says->units[k].kind != OPENRAC_SIEGE_RANGER || s_siege.says->units[k].node >= 0 || unit->moby != 0
            || unit->due || !unit->made) {
            continue;
        }

        if (unit->back_in == 0) {
            unit->back_in = (int16_t)(RANGER_BACK + RANGER_BACK_MORE * unit->fell);
            unit->fell = (int16_t)(unit->fell + (unit->fell < REBUILT_OFTEN * 10));
        } else if (--unit->back_in == 0) {
            unit->due = 1;
        }
    }
}

/* Who died comes back when his base's state says, and the bases are on the map to choose from. */
static void tick_back(void) {
    for (uint32_t i = 0; i < HEROES_MOST; ++i) {
        const gaddr hero = local_hero(i);
        const int team = hero != 0 ? rac4_siege_team(hero) : SIEGE_NEUTRAL;
        const int dead = team < SIEGE_NEUTRAL && GREF(float, hero + HERO_HEALTH) <= 0.0f;

        if (dead && !s_siege.dead[i] && GREF(int16_t, hero + HERO_BACK_IN) > 0) {
            const int lost = s_siege.open[team] + (s_siege.rebuilt[team] >= REBUILT_OFTEN);

            GREF(int16_t, hero + HERO_BACK_IN) = (int16_t)(lost == 0 ? BACK_CLOSED : lost == 1 ? BACK_OPEN : BACK_LOST);
            s_siege.dead[i] = 1;
        } else if (!dead) {
            s_siege.dead[i] = 0;
        }
    }

    for (int k = 0; k < s_siege.says->unit_count; ++k) {
        if (s_siege.unit[k].moby != 0 && s_siege.says->units[k].kind == OPENRAC_SIEGE_COMPUTER) {
            func_L00_00631A30(s_siege.unit[k].moby, MARK_BACK, s_siege.says->units[k].team);
        }
    }
}

static void tick_base(int base) {
    static const char* const color[2] = {"Blue", "Red"};
    char text[64];

    /* A base without Gatling turrets is open. */
    if (!s_siege.open[base] && count(OPENRAC_SIEGE_GATLING, base, 0) == 0) {
        s_siege.open[base] = 1;
        snprintf(text, sizeof text, "%s base is open: destroy its power core!", color[base]);
        tell(base, "Your base is open: defend your power core!", text);
    }

    if (count(OPENRAC_SIEGE_CORE, base, 1) != 0 && count(OPENRAC_SIEGE_CORE, base, 0) == 0) {
        s_siege.over = 1;
        RAC4_HERE(int32_t, MATCH_WINNER) = 1 - base;
        func_00543FB0(BY_POINTS);
        return;
    }

    if (s_siege.rebuild_at[base] > 0) {
        if (--s_siege.rebuild_at[base] == 0) {
            ++s_siege.rebuilt[base];
            send(OPENRAC_SIEGE_TURRET, -1, base, base);
            send(OPENRAC_SIEGE_VULCAN, -1, base, base);
        }
    } else if (count(OPENRAC_SIEGE_TURRET, base, 0) + count(OPENRAC_SIEGE_VULCAN, base, 0) == 0) {
        s_siege.rebuild_at[base] = REBUILD_FIRST + REBUILD_MORE * s_siege.rebuilt[base];
    }
}

/* Where unit `k` is to go now: along its path to the end and back, with a rest at each point, and while it
 * fights to the point nearest to whom it fights. */
static void walk_path(int k) {
    Unit* unit = &s_siege.unit[k];
    const float (*at)[4];
    const int points = path_of(s_siege.says->units[k].path, &at);
    const gaddr target = target_of(unit->moby);
    const gaddr foe = target != 0 ? GREF(gaddr, target + TARGET_CHOSEN) : 0;
    const float* p = (const float*)G(unit->moby + MOBY_POS);

    if (points == 0) {
        rac4_mounted_send(unit->moby, s_siege.says->units[k].position);
        return;
    }

    if (foe != 0 || unit->point >= points) {
        const float* to = (const float*)G((foe != 0 ? foe : unit->moby) + MOBY_POS);
        float least = 1e9f;

        for (int i = 0; i < points; ++i) {
            const float off = hypotf(at[i][0] - to[0], at[i][1] - to[1]);

            if (off < least) {
                least = off;
                unit->point = (int16_t)i;
            }
        }
    } else if (hypotf(at[unit->point][0] - p[0], at[unit->point][1] - p[1]) < PATH_NEAR && ++unit->rested > PATH_RESTS) {
        unit->rested = 0;
        unit->back = unit->point + 1 >= points ? 1 : unit->point == 0 ? 0 : unit->back;
        unit->point = (int16_t)(points == 1 ? 0 : unit->point + (unit->back ? -1 : 1));
    }

    rac4_mounted_send(unit->moby, at[unit->point]);
}

/* One with another range for vehicles has that while an enemy is in one. */
static void aim_at_vehicles(int k) {
    const openrac_siege_unit* says = &s_siege.says->units[k];
    const Unit* unit = &s_siege.unit[k];
    const gaddr target = target_of(unit->moby);
    float range = says->range;

    for (uint32_t i = 0; i < HEROES_MOST && target != 0; ++i) {
        const gaddr hero = RAC4_HERE(gaddr, HERO_POINTERS + i * 4u);

        if (hero != 0 && GREF(gaddr, hero + HERO_VEHICLE) != 0 && GREF(int32_t, hero + HERO_TEAM) != unit->team) {
            range = says->vehicles;
        }
    }

    if (target != 0) {
        GREF(float, target + TARGET_RANGE) = range;
    }
}

static void tick_paths(void) {
    for (int k = 0; k < s_siege.says->unit_count; ++k) {
        if (s_siege.unit[k].moby != 0 && s_siege.says->units[k].kind == OPENRAC_SIEGE_RANGER) {
            walk_path(k);
        }

        if (s_siege.unit[k].moby != 0 && s_siege.says->units[k].vehicles > 0.0f) {
            aim_at_vehicles(k);
        }
    }
}

static int is_near(gaddr hero, const float at[3]) {
    const float* p = (const float*)G(hero + HERO_POSITION);

    return hypotf(p[0] - at[0], p[1] - at[1]) < PAD_NEAR && fabsf(p[2] - at[2]) < PAD_HIGH;
}

/* A hero on a teleporter's pad goes to the other one with the triangle button. */
static void tick_pads(void) {
    const gaddr room = openrac_guest_block("openrac", "siege-pads", 32u, 16);

    for (uint32_t i = 0; i < HEROES_MOST && room != 0; ++i) {
        const gaddr hero = local_hero(i);

        if (hero == 0 || GREF(float, hero + HERO_HEALTH) <= 0.0f || GREF(gaddr, hero + HERO_VEHICLE) != 0
            || GREF(gaddr, hero + HERO_PAD) == 0) {
            continue;
        }

        for (int k = 0; k < s_siege.says->unit_count; ++k) {
            const openrac_siege_unit* pad = &s_siege.says->units[k];

            if ((pad->kind != OPENRAC_SIEGE_ENTRANCE && pad->kind != OPENRAC_SIEGE_EXIT) || pad->other < 0
                || !is_near(hero, pad->position)) {
                continue;
            }

            if (pad->kind == OPENRAC_SIEGE_ENTRANCE && pad->team != GREF(int32_t, hero + HERO_TEAM)
                && !s_siege.open[pad->team]) {
                say(hero, "You must destroy the gatling turrets before you can infiltrate your enemy's base!");
            } else if ((GREF(int32_t, GREF(gaddr, hero + HERO_PAD) + PAD_PRESSED) & PAD_TRIANGLE) == 0) {
                say(hero, "\x12 Teleport");
            } else {
                const openrac_siege_unit* to = &s_siege.says->units[pad->other];

                memcpy(G(room), to->position, 12u);
                GREF(float, room + 8u) += 0.25f;
                GREF(float, room + 12u) = 0.0f;
                memset(G(room + 16u), 0, 16u);
                GREF(float, room + 24u) = to->yaw;
                func_0051FDC0(hero, room, room + 16u, 0, 1, 1, 0, 1);
            }

            break;
        }
    }
}

static void begin(const openrac_siege* says, int map) {
    openrac_mounted_map of;

    memset(&s_siege, 0, sizeof s_siege);

    if (openrac_game_mounted_map(map, &of)) {
        s_siege.paths = of.paths;
        s_siege.paths_size = of.paths_size;
    }

    s_siege.says = says;
    s_siege.map = map;
    s_siege.load = rac4_program_loads();

    for (int k = 0; k < NODES_MOST; ++k) {
        s_siege.owner[k] = SIEGE_NEUTRAL;
    }

    for (int k = 0; k < says->unit_count; ++k) {
        s_siege.unit[k].team = (uint8_t)says->units[k].team;
        s_siege.unit[k].point = INT16_MAX;
        s_siege.unit[k].due = says->units[k].team != OPENRAC_SIEGE_WAITS && says->units[k].oclass != 0;
    }

    fprintf(stderr, "[info] rac4: siege with %d units\n", says->unit_count);
}

void rac4_siege_tick(void) {
    const int map = rac4_siege_on() && rac4_in_level() && RAC4_HERE(int32_t, MULTIPLAYER) == 1 ? rac4_map_now() : 0;
    const openrac_siege* says = map != 0 ? openrac_game_mounted_siege(map) : NULL;

    if (says == NULL) {
        s_siege.says = NULL;
        return;
    }

    if (GREF(int32_t, GAME_MODE) != MODE_PLAY || rac4_hero() == 0) {
        return;
    }

    if (s_siege.says != says || s_siege.load != rac4_program_loads()) {
        begin(says, map);
    }

    for (int k = 0, left = PUT_A_TICK; k < says->unit_count; ++k) {
        if (!s_siege.unit[k].due) {
            stands(k);
        } else if (left > 0) {
            --left;
            put(k, s_siege.unit[k].team);
        }
    }

    if (s_siege.over || RAC4_HERE(int32_t, MATCH_OVER) != 0) {
        return;
    }

    tick_nodes();
    tick_paths();
    tick_base(SIEGE_BLUE);

    if (!s_siege.over) {
        tick_base(SIEGE_RED);
    }

    tick_pads();
    tick_rangers();
    tick_back();
    tick_health(SIEGE_BLUE);
    tick_health(SIEGE_RED);
}

int rac4_siege_team(gaddr hero) {
    const uint32_t team = s_siege.says != NULL ? GREF(uint32_t, hero + HERO_TEAM) : SIEGE_NEUTRAL;

    return team < SIEGE_NEUTRAL ? (int)team : SIEGE_NEUTRAL;
}

int rac4_siege_sheltered(gaddr moby, gaddr attacker) {
    const rac4_noted_moby* noted = rac4_noted(moby);

    if (s_siege.says == NULL || noted == NULL || noted->unit == 0) {
        return 0;
    }

    const openrac_siege_unit* says = &s_siege.says->units[noted->unit - 1];
    const gaddr target = target_of(moby);

    if (is_thing(says->kind)) {
        return 1;
    }

    const int fights = target != 0 && GREF(gaddr, target + TARGET_CHOSEN) != 0;

    /* A Gatling turret is closed while it has nobody to shoot at. */
    if (says->kind == OPENRAC_SIEGE_GATLING) {
        return !fights;
    }

    /* The others cannot be hurt from outside their range while they have. */
    if (says->kind == OPENRAC_SIEGE_TURRET && fights && attacker != 0) {
        const float* a = (const float*)G(moby + MOBY_POS);
        const float* b = (const float*)G(attacker + MOBY_POS);

        return hypotf(a[0] - b[0], a[1] - b[1]) > says->range + 2.0f;
    }

    return 0;
}

/* hero_get_spawn_point: at the node he chose while it is his team's, and otherwise at his base. */
void func_005459B8(gaddr hero, gaddr position, gaddr angles, int first) {
    const int team = rac4_siege_team(hero);
    const gaddr at = GREF(gaddr, hero + HERO_BACK_AT);
    const gaddr own = at != 0 && GREF(int16_t, at + MOBY_OCLASS) == CLASS_NODE ? GREF(gaddr, at + MOBY_SETTINGS) : 0;
    const gaddr rule = GREF(gaddr, MATCH_RULES) + RULE_BACK_AT;
    const int8_t kind = GREF(int8_t, rule);

    if (team < SIEGE_NEUTRAL && (own == 0 || GREF(uint8_t, own + NODE_TEAM) != team)) {
        GREF(gaddr, hero + HERO_BACK_AT) = 0;
        GREF(int8_t, rule) = BACK_AT_BASE;
    }

    func_005459B8__game(hero, position, angles, first);
    GREF(int8_t, rule) = kind;
}

/* moby_is_on_local_team: whether a player can choose that mark of the map to come back at. His base is one. */
int func_0047EC08(int player, gaddr moby) {
    const rac4_noted_moby* noted = s_siege.says != NULL && moby != 0 ? rac4_noted(moby) : NULL;

    if (noted == NULL || noted->unit == 0) {
        return func_0047EC08__game(player, moby);
    }

    const openrac_siege_unit* says = &s_siege.says->units[noted->unit - 1];
    const gaddr hero = local_hero((uint32_t)player);

    return says->kind == OPENRAC_SIEGE_COMPUTER && hero != 0 && says->team == rac4_siege_team(hero);
}

/* node_crank_update: in a siege a crank goes as often round as the other game's, and stays where it was left. */
void func_L01_004D0BF8(gaddr crank) {
    const gaddr own = s_siege.says != NULL ? GREF(gaddr, crank + MOBY_SETTINGS) : 0;

    if (own != 0) {
        GREF(float, own + CRANK_TURNS) = s_siege.says->nodes[0].turns * 0.5f;

        if (GREF(int32_t, own + CRANK_PLAYER) == -1) {
            GREF(int32_t, own + CRANK_OTHER_TEAM) = GREF(int32_t, own + CRANK_TEAM);
        }
    }

    func_L01_004D0BF8__game(crank);
}
