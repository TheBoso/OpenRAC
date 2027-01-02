/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: the campaign's bosses outside their arenas. The settings of each number places of its own
 * level: areas it flies to, paths it throws along, groups of mobys it sends out, a door it waits for.
 * In another level those are other places or none. So each gets places of its own here, in the memory
 * after its settings, round the spot it stands on; and they come after the hero when that one leaves. */
#include "foreign_arena.h"

#include <math.h>
#include <string.h>

#include "foreign_class.h"
#include "foreign_ship.h"
#include "rac4_game.h"

int32_t rac4_slot_of(gaddr moby);
int func_00441088(gaddr from, gaddr to, int what, gaddr skip, int extra); /* coll_test_line */
void func_0049A670(int player, uint32_t pages, int shown);                /* ui_overlays_request */
void func_0046BDD0(gaddr moby);                                           /* moby_delete */

enum {
    MOBY_SIZE = 0x100,
    MOBY_POS = 0x10,
    MOBY_STATE = 0x20,
    MOBY_SETTINGS = 0xAC
};

#define STATE_DEAD 0x80u
#define MOBYS 0x002213F4u
#define MOBYS_END 0x00221410u
/* The page of the HUD with a boss's health, which it puts up at its start and takes down as it dies. */
#define PAGE_BOSS 0x400u

/* The level's areas, 0x80 bytes each: three axes and a middle, then the rows that take a place to
 * -1..1 in it (view_contains_point). And its paths: a count, and the points 16 bytes on. */
#define AREAS 0x00221478u
#define AREA_SIZE 0x80u
#define PATHS 0x0026F640u
#define PATHS_COUNT 254u
#define PATHS_OURS 16u /* the last ones, which no level has (a level's paths are 130 at most) */
#define PATH_POINTS 12u

/* What an arena has: its middle, its areas and its path. */
enum {
    ARENA_MIDDLE = 0x00,
    ARENA_AREAS = 0x10,
    ARENA_PATH = 0x400,
    ARENA_LINE = 0x4E0
};

#define ARENA_REACH 24.0f /* from its middle to a side */
#define SPOT_AWAY 15.0f /* and to each of the four spots in it, where there is ground all the way */
#define SPOT_STEP 1.5f
#define STEP_HEIGHT 1.5f       /* the most the ground goes up or down in a step */
#define STEP_ABOVE 1.0f        /* and how high above it nothing stands in the way */
#define LINE_POINT 0x00239760u /* where the last line hit: coll_test_line */
#define LINE_GROUND 2
#define SPOT_REACH 8.0f
#define PATH_RADIUS 14.0f
/* The hero is out of it from here on, or on another floor. */
#define HERO_LEFT 34.0f
#define HERO_ABOVE 12.0f

#define NO_GROUP 0x7FFF /* past the last group there is: nobody is in it */

/* What a word of the settings is to be. */
typedef enum {
    WORD_END,
    WORD_NONE,   /* no area, path or moby */
    WORD_GROUP,  /* an empty group */
    WORD_ARENA,  /* the whole arena */
    WORD_MIDDLE, /* a small area in its middle */
    WORD_SPOT,   /* one of its four spots */
    WORD_PATH,   /* the path round it */
    WORD_SELF,   /* the boss's own place in the moby table */
    WORD_HEIGHT  /* the height of its floor, which its start sets to its own arena's */
} WordKind;

typedef struct {
    uint16_t at;
    uint8_t kind, spot;
} Word;

/* Shellshock's end: he waits for the next of his fights, and his mission is won. */
#define SHELLSHOCK 8373
#define SHELLSHOCK_LEVEL 5
#define SHELLSHOCK_BEATEN 18
#define MISSION_RESULT 0x0021EA5Cu /* in his level's program: challenge_result */

