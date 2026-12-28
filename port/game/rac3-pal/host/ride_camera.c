/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The camera while the hero rides a vehicle brought in from another level (foreign_class.c).
 *
 * The Hovership and the Turboslider ask for a camera of a class of its own (0x1D), which only the levels
 * that place such a vehicle have. The mounted turret places the level's scripted camera (class 5) by hand,
 * from code that runs in another level's program, where the loaded level's cameras are not. In the level
 * loaded neither is there, and the camera would go on following the hero.
 *
 * So the level's own camera goes on as it does, and after its frame (camera_select) its place and its
 * rows are written over with the vehicle's: from its own level's camera code, run on a camera kept in
 * the port's memory, or from what the turret asked for. The game's are put back before the next frame.
 * Getting on and off, the view eases from the one to the other. */
#include <math.h>
#include <string.h>

#include "foreign_class.h"
#include "game_protos.h"
#include "openrac/foreign.h"
#include "openrac/game_host.h"
#include "openrac/guest.h"
#include "rac3_version.h"

/* camera_select, the levels' copy of frontbin's (libraries.tsv, wrap): a frame of a view's camera. */
int func_L01_003F3D58(int view);
int func_L01_003F3D58__game(int view);

/* camera_scripted_set and the two that move it, and camera_end_current (libraries.tsv, wrap). */
void func_L01_003EB438(int player, gaddr position, gaddr angles, int kind, int value, int owner);
void func_L01_003EB438__game(int player, gaddr position, gaddr angles, int kind, int value, int owner);
void func_L01_003EB350(int player, gaddr position);
void func_L01_003EB350__game(int player, gaddr position);
void func_L01_003EB3C0(int player, gaddr angles);
void func_L01_003EB3C0__game(int player, gaddr angles);
void func_L01_003EB5E0(int player, int how);
void func_L01_003EB5E0__game(int player, int how);

#if !RAC3_PAL

/* No class is brought in from another level there (foreign_class.c). */
gaddr rac3_ride_camera_arm(void) {
    return 0;
}

int func_L01_003F3D58(int view) {
    return func_L01_003F3D58__game(view);
}

void func_L01_003EB438(int player, gaddr position, gaddr angles, int kind, int value, int owner) {
    func_L01_003EB438__game(player, position, angles, kind, value, owner);
}

void func_L01_003EB350(int player, gaddr position) {
    func_L01_003EB350__game(player, position);
}

void func_L01_003EB3C0(int player, gaddr angles) {
    func_L01_003EB3C0__game(player, angles);
}

void func_L01_003EB5E0(int player, int how) {
    func_L01_003EB5E0__game(player, how);
}

#else

uint32_t rac3_program_loads(void); /* program.c */

#define HERO_STATE 0x001A71A4u
#define HERO_RIDES 0x31u
#define HERO_VEHICLE 0x001A65C0u
#define HERO_CAMERA_REQUEST 0x001A73ECu

/* The view: its camera, the vehicle its camera is to follow, and the camera asked for. */
#define L1_VIEW 0x001E2A40u
#define VIEW_CAMERA 0x50u
#define VIEW_VEHICLE 0x244u
#define VIEW_REQUEST 0x24Cu

/* A camera: its rows forward, left and up, its place, its data, the row of its class and its player. */
#define CAMERA_SIZE 0xB0u
#define CAMERA_POSITION 0x30u
#define CAMERA_POSE 0x40u /* the rows and the place */
#define CAMERA_DATA 0x70u
#define CAMERA_ROW 0x84u
#define CAMERA_CLASS 0x86u
#define VEHICLE_CAMERA 0x1D
#define DATA_ARM 0x70u

/* The vehicle camera's code (vehicle_camera_init, _move and _aim), and the table its levels have the
 * cameras' rows in; a row names a block the camera keeps its springs in. */
#define L9_CAMERA_INIT 0x00407208u
#define L9_CAMERA_MOVE 0x00407670u
#define L9_CAMERA_AIM 0x00407D08u
#define L9_CAMERA_ROWS 0x001DF884u
#define ROW_BLOCK 0x1Cu

/* The port's: the camera, its data, its row and its block (foreign_class.c's memory, past the rest). */
#define RIDE_CAMERA (GUEST_PORT_LOW + 0x00300000u)
#define RIDE_DATA (RIDE_CAMERA + 0x100u)
#define RIDE_ROW (RIDE_CAMERA + 0x300u)
#define RIDE_BLOCK (RIDE_CAMERA + 0x340u)
#define RIDE_ANGLES (RIDE_CAMERA + 0x500u)
#define RIDE_MATRIX (RIDE_CAMERA + 0x540u)
#define RIDE_SIZE 0x600u

