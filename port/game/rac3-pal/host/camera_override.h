/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */

/* Up Your Arsenal: a mod's camera (camera_override.c), for the play table (play.c). */
#ifndef OPENRAC_RAC3_CAMERA_OVERRIDE_H
#define OPENRAC_RAC3_CAMERA_OVERRIDE_H

/* openrac_game_play.camera_set and camera_view (openrac/game_host.h): an eye, and the rows forward,
 * left and up of three floats each. */
int rac3_camera_set(const float eye[3], const float rows[9]);
int rac3_camera_view(float eye[3], float rows[9]);

#endif
