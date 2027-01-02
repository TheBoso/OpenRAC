/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: what a creature of a mounted game fires, as its own game draws it
 * (docs/port/DMOD.md). How it looks and flies is data (openrac_bolt, openrac/mounts.h): layers
 * along its way, arcs, and particles.
 *
 * It is Deadlocked's shot (class 0x1B35) with an update and a draw callback of the port's. What
 * it meets is found with the line the game's shots are tested with, and hurt with the same
 * record, so it counts as one of them. Its quads go through the game's own routine for quads
 * (world_quad.c), in the same number and order each tick, so that a picture between two ticks
 * has them between two places. */
#include <math.h>

#include "foreign_class.h"
#include "openrac/mounts.h"
#include "rac4_game.h"

/* moby_delete, moby_joint_world_position, moby_joint_world_matrix, shot_spawn, moby_damage_sphere,
 * collision_ground_height and explosion_dome_spawn. */
void func_0046BDD0(gaddr moby);
void func_0046C978(gaddr moby, int joint, gaddr out);
void func_0046C880(gaddr moby, int joint, gaddr out);
gaddr func_L01_004289F0(
    gaddr at,
    gaddr velocity,
    int owner,
    int side,
    int color,
    int player,
    int mask,
    float test_length,
    float damage
);
int func_004742D8(
    gaddr moby,
    __int128 at,
    int flags,
    float radius,
    float damage,
    float push,
    int first,
    int second,
    int mask
);
float func_00473FE8(__int128 at, int flags, gaddr moby, float above, float below);
gaddr func_00414128(
    float scale,
    int owner,
    gaddr place,
    gaddr drift,
    int life,
    unsigned char r,
    unsigned char g,
    unsigned char b,
    unsigned char opacity
);
/* damage_record_init, player_mobys_restore_collision_except, player_mobys_clear_collision,
 * coll_test_line and coll_sphere_mobys. */
void func_004742B0(gaddr record, int source, int flags, __int128 direction, float damage);
void func_004EE000(int player);
void func_004EE150(void);
int func_00441088(gaddr from, gaddr to, int what, gaddr skip, int extra);
int func_00443A38(
    gaddr at, unsigned int mask, unsigned int skip, unsigned int record, float radius
);
/* particle_alloc, particle_free, rand_int and rand_range. */
gaddr func_00490968(int type);
void func_00490AC8(gaddr particle);
int func_00472590(int least, int most);
float func_004725D8(float least, float most);
/* callback_list_append, gs_set_texture, gs_set_blend_mode, a single setting,
 * draw_buffers_submit_quad. */
void func_004493E8(gaddr list, gaddr function, gaddr argument);
void func_0044D538(gaddr known, int picture);
void func_0044D2B8(gaddr known, int blend, int wrap, int b);
void func_0044DE80(int list, int name, unsigned long long word, int always);
void func_0044DAB0(gaddr arrays, int flags);

#define DRAW_CALLBACKS OPENRAC_DATA(0x0022121Cu)
#define QUAD OPENRAC_DATA(0x00221270u)
#define CAMERA_PLACE OPENRAC_DATA(0x00229BC0u)
#define CAMERA_FORWARD OPENRAC_DATA(0x00229BE0u)
#define HIT_MOBY OPENRAC_DATA(0x00239758u)
#define HIT_PLACE OPENRAC_DATA(0x00239760u)
/* What each type of particle does each tick, and the pictures each has. */
#define PARTICLE_UPDATES OPENRAC_DATA(0x002706C0u)
#define PARTICLE_LISTS OPENRAC_DATA(0x00270918u)
#define PARTICLE_TYPES 150

enum {
    MOBY_POS = 0x10,
    MOBY_STATE = 0x20,
    MOBY_OPACITY = 0x23,
    MOBY_GENERATION = 0x2D,
    MOBY_UPDATE = 0xA8,
    MOBY_SETTINGS = 0xAC,
    MOBY_PARENT = 0xB8,
    MOBY_MATRIX = 0xC0
};

#define STATE_DEAD 0x80u
#define LINE_SHOT 0x1000 /* coll_test_line: what stops a shot */
#define LINE_GROUND 2

/* The shot's settings: the game's own (shot_spawn), and after them, where it has none, what is
 * this file's: its tail, its age in ticks, its way, how many times its size it is, its bolt, its
 * side, the joint its tail is at, the seed of what stays at random with it, whether it has hurt
 * somebody, touches something, and what it is. */
enum {
    SHOT_VELOCITY = 0x00,
    SHOT_KIND = 0x28,
    SHOT_DAMAGE = 0x2C,
    SHOT_LIFE = 0x48,
    SHOT_SPEED = 0x60,
    OWN_TAIL = 0x70,
    OWN_AGE = 0x7C,
    OWN_WAY = 0x80,
    OWN_SIZE = 0x8C,
    OWN_LEVEL = 0x90,
    OWN_BOLT = 0x94,
    OWN_SIDE = 0x98,
    OWN_OF = 0x9C,
    OWN_OF_COUNT = 0xA0,
    OWN_JOINT = 0xA4,
    OWN_SEED = 0xA8,
    OWN_HURT = 0xAC,
    OWN_TOUCHES = 0xB0,
    OWN_IS = 0xB4
};

/* It flies; it stays where it is (a flash); it goes from a joint to a place (a spark). */
enum {
    IS_FLYING,
    IS_STILL,
    IS_SPARK
};

#define TICKS 60.0f
#define PI 3.14159265f
#define PARTICLE 210000.0f /* a unit of the world, in the size of a particle */
#define PUSH 1.5f          /* how long the record's direction is, as shot_update has it */
#define DOME_TICKS 16
#define ADD 0x48u
#define NORMAL 0x44u
#define FULL 0xFF00000068ull /* adds the whole picture twice over, whatever its alpha */
#define BLEND_ADD 0
#define BLEND_NORMAL 2
#define WRAPS 64.0f /* after so many pictures one that scrolls is back at the first */

/* ---- Vectors ---- */

static float dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static float length(const float v[3]) {
    return sqrtf(dot(v, v));
}

static void cross(float out[3], const float a[3], const float b[3]) {
    const float x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2];

    out[2] = a[0] * b[1] - a[1] * b[0];
    out[0] = x;
    out[1] = y;
}

/* Makes `v` `to` long. One without a length stays so. */
static void resize(float v[3], float to) {
    const float is = length(v);

    for (int k = 0; k < 3 && is > 1e-6f; ++k) {
        v[k] *= to / is;
    }
}

/* Writes the point `by` along `way` from `at`. */
static void along(float out[3], const float at[3], const float way[3], float by) {
    for (int k = 0; k < 3; ++k) {
        out[k] = at[k] + way[k] * by;
    }
}

static void read3(float out[3], gaddr at) {
    for (uint32_t k = 0; k < 3u; ++k) {
        out[k] = GREF(float, at + k * 4u);
    }
}

static void write3(gaddr at, const float v[3]) {
    for (uint32_t k = 0; k < 3u; ++k) {
        GREF(float, at + k * 4u) = v[k];
    }
}

static void write4(gaddr at, const float v[3], float w) {
    write3(at, v);
    GREF(float, at + 12u) = w;
}

/* Left of a way, level, and up from both. */
static void sides(const float way[3], float left[3], float up[3]) {
    left[0] = -way[1];
    left[1] = way[0];
    left[2] = 0.0f;

    if (length(left) < 1e-3f) {
        left[0] = 1.0f;
    }

    resize(left, 1.0f);
    cross(up, way, left);
}

/* ---- Chance ---- */

static float any(const float of[2]) {
    return of[0] == of[1] ? of[0] : func_004725D8(of[0], of[1]);
}

/* What stays for a while: the same numbers from the same seed. */
static float held(uint32_t* seed, float least, float most) {
    *seed ^= *seed << 13;
    *seed ^= *seed >> 17;
    *seed ^= *seed << 5;
    return least + (most - least) * (float)(*seed >> 8) / 16777216.0f;
}

static float either_way(float least, float most) {
    const float by = func_004725D8(least, most);

    return func_00472590(0, 1) ? by : -by;
}

/* ---- Particles ---- */

