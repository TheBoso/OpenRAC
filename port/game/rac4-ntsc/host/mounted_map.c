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
 * is the renderer's, from the map's extracted level (openrac_game_set_scenery_dir).
 *
 * For a match the host is one of the multiplayer maps, and its gameplay file gets the map's own mobys,
 * cuboids and paths: the nodes, weapons, vehicles and places to begin at. Each moby is a copy of the
 * host's first one of its class, with the place, the look and the words that the mount has for it. */
#include "mounted_map.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mod_calls.h"
#include "openrac/game_host.h"
#include "openrac/host_env.h"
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
    GAMEPLAY_MOBYS = 0x30,
    GAMEPLAY_VARS = 0x40,     /* for each moby with variables, where in the data they are and their size */
    GAMEPLAY_VARS_DATA = 0x44,
    GAMEPLAY_POINTERS = 0x48, /* which of the variables are places in themselves, by row and offset */
    GAMEPLAY_CUBOIDS = 0x4C,
    GAMEPLAY_PATHS = 0x5C
};

/* A placed moby. */
enum {
    MOBY_SIZE = 0x70,
    MOBY_UID = 0x08,
    MOBY_SCALE = 0x14,
    MOBY_PLACE = 0x28, /* the position and the rotation */
    MOBY_GROUP = 0x40,
    MOBY_VARS = 0x50, /* its row, below 0 for none */
    MOBY_COLOUR = 0x5C,
    MOBY_LIGHT = 0x68
};

#define TABLE_HEAD 16u /* a table's count, before its records */
#define LIGHT 64u
#define MOBY_CLASS 0x10u
/* The class the game itself makes and deletes again, so that the numbers of those after it stay. */
#define NO_MOBY 0x7D0

/* The multiplayer maps, and how much further the same ones for a split screen are. */
#define MATCH_FIRST 41
#define MATCH_LAST 54
#define MATCH_SPLIT 20
#define MATCH_ROOM 0x40000u /* for the tables a match's mobys are in until the game has read them */

#define HERO_SPAWN 0x2F70u /* where he comes back after his death, and how he is turned then */

/* Which of a level's files is unpacked next. A level that starts again reads the last two again. */
enum { NEXT_NONE, NEXT_SCENERY, NEXT_GAMEPLAY };

