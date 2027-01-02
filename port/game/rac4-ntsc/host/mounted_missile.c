/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: a missile of a mounted game (docs/port/DMOD.md), a moby of its own class that a creature
 * fires (mounted.c). How it flies is data (openrac/mounts.h): straight on, in an arc, after its target, or
 * down on it from above.
 * What it meets, hurts and leaves behind is the game's code.
 *
 * One that homes does so as Up Your Arsenal's rockets do: it flies above its target, climbs as it is
 * near, and dives on it. One that drops does as the shells of its Megabots, which are those of
 * Shellshock's arena too (artillery_shell_update): it goes up until it is out of sight, a mark shows on the
 * ground at its target, and it comes down there. */
#include <math.h>

#include "foreign_class.h"
#include "openrac/mounts.h"
#include "rac4_game.h"

/* moby_spawn, moby_delete, moby_recenter_bounds, moby_update_bounds and moby_damage_sphere. */
gaddr func_0046B930(int oclass, int settings_size);
void func_0046BDD0(gaddr moby);
void func_00470870(gaddr moby);
void func_004706F0(gaddr moby);
int func_004742D8(
    gaddr moby, __int128 at, int flags, float radius, float damage, float push, int first, int second,
    int mask
);
/* coll_test_line, coll_sphere_mobys, rand_int and rand_range. */
int func_00441088(gaddr from, gaddr to, int what, gaddr skip, int extra);
int func_00443A38(gaddr at, unsigned int mask, unsigned int skip, unsigned int record, float radius);
/* collision_ground_height and callback_list_append. */
float func_00473FE8(__int128 at, int flags, gaddr moby, float above, float below);
void func_004493E8(gaddr list, gaddr function, gaddr argument);
int func_00472590(int least, int most);
float func_004725D8(float least, float most);
/* particle_spawn_falling_flame, particle_spawn_drifting_smoke, particle_spawn_growing,
 * particle_spawn_size_color_blend and explosion_spawn. */
gaddr func_00493888(
    gaddr at, gaddr velocity, int life, int color, int spin, int alpha, int end_alpha, float size,
    float end_size, float gravity, int carry
);
gaddr func_00492368(
    gaddr at, int spin, gaddr drift, unsigned int color, float spread, float slowest, float fastest,
    float size, int fade_start
);
void func_00492248(gaddr at, gaddr velocity, int color, int end_color, int life, float size);
gaddr func_00494FC8(
    gaddr at, gaddr velocity, int life, int mode, int first, int second, int texture, float start,
    float end, float spin
);
/* shot_1b1e_spawn: what Deadlocked's turrets fire after somebody. */
gaddr func_L01_00484570(
    gaddr owner, gaddr at, gaddr velocity, int damage, int color, float size, float turn, gaddr target,
    int life, int team, float blast
);
gaddr func_0041B500(
    __int128 at, float scale, float light, int shake, int count0, int count1, int count2, int count3,
    short count4, short count5, float damage, float radius, short ring, short dome, short flash,
    short beam, short burst, short sparks, int flags, int platform, int color0, int color1, int color2,
    int color3, int color4, int color5, int color6, int color7, int color8, short variant, gaddr owner,
    int source, __int128 drift
);

#define DRAW_CALLBACKS OPENRAC_DATA(0x0022121Cu)
#define HIT_PLACE OPENRAC_DATA(0x00239760u)

enum {
    MOBY_POS = 0x10,
    MOBY_STATE = 0x20,
    MOBY_GENERATION = 0x2D,
    MOBY_UPDATE_DISTANCE = 0x30,
    MOBY_IN_VIEW = 0x31,
    MOBY_DRAW_DISTANCE = 0x32,
    MOBY_MODE = 0x34,
    MOBY_SCALE = 0x70,
    MOBY_COLLISION = 0x98,
    MOBY_UPDATE = 0xA8,
    MOBY_SETTINGS = 0xAC,
    MOBY_MATRIX = 0xC0
};

#define MODE_NO_UPDATE 0x2u
#define MODE_HIDDEN 0x41u
#define MODE_MATRIX 0x100u /* its matrix is what is written in it */
#define STATE_DEAD 0x80u
#define UPDATE_ALWAYS 0xFFu
#define DRAW_FAR 0xFF /* a spawned moby has 0, and is not drawn */
#define LINE_GROUND 2

/* Its settings: who fired it and who it is after, each with the count of its slot (a moby that is gone
 * leaves the slot to another); the ticks it has left, what it does and to whom; its way; and room for what
 * the game takes by address. */