/* A particle of the port's, at the places the game draws one from. In its own 32 bytes: its way
 * a tick and how much faster it falls each, its first and last colour, its last size, the ticks
 * it has in all, those until half of its change is done, and how far it turns (256 of 256 for a
 * 256th of a turn). A ray has its far end where that way is, and the rest its own way: its second
 * colour is that end's, and it is gone in its last quick ticks. */
enum {
    PUFF_SHAPE = 0x01,
    PUFF_PICTURE = 0x02,
    PUFF_ALPHA = 0x03,
    PUFF_COLOUR = 0x04,
    PUFF_ANGLE = 0x08,
    PUFF_RANGE = 0x09,
    PUFF_LEFT = 0x0A,
    PUFF_SIZE = 0x0C,
    PUFF_POS = 0x10,
    PUFF_WAY = 0x20,
    PUFF_FALLS = 0x2C,
    PUFF_FIRST = 0x30,
    PUFF_LAST = 0x34,
    PUFF_LAST_SIZE = 0x38,
    PUFF_TICKS = 0x3C,
    PUFF_QUICK = 0x3D,
    PUFF_TURNS = 0x3E,
    RAY_BEHIND = 0x0C,      /* the colour of its far end, */
    RAY_WIDE = 0x1C,        /* half its width, */
    RAY_TAIL = 0x20,        /* its far end */
    RAY_TAIL_WIDE = 0x2C,   /* and how many times as wide that is, */
    RAY_LAST_WIDE = 0x38,   /* half its width at last, */
    RAY_FAST = 0x3E         /* how far it goes in a tick */
};

#define SHAPE_SPRITE 0
#define SHAPE_RAY 3
#define RAY_STEPS 1024.0f /* of a unit */

#define PUFF_IN_RANGE 0x44 /* as the game's own have it: seen as far as they are */

/* How far its change is after `age` ticks, 0 to 1. */
static float changed(gaddr p, int age) {
    const float all = GREF(uint8_t, p + PUFF_TICKS), quick = GREF(uint8_t, p + PUFF_QUICK);

    if (quick <= 0.0f || quick >= all) {
        return (float)age / all;
    }

    return (float)age < quick ? 0.5f * (float)age / quick
                              : 0.5f + 0.5f * ((float)age - quick) / (all - quick);
}

static uint32_t mix(uint32_t from, uint32_t to, float by) {
    uint32_t out = 0;

    for (uint32_t shift = 0; shift < 32u; shift += 8u) {
        const float a = (float)(from >> shift & 0xFFu), b = (float)(to >> shift & 0xFFu);

        out |= (uint32_t)(a + (b - a) * by + 0.5f) << shift;
    }

    return out;
}

/* Moves both ends of a ray on, the way it lies. */
static void ray_update(gaddr p, int left) {
    const float quick = GREF(uint8_t, p + PUFF_QUICK), wide = GREF(float, p + RAY_WIDE);
    const float fast = (float)GREF(int16_t, p + RAY_FAST) / RAY_STEPS;
    const float there = quick > 0.0f ? fminf((float)left / quick, 1.0f) : 1.0f;
    float at[3], tail[3], way[3];

    read3(at, p + PUFF_POS);
    read3(tail, p + RAY_TAIL);
    along(way, at, tail, -1.0f);
    resize(way, fast);
    along(at, at, way, 1.0f);
    along(tail, tail, way, 1.0f);
    write4(
        p + PUFF_POS,
        at,
        wide + (GREF(float, p + RAY_LAST_WIDE) - wide) / (float)(left + 1)
    );
    write3(p + RAY_TAIL, tail);

    for (int end = 0; end < 2; ++end) {
        const uint32_t colour = GREF(uint32_t, p + (end == 0 ? PUFF_FIRST : PUFF_LAST));
        const uint32_t clear = (uint32_t)((float)(colour >> 24) * there);

        GREF(uint32_t, p + (end == 0 ? PUFF_COLOUR : RAY_BEHIND)) =
            (colour & 0xFFFFFFu) | clear << 24;
    }
}

void rac4_mounted_puff_update(gaddr p) {
    const int left = --GREF(int16_t, p + PUFF_LEFT);

    if (left <= 0) {
        func_00490AC8(p);
        return;
    }

    const int age = GREF(uint8_t, p + PUFF_TICKS) - left;
    const int ray = GREF(uint8_t, p + PUFF_SHAPE) == SHAPE_RAY;

    /* One that is there later is clear until then. */
    if (age <= 0) {
        GREF(uint32_t, p + PUFF_COLOUR) =
            GREF(uint32_t, p + PUFF_FIRST) & (age < 0 ? 0xFFFFFFu : 0xFFFFFFFFu);

        if (ray) {
            GREF(uint32_t, p + RAY_BEHIND) =
                GREF(uint32_t, p + PUFF_LAST) & (age < 0 ? 0xFFFFFFu : 0xFFFFFFFFu);
        }

        return;
    }

    if (ray) {
        ray_update(p, left);
        return;
    }

    const float before = changed(p, age - 1), now = changed(p, age);
    const int turns = GREF(int16_t, p + PUFF_TURNS);
    const float size = GREF(float, p + PUFF_SIZE);

    for (uint32_t k = 0; k < 12u; k += 4u) {
        GREF(float, p + PUFF_POS + k) += GREF(float, p + PUFF_WAY + k);
    }

    GREF(float, p + PUFF_WAY + 8u) -= GREF(float, p + PUFF_FALLS);
    GREF(uint32_t, p + PUFF_COLOUR) =
        mix(GREF(uint32_t, p + PUFF_FIRST), GREF(uint32_t, p + PUFF_LAST), now);
    GREF(uint8_t, p + PUFF_ANGLE) += (uint8_t)((age * turns >> 8) - ((age - 1) * turns >> 8));
    GREF(float, p + PUFF_SIZE) =
        size
        + (GREF(float, p + PUFF_LAST_SIZE) - size) * (now - before) / fmaxf(1.0f - before, 1e-3f);
}

/* Returns the type of the port's particles: one the loaded level has nothing for. -1 when there
 * is none. */
static int puff_type(void) {
    const gaddr updates = PARTICLE_UPDATES;
    int free = -1;

    for (int type = PARTICLE_TYPES - 1; type > 0; --type) {
        const gaddr does = GREF(gaddr, updates + (gaddr)type * 4u);

        if (does == RAC4_PUFF_UPDATE) {
            return type;
        }

        free = does == 0 && free < 0 ? type : free;
    }

    if (free >= 0) {
        GREF(gaddr, updates + (gaddr)free * 4u) = RAC4_PUFF_UPDATE;
    }

    return free;
}

/* Where particles are made: the head and the tail of what makes them, its way, half the length
 * of a bar across that, how much of their size they have, its side, whether it ended on
 * somebody, and its age in ticks. */
typedef struct {
    const float *head, *tail, *way;
    float half, share;
    int side, somebody, age;
} Source;

/* A way of length 1, at most `within` off `way`: any at all for half a turn. */
static void any_way(float out[3], const float way[3], float within) {
    float left[3], up[3];

    if (within >= PI - 1e-3f) {
        const float yaw = func_004725D8(-PI, PI), z = func_004725D8(-1.0f, 1.0f);
        const float flat = sqrtf(fmaxf(0.0f, 1.0f - z * z));

        out[0] = cosf(yaw) * flat;
        out[1] = sinf(yaw) * flat;
        out[2] = z;
        return;
    }

    const float yaw = func_004725D8(-within, within), pitch = func_004725D8(-within, within);

    sides(way, left, up);

    for (int axis = 0; axis < 3; ++axis) {
        out[axis] = (way[axis] * cosf(yaw) + left[axis] * sinf(yaw)) * cosf(pitch)
                    + up[axis] * sinf(pitch);
    }
}

/* Makes a particle into a ray that ends at `at` and goes on as `drift`. */
static void make_ray(
    gaddr p, const openrac_bolt_puff* puff, const float at[3], const float drift[3], float share
) {
    const float fast = length(drift);
    float way[3], tail[3];

    if (fast > 1e-6f) {
        along(way, drift, drift, 0.0f);
        resize(way, 1.0f);
    } else {
        any_way(way, way, PI);
    }

    along(tail, at, way, -puff->ray);
    GREF(uint8_t, p + PUFF_SHAPE) = SHAPE_RAY;
    write4(p + PUFF_POS, at, any(puff->size) * share);
    write4(p + RAY_TAIL, tail, puff->ray_behind);
    GREF(float, p + RAY_LAST_WIDE) = any(puff->size_end) * share;
    GREF(int16_t, p + RAY_FAST) = (int16_t)fminf(fast * RAY_STEPS, 32000.0f);
}

