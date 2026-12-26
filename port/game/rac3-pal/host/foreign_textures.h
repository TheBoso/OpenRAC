/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The effect textures and particle sprites of the levels whose mobys are imported
 * (foreign_class.c), which the loaded level does not have. */
#pragma once

#include <stdint.h>

#include "openrac/game_host.h"
#include "openrac/guest.h"

/* The image of effect texture `n` of the level whose code runs now; 0 when the loaded level's code
 * runs, or `n` is one every level has. */
int rac3_foreign_effect_image(int n, openrac_game_ui_image* out);

/* The sprite of texture number `n` of a particle's record: its pixels, its palette and the log2 of
 * its side. 0 when it is one of the loaded level's own table. */
int rac3_foreign_particle_texture(int n, uint32_t* pixels, uint32_t* palette, int* log2_side);