enum {
    OWN_BY = 0x00,
    OWN_BY_COUNT = 0x04,
    OWN_AFTER = 0x08,
    OWN_AFTER_COUNT = 0x0C,
    OWN_AFTER_UP = 0x10, /* how far over the target's place it aims */
    OWN_LIFE = 0x14,
    OWN_KIND = 0x18, /* the kind of its hits */
    OWN_DAMAGE = 0x1C,
    OWN_PUSH = 0x20,
    OWN_STAGE = 0x24, /* STAGE_* */
    OWN_CRUISE = 0x28, /* its speeds, a tick */
    OWN_SPEED = 0x2C,
    OWN_YAW = 0x30,
    OWN_PITCH = 0x34,
    OWN_ROLL = 0x38,
    OWN_TUMBLE = 0x3C,
    OWN_VELOCITY = 0x40,
    OWN_NEXT = 0x50,
    OWN_AHEAD = 0x60,
    OWN_TRAIL = 0x70,
    OWN_DRIFT = 0x80,
    OWN_SPOT = 0x90,  /* for what drops: where its target is, and then where it comes down, */
    OWN_SHARE = 0xA0, /* how much of its size it has, */
    OWN_SCALE = 0xA4, /* and its full size */
    OWN_SIZE = 0xB0
};

enum { STAGE_FLIES, STAGE_RISES, STAGE_DIVES, STAGE_GOES_UP, STAGE_IS_GONE, STAGE_MARKS, STAGE_DROPS };

#define TICKS 60.0f
#define PI 3.14159265f
#define PARTICLE 210000.0f /* a unit of the world, in the size of a particle */
#define STEPS 8            /* the most places it looks at on its way of a tick */
#define SPLASH_DROPS 24
#define GONE_TICKS 12       /* from when what drops is out of sight until its mark shows, */
#define MARKED_TICKS 6      /* and from when that is done until it is there again */
#define DROPS_LIFE 300
#define DROPS_GROWS 1.5f    /* of its size a second */
#define DROPS_TRIES 8
#define DROPS_OFF_WALL 0.8f
#define DROPS_OFF_OWNER 2.0f
#define MARK_PICTURE 39     /* a crosshair, the same in both games */
#define MARK_OVER 0.1f
#define OWN_MISSILE_LEVEL 1
#define OWN_MISSILE_SIZE 0.5f
#define OWN_MISSILE_TURN 2.1f /* radians a second */

static float clamp_angle(float a) {
    while (a > PI) {
        a -= 2.0f * PI;
    }

    while (a < -PI) {
        a += 2.0f * PI;
    }

    return a;
}

static float approach(float from, float to, float by) {
    return from < to ? fminf(from + by, to) : fmaxf(from - by, to);
}

static float turn_to(float from, float to, float by) {
    return clamp_angle(from + approach(0.0f, clamp_angle(to - from), by));
}

static const openrac_missile* missile_of(gaddr moby) {
    openrac_mounted_class of;
    const rac4_noted_moby* noted = rac4_noted(moby);

    return noted != NULL
                   && openrac_game_mounted_class(
                       GREF(int16_t, moby + MOBY_OCLASS), noted->level - 1, &of
                   )
               ? of.missile
               : NULL;
}

/* Returns the moby noted at `at`, 0 when it is gone. */
static gaddr still_there(gaddr at) {
    const gaddr moby = GREF(gaddr, at);

    return moby != 0 && GREF(uint8_t, moby + MOBY_STATE) < STATE_DEAD
                   && GREF(uint8_t, moby + MOBY_GENERATION) == GREF(uint32_t, at + 4u)
               ? moby
               : 0;
}

static void note(gaddr at, gaddr moby) {
    GREF(gaddr, at) = moby;
    GREF(uint32_t, at + 4u) = moby != 0 ? GREF(uint8_t, moby + MOBY_GENERATION) : 0;
}

/* Where it faces: forward, left and up. */
static void face(gaddr moby, gaddr own) {
    const float y = GREF(float, own + OWN_YAW), r = GREF(float, own + OWN_ROLL);
    const float p = GREF(float, own + OWN_PITCH) + GREF(float, own + OWN_TUMBLE);
    const float ahead[3] = {cosf(p) * cosf(y), cosf(p) * sinf(y), sinf(p)};
    const float left[3] = {-sinf(y), cosf(y), 0.0f};
    const float up[3] = {-sinf(p) * cosf(y), -sinf(p) * sinf(y), cosf(p)};

    for (uint32_t k = 0; k < 3u; ++k) {
        GREF(float, moby + MOBY_MATRIX + k * 4u) = ahead[k];
        GREF(float, moby + MOBY_MATRIX + 0x10u + k * 4u) = left[k] * cosf(r) + up[k] * sinf(r);
        GREF(float, moby + MOBY_MATRIX + 0x20u + k * 4u) = up[k] * cosf(r) - left[k] * sinf(r);
    }

    GREF(uint16_t, moby + MOBY_MODE) |= MODE_MATRIX;
    func_00470870(moby);
}