/* Makes one. */
static void make_puff(const openrac_bolt_puff* puff, const Source* from, int type, int k, int of) {
    float at[3], left[3], up[3], to_eye[3], drift[3];
    const gaddr p = func_00490968(type);

    if (p == 0) {
        return;
    }

    sides(from->way, left, up);
    along(
        at,
        puff->at == OPENRAC_PUFF_TAIL || puff->at == OPENRAC_PUFF_WAY ? from->tail : from->head,
        from->way,
        0.0f
    );

    if (puff->at == OPENRAC_PUFF_WAY) {
        const float share = any(puff->along);

        for (int axis = 0; axis < 3; ++axis) {
            at[axis] += (from->head[axis] - from->tail[axis]) * share;
        }
    } else {
        along(at, at, from->way, any(puff->along));
    }

    if (puff->at == OPENRAC_PUFF_ENDS) {
        along(at, at, left, (k & 1) != 0 ? from->half : -from->half);
    } else if (puff->at == OPENRAC_PUFF_RING) {
        const float round =
            (float)from->age / TICKS * puff->ring_turns + 2.0f * PI * (float)k / (float)of;

        along(at, at, left, cosf(round) * puff->ring);
        along(at, at, up, sinf(round) * puff->ring);
    }

    read3(to_eye, CAMERA_PLACE);

    const float yaw =
        atan2f(to_eye[1] - at[1], to_eye[0] - at[0]) + func_004725D8(-puff->within, puff->within);
    const float speed = any(puff->speed), ahead = any(puff->ahead);

    drift[0] = (cosf(yaw) * speed + from->way[0] * ahead) / TICKS;
    drift[1] = (sinf(yaw) * speed + from->way[1] * ahead) / TICKS;
    drift[2] = (any(puff->up) + from->way[2] * ahead) / TICKS;

    for (int axis = 0; axis < 3; ++axis) {
        at[axis] += puff->strays > 0.0f ? func_004725D8(-puff->strays, puff->strays) : 0.0f;
    }

    const int normal = puff->blend == OPENRAC_MIX_NORMAL
                       || (puff->blend == OPENRAC_MIX_EITHER && func_00472590(0, 1));
    const gaddr list = GREF(gaddr, PARTICLE_LISTS + (gaddr)puff->list * 4u);
    const int entry = puff->entry + (puff->among > 1 ? func_00472590(0, puff->among - 1) : 0);
    const int ticks = (int)fminf(fmaxf(any(puff->life) * TICKS + 0.5f, 2.0f), 250.0f);
    const int wait = (int)(any(puff->after) * TICKS);
    const uint32_t seen = wait > 0 ? 0xFFFFFFu : 0xFFFFFFFFu;

    if (puff->bursts[1] > 0.0f) {
        any_way(to_eye, from->way, puff->within);
        along(drift, drift, to_eye, any(puff->bursts) / TICKS);
    }

    if (puff->gathers[1] > 0.0f) {
        const float far = any(puff->gathers);

        any_way(to_eye, from->way, puff->within);
        along(at, at, to_eye, far);
        along(drift, drift, to_eye, -far / (float)ticks);
    }

    GREF(uint8_t, p + PUFF_SHAPE) = SHAPE_SPRITE;
    GREF(uint8_t, p + PUFF_PICTURE) = list != 0 ? GREF(uint8_t, list + (gaddr)entry) : 0;
    GREF(uint8_t, p + PUFF_ALPHA) = (uint8_t)(normal ? NORMAL : ADD);
    GREF(uint8_t, p + PUFF_ANGLE) = (uint8_t)func_00472590(0, 255);
    GREF(uint8_t, p + PUFF_RANGE) = PUFF_IN_RANGE;
    GREF(int16_t, p + PUFF_LEFT) = (int16_t)(ticks + wait);
    GREF(float, p + PUFF_SIZE) = any(puff->size) * from->share * PARTICLE;
    write4(p + PUFF_POS, at, 1.0f);
    write3(p + PUFF_WAY, drift);
    GREF(float, p + PUFF_FALLS) = puff->gravity / (TICKS * TICKS);
    GREF(uint32_t, p + PUFF_COLOUR) = puff->colour[from->side][0] & seen;
    GREF(uint32_t, p + PUFF_FIRST) = puff->colour[from->side][0];
    GREF(uint32_t, p + PUFF_LAST) = puff->colour[from->side][1];
    GREF(float, p + PUFF_LAST_SIZE) = any(puff->size_end) * from->share * PARTICLE;
    GREF(uint8_t, p + PUFF_TICKS) = (uint8_t)ticks;
    GREF(uint8_t, p + PUFF_QUICK) = (uint8_t)fminf(puff->quick * TICKS, 255.0f);
    GREF(int16_t, p + PUFF_TURNS) = (int16_t)(puff->spin / (2.0f * PI) * 65536.0f / TICKS);

    if (puff->ray > 0.0f) {
        make_ray(p, puff, at, drift, from->share);
        GREF(uint32_t, p + RAY_BEHIND) = puff->colour[from->side][1] & seen;
    }
}

/* Makes those of `puffs` that are due. */
static void make_puffs(const openrac_bolt_puffs* puffs, const Source* from) {
    const int type = puffs->count > 0 ? puff_type() : -1;
    float gap[3];

    read3(gap, CAMERA_PLACE);

    for (int axis = 0; axis < 3; ++axis) {
        gap[axis] -= from->head[axis];
    }

    for (int i = 0; i < puffs->count && type >= 0; ++i) {
        const openrac_bolt_puff* puff = &puffs->puffs[i];

        if ((puff->on == OPENRAC_PUFF_ON_WALL && from->somebody)
            || (puff->on == OPENRAC_PUFF_ON_SOMEBODY && !from->somebody)
            || (puff->near > 0.0f && length(gap) > puff->near)) {
            continue;
        }

        const int times = puff->rate > 0.0f ? (int)((float)(from->age + 1) * puff->rate / TICKS)
                                                  - (int)((float)from->age * puff->rate / TICKS)
                                            : 1;
        const int count = func_00472590(puff->count[0], puff->count[1]);

        for (int k = 0; k < times * count; ++k) {
            make_puff(puff, from, type, k, count);
        }
    }
}

/* ---- What it is now ---- */

static const openrac_bolt* bolt_of(gaddr own) {
    return openrac_game_bolt(GREF(int32_t, own + OWN_LEVEL), GREF(int32_t, own + OWN_BOLT));
}

/* How many times as wide it is at `t` seconds. */
static float narrowed(const openrac_bolt* b, float t) {
    return b->narrows_speed > 0.0f && t > b->narrows_after
               ? fmaxf(b->narrows_least, 1.0f - (t - b->narrows_after) * b->narrows_speed)
               : 1.0f;
}

static float half_across(const openrac_bolt* b, float t) {
    return fminf(b->across_from + b->across_speed * t, b->across_to);
}

static float lasts(gaddr own, const openrac_bolt* b) {
    return b->life > 0.0f ? b->life * TICKS : (float)GREF(int16_t, own + SHOT_LIFE);
}

/* Returns the moby whose joint its tail is at, 0 when it is gone. */
static gaddr joint_of(gaddr own) {
    const gaddr of = GREF(gaddr, own + OWN_OF);

    return of != 0 && GREF(uint8_t, of + MOBY_STATE) < STATE_DEAD
                   && GREF(uint8_t, of + MOBY_GENERATION) == GREF(uint32_t, own + OWN_OF_COUNT)
               ? of
               : 0;
}

static Source source_of(
    gaddr own, const openrac_bolt* b, const float head[3], const float tail[3], const float way[3]
) {
    const int age = GREF(int32_t, own + OWN_AGE);

    return (
        Source
    ){.head = head,
      .tail = tail,
      .way = way,
      .half = half_across(b, (float)age / TICKS),
      .share = GREF(float, own + OWN_SIZE),
      .side = GREF(int32_t, own + OWN_SIDE),
      .age = age};
}

/* ---- Drawing ---- */

