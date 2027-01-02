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
#include "siege.h"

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
/* moby_spawn, moby_attach_to_joint, moby_joint_world_matrix, coll_test_line and shot_path_is_clear (of
 * those on its own side). */
gaddr func_0046B930(int oclass, int settings_size);
/* moby_set_anim, moby_step_anim_layers and moby_recenter_bounds. */
void func_00473868(gaddr moby, int sequence, int blend, float frame);
void func_0046E470(gaddr moby);
void func_00470870(gaddr moby);
void func_00479820(gaddr owner, gaddr held, int joint, int flags);
void func_0046C880(gaddr moby, int joint, gaddr out);
int func_00441088(gaddr from, gaddr to, int what, gaddr skip, int extra);
int func_L01_005A2B28(gaddr moby, __int128 to, float speed, float radius);
/* shot_spawn, shot_set_kind, shot_set_color, shot_set_life, shot_set_flags and flash_spawn. */
gaddr func_L01_004289F0(
    gaddr at, gaddr velocity, int owner, int side, int color, int player, int mask, float test_length,
    float damage
);
void func_L01_00428BB0(gaddr shot, int kind);
void func_L01_00428BE0(gaddr shot, int color);
void func_L01_00428BF0(gaddr shot, short life);
void func_L01_00428C00(gaddr shot, int flags);
gaddr func_L01_00441588(
    gaddr owner, __int128 at, gaddr direction, int joint, unsigned int color, unsigned int end_color,
    float length, float size, float duration
);

enum {
    MOBY_POS = 0x10,
    MOBY_STATE = 0x20,
    MOBY_OPACITY = 0x23,
    MOBY_CLASS_DATA = 0x24,
    MOBY_DRAW_DISTANCE = 0x32,
    MOBY_MODE = 0x34,
    MOBY_PALETTE = 0x36,
    MOBY_SEQUENCE = 0x40,
    MOBY_FRAME = 0x44,
    MOBY_PLAYS = 0x54,
    MOBY_PLAYED = 0x55, /* what the last step of its sequence did */
    MOBY_SCALE = 0x70,
    MOBY_PARTS = 0x74, /* those of its model that are drawn beside its mesh, a bit for each */
    MOBY_COLLISION = 0x98,
    MOBY_UPDATE = 0xA8,
    MOBY_SETTINGS = 0xAC,
    MOBY_MATRIX = 0xC0
};

#define MODE_HEADER 0x20u
#define PALETTE_SHIFT 11 /* of MOBY_PALETTE: which one, and the bit that says it has one */
#define PALETTE_BITS 0x7800u
#define PALETTE_SET 0x8000u
#define STATE_DEAD 0x80u /* and over: a dead or free moby */
#define SEQUENCE_FRAMES 0x10u /* in a sequence: how many it has */
#define PLAYED_THROUGH 2u     /* in MOBY_PLAYED: it went past the end, and starts over */
#define UPPER_BLEND 6         /* the ticks an upper half takes from one sequence to the next */
#define CLASS_SCALE 0x24u /* in its class's data: its size */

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
 * attack it is in, whether that has hit, which of its actions it is at (PHASE_*), how many of its shots are
 * fired, what it holds, how many times its class's size it is, and whether something is in the way of its
 * shots. The rest is room for what the game takes by address: a joint's matrix, a shot's velocity, a
 * colour, a line, where the joint that hurts was the tick before, and how many times its action has played.
 * Then: what its upper half does by itself (ABOVE_*), where that looks, whether it runs to its goal, whether it is
 * in a leap, how high that began, for how many ticks it has loaded what it attacks with, how fast it leaps,
 * for how many ticks it has been dying, and its way through the air when another let it out, which is over
 * when the last of its four numbers is 0. Then: whose turn it is of the attacks that take turns, for how many
 * ticks that could not be made, and how often each attack was that is made as it loses health, a byte for each.
 * Last: how far each thing it holds has turned, and those it holds beside the first. */
enum {
    OWN_HOME = AT_OWN,
    OWN_GOAL = AT_OWN + 0x10,
    OWN_WAIT = AT_OWN + 0x20,
    OWN_REST = AT_OWN + 0x24,
    OWN_ATTACK = AT_OWN + 0x28,
    OWN_HIT = AT_OWN + 0x2C,
    OWN_PHASE = AT_OWN + 0x30,
    OWN_FIRED = AT_OWN + 0x34,
    OWN_HELD = AT_OWN + 0x38,
    OWN_SIZE = AT_OWN + 0x3C,
    OWN_JOINT = AT_OWN + 0x40,
    OWN_VELOCITY = AT_OWN + 0x80,
    OWN_COLOUR = AT_OWN + 0x90,
    OWN_BLOCKED = AT_OWN + 0x94,
    OWN_LINE = AT_OWN + 0xA0,
    OWN_SWING = AT_OWN + 0xC0,
    OWN_REPEATED = AT_OWN + 0xD0,
    OWN_ABOVE = AT_OWN + 0xD4,
    OWN_LOOKS = AT_OWN + 0xD8,
    OWN_RUNS = AT_OWN + 0xDC,
    OWN_LEAPS = AT_OWN + 0xE0,
    OWN_LEAPT_FROM = AT_OWN + 0xE4,
    OWN_LOADS = AT_OWN + 0xE8,
    OWN_LEAP_SPEED = AT_OWN + 0xEC,
    OWN_DYING = AT_OWN + 0xF0,
    OWN_THROWN = AT_OWN + 0x100,
    OWN_TURN = AT_OWN + 0x110,
    OWN_TURN_WAITS = AT_OWN + 0x114,
    OWN_MARKS = AT_OWN + 0x118,
    OWN_TURNED = OWN_MARKS + OPENRAC_CREATURE_ATTACKS,
    OWN_ALSO = OWN_TURNED + OPENRAC_CREATURE_HELD * 4
};

/* What it does on its way from place to place (OWN_RUNS): nothing of it, runs, or is there and is to attack. */
enum { RUNS_NOT, RUNS_ON, RUNS_THERE };

/* The actions of an attack. */
enum { PHASE_ATTACK, PHASE_AFTER, PHASE_BEFORE, PHASE_TAUNT, PHASE_NOTICES, PHASE_JUMPS };

/* What its upper half does, while its legs go on. */
enum { ABOVE_NOTHING, ABOVE_ATTACKS, ABOVE_AFTER };

/* In the target record (Query in target_list_update): where the one it is after is, who it is, and the
 * flags of those it looks for. */
enum { TARGET_AT = 0x00, TARGET_CHOSEN = 0x10, TARGET_KINDS = 0x1A, TARGET_HURTS = 0x1C };

/* In the reaction record: for how many ticks it has lain still, where it is in its throw, and the frame it is
 * highest on, under 0 for one that does not go up and down. */
enum { REACTION_STILL = 0x10, REACTION_PHASE = 0x14, REACTION_HIGHEST = 0x50, REACTION_LANDED = 2 };

/* In the motion record: what the mover says of its way, and the action it is at. */
enum {
    MOTION_FLAGS = 0x00,
    MOTION_STATE = 0x04,
    MOTION_WALKS = 0x30,
    MOTION_ACTION = 0x33,
    MOTION_TOP_SPEED = 0xA0, /* of a walk, and of a flight */
    MOTION_TOP_FLIGHT = 0xAC,
    MOTION_GAIN = 0xB0,
    MOTION_FACING = 0xD4,
    MOTION_GROUND = 0xE4,
    MOTION_VELOCITY = 0x120
};

#define WAY_ENDS 0x4u    /* it is there */
#define WAY_BLOCKED 0x200u /* or cannot go on */
#define WAY_MOVES_ALOFT 0x10000u /* one that flies has its walks too, and not only where it stands */
#define FLAG_LEANS 0x40000u

#define DAMAGE_FLAGS 0x2Cu /* in the damage record: who it is, FLAGS_* */
#define FLAGS_ENEMY 8
#define FLAGS_HEROS 7
#define HURTS_ENEMIES 0x1000u
/* What kind of hit one on a hero is, and one on whoever is none. */
#define HIT_ON_HERO 1
#define HIT_ON_OTHERS 0x800

#define TICKS 60.0f
#define PI 3.14159265f
/* How far from its place it walks about. */
#define ROAMS 6.0f
#define ROAMS_ABOUT 12.0f /* one that runs about */
/* How much of what is left its upper half turns in a tick, and how far round whom it fights, in radians,
 * the next place is at the most that it runs to. */
#define LOOKS_ROUND 0.15f
#define CIRCLES_ROUND 1.3f
#define CIRCLES_TRIES 6
#define TURN_DUE 180     /* the ticks the attack whose turn it is may be out of reach until the next has it */
#define ATTACK_DUE 90    /* the ticks it waits at a place for the chance of an attack */
#define CIRCLES_LEAST 3.0f /* no nearer, or it is not worth it */
#define RUNS_LONGEST 240 /* ticks */
#define SENT_NEAR 0.6f   /* so near where it was sent it is there */
#define DYING_LONGEST 480
#define FALLS 25.0f /* how much faster in a second, one that another let out */
/* Past this far from straight ahead a shot goes where the muzzle points and not to its target. */
#define TURNED_AWAY 1.05f
#define LINE_GROUND 2 /* coll_test_line: the level, and no moby */
#define LOOKS_DOWN 64.0f
#define FLIES_AHEAD 4.0f
#define ZAP_SPARKS 14
#define ZAP_STRAYS 0.12f

typedef union {
    __int128 all;
    float at[4];
} place;

static const openrac_creature* creature_of(gaddr moby);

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
/* Who a player goes about as (rac4_mounted_drive), what the pad says, for how many ticks that holds yet, and for
 * how many it has been in a jump. */
#define DRIVE_HOLDS 4
#define DRIVE_RUNS 0.6f     /* how far the stick is over when it runs, and does not walk */
#define DRIVE_AHEAD 14.0f   /* where it aims with nobody there */
#define DRIVE_AIMS 0.9f     /* how far from where the player looks it finds whom to attack, in radians */
#define DRIVE_JUMPS 2.5f    /* how high, and for how many frames */
#define DRIVE_JUMP_LASTS 22.0f
#define DRIVE_LOWEST 0.5f   /* how near the ground one that flies goes */
#define DRIVE_GAIN 12.0f    /* how fast it gets its speed up or down, a second */

