/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: a missile of a mounted game (docs/port/DMOD.md), a moby of its own class that a creature
 * fires (mounted.c). How it flies is data (openrac/mounts.h): straight on, in an arc, or after its target.
 * What it meets, hurts and leaves behind is the game's code.
 *
 * One that homes does so as Up Your Arsenal's rockets do: it flies above its target, climbs as it is
 * near, and dives on it. */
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
    OWN_SIZE = 0x90
};

enum { STAGE_FLIES, STAGE_RISES, STAGE_DIVES };

#define TICKS 60.0f
#define PI 3.14159265f
#define PARTICLE 210000.0f /* a unit of the world, in the size of a particle */
#define STEPS 8            /* the most places it looks at on its way of a tick */
#define SPLASH_DROPS 24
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
    const float size = m->trail_size * PARTICLE;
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
                GREF(float, at + k * 4u) += func_004725D8(-0.15f, 0.15f) * m->trail_size;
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

/* Hurts whoever is near `at` and ends it there. */
static void burst(gaddr moby, gaddr own, const openrac_missile* m, gaddr at) {
    const gaddr by = still_there(own + OWN_BY);

    func_004742D8(
        by != 0 ? by : moby, GREF(__int128, at), GREF(int32_t, own + OWN_KIND),
        fmaxf(m->blast, m->size), GREF(float, own + OWN_DAMAGE), GREF(float, own + OWN_PUSH), 0, 1, 0
    );

    if (m->burst > 0.0f) {
        /* The bigger, the more of it: pieces, smoke, sparks. */
        const int few = m->burst < 1.0f;
        const int many = few ? 2 : 20;
        const __int128 none = 0;

        func_0041B500(
            GREF(__int128, at), m->burst, 0.0f, 0, many, many, many, few ? 2 : 30, few ? 2 : 10,
            few ? 0 : 4, 0.0f, 2.0f, 0, 1, 0, 0, !few, 0, 0x80800, 0, 0x388EF7, 0x63F7, 0x407FFF, 0x20FF,
            0x8FFF, 0x3064FF, 0x7F60A0FF, 0x280000FF, 0x3064FF, 0, 0, 0, none
        );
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
    for (int step = 1; step <= steps && GREF(int32_t, own + OWN_STAGE) == STAGE_FLIES; ++step) {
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
    GREF(float, own + OWN_PITCH) = atan2f(launch->way[2], hypotf(launch->way[0], launch->way[1]));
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
