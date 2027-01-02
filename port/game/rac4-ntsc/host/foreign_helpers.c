/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: Gleeman Vox's helpers by themselves. His fight keeps them hidden in groups of its level and
 * sends one out by hand (control_boss_throw_group_member, control_boss_activate_reserve_moby), at a hero of
 * the campaign, over a floor at a height written in their code. Here each is sent out as it is made, at
 * whoever it is to fight, over the ground there is.
 *
 *   the spider bot   (chasing_bomb_update_l15) unfolds, runs after its target and blows up beside it
 *   the drones       (circling_drone_update_l15) close a ring round their target and sweep it with beams
 *
 * And a Vox made by a mod has those and the cameras over his arena, which he throws (arena_missile_update_l15),
 * as he has in his own.
 *
 * And the Blade Balls a Striker throws with that ability (turret_throw_projectile), which only one of an
 * encounter does, out of a store that many levels have none of: here each is made as it is thrown. */
#include "foreign_helpers.h"

#include <math.h>
#include <string.h>

#include "foreign_arena.h"
#include "foreign_class.h"
#include "rac4_game.h"

int32_t rac4_slot_of(gaddr moby);
int func_00441088(gaddr from, gaddr to, int what, gaddr skip, int extra); /* coll_test_line */
void func_0046BDD0(gaddr moby);                                           /* moby_delete */
void func_004737F0(gaddr moby, int sequence, float frame);                /* moby_set_anim_frame */
void func_00473A88(gaddr moby, int state, int behaviour);                 /* moby_set_state */
void func_L00_005F15B8(int moby);                                         /* frame_queue_push */
void func_L15_004E62B0(int group);                                        /* group_ring_link */

/* moby_approach_goal and drone_group_ring_draw (libraries.tsv, wrap). */
void func_L15_004E6188(gaddr moby);
void func_L15_004E6188__game(gaddr moby);
void func_L15_004E6978(gaddr moby);
void func_L15_004E6978__game(gaddr moby);

/* turret_fire_lead_shot (libraries.tsv, wrap), and moby_joint_world_position. */
void func_L01_0045A690(gaddr moby);
void func_L01_0045A690__game(gaddr moby);
void func_0046C978(gaddr moby, int joint, gaddr at);

#define BOT 9736
#define DRONE 9896
#define CAMERA 8269
#define VOX 9734
#define HELPERS_LEVEL 15

enum {
    MOBY_SIZE = 0x100,
    MOBY_POS = 0x10,
    MOBY_STATE = 0x20,
    MOBY_CLASS_DATA = 0x24,
    MOBY_UPDATE_DISTANCE = 0x30,
    MOBY_MODE = 0x34,
    MOBY_STATE_TIME = 0x6A,
    MOBY_SCALE = 0x70,
    MOBY_COLLISION = 0x98,
    MOBY_SETTINGS = 0xAC,
    MOBY_PARENT = 0xB8,
    MOBY_ROT = 0xF0
};

/* A class's data: what goes to its mobys as they are shown. */
enum { CLASS_COLLISION = 0x10, CLASS_MODE = 0x44 };

#define STATE_DEAD 0x80u
#define MODE_STORED 0x41u /* hidden and still */
#define MODE_SHOWN 0x1000u
#define FRAME_COUNT 0x0021DDB8u
#define MOBYS 0x002213F4u
#define MOBYS_END 0x00221410u
/* Where the last line hit, and what: no ground below 0 (collision_hit). */
#define LINE_SURFACE 0x0023975Cu
#define LINE_POINT 0x00239760u
/* The groups of mobys by number: a list of places in the moby table, the last with its top bit set. One with
 * helpers made here has them in the first three while its code runs, and the level has its own back after. */
#define GROUPS 0x002641A0u
#define GROUP_LAST 0x0022143Cu
#define GROUP_END 0x8000u
enum { GROUP_BOTS, GROUP_DRONES, GROUP_CAMERAS, GROUPS_OURS };
#define GROUP_MOST 16

/* In a helper's settings: its health, the most of it. */
enum { VARS_HEALTH = 0x50, VARS_HEALTH_MOST = 0x54 };

/* A spider bot's states, and in its settings whom it is after and that one's record, as a hero's. */
enum { BOT_THROWN = 1, BOT_LANDED = 2, BOT_RUNS = 4, BOT_GONE = 6 };
enum { BOT_TARGET = 0x214, BOT_HERO = 0x218 };
/* When one blew up last: two do not within 47 frames, for the hero's sake. */
#define BOT_BLEW_UP 0x00222168u
#define BOT_APART 48
#define BOT_BESIDE 2.5f
#define BOT_BESIDE_ABOVE 3.0f
#define BOT_SCALE 1.5f
/* One thrown lands at the height of Vox's floor, or on what it hits: it flies this much higher while its code
 * runs, where neither is, and lands here. */
#define BOT_LIFT 1000.0f
#define BOT_FEET 0.3f

/* A drone's states, and in its settings its goal, what it circles, its group, how fast it is, how far it is
 * round the ring, its banking and the sound of its engine (control_boss_activate_reserve_moby). */
