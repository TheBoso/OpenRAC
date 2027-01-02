/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: the maps of a mounted game (mounted_map.c). */
#ifndef OPENRAC_RAC4_MOUNTED_MAP_H
#define OPENRAC_RAC4_MOUNTED_MAP_H

#include <stdint.h>

#include "openrac/guest.h"

/* Notes that the level asked for next is to be map `number`, which has to be loaded on the level
 * returned; 0 for no such map, with nothing noted. Level numbers below the maps' are themselves. */
int rac4_map_level(int number);
/* Drops what rac4_map_level noted, when the level could not be asked for. */
void rac4_map_drop(void);
/* Has the matches in map `number`'s host played on that map, until another is chosen; 0 for none. Returns
 * the host's level, or 0 for a map without matches. */
int rac4_map_match(int number);
/* The map that a match in `level`, or in its copy for a split screen, is on; 0 for the level itself. */
int rac4_map_match_now(int level);
/* The map the level loaded is, 0 for none. */
int rac4_map_now(void);
/* The bytes at the end of GUEST_PORT_WORLDS that its ground and its sky are in. */
uint32_t rac4_map_ground(void);
/* A file of `size` bytes was unpacked from `source` to `destination`: one of a level's becomes the
 * map's. */
void rac4_map_unpacked(gaddr source, gaddr destination, uint32_t size);
/* Draws the plan of map `number` over the one of no map, which the menus have just unpacked
 * (mounted_plan.c). */
void rac4_map_menu_plan(int number);
/* Each frame: puts the hero where the map begins. */
void rac4_map_tick(void);

#endif
