/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The HUD of the mounted turret brought in from another level (foreign_class.c): the bar with the
 * turret's health at the top, which its code builds as the hero gets on.
 *
 * That code runs in another level's program, whose HUD is not the one drawn. So what it asks for is
 * only noted there, and the bar is built, sized and taken away in the level loaded, by the same steps
 * and with the turret's level's own numbers. */
#include "foreign_class.h"
#include "game_protos.h"
#include "openrac/game_host.h"
#include "openrac/guest.h"
#include "rac3_version.h"

#if !RAC3_PAL

/* No class is brought in from another level there (foreign_class.c). */
void rac3_ride_hud_frame(void) {}

void func_L04_003D3B90(void) {
    func_L04_003D3B90__game();
}

void func_L04_003D3EE0(void) {
    func_L04_003D3EE0__game();
}

void func_L04_003D3F00(gaddr unused, gaddr vars) {
    func_L04_003D3F00__game(unused, vars);
}

#else

uint32_t rac3_program_loads(void); /* program.c */

#define HERO_STATE 0x001A71A4u
#define HERO_RIDES 0x31u
#define HERO_VEHICLE 0x001A65C0u
#define MOBY_OCLASS 0xAAu
#define CLASS_TURRET 0x1AD5

/* The turret's: its health, and the most it can have. */
#define TURRET_HEALTH 0x30u
#define TURRET_HEALTH_MAX 0x34u

/* The bar's numbers in the turret's level, from here on in this order. */
#define L4_BAR_NUMBERS 0x001DEBDCu
enum {
    BAR_X,
    BOX_WIDTH,
    BOX_HEIGHT,
    FRAME_WIDTH,
    FRAME_HEIGHT,
    ICON_FRAME_X,
    BAR_Y,
    BAR_HEIGHT,
    ICON_FRAME_WIDTH,
    BAR_FROM_MIDDLE,
    BAR_WIDTH,
    ICON_WIDTH,
    COLOUR_DARK,
    COLOUR_BRIGHT,
    BAR_NUMBERS
};

/* The HUD's elements, and the place in it that the turret takes. */
#define HUD_ALL 0x490000
#define HUD_BOX (HUD_ALL + 1)
#define HUD_FRAME (HUD_ALL + 2)
#define HUD_ICON_FRAME (HUD_ALL + 3)
#define HUD_LEFT (HUD_ALL + 4)
#define HUD_RIGHT (HUD_ALL + 5)
#define HUD_ICON (HUD_ALL + 6)
#define HUD_PLACE 13
#define SPRITE_RATCHET 0xED42
#define COLOUR_BOX 0x331465B7
#define COLOUR_FRAME 0x332299DE
#define COLOUR_BAR 0x706EC8FF

/* Which side of its place an element is drawn at. */
#define AT_LEFT 1
#define AT_RIGHT 2
#define AT_MIDDLE 3

static uint32_t s_loads; /* the program the rest is for */
static int s_asked;      /* the turret has asked for its HUD */
static int s_built;      /* and it is there */
static float s_part;     /* the part of its health that is left */
static union {
    float f;
    int i;
} s_numbers[BAR_NUMBERS];

/* An element at `x`, `width` by `height`. */
static void place(int element, float x, float width, float height, int colour, int side) {
    func_L01_00516470(element, x, s_numbers[BAR_Y].f);
    func_L01_00517538(element, width, height);
    func_L01_005170B8(element, colour);
    func_L01_00516B90(element, side, AT_MIDDLE);
}