static struct {
    gaddr moby;
    float walk[2], yaw, climb;
    int attack, jumps; /* what it is to start: -1 for no attack */
    int holds, jump;
    int kept;          /* whether it keeps to a height of the player's: `high` */
    float high, rises;
} s_driven;

static int driven(gaddr moby) { return s_driven.holds > 0 && s_driven.moby == moby; }

/* Whether it has somewhere to turn to in its attack: TARGET_AT. */
static int has_target(gaddr moby, gaddr settings) {
    return GREF(gaddr, settings + AT_TARGET + TARGET_CHOSEN) != 0 || driven(moby);
}

static int tick(gaddr at) {
    if (GREF(int32_t, at) > 0) {
        --GREF(int32_t, at);
    }

    return GREF(int32_t, at) == 0;
}

/* Where it looks with what it attacks with: its upper half turns by itself. */
static float looks(gaddr settings, const openrac_creature_attack* attack) {
    return GREF(float, attack->above >= 0 ? settings + OWN_LOOKS : settings + AT_MOTION + MOTION_FACING);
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

static float top_speed(const openrac_creature* c) {
    return c->flies ? fmaxf(c->speed, c->rises) : c->speed;
}

static void set_motion(gaddr at, const openrac_creature* c) {
    const float speed = top_speed(c) / TICKS;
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
    GREF(float, at + MOTION_TOP_FLIGHT) = speed;

    if (c->flies) {
        GREF(uint8_t, at + MOTION_WALKS) = 0;
        GREF(uint32_t, at + MOTION_STATE) |= WAY_MOVES_ALOFT;
        GREF(float, at + 0x2Cu) = c->leans;
        GREF(uint32_t, at + MOTION_FLAGS) |= c->leans > 0.0f ? FLAG_LEANS : 0u;
    }
}

static void set_reaction(gaddr at, const openrac_creature* c) {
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
    GREF(int32_t, at + 0x48u) = c->dies;
    GREF(int16_t, at + 0x4Cu) = -1;
    GREF(int16_t, at + 0x4Eu) = -1;
    GREF(int16_t, at + 0x5Eu) = -1;
}

static void set_damage(gaddr at, const openrac_creature* c) {
    GREF(float, at) = c->health;
    GREF(int32_t, at + 0x04u) = (int32_t)c->health;
    GREF(uint32_t, at + 0x08u) = 0x01010101u;
    GREF(float, at + 0x14u) = 0.5f;
    GREF(int16_t, at + DAMAGE_FLAGS) = FLAGS_ENEMY;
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
    set_reaction(settings + AT_REACTION, c);
    set_damage(settings + AT_DAMAGE, c);

    GREF(float, settings + OWN_SIZE) = func_004725D8(c->scale[0], c->scale[1]);
    GREF(float, moby + MOBY_SCALE) *= GREF(float, settings + OWN_SIZE);
    GREF(int16_t, moby + MOBY_PARTS) = (int16_t)c->parts;
    func_004706F0(moby);
    func_00484098(moby);
    set_motion(settings + AT_MOTION, c);
    GREF(float, settings + OWN_LOOKS) = GREF(float, settings + AT_MOTION + MOTION_FACING);
    GREF(__int128, settings + OWN_HOME) = GREF(__int128, moby + MOBY_POS);
    GREF(__int128, settings + OWN_GOAL) = GREF(__int128, moby + MOBY_POS);
    GREF(int32_t, settings + OWN_WAIT) = func_00472590(30, 120);
    func_00473A88(moby, STATE_ROAMS, -1);
}

/* ---- What it does ---- */

/* How high one that flies is to be, `far` on its way at `yaw`: over the ground here and there, or over whom it
 * fights. Never under what it hovers over at the least. */
static float height_for(gaddr moby, const openrac_creature* c, float far, float yaw) {
    const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS);
    const int fights = GREF(uint8_t, moby + MOBY_STATE) == STATE_FIGHTS;
    place ahead = {GREF(__int128, moby + MOBY_POS)};
    const float here = func_00473FE8(ahead.all, 0, moby, 1.0f, LOOKS_DOWN);

    ahead.at[0] += cosf(yaw) * fminf(far, FLIES_AHEAD);
    ahead.at[1] += sinf(yaw) * fminf(far, FLIES_AHEAD);
    const float there = func_00473FE8(ahead.all, 0, moby, c->hover + 1.0f, LOOKS_DOWN);
    const float ground = fmaxf(here, there);

    if (driven(moby) && s_driven.kept) {
        return fmaxf(s_driven.high, ground > 0.0f ? ground + fminf(c->hover, DRIVE_LOWEST) : s_driven.high);
    }

    /* Nothing is under it. */
    if (ground <= 0.0f) {
        return GREF(float, moby + MOBY_POS + 8u);
    }

    return fights && c->follows_up
               ? fmaxf(
                     GREF(float, settings + AT_TARGET + TARGET_AT + 8u) + c->over,
                     ground + fminf(c->hover, 0.3f)
                 )
               : ground + c->hover;
}

/* Goes `far` on at `way`, and faces `yaw`. */
static void go(gaddr moby, const openrac_creature* c, float far, float way, float speed, float yaw) {
    place goal = {GREF(__int128, moby + MOBY_POS)};

    /* As far as it is aloft it looks no further, or it would only be as high as it should when it is there. */
    const float on = c->flies ? fminf(far, FLIES_AHEAD) : far;

    goal.at[0] += cosf(way) * on;
    goal.at[1] += sinf(way) * on;

    if (c->flies) {
        goal.at[2] = height_for(moby, c, far, way);
        /* Near its place no faster than it can stop, or it would bob up and down about it. */
        const float left = hypotf(on, goal.at[2] - GREF(float, moby + MOBY_POS + 8u));

        speed = far < FLIES_AHEAD ? fminf(speed, sqrtf(c->acceleration * left)) : speed;
    }

    func_0047F8A0(moby, goal.all, c->flies, speed / TICKS, yaw);
}

static void stand(gaddr moby, const openrac_creature* c, float yaw) {
    /* One that flies still goes up and down. */
    go(moby, c, 0.0f, yaw, c->flies ? c->rises : 0.0f, yaw);
}

static void walk(gaddr moby, const openrac_creature* c, gaddr to, float speed) {
    float far;
    const float yaw = way_to(moby, to, &far);

    /* One that stays where it is only turns. */
    if (speed <= 0.0f) {
        stand(moby, c, yaw);
        return;
    }

    go(moby, c, far, yaw, speed, yaw);
}

/* Goes back from where it faces. */
static void back_off(gaddr moby, const openrac_creature* c, float speed, float yaw) {
    go(moby, c, 3.0f, yaw + PI, speed, yaw);
}

/* Sets how fast it may go and how fast it gets so, a second. */
static void hurry(gaddr settings, float speed, float gain) {
    const gaddr motion = settings + AT_MOTION;

    GREF(float, motion + MOTION_TOP_SPEED) = speed / TICKS;
    GREF(float, motion + MOTION_TOP_FLIGHT) = speed / TICKS;
    GREF(float, motion + MOTION_GAIN) = gain / (TICKS * TICKS);
}

/* Whose side it is on, which a mod may change at any time. */
static int side_of(gaddr moby, gaddr settings) {
    const rac4_noted_moby* noted = rac4_noted(moby);

    /* In a siege blue ones look as the hero's friends, and red ones as foes. */
    if (noted != NULL && noted->team != 0) {
        return noted->team == 1 + SIEGE_BLUE ? OPENRAC_SIDE_FRIEND
               : noted->team == 1 + SIEGE_RED ? OPENRAC_SIDE_FOE
                                              : OPENRAC_SIDE_NEUTRAL;
    }

    return (GREF(int16_t, settings + AT_DAMAGE + DAMAGE_FLAGS) & FLAGS_HEROS) != 0 ? OPENRAC_SIDE_FRIEND
                                                                                  : OPENRAC_SIDE_FOE;
}

/* What kind of hits it does: on a hero and those a mod has it fight, or on all but the heroes. */
static int hit_kind(gaddr settings) {
    return (GREF(uint16_t, settings + AT_TARGET + TARGET_HURTS) & HURTS_ENEMIES) != 0 ? HIT_ON_OTHERS
                                                                                    : HIT_ON_HERO;
}

/* Draws it in the colours of its side. */
static void wear(gaddr moby, int palette) {
    const uint32_t word = GREF(uint16_t, moby + MOBY_PALETTE) & ~(PALETTE_SET | PALETTE_BITS);

    GREF(uint16_t, moby + MOBY_PALETTE) =
        (uint16_t)(palette > 0 ? word | PALETTE_SET | (uint32_t)palette << PALETTE_SHIFT : word);
}

/* Returns where the thing of place `k` is that it holds. */
static gaddr held_at(gaddr settings, int k) {
    return k == 0 ? settings + OWN_HELD : settings + OWN_ALSO + (uint32_t)(k - 1) * 4u;
}

/* Returns the moby the attack's joint is of, or its second one: the creature, or what it holds; 0 when it has
 * lost that. */
static gaddr joint_of(gaddr moby, gaddr settings, const openrac_creature_attack* attack, int second) {
    const int held = attack->held[second];

    return held > 0 ? GREF(gaddr, held_at(settings, held - 1)) : moby;
}

/* Hurts whoever is between `from` and `to`, unless it has hit somebody. */
static void hurt_between(
    gaddr moby, gaddr settings, const openrac_creature_attack* attack, const float from[3],
    const float to[3]
) {
    const gaddr at = settings + OWN_LINE;
    const float way = sqrtf(
        (to[0] - from[0]) * (to[0] - from[0]) + (to[1] - from[1]) * (to[1] - from[1])
        + (to[2] - from[2]) * (to[2] - from[2])
    );
    const int steps = 1 + (int)fminf(way / fmaxf(attack->radius, 0.1f), 23.0f);

    GREF(float, at + 12u) = 1.0f;

    for (int k = 1; k <= steps && !GREF(int32_t, settings + OWN_HIT); ++k) {
        for (int axis = 0; axis < 3; ++axis) {
            GREF(float, at + axis * 4u) =
                from[axis] + (to[axis] - from[axis]) * (float)k / (float)steps;
        }

        GREF(int32_t, settings + OWN_HIT) = func_004742D8(
                                                moby, GREF(__int128, at), hit_kind(settings),
                                                attack->radius, attack->damage, attack->push, 0, 1, 0
                                            )
                                            > 0;
    }
}