enum { DRONE_COMES = 1, DRONE_IN_RING = 3, DRONE_GONE = 7 };
enum {
    DRONE_GOAL = 0xE0,
    DRONE_CENTRE = 0xF0,
    DRONE_GROUP = 0xF8,
    DRONE_SPEED = 0xFC,
    DRONE_BANK = 0x110,
    DRONE_BANK_GOAL = 0x114,
    DRONE_SOUND = 0x128
};
#define DRONES 6 /* in a ring; with fewer than three left they give up */
#define DRONE_ABOVE 1.0f /* as over Vox's floor */
#define DRONES_FRAME 0x0022216Cu /* the last frame that a group was looked after */
#define DRONE_START_SPEED 0.8333334f
#define DRONE_BANK_START 0.41887906f
#define DRONE_BANK_TURN 0.104719765f

/* A camera's states, and in its settings where it hangs and whom it looks at. Bursting it is put at the height
 * of Vox's floor. */
enum { CAMERA_WAITS = 1, CAMERA_FALLS = 3, CAMERA_BURSTS = 4 };
enum { CAMERA_HOME = 0x00, CAMERA_TARGET = 0x64 };
#define CAMERA_FLOOR 501.0f
#define CAMERAS 6
#define CAMERA_AWAY 18.0f
#define CAMERA_HEIGHT 13.0f
#define CAMERA_HIGHER 3.0f
#define CAMERA_SHORT 0.8f /* as far to one as to the wall or roof that is in the way */

/* Vox's states in which he sends bots and drones, and in his settings the groups he takes them and the cameras
 * from. */
enum { VOX_DROPS = 4, VOX_DROPS_TOO = 7, VOX_SENDS = 8 };
enum { VOX_BOTS = 0x270, VOX_DRONES = 0x274, VOX_CAMERAS = 0x278 };
#define VOX_BOTS_MOST 10
#define VOX_BOTS_READY 2
#define VOX_DRONES_MOST 12

/* A Striker's ability to throw Blade Balls, its state as it does, and in its settings its enemy, its weapon
 * and that it throws them. */
#define BALL 2460
#define KIT_BALLS 12u
#define STRIKER_THROWS 20
enum { STRIKER_ENEMY = 0x320, STRIKER_WEAPON = 0x5F0, STRIKER_BALLS = 0x617 };
/* A ball's state as it flies there and its speed then (flyer_spawn). Levels that have them. */
#define BALL_UP 1 /* and the one it is in once set up */
#define BALL_THROWN 7
#define BALL_SPEED 0x530u
#define BALL_LEVELS 0xE506u
#define BALL_LEVEL 8
#define BALLS_MOST 3 /* of one Striker */
#define BALLS_THROWN 8
#define BALL_ARENA 40.0f
/* The throw: how fast, a frame, what pulls it down, and how far off the way the weapon faces. */
#define THROW_SPEED 0.33333334f
#define THROW_GRAVITY 0.0033333334f
#define THROW_TURN 0.5235988f

/* After a helper's settings: the place it goes to when it has nobody to fight, as a moby, and room for a
 * line. */
#define SPOT RAC4_ARENA_AT
#define LINE (RAC4_ARENA_AT + 0x100u)

#define LOOK_EVERY 16
#define LOOK_REACH 70.0f
/* With nobody about it goes round the place it was made at. */
#define ROUND_RADIUS 4.0f
#define ROUND_AHEAD 0.7f
#define GRAVITY 0.008f
#define FALL_MOST 0.6f
#define GROUND_BELOW 60.0f
#define PI 3.14159265f

/* What is known of each, by its place in the moby table. */
static struct {
    gaddr target;
    float home[3];
    float falls;   /* how fast, a frame */
    uint8_t ours;  /* made by a mod, or for one that was */
    uint8_t out;   /* and sent out */
    uint8_t looks; /* updates until it looks for a target */
    gaddr leader;  /* whose it is: of a ring the first drone, or Vox; 0 for nobody's */
} s_helpers[RAC4_MOBYS_NOTED];

static uint32_t s_blew_up;
/* The groups of one with helpers, while its code runs: where they are, and what the level has there. */
static gaddr s_lists;
static gaddr s_was_lists[GROUPS_OURS];
static int32_t s_was_last;
static int s_groups_in;
/* What the update that runs is of, 0 for none of ours, how much higher the bot is meanwhile, and where that or
 * the camera was. */
static gaddr s_runs;
static float s_lifted;
static float s_was_z;

/* The balls thrown in this frame, and those made that fly as soon as they are set up. */
static struct {
    gaddr striker, ball;
    float from[3], speed[3];
} s_thrown[BALLS_THROWN];
static gaddr s_muzzle;

/* Whether `moby` is one of those, made by a mod or for one that was. */
static int is_ours(gaddr moby) {
    const int oclass = GREF(int16_t, moby + MOBY_OCLASS);
    const int32_t slot = rac4_slot_of(moby);
    const rac4_noted_moby* noted = rac4_noted(moby);

    return (oclass == BOT || oclass == DRONE || oclass == CAMERA || oclass == VOX) && slot >= 0
           && slot < RAC4_MOBYS_NOTED && GREF(uint8_t, moby + MOBY_STATE) < STATE_DEAD
           && noted != NULL && noted->level != 0 && s_helpers[slot].ours;
}

