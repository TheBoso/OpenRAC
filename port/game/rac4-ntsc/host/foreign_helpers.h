/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: the mobys a boss keeps in reserve for his fight, made by themselves (foreign_helpers.c). */
#ifndef OPENRAC_RAC4_FOREIGN_HELPERS_H
#define OPENRAC_RAC4_FOREIGN_HELPERS_H

#include "openrac/guest.h"

/* After its first update, in the program that runs `moby`: sends it out, when it is one of them. */
void rac4_helper_setup(gaddr moby);

/* Before and after each update of `moby`, in that program. */
void rac4_helper_before(gaddr moby);
void rac4_helper_after(gaddr moby);

/* Each frame, between the game's updates: makes the Blade Balls that Strikers threw. */
void rac4_helper_tick(void);

/* Whether `moby` is one that goes with the one that made it: a drone of a ring, a helper of Vox. */
int rac4_helper_member(gaddr moby);

/* foreign_class.c: makes one of class `oclass` beside `leader`, on its side, as the level places it. Returns
 * it, 0 when it cannot be had. */
gaddr rac4_make_member(int oclass, gaddr leader);

/* foreign_side.c: the nearest that `moby` is to fight within `reach`, 0 for none. */
gaddr rac4_nearest_foe(gaddr moby, float reach);

#endif
