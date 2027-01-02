/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: what the effects of a moby of another level's (foreign_class.c) are drawn with. Each level has two
 * tables of pictures of its own: the effect textures, which its code names by number for beams, flames and
 * glows, and the sprites of its particles, a list of them for each type of particle. The first
 * EFFECTS_SHARED of the one are the same in every level (measured, by their bytes); those from there on are
 * another picture in each, or none. And a level has no list for a few types that none of its own mobys make.
 * Both are copied from the disc to the port's memory: an effect texture as it is drawn for the first time, the
 * lists as the first class of a level is imported. */
#include "foreign_effects.h"

#include <string.h>

#include "foreign_class.h"
#include "foreign_level.h"
#include "openrac/game_host.h"
#include "rac4_game.h"

/* The effect textures that a level has for itself: from this number, and how many at most. */
#define EFFECTS_SHARED 98
#define EFFECTS_OWN 24
/* Where their handles say they are in the GS memory: in the picture that is shown, where no texture is
 * (textures.c goes by the place). Each takes two places, its pixels' and its palette's. */
#define PLACES_FIRST 0x10
#define PLACES_END 0xC00
/* The program's tables have room for as many sprites: a number from here on is one imported. */
#define SPRITES_FIRST 128
#define SPRITES_MAX 64
/* By type of particle the list of its sprites. */
#define PARTICLE_LISTS 0x00270918u
#define PARTICLE_KINDS 150

#define PALETTE_SIZE 0x400u

/* A handle's words (texture_cache_get_tex0): eight bits a texel, its alpha used, its palette loaded. */
#define HANDLE_KIND (0x13ull << 20)
#define HANDLE_ALPHA (1ull << 34)
#define HANDLE_PALETTE (4ull << 61)

/* The game thread's, and of the program loaded. */
static struct {
    gaddr palette; /* and its pixels after it; 0 for one not drawn yet */
    uint64_t handle;
} s_effects[RAC4_FOREIGN_LEVELS][EFFECTS_OWN];

static int s_place = PLACES_FIRST;

static struct {
    gaddr palette;
    int log2_side;
} s_sprites[SPRITES_MAX];

static int s_sprite_count;
static uint8_t s_sprites_of[RAC4_FOREIGN_LEVELS]; /* whose lists were looked through */

void rac4_forget_effects(void) {
    memset(s_effects, 0, sizeof s_effects);
    memset(s_sprites_of, 0, sizeof s_sprites_of);
    s_place = PLACES_FIRST;
    s_sprite_count = 0;
}

static int log2_of(uint32_t size) {
    int n = 0;

    while (n < 10 && (1u << n) < size) {
        ++n;
    }

    return n;
}

/* Copies `picture`, the palette first, and returns its address; 0 for no room. */
static gaddr keep_picture(const rac4_level_picture* picture) {
    const uint32_t size = (uint32_t)picture->width * picture->height;
    const gaddr at = rac4_foreign_room(PALETTE_SIZE + size);

    if (at != 0) {
        memcpy(G(at), picture->palette, PALETTE_SIZE);
        memcpy(G(at + PALETTE_SIZE), picture->pixels, size);
    }

    return at;
}

int rac4_foreign_effect(int number, uint64_t* handle, gaddr* pixels, gaddr* palette) {
    const int level = rac4_foreign_running(), own = number - EFFECTS_SHARED;
    rac4_level_picture picture;

    if (level < 0 || own < 0 || own >= EFFECTS_OWN) {
        return 0;
    }

    if (s_effects[level][own].palette == 0) {
        /* The level has none of that number, or it cannot be had. */
        if (s_place >= PLACES_END || !rac4_level_effect(level, number, &picture)) {
            return 0;
        }

        const gaddr at = keep_picture(&picture);
        const int width = log2_of(picture.width), height = log2_of(picture.height);

        if (at == 0) {
            return 0;
        }

        s_effects[level][own].palette = at;
        s_effects[level][own].handle =
            (uint64_t)(unsigned)s_place | (uint64_t)(width > 6 ? 1u << (width - 6) : 1u) << 14 | HANDLE_KIND
            | (uint64_t)(unsigned)width << 26 | (uint64_t)(unsigned)height << 30 | HANDLE_ALPHA
            | (uint64_t)(unsigned)(s_place + 1) << 37 | HANDLE_PALETTE;
        s_place += 2;
    }

    *handle = s_effects[level][own].handle;
    *palette = s_effects[level][own].palette;
    *pixels = *palette + PALETTE_SIZE;
    return 1;
}

int rac4_foreign_sprite(int number, uint32_t* pixels, uint32_t* palette, int* log2_side) {
    const int k = number - SPRITES_FIRST;

    if (k < 0 || k >= s_sprite_count) {
        return 0;
    }

    *palette = s_sprites[k].palette;
    *pixels = s_sprites[k].palette + PALETTE_SIZE;
    *log2_side = s_sprites[k].log2_side;
    return 1;
}

/* Copies sprite `number` of level `level` and returns the number a particle's record names it by, 0 (the
 * loaded level's first) when it cannot be had. */
static uint8_t import_sprite(int level, int number) {
    rac4_level_picture picture;

    if (s_sprite_count == SPRITES_MAX || !rac4_level_sprite(level, number, &picture)) {
        return 0;
    }

    const gaddr at = keep_picture(&picture);

    if (at == 0) {
        return 0;
    }

    s_sprites[s_sprite_count].palette = at;
    s_sprites[s_sprite_count].log2_side = log2_of(picture.width);
    return (uint8_t)(SPRITES_FIRST + s_sprite_count++);
}

void rac4_import_sprites(int level) {
    const int loaded = openrac_game_loaded_level();

    if (level <= 0 || level >= RAC4_FOREIGN_LEVELS || s_sprites_of[level] != 0) {
        return;
    }

    s_sprites_of[level] = 1;

    for (int type = 0; type < PARTICLE_KINDS; ++type) {
        const gaddr at = OPENRAC_DATA(PARTICLE_LISTS) + (gaddr)type * 4u;
        const uint8_t* list = NULL;

        /* The loaded level has it, or has it by now from another level, or this one does not. The game has the
         * lists' start, and not 0, for a type with none. */
        if (rac4_level_sprites(loaded, type, &list) != 0 || GREF(gaddr, at) >= GUEST_PORT_LOW) {
            continue;
        }

        const uint32_t count = rac4_level_sprites(level, type, &list);
        const gaddr copy = count != 0 ? rac4_foreign_room(count) : 0;

        if (copy == 0) {
            continue;
        }

        for (uint32_t k = 0; k < count; ++k) {
            GREF(uint8_t, copy + k) = import_sprite(level, list[k]);
        }

        GREF(gaddr, at) = copy;
    }
}
