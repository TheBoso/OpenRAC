/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: the gunner of a Landstalker, or of a turret that is its head, which a mod makes
 * (foreign_walker.c). */
#ifndef OPENRAC_RAC4_FOREIGN_WALKER_H
#define OPENRAC_RAC4_FOREIGN_WALKER_H

#include <stdint.h>

#include "openrac/guest.h"

/* The Landstalker's gun, which has its legs, and who sits in it. */
#define RAC4_WALKER 0x2722
#define RAC4_GUNNER 0x20EC

/* Whether one of class `oclass`, made with `flags`, is to fight: it is on a side. */
int rac4_walker_fights(int oclass, uint32_t flags);

/* `gun`, just made, goes and fights from now on by `gunner`, just made too. Returns 0 when there is no room. */
int rac4_walker_make(gaddr gun, gaddr gunner);

/* Before and after each update of `moby`, in the program that runs it. */
void rac4_walker_before(gaddr moby);
void rac4_walker_after(gaddr moby);

/* Each frame, between the game's updates. */
void rac4_walker_tick(void);

/* Whether `attacker` is a foot of a Landstalker that `moby` has nothing to fear from: both are on one side. */
int rac4_walker_spares(gaddr moby, gaddr attacker);

/* A mod deletes `moby`: when it is a gun, its gunner, its legs and its base go with it. */
void rac4_walker_end(gaddr moby);

#endif