/* By class. `middle` is where its level's program keeps the middle of the arena, 0 for nowhere. */
static const struct {
    int16_t oclass;
    int8_t level;
    gaddr middle;
    Word words[32];
} k_bosses[] = {
    /* Shellshock: a door to come in by, the way out, the switch of the next wave. */
    {SHELLSHOCK,
     SHELLSHOCK_LEVEL,
     0,
     {{0x534, WORD_NONE, 0},
      {0x538, WORD_NONE, 0},
      {0x53C, WORD_NONE, 0},
      {0x540, WORD_NONE, 0},
      {0x54C, WORD_NONE, 0}}},
    /* Reactor: the zones it looks in and the corner it calls for help from. */
    {8382, 1, 0, {{0x460, WORD_NONE, 0}, {0x464, WORD_NONE, 0}, {0x548, WORD_MIDDLE, 0}}},
    /* The Eviscerator: the zone it looks in, what it waits for behind its shield, and where. */
    {9402,
     1,
     0,
     {{0x490, WORD_NONE, 0},
      {0x540, WORD_SELF, 0},
      {0x544, WORD_SELF, 0},
      {0x550, WORD_SPOT, 0},
      {0x554, WORD_SPOT, 1},
      {0x558, WORD_SPOT, 2},
      {0x55C, WORD_SPOT, 3}}},
    /* Ace Hardlight (station_boss_arena_center). */
    {9488, 1, 0x00223DB0u, {{0}}},
    /* Gleeman Vox (control_boss_arena_center): the body of his second form, his beams' paths, the
     * groups he sends, and where he flies and throws from in both forms. */
    {9734,
     15,
     0x002236A0u,
     {{0x100, WORD_NONE, 0},   {0x114, WORD_PATH, 0},   {0x118, WORD_PATH, 0},
      {0x11C, WORD_PATH, 0},   {0x120, WORD_PATH, 0},   {0x124, WORD_PATH, 0},
      {0x128, WORD_PATH, 0},   {0x12C, WORD_PATH, 0},   {0x130, WORD_PATH, 0},
      {0x1B8, WORD_HEIGHT, 0}, {0x1D4, WORD_GROUP, 0},  {0x1D8, WORD_GROUP, 0},
      {0x1DC, WORD_GROUP, 0},  {0x1F0, WORD_SPOT, 0},   {0x1F4, WORD_MIDDLE, 0},
      {0x1F8, WORD_SPOT, 1},   {0x1FC, WORD_MIDDLE, 0}, {0x200, WORD_NONE, 0},
      {0x204, WORD_ARENA, 0},  {0x20C, WORD_PATH, 0},   {0x210, WORD_PATH, 0},
      {0x268, WORD_ARENA, 0},  {0x26C, WORD_NONE, 0},   {0x270, WORD_GROUP, 0},
      {0x274, WORD_GROUP, 0},  {0x278, WORD_GROUP, 0}}},
};

#define BOSSES ((int)(sizeof k_bosses / sizeof k_bosses[0]))

/* The middle a program had before the update that runs, and where; 0 for none. */
static gaddr s_middle_at;
static __int128 s_middle;
/* And the same of the mission's result; the boss that runs. */
static gaddr s_result_at;
static int32_t s_result;
static gaddr s_boss;

static int boss_of(int oclass) {
    for (int i = 0; i < BOSSES; ++i) {
        if (k_bosses[i].oclass == oclass) {
            return i;
        }
    }

    return -1;
}

static void write_row(gaddr at, float x, float y, float z, float w) {
    GREF(float, at) = x;
    GREF(float, at + 4u) = y;
    GREF(float, at + 8u) = z;
    GREF(float, at + 12u) = w;
}

static void write_area(gaddr at, float x, float y, float z, float reach) {
    write_row(at, reach, 0.0f, 0.0f, 0.0f);
    write_row(at + 0x10u, 0.0f, reach, 0.0f, 0.0f);
    write_row(at + 0x20u, 0.0f, 0.0f, reach, 0.0f);
    write_row(at + 0x30u, x, y, z, 1.0f);
    write_row(at + 0x40u, 1.0f / reach, 0.0f, 0.0f, 0.0f);
    write_row(at + 0x50u, 0.0f, 1.0f / reach, 0.0f, 0.0f);
    write_row(at + 0x60u, 0.0f, 0.0f, 1.0f / reach, 0.0f);
    write_row(at + 0x70u, 0.0f, 0.0f, 0.0f, 0.0f);
}

/* Where the areas of an arena start: as far into 0x80 bytes as the level's own, which they are numbered
 * from. */
static gaddr areas_of(gaddr arena) {
    const gaddr table = GREF(gaddr, OPENRAC_DATA(AREAS));

    return arena + ARENA_AREAS + ((table - (arena + ARENA_AREAS)) & (AREA_SIZE - 1u));
}

