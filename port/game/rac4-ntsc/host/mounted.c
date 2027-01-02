/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: a creature of a mounted game (docs/port/DMOD.md). What is its own is data
 * (openrac/mounts.h); how it looks about, walks, is hit and dies is the game's code for its own
 * creatures, called as they call it. Written after the creature of class 0x23FF, whose update has the
 * same order: the hit, the targets, what it does, its movement.
 *
 * It has the settings the game's creatures have, a header that names records, at the places that one's
 * are. What only this file reads follows them. */
#include <math.h>
#include <string.h>

#include "foreign_class.h"
#include "openrac/mounts.h"
#include "rac4_game.h"

/* moby_init_motion_vars, moby_update_bounds, moby_delete, moby_set_state, moby_get_jump_state,
 * moby_compute_anim_time, rand_int and rand_range. */
int func_00484098(gaddr moby);
void func_004706F0(gaddr moby);
void func_0046BDD0(gaddr moby);
void func_00473A88(gaddr moby, unsigned char state, int stage);
unsigned char func_00483368(gaddr moby);
float func_0046C060(gaddr moby);
int func_00472590(int least, int most);
float func_004725D8(float least, float most);
/* moby_set_far_drawing (its shadow), moby_handle_hit, frame_queue_push (it can be a target) and
 * target_list_update. */
int func_L01_00593D50(gaddr moby, float range, float ground, float scale);
int func_L01_005AE158(gaddr moby);
void func_L00_005F15B8(int moby);
gaddr func_L01_005A1B38(gaddr moby);
/* moby_start_action, moby_stop_action, moby_motion_update, moby_update_tint, moby_mover_update,
 * moby_joint_world_position, moby_damage_sphere and collision_ground_height. */
int func_00480FB8(int moby, int action, gaddr told, int lock, int every_frame, int at_once, float frame);
int func_00481100(gaddr moby, int action, int lock);
int func_00486E68(gaddr moby);
void func_004771B0(gaddr moby, gaddr tint);
int func_0047F8A0(gaddr moby, __int128 goal, int mode, float speed, float yaw);
void func_0046C978(gaddr moby, int joint, gaddr out);
int func_004742D8(
    gaddr moby, __int128 at, int flags, float radius, float damage, float push, int first, int second,
    int mask
);
float func_00473FE8(__int128 at, int flags, gaddr moby, float above, float below);

enum {
    MOBY_POS = 0x10,
    MOBY_STATE = 0x20,
    MOBY_DRAW_DISTANCE = 0x32,
    MOBY_MODE = 0x34,
    MOBY_SCALE = 0x70,
    MOBY_UPDATE = 0xA8,
    MOBY_SETTINGS = 0xAC
};

#define MODE_HEADER 0x20u

/* Its states. The last is the one a death leaves it in (moby_set_death_state). */
enum { STATE_ROAMS = 1, STATE_FIGHTS = 3, STATE_GONE = 10 };

/* Where the records are in the settings, and the words of the header that name them. */
enum {
    AT_TARGET = 0x050,
    AT_SHAPE = 0x0E0,
    AT_MOTION = 0x0F0,
    AT_REACTION = 0x2A0,
    AT_DAMAGE = 0x348,
    AT_TINT = 0x430,
    AT_OWN = 0x500,
    HEADER_DAMAGE = 0x00,
    HEADER_TARGET = 0x0C,
    HEADER_REACTION = 0x10,
    HEADER_MOTION = 0x1C,
    HEADER_SHAPE = 0x28,
    HEADER_TINT = 0x34
};

/* Its own: the place it is about, where it goes, the ticks to its next idea and to its next attack, the
 * attack it is in, whether that has hit, and whether it is at the action after it. */
enum {
    OWN_HOME = AT_OWN,
    OWN_GOAL = AT_OWN + 0x10,
    OWN_WAIT = AT_OWN + 0x20,
    OWN_REST = AT_OWN + 0x24,
    OWN_ATTACK = AT_OWN + 0x28,
    OWN_HIT = AT_OWN + 0x2C,
    OWN_AFTER = AT_OWN + 0x30,
    OWN_JOINT = AT_OWN + 0x40
};

/* In the target record (Query in target_list_update): where the one it is after is, who it is, and the
 * flags of those it looks for. */
enum { TARGET_AT = 0x00, TARGET_CHOSEN = 0x10, TARGET_KINDS = 0x1A, TARGET_HURTS = 0x1C };

