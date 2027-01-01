/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: the vehicle list, when vehicles come and go (vehicle_list.c). */
#ifndef OPENRAC_RAC4_VEHICLE_LIST_H
#define OPENRAC_RAC4_VEHICLE_LIST_H

#include "openrac/guest.h"

/* `moby` is about to be deleted: a record it has in the vehicle list is free again. */
void rac4_forget_vehicle(gaddr moby);

#endif /* OPENRAC_RAC4_VEHICLE_LIST_H */
