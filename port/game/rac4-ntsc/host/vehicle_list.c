/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: the vehicle list, when vehicles come and go. The game makes a record for each vehicle as
 * its level begins, and never gives one back: there is room for 20, and a record goes on updating the
 * slot its moby had, which another moby may have by then. */
#include "vehicle_list.h"

#include "rac4_game.h"
#include "rac4_version.h"

#define VEHICLES 0x00345CC0u
#define VEHICLE_COUNT 0x00220DA0u
#define VEHICLE_BYTES 0x340u
#define VEHICLES_MOST 20 /* vehicle_list_reset clears as many */

gaddr func_L01_006ACC90__game(gaddr kind, gaddr moby); /* vehicle_state_create */

static gaddr record_at(int number) {
    return OPENRAC_DATA(VEHICLES) + (gaddr)number * VEHICLE_BYTES;
}

void rac4_forget_vehicle(gaddr moby) {
    const int count = GREF(int32_t, OPENRAC_DATA(VEHICLE_COUNT));

    for (int i = 0; i < count && i < VEHICLES_MOST; ++i) {
        const gaddr record = record_at(i);

        /* The game passes over a record with no moby. */
        if (GREF(gaddr, record + VEHICLE_MOBY) == moby) {
            GREF(gaddr, record + VEHICLE_MOBY) = 0;
        }
    }
}

/* vehicle_state_create takes the record behind the last: one given back is used first. */
gaddr func_L01_006ACC90(gaddr kind, gaddr moby) {
    const gaddr count_at = OPENRAC_DATA(VEHICLE_COUNT);
    const int count = GREF(int32_t, count_at);

    for (int i = 0; i < count && i < VEHICLES_MOST; ++i) {
        if (GREF(gaddr, record_at(i) + VEHICLE_MOBY) == 0) {
            GREF(int32_t, count_at) = i;
            const gaddr record = func_L01_006ACC90__game(kind, moby);

            GREF(int32_t, count_at) = count;
            return record;
        }
    }

    return func_L01_006ACC90__game(kind, moby);
}