/* In the motion record: what the mover says of its way, and the action it is at. */
enum {
    MOTION_STATE = 0x04,
    MOTION_ACTION = 0x33,
    MOTION_FACING = 0xD4,
    MOTION_GROUND = 0xE4
};

#define WAY_ENDS 0x4u    /* it is there */
#define WAY_BLOCKED 0x200u /* or cannot go on */

#define FLAGS_ENEMY 8
#define FLAGS_HEROS 7
#define HURTS_ENEMIES 0x1000u
/* What kind of hit one on a hero is, and one on whoever is none. */
#define HIT_ON_HERO 1
#define HIT_ON_OTHERS 0x800

#define TICKS 60.0f
#define PI 3.14159265f
/* How far from its place it walks about, and the ticks between two attacks. */
#define ROAMS 6.0f
#define REST_LEAST 20
#define REST_MOST 50

static float clamp_angle(float a) {
    while (a > PI) {
        a -= 2.0f * PI;
    }

    while (a < -PI) {
        a += 2.0f * PI;
    }

    return a;
}

/* Returns the direction from `moby` to `to`, and how far that is over the ground. */
static float way_to(gaddr moby, gaddr to, float* far) {
    const float x = GREF(float, to) - GREF(float, moby + MOBY_POS);
    const float y = GREF(float, to + 4u) - GREF(float, moby + MOBY_POS + 4u);

    *far = sqrtf(x * x + y * y);
    return atan2f(y, x);
}

/* Counts the ticks at `at` down. Returns whether there are none left. */
static int tick(gaddr at) {
    if (GREF(int32_t, at) > 0) {
        --GREF(int32_t, at);
    }

    return GREF(int32_t, at) == 0;
}

static int action_of(gaddr settings) { return GREF(uint8_t, settings + AT_MOTION + MOTION_ACTION); }

/* Returns the attack it is in. */
static const openrac_creature_attack* attack_of(const openrac_creature* c, gaddr settings) {
    const uint32_t k = GREF(uint32_t, settings + OWN_ATTACK);

    return k < (uint32_t)c->attack_count ? &c->attacks[k] : NULL;
}

/* ---- Its settings ---- */

/* The records as a level's file has them for a creature of class 0x23FF, and as its code then sets
 * them. */
static void set_target(gaddr at, const openrac_creature* c) {
    GREF(int16_t, at + TARGET_KINDS) = FLAGS_HEROS;
    GREF(uint16_t, at + TARGET_HURTS) = 0x0F;
    GREF(int32_t, at + 0x24u) = -1; /* it waits for no hit */
    GREF(int32_t, at + 0x30u) = -1; /* no zone: everywhere */
    GREF(float, at + 0x34u) = c->sight;
    GREF(float, at + 0x38u) = c->sight_height;
    GREF(uint8_t, at + 0x3Eu) = 20; /* ticks from one look to the next */
    GREF(uint8_t, at + 0x40u) = 1;
    GREF(float, at + 0x44u) = c->height; /* its eyes */
    GREF(float, at + 0x48u) = 30.0f;
    GREF(float, at + 0x4Cu) = 10.0f; /* how well it is to see one, of 100 */
}

static void set_motion(gaddr at, const openrac_creature* c) {
    const float speed = c->speed / TICKS;
    const float gain = c->acceleration / (TICKS * TICKS);

    GREF(float, at + 0x10u) = c->step;
    GREF(float, at + 0x14u) = c->drop;
    GREF(float, at + 0x2Cu) = 0.5f;
    GREF(int32_t, at + 0x48u) = -1; /* no path */
    GREF(int32_t, at + 0x74u) = -1;
    GREF(float, at + 0x68u) = 1.0f;
    GREF(float, at + 0x78u) = c->radius;
    /* It is there this near, slows down from here, and runs from there on. */
    GREF(float, at + 0x90u) = 0.1f;
    GREF(float, at + 0x94u) = 0.8f;
    GREF(float, at + 0x98u) = 1.5f;
    GREF(float, at + 0x9Cu) = speed * 0.6f;
    GREF(float, at + 0xA0u) = speed;
    GREF(float, at + 0xA4u) = speed;
    GREF(float, at + 0xA8u) = speed;
    GREF(float, at + 0xB0u) = gain;
    GREF(float, at + 0xB4u) = gain;
    GREF(float, at + 0xC0u) = c->turn_acceleration / (TICKS * TICKS);
    GREF(float, at + 0xC4u) = c->turn_acceleration / (TICKS * TICKS);
    GREF(float, at + 0xC8u) = c->turn / TICKS;
    GREF(float, at + 0x110u) = 0.8f;
}