/* Writes its velocity: as fast as it is, where it faces. */
static void head_on(gaddr own) {
    const float y = GREF(float, own + OWN_YAW), p = GREF(float, own + OWN_PITCH);
    const float speed = GREF(float, own + OWN_SPEED);

    GREF(float, own + OWN_VELOCITY) = cosf(p) * cosf(y) * speed;
    GREF(float, own + OWN_VELOCITY + 4u) = cosf(p) * sinf(y) * speed;
    GREF(float, own + OWN_VELOCITY + 8u) = sinf(p) * speed;
    GREF(float, own + OWN_VELOCITY + 12u) = 0.0f;
}

/* Which way it flies: its matrix turns with it as it tumbles. */
static void way_of(gaddr own, float way[3]) {
    const float* v = (const float*)G(own + OWN_VELOCITY);
    const float fast = fmaxf(sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), 1e-6f);

    for (int k = 0; k < 3; ++k) {
        way[k] = v[k] / fast;
    }
}

/* Turns it after its target. */
static void home(gaddr moby, gaddr own, const openrac_missile* m) {
    const gaddr after = still_there(own + OWN_AFTER);
    int stage = GREF(int32_t, own + OWN_STAGE);

    if (after == 0) {
        return;
    }

    const float x = GREF(float, after + MOBY_POS) - GREF(float, moby + MOBY_POS);
    const float y = GREF(float, after + MOBY_POS + 4u) - GREF(float, moby + MOBY_POS + 4u);
    const float up = GREF(float, after + MOBY_POS + 8u) + GREF(float, own + OWN_AFTER_UP)
                     - GREF(float, moby + MOBY_POS + 8u);
    const float far = sqrtf(x * x + y * y);
    float way[3];

    way_of(own, way);

    /* It has missed: it flies on for a moment. */
    if (stage == STAGE_FLIES && x * way[0] + y * way[1] + up * way[2] < 0.0f) {
        GREF(gaddr, own + OWN_AFTER) = 0;
        GREF(int32_t, own + OWN_LIFE) =
            (int32_t)fminf((float)GREF(int32_t, own + OWN_LIFE), func_004725D8(20.0f, 40.0f));
        return;
    }

    float turn = m->turn, tilt = m->turn * 1.3f, climbs = m->climbs, goal = GREF(float, own + OWN_CRUISE);

    if (far < m->dive_within) {
        stage = STAGE_DIVES;
        goal = m->dive_speed / TICKS;
        turn = m->rise_turn * 0.25f;
        tilt = m->rise_turn * 1.3f * 1.5f;
    } else if (far < m->rise_within) {
        stage = STAGE_RISES;
        goal = m->rise_speed / TICKS;
        turn = m->rise_turn * 0.5f;
        tilt = m->rise_turn * 1.3f * 0.75f;
        climbs = m->rise_climbs;
    } else {
        stage = STAGE_FLIES;
    }

    GREF(int32_t, own + OWN_STAGE) = stage;
    const float speed = GREF(float, own + OWN_SPEED);

    GREF(float, own + OWN_SPEED) = approach(
        speed, goal, (speed < goal ? m->acceleration : m->acceleration * 0.5f) / (TICKS * TICKS)
    );
    /* Over its target it looks straight down; before, it aims at a point a little way ahead and as high as
     * it is to be. */
    const float pitch =
        stage == STAGE_DIVES
            ? -PI * 0.5f
            : atan2f(up + climbs, m->climbs > 0.0f ? fminf(far, m->climbs) : far);

    GREF(float, own + OWN_PITCH) = approach(GREF(float, own + OWN_PITCH), pitch, tilt / TICKS);
    GREF(float, own + OWN_YAW) = turn_to(GREF(float, own + OWN_YAW), atan2f(y, x), turn / TICKS);
    head_on(own);
}

void rac4_mounted_glow(gaddr at, gaddr still, float size, uint32_t colour) {
    const int clear = (int)(0x68000000u | (colour & 0xFFFFFFu));

    func_00494FC8(at, still, 2, 1, clear, clear, 0, size * PARTICLE, size * PARTICLE, 0.0f);
    func_00494FC8(
        at, still, 2, 1, 0x773F3F3F, 0x773F3F3F, 0, size * 0.5f * PARTICLE, size * 0.5f * PARTICLE, 0.0f
    );
}

