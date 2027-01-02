/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: "Siege (UYA)" among the modes of a local match (docs/port/DMOD.md, Siege).
 *
 * It is a sixth mode in the list of the page with the rules. To the game it is a Conquest with rules of its
 * own, so that nodes, cranks and the HUD are there; that it is a siege is only known here. Its rows are some
 * of those the page has for every mode, and only the maps with a siege of their own can be chosen. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mounted_map.h"
#include "openrac/guest.h"
#include "openrac/mounts.h"
#include "siege.h"

/* The modes as the list has them, and the places of the mounted maps in the list of maps. */
#define MODES 5
#define CONQUEST 0
#define SIEGE MODES
#define DISC_MAPS 11
#define NAME "Siege (UYA)"
#define NAME_BYTES 16u

/* mp_game_options: its widgets, by where the page has each. */
enum {
    PAGE_MODE = 0xB8,
    PAGE_MAP = 0xBC,
    PAGE_TIME = 0xC0,
    PAGE_BLIPS = 0xC4,
    PAGE_VEHICLES = 0xC8,
    PAGE_PICKUPS = 0xCC,
    PAGE_BOOTS = 0xD0,
    PAGE_SPAWN = 0xD4,
    PAGE_AMMO = 0xD8,
    PAGE_NODES = 0xEC,
    PAGE_ROWS = 0x130
};

/* A widget's calls, by where its table has each. */
#define WIDGET_CALLS 0x58u
enum {
    CALL_SCROLL_SET = 0x88,
    CALL_SCROLL_GET = 0x90,
    CALL_CHOOSE = 0xA4,
    CALL_CHOSEN = 0xA8,
    CALL_VALUE = 0xD8,
    CALL_SHOW_ROWS = 0x12C
};

#define NODES_CRANKS 1 /* the choice of cranks among the kinds of nodes */

/* net_game_settings, and what of it a siege has another way than the page's Conquest. */
#define RULES 0x001737E8u
enum {
    RULE_HOME_NODES = 0x0A,
    RULE_UPGRADES = 0x0E,
    RULE_NODE_TURRETS = 0x0F,
    RULE_LOCKDOWN = 0x16,
    RULE_TIME_LIMIT = 0x18,
    RULE_POINTS = 0x1B,
    RULE_HOME_KIND = 0x23
};

int func_L00_00764C28(void);
int func_L00_00764C28__game(void);
gaddr func_L00_00764C30(void);
gaddr func_L00_00764C30__game(void);
gaddr func_L00_00764B80(int mode);
gaddr func_L00_00764B80__game(int mode);
void func_L00_00744530(gaddr page);
void func_L00_00744530__game(gaddr page);
void func_L00_00744A90(gaddr page);
void func_L00_00744A90__game(gaddr page);
void func_L00_00743DA0(gaddr page);
void func_L00_00743DA0__game(gaddr page);

static struct {
    int chosen;   /* the match that is set up is a siege */
    int shown;    /* the page shows the rows of a siege */
    int last_map; /* and the map it showed last */
} s_menu;

static int is_siege_map(int number) { return number != 0 && openrac_game_mounted_siege(number) != NULL; }

/* The map in place `place` of the page's list, 0 for one of the disc's. */
static int map_at(int place) { return place >= DISC_MAPS ? openrac_game_match_map(place - DISC_MAPS) : 0; }

/* The place of the first siege map from `place` on, going by `by`, 0 for none. */
static int siege_place(int place, int by) {
    const int count = DISC_MAPS + 32;

    for (int i = 0; i < count; ++i) {
        const int at = ((place + i * by) % count + count) % count;

        if (is_siege_map(map_at(at))) {
            return at;
        }
    }

    return 0;
}

int rac4_siege_on(void) {
    static int asked;

    /* For tests: a Conquest on one of its maps is a siege. */
    if (!asked) {
        asked = 1;
        s_menu.chosen |= getenv("OPENRAC_RAC4_SIEGE") != NULL;
    }

    return s_menu.chosen;
}

/* Calls one of a widget's own functions. */
static int call(gaddr widget, uint32_t which, int a, gaddr b) {
    float unused;

    return (int)openrac_guest_call_regs(
        GREF(gaddr, GREF(gaddr, widget + WIDGET_CALLS) + which),
        (const uint64_t[8]){widget, (uint64_t)(int64_t)a, b, 0, 0, 0, 0, 0},
        (const float[8]){0.0f}, &unused, 0
    );
}

static int chosen(gaddr page, uint32_t which) { return call(GREF(gaddr, page + which), CALL_CHOSEN, 0, 0); }

static void choose(gaddr page, uint32_t which, int place) { call(GREF(gaddr, page + which), CALL_CHOOSE, place, 0); }

