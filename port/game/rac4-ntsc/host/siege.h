/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: "Siege (UYA)", the siege of Up Your Arsenal on its own maps (docs/port/DMOD.md, Siege). */
#ifndef OPENRAC_RAC4_SIEGE_H
#define OPENRAC_RAC4_SIEGE_H

#include <stdint.h>

#include "openrac/guest.h"

/* Whose a unit of the mode is; a thing nobody fights is of no team. */
enum { SIEGE_BLUE, SIEGE_RED, SIEGE_NEUTRAL, SIEGE_TEAMS, SIEGE_THING = SIEGE_TEAMS };

/* siege_menu.c: whether the next match, or the one that runs, is a siege. It is a Conquest to the game. */
int rac4_siege_on(void);

/* siege.c, each frame: sets the mode's objects up on the map, and sees to its rules. */
void rac4_siege_tick(void);

/* The team of `hero` in the siege that is played, SIEGE_NEUTRAL outside of one. */
int rac4_siege_team(gaddr hero);

/* Whether `moby`, a unit, takes no hit now of `attacker`. */
int rac4_siege_sheltered(gaddr moby, gaddr attacker);

#endif
