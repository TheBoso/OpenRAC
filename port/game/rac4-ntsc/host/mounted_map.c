/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: the maps of a mounted game (docs/port/DMOD.md, Maps).
 *
 * A map is played on one of Deadlocked's own levels, its host: that level's program, classes and
 * files are loaded as ever, and each file is changed as soon as it is unpacked, before the game reads
 * it (level_load_and_start). The core gets the map's ground and sky and loses the host's terrain
 * and what goes with it; the scenery's file loses its ties and shrubs and gets the map's light; and the
 * gameplay file gets the map's fog and death height, and loses nearly all of its mobys. What is seen
 * is the renderer's, from the map's extracted level (openrac_game_set_scenery_dir). */
#include "mounted_map.h"

#include <stdio.h>
#include <string.h>

#include "mod_calls.h"
#include "openrac/game_host.h"
#include "openrac/mounts.h"
#include "rac4_game.h"
#include "rac4_version.h"

#define CORE_DATA 0x0021DA24u    /* level_core_data: where the level's file was read to */
#define CORE_ARCHIVE 0x0021DA28u /* level_core_header_pointer: where in it each of its files is */
/* level_asset_pointers' place of the core's header, and later of the other files: only a level has it */
#define ASSETS_LOW OPENRAC_LDATA(0, 0x0023FF0Cu)
#define ARCHIVE_CORE 0x50u
#define ARCHIVE_SCENERY 0x58u

/* The core's header: where in the core each part is, 0 for none. */
enum {
    CORE_TERRAIN = 0x08,
    CORE_OCCLUSION = 0x0C,
    CORE_SKY = 0x10,
    CORE_GROUND = 0x14,
    CORE_LIGHT_VOLUMES = 0x78,
    CORE_SHADOWS = 0xA4,
    CORE_SHADOWS_TWO = 0xA8
};

/* The scenery's file: where in it each of its tables is. */
enum {
    SCENERY_LIGHTS = 0x00,
    SCENERY_TIES = 0x08,
    SCENERY_TIE_GROUPS = 0x0C,
    SCENERY_SHRUBS = 0x14,
    SCENERY_SHRUB_GROUPS = 0x18,
    SCENERY_TIE_COLOURS = 0x1C,
    SCENERY_OCCLUSION = 0x20
};

/* The gameplay file. */
enum {
    GAMEPLAY_SETTINGS = 0x00,
    GAMEPLAY_SOUNDS = 0x08,
    GAMEPLAY_MOBYS = 0x30
};

#define TABLE_HEAD 16u /* a table's count, before its records */
#define LIGHT 64u
#define MOBY_CLASS 0x10u
/* The class the game itself makes and deletes again, so that the numbers of those after it stay. */
#define NO_MOBY 0x7D0

#define HERO_SPAWN 0x2F70u /* where he comes back after his death, and how he is turned then */

/* Which of a level's files is unpacked next. A level that starts again reads the last two again. */
enum { NEXT_NONE, NEXT_SCENERY, NEXT_GAMEPLAY };

static struct {
    int asked; /* the map the next level is to be, 0 for none */
    int on;    /* and the one the level loaded is */
    int next;  /* NEXT_* */
    int place; /* the hero is still to be put where it begins */
    uint32_t ground;
} s_map;

int rac4_map_now(void) { return s_map.on; }

uint32_t rac4_map_ground(void) { return s_map.on != 0 ? s_map.ground : 0; }

void rac4_map_drop(void) { s_map.asked = 0; }

int rac4_map_level(int number) {
    openrac_mounted_map map;

    s_map.asked = 0;

    if (number < OPENRAC_MOUNT_LEVEL * OPENRAC_MAP_NUMBERS) {
        return number;
    }

    if (!openrac_game_mounted_map(number, &map) || map.ground_size + map.sky_size > GUEST_PORT_WORLDS_SIZE / 2u) {
        return 0;
    }

    s_map.asked = number;
    return map.host;
}

/* Empties the table whose place in `file` is at `word`. */
static void empty(gaddr file, uint32_t word) {
    const uint32_t at = GREF(uint32_t, file + word);

    if (at != 0) {
        GREF(int32_t, file + at) = 0;
    }
}

/* The core: its ground and its sky are the map's, at the end of the port's own memory for a level. */
static void change_core(gaddr core, const openrac_mounted_map* map) {
    const gaddr header = GREF(gaddr, ASSETS_LOW);
    const gaddr ground = (GUEST_PORT_WORLDS + GUEST_PORT_WORLDS_SIZE - map->ground_size - map->sky_size) & ~0xFFFu;
    const gaddr sky = ground + map->ground_size;

    memcpy(G(ground), map->ground, map->ground_size);
    memcpy(G(sky), map->sky, map->sky_size);
    s_map.ground = GUEST_PORT_WORLDS + GUEST_PORT_WORLDS_SIZE - ground;
    GREF(uint32_t, header + CORE_GROUND) = ground - core;
    GREF(int32_t, core + GREF(uint32_t, header + CORE_TERRAIN) + 4u) = 0;
    GREF(uint32_t, header + CORE_OCCLUSION) = 0;
    GREF(uint32_t, header + CORE_SKY) = map->sky_size != 0 ? sky - core : 0;
    GREF(uint32_t, header + CORE_LIGHT_VOLUMES) = 0;
    GREF(uint32_t, header + CORE_SHADOWS) = 0;
    GREF(uint32_t, header + CORE_SHADOWS_TWO) = 0;
}