/* The names of the modes with the siege's behind them, in the game's memory; 0 without a map for it. */
static gaddr names(void) {
    const gaddr list = siege_place(0, 1) != 0
                           ? openrac_guest_block("openrac", "siege-modes", (MODES + 1) * 4u + NAME_BYTES, 16)
                           : 0;
    const gaddr text = list + (MODES + 1) * 4u;

    if (list != 0) {
        memcpy(G(list), G(func_L00_00764C30__game()), MODES * 4u);
        snprintf(G(text), NAME_BYTES, "%s", NAME);
        GREF(gaddr, list + SIEGE * 4u) = text;
    }

    return list;
}

/* mp_game_type_count */
int func_L00_00764C28(void) { return func_L00_00764C28__game() + (names() != 0 ? 1 : 0); }

/* mp_game_type_names_get */
gaddr func_L00_00764C30(void) {
    const gaddr list = names();

    return list != 0 ? list : func_L00_00764C30__game();
}

/* mp_game_type_name: by the game's number of a mode, in the room of the match that is set up. */
gaddr func_L00_00764B80(int mode) {
    const gaddr list = mode == CONQUEST && rac4_siege_on() ? names() : 0;

    return list != 0 ? GREF(gaddr, list + SIEGE * 4u) : func_L00_00764B80__game(mode);
}

/* mp_game_options_set_rows: the page's rows for the mode chosen. */
void func_L00_00744530(gaddr page) {
    static const uint16_t of_siege[] = {
        PAGE_MODE, PAGE_MAP, PAGE_BLIPS, PAGE_VEHICLES, PAGE_PICKUPS,
        PAGE_BOOTS, PAGE_SPAWN, PAGE_AMMO, PAGE_TIME, PAGE_NODES,
    };
    enum { COUNT = sizeof of_siege / sizeof of_siege[0] };
    const gaddr rows = openrac_guest_block("openrac", "siege-rows", COUNT * 4u, 16);
    const gaddr list = GREF(gaddr, page + PAGE_ROWS);

    if (chosen(page, PAGE_MODE) != SIEGE || rows == 0) {
        s_menu.shown = 0;
        func_L00_00744530__game(page);
        return;
    }

    const int at = call(list, CALL_CHOSEN, 0, 0), scroll = call(list, CALL_SCROLL_GET, 0, 0);

    for (uint32_t k = 0; k < COUNT; ++k) {
        GREF(gaddr, rows + 4u * k) = GREF(gaddr, page + of_siege[k]);
    }

    call(list, CALL_SHOW_ROWS, COUNT, rows);
    call(list, CALL_CHOOSE, at, 0);
    call(list, CALL_SCROLL_SET, scroll, 0);

    if (!s_menu.shown) {
        s_menu.shown = 1;
        s_menu.last_map = chosen(page, PAGE_MAP);
        choose(page, PAGE_NODES, NODES_CRANKS);
        func_L00_00744A90(page);
    }
}

/* mp_game_options_update_map_preview: another map was chosen. One without a siege is passed over. */
void func_L00_00744A90(gaddr page) {
    if (chosen(page, PAGE_MODE) == SIEGE) {
        const int place = chosen(page, PAGE_MAP);
        const int back = place == s_menu.last_map - 1 || (s_menu.last_map == 0 && place > 1);
        const int to = siege_place(place, back ? -1 : 1);

        if (to != place) {
            choose(page, PAGE_MAP, to);
        }

        s_menu.last_map = to;
    }

    func_L00_00744A90__game(page);
}

/* mp_game_options_apply: the rules as the page has them become the match's. */
void func_L00_00743DA0(gaddr page) {
    const int siege = chosen(page, PAGE_MODE) == SIEGE;

    s_menu.chosen = siege;

    if (!siege) {
        func_L00_00743DA0__game(page);
        return;
    }

    choose(page, PAGE_MODE, CONQUEST);
    func_L00_00743DA0__game(page);
    choose(page, PAGE_MODE, SIEGE);

    GREF(int8_t, RULES + RULE_TIME_LIMIT) = (int8_t)call(GREF(gaddr, page + PAGE_TIME), CALL_VALUE, 0, 0);
    GREF(int8_t, RULES + RULE_POINTS) = 0;
    GREF(int8_t, RULES + RULE_UPGRADES) = 0;
    GREF(int8_t, RULES + RULE_NODE_TURRETS) = 0;
    GREF(int8_t, RULES + RULE_LOCKDOWN) = 0;
    GREF(int8_t, RULES + RULE_HOME_KIND) = 0;
    GREF(int8_t, RULES + RULE_HOME_NODES) = 0;
}