static void set_reaction(gaddr at) {
    GREF(uint8_t, at + 0x11u) = 1;
    GREF(uint8_t, at + 0x15u) = STATE_GONE; /* what a death leaves it in */
    GREF(uint8_t, at + 0x16u) = 0xFF;
    GREF(uint8_t, at + 0x17u) = 0xFF;
    GREF(float, at + 0x20u) = 0.2f;
    GREF(float, at + 0x24u) = 0.75f;
    GREF(float, at + 0x28u) = -10000.0f; /* under this it is dead: a level's floor is anywhere */
    GREF(float, at + 0x2Cu) = 0.3f;
    GREF(int32_t, at + 0x30u) = 0x281A; /* the grounds that kill it */
    GREF(float, at + 0x3Cu) = 0.1f;
    GREF(int32_t, at + 0x44u) = -1;
    GREF(int32_t, at + 0x48u) = 1; /* it fades when it is dead */
    GREF(int16_t, at + 0x4Cu) = -1;
    GREF(int16_t, at + 0x4Eu) = -1;
    GREF(int16_t, at + 0x5Eu) = -1;
}

static void set_damage(gaddr at, const openrac_creature* c) {
    GREF(float, at) = c->health;
    GREF(int32_t, at + 0x04u) = (int32_t)c->health;
    GREF(uint32_t, at + 0x08u) = 0x01010101u;
    GREF(float, at + 0x14u) = 0.5f;
    GREF(int16_t, at + 0x2Cu) = FLAGS_ENEMY;
    GREF(uint8_t, at + 0x30u) = 20; /* what it gives who kills it */
    GREF(uint8_t, at + 0x32u) = 14;
    GREF(uint8_t, at + 0x33u) = 0xFF;
    GREF(uint8_t, at + 0x36u) = 1;
    GREF(uint8_t, at + 0x3Du) = 0xFF;
    GREF(uint8_t, at + 0x42u) = 1;
    GREF(uint8_t, at + 0x43u) = 0xFF;
    GREF(uint8_t, at + 0x48u) = 10;
    GREF(int32_t, at + 0x74u) = -1;
    GREF(int32_t, at + 0x78u) = 0x038BBFF0; /* the kinds of hits that count: all but those on heroes */
}

void rac4_mounted_start(gaddr moby, const openrac_creature* c) {
    const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS);

    GREF(gaddr, settings + HEADER_DAMAGE) = settings + AT_DAMAGE;
    GREF(gaddr, settings + HEADER_TARGET) = settings + AT_TARGET;
    GREF(gaddr, settings + HEADER_REACTION) = settings + AT_REACTION;
    GREF(gaddr, settings + HEADER_MOTION) = settings + AT_MOTION;
    GREF(gaddr, settings + HEADER_SHAPE) = settings + AT_SHAPE;
    GREF(gaddr, settings + HEADER_TINT) = settings + AT_TINT;
    GREF(uint16_t, moby + MOBY_MODE) |= MODE_HEADER;
    GREF(float, settings + AT_SHAPE + 0x04u) = 1.5f;
    GREF(int32_t, settings + AT_SHAPE + 0x08u) = 4;
    set_target(settings + AT_TARGET, c);
    set_reaction(settings + AT_REACTION);
    set_damage(settings + AT_DAMAGE, c);

    GREF(float, moby + MOBY_SCALE) *= func_004725D8(c->scale[0], c->scale[1]);
    func_004706F0(moby);
    func_00484098(moby);
    set_motion(settings + AT_MOTION, c);
    GREF(__int128, settings + OWN_HOME) = GREF(__int128, moby + MOBY_POS);
    GREF(__int128, settings + OWN_GOAL) = GREF(__int128, moby + MOBY_POS);
    GREF(int32_t, settings + OWN_WAIT) = func_00472590(30, 120);
    func_00473A88(moby, STATE_ROAMS, -1);
}

/* ---- What it does ---- */

static void stand(gaddr moby, float yaw) {
    func_0047F8A0(moby, GREF(__int128, moby + MOBY_POS), 0, 0.0f, yaw);
}

