/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The page of the pause menu's options that belongs to the player who paused: the camera, the
 * vibration and the helpdesk's text, which the game's own options pages held. */
#ifndef OPENRAC_RAC3_MP_PAUSE_OPTIONS_H
#define OPENRAC_RAC3_MP_PAUSE_OPTIONS_H

#include "mpui/front/contract.h"

/* The camera modes, as the game numbers them. */
enum {
    MP_CAMERA_THIRD_PERSON,
    MP_CAMERA_LOCK_STRAFE,
    MP_CAMERA_FIRST_PERSON,
    MP_CAMERA_MODES
};

/* What one local player has set. The movements and the speed are the mode's own. */
typedef struct {
    int mode;
    int up_down;    /* 1: inverted */
    int left_right; /* 1: inverted */
    int speed;      /* 0 to 100 */
    int vibration;
    int help_text; /* for every player of this console */
} MpPlayerOptions;

/* Reads what local player `local` has set. Returns 0 without a match (mp_fixes.c). */
int rac3_mp_player_options(int local, MpPlayerOptions* out);
/* Applies the options at once, and keeps the camera's in the player's profile. */
void rac3_mp_set_player_options(int local, const MpPlayerOptions* options);

/* Puts the page of player `local` before the settings already in `state`. */
void mp_pause_options_fill(int local, openrac_front_state* state);
/* Applies a change to that page. Returns 0 when the command is for another page. */
int mp_pause_options_command(int local, const openrac_front_command* command);

#endif