/* What it leaves behind, and how it glows. */
static void leave_trail(gaddr moby, gaddr own, const openrac_missile* m) {
    const gaddr at = own + OWN_TRAIL, drift = own + OWN_DRIFT, velocity = own + OWN_VELOCITY;
    const float wide = m->trail_size * GREF(float, own + OWN_SHARE), size = wide * PARTICLE;
    float way[3];

    way_of(own, way);

    for (uint32_t k = 0; k < 3u; ++k) {
        GREF(float, at + k * 4u) =
            GREF(float, moby + MOBY_POS + k * 4u) - way[k] * m->behind;
    }

    GREF(float, at + 12u) = 0.0f;
    GREF(float, drift + 12u) = 0.0f;

    if (m->glow > 0.0f) {
        for (uint32_t k = 0; k < 3u; ++k) {
            GREF(float, drift + k * 4u) = 0.0f;
        }

        rac4_mounted_glow(at, drift, m->glow, m->glow_colour);
    }

    if (m->trail == OPENRAC_TRAIL_FLAME) {
        for (uint32_t k = 0; k < 3u; ++k) {
            GREF(float, drift + k * 4u) = GREF(float, velocity + k * 4u) * -0.5f;
        }

        for (int puff = 0; puff < 3; ++puff) {
            static const int k_spin[] = {3, 7, 12}, k_alpha[] = {0x4F, 0x5F, 0x7F};

            func_00493888(
                at, drift, 6, (int)(m->trail_colour & 0xFFFFFFu), k_spin[puff], k_alpha[puff], 0, func_004725D8(1.0f, 1.5f) * size,
                func_004725D8(0.1f, 0.4f) * size, 0.0f, 0
            );

            for (uint32_t k = 0; k < 3u; ++k) {
                GREF(float, at + k * 4u) += func_004725D8(-0.15f, 0.15f) * wide;
            }
        }
    } else if (m->trail == OPENRAC_TRAIL_GLOW) {
        for (uint32_t k = 0; k < 3u; ++k) {
            GREF(float, drift + k * 4u) = 0.0f;
        }

        func_00494FC8(
            at, drift, 6, 1, (int)(0x40000000u | (m->trail_colour & 0xFFFFFFu)),
            (int)(m->trail_colour & 0xFFFFFFu), 0, size, size * 0.5f, 0.0f
        );
    } else if (m->trail == OPENRAC_TRAIL_SMOKE) {
        int shade = func_00472590(0x20, 0x40);

        for (uint32_t k = 0; k < 3u; ++k) {
            GREF(float, drift + k * 4u) = GREF(float, velocity + k * 4u) * -0.25f;
        }

        func_00492368(
            at, func_00472590(0, 2) - 1, drift,
            0x7F000000u | (unsigned int)((shade + 8) << 16 | shade << 8 | shade), 0.25f, 0.8f, 1.01f,
            func_004725D8(0.75f, 1.0f) * size, 0
        );
        shade = func_00472590(0x40, 0x80);

        /* One between this place and the next. */
        for (uint32_t k = 0; k < 3u; ++k) {
            GREF(float, at + k * 4u) += GREF(float, velocity + k * 4u) * 0.5f;
        }

        func_00492248(
            at, drift, 0x40000000 | shade << 16 | shade << 8 | shade, 0x101010, func_00472590(25, 30),
            func_004725D8(1.25f, 1.75f) * size
        );
    }
}

/* Drops that fly off from `at`. */
void rac4_mounted_splash(gaddr at, gaddr drift, float far, uint32_t colour) {
    for (int drop = 0; drop < SPLASH_DROPS; ++drop) {
        const float way = func_004725D8(-PI, PI), fast = func_004725D8(0.4f, 1.6f) * far / TICKS;
        const float size = func_004725D8(0.3f, 0.8f) * far * PARTICLE * 0.5f;

        GREF(float, drift) = cosf(way) * fast;
        GREF(float, drift + 4u) = sinf(way) * fast;
        GREF(float, drift + 8u) = func_004725D8(1.0f, 3.0f) * far / TICKS;
        GREF(float, drift + 12u) = 0.0f;
        func_00494FC8(
            at, drift, func_00472590(20, 40), 1, (int)(0x68000000u | (colour & 0xFFFFFFu)),
            (int)(colour & 0xFFFFFFu), 0, size, size * 0.5f, 0.0f
        );
    }
}