/* Whether the game's line from one place to another hits the ground or a wall. */
static int line_hits(gaddr arena, float x, float y, float z, float to_x, float to_y, float to_z) {
    const gaddr from = arena + ARENA_LINE;

    write_row(from, x, y, z, 1.0f);
    write_row(from + 0x10u, to_x, to_y, to_z, 1.0f);
    return func_00441088(from, from + 0x10u, LINE_GROUND, 0, 0);
}

/* Writes the area at `at` round the spot `away` of (x, y, z) along (dx, dy), or as near to that as one can
 * walk. */
static void write_spot(gaddr arena, gaddr at, float x, float y, float z, float dx, float dy) {
    for (float gone = 0.0f; gone < SPOT_AWAY; gone += SPOT_STEP) {
        const float next_x = x + dx * SPOT_STEP, next_y = y + dy * SPOT_STEP;

        if (line_hits(arena, x, y, z + STEP_ABOVE, next_x, next_y, z + STEP_ABOVE)
            || !line_hits(
                arena, next_x, next_y, z + STEP_HEIGHT, next_x, next_y, z - STEP_HEIGHT
            )) {
            break;
        }

        x = next_x;
        y = next_y;
        z = RAC4_HERE(float, LINE_POINT + 8u);
    }

    write_area(at, x, y, z, SPOT_REACH);
}

/* Puts `arena` round the place at `place`; in the loaded program. */
static void put_arena(gaddr arena, gaddr place) {
    const float x = GREF(float, place), y = GREF(float, place + 4u), z = GREF(float, place + 8u);
    const gaddr areas = areas_of(arena), path = arena + ARENA_PATH;

    write_row(arena + ARENA_MIDDLE, x, y, z, 1.0f);
    write_area(areas, x, y, z, ARENA_REACH);
    write_area(areas + AREA_SIZE, x, y, z, SPOT_REACH);
    write_spot(arena, areas + 2u * AREA_SIZE, x, y, z, 0.0f, 1.0f);
    write_spot(arena, areas + 3u * AREA_SIZE, x, y, z, 0.0f, -1.0f);
    write_spot(arena, areas + 4u * AREA_SIZE, x, y, z, 1.0f, 0.0f);
    write_spot(arena, areas + 5u * AREA_SIZE, x, y, z, -1.0f, 0.0f);
    GREF(int32_t, path) = (int32_t)PATH_POINTS;

    for (uint32_t i = 0; i < PATH_POINTS; ++i) {
        const float angle = (float)i * 6.2831855f / (float)PATH_POINTS;

        write_row(
            path + 0x10u + i * 0x10u,
            x + cosf(angle) * PATH_RADIUS,
            y + sinf(angle) * PATH_RADIUS,
            z,
            0.0f
        );
    }
}

/* Returns the number of a path that is the one at `path`, -1 for none free. */
static int32_t number_path(gaddr path, gaddr settings) {
    const uint32_t number =
        PATHS_COUNT - 1u - (settings / (RAC4_ARENA_AT + RAC4_ARENA_SIZE)) % PATHS_OURS;
    const gaddr at = OPENRAC_DATA(PATHS) + number * 4u;
    const gaddr was = GREF(gaddr, at);

    /* One the level has, if it ever had that many. */
    if (was != 0 && (was < GUEST_PORT_LOW || was - GUEST_PORT_LOW >= GUEST_PORT_LOW_SIZE)) {
        return -1;
    }

    GREF(gaddr, at) = path;
    return (int32_t)number;
}

void rac4_make_arena(gaddr moby, int oclass) {
    const int boss = boss_of(oclass);
    const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS);

    if (boss < 0 || settings == 0) {
        return;
    }

    const gaddr arena = settings + RAC4_ARENA_AT, areas = areas_of(arena);
    const gaddr table = GREF(gaddr, OPENRAC_DATA(AREAS));
    const int32_t first = (int32_t)(areas - table) / (int32_t)AREA_SIZE;
    const int32_t path = number_path(arena + ARENA_PATH, settings);

    put_arena(arena, moby + MOBY_POS);

    for (const Word* w = k_bosses[boss].words; w->kind != WORD_END; ++w) {
        int32_t value = -1;

        switch ((WordKind)w->kind) {
            case WORD_GROUP:
                value = NO_GROUP;
                break;
            case WORD_ARENA:
                value = first;
                break;
            case WORD_MIDDLE:
                value = first + 1;
                break;
            case WORD_SPOT:
                value = first + 2 + w->spot;
                break;
            case WORD_PATH:
                value = path;
                break;
            case WORD_SELF:
                value = rac4_slot_of(moby);
                break;
            case WORD_HEIGHT:
                continue;
            default:
                break;
        }

        GREF(int32_t, settings + w->at) = value;
    }
}