/* A spark from a joint of the attack, or its second one, to its target, as far as it goes, and what it hurts on
 * its way. While it is only loading there is a glow at the joint, bigger by `share`. */
static void zap(
    gaddr moby, gaddr settings, const openrac_creature_attack* attack, int second, float share
) {
    const gaddr at = settings + OWN_JOINT, still = settings + OWN_VELOCITY;
    const gaddr target = settings + AT_TARGET + TARGET_AT;
    const gaddr of = joint_of(moby, settings, attack, second);
    const int from_joint = second ? attack->other : attack->joint, sparks = second ? 2 : 1;
    float from[3], to[3];

    if (of == 0) {
        return;
    }

    func_0046C978(of, from_joint, at);
    GREF(__int128, still) = 0;

    if (share < 1.0f && attack->bolt >= 0) {
        return; /* load() has it */
    }

    if (share < 1.0f) {
        rac4_mounted_glow(at, still, share * 0.4f, attack->zap_colour);
        return;
    }

    for (int axis = 0; axis < 3; ++axis) {
        from[axis] = GREF(float, at + axis * 4u);
        to[axis] = (GREF(float, target + axis * 4u) - from[axis]) * 1.5f;
    }

    const float far = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);

    for (int axis = 0; axis < 3; ++axis) {
        to[axis] = from[axis] + to[axis] * (far > attack->zap ? attack->zap / far : 1.0f);
    }

    if (attack->bolt >= 0) {
        rac4_mounted_bolt_spark(
            moby, of, from_joint, from, to, attack->bolt, side_of(moby, settings),
            !(GREF(int32_t, settings + OWN_FIRED) & sparks)
        );
        GREF(int32_t, settings + OWN_FIRED) |= sparks;
    }

    for (int k = 0; k < ZAP_SPARKS && attack->bolt < 0; ++k) {
        const float along = ((float)k + func_004725D8(0.0f, 1.0f)) / (float)ZAP_SPARKS;
        const float off = k == 0 ? 0.0f : ZAP_STRAYS;

        for (int axis = 0; axis < 3; ++axis) {
            GREF(float, at + axis * 4u) =
                from[axis] + (to[axis] - from[axis]) * along + func_004725D8(-off, off);
        }

        rac4_mounted_glow(at, still, func_004725D8(0.1f, 0.3f), attack->zap_colour);
    }

    hurt_between(moby, settings, attack, from, to);
}

/* Hurts whoever is at the joint of the attack, or on its way there since the last tick: a swing may go
 * through somebody in between. */
static void strike(gaddr moby, gaddr settings, const openrac_creature_attack* attack) {
    const gaddr of = joint_of(moby, settings, attack, 0), joint = settings + OWN_JOINT;
    const gaddr swing = settings + OWN_SWING;
    float from[3], to[3];

    if (of == 0) {
        return;
    }

    func_0046C978(of, attack->joint, joint);
    GREF(float, swing + 12u) += 1.0f;

    for (int axis = 0; axis < 3; ++axis) {
        to[axis] = GREF(float, joint + axis * 4u);
        from[axis] = GREF(float, swing + 12u) > 1.0f ? GREF(float, swing + axis * 4u) : to[axis];
        GREF(float, swing + axis * 4u) = to[axis];
    }

    hurt_between(moby, settings, attack, from, to);

    /* And all along from there to its other joint. */
    const gaddr other = attack->other >= 0 ? joint_of(moby, settings, attack, 1) : 0;

    if (other != 0) {
        func_0046C978(other, attack->other, joint);

        for (int axis = 0; axis < 3; ++axis) {
            from[axis] = GREF(float, joint + axis * 4u);
        }

        hurt_between(moby, settings, attack, from, to);
    }
}

static void unit(float v[3]) {
    const float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);

    for (int k = 0; k < 3 && length > 0.0f; ++k) {
        v[k] /= length;
    }
}

/* Whether the level has nothing between the middle of its body and the point at `to`. */
static int sees_point(gaddr moby, gaddr settings, const openrac_creature* c, gaddr to) {
    const gaddr line = settings + OWN_LINE;

    GREF(__int128, line) = GREF(__int128, moby + MOBY_POS);
    GREF(float, line + 8u) += c->height * 0.6f;
    GREF(__int128, line + 0x10u) = GREF(__int128, to);
    return !func_00441088(line, line + 0x10u, LINE_GROUND, moby, 0);
}

/* Whether nobody on its side is in the way of its shots. */
static int may_shoot(gaddr moby, gaddr settings, const openrac_creature_attack* attack) {
    return func_L01_005A2B28(
        moby, GREF(__int128, settings + AT_TARGET + TARGET_AT), attack->speed / TICKS, 0.3f
    );
}

/* Lets out a creature, which comes down on the ground before it does anything. */
static void bring(gaddr moby, gaddr settings, const openrac_creature_attack* attack, gaddr at) {
    const float yaw = looks(settings, attack), up = attack->brings_up, speed = attack->brings_speed / TICKS;

    if (rac4_brought_by(moby) >= attack->brings_most) {
        return;
    }

    const gaddr made =
        rac4_bring(attack->brings[func_00472590(0, attack->brings_count - 1)], moby, at, yaw);
    const openrac_creature* c = made != 0 ? creature_of(made) : NULL;

    if (c != NULL && !c->flies) {
        const gaddr way = GREF(gaddr, made + MOBY_SETTINGS) + OWN_THROWN;

        GREF(float, way) = cosf(up) * cosf(yaw) * speed;
        GREF(float, way + 4u) = cosf(up) * sinf(yaw) * speed;
        GREF(float, way + 8u) = sinf(up) * speed;
        GREF(float, way + 12u) = 1.0f;
    }
}

/* Takes it on through the air. Returns whether it is still there. */
static int falls(gaddr moby, gaddr settings, const openrac_creature* c) {
    const gaddr pos = moby + MOBY_POS, way = settings + OWN_THROWN, next = settings + OWN_VELOCITY;

    if (GREF(float, way + 12u) == 0.0f) {
        return 0;
    }

    GREF(__int128, next) = GREF(__int128, pos);
    GREF(float, next) += GREF(float, way);
    GREF(float, next + 4u) += GREF(float, way + 4u);
    GREF(float, next + 8u) += c->height * 0.6f;

    if (sees_point(moby, settings, c, next)) {
        GREF(float, pos) += GREF(float, way);
        GREF(float, pos + 4u) += GREF(float, way + 4u);
    }

    const float ground = func_00473FE8(GREF(__int128, pos), 0, moby, 1.0f, LOOKS_DOWN);

    GREF(float, pos + 8u) += GREF(float, way + 8u);
    GREF(float, way + 8u) -= FALLS / (TICKS * TICKS);

    /* Over nothing it is the mover's to say what becomes of it. */
    if (ground <= 0.0f || (GREF(float, way + 8u) < 0.0f && GREF(float, pos + 8u) <= ground)) {
        GREF(float, pos + 8u) = fmaxf(GREF(float, pos + 8u), ground);
        GREF(__int128, way) = 0;
        GREF(__int128, settings + OWN_HOME) = GREF(__int128, pos);
        GREF(__int128, settings + OWN_GOAL) = GREF(__int128, pos);
    }

    return 1;
}

/* Returns the axis of a joint's matrix that points most to where its creature looks, as an attack's barrel. */
static int barrel_of(gaddr joint, float yaw) {
    float most = 0.0f;
    int is = 1;

    for (int k = 0; k < 3; ++k) {
        const gaddr axis = joint + (uint32_t)k * 0x10u;
        const float x = GREF(float, axis), y = GREF(float, axis + 4u), z = GREF(float, axis + 8u);
        const float points = (x * cosf(yaw) + y * sinf(yaw)) / fmaxf(sqrtf(x * x + y * y + z * z), 1e-6f);

        if (fabsf(points) > fabsf(most)) {
            most = points;
            is = points < 0.0f ? -k - 1 : k + 1;
        }
    }

    return is;
}