void rac4_mounted_blast(gaddr at, float size) {
    const int few = size < 0.8f;
    const int many = few ? 2 : 20;
    const __int128 none = 0;

    func_0041B500(
        GREF(__int128, at), size, 0.0f, 0, many, many, many, few ? 2 : 30, few ? 2 : 10, few ? 0 : 4, 0.0f,
        2.0f, 0, 1, 0, 0, !few, 0, 0x80800, 0, 0x388EF7, 0x63F7, 0x407FFF, 0x20FF, 0x8FFF, 0x3064FF,
        0x7F60A0FF, 0x280000FF, 0x3064FF, 0, 0, 0, none
    );
}

/* Hurts whoever is near `at` and ends it there. */
static void burst(gaddr moby, gaddr own, const openrac_missile* m, gaddr at) {
    const gaddr by = still_there(own + OWN_BY);

    func_004742D8(
        by != 0 ? by : moby, GREF(__int128, at), GREF(int32_t, own + OWN_KIND),
        fmaxf(m->blast, m->size), GREF(float, own + OWN_DAMAGE), GREF(float, own + OWN_PUSH), 0, 1, 0
    );

    if (m->burst > 0.0f) {
        rac4_mounted_blast(at, m->burst);
    }

    if (m->splash > 0.0f) {
        rac4_mounted_splash(at, own + OWN_DRIFT, m->splash, m->splash_colour);
    }

    func_0046BDD0(moby);
}

/* Whether the level is before it, or somebody it meets on its way of this tick. */
static int meets(gaddr moby, gaddr own, const openrac_missile* m) {
    const gaddr by = still_there(own + OWN_BY), ahead = own + OWN_AHEAD, next = own + OWN_NEXT;
    const int steps = 1 + (int)fminf(GREF(float, own + OWN_SPEED) / fmaxf(m->size, 0.1f), STEPS - 1.0f);
    float way[3];

    way_of(own, way);

    for (uint32_t k = 0; k < 3u; ++k) {
        GREF(float, ahead + k * 4u) = GREF(float, next + k * 4u) + way[k] * m->size;
    }

    if (func_00441088(moby + MOBY_POS, ahead, LINE_GROUND, by, 0)) {
        return 1;
    }

    /* Over its target it meets only the ground: it is there that it bursts. */
    const int stage = GREF(int32_t, own + OWN_STAGE);

    for (int step = 1; step <= steps && stage != STAGE_RISES && stage != STAGE_DIVES; ++step) {
        for (uint32_t k = 0; k < 3u; ++k) {
            GREF(float, ahead + k * 4u) =
                GREF(float, moby + MOBY_POS + k * 4u)
                + GREF(float, own + OWN_VELOCITY + k * 4u) * (float)step / (float)steps;
        }

        if (func_00443A38(ahead, 0, by, 0, m->size) > 0) {
            GREF(__int128, next) = GREF(__int128, ahead);
            return 1;
        }
    }

    return 0;
}

/* ---- What drops ---- */

static uint32_t between(uint32_t from, uint32_t to, float by) {
    uint32_t out = 0;

    for (uint32_t shift = 0; shift < 32u; shift += 8u) {
        const float a = (float)(from >> shift & 0xFFu), b = (float)(to >> shift & 0xFFu);

        out |= (uint32_t)(a + (b - a) * by + 0.5f) << shift;
    }

    return out;
}

/* Two crosshairs close in on each other, flash and spin away from a third that stays. All four are drawn
 * each tick, clear when they are not seen: a picture between two ticks has them between two places. */