#define CLASS_HOVERSHIP 0x107E
#define CLASS_SLIDER 0x1A17
#define CLASS_MUSEUM_SLIDER 0x107C
#define CLASS_TURRET 0x1AD5
#define MOBY_OCLASS 0xAAu

/* The frames the view takes to the vehicle's camera, and back. */
#define EASE_FRAMES 30
/* What the vehicle camera's leaving sets (vehicle_camera_exit): the field of view, and how it gets there. */
#define FOV_FRAMES 0x1E
#define FOV_SPRINGS 3
#define FOV_ON_FOOT (63.6f * 0.017453292f)

/* A camera's rows and its place, as it has them. */
typedef struct Pose {
    float rows[3][4];
    float at[4];
} Pose;

static uint32_t s_loads;   /* the program the rest is for */
static gaddr s_vehicle;    /* the vehicle whose camera is made, 0 for none */
static int s_asked;        /* the turret has placed its camera */
static int s_eased;        /* how many frames of the way to the vehicle's camera are done */
static Pose s_ride;        /* the vehicle's camera, as it was last */
static gaddr s_written;    /* the game's camera that shows it, 0 for none */
static Pose s_game;        /* and what that one had itself */

/* Forgets a level that is gone. */
static void check_program(void) {
    if (s_loads != rac3_program_loads()) {
        s_loads = rac3_program_loads();
        s_vehicle = 0;
        s_asked = 0;
        s_eased = 0;
        s_written = 0;
    }
}

/* In the vehicle's program: points its cameras' rows at the port's one. */
static void enter_camera(gaddr vehicle) {
    openrac_guest_foreign_set(OPENRAC_LDATA(9, L9_CAMERA_ROWS), RIDE_ROW);
    GREF(gaddr, OPENRAC_LDATA(1, L1_VIEW) + VIEW_VEHICLE) = vehicle;
}

/* In the vehicle's program: its camera as it starts. */
static void start_camera(gaddr vehicle) {
    enter_camera(vehicle);
    memset(G(RIDE_CAMERA), 0, RIDE_SIZE);
    GREF(gaddr, RIDE_CAMERA + CAMERA_DATA) = RIDE_DATA;
    GREF(int16_t, RIDE_CAMERA + CAMERA_CLASS) = VEHICLE_CAMERA;
    GREF(gaddr, RIDE_ROW + ROW_BLOCK) = RIDE_BLOCK;
    openrac_guest_call_a0(OPENRAC_LCODE(9, L9_CAMERA_INIT), RIDE_CAMERA);
}

/* In the vehicle's program: a frame of its camera. */
static void run_camera(gaddr vehicle) {
    enter_camera(vehicle);
    openrac_guest_call_a0(OPENRAC_LCODE(9, L9_CAMERA_MOVE), RIDE_CAMERA);
    openrac_guest_call_a0(OPENRAC_LCODE(9, L9_CAMERA_AIM), RIDE_CAMERA);
}

/* The camera of the vehicle the hero rides, to s_ride. Returns whether it has one: a vehicle of the
 * loaded level's own has the level's. */
static int ride_pose(void) {
    const gaddr vehicle = GREF(uint32_t, HERO_STATE) == HERO_RIDES ? GREF(gaddr, HERO_VEHICLE) : 0;

    if (vehicle == 0) {
        return 0;
    }

    switch (GREF(int16_t, vehicle + MOBY_OCLASS)) {
        case CLASS_HOVERSHIP:
        case CLASS_SLIDER:
        case CLASS_MUSEUM_SLIDER:
            if (s_vehicle != vehicle) {
                if (!rac3_foreign_visit(vehicle, start_camera)) {
                    return 0;
                }

                s_vehicle = vehicle;
            }

            if (!rac3_foreign_visit(vehicle, run_camera)) {
                return 0;
            }

            memcpy(&s_ride, G(RIDE_CAMERA), sizeof s_ride);
            return 1;
        case CLASS_TURRET:
            return s_asked;
        default:
            return 0;
    }
}

/* The hero is off: what the vehicle camera's leaving does. */
static void leave_camera(void) {
    const gaddr request = OPENRAC_LDATA(1, L1_VIEW) + VIEW_REQUEST;

    s_vehicle = 0;

    if (GREF(uint32_t, HERO_CAMERA_REQUEST) == VEHICLE_CAMERA) {
        GREF(uint32_t, HERO_CAMERA_REQUEST) = 0;
    }

    if (GREF(uint32_t, request) == VEHICLE_CAMERA) {
        GREF(uint32_t, request) = 0;
    }

    func_L01_003F3118(0, FOV_FRAMES, FOV_SPRINGS, FOV_ON_FOOT, 0.005f, 0.2f, 0.0f);
}