/* Fires shot `k` of the attack at its target. */
static void fire(
    gaddr moby, gaddr settings, const openrac_creature* c, const openrac_creature_attack* attack, int k
) {
    const int before = GREF(int32_t, settings + OWN_REPEATED) * attack->shot_count;
    const int second = attack->other >= 0 && ((k + before) & 1) != 0;
    const gaddr of = joint_of(moby, settings, attack, second), joint = settings + OWN_JOINT;
    const gaddr at = settings + AT_TARGET + TARGET_AT, velocity = settings + OWN_VELOCITY;
    float far, muzzle[3], to[3];

    if (of == 0) {
        return;
    }

    func_0046C880(of, second ? attack->other : attack->joint, joint);

    if (attack->brings_count > 0) {
        bring(moby, settings, attack, joint + 0x30u);
        return;
    }

    const int drops = rac4_mounted_drops(moby, attack);

    /* A muzzle in a wall, and a friend before it. */
    if (!sees_point(moby, settings, c, joint + 0x30u)
        || (!drops && !may_shoot(moby, settings, attack))) {
        return;
    }

    const int barrel = attack->barrel != 0 ? attack->barrel : barrel_of(joint, looks(settings, attack));

    for (int axis = 0; axis < 3; ++axis) {
        muzzle[axis] = GREF(float, joint + (uint32_t)(abs(barrel) - 1) * 0x10u + axis * 4u)
                       * (barrel < 0 ? -1.0f : 1.0f);
        to[axis] = GREF(float, at + axis * 4u) - GREF(float, joint + 0x30u + axis * 4u);
    }

    unit(muzzle);
    unit(to);

    if (attack->sweeps[0] != attack->sweeps[1]) {
        const float share = attack->shot_count > 1 ? (float)k / (float)(attack->shot_count - 1) : 0.5f;
        const float turned = attack->sweeps[0] + (attack->sweeps[1] - attack->sweeps[0]) * share;
        const float ahead = to[0];

        to[0] = ahead * cosf(turned) - to[1] * sinf(turned);
        to[1] = ahead * sinf(turned) + to[1] * cosf(turned);
    }

    const float off =
        clamp_angle(way_to(moby, at, &far) - looks(settings, attack));
    const int lost = !driven(moby)
                     && (fabsf(off) > TURNED_AWAY
                         || GREF(gaddr, settings + AT_TARGET + TARGET_CHOSEN) == 0);
    const float strays = lost ? 1.0f : attack->strays * (float)k / (float)attack->shot_count;
    const float spread = tanf(attack->spread);

    for (int axis = 0; axis < 3; ++axis) {
        to[axis] += (muzzle[axis] - to[axis]) * strays + func_004725D8(-spread, spread);
    }

    unit(to);

    for (int axis = 0; axis < 3; ++axis) {
        GREF(float, velocity + axis * 4u) = to[axis] * attack->speed / TICKS;
    }

    GREF(float, velocity + 12u) = 0.0f;
    GREF(uint32_t, settings + OWN_COLOUR) = 0x80000000u;
    gaddr shot = 0;

    if (attack->missile != 0) {
        const rac4_missile_launch launch = {
            .attack = attack,
            .by = moby,
            .after = lost && !drops ? 0 : GREF(gaddr, settings + AT_TARGET + TARGET_CHOSEN),
            .at = joint + 0x30u,
            .target_at = at,
            .velocity = velocity,
            .way = {to[0], to[1], to[2]},
            .kind = hit_kind(settings),
        };

        rac4_mounted_launch(&launch);
    } else {
        shot = func_L01_004289F0(
            joint + 0x30u, velocity, (int)moby, 1, (int)(settings + OWN_COLOUR), -1, -1, 1.6f,
            attack->damage
        );
    }

    if (shot != 0) {
        func_L01_00428BB0(shot, attack->look);
        func_L01_00428BE0(shot, attack->colour[side_of(moby, settings)]);
        func_L01_00428BF0(shot, (short)(attack->reach * 2.0f / attack->speed * TICKS));
        func_L01_00428C00(shot, hit_kind(settings));
    }

    const int from = second ? attack->other : attack->joint;

    if (attack->bolt >= 0 &&
        rac4_mounted_bolt(shot, moby, of, from, attack->bolt, side_of(moby, settings))) {
        return;
    }

    if (attack->flash > 0.0f) {
        const uint32_t light = attack->light[side_of(moby, settings)];

        func_L01_00441588(
            moby, GREF(__int128, joint + 0x30u), velocity, -1, light, light, attack->flash, attack->flash,
            1.0f
        );
    }
}

/* Its upper half is where its legs carry it, but upright and turned to where it looks, and as far in its
 * sequence as they are in theirs, unless it plays one of its own. */
static void move_upper(gaddr moby, gaddr settings, gaddr upper, const openrac_creature* c) {
    const int playing = GREF(uint8_t, moby + MOBY_PLAYS);
    const int plays = playing < OPENRAC_CREATURE_SEQUENCES ? c->upper_plays[playing] : -1;

    const float turned = GREF(float, settings + OWN_LOOKS) - GREF(float, settings + AT_MOTION + MOTION_FACING);
    const gaddr from = moby + MOBY_MATRIX, to = upper + MOBY_MATRIX;

    GREF(__int128, to + 0x20u) = GREF(__int128, from + 0x20u);

    for (uint32_t at = 0; at < 16u; at += 4u) {
        const float x = GREF(float, from + at), y = GREF(float, from + 0x10u + at);

        GREF(float, to + at) = x * cosf(turned) + y * sinf(turned);
        GREF(float, to + 0x10u + at) = y * cosf(turned) - x * sinf(turned);
    }

    func_00470870(upper);

    if (GREF(int32_t, settings + OWN_ABOVE) != ABOVE_NOTHING) {
        func_0046E470(upper);
        return;
    }

    if (plays < 0) {
        return;
    }

    if (GREF(uint8_t, upper + MOBY_PLAYS) != plays) {
        func_00473868(upper, plays, UPPER_BLEND, 0.0f);
    }

    /* The game moves on what it updates itself, and a part is not: without this its blend never ends. */
    func_0046E470(upper);

    const float of = (float)GREF(uint8_t, GREF(gaddr, moby + MOBY_SEQUENCE) + SEQUENCE_FRAMES);
    const float has = (float)GREF(uint8_t, GREF(gaddr, upper + MOBY_SEQUENCE) + SEQUENCE_FRAMES);

    if (of > 0.0f && has > 0.0f) {
        GREF(float, upper + MOBY_FRAME) =
            fminf(GREF(float, moby + MOBY_FRAME) * has / of, has - 0.001f);
    }
}

/* Turns a thing about its own z axis. */
static void turn_about(gaddr held, float angle) {
    const gaddr x = held + MOBY_MATRIX, y = x + 0x10u;
    const float along = cosf(angle), across = sinf(angle);

    for (uint32_t at = 0; at < 12u; at += 4u) {
        const float was_x = GREF(float, x + at), was_y = GREF(float, y + at);

        GREF(float, x + at) = was_x * along + was_y * across;
        GREF(float, y + at) = was_y * along - was_x * across;
    }

    func_00470870(held);
}

/* Puts a thing it holds where it is beside a joint, or where the creature is itself. */
static void place_held(gaddr moby, gaddr settings, gaddr held, const openrac_creature_held* what) {
    const gaddr pos = held + MOBY_POS, rows = held + MOBY_MATRIX;

    if (what->joint < 0) {
        GREF(__int128, pos) = GREF(__int128, moby + MOBY_POS);

        for (uint32_t row = 0; row < 0x30u; row += 0x10u) {
            GREF(__int128, rows + row) = GREF(__int128, moby + MOBY_MATRIX + row);
        }
    }

    for (uint32_t axis = 0; axis < 3; ++axis) {
        for (uint32_t along = 0; along < 3; ++along) {
            GREF(float, pos + along * 4u) += GREF(float, rows + axis * 0x10u + along * 4u) * what->at[axis]
                                             * GREF(float, settings + OWN_SIZE);
        }
    }

    func_00470870(held);
}

/* Puts a piece of a chain where it was before, `from`, drawn after the one ahead of it, and turned to that. */
static void trail(gaddr ahead, gaddr settings, gaddr held, const openrac_creature_held* what, const float from[3]) {
    const gaddr pos = held + MOBY_POS, rows = held + MOBY_MATRIX, front = ahead + MOBY_POS;
    const float behind = what->trails * GREF(float, settings + OWN_SIZE);
    float x[3], y[3], far = 0.0f;

    for (int k = 0; k < 3; ++k) {
        x[k] = GREF(float, front + (uint32_t)k * 4u) - from[k];
        far += x[k] * x[k];
    }

    /* A new one, one whose creature was put somewhere else, and one right at it: straight behind. */
    if (far < 1e-4f || far > behind * behind * 9.0f) {
        memcpy(x, G(ahead + MOBY_MATRIX), sizeof x);
    }

    unit(x);
    y[0] = -x[1];
    y[1] = x[0];
    y[2] = 0.0f;

    /* Straight up or down it keeps the side the one ahead has. */
    if (fabsf(x[0]) + fabsf(x[1]) < 1e-3f) {
        memcpy(y, G(ahead + MOBY_MATRIX + 0x10u), sizeof y);
    }

    unit(y);
    const float z[3] = {x[1] * y[2] - x[2] * y[1], x[2] * y[0] - x[0] * y[2], x[0] * y[1] - x[1] * y[0]};

    memcpy(G(rows), x, sizeof x);
    memcpy(G(rows + 0x10u), y, sizeof y);
    memcpy(G(rows + 0x20u), z, sizeof z);

    for (int k = 0; k < 3; ++k) {
        GREF(float, pos + (uint32_t)k * 4u) = GREF(float, front + (uint32_t)k * 4u) - x[k] * behind;
    }

    func_00470870(held);
}

/* Spawns what it holds, and keeps it in its place: it is a part of the creature, and goes with it. */
static void hold(gaddr moby, gaddr settings, const openrac_creature* c) {
    gaddr ahead = moby; /* of a chain: the piece before */

    for (int k = 0; k < c->held_count; ++k) {
        const openrac_creature_held* what = &c->held[k];
        const gaddr at = held_at(settings, k), by = what->above ? GREF(gaddr, settings + OWN_HELD) : moby;
        gaddr held = GREF(gaddr, at);

        if (GREF(float, settings + AT_DAMAGE) < c->health * what->until) {
            if (held != 0) {
                func_0046BDD0(held);
                GREF(gaddr, at) = 0;
            }

            continue;
        }

        if (held == 0 || GREF(int16_t, held + MOBY_OCLASS) != what->number
            || GREF(uint8_t, held + MOBY_STATE) >= STATE_DEAD) {
            held = func_0046B930(what->number, 0);
            GREF(gaddr, at) = held;

            if (held == 0) {
                continue;
            }

            GREF(int16_t, held + MOBY_PARTS) = (int16_t)what->parts;
            /* It would push its holder away. */
            GREF(gaddr, held + MOBY_COLLISION) = 0;
            GREF(float, held + MOBY_SCALE) *= GREF(float, settings + OWN_SIZE) * what->scale;
            GREF(int16_t, held + MOBY_DRAW_DISTANCE) = GREF(int16_t, moby + MOBY_DRAW_DISTANCE);

            if (what->sequence >= 0) {
                func_00473868(held, what->sequence, 0, 0.0f);
            }
        }

        if (by == 0) {
            continue;
        }

        float was[3];

        memcpy(was, G(held + MOBY_POS), sizeof was);
        func_00479820(by, held, what->joint < 0 ? 0 : what->joint, what->turned);

        if (what->trails > 0.0f) {
            trail(ahead, settings, held, what, was);
            ahead = held;
        } else if (what->joint < 0 || what->at[0] != 0.0f || what->at[1] != 0.0f || what->at[2] != 0.0f) {
            place_held(by, settings, held, what);
        }

        if (what->sequence >= 0) {
            func_0046E470(held);
        }

        if (what->spins[0] != 0.0f || what->spins[1] != 0.0f) {
            const gaddr turned = settings + OWN_TURNED + (uint32_t)k * 4u;
            const int attacks = action_of(settings) != 0 && GREF(uint8_t, moby + MOBY_STATE) == STATE_FIGHTS;

            GREF(float, turned) = clamp_angle(GREF(float, turned) + what->spins[attacks] / TICKS);
            turn_about(held, GREF(float, turned));
        }

        if (k == 0 && c->upper) {
            wear(held, c->palette[side_of(moby, settings)]);
            move_upper(moby, settings, held, c);
        }

        GREF(uint8_t, held + MOBY_OPACITY) = GREF(uint8_t, moby + MOBY_OPACITY);
    }
}