void rac4_mounted_mark_draw(gaddr moby) {
    const openrac_missile* m = missile_of(moby);
    const gaddr own = GREF(gaddr, moby + MOBY_SETTINGS);

    if (m == NULL || own == 0 || GREF(uint8_t, moby + MOBY_STATE) >= STATE_DEAD) {
        return;
    }

    const int marks = GREF(int32_t, own + OWN_STAGE) == STAGE_MARKS;
    const float left = (float)(GREF(int32_t, own + OWN_LIFE) - MARKED_TICKS) / (m->drops_marks * TICKS);
    const float done = marks ? fminf(1.0f, fmaxf(0.0f, 1.0f - left)) : 1.0f;
    const float half = m->drops_size, spin = PI / 12.0f;
    const float far = done < 0.5f ? (1.0f - done * 2.0f) * 0.5f : (done - 0.5f) * 0.5f;
    const float turn = done < 0.5f ? (1.0f - done * 2.0f) * PI * 0.25f : (done - 0.5f) * 2.0f * spin;
    const uint32_t pair = done < 0.5f ? between(0x20C03030u, 0x80C03030u, done * 2.0f)
                          : done < 1.0f ? between(0x80800080u, 0x04F00060u, (done - 0.5f) * 2.0f)
                                        : 0;
    const float flash = (done - 0.5f) / 0.4f;
    const uint32_t flashes = flash >= 0.0f && flash < 1.0f ? between(0x6000F0F0u, 0x0000F0F0u, flash) : 0;
    const uint32_t stays =
        done < 0.5f ? 0 : between(0x102040D0u, 0x802050F0u, fminf((done - 0.5f) / 0.2f, 1.0f));
    const gaddr at = own + OWN_SPOT;

    rac4_mounted_square(at, half * (1.0f + far), turn, MARK_PICTURE, pair);
    rac4_mounted_square(at, half * (1.0f - far), -turn, MARK_PICTURE, pair);
    rac4_mounted_square(at, half * (1.0f + 0.05f * fmaxf(flash, 0.0f)), 0.0f, MARK_PICTURE, flashes);
    rac4_mounted_square(at, half, 0.0f, MARK_PICTURE, stays);
}

/* Finds where it comes down: on its target, or beside it, on ground with the sky above and not at who fired
 * it. Returns 0 when there is no such place. */
static int find_spot(gaddr moby, gaddr own, const openrac_missile* m) {
    const gaddr after = still_there(own + OWN_AFTER), by = still_there(own + OWN_BY);
    const gaddr spot = own + OWN_SPOT, place = own + OWN_NEXT, above = own + OWN_AHEAD;
    const int straight = func_004725D8(0.0f, 1.0f) < m->drops_straight;

    if (after != 0) {
        GREF(__int128, spot) = GREF(__int128, after + MOBY_POS);
        GREF(float, spot + 8u) += GREF(float, own + OWN_AFTER_UP);
    }

    for (int go = 0; go < DROPS_TRIES; ++go) {
        const float way = func_004725D8(-PI, PI), x = cosf(way), y = sinf(way);
        const float off = go == 0 && straight ? 0.0f : m->drops_strays;

        GREF(__int128, place) = GREF(__int128, spot);
        GREF(float, place) += x * off;
        GREF(float, place + 4u) += y * off;

        if (off > 0.0f && func_00441088(spot, place, LINE_GROUND, 0, 0)) {
            GREF(float, place) = GREF(float, HIT_PLACE) - x * DROPS_OFF_WALL;
            GREF(float, place + 4u) = GREF(float, HIT_PLACE + 4u) - y * DROPS_OFF_WALL;
        }

        if (by != 0
            && hypotf(
                   GREF(float, place) - GREF(float, by + MOBY_POS),
                   GREF(float, place + 4u) - GREF(float, by + MOBY_POS + 4u)
               ) < DROPS_OFF_OWNER) {
            continue;
        }

        GREF(__int128, above) = GREF(__int128, place);
        GREF(float, above + 8u) += m->drops_from;

        if (func_00441088(place, above, LINE_GROUND, 0, 0)) {
            continue;
        }

        const float ground = func_00473FE8(GREF(__int128, place), 0, moby, 0.5f, 32.0f);

        if (ground > 0.0f) {
            GREF(__int128, spot) = GREF(__int128, place);
            GREF(float, spot + 8u) = ground + MARK_OVER;
            return 1;
        }
    }

    return 0;
}

static void resize(gaddr moby, gaddr own, float share) {
    GREF(float, own + OWN_SHARE) = share;
    GREF(float, moby + MOBY_SCALE) = GREF(float, own + OWN_SCALE) * share;
}