/* turret_hud_create, in the level loaded. */
static void build(void) {
    const float x = s_numbers[BAR_X].f;
    const float tall = s_numbers[BAR_HEIGHT].f;
    const float apart = s_numbers[BAR_FROM_MIDDLE].f;
    const float frame_width = s_numbers[FRAME_WIDTH].f, frame_height = s_numbers[FRAME_HEIGHT].f;
    const int dark = s_numbers[COLOUR_DARK].i, bright = s_numbers[COLOUR_BRIGHT].i;

    func_L01_00479F08(HUD_ALL);

    func_L01_0047A340(HUD_BOX);
    place(HUD_BOX, x, s_numbers[BOX_WIDTH].f, s_numbers[BOX_HEIGHT].f, COLOUR_BOX, AT_MIDDLE);

    func_L01_00519F18(HUD_FRAME);
    func_L01_00516640(HUD_FRAME, frame_width, frame_height);
    place(HUD_FRAME, x, s_numbers[BOX_WIDTH].f, s_numbers[BOX_HEIGHT].f, COLOUR_FRAME, AT_MIDDLE);

    func_L01_00519F18(HUD_ICON_FRAME);
    func_L01_00516640(HUD_ICON_FRAME, frame_width, frame_height);
    place(
        HUD_ICON_FRAME, s_numbers[ICON_FRAME_X].f, s_numbers[ICON_FRAME_WIDTH].f, tall, COLOUR_FRAME,
        AT_LEFT
    );

    func_L01_0047A340(HUD_LEFT);
    place(HUD_LEFT, x - apart, 0.0f, tall, COLOUR_BAR, AT_RIGHT);
    func_L01_00517340(HUD_LEFT, bright, dark, bright, dark);

    func_L01_0047A340(HUD_RIGHT);
    place(HUD_RIGHT, x + apart, 0.0f, tall, COLOUR_BAR, AT_LEFT);
    func_L01_00517340(HUD_RIGHT, dark, bright, dark, bright);

    func_L01_0047A340(HUD_ICON);
    place(HUD_ICON, x, s_numbers[ICON_WIDTH].f, tall, COLOUR_BAR, AT_MIDDLE);
    func_L01_00517190(HUD_ICON, SPRITE_RATCHET);

    for (int element = HUD_BOX; element <= HUD_ICON; ++element) {
        func_L01_005179A0(HUD_ALL, element);
    }

    func_L01_005176C8(HUD_PLACE, HUD_ALL);
}

/* Whether the hero sits in a turret. */
static int rides_turret(void) {
    const gaddr vehicle = GREF(uint32_t, HERO_STATE) == HERO_RIDES ? GREF(gaddr, HERO_VEHICLE) : 0;

    return vehicle != 0 && GREF(int16_t, vehicle + MOBY_OCLASS) == CLASS_TURRET;
}

void rac3_ride_hud_frame(void) {
    /* A level that is gone took it along. */
    if (s_loads != rac3_program_loads()) {
        s_loads = rac3_program_loads();
        s_asked = s_built = 0;
    }

    /* Off it, also when it was taken away under him. */
    if (!rides_turret()) {
        s_asked = 0;
    }

    if (s_asked && !s_built) {
        build();
    } else if (!s_asked && s_built) {
        func_L01_00517918(HUD_PLACE);
    }

    s_built = s_asked;

    if (s_built) {
        const float width = s_numbers[BAR_WIDTH].f * s_part;

        func_L01_00517538(HUD_LEFT, width, s_numbers[BAR_HEIGHT].f);
        func_L01_00517538(HUD_RIGHT, width, s_numbers[BAR_HEIGHT].f);
    }
}

/* turret_hud_create (libraries.tsv, wrap; as the two below). */
void func_L04_003D3B90(void) {
    if (rac3_foreign_updating() == 0) {
        func_L04_003D3B90__game();
        return;
    }

    for (int i = 0; i < BAR_NUMBERS; ++i) {
        s_numbers[i].i = GREF(int32_t, OPENRAC_LDATA(4, L4_BAR_NUMBERS) + (gaddr)i * 4u);
    }

    s_loads = rac3_program_loads();
    s_built = 0;
    s_asked = 1;
    s_part = 1.0f;
}

/* turret_hud_release. */
void func_L04_003D3EE0(void) {
    if (rac3_foreign_updating() == 0) {
        func_L04_003D3EE0__game();
        return;
    }

    s_asked = 0;
}

/* turret_hud_health_update. */
void func_L04_003D3F00(gaddr unused, gaddr vars) {
    if (rac3_foreign_updating() == 0) {
        func_L04_003D3F00__game(unused, vars);
        return;
    }

    const float most = (float)GREF(int16_t, vars + TURRET_HEALTH_MAX);

    s_part = most > 0.0f ? GREF(float, vars + TURRET_HEALTH) / most : 0.0f;
}

#endif