/* Takes off the parts that come off with the health it has left. */
static void shed(gaddr moby, gaddr settings, const openrac_creature* c) {
    int parts = c->parts;

    for (int k = 0; k < OPENRAC_CREATURE_PARTS; ++k) {
        if (GREF(float, settings + AT_DAMAGE) < c->health * c->sheds[k]) {
            parts &= ~(1 << k);
        }
    }

    if (parts != c->parts) {
        GREF(int16_t, moby + MOBY_PARTS) = (int16_t)parts;
    }
}

/* What moby_update_action tells of the action a creature is at: 1 each frame, 3 as one that repeats starts
 * over, 4 as it ends. */
enum { TOLD_FRAME = 1, TOLD_AGAIN = 3, TOLD_END = 4 };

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

void rac4_mounted_hit(gaddr moby, gaddr whom) {
    const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS);

    if (creature_of(moby) != NULL && settings != 0
        && GREF(gaddr, settings + AT_TARGET + TARGET_CHOSEN) == whom) {
        GREF(int32_t, settings + OWN_HIT) = 1;
    }
}

/* Starts an action of its attack. Returns whether it did. */
static int start_phase(gaddr moby, gaddr settings, int phase, int action, float frame) {
    GREF(int32_t, settings + OWN_PHASE) = phase;
    GREF(int32_t, settings + OWN_LEAPS) = 0;
    return func_00480FB8((int)moby, action, RAC4_MOUNTED_ACT, 0, 1, 0, frame);
}

/* Takes it on by a tick at `speed`, which may be under 0: not into a wall, nor out over nothing. */
static void shift(gaddr moby, gaddr settings, const openrac_creature* c, float way, float speed) {
    const gaddr pos = moby + MOBY_POS, next = settings + OWN_VELOCITY;
    const float step = speed / TICKS, room = step < 0.0f ? step - c->radius : step + c->radius;

    GREF(__int128, next) = GREF(__int128, pos);
    GREF(float, next) += cosf(way) * room;
    GREF(float, next + 4u) += sinf(way) * room;
    GREF(float, next + 8u) += c->height * 0.6f;

    if (sees_point(moby, settings, c, next)
        && func_00473FE8(GREF(__int128, next), 0, moby, 1.0f, LOOKS_DOWN) > 0.0f) {
        GREF(float, pos) += cosf(way) * step;
        GREF(float, pos + 4u) += sinf(way) * step;
    }
}

/* Takes it on in a leap, `time` frames from the start of its action. Returns whether it is in one: the mover
 * is not asked then, which would keep it on the ground. */
static int leaps(
    gaddr moby, gaddr settings, const openrac_creature* c, const openrac_creature_leap* leap, float time
) {
    const gaddr pos = moby + MOBY_POS;
    const float facing = GREF(float, settings + AT_MOTION + MOTION_FACING);
    const int lands = time >= leap->lands;

    if (leap->lands <= 0.0f || time < leap->from || (lands && !GREF(int32_t, settings + OWN_LEAPS))) {
        return 0;
    }

    if (!GREF(int32_t, settings + OWN_LEAPS)) {
        GREF(int32_t, settings + OWN_LEAPS) = 1;
        GREF(float, settings + OWN_LEAPT_FROM) = GREF(float, pos + 8u);
        GREF(float, settings + OWN_LEAP_SPEED) = leap->speed;

        if (leap->near > 0.0f && GREF(gaddr, settings + AT_TARGET + TARGET_CHOSEN) != 0) {
            float far;

            way_to(moby, settings + AT_TARGET + TARGET_AT, &far);
            GREF(float, settings + OWN_LEAP_SPEED) =
                fmaxf(far - leap->near, 0.0f) * (TICKS * 0.5f) / fmaxf(leap->lands - leap->from, 1.0f);
        }
    }

    shift(moby, settings, c, facing, GREF(float, settings + OWN_LEAP_SPEED));

    if (leap->aside != 0.0f) {
        shift(moby, settings, c, facing + PI * 0.5f, leap->aside);
    }

    const float top = GREF(float, settings + OWN_LEAPT_FROM) + leap->rise;
    const float up = leap->highest > leap->from ? (time - leap->from) / (leap->highest - leap->from) : 1.0f;

    if (up < 1.0f) {
        GREF(float, pos + 8u) = top - leap->rise * (1.0f - up) * (1.0f - up);
        return 1;
    }

    const float ground = func_00473FE8(GREF(__int128, pos), 0, moby, 1.0f, LOOKS_DOWN);
    const float down =
        lands ? 1.0f : (time - leap->highest) / fmaxf(leap->lands - leap->highest, 0.1f);

    GREF(float, pos + 8u) = ground > 0.0f ? top + (ground - top) * down * down : top;
    GREF(int32_t, settings + OWN_LEAPS) = !lands;
    return 1;
}

/* What is at its joints while it loads what it attacks with. */
static void load(gaddr moby, gaddr settings, const openrac_creature_attack* attack) {
    const gaddr of = joint_of(moby, settings, attack, 0), other = joint_of(moby, settings, attack, 1);
    const int ticks = GREF(int32_t, settings + OWN_LOADS)++;

    if (of == 0 || attack->bolt < 0 || GREF(int32_t, settings + OWN_REPEATED) > 0) {
        return;
    }

    rac4_mounted_bolt_charge(moby, of, attack->joint, attack->bolt, side_of(moby, settings), ticks);

    if (attack->other >= 0 && other != 0) {
        rac4_mounted_bolt_charge(moby, other, attack->other, attack->bolt, side_of(moby, settings), ticks);
    }
}

/* Blows itself up at its target, or at the latest `time` its attack says. */
static void go_off(
    gaddr moby, gaddr settings, const openrac_creature* c, const openrac_creature_attack* attack, float time
) {
    const gaddr at = settings + OWN_LINE;
    float far = 1000.0f;

    if (GREF(gaddr, settings + AT_TARGET + TARGET_CHOSEN) != 0) {
        way_to(moby, settings + AT_TARGET + TARGET_AT, &far);
    }

    if (time < attack->from && far > c->radius + attack->radius * 0.25f) {
        return;
    }

    GREF(__int128, at) = GREF(__int128, moby + MOBY_POS);
    GREF(float, at + 8u) += c->height * 0.5f;
    func_004742D8(
        moby, GREF(__int128, at), hit_kind(settings), attack->radius, attack->damage, attack->push, 0, 1, 0
    );
    rac4_mounted_blast(at, attack->bursts);
    GREF(int32_t, settings + OWN_HIT) = 1;
    func_00473A88(moby, STATE_GONE, -1);
}

/* Does what the attack does `time` frames from its start. */
static void hurt(
    gaddr moby, gaddr settings, const openrac_creature* c, const openrac_creature_attack* attack,
    float time
) {
    const int fired = GREF(int32_t, settings + OWN_FIRED);

    if (attack->kind == OPENRAC_ATTACK_SHOT ? fired == 0 && time < attack->shots[0] : time < attack->from) {
        load(moby, settings, attack);
    }

    if (attack->bursts > 0.0f) {
        go_off(moby, settings, c, attack, time);
    } else if (attack->zap > 0.0f) {
        if (time <= attack->to) {
            const float share = time < attack->from ? time / attack->from : 1.0f;

            zap(moby, settings, attack, 0, share);

            if (attack->other >= 0) {
                zap(moby, settings, attack, 1, share);
            }
        }
    } else if (attack->kind == OPENRAC_ATTACK_MELEE) {
        if (time >= attack->from && time <= attack->to && !GREF(int32_t, settings + OWN_HIT)) {
            strike(moby, settings, attack);
        }
    } else if (fired < attack->shot_count && time >= attack->shots[fired]) {
        GREF(int32_t, settings + OWN_FIRED) = fired + 1;
        fire(moby, settings, c, attack, fired);
    }
}

/* Has its upper half play a sequence of its attack, or go on with what its legs do when there is none. */
static void start_above(gaddr settings, int what, int sequence) {
    const gaddr upper = GREF(gaddr, settings + OWN_HELD);

    GREF(int32_t, settings + OWN_ABOVE) = upper != 0 && sequence >= 0 ? what : ABOVE_NOTHING;

    if (GREF(int32_t, settings + OWN_ABOVE) != ABOVE_NOTHING) {
        func_00473868(upper, sequence, UPPER_BLEND, 0.0f);
    }
}

/* Goes on with the attack its upper half makes by itself. */
static void attack_above(gaddr moby, gaddr settings, const openrac_creature* c) {
    const openrac_creature_attack* attack = attack_of(c, settings);
    const gaddr upper = GREF(gaddr, settings + OWN_HELD);
    const int what = GREF(int32_t, settings + OWN_ABOVE);

    if (what == ABOVE_NOTHING || attack == NULL || upper == 0) {
        return;
    }

    const int through = (GREF(uint8_t, upper + MOBY_PLAYED) & PLAYED_THROUGH) != 0;

    if (what == ABOVE_ATTACKS && through) {
        GREF(int32_t, settings + OWN_FIRED) = 0;

        if (++GREF(int32_t, settings + OWN_REPEATED) >= attack->repeats) {
            start_above(settings, ABOVE_AFTER, attack->above_then);
            return;
        }
    } else if (through) {
        start_above(settings, ABOVE_NOTHING, -1);
        return;
    }

    if (what == ABOVE_ATTACKS) {
        hurt(moby, settings, c, attack, func_0046C060(upper));
    }
}

/* Turns its upper half to whom it fights, or where its legs go. One that does not attack by itself stays with
 * the legs. */
