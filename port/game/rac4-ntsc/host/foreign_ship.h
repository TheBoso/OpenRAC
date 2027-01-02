/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: the ships a mod makes that fight (foreign_ship.c). */
#ifndef OPENRAC_RAC4_FOREIGN_SHIP_H
#define OPENRAC_RAC4_FOREIGN_SHIP_H

#include <stdint.h>

#include "openrac/guest.h"

/* What one sees of a Dropship, and who flies it. */
#define RAC4_DROPSHIP 0x205C
#define RAC4_PILOT 0x2090

/* Whether one of class `oclass`, made with `flags`, is to fight: it is on a side. */
int rac4_ship_fights(int oclass, uint32_t flags);

/* `ship`, just made where it is asked for, is flown by `pilot`, just made too, from now on, and fights. Returns
 * 0 when there is no room. */
int rac4_ship_make(gaddr ship, gaddr pilot);

/* Returns the pilot of `moby`, 0 for none. */
gaddr rac4_ship_pilot(gaddr moby);

/* Before an update of `moby` in the loaded program, then right before and after it in the program that runs
 * it, as foreign_arena.h's. */
void rac4_ship_move(gaddr moby);
void rac4_ship_enter(gaddr moby);
void rac4_ship_leave(gaddr moby);

/* Returns the ship that `pilot` takes out of the store of class `oclass`, 0 when it is none of these. */
gaddr rac4_ship_board(gaddr pilot, int oclass);

/* Each frame, between the game's updates. */
void rac4_ship_tick(void);

/* A mod deletes `moby`: when it is a ship, its pilot goes with it. */
void rac4_ship_end(gaddr moby);

#endif