static int is_out(gaddr moby) { return is_ours(moby) && s_helpers[rac4_slot_of(moby)].out; }

static gaddr leader_of(gaddr moby) { return s_helpers[rac4_slot_of(moby)].leader; }

static float flat_distance(gaddr a, gaddr b) {
    return hypotf(
        GREF(float, a + MOBY_POS) - GREF(float, b + MOBY_POS),
        GREF(float, a + MOBY_POS + 4u) - GREF(float, b + MOBY_POS + 4u)
    );
}

/* `moby`, hidden in the store it went to with its first update, is there again. */
static void show(gaddr moby) {
    const gaddr data = GREF(gaddr, moby + MOBY_CLASS_DATA);
    const gaddr vars = GREF(gaddr, moby + MOBY_SETTINGS);

    GREF(uint16_t, moby + MOBY_MODE) &= (uint16_t)~MODE_STORED;
    GREF(uint16_t, moby + MOBY_MODE) |= (uint16_t)(GREF(uint16_t, data + CLASS_MODE) & MODE_SHOWN);
    GREF(int32_t, moby + MOBY_COLLISION) = GREF(int32_t, data + CLASS_COLLISION);
    GREF(float, vars + VARS_HEALTH) = (float)GREF(int32_t, vars + VARS_HEALTH_MOST);
}

/* Notes `moby` as one of `leader`'s, and whether it is sent out from where it stands. */
static void note_ours(gaddr moby, gaddr leader, int out) {
    const int32_t slot = rac4_slot_of(moby);

    memset(&s_helpers[slot], 0, sizeof s_helpers[slot]);
    memcpy(s_helpers[slot].home, G(moby + MOBY_POS), sizeof s_helpers[slot].home);
    s_helpers[slot].ours = 1;
    s_helpers[slot].out = (uint8_t)out;
    s_helpers[slot].leader = leader;
}

/* ---- The groups ---- */

static int group_of(gaddr moby) {
    switch (GREF(int16_t, moby + MOBY_OCLASS)) {
        case BOT:
            return GROUP_BOTS;
        case DRONE:
            return GROUP_DRONES;
        default:
            return GROUP_CAMERAS;
    }
}

/* The groups of `leader` go in for the level's first, in the program that runs. */
static void enter_groups(gaddr leader) {
    const gaddr end = GREF(gaddr, OPENRAC_DATA(MOBYS_END));
    uint32_t count[GROUPS_OURS] = {0};

    if (s_groups_in) {
        return;
    }

    if (s_lists == 0) {
        s_lists = openrac_guest_static(GROUPS_OURS * (GROUP_MOST + 1u) * 2u);
    }

    for (gaddr m = GREF(gaddr, OPENRAC_DATA(MOBYS)); m != 0 && m < end; m += MOBY_SIZE) {
        if (m == leader && GREF(int16_t, m + MOBY_OCLASS) == VOX) {
            continue;
        }

        if (!is_ours(m) || leader_of(m) != leader) {
            continue;
        }

        const int group = group_of(m);

        if (count[group] < GROUP_MOST) {
            GREF(uint16_t, s_lists + (uint32_t)group * (GROUP_MOST + 1u) * 2u + 2u + 2u * count[group]++) =
                (uint16_t)rac4_slot_of(m);
        }
    }

    s_was_last = GREF(int32_t, OPENRAC_DATA(GROUP_LAST));
    GREF(int32_t, OPENRAC_DATA(GROUP_LAST)) =
        s_was_last < GROUPS_OURS - 1 ? GROUPS_OURS - 1 : s_was_last;

    for (uint32_t k = 0; k < GROUPS_OURS; ++k) {
        const gaddr list = s_lists + k * (GROUP_MOST + 1u) * 2u, at = OPENRAC_DATA(GROUPS) + k * 4u;

        /* One before the first is read too. */
        GREF(uint16_t, list) = GROUP_END;
        GREF(uint16_t, list + 2u * count[k]) |= GROUP_END;
        s_was_lists[k] = GREF(gaddr, at);
        GREF(gaddr, at) = count[k] != 0 ? list + 2u : 0;
    }

    s_groups_in = 1;
}

static void leave_groups(void) {
    if (!s_groups_in) {
        return;
    }

    for (uint32_t k = 0; k < GROUPS_OURS; ++k) {
        GREF(gaddr, OPENRAC_DATA(GROUPS) + k * 4u) = s_was_lists[k];
    }

    GREF(int32_t, OPENRAC_DATA(GROUP_LAST)) = s_was_last;
    s_groups_in = 0;
}

/* ---- The drones' ring ---- */

/* Returns the first drone of `leader` that is sent out, 0 for none: it looks after the ring. */
static gaddr first_drone(gaddr leader) {
    const gaddr end = GREF(gaddr, OPENRAC_DATA(MOBYS_END));

    for (gaddr m = GREF(gaddr, OPENRAC_DATA(MOBYS)); m != 0 && m < end; m += MOBY_SIZE) {
        if (GREF(int16_t, m + MOBY_OCLASS) == DRONE && is_out(m) && leader_of(m) == leader
            && GREF(uint8_t, m + MOBY_STATE) != DRONE_GONE) {
            return m;
        }
    }

    return 0;
}