/* The arrays of a quad, in a frame of the game's stack: their three addresses, then themselves. */
enum {
    ROOM_CORNERS = 0x10,
    ROOM_COLOURS = 0x50,
    ROOM_PLACES = 0x60,
    ROOM_SIZE = 0x80
};

/* What a layer is drawn with. */
typedef struct {
    gaddr room;
    float eye[3];
    float t;
    float wide, alpha; /* how many times its width and its alpha */
    int side;
} Brush;

static void send(
    const Brush* brush,
    const float corners[4][3],
    const float places[4][2],
    const uint32_t colours[4],
    int turned
) {
    for (uint32_t k = 0; k < 4u; ++k) {
        write4(brush->room + ROOM_CORNERS + k * 16u, corners[k], 1.0f);
        GREF(uint32_t, brush->room + ROOM_COLOURS + k * 4u) = colours[k];
        GREF(float, brush->room + ROOM_PLACES + k * 8u) = places[k][turned ? 1 : 0];
        GREF(float, brush->room + ROOM_PLACES + k * 8u + 4u) = places[k][turned ? 0 : 1];
    }

    func_0044DAB0(brush->room, 1);
}

static void start_layer(const openrac_bolt_layer* layer) {
    func_0044D538(QUAD, layer->picture);
    func_0044D2B8(QUAD, layer->blend == OPENRAC_MIX_NORMAL ? BLEND_NORMAL : BLEND_ADD, 1, 1);

    if (layer->blend == OPENRAC_MIX_FULL) {
        func_0044DE80((int)QUAD, 0x42, FULL, 0);
    }
}

static void end_layer(const openrac_bolt_layer* layer) {
    /* The next one that adds takes the blend for set. */
    if (layer->blend == OPENRAC_MIX_FULL) {
        func_0044DE80((int)QUAD, 0x42, ADD, 0);
    }
}

/* A colour of a layer with so many times its alpha. One whose alpha does not count is darker by
 * it. */
static uint32_t tint(const openrac_bolt_layer* layer, uint32_t colour, float alpha) {
    const float clear = (float)(colour >> 24) * fmaxf(alpha, 0.0f);

    if (layer->blend != OPENRAC_MIX_FULL) {
        return (colour & 0xFFFFFFu) | (uint32_t)fminf(clear, 255.0f) << 24;
    }

    return mix(0, colour & 0xFFFFFFu, fminf(clear / 128.0f, 1.0f)) | 0x80000000u;
}

/* Which way a ribbon through `at` along `way` is wide, to face the camera. */
static void broad(const Brush* brush, const float at[3], const float way[3], float out[3]) {
    float eye[3];

    along(eye, brush->eye, at, -1.0f);
    cross(out, way, eye);
    resize(out, 1.0f);
}

static float flickered(const openrac_bolt_layer* layer, int end) {
    return layer->flickers[1] > 0.0f
               ? layer->width[end] + either_way(layer->flickers[0], layer->flickers[1])
               : layer->width[end];
}

static void draw_strip(
    const Brush* brush, const openrac_bolt_layer* layer, const float back[3], const float front[3]
) {
    float way[3], side[3], middle[3], corners[4][3], places[4][2];
    const float shines = any(layer->shines) * brush->alpha;
    const uint32_t ahead = tint(layer, layer->colour[brush->side][0], shines);
    const uint32_t behind = tint(layer, layer->colour[brush->side][1], shines);
    const uint32_t colours[4] = {behind, behind, ahead, ahead};
    const float begins = fmodf(layer->scroll * brush->t, WRAPS);
    const float turn = fmodf(layer->turns * brush->t, 2.0f * PI);
    const float wide_ahead = flickered(layer, 0);
    const float wide_behind = layer->as_one ? wide_ahead : flickered(layer, 1);

    for (int axis = 0; axis < 3; ++axis) {
        way[axis] = front[axis] - back[axis];
        middle[axis] = (front[axis] + back[axis]) * 0.5f;
    }

    const float repeats = layer->per > 0.0f ? layer->per * length(way) : layer->repeats;

    broad(brush, middle, way, side);
    along(corners[0], back, side, wide_behind * brush->wide);
    along(corners[1], back, side, -wide_behind * brush->wide);
    along(corners[2], front, side, wide_ahead * brush->wide);
    along(corners[3], front, side, -wide_ahead * brush->wide);

    for (int k = 0; k < 4; ++k) {
        float s = k < 2 ? 0.0f : repeats, v = (float)(k & 1);

        if (turn != 0.0f) {
            const float x = s - 0.5f, y = v - 0.5f;

            s = 0.5f + x * cosf(turn) - y * sinf(turn);
            v = 0.5f + x * sinf(turn) + y * cosf(turn);
        }

        places[k][0] = begins + s;
        places[k][1] = v;
    }

    send(brush, corners, places, colours, layer->turned);
}

static void draw_ball(const Brush* brush, const openrac_bolt_layer* layer, const float at[3]) {
    static const float k_places[4][2] = {{1, 0}, {1, 1}, {0, 0}, {0, 1}};
    static const float k_corners[4][2] = {{-1, 1}, {-1, -1}, {1, 1}, {1, -1}};
    float view[3], forward[3], side[3], up[3], middle[3], corners[4][3];
    const uint32_t colour =
        tint(layer, layer->colour[brush->side][0], any(layer->shines) * brush->alpha);
    const uint32_t colours[4] = {colour, colour, colour, colour};

    const float turn =
        layer->turns_any ? func_004725D8(-PI, PI) : fmodf(layer->turns * brush->t, 2.0f * PI);
    const float size = flickered(layer, 0) * brush->wide;

    along(view, brush->eye, at, -1.0f);
    resize(view, 1.0f);
    along(middle, at, view, layer->toward);
    read3(forward, CAMERA_FORWARD);
    cross(side, view, forward);

    /* Right before the camera the two are one way. */
    if (length(side) < 1e-3f) {
        sides(forward, side, up);
    }

    resize(side, 1.0f);
    cross(up, side, view);

    for (int k = 0; k < 4; ++k) {
        const float x = k_corners[k][0] * size, y = k_corners[k][1] * size;

        along(corners[k], middle, side, x * cosf(turn) - y * sinf(turn));
        along(corners[k], corners[k], up, x * sinf(turn) + y * cosf(turn));
    }

    send(brush, corners, k_places, colours, layer->turned);
}

/* Four corners fixed to the way: `grown` of their length ahead. */
static void draw_plane(
    const Brush* brush,
    const openrac_bolt_layer* layer,
    const float at[3],
    const float way[3],
    float grown
) {
    static const float k_places[4][2] = {{0, 0}, {0, 1}, {1, 0}, {1, 1}};
    float left[3], up[3], middle[3] = {0}, normal[3], a[3], b[3], corners[4][3];
    const uint32_t colour =
        tint(layer, layer->colour[brush->side][0], any(layer->shines) * brush->alpha);
    const uint32_t colours[4] = {colour, colour, colour, colour};

    const float turn =
        layer->turns_any ? func_004725D8(-PI, PI) : fmodf(layer->turns * brush->t, 2.0f * PI);

    sides(way, left, up);

    for (int k = 0; k < 4; ++k) {
        along(corners[k], at, way, layer->corners[k][0] * grown * brush->wide);
        along(corners[k], corners[k], left, layer->corners[k][1] * brush->wide);
        along(corners[k], corners[k], up, layer->corners[k][2] * brush->wide);
        along(middle, middle, corners[k], 0.25f);
    }

    /* Turned in its plane about its middle. */
    if (turn != 0.0f) {
        along(a, corners[1], corners[0], -1.0f);
        along(b, corners[2], corners[0], -1.0f);
        cross(normal, a, b);
        resize(normal, 1.0f);

        for (int k = 0; k < 4; ++k) {
            along(a, corners[k], middle, -1.0f);
            cross(b, normal, a);

            for (int axis = 0; axis < 3; ++axis) {
                corners[k][axis] = middle[axis] + a[axis] * cosf(turn) + b[axis] * sinf(turn);
            }
        }
    }

    send(brush, corners, k_places, colours, layer->turned);
}

/* Draws a ribbon through `count` points. With `overlaps` each piece is by itself, longer by that
 * share. */