/* What it does until it comes down. Returns 0 when it flies on as others do. */
static int drop(gaddr moby, gaddr own, const openrac_missile* m) {
    const gaddr velocity = own + OWN_VELOCITY;
    const int stage = GREF(int32_t, own + OWN_STAGE);
    const int left = stage == STAGE_DROPS ? 1 : --GREF(int32_t, own + OWN_LIFE);

    if (stage == STAGE_DROPS) {
        resize(moby, own, fminf(1.0f, GREF(float, own + OWN_SHARE) + DROPS_GROWS / TICKS));
        func_004493E8(DRAW_CALLBACKS, RAC4_MARK_DRAW, moby);
        return 0;
    }

    if (stage == STAGE_GOES_UP) {
        resize(moby, own, fmaxf((float)left / (m->drops_after * TICKS), 0.01f));
        face(moby, own);

        for (uint32_t k = 0; k < 3u; ++k) {
            GREF(float, moby + MOBY_POS + k * 4u) += GREF(float, velocity + k * 4u);
        }

        leave_trail(moby, own, m);

        if (left <= 0) {
            GREF(uint16_t, moby + MOBY_MODE) |= MODE_HIDDEN;
            GREF(int32_t, own + OWN_STAGE) = STAGE_IS_GONE;
            GREF(int32_t, own + OWN_LIFE) = GONE_TICKS;
        }
    } else if (stage == STAGE_IS_GONE && left <= 0) {
        if (!find_spot(moby, own, m)) {
            func_0046BDD0(moby);
            return 1;
        }

        GREF(__int128, moby + MOBY_POS) = GREF(__int128, own + OWN_SPOT);
        GREF(float, moby + MOBY_POS + 8u) += m->drops_from;
        GREF(int32_t, own + OWN_STAGE) = STAGE_MARKS;
        GREF(int32_t, own + OWN_LIFE) = (int32_t)(m->drops_marks * TICKS) + MARKED_TICKS;
    } else if (stage == STAGE_MARKS) {
        func_004493E8(DRAW_CALLBACKS, RAC4_MARK_DRAW, moby);

        if (left <= 0) {
            GREF(uint16_t, moby + MOBY_MODE) &= (uint16_t)~MODE_HIDDEN;
            GREF(int32_t, own + OWN_STAGE) = STAGE_DROPS;
            GREF(int32_t, own + OWN_LIFE) = DROPS_LIFE;
            GREF(float, own + OWN_PITCH) = -PI * 0.5f;
            head_on(own);
        }
    }

    return 1;
}

void rac4_mounted_missile_update(gaddr moby) {
    const openrac_missile* m = missile_of(moby);
    const gaddr own = GREF(gaddr, moby + MOBY_SETTINGS), next = own + OWN_NEXT;

    /* One of a mount that is gone since. */
    if (m == NULL || own == 0) {
        func_0046BDD0(moby);
        return;
    }

    GREF(float, own + OWN_ROLL) = clamp_angle(GREF(float, own + OWN_ROLL) + m->rolls / TICKS);
    GREF(float, own + OWN_TUMBLE) =
        clamp_angle(GREF(float, own + OWN_TUMBLE) + m->tumbles / TICKS);

    if (m->drops_from > 0.0f && drop(moby, own, m)) {
        return;
    }

    if (m->turn > 0.0f) {
        home(moby, own, m);
    } else if (m->gravity > 0.0f) {
        const gaddr v = own + OWN_VELOCITY;

        GREF(float, v + 8u) -= m->gravity / (TICKS * TICKS);
        GREF(float, own + OWN_PITCH) =
            atan2f(GREF(float, v + 8u), hypotf(GREF(float, v), GREF(float, v + 4u)));
    }

    face(moby, own);

    for (uint32_t k = 0; k < 3u; ++k) {
        GREF(float, next + k * 4u) =
            GREF(float, moby + MOBY_POS + k * 4u) + GREF(float, own + OWN_VELOCITY + k * 4u);
    }

    GREF(float, next + 12u) = GREF(float, moby + MOBY_POS + 12u);

    if (meets(moby, own, m) || --GREF(int32_t, own + OWN_LIFE) <= 0) {
        burst(moby, own, m, next);
        return;
    }

    leave_trail(moby, own, m);
    GREF(__int128, moby + MOBY_POS) = GREF(__int128, next);
}

/* Fires what Deadlocked's own turrets do. The level it comes from is the first, which has it. */
static void launch_own(const rac4_missile_launch* launch) {
    const openrac_creature_attack* attack = launch->attack;
    const int was = rac4_make_as_of(OWN_MISSILE_LEVEL);

    func_L01_00484570(
        launch->by, launch->at, launch->velocity, (int)attack->damage, 0x808080, OWN_MISSILE_SIZE,
        OWN_MISSILE_TURN / TICKS, launch->after, (int)(attack->reach * 1.5f / attack->speed * TICKS), 10, 1.0f
    );
    rac4_make_as_of(was);
}

int rac4_mounted_drops(gaddr by, const openrac_creature_attack* attack) {
    openrac_mounted_class of;
    const rac4_noted_moby* noted = rac4_noted(by);

    return attack->missile != 0 && attack->missile != OPENRAC_MISSILE_OWN && noted != NULL
           && openrac_game_mounted_class(attack->missile, noted->level - 1, &of) && of.missile != NULL
           && of.missile->drops_from > 0.0f;
}