static void look(gaddr moby, gaddr settings, const openrac_creature* c) {
    const gaddr at = settings + OWN_LOOKS;
    const float facing = GREF(float, settings + AT_MOTION + MOTION_FACING);
    int by_itself = 0;
    float yaw = facing, far;

    for (int k = 0; k < c->attack_count; ++k) {
        by_itself |= c->attacks[k].above >= 0;
    }

    if (!by_itself) {
        GREF(float, at) = facing;
        return;
    }

    if (GREF(uint8_t, moby + MOBY_STATE) == STATE_FIGHTS && !func_00483368(moby)
        && has_target(moby, settings)) {
        yaw = way_to(moby, settings + AT_TARGET + TARGET_AT, &far);
    }

    const float most = c->turn / TICKS;
    const float turn = clamp_angle(yaw - GREF(float, at)) * LOOKS_ROUND;

    GREF(float, at) = clamp_angle(GREF(float, at) + fmaxf(-most, fminf(turn, most)));
}

/* Whether it runs from place to place and shoots at each, and not with its upper half as it runs. */
static int stands_to_shoot(const openrac_creature* c) {
    int shoots = 0;

    for (int k = 0; k < c->attack_count; ++k) {
        if (c->attacks[k].above >= 0) {
            return 0;
        }

        shoots |= c->attacks[k].kind == OPENRAC_ATTACK_SHOT;
    }

    return shoots && c->circles_far > 0.0f;
}

/* Starts an attack. Returns whether its legs are in it. */
static int start_attack(gaddr moby, gaddr settings, const openrac_creature* c, int chosen) {
    const openrac_creature_attack* attack = &c->attacks[chosen];
    const int before = attack->before != 0;

    GREF(int32_t, settings + OWN_ATTACK) = chosen;
    GREF(int32_t, settings + OWN_HIT) = 0;
    GREF(int32_t, settings + OWN_FIRED) = 0;
    GREF(int32_t, settings + OWN_REPEATED) = 0;
    GREF(int32_t, settings + OWN_LOADS) = 0;
    GREF(float, settings + OWN_SWING + 12u) = 0.0f;
    GREF(int32_t, settings + OWN_REST) = func_00472590(attack->rest_least, attack->rest_most);

    if (attack->above >= 0) {
        start_above(settings, ABOVE_ATTACKS, attack->above);
        return 0; /* its legs go on */
    }

    GREF(int32_t, settings + OWN_RUNS) = RUNS_NOT;

    if (c->circles_far > 0.0f) {
        GREF(int32_t, settings + OWN_WAIT) = func_00472590(c->waits_least, c->waits_most);
    }

    return start_phase(
        moby, settings, before ? PHASE_BEFORE : PHASE_ATTACK, before ? attack->before : attack->action,
        before ? 0.0f : attack->start
    );
}

int rac4_mounted_act(gaddr moby, int told) {
    const openrac_creature* c = creature_of(moby);
    const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS);
    const openrac_creature_attack* attack = c != NULL ? attack_of(c, settings) : NULL;

    if (attack == NULL) {
        return 1;
    }

    const int phase = GREF(int32_t, settings + OWN_PHASE);

    /* drive() has it. */
    if (phase == PHASE_JUMPS) {
        return 1;
    }

    const float facing = GREF(float, settings + AT_MOTION + MOTION_FACING);

    if (told == TOLD_FRAME && (phase == PHASE_ATTACK || phase == PHASE_AFTER)
        && leaps(
            moby, settings, c, phase == PHASE_AFTER ? &attack->leap_after : &attack->leap,
            func_0046C060(moby)
        )) {
        if (phase == PHASE_ATTACK) {
            hurt(moby, settings, c, attack, func_0046C060(moby));
        }
    } else if (told == TOLD_FRAME && phase == PHASE_AFTER && attack->back > 0.0f) {
        back_off(moby, c, attack->back, facing);
    } else if (told == TOLD_FRAME) {
        static const openrac_creature_step none = {0};
        const openrac_creature_step* aside = phase == PHASE_BEFORE   ? &attack->step
                                             : phase == PHASE_ATTACK ? &attack->step_in
                                             : phase == PHASE_AFTER  ? &attack->step_after
                                                                     : &none;
        const float time = func_0046C060(moby);
        float far, yaw = facing;

        /* It follows its target with its eyes until it hurts, and while it shoots. */
        if (has_target(moby, settings)
            && (phase != PHASE_ATTACK || time < attack->from || attack->kind == OPENRAC_ATTACK_SHOT || attack->dash_follows)) {
            yaw = way_to(moby, settings + AT_TARGET + TARGET_AT, &far);
        }

        if (phase == PHASE_ATTACK && attack->dash > 0.0f && time >= attack->dash_from
            && time <= attack->dash_to) {
            hurry(settings, attack->dash, attack->dash_gain);
            go(moby, c, 3.0f, attack->dash_follows ? yaw : facing, attack->dash, yaw);
            hurry(settings, top_speed(c), c->acceleration);
        } else if (aside->speed != 0.0f && time >= aside->from && time <= aside->to) {
            /* The mover does not go aside while it is in an action. */
            shift(moby, settings, c, facing + PI * 0.5f, aside->speed);
            stand(moby, c, yaw);
        } else {
            if (attack->walks && driven(moby)) {
                const float* walk = s_driven.walk;

                shift(
                    moby, settings, c, atan2f(walk[1], walk[0]),
                    c->speed * fminf(hypotf(walk[0], walk[1]), 1.0f)
                );
            }

            stand(moby, c, yaw);
        }

        if (phase == PHASE_ATTACK) {
            hurt(moby, settings, c, attack, time);

            if (attack->ends > 0.0f && time >= attack->ends) {
                /* On its last frame the game would end the action once more, which is the next one by then. */
                GREF(uint8_t, moby + MOBY_PLAYED) &= (uint8_t)~PLAYED_THROUGH;
                func_00481100(moby, action_of(settings), 0);
            }
        } else if (phase == PHASE_BEFORE) {
            load(moby, settings, attack);
        }
    } else if (told == TOLD_AGAIN) {
        GREF(int32_t, settings + OWN_FIRED) = 0;

        if (phase != PHASE_ATTACK || ++GREF(int32_t, settings + OWN_REPEATED) >= attack->repeats) {
            func_00481100(moby, action_of(settings), 0);
        }
    } else if (told == TOLD_END && phase == PHASE_BEFORE) {
        start_phase(moby, settings, PHASE_ATTACK, attack->action, attack->start);
    } else if (told == TOLD_END && phase == PHASE_TAUNT) {
        GREF(int32_t, settings + OWN_HIT) = 0; /* once is enough, whatever else hit meanwhile */
    } else if (told == TOLD_END && phase == PHASE_ATTACK) {
        const int hit = GREF(int32_t, settings + OWN_HIT);
        /* One that leaps away first taunts after that (fight). */
        const int taunts = hit && attack->taunt != 0 && (attack->then == 0 || attack->leap_after.lands <= 0.0f);

        if (taunts || attack->taunt == 0) {
            GREF(int32_t, settings + OWN_HIT) = 0;
        }

        if (taunts) {
            start_phase(moby, settings, PHASE_TAUNT, attack->taunt, 0.0f);
        } else if (attack->then != 0) {
            start_phase(moby, settings, PHASE_AFTER, attack->then, 0.0f);
        } else if (attack + 1 < c->attacks + c->attack_count && attack[1].follows) {
            start_attack(moby, settings, c, (int)(attack + 1 - c->attacks));
        }
    }

    return 1;
}

/* Whether the attack can be made on its target, `far` away and `off` from straight ahead. */
static int in_reach(
    gaddr moby, gaddr settings, const openrac_creature* c, const openrac_creature_attack* attack,
    float far, float off
) {
    const gaddr at = settings + AT_TARGET + TARGET_AT;
    const float up = GREF(float, at + 8u) - GREF(float, moby + MOBY_POS + 8u);

    if (far < attack->near || far > attack->reach || off > attack->angle
        || fabsf(up) > 2.0f * c->height + attack->reach) {
        return 0;
    }

    if (attack->kind != OPENRAC_ATTACK_SHOT) {
        return 1;
    }

    const int clear =
        sees_point(moby, settings, c, at) && may_shoot(moby, settings, attack);

    GREF(int32_t, settings + OWN_BLOCKED) = !clear;
    return clear;
}

/* Returns how many of the attack's marks its health, a share of all of it, has come down to. */
static int marks_passed(const openrac_creature_attack* attack, float health) {
    int count = 0;

    for (int k = 0; k < attack->mark_count; ++k) {
        count += health <= attack->marks[k];
    }

    return count;
}

/* Whether the attack is one it makes with the health it has left, wherever its target is. */
static int is_for_now(gaddr moby, gaddr settings, const openrac_creature* c, int k) {
    const openrac_creature_attack* attack = &c->attacks[k];
    const float health = GREF(float, settings + AT_DAMAGE) / c->health;

    /* One that has been given more than its own is at all of it. */
    if (attack->follows || health <= attack->health_least
        || (health > attack->health_most && attack->health_most < 1.0f)) {
        return 0;
    }

    if (attack->mark_count > 0
        && marks_passed(attack, health) <= GREF(uint8_t, settings + OWN_MARKS + (uint32_t)k)) {
        return 0;
    }

    /* All it may let out are about. */
    return attack->brings_count == 0 || rac4_brought_by(moby) < attack->brings_most;
}

/* Returns whose turn it is: the next one that has an attack for now, 0 when none has. */
static int turn_now(gaddr moby, gaddr settings, const openrac_creature* c) {
    const int next = GREF(int32_t, settings + OWN_TURN);

    for (int past = 0; past < OPENRAC_CREATURE_ATTACKS; ++past) {
        const int turn = (next + past) % OPENRAC_CREATURE_ATTACKS;

        for (int k = 0; k < c->attack_count; ++k) {
            if (c->attacks[k].turn == turn && is_for_now(moby, settings, c, k)) {
                GREF(int32_t, settings + OWN_TURN) = turn;
                return turn;
            }
        }
    }

    return 0;
}