/* Sends out one drone of a ring (control_boss_activate_reserve_moby), the `k`-th, from beside `leader`. */
static void send_drone(gaddr moby, gaddr leader, int k) {
    const gaddr vars = GREF(gaddr, moby + MOBY_SETTINGS);
    const float angle = (float)k * 2.0f * PI / DRONES;

    show(moby);
    note_ours(moby, leader, 1);
    GREF(uint8_t, moby + MOBY_UPDATE_DISTANCE) = 0xFF;
    memcpy(G(moby + MOBY_POS), G(leader + MOBY_POS), 12);
    memcpy(G(vars + DRONE_GOAL), G(moby + MOBY_POS), 16);
    GREF(float, vars + DRONE_GOAL) += cosf(angle) * 3.0f;
    GREF(float, vars + DRONE_GOAL + 4u) += sinf(angle) * 3.0f;
    GREF(float, vars + DRONE_GOAL + 8u) += DRONE_ABOVE + 1.0f;
    GREF(gaddr, vars + DRONE_CENTRE) = vars + SPOT;
    GREF(int32_t, vars + DRONE_GROUP) = GROUP_DRONES;
    GREF(float, vars + DRONE_SPEED) = DRONE_START_SPEED;
    GREF(float, vars + DRONE_BANK) = DRONE_BANK_START;
    GREF(float, vars + DRONE_BANK_GOAL) = DRONE_BANK_TURN;
    GREF(int32_t, vars + DRONE_SOUND) = -1;
    func_00473A88(moby, DRONE_COMES, -1);
}

/* The leader of a ring is the one the mod knows: shot down, it takes the place of another, which goes in its
 * stead. */
static void replace_leader(gaddr leader) {
    const gaddr end = GREF(gaddr, OPENRAC_DATA(MOBYS_END));

    for (gaddr m = GREF(gaddr, OPENRAC_DATA(MOBYS)); m != 0 && m < end; m += MOBY_SIZE) {
        if (m == leader || GREF(int16_t, m + MOBY_OCLASS) != DRONE || !is_out(m)
            || leader_of(m) != leader || GREF(uint8_t, m + MOBY_STATE) == DRONE_GONE) {
            continue;
        }

        const gaddr to = GREF(gaddr, leader + MOBY_SETTINGS), from = GREF(gaddr, m + MOBY_SETTINGS);
        const gaddr centre = GREF(gaddr, from + DRONE_CENTRE);

        show(leader);
        memcpy(G(leader + MOBY_POS), G(m + MOBY_POS), 16);
        memcpy(G(leader + MOBY_ROT), G(m + MOBY_ROT), 16);
        memcpy(G(to + DRONE_GOAL), G(from + DRONE_GOAL), DRONE_SOUND + 4u - DRONE_GOAL);
        GREF(float, to + VARS_HEALTH) = GREF(float, from + VARS_HEALTH);
        GREF(gaddr, to + DRONE_CENTRE) = centre == from + SPOT ? to + SPOT : centre;
        func_00473A88(leader, GREF(uint8_t, m + MOBY_STATE), -1);
        func_0046BDD0(m);
        return;
    }
}

/* ---- Vox ---- */

/* Hangs the cameras round `vox`, where there is room for them. */
static void hang_cameras(gaddr vox) {
    for (int k = 0; k < CAMERAS; ++k) {
        const gaddr camera = rac4_make_member(CAMERA, vox);

        if (camera == 0) {
            return;
        }

        const gaddr vars = GREF(gaddr, camera + MOBY_SETTINGS), at = camera + MOBY_POS;
        const gaddr from = GREF(gaddr, vox + MOBY_SETTINGS) + LINE;
        const float angle = ((float)k + 0.5f) * 2.0f * PI / CAMERAS;

        memcpy(G(from), G(vox + MOBY_POS), 16);
        memcpy(G(from + 16u), G(vox + MOBY_POS), 16);
        GREF(float, from + 8u) += 2.0f;
        GREF(float, from + 16u) += cosf(angle) * CAMERA_AWAY;
        GREF(float, from + 20u) += sinf(angle) * CAMERA_AWAY;
        GREF(float, from + 24u) += CAMERA_HEIGHT + CAMERA_HIGHER * (float)(k % 3);

        const int hit = func_00441088(from, from + 16u, 0, vox, 0);

        for (uint32_t i = 0; i < 12u; i += 4u) {
            const float start = GREF(float, from + i);

            GREF(float, at + i) = hit ? start + (RAC4_HERE(float, LINE_POINT + i) - start) * CAMERA_SHORT
                                      : GREF(float, from + 16u + i);
        }

        memcpy(G(vars + CAMERA_HOME), G(at), 12);
        note_ours(camera, vox, 1);
    }
}