void rac4_mounted_launch(const rac4_missile_launch* launch) {
    openrac_mounted_class of;
    const rac4_noted_moby* noted = rac4_noted(launch->by);
    const openrac_creature_attack* attack = launch->attack;

    if (attack->missile == OPENRAC_MISSILE_OWN) {
        launch_own(launch);
        return;
    }

    if (noted == NULL || !openrac_game_mounted_class(attack->missile, noted->level - 1, &of)
        || of.missile == NULL) {
        return;
    }

    const openrac_missile* m = of.missile;
    const gaddr moby = func_0046B930(attack->missile, OWN_SIZE);

    if (moby == 0) {
        return;
    }

    const gaddr own = GREF(gaddr, moby + MOBY_SETTINGS), to = launch->target_at;
    const gaddr v = own + OWN_VELOCITY;
    const float speed = attack->speed / TICKS;

    GREF(gaddr, moby + MOBY_UPDATE) = RAC4_MISSILE_UPDATE;
    GREF(uint16_t, moby + MOBY_MODE) &= (uint16_t)~MODE_NO_UPDATE;
    GREF(uint8_t, moby + MOBY_UPDATE_DISTANCE) = UPDATE_ALWAYS;
    GREF(int16_t, moby + MOBY_DRAW_DISTANCE) = DRAW_FAR;
    GREF(uint8_t, moby + MOBY_IN_VIEW) = 1;
    GREF(gaddr, moby + MOBY_COLLISION) = 0;
    GREF(float, moby + MOBY_SCALE) *= m->scale;
    GREF(__int128, moby + MOBY_POS) = GREF(__int128, launch->at);
    note(own + OWN_BY, launch->by);
    note(own + OWN_AFTER, launch->after);
    GREF(float, own + OWN_AFTER_UP) =
        launch->after != 0 ? GREF(float, to + 8u) - GREF(float, launch->after + MOBY_POS + 8u) : 0.0f;
    GREF(int32_t, own + OWN_LIFE) = (int32_t)(m->life * TICKS);
    GREF(int32_t, own + OWN_KIND) = launch->kind;
    GREF(float, own + OWN_DAMAGE) = attack->damage;
    GREF(float, own + OWN_PUSH) = attack->push;
    GREF(int32_t, own + OWN_STAGE) = STAGE_FLIES;
    GREF(float, own + OWN_CRUISE) = speed;
    GREF(float, own + OWN_SPEED) = speed;
    GREF(float, own + OWN_ROLL) = m->rolls > 0.0f ? func_004725D8(-PI, PI) : 0.0f;
    GREF(float, own + OWN_TUMBLE) = m->tumbles > 0.0f ? func_004725D8(-PI, PI) : 0.0f;
    GREF(float, own + OWN_YAW) = atan2f(launch->way[1], launch->way[0]);
    GREF(float, own + OWN_PITCH) = atan2f(launch->way[2], hypotf(launch->way[0], launch->way[1])) + m->starts_up;
    GREF(float, own + OWN_SHARE) = 1.0f;
    GREF(float, own + OWN_SCALE) = GREF(float, moby + MOBY_SCALE);
    GREF(__int128, own + OWN_SPOT) = GREF(__int128, to);

    if (m->drops_from > 0.0f) {
        GREF(float, own + OWN_PITCH) = atan2f(1.0f, m->drops_ahead);
        GREF(int32_t, own + OWN_STAGE) = STAGE_GOES_UP;
        GREF(int32_t, own + OWN_LIFE) = (int32_t)(m->drops_after * TICKS);
    }

    head_on(own);

    /* An arc goes up by as much as it falls until it is there. */
    if (m->gravity > 0.0f) {
        const float off = tanf(attack->spread);
        const float far =
            hypotf(
                GREF(float, to) - GREF(float, launch->at),
                GREF(float, to + 4u) - GREF(float, launch->at + 4u)
            )
            * (1.0f + func_004725D8(-off, off));
        const float ticks = fmaxf(m->lands > 0.0f ? m->lands * TICKS : far / speed, 1.0f);
        const float yaw = GREF(float, own + OWN_YAW);

        GREF(float, own + OWN_SPEED) = far / ticks;
        GREF(float, v) = cosf(yaw) * far / ticks;
        GREF(float, v + 4u) = sinf(yaw) * far / ticks;
        GREF(float, v + 8u) = (GREF(float, to + 8u) - GREF(float, launch->at + 8u)) / ticks
                              + m->gravity / (TICKS * TICKS) * ticks * 0.5f;
        GREF(float, own + OWN_PITCH) = atan2f(GREF(float, v + 8u), far / ticks);
    }

    func_004706F0(moby);
    face(moby, own);
}