static void draw_ribbon(
    const Brush* brush,
    const openrac_bolt_layer* layer,
    const float (*points)[3],
    int count,
    float half,
    float shines
) {
    float edge[2][3];

    for (int k = 0; k + 1 < count; ++k) {
        float corners[4][3], places[4][2], way[3];
        uint32_t colours[4];

        for (int end = 0; end < 2; ++end) {
            const int at = k + end;
            const int from = layer->overlaps > 0.0f || at == 0 ? k : at - 1;
            const int to = layer->overlaps > 0.0f || at == count - 1 ? k + 1 : at + 1;
            const int tip = at == 0 || at == count - 1;

            const uint32_t colour = tint(
                layer,
                layer->colour[brush->side][0],
                layer->tapers && tip ? 0.0f : shines * brush->alpha
            );
            float middle[3];

            along(way, points[to], points[from], -1.0f);
            along(
                middle,
                points[at],
                way,
                layer->overlaps > 0.0f ? (end ? layer->overlaps : -layer->overlaps) : 0.0f
            );
            broad(brush, middle, way, edge[end]);
            along(corners[end * 2], middle, edge[end], half * brush->wide);
            along(corners[end * 2 + 1], middle, edge[end], -half * brush->wide);
            colours[end * 2] = colours[end * 2 + 1] = colour;
            places[end * 2][0] = places[end * 2 + 1][0] = (float)at * layer->repeats;
            places[end * 2][1] = 0.0f;
            places[end * 2 + 1][1] = 1.0f;
        }

        send(brush, corners, places, colours, layer->turned);
    }
}

/* Writes the way of an arc from `tail` to `head`: a curve that leaves the one and comes in at
 * the other as the bolt says, and how far each of its points then is off. It stays for as long
 * as its bolt says it does. */
static void find_path(
    const openrac_bolt* b,
    uint32_t seed,
    float t,
    const float tail[3],
    const float head[3],
    float out[OPENRAC_BOLT_POINTS][3]
) {
    const int again = b->holds > 0.0f ? (int)(t / b->holds) : 0;
    uint32_t stays = seed | 1u, changes = (seed ^ (uint32_t)again * 2654435761u) | 1u;

    float way[3], across[3], starts[3], comes[3], off[OPENRAC_BOLT_POINTS][3];
    const float up[3] = {0.0f, 0.0f, 1.0f};

    along(way, head, tail, -1.0f);
    const float far = length(way);

    resize(way, 1.0f);
    cross(across, way, up);
    held(&changes, 0.0f, 1.0f);
    held(&stays, 0.0f, 1.0f);
    const float turn = held(&changes, -b->bow_turns, b->bow_turns);

    for (int axis = 0; axis < 3; ++axis) {
        starts[axis] =
            way[axis] * far + (up[axis] * cosf(turn) + across[axis] * sinf(turn)) * b->bow;
        comes[axis] = way[axis] * (far + b->far);
        starts[axis] +=
            held(&stays, b->sways[0], b->sways[1])
            * cosf(held(&stays, -PI, PI) + t * held(&stays, b->swings[0], b->swings[1]));
        comes[axis] += held(&stays, b->sways[0], b->sways[1])
                       * cosf(held(&stays, -PI, PI) + t * held(&stays, b->swings[0], b->swings[1]));
    }

    for (int k = 0; k < b->points; ++k) {
        for (int axis = 0; axis < 3; ++axis) {
            off[k][axis] =
                b->path_strays > 0.0f ? held(&changes, -b->path_strays, b->path_strays) : 0.0f;
        }
    }

    for (int k = 0; k < b->points; ++k) {
        const float s = (float)k / (float)(b->points - 1);
        const float end = s * s * (3.0f - 2.0f * s), leaves = s * (1.0f - s) * (1.0f - s);
        const float enters = s * s * (s - 1.0f);
        const int last = k > 0 ? k - 1 : k, next = k + 1 < b->points ? k + 1 : k;

        for (int axis = 0; axis < 3; ++axis) {
            out[k][axis] = tail[axis] + (head[axis] - tail[axis]) * end + starts[axis] * leaves
                           + comes[axis] * enters
                           + (off[last][axis] + off[k][axis] + off[next][axis]) / 3.0f;
        }
    }
}

/* Draws an arc, and short ones that come off it at random. */
static void draw_arc(
    const Brush* brush,
    const openrac_bolt* b,
    const openrac_bolt_layer* layer,
    uint32_t seed,
    const float tail[3],
    const float head[3]
) {
    float path[OPENRAC_BOLT_POINTS][3], points[OPENRAC_BOLT_POINTS][3], gap[3];

    find_path(b, seed, brush->t, tail, head, path);

    for (int copy = 0; copy < layer->copies; ++copy) {
        for (int k = 0; k < b->points; ++k) {
            const int tip = k == 0 || k == b->points - 1;

            for (int axis = 0; axis < 3; ++axis) {
                points[k][axis] =
                    path[k][axis]
                    + (tip || layer->strays <= 0.0f ? 0.0f
                                                    : func_004725D8(-layer->strays, layer->strays));
            }
        }

        draw_ribbon(
            brush,
            layer,
            (const float (*)[3])points,
            b->points,
            flickered(layer, 0),
            any(layer->shines)
        );
    }

    along(gap, head, tail, -1.0f);
    const float piece = length(gap) / (float)(b->points - 1) * 1.5f;

    for (int branch = 0; branch < layer->branches; ++branch) {
        const int from = func_00472590(0, b->points - 1);

        for (int k = 0; k < 4; ++k) {
            for (int axis = 0; axis < 3; ++axis) {
                points[k][axis] =
                    k == 0 ? path[from][axis] : points[k - 1][axis] + func_004725D8(-piece, piece);
            }
        }

        draw_ribbon(
            brush, layer, (const float (*)[3])points, 4, layer->width[0], any(layer->shines)
        );
    }
}

static void begin_brush(Brush* brush, gaddr room, float t, int side) {
    GREF(gaddr, room) = room + ROOM_CORNERS;
    GREF(gaddr, room + 4u) = room + ROOM_COLOURS;
    GREF(gaddr, room + 8u) = room + ROOM_PLACES;
    *brush = (Brush){.room = room, .t = t, .wide = 1.0f, .alpha = 1.0f, .side = side};
    read3(brush->eye, CAMERA_PLACE);
}

void rac4_mounted_square(gaddr at, float half, float turn, int picture, uint32_t colour) {
    static const float k_places[4][2] = {{1, 0}, {1, 1}, {0, 0}, {0, 1}};
    static const float k_corners[4][2] = {{-1, 1}, {-1, -1}, {1, 1}, {1, -1}};
    const openrac_bolt_layer layer = {.picture = picture, .blend = OPENRAC_MIX_ADD};
    const uint32_t colours[4] = {colour, colour, colour, colour};
    float corners[4][3];
    Brush brush;

    GFRAME(room, ROOM_SIZE);
    begin_brush(&brush, room, 0.0f, 0);

    for (int k = 0; k < 4; ++k) {
        const float x = k_corners[k][0] * half, y = k_corners[k][1] * half;

        read3(corners[k], at);
        corners[k][0] += x * cosf(turn) - y * sinf(turn);
        corners[k][1] += x * sinf(turn) + y * cosf(turn);
    }

    start_layer(&layer);
    send(&brush, corners, k_places, colours, 0);
}