/* Makes the helper that `vox` sends next, one an update, as he is about to. */
static void stock(gaddr vox) {
    const int state = GREF(uint8_t, vox + MOBY_STATE);
    const int drops = state == VOX_DROPS || state == VOX_DROPS_TOO;
    const gaddr end = GREF(gaddr, OPENRAC_DATA(MOBYS_END));
    const int oclass = drops ? BOT : DRONE;
    int all = 0, ready = 0;

    if (!drops && state != VOX_SENDS) {
        return;
    }

    for (gaddr m = GREF(gaddr, OPENRAC_DATA(MOBYS)); m != 0 && m < end; m += MOBY_SIZE) {
        if (GREF(int16_t, m + MOBY_OCLASS) == oclass && is_ours(m) && leader_of(m) == vox) {
            ++all;
            ready += !s_helpers[rac4_slot_of(m)].out;
        }
    }

    if (all < (drops ? VOX_BOTS_MOST : VOX_DRONES_MOST) && (!drops || ready < VOX_BOTS_READY)) {
        const gaddr made = rac4_make_member(oclass, vox);

        if (made != 0) {
            note_ours(made, vox, 0);
        }
    }
}

/* ---- The Striker's Blade Balls ---- */

/* Whether `moby` is a Striker, of any of their looks, made with that ability. */
static int throws_balls(gaddr moby) {
    const rac4_noted_moby* noted = rac4_noted(moby);
    const uint32_t kit = noted != NULL ? noted->kit : 0;

    if ((kit & 15u) != KIT_BALLS && (kit >> 4 & 15u) != KIT_BALLS && (kit >> 8 & 15u) != KIT_BALLS) {
        return 0;
    }

    switch (GREF(int16_t, moby + MOBY_OCLASS)) {
        case 8496:
        case 9325:
        case 9935:
        case 9937:
        case 9940:
        case 9943:
            return 1;
        default:
            return 0;
    }
}

/* Notes the throw of a ball by `striker` at its enemy. Returns 0 when it has enough of them out. */
static int throw_ball(gaddr striker) {
    const gaddr vars = GREF(gaddr, striker + MOBY_SETTINGS), weapon = GREF(gaddr, vars + STRIKER_WEAPON);
    const gaddr enemy = GREF(gaddr, vars + STRIKER_ENEMY), end = GREF(gaddr, OPENRAC_DATA(MOBYS_END));
    int out = 0, k = 0;

    for (gaddr m = GREF(gaddr, OPENRAC_DATA(MOBYS)); m != 0 && m < end; m += MOBY_SIZE) {
        const rac4_noted_moby* noted = rac4_noted(m);

        out += GREF(int16_t, m + MOBY_OCLASS) == BALL && noted != NULL && noted->maker == striker
               && GREF(uint8_t, m + MOBY_STATE) < STATE_DEAD;
    }

    while (k < BALLS_THROWN && s_thrown[k].striker != 0) {
        ++k;
    }

    if (out >= BALLS_MOST || k == BALLS_THROWN || weapon == 0 || enemy == 0) {
        return 0;
    }

    if (s_muzzle == 0) {
        s_muzzle = openrac_guest_static(16);
    }

    func_0046C978(weapon, 1, s_muzzle);

    const float* from = (const float*)G(s_muzzle);
    const float* to = (const float*)G(enemy + MOBY_POS);
    const float away = hypotf(to[0] - from[0], to[1] - from[1]);
    const float time = (away > 1.0f ? away : 1.0f) / THROW_SPEED;
    const float faces = GREF(float, weapon + MOBY_ROT + 8u);
    float turn = remainderf(atan2f(to[1] - from[1], to[0] - from[0]) - faces, 2.0f * PI);

    turn = turn > THROW_TURN ? THROW_TURN : turn < -THROW_TURN ? -THROW_TURN : turn;
    memcpy(s_thrown[k].from, from, sizeof s_thrown[k].from);
    s_thrown[k].striker = striker;
    s_thrown[k].ball = 0;
    s_thrown[k].speed[0] = cosf(faces + turn) * THROW_SPEED;
    s_thrown[k].speed[1] = sinf(faces + turn) * THROW_SPEED;
    s_thrown[k].speed[2] = (to[2] + 1.0f - from[2]) / time + 0.5f * THROW_GRAVITY * time;
    return 1;
}

/* turret_fire_lead_shot: what a Striker of no encounter does where it is to throw a ball. */
void func_L01_0045A690(gaddr moby) {
    if (rac4_updating() != moby || !throws_balls(moby)
        || GREF(uint8_t, moby + MOBY_STATE) != STRIKER_THROWS || !throw_ball(moby)) {
        func_L01_0045A690__game(moby);
    }
}

