/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */
/* How a moby made for a mod appears (OPENRAC_SPAWN_FROM_ARRIVE): the game's own effect, blue glows over
 * its shape as it fades in (bone_effect_spawn). The game sends out its own enemies with it. */
#include <stdint.h>

#include "foreign_class.h"
#include "openrac/guest.h"
#include "rac4_game.h"
#include "rac4_version.h"

int32_t rac4_slot_of(gaddr moby);

/* moby_collect_volumes (libraries.tsv, wrap). */
int func_0046C590(gaddr moby, gaddr out);
int func_0046C590__game(gaddr moby, gaddr out);
/* bone_effect_emit_pieces, and by it the levels' copies (libraries.tsv, wrap). */
void func_L01_00430548(gaddr effect, gaddr vars, gaddr velocity, int count, int glow, int colour);
void func_L01_00430548__game(
    gaddr effect, gaddr vars, gaddr velocity, int count, int glow, int colour
);

/* A moby (0x100 bytes; moby_init). */
enum {
    MOBY_SIZE = 0x100,
    MOBY_BALL = 0x00, /* the ball it is in: its middle and its radius, in BALL_UNIT to one */
    MOBY_POS = 0x10,
    MOBY_STATE = 0x20,
    MOBY_OPACITY = 0x23,
    MOBY_MODE = 0x34,
    MOBY_UPDATE = 0xA8,
    MOBY_SETTINGS = 0xAC,
    MOBY_PARENT = 0xB8,
    MOBY_ROT = 0xF0
};

#define STATE_DEAD 0x80u /* and over: a dead or free moby */
#define MODE_HEADER 0x20u /* in its mode: its settings have a header of records */
#define HEADER_LINKED 0x38u
#define MOBYS 0x002213F4u
#define MOBYS_END 0x00221410u
/* The effect's states before its glows die down, and in its settings how far it is in one, 0 to 1. */
enum { EFFECT_WAITS = 1, EFFECT_FADES = 2, EFFECT_PROGRESS = 0x08 };
#define BALL_UNIT 1024.0f
/* How much of the ball the glows fill where there is no better shape: few are as round. */
#define BALL_FILLED 0.6f

/* Those that appear now, the class each is of and for how many frames. A Landstalker makes its body a
 * frame late. */
#define APPEARING_MOST 64
#define PARTS_BY 5
static struct {
    gaddr moby;
    int16_t oclass;
    int16_t frames;
} s_appearing[APPEARING_MOST];

/* Returns the effect at `moby`, 0 for none. */
static gaddr effect_of(gaddr moby) {
    const gaddr end = GREF(gaddr, OPENRAC_DATA(MOBYS_END));

    for (gaddr m = GREF(gaddr, OPENRAC_DATA(MOBYS)); m != 0 && m < end; m += MOBY_SIZE) {
        if (GREF(int16_t, m + MOBY_OCLASS) == RAC4_ARRIVAL
            && GREF(uint8_t, m + MOBY_STATE) < STATE_DEAD && GREF(gaddr, m + MOBY_PARENT) == moby) {
            return m;
        }
    }

    return 0;
}

/* Returns where `moby` is in that list, -1 when it does not appear now. */
static int appears(gaddr moby) {
    for (int k = 0; moby != 0 && k < APPEARING_MOST; ++k) {
        if (s_appearing[k].moby == moby
            && GREF(int16_t, moby + MOBY_OCLASS) == s_appearing[k].oclass) {
            return k;
        }
    }

    return -1;
}

/* `moby` is no more solid than the effect has it by now: some set how solid they are in each update (a
 * ghost), and would be there before the first glow. */
static void hold_back(gaddr moby) {
    const gaddr effect = effect_of(moby);
    const gaddr vars = effect != 0 ? GREF(gaddr, effect + MOBY_SETTINGS) : 0;
    const int state = effect != 0 ? GREF(uint8_t, effect + MOBY_STATE) : 0;

    if (vars == 0 || (state != EFFECT_WAITS && state != EFFECT_FADES)) {
        return;
    }

    const float part = state == EFFECT_WAITS ? 0.0f : GREF(float, vars + EFFECT_PROGRESS);
    const uint8_t most = (uint8_t)(part * (float)RAC4_SOLID);

    if (GREF(uint8_t, moby + MOBY_OPACITY) > most) {
        GREF(uint8_t, moby + MOBY_OPACITY) = most;
    }
}

/* In a part's `solid`: the effect sees to it or `moby` itself does (a DZ Striker makes its upper half as
 * solid as it is), and it is there but was not seen yet. */
#define FADE_LEFT 1u
#define FADE_UNSEEN 0xFFu
/* More than the effect adds to an opacity in a frame. */
#define FADE_STEP 8u

/* Whether `part` is one of the two fastened to `moby` that the effect fades too
 * (moby_get_linked_moby_vars). */
static int effect_has(gaddr moby, gaddr part) {
    const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS);
    const gaddr linked = settings != 0 && (GREF(uint16_t, moby + MOBY_MODE) & MODE_HEADER) != 0
                             ? GREF(gaddr, settings + HEADER_LINKED)
                             : 0;
    int found = 0;

    for (unsigned i = 0; linked != 0 && i < 4 && found < 2; ++i) {
        const gaddr each = GREF(gaddr, linked + i * 4u);

        if (each == part) {
            return 1;
        }

        found += each != 0;
    }

    return 0;
}