static void walk(gaddr moby, gaddr to, float speed) {
    float far;
    const float yaw = way_to(moby, to, &far);

    func_0047F8A0(moby, GREF(__int128, to), 0, speed / TICKS, yaw);
}

/* Goes back from where it faces. */
static void back_off(gaddr moby, float speed, float yaw) {
    union {
        __int128 all;
        float at[4];
    } goal = {GREF(__int128, moby + MOBY_POS)};

    goal.at[0] -= cosf(yaw) * 3.0f;
    goal.at[1] -= sinf(yaw) * 3.0f;
    func_0047F8A0(moby, goal.all, 0, speed / TICKS, yaw);
}

/* Hurts whoever is at the joint of the attack. */
static void strike(gaddr moby, gaddr settings, const openrac_creature_attack* attack) {
    const int hurts = GREF(uint16_t, settings + AT_TARGET + TARGET_HURTS);
    const gaddr joint = settings + OWN_JOINT;

    func_0046C978(moby, attack->joint, joint);

    if (func_004742D8(
            moby, GREF(__int128, joint), (hurts & HURTS_ENEMIES) != 0 ? HIT_ON_OTHERS : HIT_ON_HERO,
            attack->radius, attack->damage, attack->push, 0, 1, 0
        )
        > 0) {
        GREF(int32_t, settings + OWN_HIT) = 1;
    }
}

/* What moby_update_action tells of the action a creature is at: 1 each frame, 4 as it ends. */
enum { TOLD_FRAME = 1, TOLD_END = 4 };

static const openrac_creature* creature_of(gaddr moby) {
    openrac_mounted_class of;
    const rac4_noted_moby* noted = rac4_noted(moby);

    return noted != NULL
                   && openrac_game_mounted_class(
                       GREF(int16_t, moby + MOBY_OCLASS), noted->level - 1, &of
                   )
               ? of.creature
               : NULL;
}

int rac4_mounted_act(gaddr moby, int told) {
    const openrac_creature* c = creature_of(moby);
    const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS);
    const openrac_creature_attack* attack = c != NULL ? attack_of(c, settings) : NULL;

    if (attack == NULL) {
        return 1;
    }

    const int after = GREF(int32_t, settings + OWN_AFTER);
    const float facing = GREF(float, settings + AT_MOTION + MOTION_FACING);

    if (told == TOLD_FRAME && after) {
        back_off(moby, attack->back, facing);
    } else if (told == TOLD_FRAME) {
        const float time = func_0046C060(moby);
        float far, yaw = facing;

        /* It follows its target with its eyes until it hurts. */
        if (time < attack->from && GREF(gaddr, settings + AT_TARGET + TARGET_CHOSEN) != 0) {
            yaw = way_to(moby, settings + AT_TARGET + TARGET_AT, &far);
        }

        stand(moby, yaw);

        if (time >= attack->from && time <= attack->to && !GREF(int32_t, settings + OWN_HIT)) {
            strike(moby, settings, attack);
        }
    } else if (told == TOLD_END && !after && attack->then != 0) {
        GREF(int32_t, settings + OWN_AFTER) = 1;
        func_00480FB8((int)moby, attack->then, RAC4_MOUNTED_ACT, 0, 1, 0, 0.0f);
    }

    return 1;
}

/* Starts the first attack its target is in reach of. Returns whether there is one. */
static int attacks(gaddr moby, gaddr settings, const openrac_creature* c) {
    const gaddr at = settings + AT_TARGET + TARGET_AT;
    const float up = GREF(float, at + 8u) - GREF(float, moby + MOBY_POS + 8u);
    float far;
    const float yaw = way_to(moby, at, &far);
    const float off = fabsf(clamp_angle(yaw - GREF(float, settings + AT_MOTION + MOTION_FACING)));

    for (int k = 0; k < c->attack_count; ++k) {
        const openrac_creature_attack* attack = &c->attacks[k];

        if (far > attack->reach || off > attack->angle || fabsf(up) > 2.0f * c->height + attack->reach) {
            continue;
        }

        GREF(int32_t, settings + OWN_ATTACK) = k;
        GREF(int32_t, settings + OWN_HIT) = 0;
        GREF(int32_t, settings + OWN_AFTER) = 0;
        GREF(int32_t, settings + OWN_REST) = func_00472590(REST_LEAST, REST_MOST);
        return func_00480FB8((int)moby, attack->action, RAC4_MOUNTED_ACT, 0, 1, 0, 0.0f);
    }

    return 0;
}

