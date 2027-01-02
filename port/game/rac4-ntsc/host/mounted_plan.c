/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: the plan of a mounted game's map (docs/port/DMOD.md, Maps), on the radar and in the
 * multiplayer menus, where the disc's maps have a picture each. */
#include <string.h>

#include "mounted_map.h"
#include "openrac/guest.h"
#include "openrac/mounts.h"
#include "rac4_game.h"
#include "rac4_version.h"

/* A picture as the disc has them: a head, a palette and the pixels. */
enum {
    PICTURE_MAGIC = 0x00,
    PICTURE_WIDTH = 0x08,
    PICTURE_HEIGHT = 0x0C,
    PICTURE_FORMAT = 0x10,
    PICTURE_ONE = 0x1C,
    PICTURE_PALETTE = 0x20
};

#define MAGIC 0x50494632u /* "2FIP" */
#define FOUR_BITS 0x14
#define EIGHT_BITS 0x13
#define OPAQUE 0x80000000u

#define MAP_STATE OPENRAC_DATA(0x00308B60u) /* +4 the number of the picture that is loaded, +0x10 where it is and its size */
#define MENU_PLAN 0x003846D0u /* where the menus unpack the plan of a map to */

gaddr func_004964C8(void);
gaddr func_004A2A48(int place);
int func_004A2D90(gaddr unpacker, gaddr source, gaddr destination);
void func_004AD448__game(int level, int variant);

static unsigned shade_at(const openrac_mounted_map* map, int x, int y) {
    const unsigned two = map->plan[(y * OPENRAC_PLAN_SIZE + x) / 2];

    return x % 2 != 0 ? two >> 4 : two & 15u;
}

/* The radar's picture of `map`, in the colours the disc's have: light floors, dark walls, and where there
 * is no ground half clear. */
static void draw_radar(const openrac_mounted_map* map, gaddr to) {
    memset(G(to), 0, PICTURE_PALETTE + 0x40);
    GREF(uint32_t, to + PICTURE_MAGIC) = MAGIC;
    GREF(int32_t, to + PICTURE_WIDTH) = OPENRAC_PLAN_SIZE;
    GREF(int32_t, to + PICTURE_HEIGHT) = OPENRAC_PLAN_SIZE;
    GREF(int32_t, to + PICTURE_FORMAT) = FOUR_BITS;
    GREF(int32_t, to + PICTURE_ONE) = 1;

    for (unsigned shade = 0; shade < 16; ++shade) {
        const unsigned grey = shade == 0                     ? 137
                              : shade <= OPENRAC_PLAN_FLOORS ? 175 + 5 * shade
                              : shade == OPENRAC_PLAN_SLOPE  ? 100
                              : shade == OPENRAC_PLAN_EDGE   ? 50
                                                             : 15;

        GREF(uint32_t, to + PICTURE_PALETTE + 4 * shade) = grey * 0x10101u | (shade == 0 ? 61u << 24 : OPAQUE);
    }

    memcpy(G(to + PICTURE_PALETTE + 0x40), map->plan, OPENRAC_PLAN_SIZE * OPENRAC_PLAN_SIZE / 2);
}

/* map_load_level_image: the picture of the level's plan, for the radar. */
void func_004AD448(int level, int variant) {
    const int number = rac4_map_now();
    openrac_mounted_map map;

    if (number == 0 || !openrac_game_mounted_map(number, &map) || map.plan == NULL) {
        func_004AD448__game(level, variant);
        return;
    }

    if (GREF(int32_t, MAP_STATE + 4) == number) {
        return;
    }

    const gaddr room = func_004964C8();

    GREF(int32_t, MAP_STATE + 4) = number;
    draw_radar(&map, room);

    for (unsigned i = 0; i < 4; ++i) {
        GREF(float, MAP_STATE + 0x10 + 4 * i) = map.plan_square[i < 2 ? i : 2];
    }

    func_004A2D90(func_004A2A48(0), room, 0);
}

/* The colours of the menus' picture: LAYERS of SHADES reds, the backdrop's own and what is over it. */
enum { BARE, LOW, MIDDLE, HIGH, SLOPE, HALF_EDGE, FAINT_RIM, RIM, LAYERS };
#define SHADES 32u

static uint32_t menu_colour(unsigned layer, unsigned shade) {
    static const struct {
        uint8_t keeps, red, other; /* how much of the backdrop is seen, in parts of 8, and what is added */
    } k_layers[LAYERS] = {{8, 0, 0}, {6, 44, 0}, {6, 60, 0}, {6, 78, 2}, {5, 12, 0}, {3, 78, 40}, {3, 96, 50}, {1, 134, 84}};
    const unsigned red = (shade * 4u + 2u) * k_layers[layer].keeps / 8u + k_layers[layer].red;
    const unsigned other = k_layers[layer].other;

    return OPAQUE | other << 16 | other << 8 | red;
}