/* The effect sees to `moby` and two that are fastened to it. What else it came with (a boss's platform, a
 * turret's foot) is as solid as it is, and when that is `over` as it was. */
static void fade_parts(gaddr moby, int over) {
    const int k = appears(moby), early = k >= 0 && s_appearing[k].frames < PARTS_BY;
    const gaddr end = GREF(gaddr, OPENRAC_DATA(MOBYS_END));
    const uint32_t part = GREF(uint8_t, moby + MOBY_OPACITY);

    for (gaddr m = GREF(gaddr, OPENRAC_DATA(MOBYS)); m != 0 && m < end; m += MOBY_SIZE) {
        rac4_noted_moby* noted = rac4_noted(m);

        if (noted == NULL || noted->maker != moby || GREF(uint8_t, m + MOBY_STATE) >= STATE_DEAD) {
            continue;
        }

        /* One it made since, with settings or an update, is no part but goes its own way: a shot. */
        if (!early && noted->solid == 0
            && (GREF(gaddr, m + MOBY_SETTINGS) != 0 || GREF(gaddr, m + MOBY_UPDATE) != 0)) {
            continue;
        }

        const uint32_t opacity = GREF(uint8_t, m + MOBY_OPACITY);

        if (noted->solid == 0 && effect_has(moby, m)) {
            noted->solid = FADE_LEFT;
        } else if (noted->solid == 0 || noted->solid == FADE_UNSEEN) {
            const int follows = opacity < RAC4_SOLID && opacity <= part + FADE_STEP;

            noted->solid = (uint8_t)(opacity == 0 ? FADE_UNSEEN : follows ? FADE_LEFT : opacity + 1u);
        }

        if (noted->solid != FADE_LEFT && noted->solid != FADE_UNSEEN) {
            const uint32_t solid = noted->solid - 1u;

            GREF(uint8_t, m + MOBY_OPACITY) =
                (uint8_t)(over || part >= RAC4_SOLID ? solid : solid * part / RAC4_SOLID);
        }

        if (over) {
            noted->solid = 0;
        }
    }
}

void rac4_appear(gaddr moby) {
    for (int k = 0; k < APPEARING_MOST; ++k) {
        if (s_appearing[k].moby == 0) {
            s_appearing[k].moby = moby;
            s_appearing[k].oclass = GREF(int16_t, moby + MOBY_OCLASS);
            s_appearing[k].frames = 0;
            break;
        }
    }

    /* Some see to it themselves as they are sent out (a DZ Striker). */
    if (effect_of(moby) == 0) {
        const uint64_t ints[8] = {0, moby, moby + MOBY_POS, moby + MOBY_ROT, 0, 0, 0, 0};
        const float floats[8] = {0};
        float result;

        /* spawn_effect_class_dispatch */
        openrac_guest_call_regs(OPENRAC_LCODE(1, 0x00550790u), ints, floats, &result, 0);
    }

    fade_parts(moby, 0);
}

void rac4_appear_updated(gaddr moby) {
    const rac4_noted_moby* noted = rac4_noted(moby);

    if (appears(moby) >= 0) {
        hold_back(moby);
        fade_parts(moby, 0);
    } else if (noted != NULL && noted->solid != 0 && appears(noted->maker) >= 0) {
        fade_parts(noted->maker, 0);
    }
}

void rac4_appear_tick(void) {
    for (int k = 0; k < APPEARING_MOST; ++k) {
        const gaddr moby = s_appearing[k].moby;

        if (moby == 0) {
            continue;
        }

        /* Gone, and perhaps another in its place. */
        if (!rac4_in_level() || rac4_slot_of(moby) < 0 || GREF(uint8_t, moby + MOBY_STATE) >= STATE_DEAD
            || GREF(int16_t, moby + MOBY_OCLASS) != s_appearing[k].oclass) {
            s_appearing[k].moby = 0;
            continue;
        }

        const int over = effect_of(moby) == 0;

        fade_parts(moby, over);
        ++s_appearing[k].frames;

        if (over) {
            s_appearing[k].moby = 0;
        }
    }
}

static int s_glowing;

int rac4_glowing(void) { return s_glowing; }

/* The glows of this frame: all of them in a match too, which is to get one in four. */
void func_L01_00430548(
    gaddr effect, gaddr vars, gaddr velocity, int count, int glow, int colour
) {
    s_glowing = appears(GREF(gaddr, effect + MOBY_PARENT)) >= 0;
    func_L01_00430548__game(effect, vars, velocity, count, glow, colour);
    s_glowing = 0;
}

/* The shapes `moby` throws its shadow with, which the glows cover. What has none (a turret, a flying pack)
 * would fade in without a glow: the ball it is in does for that. */
int func_0046C590(gaddr moby, gaddr out) {
    const int count = func_0046C590__game(moby, out);

    if (count != 0 || appears(moby) < 0) {
        return count;
    }

    const gaddr at = out != 0 ? out : GUEST_SCRATCHPAD;

    for (unsigned i = 0; i < 4; ++i) {
        GREF(float, at + i * 4u) =
            GREF(float, moby + MOBY_BALL + i * 4u) / BALL_UNIT * (i == 3 ? BALL_FILLED : 1.0f);
        GREF(float, at + 16u + i * 4u) = 0.0f;
    }

    return 1;
}