void rac4_mounted_bolt_draw(gaddr moby) {
    const gaddr own = GREF(gaddr, moby + MOBY_SETTINGS);
    const openrac_bolt* b = own != 0 ? bolt_of(own) : NULL;

    float head[3], tail[3], way[3], left[3], up[3], from[3], to[3], gap[3];
    Brush brush;

    GFRAME(room, ROOM_SIZE);

    if (b == NULL || GREF(uint8_t, moby + MOBY_STATE) >= STATE_DEAD) {
        return;
    }

    const int age = GREF(int32_t, own + OWN_AGE);
    const float t = (float)age / TICKS;
    const float left_over = (lasts(own, b) - (float)age) / TICKS;

    begin_brush(&brush, room, t, GREF(int32_t, own + OWN_SIDE));
    read3(head, moby + MOBY_POS);
    read3(tail, own + OWN_TAIL);
    read3(way, own + OWN_WAY);
    along(gap, brush.eye, head, -1.0f);
    brush.wide = GREF(float, own + OWN_SIZE) * narrowed(b, t);

    if (b->near_within > 0.0f && length(gap) < b->near_within) {
        brush.wide *= b->near_to + (1.0f - b->near_to) * length(gap) / b->near_within;
    }

    if (b->fades > 0.0f) {
        brush.alpha = fmaxf(0.0f, fminf(left_over / b->fades, 1.0f));
    }

    if (b->swell_count > 0 && b->swell_step > 0.0f) {
        const int step = (int)(t / b->swell_step);
        const int k = step < b->swell_count ? step : b->swell_count - 1;

        brush.wide *= b->swells[k];
        brush.alpha *= b->swell_alphas[k];
    }

    const float grown =
        b->grows_speed > 0.0f ? fminf(b->grows_from + b->grows_speed * t, 1.0f) : 1.0f;

    if (b->across) {
        sides(way, left, up);
    }

    for (int i = 0; i < b->layer_count; ++i) {
        const openrac_bolt_layer* layer = &b->layers[i];

        start_layer(layer);

        for (int time = 0; time < layer->times; ++time) {
            if (layer->shape == OPENRAC_LAYER_BALL) {
                along(to, layer->whole ? tail : head, way, layer->to);
                draw_ball(&brush, layer, to);
            } else if (layer->shape == OPENRAC_LAYER_PLANE) {
                draw_plane(&brush, layer, head, way, grown);
            } else if (layer->shape == OPENRAC_LAYER_ARC && b->across) {
                along(from, head, left, -half_across(b, t));
                along(to, head, left, half_across(b, t));
                draw_arc(&brush, b, layer, GREF(uint32_t, own + OWN_SEED), from, to);
            } else {
                along(
                    from, layer->whole ? tail : head, way, layer->whole ? 0.0f : layer->from * grown
                );
                along(to, head, way, layer->to * grown);

                if (layer->shape == OPENRAC_LAYER_ARC) {
                    draw_arc(&brush, b, layer, GREF(uint32_t, own + OWN_SEED), from, to);
                } else {
                    draw_strip(&brush, layer, from, to);
                }
            }
        }

        end_layer(layer);
    }
}

/* ---- Flying ---- */

/* What is in its way from `from` to `to`, which is hurt when it `harms`. Returns whether there
 * is something. */
static int trace(gaddr moby, gaddr own, const float from[3], const float to[3], int harms) {
    const gaddr by = GREF(gaddr, moby + MOBY_PARENT);
    const gaddr source = by != 0 && GREF(uint8_t, by + MOBY_STATE) < STATE_DEAD ? by : moby;
    float way[3];

    GFRAME(room, 0x60);

    read3(way, own + OWN_WAY);
    resize(way, PUSH);
    write4(room, from, 1.0f);
    write4(room + 0x10u, to, 1.0f);
    write4(room + 0x50u, way, 0.0f);

    /* The record of a shot's hit (shot_update): of the lightest kind, for anybody. */
    func_004742B0(
        room + 0x20u,
        (int)source,
        GREF(int32_t, own + SHOT_KIND),
        GREF(__int128, room + 0x50u),
        GREF(float, own + SHOT_DAMAGE)
    );
    GREF(uint8_t, room + 0x20u + 0x19u) = 1;
    GREF(int32_t, room + 0x20u + 0x28u) = -1;
    func_004EE000(-1);
    const int hit =
        func_00441088(room, room + 0x10u, LINE_SHOT, by, harms ? (int)(room + 0x20u) : 0);

    func_004EE150();

    return hit;
}

/* Hurts whoever is within its size of `at`. Returns whether there is somebody. */
static int meets(gaddr moby, gaddr own, const openrac_bolt* b, const float at[3]) {
    const gaddr by = GREF(gaddr, moby + MOBY_PARENT);

    GFRAME(room, 0x10);

    write4(room, at, 1.0f);

    if (b->size <= 0.0f || func_00443A38(room, 0, by, 0, b->size) <= 0) {
        return 0;
    }

    func_004742D8(
        by != 0 ? by : moby,
        GREF(__int128, room),
        GREF(int32_t, own + SHOT_KIND),
        b->size,
        GREF(float, own + SHOT_DAMAGE),
        0.0f,
        0,
        1,
        0
    );

    return 1;
}

/* What there is to see where it ends. */
static void end_at(gaddr moby, gaddr own, const openrac_bolt* b, const float at[3], int somebody) {
    float way[3];

    GFRAME(room, 0x20);

    read3(way, own + OWN_WAY);

    Source from = source_of(own, b, at, at, way);

    from.somebody = somebody;
    make_puffs(&b->impact, &from);

    if (b->dome > 0.0f) {
        const uint32_t colour = b->dome_colour[from.side];
        const float rises[3] = {0.0f, 0.0f, b->dome / 3.5f * 8.0f / TICKS};

        write4(room, at, 1.0f);
        write4(room + 0x10u, rises, 0.0f);
        func_00414128(
            b->dome,
            (int)moby,
            room,
            room + 0x10u,
            DOME_TICKS,
            (unsigned char)colour,
            (unsigned char)(colour >> 8),
            (unsigned char)(colour >> 16),
            (unsigned char)(colour >> 24)
        );
    }
}

/* Moves it on by a tick and finds what it meets. Returns whether it has ended. */
static int fly(
    gaddr moby, gaddr own, const openrac_bolt* b, float head[3], float tail[3], const float way[3]
) {
    const int age = GREF(int32_t, own + OWN_AGE);
    const float t = (float)age / TICKS;
    float fast = GREF(float, own + SHOT_SPEED), follows = 0.0f, next[3], gap[3], hit[3];
    int k = 0;

    while (k + 1 < b->speed_count && b->speeds[k].until > 0.0f && t >= b->speeds[k].until) {
        ++k;
    }

    if (b->speed_count > 0) {
        fast = b->speeds[k].head / TICKS;
        follows = b->speeds[k].tail / TICKS;
    }

    if (age > 0) {
        along(head, head, way, fast);
        along(gap, head, tail, -1.0f);

        if (!b->at_joint && dot(gap, way) - follows > b->least) {
            along(tail, tail, way, follows);
        }
    }

    const int harms = !GREF(int32_t, own + OWN_HURT);

    if (b->across) {
        float left[3], up[3], from[3], to[3];
        const float half = half_across(b, t);

        sides(way, left, up);
        along(from, head, left, -half);
        along(to, head, left, half);

        if (harms && half > 0.0f && trace(moby, own, from, to, 1) && GREF(gaddr, HIT_MOBY) != 0) {
            GREF(int32_t, own + OWN_HURT) = 1;
        }
    }

    if (b->through) {
        return 0;
    }

    /* A beam is in the way of whoever walks into it. */
    along(next, head, way, b->stays ? 0.0f : fast);
    const int meets_line = trace(moby, own, b->stays ? tail : head, next, harms);
    const int somebody = meets_line && GREF(gaddr, HIT_MOBY) != 0;

    if (b->stays) {
        GREF(int32_t, own + OWN_TOUCHES) = meets_line;

        if (meets_line) {
            GREF(int32_t, own + OWN_HURT) |= somebody;
            read3(head, HIT_PLACE);
        }

        return 0;
    }

    if (meets_line) {
        read3(hit, HIT_PLACE);
        end_at(moby, own, b, hit, somebody);
        return 1;
    }

    if (meets(moby, own, b, next)) {
        end_at(moby, own, b, next, 1);
        return 1;
    }

    return 0;
}

static int outside(const float at[3]) {
    return at[0] < 2.0f || at[0] > 1021.0f || at[1] < 2.0f || at[1] > 1021.0f || at[2] < 2.0f
           || at[2] > 1021.0f;
}