static struct {
    int asked; /* the map the next level is to be, 0 for none */
    int match; /* and the one that a match in its host is played on, until another is chosen */
    int on;    /* and the one the level loaded is */
    int next;  /* NEXT_* */
    int place; /* the hero is still to be put where it begins */
    uint32_t ground;
    gaddr room, room_end; /* what is left of MATCH_ROOM */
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

int rac4_map_match_now(int level) {
    const int whole = level >= MATCH_FIRST + MATCH_SPLIT ? level - MATCH_SPLIT : level;
    static int asked_for;
    openrac_mounted_map map;

    /* A map to begin with, for tests: as if it had been chosen. */
    if (!asked_for) {
        const char* const text = getenv("OPENRAC_RAC4_MATCH_MAP");

        asked_for = 1;

        if (text != NULL && s_map.match == 0) {
            rac4_map_match(atoi(text));
        }
    }

    return s_map.match != 0 && whole >= MATCH_FIRST && whole <= MATCH_LAST
                   && openrac_game_mounted_map(s_map.match, &map) && map.match_host == whole
               ? s_map.match
               : 0;
}

/* The map that the level being loaded is a match on, 0 for none. */
static int match_map(void) { return rac4_map_match_now(GREF(int32_t, CURRENT_LEVEL)); }

int rac4_map_match(int number) {
    openrac_mounted_map map;

    s_map.match = 0;

    if (number == 0 || !openrac_game_mounted_map(number, &map) || map.match_host == 0) {
        return 0;
    }

    s_map.match = number;
    return map.match_host;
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
    s_map.room = ground - MATCH_ROOM;
    s_map.room_end = ground;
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

/* Takes `size` bytes of the room for a match's tables; 0 when it is used up. */
static gaddr take(uint32_t size) {
    const gaddr at = s_map.room;

    size = (size + 15u) & ~15u;

    if (size > s_map.room_end - at) {
        return 0;
    }

    s_map.room = at + size;
    return at;
}

/* The first placed moby of class `oclass` in the table `mobys`, 0 for none. */
static gaddr first_of(gaddr mobys, int oclass) {
    gaddr moby = mobys + TABLE_HEAD;

    for (int32_t i = GREF(int32_t, mobys); i > 0; --i) {
        if (GREF(int32_t, moby + MOBY_CLASS) == oclass) {
            return moby;
        }

        moby += GREF(uint32_t, moby);
    }

    return 0;
}

/* Writes map moby `k` to `to`, as a copy of `from` with its variables in row `row`, and its words in them.
 * Returns 0 when there is no room. */
static int make_moby(const openrac_mounted_map* map, int k, gaddr from, gaddr to, gaddr file, gaddr rows, int row) {
    const openrac_map_moby* const says = &map->mobys[k];
    const gaddr data = file + GREF(uint32_t, file + GAMEPLAY_VARS_DATA);
    const int of = GREF(int32_t, from + MOBY_VARS);

    memcpy(G(to), G(from), MOBY_SIZE);
    GREF(uint32_t, to) = MOBY_SIZE;
    GREF(int32_t, to + MOBY_UID) = k;
    GREF(float, to + MOBY_SCALE) = says->scale;
    memcpy(G(to + MOBY_PLACE), says->position, sizeof says->position);
    memcpy(G(to + MOBY_PLACE + 12u), says->rotation, sizeof says->rotation);
    GREF(int32_t, to + MOBY_GROUP) = -1;
    memcpy(G(to + MOBY_COLOUR), says->colour, sizeof says->colour);
    GREF(int32_t, to + MOBY_LIGHT) = says->light;

    if (of < 0) {
        return 1;
    }

    const uint32_t size = GREF(uint32_t, rows + 8u * (uint32_t)of + 4u);
    const gaddr vars = take(size);

    if (vars == 0) {
        return 0;
    }

    memcpy(G(vars), G(data + GREF(uint32_t, rows + 8u * (uint32_t)of)), size);

    for (int i = 0; i < map->word_count; ++i) {
        if (map->words[i].moby == k && (uint32_t)map->words[i].offset + 4u <= size) {
            GREF(int32_t, vars + (uint32_t)map->words[i].offset) = map->words[i].value;
        }
    }

    GREF(int32_t, to + MOBY_VARS) = row;
    GREF(uint32_t, rows + 8u * (uint32_t)row) = vars - data;
    GREF(uint32_t, rows + 8u * (uint32_t)row + 4u) = size;
    return 1;
}

/* Gives the file the map's mobys, cuboids and paths in place of the host's. The host's rows of variables
 * stay before the new ones, for its cameras; those of its mobys are in no use then. */
static int change_match(gaddr file, const openrac_mounted_map* map) {
    const gaddr mobys = file + GREF(uint32_t, file + GAMEPLAY_MOBYS);
    const gaddr old_rows = file + GREF(uint32_t, file + GAMEPLAY_VARS);
    const gaddr old_pointers = file + GREF(uint32_t, file + GAMEPLAY_POINTERS);
    const uint32_t count = (uint32_t)map->moby_count;
    const uint32_t old_count = (file + GREF(uint32_t, file + GAMEPLAY_VARS_DATA) - old_rows) / 8u;
    const gaddr list = take(TABLE_HEAD + count * MOBY_SIZE), rows = take((old_count + count) * 8u);
    const gaddr cuboids = take(map->cuboids_size), paths = take(map->paths_size);

    if (list == 0 || rows == 0 || cuboids == 0 || paths == 0) {
        return 0;
    }

    memcpy(G(cuboids), map->cuboids, map->cuboids_size);
    memcpy(G(paths), map->paths, map->paths_size);
    memcpy(G(list), G(mobys), TABLE_HEAD);
    GREF(uint32_t, list) = count;
    memcpy(G(rows), G(old_rows), old_count * 8u);
    memset(G(rows + old_count * 8u), 0, count * 8u);

    for (uint32_t k = 0; k < count; ++k) {
        const gaddr to = list + TABLE_HEAD + k * MOBY_SIZE;
        const gaddr from = first_of(mobys, map->mobys[k].oclass);

        /* One the host has none of is left out, and the numbers of those after it stay. */
        if (from == 0) {
            memcpy(G(to), G(mobys + TABLE_HEAD), MOBY_SIZE);
            GREF(int32_t, to + MOBY_CLASS) = NO_MOBY;
            GREF(int32_t, to + MOBY_VARS) = -1;
            fprintf(stderr, "[warn] rac4: %s: no moby of class %d to copy\n", map->name, map->mobys[k].oclass);
        } else if (!make_moby(map, (int)k, from, to, file, rows, (int)(old_count + k))) {
            return 0;
        }
    }

    /* The places in the variables: the host's list, and the same for each copy. */
    const gaddr pointers = s_map.room;
    gaddr end = pointers;

    for (int copies = 0; copies < 2; ++copies) {
        for (gaddr at = old_pointers; GREF(int32_t, at) >= 0; at += 8u) {
            for (uint32_t k = 0; k < (copies != 0 ? count : 1u); ++k) {
                const gaddr from = copies != 0 ? first_of(mobys, map->mobys[k].oclass) : 0;

                if (copies != 0 && (from == 0 || GREF(int32_t, from + MOBY_VARS) != GREF(int32_t, at))) {
                    continue;
                }

                if (end + 16u > s_map.room_end) {
                    return 0;
                }

                GREF(int32_t, end) = copies != 0 ? (int32_t)(old_count + k) : GREF(int32_t, at);
                GREF(int32_t, end + 4u) = GREF(int32_t, at + 4u);
                end += 8u;
            }
        }
    }

    GREF(int32_t, end) = -1;
    GREF(int32_t, end + 4u) = -1;
    GREF(uint32_t, file + GAMEPLAY_MOBYS) = list - file;
    GREF(uint32_t, file + GAMEPLAY_VARS) = rows - file;
    GREF(uint32_t, file + GAMEPLAY_POINTERS) = pointers - file;
    GREF(uint32_t, file + GAMEPLAY_CUBOIDS) = cuboids - file;
    GREF(uint32_t, file + GAMEPLAY_PATHS) = paths - file;
    return 1;
}

static void change_gameplay(gaddr file, const openrac_mounted_map* map) {
    const gaddr mobys = file + GREF(uint32_t, file + GAMEPLAY_MOBYS);
    gaddr moby = mobys + TABLE_HEAD;

    memcpy(G(file + GREF(uint32_t, file + GAMEPLAY_SETTINGS)), map->settings, map->settings_size);
    empty(file, GAMEPLAY_SOUNDS);

    if (match_map() == map->number) {
        s_map.room = s_map.room_end - MATCH_ROOM;

        if (!change_match(file, map)) {
            fprintf(stderr, "[warn] rac4: %s: no room for what is placed on it\n", map->name);
        }

        return;
    }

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
    if (size == 0 || archive == 0
        || archive > openrac_guest_ram_size - 0x70u) {
        return;
    }

    if (source == base + GREF(uint32_t, archive + ARCHIVE_CORE)) {
        s_map.on = s_map.asked != 0 ? s_map.asked : match_map();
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
        s_map.place = match_map() == 0;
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