/* Between the game's updates: makes the balls that were thrown, on the side of who threw them. */
void rac4_helper_tick(void) {
    for (int k = 0; k < BALLS_THROWN; ++k) {
        const gaddr striker = s_thrown[k].striker;
        const rac4_noted_moby* of = striker != 0 ? rac4_noted(striker) : NULL;
        openrac_game_spawn_from spawn = {0};

        /* The striker or the ball is gone since. */
        if (striker != 0
            && (!throws_balls(striker)
                || (s_thrown[k].ball != 0
                    && (GREF(int16_t, s_thrown[k].ball + MOBY_OCLASS) != BALL
                        || GREF(uint8_t, s_thrown[k].ball + MOBY_STATE) >= STATE_DEAD)))) {
            s_thrown[k].striker = 0;
            continue;
        }

        if (of == NULL || s_thrown[k].ball != 0) {
            continue;
        }

        const int level = of->level - 1;

        spawn.oclass = BALL;
        spawn.level = level > 0 && level < 16 && (BALL_LEVELS >> level & 1u) != 0 ? level : BALL_LEVEL;
        spawn.flags = OPENRAC_GAME_SPAWN_FROM_ALONE
                      | (of->side == RAC4_SIDE_HEROS     ? OPENRAC_GAME_SPAWN_FROM_FRIENDLY
                         : of->side == RAC4_SIDE_ENEMIES ? OPENRAC_GAME_SPAWN_FROM_HOSTILE
                                                         : 0u)
                      | (of->no_hero ? OPENRAC_GAME_SPAWN_FROM_NO_HERO : 0u);
        memcpy(spawn.position, s_thrown[k].from, sizeof spawn.position);
        memcpy(spawn.centre, s_thrown[k].from, sizeof spawn.centre);
        spawn.extent[0] = spawn.extent[1] = spawn.extent[2] = BALL_ARENA;

        const int32_t slot = rac4_moby_spawn_from(&spawn);
        const gaddr ball = slot >= 0 ? rac4_moby_in(slot) : 0;

        if (ball == 0) {
            s_thrown[k].striker = 0;
            continue;
        }

        s_thrown[k].ball = ball;
        rac4_noted(ball)->maker = striker;
        rac4_noted(ball)->fight_all = of->fight_all;
    }
}

/* Before an update of `ball`: it flies, when it is one that was thrown and is up. */
static void fly_ball(gaddr ball) {
    for (int k = 0; k < BALLS_THROWN; ++k) {
        if (s_thrown[k].striker != 0 && s_thrown[k].ball == ball
            && GREF(uint8_t, ball + MOBY_STATE) == BALL_UP) {
            memcpy(G(ball + MOBY_POS), s_thrown[k].from, sizeof s_thrown[k].from);
            memcpy(G(GREF(gaddr, ball + MOBY_SETTINGS) + BALL_SPEED), s_thrown[k].speed, 12);
            GREF(gaddr, ball + MOBY_PARENT) = s_thrown[k].striker;
            func_00473A88(ball, BALL_THROWN, -1);
            s_thrown[k].striker = 0;
        }
    }
}

/* ---- What they do alike ---- */

void rac4_helper_setup(gaddr moby) {
    const int oclass = GREF(int16_t, moby + MOBY_OCLASS);

    if (rac4_noted(moby) == NULL || GREF(gaddr, moby + MOBY_SETTINGS) == 0) {
        return;
    }

    if (oclass == VOX) {
        note_ours(moby, moby, 1);
        hang_cameras(moby);
        return;
    }

    if (oclass == BOT) {
        show(moby);
        note_ours(moby, 0, 1);
        GREF(float, moby + MOBY_SCALE) *= BOT_SCALE;
        func_004737F0(moby, 0, 0.0f);
        func_00473A88(moby, BOT_LANDED, -1);
        return;
    }

    if (oclass != DRONE) {
        if (oclass == CAMERA) {
            s_helpers[rac4_slot_of(moby)].ours = 0; /* it hangs where it was put */
        }

        return;
    }

    send_drone(moby, moby, 0);

    for (int k = 1; k < DRONES; ++k) {
        const gaddr other = rac4_make_member(DRONE, moby);

        if (other != 0) {
            send_drone(other, moby, k);
        }
    }

    enter_groups(moby);
    func_L15_004E62B0(GROUP_DRONES);
    leave_groups();
}

/* Puts the place `moby` goes to when it has nobody to fight: for a bot ahead of it on a circle round where it
 * was made, for a drone in the middle of it. */
static gaddr put_spot(gaddr moby, int32_t slot, int round) {
    const gaddr vars = GREF(gaddr, moby + MOBY_SETTINGS), spot = vars + SPOT;
    const float* home = s_helpers[slot].home;
    float radius = 0.0f, angle = 0.0f;

    if (round) {
        radius = ROUND_RADIUS;
        angle = atan2f(GREF(float, moby + MOBY_POS + 4u) - home[1], GREF(float, moby + MOBY_POS) - home[0])
                + ROUND_AHEAD;
    }

    GREF(float, spot + MOBY_POS) = home[0] + cosf(angle) * radius;
    GREF(float, spot + MOBY_POS + 4u) = home[1] + sinf(angle) * radius;
    GREF(float, spot + MOBY_POS + 8u) = round ? GREF(float, moby + MOBY_POS + 8u) : home[2];
    GREF(float, spot + MOBY_POS + 12u) = 1.0f;
    return spot;
}

/* Returns whom `moby` is after, 0 for nobody. */
static gaddr find_target(gaddr moby, int32_t slot) {
    gaddr target = s_helpers[slot].target;

    if (s_helpers[slot].looks-- == 0 || target == 0 || GREF(uint8_t, target + MOBY_STATE) >= STATE_DEAD) {
        s_helpers[slot].looks = LOOK_EVERY;
        target = rac4_nearest_foe(moby, LOOK_REACH);
        s_helpers[slot].target = target;
    }

    return target;
}

