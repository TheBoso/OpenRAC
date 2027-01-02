/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: which of its animations each creature of a mod's picks as it moves.
 *
 * The game sorts a class's animations once, as the first moby of it starts (moby_motion_set_anim_sets), into
 * a table of the level's program: which there are for walking, for a turn, for an attack. Two programs have
 * that table in two places, and only its first words go from one to the other. A table that reads as sorted
 * in the loaded level, whose own robots did it, is then not sorted in the other one and stays empty: nothing
 * suits and the creature glides about in the animation it began with (a Ghost Striker on a planet with DZ
 * Strikers). So each class a mod brings has its tables in the port's memory, where every program reads them. */
#include <string.h>

#include "foreign_class.h"
#include "rac4_game.h"

/* moby_motion_set_anim_sets, and by it the levels' copies (libraries.tsv, wrap). */
void func_004844E0(gaddr moby, gaddr own, gaddr held);
void func_004844E0__game(gaddr moby, gaddr own, gaddr held);

gaddr func_004765F0(gaddr moby); /* moby_get_motion_vars */

enum { MOBY_CLASS_DATA = 0x24 };
#define MOTION_HELD 0x5Cu /* in the motion record: its upper half */

#define TABLE_SIZE 0x2C0u
#define TABLES_MOST 96

/* A class's table, by its data and its number: another class's data may come to the same place. */
static struct {
    gaddr data, table;
    int oclass;
} s_tables[TABLES_MOST];

static int s_table_count;

/* Returns the table of `moby`'s class, 0 when there is no room for it. */
static gaddr table_of(gaddr moby) {
    static uint32_t s_loads;
    const gaddr data = GREF(gaddr, moby + MOBY_CLASS_DATA);
    const int oclass = GREF(int16_t, moby + MOBY_OCLASS);

    /* Another program has its classes elsewhere. The memory stays. */
    if (s_loads != rac4_program_loads()) {
        s_loads = rac4_program_loads();
        s_table_count = 0;
    }

    if (data == 0) {
        return 0;
    }

    for (int k = 0; k < s_table_count; ++k) {
        if (s_tables[k].data == data && s_tables[k].oclass == oclass) {
            return s_tables[k].table;
        }
    }

    if (s_table_count == TABLES_MOST) {
        return 0;
    }

    if (s_tables[s_table_count].table == 0) {
        s_tables[s_table_count].table = openrac_guest_static(TABLE_SIZE);
    }

    const gaddr table = s_tables[s_table_count].table;

    /* Empty: the game sorts it. */
    if (table != 0) {
        memset(G(table), 0, TABLE_SIZE);
        s_tables[s_table_count].data = data;
        s_tables[s_table_count++].oclass = oclass;
    }

    return table;
}

void func_004844E0(gaddr moby, gaddr own, gaddr held) {
    const gaddr motion = rac4_updating() != 0 ? func_004765F0(moby) : 0;
    const gaddr half = motion != 0 ? GREF(gaddr, motion + MOTION_HELD) : 0;

    /* One that has none goes by another rule. */
    if (motion != 0 && own != 0) {
        const gaddr table = table_of(moby);

        own = table != 0 ? table : own;
    }

    if (half != 0 && held != 0) {
        const gaddr table = table_of(half);

        held = table != 0 ? table : held;
    }

    func_004844E0__game(moby, own, held);
}