static void fight(gaddr moby, gaddr settings, const openrac_creature* c) {
    const gaddr at = settings + AT_TARGET + TARGET_AT;
    float far, near = 1.0f;

    /* An attack moves it by itself (rac4_mounted_act). */
    if (action_of(settings) != 0) {
        return;
    }

    if (tick(settings + OWN_REST) && attacks(moby, settings, c)) {
        return;
    }

    for (int k = 0; k < c->attack_count; ++k) {
        near = k == 0 || c->attacks[k].reach < near ? c->attacks[k].reach : near;
    }

    const float yaw = way_to(moby, at, &far);

    /* It stands before its target while it cannot attack yet. */
    if (far < near * 0.8f) {
        stand(moby, yaw);
    } else {
        walk(moby, at, c->speed);
    }
}

/* Goes somewhere about its place, and does something there. */
static void roam(gaddr moby, gaddr settings, const openrac_creature* c) {
    const uint32_t way = GREF(uint32_t, settings + AT_MOTION + MOTION_STATE);
    const gaddr goal = settings + OWN_GOAL;
    const int next = tick(settings + OWN_WAIT);

    if (action_of(settings) != 0) {
        stand(moby, GREF(float, settings + AT_MOTION + MOTION_FACING));
        return;
    }

    if (next && (way & (WAY_ENDS | WAY_BLOCKED)) == 0) {
        /* It took too long. */
        GREF(__int128, goal) = GREF(__int128, moby + MOBY_POS);
    } else if (next) {
        const float turn = func_004725D8(-PI, PI), far = func_004725D8(1.0f, ROAMS);

        GREF(__int128, goal) = GREF(__int128, settings + OWN_HOME);
        GREF(float, goal) += cosf(turn) * far;
        GREF(float, goal + 4u) += sinf(turn) * far;
        GREF(float, goal + 8u) = func_00473FE8(GREF(__int128, goal), 0, moby, 2.0f, 16.0f);

        if (c->fidget_count > 0) {
            func_00480FB8(
                (int)moby, c->fidgets[func_00472590(0, c->fidget_count - 1)], 0, 0, 0, 0, 0.0f
            );
        }
    } else {
        walk(moby, goal, c->speed * 0.5f);
        return;
    }

    GREF(int32_t, settings + OWN_WAIT) = func_00472590(120, 360);
    stand(moby, GREF(float, settings + AT_MOTION + MOTION_FACING));
}

void rac4_mounted_update(gaddr moby) {
    const openrac_creature* c = creature_of(moby);
    const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS);

    /* One of a mount that is gone since. */
    if (c == NULL || settings == 0) {
        return;
    }

    if (GREF(uint8_t, moby + MOBY_STATE) == STATE_GONE) {
        func_0046BDD0(moby);
        return;
    }

    func_L01_00593D50(moby, 32.0f, -1.0f, 0.0f);
    func_L01_005AE158(moby);
    func_L00_005F15B8((int)moby);
    func_L01_005A1B38(moby);

    const int sees = GREF(gaddr, settings + AT_TARGET + TARGET_CHOSEN) != 0;
    const int state = GREF(uint8_t, moby + MOBY_STATE);

    /* A hit throws it, and then it does nothing by itself. */
    if (!func_00483368(moby)) {
        if (sees && state == STATE_ROAMS) {
            func_00481100(moby, action_of(settings), 0);
            func_00473A88(moby, STATE_FIGHTS, -1);
        } else if (!sees && state == STATE_FIGHTS && action_of(settings) == 0) {
            GREF(__int128, settings + OWN_HOME) = GREF(__int128, moby + MOBY_POS);
            GREF(__int128, settings + OWN_GOAL) = GREF(__int128, moby + MOBY_POS);
            func_00473A88(moby, STATE_ROAMS, -1);
        }

        if (GREF(uint8_t, moby + MOBY_STATE) == STATE_FIGHTS) {
            fight(moby, settings, c);
        } else if (GREF(uint8_t, moby + MOBY_STATE) == STATE_ROAMS) {
            roam(moby, settings, c);
        }
    }

    func_00486E68(moby);
    func_004771B0(moby, 0);
    func_L01_00593D50(
        moby, (float)GREF(int16_t, moby + MOBY_DRAW_DISTANCE),
        GREF(float, settings + AT_MOTION + MOTION_GROUND), 0.0f
    );
}