static void before_bot(gaddr moby, int32_t slot) {
    const uint32_t now = GREF(uint32_t, FRAME_COUNT);
    const gaddr vars = GREF(gaddr, moby + MOBY_SETTINGS), target = find_target(moby, slot);
    const int beside = target != 0 && flat_distance(moby, target) < BOT_BESIDE
                       && fabsf(GREF(float, moby + MOBY_POS + 8u) - GREF(float, target + MOBY_POS + 8u))
                              < BOT_BESIDE_ABOVE;

    GREF(gaddr, vars + BOT_TARGET) = target != 0 ? target : put_spot(moby, slot, 1);
    GREF(gaddr, vars + BOT_HERO) = rac4_hero_here();
    /* It blows up at whatever it runs into: only beside its target here, not at its own kind. */
    GREF(uint32_t, OPENRAC_LDATA(HELPERS_LEVEL, BOT_BLEW_UP)) =
        beside && now - s_blew_up >= BOT_APART ? 0u : now;

    if (GREF(uint8_t, moby + MOBY_STATE) == BOT_THROWN) {
        s_lifted = BOT_LIFT;
        s_was_z = GREF(float, moby + MOBY_POS + 8u);
        GREF(float, moby + MOBY_POS + 8u) += BOT_LIFT;
    }
}

static void before_drone(gaddr moby, int32_t slot) {
    const uint32_t now = GREF(uint32_t, FRAME_COUNT);
    const gaddr vars = GREF(gaddr, moby + MOBY_SETTINGS), leader = s_helpers[slot].leader;
    const int32_t first = rac4_slot_of(leader);
    /* One target for all of them, which their leader picks. */
    const gaddr target =
        leader == moby ? find_target(moby, slot) : first >= 0 ? s_helpers[first].target : 0;

    GREF(gaddr, vars + DRONE_CENTRE) = target != 0 ? target : put_spot(moby, slot, 0);
    GREF(int32_t, vars + DRONE_GROUP) = GROUP_DRONES;

    if (target == 0 && GREF(uint8_t, moby + MOBY_STATE) == DRONE_IN_RING) {
        GREF(uint16_t, moby + MOBY_STATE_TIME) = 0; /* nobody to sweep */
    }

    enter_groups(leader);
    /* One group is looked after a frame, by the first of its drones: each ring by its own here. */
    GREF(uint32_t, OPENRAC_LDATA(HELPERS_LEVEL, DRONES_FRAME)) =
        first_drone(leader) == moby ? now - 1u : now;
}

void rac4_helper_before(gaddr moby) {
    s_lifted = 0.0f;
    s_runs = 0;

    if (throws_balls(moby) && GREF(gaddr, moby + MOBY_SETTINGS) != 0) {
        GREF(uint8_t, GREF(gaddr, moby + MOBY_SETTINGS) + STRIKER_BALLS) = 1;
    } else if (GREF(int16_t, moby + MOBY_OCLASS) == BALL) {
        fly_ball(moby);
    }

    /* One in its first update may be in the place of another that is gone. */
    if (!is_ours(moby)
        || (GREF(uint8_t, moby + MOBY_STATE) == 0 && GREF(int16_t, moby + MOBY_OCLASS) != VOX)) {
        return;
    }

    s_runs = moby;

    const int32_t slot = rac4_slot_of(moby);
    const int oclass = GREF(int16_t, moby + MOBY_OCLASS), state = GREF(uint8_t, moby + MOBY_STATE);
    const gaddr vars = GREF(gaddr, moby + MOBY_SETTINGS);

    if (oclass == VOX) {
        GREF(int32_t, vars + VOX_BOTS) = GROUP_BOTS;
        GREF(int32_t, vars + VOX_DRONES) = GROUP_DRONES;
        GREF(int32_t, vars + VOX_CAMERAS) = GROUP_CAMERAS;
        find_target(moby, slot);
        stock(moby);
        enter_groups(moby);
        return;
    }

    if (oclass == CAMERA) {
        const int32_t first = rac4_slot_of(s_helpers[slot].leader);

        s_was_z = GREF(float, moby + MOBY_POS + 8u);

        if (state == CAMERA_WAITS && first >= 0 && s_helpers[first].target != 0) {
            GREF(gaddr, vars + CAMERA_TARGET) = s_helpers[first].target;
        }

        return;
    }

    /* Vox sent it. */
    if (!s_helpers[slot].out) {
        if (state == (oclass == BOT ? BOT_GONE : DRONE_GONE)) {
            return;
        }

        note_ours(moby, s_helpers[slot].leader, 1);
    }

    if (oclass == BOT) {
        before_bot(moby, slot);
    } else {
        before_drone(moby, slot);
    }
}