void rac4_mounted_bolt_update(gaddr moby) {
    const gaddr own = GREF(gaddr, moby + MOBY_SETTINGS);
    const openrac_bolt* b = own != 0 ? bolt_of(own) : NULL;

    float head[3], tail[3], way[3];

    /* One of a mount that is gone since. */
    if (b == NULL) {
        func_0046BDD0(moby);
        return;
    }

    const int age = GREF(int32_t, own + OWN_AGE), is = GREF(int32_t, own + OWN_IS);
    const gaddr of = b->at_joint ? joint_of(own) : 0;

    read3(head, moby + MOBY_POS);
    read3(tail, own + OWN_TAIL);
    read3(way, own + OWN_WAY);

    if (of != 0) {
        GFRAME(room, 0x10);

        func_0046C978(of, GREF(int32_t, own + OWN_JOINT), room);
        read3(tail, room);
    }

    if ((float)age >= lasts(own, b) || outside(head)) {
        if (is == IS_FLYING && b->ends && !outside(head)) {
            end_at(moby, own, b, head, 0);
        }

        func_0046BDD0(moby);
        return;
    }

    if (is == IS_FLYING && fly(moby, own, b, head, tail, way)) {
        func_0046BDD0(moby);
        return;
    }

    write3(moby + MOBY_POS, head);
    write3(own + OWN_TAIL, tail);

    const Source from = source_of(own, b, head, tail, way);

    make_puffs(&b->leaves, &from);

    if (GREF(int32_t, own + OWN_TOUCHES)) {
        make_puffs(&b->touch, &from);
    }

    func_004493E8(DRAW_CALLBACKS, RAC4_BOLT_DRAW, moby);
    GREF(int32_t, own + OWN_AGE) = age + 1;
}

/* ---- What makes them ---- */

static int level_of(gaddr moby) {
    const rac4_noted_moby* noted = rac4_noted(moby);

    return noted != NULL ? noted->level - 1 : -1;
}

static const openrac_creature* creature_of(gaddr moby, int level) {
    openrac_mounted_class of;

    return openrac_game_mounted_class(GREF(int16_t, moby + MOBY_OCLASS), level, &of) ? of.creature
                                                                                     : NULL;
}

/* Which of its colours a creature has: the same for as long as it is there. */
static int tint_of(gaddr moby, const openrac_creature* c) {
    const uint32_t which = (moby >> 4) * 31u + GREF(uint8_t, moby + MOBY_GENERATION) * 17u;

    return c != NULL && c->tints > 1 ? (int)((which * 2654435761u >> 16) % (uint32_t)c->tints) : 0;
}

/* The bolt `index` of an attack of the creature `by`, in its colours. */
static int tinted(gaddr by, int level, int index) {
    return index >= 0 ? index + tint_of(by, creature_of(by, level)) : index;
}

/* Makes a shot into the bolt `index`. */
static const openrac_bolt* dress(
    gaddr shot, int level, int index, int side, int is, const float way[3], float size
) {
    const openrac_bolt* b = openrac_game_bolt(level, index);

    if (shot == 0 || b == NULL) {
        return NULL;
    }

    const gaddr own = GREF(gaddr, shot + MOBY_SETTINGS);
    float at[3];

    read3(at, shot + MOBY_POS);
    write3(own + OWN_TAIL, at);
    write3(own + OWN_WAY, way);
    GREF(int32_t, own + OWN_AGE) = 0;
    GREF(float, own + OWN_SIZE) = size;
    GREF(int32_t, own + OWN_LEVEL) = level;
    GREF(int32_t, own + OWN_BOLT) = index;
    GREF(int32_t, own + OWN_SIDE) = side;
    GREF(gaddr, own + OWN_OF) = 0;
    GREF(int32_t, own + OWN_SEED) = func_00472590(1, 0x3FFFFFFF);
    GREF(int32_t, own + OWN_HURT) = 0;
    GREF(int32_t, own + OWN_TOUCHES) = 0;
    GREF(int32_t, own + OWN_IS) = is;
    GREF(gaddr, shot + MOBY_UPDATE) = RAC4_BOLT_UPDATE;

    return b;
}

static void follow_joint(gaddr shot, gaddr of, int joint) {
    const gaddr own = GREF(gaddr, shot + MOBY_SETTINGS);

    GREF(gaddr, own + OWN_OF) = of;
    GREF(uint32_t, own + OWN_OF_COUNT) = GREF(uint8_t, of + MOBY_GENERATION);
    GREF(int32_t, own + OWN_JOINT) = joint;
}

/* A shot of no harm that stays at `at`. */
static gaddr still_shot(gaddr by, const float at[3], const float way[3]) {
    GFRAME(room, 0x30);

    write4(room, at, 1.0f);
    write4(room + 0x10u, way, 0.0f);
    GREF(uint32_t, room + 0x20u) = 0x80000000u;
    return func_L01_004289F0(
        room, room + 0x10u, (int)by, 1, (int)(room + 0x20u), -1, -1, 1.6f, 0.0f
    );
}

int rac4_mounted_bolt(gaddr shot, gaddr by, gaddr of, int joint, int index, int side) {
    const int level = level_of(by);

    index = tinted(by, level, index);
    const gaddr own = shot != 0 ? GREF(gaddr, shot + MOBY_SETTINGS) : 0;
    const openrac_bolt* b = openrac_game_bolt(level, index);

    float way[3], at[3];

    if (own == 0 || b == NULL) {
        return 0;
    }

    /* The game finds the speed in the shot's own first update, which this one never has. */
    read3(way, own + SHOT_VELOCITY);
    GREF(float, own + SHOT_SPEED) = length(way);
    resize(way, 1.0f);

    if (b->level > 0.0f) {
        const float ground = func_00473FE8(GREF(__int128, shot + MOBY_POS), 0, shot, 1.0f, 3.0f);

        way[2] = 0.0f;
        resize(way, 1.0f);
        GREF(float, shot + MOBY_POS + 8u) =
            ground > 0.0f ? ground + b->level : GREF(float, shot + MOBY_POS + 8u);
    }

    dress(shot, level, index, side, IS_FLYING, way, 1.0f);

    if (b->at_joint) {
        follow_joint(shot, of, joint);
    }

    read3(at, shot + MOBY_POS);

    const Source from = source_of(own, b, at, at, way);

    make_puffs(&b->muzzle, &from);

    if (b->flash >= 0) {
        dress(still_shot(by, at, way), level, b->flash, side, IS_STILL, way, b->flash_size);
    }

    return 1;
}

void rac4_mounted_bolt_spark(
    gaddr by,
    gaddr of,
    int joint,
    const float from[3],
    const float to[3],
    int index,
    int side,
    int first
) {
    const int level = level_of(by);

    index = tinted(by, level, index);

    const openrac_bolt* b = openrac_game_bolt(level, index);
    float way[3], end[3];

    if (b == NULL || (!first && b->layer_count > 0)) {
        return;
    }

    along(way, to, from, -1.0f);
    resize(way, 1.0f);
    along(end, to, way, 0.0f);

    /* One of particles alone is there only while it lasts. */
    if (b->layer_count == 0) {
        Source all =
            {.head = end,
             .tail = from,
             .way = way,
             .share = 1.0f,
             .side = side,
             .age = func_00472590(0, 59)};

        make_puffs(&b->leaves, &all);
        return;
    }

    GFRAME(room, 0x20);

    write4(room, from, 1.0f);
    write4(room + 0x10u, to, 1.0f);
    const int wall = func_00441088(room, room + 0x10u, LINE_GROUND, by, 0);

    if (wall) {
        read3(end, HIT_PLACE);
    }

    const gaddr shot = still_shot(by, end, way);

    if (dress(shot, level, index, side, IS_SPARK, way, 1.0f) == NULL) {
        return;
    }

    write3(GREF(gaddr, shot + MOBY_SETTINGS) + OWN_TAIL, from);
    follow_joint(shot, of, joint);

    if (wall) {
        end_at(shot, GREF(gaddr, shot + MOBY_SETTINGS), b, end, 0);
    }
}

void rac4_mounted_bolt_charge(gaddr by, gaddr of, int joint, int index, int side, int ticks) {
    const int level = level_of(by);
    const openrac_bolt* b = openrac_game_bolt(level, tinted(by, level, index));

    float at[3], way[3];
    GFRAME(room, 0x40);

    if (b == NULL || b->charge.count == 0) {
        return;
    }

    func_0046C880(of, joint, room);
    read3(way, by + MOBY_MATRIX);
    read3(at, room + 0x30u);
    resize(way, 1.0f);

    const Source from =
        {.head = at,
         .tail = at,
         .way = way,
         .side = side,
         .age = ticks,
         .share = b->charges > 0.0f ? fminf((float)ticks / TICKS / b->charges, 1.0f) : 1.0f};

    make_puffs(&b->charge, &from);
}

/* ---- Blades ---- */

/* Where the blades of a creature were, the latest first: both edges of the ribbon they leave. */
#define BLADED 32