/* A palette of 256 colours has those of bits 3 and 4 in each other's place. */
static unsigned in_palette(unsigned index) { return (index & ~0x18u) | (index & 8u) << 1 | (index & 16u) >> 1; }

/* Which layer the pixels of `map` from (x0, y0) up to (x1, y1) are. */
static unsigned layer_of(const openrac_mounted_map* map, int x0, int y0, int x1, int y1) {
    int rims = 0, edges = 0, all = 0;
    unsigned most = 0;

    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x, ++all) {
            if (x < 0 || y < 0 || x >= OPENRAC_PLAN_SIZE || y >= OPENRAC_PLAN_SIZE) {
                continue;
            }

            const unsigned shade = shade_at(map, x, y);

            rims += shade == OPENRAC_PLAN_RIM;
            edges += shade == OPENRAC_PLAN_EDGE;

            if (shade <= OPENRAC_PLAN_SLOPE && shade > most) {
                most = shade;
            }
        }
    }

    return rims * 4 >= all                 ? RIM
           : rims > 0                      ? FAINT_RIM
           : edges * 4 >= all              ? HALF_EDGE
           : most == OPENRAC_PLAN_SLOPE    ? SLOPE
           : most == 0                     ? BARE
           : LOW + (most - 1) * 3 / OPENRAC_PLAN_FLOORS;
}

void rac4_map_menu_plan(int number) {
    enum { SIDE = 256 };
    /* How wide and how high the menus show one of its pixels. */
    const float wide = 0.48f, high = 0.74f;
    const gaddr palette = MENU_PLAN + PICTURE_PALETTE, pixels = palette + 0x400;
    int first[2] = {OPENRAC_PLAN_SIZE, OPENRAC_PLAN_SIZE}, last[2] = {0, 0};
    uint8_t reds[256];
    openrac_mounted_map map;

    if (!openrac_game_mounted_map(number, &map) || map.plan == NULL || GREF(uint32_t, MENU_PLAN) != MAGIC
        || GREF(int32_t, MENU_PLAN + PICTURE_FORMAT) != EIGHT_BITS || GREF(int32_t, MENU_PLAN + PICTURE_WIDTH) != SIDE
        || GREF(int32_t, MENU_PLAN + PICTURE_HEIGHT) != SIDE) {
        return;
    }

    for (int y = 0; y < OPENRAC_PLAN_SIZE; ++y) {
        for (int x = 0; x < OPENRAC_PLAN_SIZE; ++x) {
            if (shade_at(&map, x, y) != 0) {
                first[0] = x < first[0] ? x : first[0];
                first[1] = y < first[1] ? y : first[1];
                last[0] = x > last[0] ? x : last[0];
                last[1] = y > last[1] ? y : last[1];
            }
        }
    }

    for (unsigned i = 0; i < 256; ++i) {
        reds[i] = GREF(uint8_t, palette + 4 * in_palette(i));
    }

    for (unsigned i = 0; i < LAYERS * SHADES; ++i) {
        GREF(uint32_t, palette + 4 * in_palette(i)) = menu_colour(i / SHADES, i % SHADES);
    }

    /* All of the ground is to be seen, with some room around it. */
    const float across = (float)(last[0] - first[0]) / (wide * SIDE), down = (float)(last[1] - first[1]) / (high * SIDE);
    const float scale = (across > down ? across : down) * 1.08f;
    const float middle[2] = {(float)(first[0] + last[0]) / 2.0f, (float)(first[1] + last[1]) / 2.0f};

    for (int y = 0; y < SIDE; ++y) {
        const int y0 = (int)(middle[1] + (float)(y - SIDE / 2) * high * scale);
        const int y1 = (int)(middle[1] + (float)(y + 1 - SIDE / 2) * high * scale);

        for (int x = 0; x < SIDE; ++x) {
            const int x0 = (int)(middle[0] + (float)(x - SIDE / 2) * wide * scale);
            const int x1 = (int)(middle[0] + (float)(x + 1 - SIDE / 2) * wide * scale);
            const gaddr at = pixels + (uint32_t)(y * SIDE + x);
            const unsigned red = reds[GREF(uint8_t, at)] / 4u;

            GREF(uint8_t, at) = (uint8_t)(layer_of(&map, x0, y0, x1 > x0 ? x1 : x0 + 1, y1 > y0 ? y1 : y0 + 1) * SHADES
                                          + (red < SHADES ? red : SHADES - 1u));
        }
    }
}