/* A bot walks on the ground below it: its code only takes it up a slope. */
static void keep_down(gaddr moby, int32_t slot) {
    const gaddr from = GREF(gaddr, moby + MOBY_SETTINGS) + LINE, at = moby + MOBY_POS;
    const float z = GREF(float, at + 8u);

    memcpy(G(from), G(at), 16);
    memcpy(G(from + 16u), G(at), 16);
    GREF(float, from + 8u) = z + 1.0f;
    GREF(float, from + 24u) = z - GROUND_BELOW;

    const int hit = func_00441088(from, from + 16u, 0, moby, 0);

    /* On somebody's head, or what has no surface. */
    if (hit && RAC4_HERE(int32_t, LINE_SURFACE) < 0) {
        return;
    }

    const float ground = hit ? RAC4_HERE(float, LINE_POINT + 8u) : z - GROUND_BELOW;
    float falls = s_helpers[slot].falls + GRAVITY;

    falls = falls > FALL_MOST ? FALL_MOST : falls;

    if (z - falls <= ground) {
        GREF(float, at + 8u) = ground;
        falls = 0.0f;
    } else {
        GREF(float, at + 8u) = z - falls;
    }

    s_helpers[slot].falls = falls;
}

/* One thrown lands on what is between where it was and where it is now. */
static void land(gaddr moby, int32_t slot) {
    const gaddr from = GREF(gaddr, moby + MOBY_SETTINGS) + LINE, at = moby + MOBY_POS;

    memcpy(G(from), G(at), 16);
    memcpy(G(from + 16u), G(at), 16);
    GREF(float, from + 8u) = s_was_z + 1.0f;
    GREF(float, from + 24u) -= BOT_FEET;

    if (GREF(float, at + 8u) < s_was_z && func_00441088(from, from + 16u, 0, moby, 0)
        && RAC4_HERE(int32_t, LINE_SURFACE) >= 0) {
        memcpy(G(at), G(OPENRAC_DATA(LINE_POINT)), 12);
        memcpy(s_helpers[slot].home, G(at), sizeof s_helpers[slot].home);
        func_00473A88(moby, BOT_LANDED, -1);
    }
}

/* It went back to its store: one of Vox's waits there for the next time. Returns whether it is gone. */
static int put_away(gaddr moby, int32_t slot) {
    const gaddr leader = s_helpers[slot].leader;

    s_helpers[slot].out = 0;

    if (leader != 0 && leader != moby && GREF(int16_t, leader + MOBY_OCLASS) == VOX) {
        return 0;
    }

    func_0046BDD0(moby);
    return 1;
}

void rac4_helper_after(gaddr moby) {
    leave_groups();

    if (s_lifted != 0.0f) {
        GREF(float, moby + MOBY_POS + 8u) -= s_lifted;
    }

    if (s_runs != moby || !is_out(moby)) {
        return;
    }

    const int32_t slot = rac4_slot_of(moby);
    const int oclass = GREF(int16_t, moby + MOBY_OCLASS), state = GREF(uint8_t, moby + MOBY_STATE);

    if (oclass == VOX) {
        return;
    }

    if (oclass == CAMERA) {
        if (state == CAMERA_BURSTS && GREF(float, moby + MOBY_POS + 8u) == CAMERA_FLOOR) {
            GREF(float, moby + MOBY_POS + 8u) = s_was_z;
        }

        return;
    }

    if (oclass == BOT) {
        /* It would wait to be thrown again. */
        if (state == BOT_GONE) {
            s_blew_up = GREF(uint32_t, FRAME_COUNT);
            put_away(moby, slot);
            return;
        }

        if (state == BOT_THROWN) {
            land(moby, slot);
        } else if (state >= BOT_LANDED && state <= BOT_RUNS) {
            keep_down(moby, slot);
        }

        /* A bottomless pit. */
        if (GREF(float, moby + MOBY_POS + 8u) < s_helpers[slot].home[2] - 4.0f * GROUND_BELOW) {
            func_0046BDD0(moby);
            return;
        }
    } else if (state == DRONE_GONE) {
        if (s_helpers[slot].leader == moby) {
            replace_leader(moby);
        }

        if (GREF(uint8_t, moby + MOBY_STATE) == DRONE_GONE) {
            put_away(moby, slot);
            return;
        }
    }

    /* Nobody in Vox's arena is to shoot at them but the heroes. */
    func_L00_005F15B8(moby);
}

int rac4_helper_member(gaddr moby) {
    return is_ours(moby) && leader_of(moby) != 0 && leader_of(moby) != moby;
}

/* moby_approach_goal: a drone keeps over what it circles, where its code has the height of Vox's floor. */
void func_L15_004E6188(gaddr moby) {
    if (is_out(moby)) {
        const gaddr vars = GREF(gaddr, moby + MOBY_SETTINGS), centre = GREF(gaddr, vars + DRONE_CENTRE);

        GREF(float, vars + DRONE_GOAL + 8u) = GREF(float, centre + MOBY_POS + 8u) + DRONE_ABOVE;
    }

    func_L15_004E6188__game(moby);
}

/* drone_group_ring_draw: of its ring. */
void func_L15_004E6978(gaddr moby) {
    if (is_out(moby)) {
        enter_groups(leader_of(moby));
    }

    func_L15_004E6978__game(moby);
    leave_groups();
}