static void change_scenery(gaddr file, const openrac_mounted_map* map) {
    const gaddr lights = file + GREF(uint32_t, file + SCENERY_LIGHTS);
    const uint32_t size = GREF(uint32_t, lights) * LIGHT;

    memcpy(G(lights + TABLE_HEAD), map->lights, size < map->lights_size ? size : map->lights_size);
    empty(file, SCENERY_TIES);
    empty(file, SCENERY_SHRUBS);

    /* These two have a count and a size. */
    for (int i = 0; i < 2; ++i) {
        const uint32_t at = GREF(uint32_t, file + (i == 0 ? SCENERY_TIE_GROUPS : SCENERY_SHRUB_GROUPS));

        if (at != 0) {
            GREF(int32_t, file + at) = 0;
            GREF(int32_t, file + at + 4u) = 0;
        }
    }

    GREF(uint32_t, file + SCENERY_TIE_COLOURS) = 0;
    GREF(uint32_t, file + SCENERY_OCCLUSION) = 0;
}

static int kept(int oclass, const openrac_mounted_map* map) {
    for (int i = 0; i < map->keep_count; ++i) {
        if (map->keeps[i] == oclass) {
            return 1;
        }
    }

    return 0;
}

static void change_gameplay(gaddr file, const openrac_mounted_map* map) {
    const gaddr mobys = file + GREF(uint32_t, file + GAMEPLAY_MOBYS);
    gaddr moby = mobys + TABLE_HEAD;

    memcpy(G(file + GREF(uint32_t, file + GAMEPLAY_SETTINGS)), map->settings, map->settings_size);
    empty(file, GAMEPLAY_SOUNDS);

    for (int32_t i = GREF(int32_t, mobys); i > 0; --i) {
        if (!kept(GREF(int32_t, moby + MOBY_CLASS), map)) {
            GREF(int32_t, moby + MOBY_CLASS) = NO_MOBY;
        }

        moby += GREF(uint32_t, moby);
    }
}

void rac4_map_unpacked(gaddr source, gaddr destination, uint32_t size) {
    const gaddr base = RAC4_HERE(gaddr, CORE_DATA), archive = RAC4_HERE(gaddr, CORE_ARCHIVE);
    openrac_mounted_map map;

    /* Most of what is unpacked is no level's, and most levels are no maps. */
    if ((s_map.asked == 0 && s_map.on == 0) || size == 0 || archive == 0
        || archive > openrac_guest_ram_size - 0x70u) {
        return;
    }

    if (source == base + GREF(uint32_t, archive + ARCHIVE_CORE)) {
        s_map.on = s_map.asked;
        s_map.asked = 0;
        s_map.next = NEXT_NONE;
        s_map.place = 0;

        if (s_map.on != 0 && !openrac_game_mounted_map(s_map.on, &map)) {
            s_map.on = 0;
        }

        openrac_game_set_scenery_dir(s_map.on != 0 ? map.scenery : NULL);

        if (s_map.on != 0) {
            change_core(destination, &map);
            s_map.next = NEXT_SCENERY;
            fprintf(stderr, "[info] rac4: the level is %s (%d)\n", map.name, map.number);
        }

        return;
    }

    if (s_map.on == 0 || !openrac_game_mounted_map(s_map.on, &map)) {
        return;
    }

    const gaddr low = GREF(gaddr, ASSETS_LOW);

    if ((s_map.next == NEXT_SCENERY && destination == low)
        || (s_map.next == NEXT_NONE && source == low)) {
        change_scenery(destination, &map);
        s_map.next = NEXT_GAMEPLAY;
    } else if (s_map.next == NEXT_GAMEPLAY && (destination == low || source == low)) {
        change_gameplay(destination, &map);
        s_map.next = NEXT_NONE;
        s_map.place = 1;
    }
}

void rac4_map_tick(void) {
    openrac_mounted_map map;
    const gaddr hero = rac4_hero();

    if (s_map.on == 0 || !s_map.place || !rac4_in_level() || hero == 0
        || GREF(int32_t, GAME_MODE) != MODE_PLAY || !openrac_game_mounted_map(s_map.on, &map)
        || !rac4_mod_hero_place(map.start, map.start[3], 0)) {
        return;
    }

    s_map.place = 0;

    for (uint32_t i = 0; i < 3u; ++i) {
        GREF(float, hero + HERO_SPAWN + 4u * i) = map.start[i];
        GREF(float, hero + HERO_SPAWN + 0x10u + 4u * i) = i == 2u ? map.start[3] : 0.0f;
    }
}