/* Returns the arena of `moby`, a boss made here, 0 for none; and which boss it is. */
static gaddr arena_of(gaddr moby, int* boss) {
    *boss = boss_of(GREF(int16_t, moby + MOBY_OCLASS));

    const gaddr settings = *boss >= 0 ? GREF(gaddr, moby + MOBY_SETTINGS) : 0;

    /* One of the level's own has its settings elsewhere. */
    return settings >= GUEST_PORT_LOW && settings - GUEST_PORT_LOW < GUEST_PORT_LOW_SIZE
               ? settings + RAC4_ARENA_AT
               : 0;
}

void rac4_move_arena(gaddr moby) {
    int boss;

    rac4_ship_move(moby);

    const gaddr arena = arena_of(moby, &boss), hero = arena != 0 ? rac4_hero() : 0;

    if (hero == 0) {
        return;
    }

    const gaddr place = hero + HERO_POSITION;
    const float x = GREF(float, place) - GREF(float, arena);
    const float y = GREF(float, place + 4u) - GREF(float, arena + 4u);
    const float z = GREF(float, place + 8u) - GREF(float, arena + 8u);

    if (x * x + y * y > HERO_LEFT * HERO_LEFT || fabsf(z) > HERO_ABOVE) {
        put_arena(arena, place);
    }
}

void rac4_enter_arena(gaddr moby, int level) {
    int boss;

    rac4_ship_enter(moby);

    const gaddr arena = arena_of(moby, &boss);

    s_middle_at = 0;
    s_result_at = 0;
    s_boss = arena != 0 ? moby : 0;

    if (arena == 0) {
        return;
    }

    if (k_bosses[boss].oclass == SHELLSHOCK && level == SHELLSHOCK_LEVEL) {
        s_result_at = OPENRAC_LDATA(level, MISSION_RESULT);
        s_result = GREF(int32_t, s_result_at);
    }

    for (const Word* w = k_bosses[boss].words; w->kind != WORD_END; ++w) {
        if (w->kind == WORD_HEIGHT) {
            GREF(float, arena - RAC4_ARENA_AT + w->at) = GREF(float, arena + ARENA_MIDDLE + 8u);
        }
    }

    if (k_bosses[boss].middle != 0 && k_bosses[boss].level == level) {
        s_middle_at = OPENRAC_LDATA(level, k_bosses[boss].middle);
        s_middle = GREF(__int128, s_middle_at);
        GREF(__int128, s_middle_at) = GREF(__int128, arena + ARENA_MIDDLE);
    }
}

void rac4_leave_arena(void) {
    if (s_middle_at != 0) {
        GREF(__int128, s_middle_at) = s_middle;
        s_middle_at = 0;
    }

    if (s_result_at != 0) {
        GREF(int32_t, s_result_at) = s_result;
        s_result_at = 0;
    }

    /* Beaten, he would start again. */
    if (s_boss != 0 && GREF(int16_t, s_boss + MOBY_OCLASS) == SHELLSHOCK
        && GREF(uint8_t, s_boss + MOBY_STATE) == SHELLSHOCK_BEATEN) {
        func_0046BDD0(s_boss);
    }

    s_boss = 0;
}

void rac4_end_arena(gaddr moby) {
    const gaddr end = GREF(gaddr, OPENRAC_DATA(MOBYS_END));

    if (boss_of(GREF(int16_t, moby + MOBY_OCLASS)) < 0) {
        return;
    }

    /* Another one still shows its own. */
    for (gaddr m = GREF(gaddr, OPENRAC_DATA(MOBYS)); m != 0 && m < end; m += MOBY_SIZE) {
        if (m != moby && GREF(uint8_t, m + MOBY_STATE) < STATE_DEAD
            && boss_of(GREF(int16_t, m + MOBY_OCLASS)) >= 0) {
            return;
        }
    }

    func_0049A670(0, PAGE_BOSS, 0);
}