/* Makes `v` one long; a row with no length stays. */
static void set_length_one(float v[4]) {
    const float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);

    for (int i = 0; i < 3 && length > 0.0001f; ++i) {
        v[i] /= length;
    }
}

static void cross(float out[4], const float a[4], const float b[4]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

/* The pose a part `t` of the way from `from` to `to`. */
static Pose between(const Pose* from, const Pose* to, float t) {
    Pose p = *to;

    for (int i = 0; i < 3; ++i) {
        p.at[i] = from->at[i] + (to->at[i] - from->at[i]) * t;
        p.rows[0][i] = from->rows[0][i] + (to->rows[0][i] - from->rows[0][i]) * t;
        p.rows[2][i] = from->rows[2][i] + (to->rows[2][i] - from->rows[2][i]) * t;
    }

    /* Straight again: the side is square to the two, on the side it was, and up to it. */
    float side[4];

    cross(side, to->rows[2], to->rows[0]);

    const float turn =
        side[0] * to->rows[1][0] + side[1] * to->rows[1][1] + side[2] * to->rows[1][2] < 0.0f ? -1.0f
                                                                                             : 1.0f;

    set_length_one(p.rows[0]);
    cross(side, p.rows[2], p.rows[0]);
    set_length_one(side);
    cross(p.rows[2], p.rows[0], side);

    for (int i = 0; i < 3; ++i) {
        p.rows[1][i] = side[i] * turn;
    }

    return p;
}

/* camera_select: the game's camera, then the vehicle's over it. */
int func_L01_003F3D58(int view) {
    check_program();

    /* It goes on from where it was itself. */
    if (s_written != 0) {
        memcpy(G(s_written), &s_game, sizeof s_game);
        s_written = 0;
    }

    const int result = func_L01_003F3D58__game(view);

    /* One player's view, and no foreign call around it. */
    if (view != 0 || rac3_foreign_updating() != 0) {
        return result;
    }

    rac3_ride_hud_frame();

    const int rides = ride_pose();

    if (rides) {
        s_eased += s_eased < EASE_FRAMES;
    } else {
        s_eased -= s_eased > 0;

        if (s_vehicle != 0) {
            leave_camera();
        }
    }

    if (s_eased == 0) {
        return result;
    }

    const float way = (float)s_eased / (float)EASE_FRAMES;
    const gaddr camera = GREF(gaddr, OPENRAC_LDATA(1, L1_VIEW) + VIEW_CAMERA);
    Pose shown;

    memcpy(&s_game, G(camera), sizeof s_game);
    shown = between(&s_game, &s_ride, way * way * (3.0f - 2.0f * way));
    memcpy(G(camera), &shown, sizeof shown);
    s_written = camera;

    return result;
}

/* Whether the turret from another level that the hero is on asks. */
static int turret_asks(void) {
    const gaddr moby = rac3_foreign_updating();

    check_program();
    return moby != 0 && GREF(int16_t, moby + MOBY_OCLASS) == CLASS_TURRET;
}

/* The turret's camera is at the angles at `angles`. */
static void take_angles(gaddr angles) {
    memcpy(G(RIDE_ANGLES), G(angles), 16);
    func_L01_0040EB88(RIDE_MATRIX, RIDE_ANGLES);
    memcpy(s_ride.rows, G(RIDE_MATRIX), sizeof s_ride.rows);
}

/* camera_scripted_set. */
void func_L01_003EB438(int player, gaddr position, gaddr angles, int kind, int value, int owner) {
    if (!turret_asks()) {
        func_L01_003EB438__game(player, position, angles, kind, value, owner);
        return;
    }

    memcpy(s_ride.at, G(position), sizeof s_ride.at);
    take_angles(angles);
    s_asked = 1;
}

/* camera_scripted_set_position. */
void func_L01_003EB350(int player, gaddr position) {
    if (!turret_asks()) {
        func_L01_003EB350__game(player, position);
        return;
    }

    memcpy(s_ride.at, G(position), sizeof s_ride.at);
}

/* camera_scripted_set_angles. */
void func_L01_003EB3C0(int player, gaddr angles) {
    if (!turret_asks()) {
        func_L01_003EB3C0__game(player, angles);
        return;
    }

    take_angles(angles);
}

/* camera_end_current. */
void func_L01_003EB5E0(int player, int how) {
    if (!turret_asks()) {
        func_L01_003EB5E0__game(player, how);
        return;
    }

    s_asked = 0;
}

gaddr rac3_ride_camera_arm(void) {
    return s_vehicle != 0 && s_loads == rac3_program_loads() ? RIDE_DATA + DATA_ARM : 0;
}

#endif