typedef struct {
    gaddr moby;
    uint8_t count; /* of its slot */
    uint8_t side, swings;
    int level;
    uint32_t used, age;
    int tint;
    int kept[OPENRAC_CREATURE_BLADES];
    float out[OPENRAC_CREATURE_BLADES]; /* how much of each is, 0 to 1 */
    float was[OPENRAC_CREATURE_BLADES][OPENRAC_BOLT_PLACES][2][3];
} Bladed;

static Bladed s_bladed[BLADED];
static uint32_t s_bladed_clock;

static Bladed* bladed_of(gaddr moby, int make) {
    const uint8_t count = GREF(uint8_t, moby + MOBY_GENERATION);
    Bladed* oldest = &s_bladed[0];

    for (int k = 0; k < BLADED; ++k) {
        if (s_bladed[k].moby == moby && s_bladed[k].count == count) {
            return &s_bladed[k];
        }

        oldest = s_bladed[k].used < oldest->used ? &s_bladed[k] : oldest;
    }

    if (!make) {
        return NULL;
    }

    *oldest = (Bladed){.moby = moby, .count = count};

    return oldest;
}

/* The two ends of a blade that is `out` so much. */
static void blade_ends(
    gaddr moby, const openrac_creature_blade* blade, float out, float from[3], float to[3]
) {
    GFRAME(room, 0x40);

    func_0046C978(moby, blade->from, room);
    read3(from, room);

    if (blade->length != 0.0f) {
        float axis[3];

        func_0046C880(moby, blade->to, room);
        read3(axis, room);
        resize(axis, 1.0f);
        along(to, from, axis, blade->length * out);
        return;
    }

    func_0046C978(moby, blade->to, room);
    read3(to, room);
}

/* Puts a place before those a trail has. */
static void remember(float was[][2][3], int* kept, const float now[2][3]) {
    for (int at = OPENRAC_BOLT_PLACES - 1; at > 0; --at) {
        for (int value = 0; value < 6; ++value) {
            was[at][value / 3][value % 3] = was[at - 1][value / 3][value % 3];
        }
    }

    for (int value = 0; value < 6; ++value) {
        was[0][value / 3][value % 3] = now[value / 3][value % 3];
    }

    *kept = *kept < OPENRAC_BOLT_PLACES ? *kept + 1 : OPENRAC_BOLT_PLACES;
}

/* The place halfway from `from` to `to` on a turn about `middle`. */
static void halfway(float out[3], const float from[3], const float to[3], const float middle[3]) {
    float a[3], b[3], way[3];

    along(a, from, middle, -1.0f);
    along(b, to, middle, -1.0f);
    along(way, a, b, 1.0f);

    if (length(way) < 1e-3f) {
        along(way, a, a, 0.0f);
    }

    resize(way, (length(a) + length(b)) * 0.5f);
    along(out, middle, way, 1.0f);
}

void rac4_mounted_blades(
    gaddr moby, const openrac_creature* c, int side, int fights, int swings
) {
    if (c->blade_count == 0) {
        return;
    }

    Bladed* of = bladed_of(moby, 1);

    of->level = level_of(moby);
    of->tint = tint_of(moby, c);
    of->side = (uint8_t)side;
    of->swings = (uint8_t)swings;
    of->used = ++s_bladed_clock;
    ++of->age;

    for (int k = 0; k < c->blade_count; ++k) {
        const openrac_bolt* b = openrac_game_bolt(of->level, c->blades[k].bolt + of->tint);
        const float draws = c->blades[k].draws * TICKS;

        if (draws <= 0.0f) {
            of->out[k] = 1.0f;
        } else if (fights) {
            of->out[k] = fminf(of->out[k] + 1.0f / draws, 1.0f);
        } else {
            of->out[k] = fmaxf(of->out[k] - 2.0f / draws, 0.0f); /* in twice as fast */
        }

        for (int i = 0; b != NULL && i < b->layer_count; ++i) {
            const openrac_bolt_layer* layer = &b->layers[i];

            float now[2][3];

            if (layer->shape != OPENRAC_LAYER_TRAIL) {
                continue;
            }

            /* One of a swing alone begins with it. */
            if ((layer->swings && !swings) || of->out[k] <= 0.0f) {
                of->kept[k] = 0;
                continue;
            }

            if (layer->edges[0] == layer->edges[1]) {
                blade_ends(moby, &c->blades[k], of->out[k], now[0], now[1]);
            } else {
                float axis[3], at[3];
                GFRAME(room, 0x40);

                func_0046C880(moby, c->blades[k].to, room);
                read3(axis, room);
                read3(at, room + 0x30u);
                resize(axis, 1.0f);
                along(now[0], at, axis, layer->edges[0]);
                along(now[1], at, axis, layer->edges[1]);
            }

            if (layer->between && of->kept[k] > 0) {
                float half[2][3], middle[3];

                read3(middle, moby + MOBY_POS);
                halfway(half[0], of->was[k][0][0], now[0], middle);
                halfway(half[1], of->was[k][0][1], now[1], middle);
                remember(of->was[k], &of->kept[k], half);
            }

            remember(of->was[k], &of->kept[k], now);
        }
    }

    func_004493E8(DRAW_CALLBACKS, RAC4_BLADES_DRAW, moby);
}

static void draw_trail(
    const Brush* brush, const openrac_bolt_layer* layer, const float (*was)[2][3], int kept
) {
    float far[OPENRAC_BOLT_PLACES] = {0.0f}, gap[3];

    /* How far back each place is, along the first edge. */
    for (int k = 1; k < layer->places; ++k) {
        far[k] = far[k - 1];

        if (k < kept) {
            along(gap, was[k][0], was[k - 1][0], -1.0f);
            far[k] += length(gap);
        }
    }

    const float whole = far[layer->places - 1];

    for (int k = 0; k + 1 < layer->places; ++k) {
        float corners[4][3], places[4][2];
        uint32_t colours[4];

        /* Until there are so many the rest are at the last. */
        for (int end = 0; end < 2; ++end) {
            const int at = k + end < kept ? k + end : kept - 1;
            const float back = whole > 0.0f ? far[k + end] / whole : 0.0f;
            const float age =
                layer->repeats > 0.0f ? back : (float)(k + end) / (float)(layer->places - 1);

            const uint32_t colour = tint(
                layer,
                mix(layer->colour[brush->side][0], layer->colour[brush->side][1], age),
                brush->alpha
            );

            for (int edge = 0; edge < 2; ++edge) {
                along(corners[end * 2 + edge], was[at][edge], was[at][edge], 0.0f);
                places[end * 2 + edge][0] =
                    layer->repeats > 0.0f ? (1.0f - back) * layer->repeats : 0.5f;
                places[end * 2 + edge][1] = (float)edge;
                colours[end * 2 + edge] = colour;
            }
        }

        send(brush, corners, places, colours, layer->turned);
    }
}

void rac4_mounted_blades_draw(gaddr moby) {
    const Bladed* of = bladed_of(moby, 0);
    const openrac_creature* c = of != NULL ? creature_of(moby, of->level) : NULL;
    Brush brush;

    GFRAME(room, ROOM_SIZE);

    if (c == NULL || GREF(uint8_t, moby + MOBY_STATE) >= STATE_DEAD) {
        return;
    }

    begin_brush(&brush, room, (float)of->age / TICKS, of->side);
    brush.alpha = fminf((float)GREF(uint8_t, moby + MOBY_OPACITY) / 128.0f, 1.0f);

    for (int k = 0; k < c->blade_count; ++k) {
        const openrac_bolt* b = openrac_game_bolt(of->level, c->blades[k].bolt + of->tint);

        float from[3], to[3];

        if (of->out[k] <= 0.0f) {
            continue;
        }

        blade_ends(moby, &c->blades[k], of->out[k], from, to);

        for (int i = 0; b != NULL && i < b->layer_count; ++i) {
            const openrac_bolt_layer* layer = &b->layers[i];

            start_layer(layer);

            if (layer->shape != OPENRAC_LAYER_TRAIL) {
                draw_strip(&brush, layer, from, to);
            } else if (of->kept[k] > 1 && (of->swings || !layer->swings)) {
                draw_trail(&brush, layer, of->was[k], of->kept[k]);
            }

            end_layer(layer);
        }
    }
}