/* Starts one of the attacks its target is in reach of. Returns whether there is one. */
static int attacks(gaddr moby, gaddr settings, const openrac_creature* c) {
    int count = 0, chosen = 0, marked = 0;
    float far;
    const float yaw = way_to(moby, settings + AT_TARGET + TARGET_AT, &far);
    const int turn = turn_now(moby, settings, c);

    for (int k = 0; k < c->attack_count; ++k) {
        const int marks = c->attacks[k].mark_count > 0;

        if (!is_for_now(moby, settings, c, k) || (c->attacks[k].turn >= 0 && c->attacks[k].turn != turn)
            || marked > marks) {
            continue;
        }

        const float off = fabsf(clamp_angle(yaw - looks(settings, &c->attacks[k])));

        /* On its way to a place it only strikes. */
        if (GREF(int32_t, settings + OWN_RUNS) == RUNS_ON && c->attacks[k].kind == OPENRAC_ATTACK_SHOT
            && stands_to_shoot(c)) {
            continue;
        }

        if (in_reach(moby, settings, c, &c->attacks[k], far, off)) {
            const int often = c->attacks[k].often;

            count = (marks > marked ? 0 : count) + often; /* those of its health go before the others */
            marked = marks;
            chosen = func_00472590(1, count) <= often ? k : chosen;
        }
    }

    if (count == 0) {
        if (++GREF(int32_t, settings + OWN_TURN_WAITS) > TURN_DUE) {
            GREF(int32_t, settings + OWN_TURN_WAITS) = 0;
            GREF(int32_t, settings + OWN_TURN) = turn + 1;
        }

        return 0;
    }

    GREF(int32_t, settings + OWN_TURN_WAITS) = 0;

    if (c->attacks[chosen].turn >= 0) {
        GREF(int32_t, settings + OWN_TURN) = turn + 1;
    }

    if (marked) {
        GREF(uint8_t, settings + OWN_MARKS + (uint32_t)chosen) =
            (uint8_t)marks_passed(&c->attacks[chosen], GREF(float, settings + AT_DAMAGE) / c->health);
    }

    return start_attack(moby, settings, c, chosen);
}

/* Finds a place to run to about whom it fights, which it can go straight to. Returns whether there is one. */
static int find_place(gaddr moby, gaddr settings, const openrac_creature* c) {
    const gaddr at = settings + AT_TARGET + TARGET_AT, goal = settings + OWN_GOAL;
    float far;
    const float back = way_to(moby, at, &far) + PI;

    for (int k = 0; k < CIRCLES_TRIES; ++k) {
        const float way = back + func_004725D8(-CIRCLES_ROUND, CIRCLES_ROUND);
        const float off = func_004725D8(c->circles_near, c->circles_far);

        GREF(__int128, goal) = GREF(__int128, moby + MOBY_POS);
        GREF(float, goal) = GREF(float, at) + cosf(way) * off;
        GREF(float, goal + 4u) = GREF(float, at + 4u) + sinf(way) * off;
        const float ground = func_00473FE8(GREF(__int128, goal), 0, moby, 2.0f, 4.0f);

        GREF(float, goal + 8u) = ground + c->height * 0.6f;
        way_to(moby, goal, &far);

        if (ground > 0.0f && far >= CIRCLES_LEAST && sees_point(moby, settings, c, goal)) {
            return 1;
        }
    }

    return 0;
}

/* Runs from place to place about whom it fights, and waits at each. */
static void circle(gaddr moby, gaddr settings, const openrac_creature* c) {
    const gaddr goal = settings + OWN_GOAL, runs = settings + OWN_RUNS;
    const int blocked = (GREF(uint32_t, settings + AT_MOTION + MOTION_STATE) & WAY_BLOCKED) != 0;
    const int due = tick(settings + OWN_WAIT);
    const int stops = stands_to_shoot(c);
    float far;

    way_to(moby, goal, &far);

    if (GREF(int32_t, runs) == RUNS_ON && (due || blocked || far < 0.5f)) {
        GREF(int32_t, runs) = stops ? RUNS_THERE : RUNS_NOT;
        GREF(int32_t, settings + OWN_WAIT) =
            stops ? ATTACK_DUE : func_00472590(c->waits_least, c->waits_most);
    } else if (GREF(int32_t, runs) != RUNS_ON) {
        way_to(moby, settings + AT_TARGET + TARGET_AT, &far);

        /* It does not wait where it is too far off, or its shots do not get there. */
        if (due || far > c->circles_far * 1.25f || GREF(int32_t, settings + OWN_BLOCKED)) {
            if (!find_place(moby, settings, c)) {
                walk(moby, c, settings + AT_TARGET + TARGET_AT, far > c->circles_near ? c->speed : 0.0f);
                return;
            }

            GREF(int32_t, settings + OWN_BLOCKED) = 0;
            GREF(int32_t, runs) = RUNS_ON;
            GREF(int32_t, settings + OWN_WAIT) = RUNS_LONGEST;
        }
    }

    if (GREF(int32_t, runs) == RUNS_ON) {
        walk(moby, c, goal, c->speed);
    } else if (stops) {
        stand(moby, c, way_to(moby, settings + AT_TARGET + TARGET_AT, &far));
    } else {
        stand(moby, c, GREF(float, settings + AT_MOTION + MOTION_FACING));
    }
}

/* Goes where it was sent. Returns 0 for one that goes where it likes. */
static int goes_as_sent(gaddr moby, gaddr settings, const openrac_creature* c) {
    const rac4_noted_moby* noted = rac4_noted(moby);
    float far;

    if (noted == NULL || !noted->sent) {
        return 0;
    }

    way_to(moby, settings + OWN_GOAL, &far);

    if (far > SENT_NEAR && c->speed > 0.0f) {
        walk(moby, c, settings + OWN_GOAL, c->roams > 0.0f ? c->roams : c->speed);
    } else {
        const int fights = GREF(uint8_t, moby + MOBY_STATE) == STATE_FIGHTS;

        stand(
            moby, c, fights ? way_to(moby, settings + AT_TARGET + TARGET_AT, &far)
                            : GREF(float, settings + AT_MOTION + MOTION_FACING)
        );
    }

    return 1;
}

void rac4_mounted_send(gaddr moby, const float at[3]) {
    const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS);
    rac4_noted_moby* noted = rac4_noted(moby);

    if (settings != 0 && noted != NULL) {
        memcpy(G(settings + OWN_GOAL), at, 12u);
        noted->sent = 1;
    }
}

static void fight(gaddr moby, gaddr settings, const openrac_creature* c) {
    const gaddr at = settings + AT_TARGET + TARGET_AT;
    float far, near = c->keeps;

    /* An attack moves it by itself (rac4_mounted_act). */
    if (action_of(settings) != 0) {
        return;
    }

    /* What it threw hit its target after it was done with the attack. */
    const openrac_creature_attack* last = attack_of(c, settings);

    if (GREF(int32_t, settings + OWN_HIT) && last != NULL && last->taunt != 0) {
        GREF(int32_t, settings + OWN_HIT) = 0;
        start_phase(moby, settings, PHASE_TAUNT, last->taunt, 0.0f);
        return;
    }

    attack_above(moby, settings, c);

    if (GREF(int32_t, settings + OWN_ABOVE) == ABOVE_NOTHING && tick(settings + OWN_REST)
        && attacks(moby, settings, c)) {
        return;
    }

    if (goes_as_sent(moby, settings, c)) {
        return;
    }

    if (c->circles_far > 0.0f) {
        circle(moby, settings, c);
        return;
    }

    for (int k = 0; k < c->attack_count && c->keeps <= 0.0f; ++k) {
        near = k == 0 || c->attacks[k].reach * 0.8f < near ? c->attacks[k].reach * 0.8f : near;
    }

    const float yaw = way_to(moby, at, &far);

    /* One that flies goes on for a while when it is to stop. */
    if (c->flies && c->acceleration > 0.0f) {
        const float* v = (const float*)G(settings + AT_MOTION + MOTION_VELOCITY);
        const float fast = hypotf(v[0], v[1]) * TICKS;

        near += fast * fast / (2.0f * c->acceleration);
    }

    if (GREF(int32_t, settings + OWN_REST) > 0 && far < c->retreats) {
        go(moby, c, c->retreats - far + 1.0f, yaw + PI, c->speed, clamp_angle(yaw + PI));
        return;
    }

    /* It stands before its target while it cannot attack yet, and goes on where its shots do not get there. */
    if (far < near && (!GREF(int32_t, settings + OWN_BLOCKED) || far < 2.0f)) {
        stand(moby, c, yaw);
    } else {
        walk(moby, c, at, c->speed);
    }
}

/* Goes somewhere about its place, and does something there. */
static void roam(gaddr moby, gaddr settings, const openrac_creature* c) {
    const uint32_t way = GREF(uint32_t, settings + AT_MOTION + MOTION_STATE);
    const gaddr goal = settings + OWN_GOAL;
    const int next = tick(settings + OWN_WAIT);

    if (action_of(settings) != 0) {
        stand(moby, c, GREF(float, settings + AT_MOTION + MOTION_FACING));
        return;
    }

    if (goes_as_sent(moby, settings, c)) {
        return;
    }

    if (next && (way & (WAY_ENDS | WAY_BLOCKED)) == 0) {
        /* It took too long. */
        GREF(__int128, goal) = GREF(__int128, moby + MOBY_POS);
    } else if (next) {
        const float turn = func_004725D8(-PI, PI);
        const float far = func_004725D8(1.0f, c->circles_far > 0.0f ? ROAMS_ABOUT : ROAMS);

        GREF(__int128, goal) = GREF(__int128, settings + OWN_HOME);
        GREF(float, goal) += cosf(turn) * far;
        GREF(float, goal + 4u) += sinf(turn) * far;
        GREF(float, goal + 8u) = func_00473FE8(GREF(__int128, goal), 0, moby, 2.0f, 16.0f);

        /* One that runs about goes on at once more often than not. */
        if (c->fidget_count > 0 && (c->circles_far <= 0.0f || func_00472590(0, 3) == 0)) {
            func_00480FB8(
                (int)moby, c->fidgets[func_00472590(0, c->fidget_count - 1)], 0, 0, 0, 0, 0.0f
            );
        }
    } else {
        walk(moby, c, goal, c->roams);
        return;
    }

    GREF(int32_t, settings + OWN_WAIT) = func_00472590(120, 360);
    stand(moby, c, GREF(float, settings + AT_MOTION + MOTION_FACING));
}

