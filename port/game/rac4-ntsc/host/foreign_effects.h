/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: the pictures of the effects of mobys of any level's (foreign_effects.c). */
#ifndef OPENRAC_RAC4_FOREIGN_EFFECTS_H
#define OPENRAC_RAC4_FOREIGN_EFFECTS_H

#include <stdint.h>

#include "openrac/guest.h"

/* Gives the particle types the loaded level has no sprites for those of level `level`. */
void rac4_import_sprites(int level);

/* Forgets what was imported into the program before the one loaded. */
void rac4_forget_effects(void);

/* Effect texture `number` of the level whose program runs: its handle, and where its pixels and its palette
 * are. Returns 0 when the loaded level's program runs, or for one that every level has. */
int rac4_foreign_effect(int number, uint64_t* handle, gaddr* pixels, gaddr* palette);

/* The sprite `number` of a particle's record. Returns 0 when it is of the loaded level's own table. */
int rac4_foreign_sprite(int number, uint32_t* pixels, uint32_t* palette, int* log2_side);

#endif
