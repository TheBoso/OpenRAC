/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: an arena for a boss a mod makes outside its own (foreign_arena.c). */
#ifndef OPENRAC_RAC4_FOREIGN_ARENA_H
#define OPENRAC_RAC4_FOREIGN_ARENA_H

#include "openrac/guest.h"

/* From here on a moby's settings have room for its arena. */
#define RAC4_ARENA_AT 0x1A00u
#define RAC4_ARENA_SIZE 0x600u

/* Gives `moby` of class `oclass` an arena where it stands, when its class fights in one. */
void rac4_make_arena(gaddr moby, int oclass);

/* Takes the arena of `moby`, when it has one, after the hero who left it; in the loaded program. */
void rac4_move_arena(gaddr moby);

/* Before and after an update of `moby`, in the program of level `level` that runs it. */
void rac4_enter_arena(gaddr moby, int level);
void rac4_leave_arena(void);

/* Takes down the boss's health of `moby`, which a mod deletes, when it is one and the last. */
void rac4_end_arena(gaddr moby);

#endif
