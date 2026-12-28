/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */
/* What the other host files ask of the classes brought in from another level (foreign_class.c). */
#ifndef OPENRAC_RAC3_FOREIGN_CLASS_H
#define OPENRAC_RAC3_FOREIGN_CLASS_H

#include "openrac/guest.h"

/* Runs `work` for `moby` in the program of the level its class is from, swapped in for the call. Returns
 * 0, and runs nothing, for a moby of the loaded level's own or one whose program cannot be swapped in. */
int rac3_foreign_visit(gaddr moby, void (*work)(gaddr moby));

/* Returns the moby from another level whose update runs, 0 while none does. */
gaddr rac3_foreign_updating(void);

/* The arm of the camera of the vehicle from another level that the hero rides (ride_camera.c), from the
 * vehicle to the camera, three floats; 0 while there is none. */
gaddr rac3_ride_camera_arm(void);

/* A frame of the HUD of the turret from another level that the hero is on (ride_hud.c), in the level
 * loaded's program. */
void rac3_ride_hud_frame(void);

#endif /* OPENRAC_RAC3_FOREIGN_CLASS_H */
