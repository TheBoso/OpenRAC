/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: the maps of the mounted games in the disc's multiplayer menus (docs/port/DMOD.md,
 * Maps), behind the disc's own eleven.
 *
 * The menus know a map by its place in the list, and a match by its level. The level of a mounted map
 * is that of its host, so the place asked about last says which of the two a match is on
 * (rac4_map_match). */
#include <stdio.h>
#include <string.h>

#include "mounted_map.h"
#include "openrac/guest.h"
#include "openrac/mounts.h"

#define MAPS 11       /* the disc's own */
#define MOUNTED 32    /* the most behind them */
#define NAME_BYTES 64
#define VEHICLES 0x10 /* bytes a map's row has: for each of the four vehicles, whether the map has it */

int func_L00_00764248__game(void);
gaddr func_L00_007642F8__game(void);
int func_L00_00764420__game(int place);
int func_L00_007644A8__game(int level);
gaddr func_L00_00764330__game(int level);
gaddr func_L00_00764E48__game(int place);
void func_L00_0072EDC0__game(gaddr menu, int level);
void func_L00_00744BC8__game(gaddr menu, int level);
void func_L00_007483A8__game(gaddr menu, int level);
gaddr func_0054D5E0__game(int level);

/* How many mounted maps there are to play a match on. */
static int mounted(void) {
    int count = 0;

    while (count < MOUNTED && openrac_game_match_map(count) != 0) {
        ++count;
    }

    return count;
}

/* The list of the names, in the game's memory: the disc's own, then the mounted maps'. 0 for no room. */
static gaddr names(void) {
    const gaddr list = openrac_guest_block("openrac", "mounted-maps", (MAPS + MOUNTED) * 4u + MOUNTED * NAME_BYTES, 16);
    const gaddr own = func_L00_007642F8__game();
    const gaddr texts = list + (MAPS + MOUNTED) * 4u;
    openrac_mounted_map map;

    if (list == 0) {
        return 0;
    }

    memcpy(G(list), G(own), MAPS * 4u);

    for (int i = mounted() - 1; i >= 0; --i) {
        const gaddr text = texts + (uint32_t)i * NAME_BYTES;

        if (openrac_game_mounted_map(openrac_game_match_map(i), &map)) {
            snprintf(G(text), NAME_BYTES, "%s", map.name);
        }

        GREF(gaddr, list + (MAPS + (uint32_t)i) * 4u) = text;
    }

    return list;
}

/* The place in the list of the mounted map that a match in `level` is on, 0 for none. */
static int place_of(int level) {
    const int number = rac4_map_match_now(level);

    for (int i = 0; number != 0 && i < MOUNTED; ++i) {
        if (openrac_game_match_map(i) == number) {
            return MAPS + i;
        }
    }

    return 0;
}

/* mp_map_count */
int func_L00_00764248(void) { return func_L00_00764248__game() + (names() != 0 ? mounted() : 0); }

/* mp_map_names_get */
gaddr func_L00_007642F8(void) {
    const gaddr list = names();

    return list != 0 ? list : func_L00_007642F8__game();
}

/* mp_map_level_by_index */
int func_L00_00764420(int place) {
    if (place < MAPS) {
        rac4_map_match(0);
        return func_L00_00764420__game(place);
    }

    const int level = rac4_map_match(openrac_game_match_map(place - MAPS));

    return level != 0 ? level : -1;
}

/* mp_map_index_by_level */
int func_L00_007644A8(int level) {
    const int place = place_of(level);

    return place != 0 ? place : func_L00_007644A8__game(level);
}

/* mp_map_name_for_level */
gaddr func_L00_00764330(int level) {
    const int place = place_of(level);

    return place != 0 ? GREF(gaddr, names() + (uint32_t)place * 4u) : func_L00_00764330__game(level);
}

/* mp_map_info_get: every vehicle stands for one of the other game's, as the host has it. */
gaddr func_L00_00764E48(int place) {
    openrac_mounted_map map;

    if (place >= MAPS && openrac_game_mounted_map(openrac_game_match_map(place - MAPS), &map)) {
        place = func_L00_007644A8__game(map.match_host);
    }

    return func_L00_00764E48__game(place);
}

/* Has `show` show the pictures of no map for a mounted one in `level`, and its plan over the second. */
static void show_pictures(void (*show)(gaddr, int), gaddr menu, int level) {
    const int place = place_of(level);

    show(menu, place != 0 ? -1 : level);

    if (place != 0) {
        rac4_map_menu_plan(openrac_game_match_map(place - MAPS));
    }
}

/* create_game_menu_set_map_images */
void func_L00_0072EDC0(gaddr menu, int level) { show_pictures(func_L00_0072EDC0__game, menu, level); }

/* mp_menu_set_map_images: the same in the staging room. */
void func_L00_00744BC8(gaddr menu, int level) { show_pictures(func_L00_00744BC8__game, menu, level); }

/* mp_join_set_map_images: the list of rooms shows no plan. */
void func_L00_007483A8(gaddr menu, int level) { func_L00_007483A8__game(menu, place_of(level) != 0 ? -1 : level); }

/* loading_screen_map_name_get */
gaddr func_0054D5E0(int level) {
    const int place = place_of(level);

    return place != 0 ? GREF(gaddr, names() + (uint32_t)place * 4u) : func_0054D5E0__game(level);
}