/* ---- One that a player goes about as ---- */

int32_t rac4_mounted_drive(
    int32_t slot, const float walk[2], float yaw, int32_t attack, int32_t jumps, float climb, int32_t* attack_count,
    int32_t* flies, float size[2]
) {
    const gaddr moby = slot >= 0 && rac4_in_level() ? rac4_moby_in(slot) : 0;
    const openrac_creature* c =
        moby != 0 && GREF(uint8_t, moby + MOBY_STATE) < STATE_DEAD ? creature_of(moby) : NULL;

    if (c == NULL || GREF(gaddr, moby + MOBY_SETTINGS) == 0) {
        return -1;
    }

    if (!driven(moby)) {
        s_driven.jump = 0;
        s_driven.rises = 0.0f;
        s_driven.kept = 0;
    }

    *attack_count = 0;
    *flies = c->flies;
    size[0] = c->height * GREF(float, GREF(gaddr, moby + MOBY_SETTINGS) + OWN_SIZE);
    size[1] = c->radius * GREF(float, GREF(gaddr, moby + MOBY_SETTINGS) + OWN_SIZE);

    for (int k = 0; k < c->attack_count; ++k) {
        *attack_count += !c->attacks[k].follows;
    }

    s_driven.moby = moby;
    s_driven.walk[0] = walk[0];
    s_driven.walk[1] = walk[1];
    s_driven.yaw = yaw;
    s_driven.climb = fmaxf(-1.0f, fminf(climb, 1.0f));
    s_driven.attack = attack;
    s_driven.jumps = jumps;
    s_driven.holds = DRIVE_HOLDS;
    return 0;
}

/* Starts the attack the player asks for. */
static int driven_attack(gaddr moby, gaddr settings, const openrac_creature* c) {
    int left = s_driven.attack;

    for (int k = 0; k < c->attack_count && left >= 0; ++k) {
        if (!c->attacks[k].follows && left-- == 0) {
            return start_attack(moby, settings, c, k);
        }
    }

    return 0;
}

/* Takes one that flies up or down, also in an attack; where the player lets go it stays. Its own way through the
 * air goes ahead more than up. */
static void climb(gaddr moby, gaddr settings, const openrac_creature* c) {
    const gaddr pos = moby + MOBY_POS, over = settings + OWN_VELOCITY;
    const float more = s_driven.climb * top_speed(c) - s_driven.rises, gain = DRIVE_GAIN / TICKS;

    s_driven.rises += fmaxf(-gain, fminf(more, gain));

    if (!c->flies || s_driven.rises == 0.0f) {
        return;
    }

    GREF(__int128, over) = GREF(__int128, pos);
    GREF(float, over + 8u) += c->height + DRIVE_LOWEST;

    if (s_driven.rises > 0.0f && !sees_point(moby, settings, c, over)) {
        s_driven.rises = 0.0f;
    }

    const float ground = func_00473FE8(GREF(__int128, pos), 0, moby, 1.0f, LOOKS_DOWN);

    s_driven.kept = 1;
    s_driven.high = GREF(float, pos + 8u) + s_driven.rises / TICKS;
    s_driven.high = ground > 0.0f ? fmaxf(s_driven.high, ground + fminf(c->hover, DRIVE_LOWEST)) : s_driven.high;
    GREF(float, pos + 8u) = s_driven.high;
}

/* Does what the player says: what it would do by itself in a fight. */
static void drive(gaddr moby, gaddr settings, const openrac_creature* c) {
    const gaddr at = settings + AT_TARGET + TARGET_AT;
    const float* walk = s_driven.walk;
    const float aim = s_driven.yaw;
    const float facing = GREF(float, settings + AT_MOTION + MOTION_FACING);
    const float fast = fminf(hypotf(walk[0], walk[1]), 1.0f);
    const float way = fast > 0.0f ? atan2f(walk[1], walk[0]) : facing;
    const float speed = fast <= 0.0f ? 0.0f : fast > DRIVE_RUNS || c->roams <= 0.0f ? c->speed : c->roams;
    float far;

    /* Whom its own eyes found, when that is about where the player looks. */
    if (GREF(gaddr, settings + AT_TARGET + TARGET_CHOSEN) == 0
        || fabsf(clamp_angle(way_to(moby, at, &far) - aim)) > DRIVE_AIMS) {
        GREF(gaddr, settings + AT_TARGET + TARGET_CHOSEN) = 0;
        GREF(__int128, at) = GREF(__int128, moby + MOBY_POS);
        GREF(float, at) += cosf(aim) * DRIVE_AHEAD;
        GREF(float, at + 4u) += sinf(aim) * DRIVE_AHEAD;
        GREF(float, at + 8u) += c->height * 0.5f;
    }

    climb(moby, settings, c);

    if (action_of(settings) != 0 && s_driven.jump == 0) {
        return;
    }

    attack_above(moby, settings, c);

    if (s_driven.jump > 0 || (s_driven.jumps && !c->flies && c->speed > 0.0f)) {
        const openrac_creature_leap leap = {
            .rise = DRIVE_JUMPS, .highest = DRIVE_JUMP_LASTS * 0.5f, .lands = DRIVE_JUMP_LASTS
        };

        if (s_driven.jump == 0 && c->jumps != 0) {
            start_phase(moby, settings, PHASE_JUMPS, c->jumps, 0.0f);
        }

        GREF(int32_t, settings + OWN_LEAPS) = s_driven.jump > 0;
        GREF(float, settings + OWN_LEAP_SPEED) = speed;
        GREF(float, settings + AT_MOTION + MOTION_FACING) = way;
        s_driven.jump = leaps(moby, settings, c, &leap, (float)s_driven.jump * 0.5f)
                                && GREF(int32_t, settings + OWN_LEAPS)
                            ? s_driven.jump + 1
                            : 0;

        if (s_driven.jump == 0 && c->jumps != 0) {
            func_00481100(moby, action_of(settings), 0);
        }

        return;
    }

    if (GREF(int32_t, settings + OWN_ABOVE) == ABOVE_NOTHING && driven_attack(moby, settings, c)) {
        return;
    }

    if (speed > 0.0f) {
        go(moby, c, FLIES_AHEAD, way, speed, way);
    } else {
        stand(moby, c, facing);
    }
}

void rac4_mounted_update(gaddr moby) {
    const openrac_creature* c = creature_of(moby);
    const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS);

    /* One of a mount that is gone since. */
    if (c == NULL || settings == 0) {
        return;
    }

    if (GREF(uint8_t, moby + MOBY_STATE) == STATE_GONE) {
        if (c->dies == OPENRAC_DIES_SPLASHES) {
            GREF(__int128, settings + OWN_LINE) = GREF(__int128, moby + MOBY_POS);
            GREF(float, settings + OWN_LINE + 8u) += c->height * 0.5f;
            rac4_mounted_splash(settings + OWN_LINE, settings + OWN_VELOCITY, c->splash, c->splash_colour);
        }

        rac4_delete_parts(moby);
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
    if (func_00483368(moby)) {
        const gaddr reaction = settings + AT_REACTION;

        GREF(int32_t, settings + OWN_ABOVE) = ABOVE_NOTHING;
        s_driven.jump = driven(moby) ? 0 : s_driven.jump;

        /* The game ends a reaction that lies still for a second. These play to their end. */
        if (GREF(uint8_t, reaction + REACTION_PHASE) == REACTION_LANDED
            || GREF(float, reaction + REACTION_HIGHEST) < 0.0f) {
            GREF(uint8_t, reaction + REACTION_STILL) = 0;
        }

        /* One whose fall comes to no end, as it hangs in the air or is caught on something. */
        if (GREF(float, settings + AT_DAMAGE) <= 0.0f && ++GREF(int32_t, settings + OWN_DYING) > DYING_LONGEST) {
            func_00473A88(moby, STATE_GONE, -1);
        }
    } else if (falls(moby, settings, c)) {
        /* It does nothing before it is down. */
    } else if (driven(moby)) {
        --s_driven.holds;

        if (state != STATE_FIGHTS) {
            func_00481100(moby, action_of(settings), 0);
            func_00473A88(moby, STATE_FIGHTS, -1);
        }

        drive(moby, settings, c);
    } else {
        if (sees && state == STATE_ROAMS) {
            func_00481100(moby, action_of(settings), 0);
            func_00473A88(moby, STATE_FIGHTS, -1);
            GREF(int32_t, settings + OWN_RUNS) = RUNS_NOT;
            GREF(int32_t, settings + OWN_WAIT) = 0;

            if (c->notices != 0 && func_004725D8(0.0f, 1.0f) < c->notices_often) {
                start_phase(moby, settings, PHASE_NOTICES, c->notices, 0.0f);
            }
        } else if (!sees && state == STATE_FIGHTS && action_of(settings) == 0) {
            GREF(__int128, settings + OWN_HOME) = GREF(__int128, moby + MOBY_POS);
            GREF(__int128, settings + OWN_GOAL) = GREF(__int128, moby + MOBY_POS);
            func_00473A88(moby, STATE_ROAMS, -1);
        }

        if (GREF(uint8_t, moby + MOBY_STATE) == STATE_FIGHTS) {
            fight(moby, settings, c);
        } else if (GREF(uint8_t, moby + MOBY_STATE) == STATE_ROAMS) {
            GREF(int32_t, settings + OWN_ABOVE) = ABOVE_NOTHING;
            roam(moby, settings, c);
        }
    }

    look(moby, settings, c);
    func_00486E68(moby);
    func_004771B0(moby, 0);
    func_L01_00593D50(
        moby, (float)GREF(int16_t, moby + MOBY_DRAW_DISTANCE),
        GREF(float, settings + AT_MOTION + MOTION_GROUND), 0.0f
    );
    wear(moby, c->palette[side_of(moby, settings)]);
    shed(moby, settings, c);
    hold(moby, settings, c);
    rac4_mounted_blades(
        moby, c, side_of(moby, settings), GREF(uint8_t, moby + MOBY_STATE) == STATE_FIGHTS,
        action_of(settings) != 0
    );
}
