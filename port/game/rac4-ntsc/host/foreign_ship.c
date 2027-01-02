/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: the ships that fight, made by a mod where no level has a way for them.
 *
 * A Dropship is two mobys in the game. What one sees and hits only stands there; a second with no model
 * (carrier_update) takes one out of the store, brings it in along a path of the level, holds it over a
 * place, where a level has it drop troops, and then flies it round another path, turned to its target and
 * firing. Here each ship gets such a pilot, with no troops, and paths of its own in the memory after the
 * pilot's settings: down to where it was asked for, and a circle round that, which goes after whom it
 * fights. */
#include "foreign_ship.h"

#include <math.h>
#include <string.h>

#include "foreign_arena.h"
#include "foreign_class.h"
#include "rac4_game.h"

int32_t rac4_slot_of(gaddr moby);
int func_00441088(gaddr from, gaddr to, int what, gaddr skip, int extra); /* coll_test_line */
void func_0046BDD0(gaddr moby);                                           /* moby_delete */

enum {
    MOBY_POS = 0x10,
    MOBY_STATE = 0x20,
    MOBY_CLASS_DATA = 0x24,
    MOBY_MODE = 0x34,
    MOBY_COLLISION = 0x98,
    MOBY_UPDATE = 0xA8,
    MOBY_SETTINGS = 0xAC,
    MOBY_ROT = 0xF0
};

#define STATE_DEAD 0x80u
#define MODE_STORED 0x43u /* hidden, with no update and not animated */
#define MODE_NO_UPDATE 0x02u
#define MODE_HEADER 0x20u
#define MODE_OF_CLASS 0x1000u
enum { CLASS_COLLISION = 0x10, CLASS_MODE = 0x44 };

/* The states of the ship (class_205c_update): it waits in the store, and its pilot is done with it. */
enum { SHIP_STORED = 1, SHIP_LEFT = 3 };
#define SHIP_LEFT_TICKS 90 /* its last sounds are its own: it goes so long after */

/* The pilot's states, and in its settings (carrier_init, carrier_start_path, carrier_follow_path). */
enum { PILOT_WAITS = 1, PILOT_ROUND = 4 };
enum {
    PILOT_HIDDEN = 0x100,
    PILOT_AFTER_MOBY = 0x11C, /* it holds its fire while this one, or the group, is alive */
    PILOT_AFTER_GROUP = 0x120,
    PILOT_SHIP_CLASS = 0x130,
    PILOT_PATH_IN = 0x134,
    PILOT_SPOT = 0x138,
    PILOT_PATH_ROUND = 0x13C,
    PILOT_SPEED_IN = 0x140,
    PILOT_SPEED_ROUND = 0x144,
    PILOT_STOPS = 0x148,
    PILOT_ZONE = 0x154,
    PILOT_SPREAD = 0x158,
    PILOT_EACH_SHOT = 0x15C,
    PILOT_REST_LEAST = 0x160,
    PILOT_REST_MOST = 0x162,
    PILOT_SHOTS = 0x164,
    PILOT_FIRST_DOOR = 0x166,
    PILOT_FACES = 0x167, /* it turns to its target */
    PILOT_CLOSED = 0x168,
    PILOT_AS_SPOT = 0x169,
    PILOT_ENDS = 0x16A,
    PILOT_TURNS_IN = 0x16B,
    PILOT_ONCE = 0x16C,
    PILOT_HOLDS_FIRE = 0x16D, /* until it is at its spot */
    PILOT_SHOT_LIFE = 0x16E,
    PILOT_SENT = 0x1D5,
    PILOT_PLACE = 0xD70, /* where it is, before it sways */
    PILOT_ANGLE = 0xD80
};

/* The level's areas and its paths: see foreign_arena.c. Two numbers that no level has are those of the ship
 * whose update runs. */
#define AREAS 0x00221478u
#define AREA_SIZE 0x80u
#define PATHS 0x0026F640u
#define PATH_IN 236u
#define PATH_ROUND 237u
#define LINE_POINT 0x00239760u /* where the last line hit: coll_test_line */
#define LINE_GROUND 2
#define HEADER_TARGET 0x0Cu
#define TARGET_CHOSEN 0x10u

/* What a ship has after its pilot's settings. */
enum {
    OURS_AREA = 0x000,
    OURS_IN = 0x100,
    OURS_ROUND = 0x140,
    OURS_LINE = 0x4E0
};

#define ROUND_POINTS 24u

/* How high over the ground one holds, where there is room, and how much higher it comes in. */
#define HOVER 9.0f
#define HOVER_LEAST 4.0f
#define HEAD_ROOM 4.0f
#define GROUND_DEEP 60.0f
#define COMES_FROM 8.0f
#define ROUND_RADIUS 15.0f
#define ROUND_LEAST 3.0f
#define WALL_ROOM 4.0f
#define SHIPS_APART 9.0f
#define PLACES_ROUND 18
/* Times 10 to 20 units a second: the faster the more it goes the way it looks. */
#define SPEED_IN 1.0f
#define SPEED_ROUND 0.35f
/* So far outside its circle it goes there as fast as it came in. */
#define CIRCLE_LEFT 10.0f
#define CIRCLE_THERE 2.0f
/* Who it fights, or whom it follows, is so far from the middle of its circle when that goes after them; it
 * looks every so often. */
#define MIDDLE_LEFT 24.0f
#define FRIEND_LEFT 10.0f
#define MIDDLE_ABOVE 5.0f
#define HERO_FAR 200.0f
#define LOOK_EVERY 30
#define MOVED_BY_HAND 0.5f

#define SHIPS_MOST 64

typedef struct {
    gaddr ship, pilot; /* 0 for a free row */
    int looked;
    int restart; /* the circle has moved: it goes there from where it is */
    int hurries;
    int left; /* ticks since its pilot is done with it */
    float middle[3];
    float at[3]; /* where it was put last */
} Ship;

static Ship s_ships[SHIPS_MOST];
static uint32_t s_loads;

static int alive(gaddr moby) {
    return moby != 0 && rac4_slot_of(moby) >= 0 && GREF(uint8_t, moby + MOBY_STATE) < STATE_DEAD;
}

static int is_of(gaddr moby, int oclass) {
    return alive(moby) && GREF(int16_t, moby + MOBY_OCLASS) == oclass;
}

/* Another program has other mobys. */
static void forget_old(void) {
    if (s_loads != rac4_program_loads()) {
        s_loads = rac4_program_loads();
        memset(s_ships, 0, sizeof s_ships);
    }
}

/* Returns the ship that `moby` is, or is the pilot of; NULL for none. */
static Ship* ship_of(gaddr moby) {
    forget_old();

    for (int k = 0; moby != 0 && k < SHIPS_MOST; ++k) {
        if (s_ships[k].ship == moby || s_ships[k].pilot == moby) {
            return &s_ships[k];
        }
    }

    return NULL;
}

gaddr rac4_ship_pilot(gaddr moby) {
    const Ship* s = ship_of(moby);

    return s != NULL && s->ship == moby && is_of(s->pilot, RAC4_PILOT) ? s->pilot : 0;
}

int rac4_ship_fights(int oclass, uint32_t flags) {
    const uint32_t sides = OPENRAC_GAME_SPAWN_FROM_HOSTILE | OPENRAC_GAME_SPAWN_FROM_FRIENDLY
                           | OPENRAC_GAME_SPAWN_FROM_NO_HERO;

    return oclass == RAC4_DROPSHIP && (flags & sides) != 0;
}

/* ---- Its places ---- */

static void write_row(gaddr at, float x, float y, float z, float w) {
    GREF(float, at) = x;
    GREF(float, at + 4u) = y;
    GREF(float, at + 8u) = z;
    GREF(float, at + 12u) = w;
}

/* The memory of `s` for what is its own. */
static gaddr ours(const Ship* s) { return GREF(gaddr, s->pilot + MOBY_SETTINGS) + RAC4_ARENA_AT; }

/* How much of the line from `from` to `to` is free of ground and walls, 1 for all of it. In the loaded
 * program. */
static float free_part(const Ship* s, const float from[3], const float to[3]) {
    const gaddr line = ours(s) + OURS_LINE;
    float whole = 0.0f, part = 0.0f;

    write_row(line, from[0], from[1], from[2], 1.0f);
    write_row(line + 0x10u, to[0], to[1], to[2], 1.0f);

    if (!func_00441088(line, line + 0x10u, LINE_GROUND, 0, 0)) {
        return 1.0f;
    }

    for (unsigned i = 0; i < 3; ++i) {
        const float met = RAC4_HERE(float, LINE_POINT + i * 4u) - from[i], by = to[i] - from[i];

        whole += by * by;
        part += met * by;
    }

    return whole > 0.0f && part > 0.0f ? part / whole : 0.0f;
}

/* Writes into `up` the place to hold over `place`, and returns how much room there is over that. */
static float hover_over(const Ship* s, const float place[3], float up[3]) {
    const float from[3] = {place[0], place[1], place[2] + 1.0f};
    const float sky[3] = {place[0], place[1], from[2] + HOVER + HEAD_ROOM + COMES_FROM};
    const float room = free_part(s, from, sky) * (sky[2] - from[2]);
    const float high = room + 1.0f - HEAD_ROOM;
    const float hover = high > HOVER ? HOVER : high < HOVER_LEAST ? HOVER_LEAST : high;

    memcpy(up, place, 3 * sizeof *up);
    up[2] += hover;
    return high - hover > 0.0f ? high - hover : 0.0f;
}

/* The same over the ground up to `deep` under `place`, which may be up in the air. */
static float hover_from(const Ship* s, const float place[3], float deep, float up[3]) {
    const float from[3] = {place[0], place[1], place[2] + 1.0f};
    const float down[3] = {place[0], place[1], place[2] - deep};
    const float under = free_part(s, from, down) * (deep + 1.0f) - 1.0f;
    const float least = under < deep ? under : HOVER;
    const float ground[3] = {place[0], place[1], place[2] - (least > 0.0f ? least : 0.0f)};

    return hover_over(s, ground, up);
}

/* Moves `middle` aside when another ship goes round the same place. */
static void keep_apart(const Ship* s, float middle[3]) {
    const float from[3] = {middle[0], middle[1], middle[2]};

    for (int place = 0; place < PLACES_ROUND; ++place) {
        int taken = 0;

        for (int k = 0; k < SHIPS_MOST && !taken; ++k) {
            const float* other = s_ships[k].middle;

            taken = s_ships[k].ship != 0 && &s_ships[k] != s
                    && fabsf(other[0] - middle[0]) + fabsf(other[1] - middle[1]) < SHIPS_APART
                    && fabsf(other[2] - middle[2]) < SHIPS_APART;
        }

        if (!taken) {
            return;
        }

        /* Six round it, then as many further out. */
        const float angle = (float)place * 1.0471976f, far = SHIPS_APART * (float)(1 + place / 6);
        const float to[3] = {from[0] + cosf(angle) * far, from[1] + sinf(angle) * far, from[2]};

        memcpy(middle, free_part(s, from, to) < 1.0f ? from : to, sizeof to);
    }
}

/* Writes the distance from each of `count` points to the next, which the game does as a path is begun. */
static void measure(gaddr path, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i) {
        const gaddr a = path + 0x10u + i * 0x10u, b = path + 0x10u + (i + 1u) % count * 0x10u;
        const float x = GREF(float, b) - GREF(float, a), y = GREF(float, b + 4u) - GREF(float, a + 4u);
        const float z = GREF(float, b + 8u) - GREF(float, a + 8u);

        GREF(float, a + 12u) = sqrtf(x * x + y * y + z * z);
    }

    GREF(int32_t, path) = (int32_t)count;
}

/* Puts its circle round `s->middle`, from the side it is on, and nearer where a wall is. */
static void write_round(const Ship* s) {
    const gaddr path = ours(s) + OURS_ROUND, at = s->ship + MOBY_POS;
    const float first = atan2f(
        GREF(float, at + 4u) - s->middle[1], GREF(float, at) - s->middle[0]
    );

    for (uint32_t i = 0; i < ROUND_POINTS; ++i) {
        const float angle = first + (float)i * 6.2831855f / (float)ROUND_POINTS;
        const float x = cosf(angle), y = sinf(angle), most = ROUND_RADIUS + WALL_ROOM;
        const float to[3] = {s->middle[0] + x * most, s->middle[1] + y * most, s->middle[2]};
        const float room = free_part(s, s->middle, to) * most - WALL_ROOM;
        const float radius = room < ROUND_LEAST ? ROUND_LEAST : room;

        write_row(
            path + 0x10u + i * 0x10u, s->middle[0] + x * radius, s->middle[1] + y * radius,
            s->middle[2], 0.0f
        );
    }

    measure(path, ROUND_POINTS);
}

/* The area where it stops, turned to `yaw`. Its number is from where the level's are. */
static int32_t write_spot(const Ship* s, float yaw) {
    const gaddr table = GREF(gaddr, OPENRAC_DATA(AREAS)), from = ours(s) + OURS_AREA;
    const gaddr at = from + ((table - from) & (AREA_SIZE - 1u));

    memset(G(at), 0, AREA_SIZE);
    write_row(at, cosf(yaw), sinf(yaw), 0.0f, 0.0f);
    write_row(at + 0x10u, -sinf(yaw), cosf(yaw), 0.0f, 0.0f);
    write_row(at + 0x20u, 0.0f, 0.0f, 1.0f, 0.0f);
    write_row(at + 0x30u, s->middle[0], s->middle[1], s->middle[2], 1.0f);
    write_row(at + 0x40u, cosf(yaw), -sinf(yaw), 0.0f, 0.0f);
    write_row(at + 0x50u, sinf(yaw), cosf(yaw), 0.0f, 0.0f);
    write_row(at + 0x60u, 0.0f, 0.0f, 1.0f, 0.0f);
    GREF(float, at + 0x78u) = yaw;
    return (int32_t)(at - table) / (int32_t)AREA_SIZE;
}

static void put(gaddr moby, const float at[3], float yaw) {
    memcpy(G(moby + MOBY_POS), at, 3 * sizeof *at);
    GREF(float, moby + MOBY_ROT) = 0.0f;
    GREF(float, moby + MOBY_ROT + 4u) = 0.0f;
    GREF(float, moby + MOBY_ROT + 8u) = yaw;
}

/* ---- Making one ---- */

int rac4_ship_make(gaddr ship, gaddr pilot) {
    Ship* s = NULL;

    forget_old();

    for (int k = 0; k < SHIPS_MOST && s == NULL; ++k) {
        s = !alive(s_ships[k].ship) && !is_of(s_ships[k].pilot, RAC4_PILOT) ? &s_ships[k] : NULL;
    }

    if (s == NULL) {
        return 0;
    }

    memset(s, 0, sizeof *s);
    s->ship = ship;
    s->pilot = pilot;

    const float yaw = GREF(float, ship + MOBY_ROT + 8u);
    const float over = hover_from(s, G(ship + MOBY_POS), HOVER, s->middle);

    keep_apart(s, s->middle);

    float from[3] = {s->middle[0], s->middle[1], s->middle[2]};

    write_round(s);

    /* Down from as high as there is room for. */
    const gaddr settings = GREF(gaddr, pilot + MOBY_SETTINGS), in = ours(s) + OURS_IN;

    from[2] += over < COMES_FROM ? over : COMES_FROM;
    from[0] += 0.01f;
    write_row(in + 0x10u, from[0], from[1], from[2], 0.0f);
    write_row(in + 0x20u, from[0], from[1], (from[2] + s->middle[2]) * 0.5f, 0.0f);
    measure(in, 2);
    put(ship, from, yaw);
    put(pilot, from, yaw);
    memcpy(s->at, from, sizeof s->at);

    GREF(int32_t, settings + PILOT_AFTER_MOBY) = -1;
    GREF(int32_t, settings + PILOT_AFTER_GROUP) = -1;
    GREF(int32_t, settings + PILOT_SHIP_CLASS) = RAC4_DROPSHIP;
    GREF(int32_t, settings + PILOT_PATH_IN) = PATH_IN;
    GREF(int32_t, settings + PILOT_SPOT) = write_spot(s, yaw);
    GREF(int32_t, settings + PILOT_PATH_ROUND) = PATH_ROUND;
    GREF(float, settings + PILOT_SPEED_IN) = SPEED_IN;
    GREF(float, settings + PILOT_SPEED_ROUND) = SPEED_ROUND;
    GREF(int32_t, settings + PILOT_ZONE) = -1;
    /* As the ones that fight in the DreadZone's arenas have it. */
    GREF(int32_t, settings + PILOT_STOPS) = 10;
    GREF(float, settings + PILOT_SPREAD) = 0.5f;
    GREF(int32_t, settings + PILOT_EACH_SHOT) = 90;
    GREF(int16_t, settings + PILOT_REST_LEAST) = 180;
    GREF(int16_t, settings + PILOT_REST_MOST) = 210;
    GREF(int16_t, settings + PILOT_SHOTS) = 6;
    GREF(int16_t, settings + PILOT_SHOT_LIFE) = 90;
    GREF(uint8_t, settings + PILOT_HIDDEN) = 0;
    GREF(uint8_t, settings + PILOT_FIRST_DOOR) = 0;
    GREF(uint8_t, settings + PILOT_FACES) = 1;
    GREF(uint8_t, settings + PILOT_CLOSED) = 1;
    GREF(uint8_t, settings + PILOT_AS_SPOT) = 0;
    GREF(uint8_t, settings + PILOT_ENDS) = 1;
    GREF(uint8_t, settings + PILOT_TURNS_IN) = 4;
    GREF(uint8_t, settings + PILOT_ONCE) = 1;
    GREF(uint8_t, settings + PILOT_HOLDS_FIRE) = 1;

    /* It waits for its pilot as in the store, which it never was in. */
    GREF(uint8_t, ship + MOBY_STATE) = SHIP_STORED;
    GREF(uint16_t, ship + MOBY_MODE) |= MODE_STORED;
    return 1;
}

/* ---- Its flight ---- */

/* The side, which a mod may change, is the ship's: the pilot looks for its targets, and fires. */
static void share_side(const Ship* s) {
    const rac4_noted_moby* of = rac4_noted(s->ship);
    rac4_noted_moby* to = rac4_noted(s->pilot);

    if (of != NULL && to != NULL) {
        to->side = of->side;
        to->no_hero = of->no_hero;
        to->fight_all = of->fight_all;
    }
}

/* Returns where the one is whom it is to be near: whom it fights, else the hero when it follows or hunts
 * them; 0 for nobody. Writes how far that may be from the middle of its circle. */
static gaddr goes_after(const Ship* s, float* far) {
    const gaddr target = (GREF(uint16_t, s->pilot + MOBY_MODE) & MODE_HEADER) != 0
                             ? GREF(gaddr, GREF(gaddr, s->pilot + MOBY_SETTINGS) + HEADER_TARGET)
                             : 0;
    const gaddr chosen = target != 0 ? GREF(gaddr, target + TARGET_CHOSEN) : 0;
    const rac4_noted_moby* noted = rac4_noted(s->ship);

    *far = MIDDLE_LEFT;

    if (alive(chosen)) {
        return chosen + MOBY_POS;
    }

    const gaddr hero = rac4_hero();

    if (hero == 0 || noted == NULL) {
        return 0;
    }

    const int hunts = noted->side == RAC4_SIDE_ENEMIES && !noted->no_hero;

    *far = noted->follow ? FRIEND_LEFT : MIDDLE_LEFT;
    return hunts || noted->follow ? hero + HERO_POSITION : 0;
}

/* The circle goes after whom it fights, where nothing is in the way. */
static void follow_fight(Ship* s) {
    float left;
    const gaddr after = goes_after(s, &left);

    if (after == 0) {
        return;
    }

    const float at[3] = {GREF(float, after), GREF(float, after + 4u), GREF(float, after + 8u)};
    const float x = at[0] - s->middle[0], y = at[1] - s->middle[1], far2 = x * x + y * y;

    if (far2 > HERO_FAR * HERO_FAR) {
        return;
    }

    float to[3];

    /* Over the ground under one that flies too: each of two would climb over the other. */
    hover_from(s, at, GROUND_DEEP, to);

    if (far2 < left * left && fabsf(to[2] - s->middle[2]) < MIDDLE_ABOVE) {
        return;
    }

    keep_apart(s, to);

    const float part = free_part(s, s->middle, to);

    /* As far as it can go. */
    if (part < 1.0f) {
        const float whole = sqrtf(far2 + (to[2] - s->middle[2]) * (to[2] - s->middle[2]));
        const float less = part - ROUND_LEAST / (whole > 1.0f ? whole : 1.0f);

        if (less * whole < ROUND_LEAST) {
            return;
        }

        for (unsigned i = 0; i < 3; ++i) {
            to[i] = s->middle[i] + (to[i] - s->middle[i]) * less;
        }
    }

    /* No nearer than it is: another has that place. */
    if ((to[0] - s->middle[0]) * (to[0] - s->middle[0]) + (to[1] - s->middle[1]) * (to[1] - s->middle[1])
            < SHIPS_APART * SHIPS_APART
        && fabsf(to[2] - s->middle[2]) < 1.0f) {
        return;
    }

    memcpy(s->middle, to, sizeof to);
    write_round(s);
    s->restart = 1;
}

/* It hurries to a circle that has gone far from it. */
static void hurry(Ship* s) {
    const gaddr at = s->ship + MOBY_POS;
    const float x = GREF(float, at) - s->middle[0], y = GREF(float, at + 4u) - s->middle[1];
    const float far = sqrtf(x * x + y * y) - ROUND_RADIUS;
    const int hurries = far > (s->hurries ? CIRCLE_THERE : CIRCLE_LEFT);

    if (hurries != s->hurries) {
        s->hurries = hurries;
        GREF(float, GREF(gaddr, s->pilot + MOBY_SETTINGS) + PILOT_SPEED_ROUND) =
            hurries ? SPEED_IN : SPEED_ROUND;
        write_round(s);
        s->restart = 1;
    }
}

/* A mod that put it elsewhere (by hand, or to the hero) has it fight there. */
static void note_move(Ship* s) {
    const gaddr at = s->ship + MOBY_POS;
    float now[3], by = 0.0f;

    memcpy(now, G(at), sizeof now);

    for (unsigned i = 0; i < 3; ++i) {
        by += fabsf(now[i] - s->at[i]);
    }

    if (by < MOVED_BY_HAND) {
        return;
    }

    hover_from(s, now, HOVER, s->middle);

    const gaddr settings = GREF(gaddr, s->pilot + MOBY_SETTINGS);

    put(s->pilot, now, GREF(float, s->ship + MOBY_ROT + 8u));
    memcpy(G(settings + PILOT_PLACE), now, sizeof now);
    memcpy(G(settings + PILOT_ANGLE), G(s->pilot + MOBY_ROT), 12);
    write_round(s);
    s->restart = 1;
}

void rac4_ship_move(gaddr moby) {
    Ship* s = ship_of(moby);

    if (s == NULL || moby != s->pilot || !alive(s->ship)) {
        return;
    }

    share_side(s);
    note_move(s);

    if (++s->looked >= LOOK_EVERY && GREF(uint8_t, moby + MOBY_STATE) == PILOT_ROUND) {
        s->looked = 0;
        follow_fight(s);
        hurry(s);
    }
}

/* In the program that runs `moby`: its paths are those of the ship. */
static void name_paths(const Ship* s) {
    GREF(gaddr, OPENRAC_DATA(PATHS) + PATH_IN * 4u) = ours(s) + OURS_IN;
    GREF(gaddr, OPENRAC_DATA(PATHS) + PATH_ROUND * 4u) = ours(s) + OURS_ROUND;
}

static void call(gaddr function, gaddr a0, gaddr a1, gaddr a2) {
    const uint64_t ints[8] = {a0, a1, a2, 0, 0, 0, 0, 0};
    const float floats[8] = {0};
    float result;

    openrac_guest_call_regs(function, ints, floats, &result, 0);
}

void rac4_ship_enter(gaddr moby) {
    Ship* s = ship_of(moby);

    if (s == NULL || moby != s->pilot) {
        return;
    }

    name_paths(s);

    const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS);

    /* Set up: it goes at once. */
    if (GREF(uint8_t, moby + MOBY_STATE) == PILOT_WAITS) {
        GREF(uint8_t, settings + PILOT_SENT) = 1;
    }

    if (s->restart && GREF(uint8_t, moby + MOBY_STATE) == PILOT_ROUND) {
        call(OPENRAC_LCODE(1, 0x0048B0C0u), moby, settings, 0); /* carrier_start_path */
    }

    s->restart = 0;
}

void rac4_ship_leave(gaddr moby) {
    Ship* s = ship_of(moby);

    /* Not after the ship's own: a mod may have moved it since. */
    if (s != NULL && moby == s->pilot && alive(s->ship)) {
        memcpy(s->at, G(s->ship + MOBY_POS), sizeof s->at);
    }
}

/* moby_list_take_stored, asked by a pilot for its ship: as the game gives one out. */
gaddr rac4_ship_board(gaddr pilot, int oclass) {
    const Ship* s = ship_of(pilot);

    if (s == NULL || s->pilot != pilot || oclass != RAC4_DROPSHIP || !is_of(s->ship, RAC4_DROPSHIP)) {
        return 0;
    }

    const gaddr data = GREF(gaddr, s->ship + MOBY_CLASS_DATA);
    const uint32_t mode = GREF(uint16_t, s->ship + MOBY_MODE) & ~MODE_STORED;

    GREF(uint16_t, s->ship + MOBY_MODE) = (uint16_t)mode;

    if (data != 0) {
        GREF(uint16_t, s->ship + MOBY_MODE) |= GREF(uint16_t, data + CLASS_MODE) & MODE_OF_CLASS;
        GREF(gaddr, s->ship + MOBY_COLLISION) = GREF(gaddr, data + CLASS_COLLISION);
    }

    return s->ship;
}

/* ---- Each frame, and its end ---- */

void rac4_ship_tick(void) {
    forget_old();

    if (!rac4_in_level()) {
        return;
    }

    for (int k = 0; k < SHIPS_MOST; ++k) {
        Ship* s = &s_ships[k];

        if (s->ship == 0) {
            continue;
        }

        /* Gone: so is its pilot. */
        if (!is_of(s->ship, RAC4_DROPSHIP)) {
            if (is_of(s->pilot, RAC4_PILOT)) {
                func_0046BDD0(s->pilot);
            }

            memset(s, 0, sizeof *s);
            continue;
        }

        /* Shot down, its pilot is done and it is hidden. The game puts it back in the store. */
        if (!is_of(s->pilot, RAC4_PILOT) || GREF(uint8_t, s->ship + MOBY_STATE) == SHIP_LEFT) {
            if (++s->left >= SHIP_LEFT_TICKS) {
                func_0046BDD0(s->ship);
            }

            continue;
        }

        /* Who stops a moby stops its update: the pilot goes on by one of its own. */
        if (GREF(gaddr, s->ship + MOBY_UPDATE) == 0) {
            GREF(uint16_t, s->pilot + MOBY_MODE) |= MODE_NO_UPDATE;
        } else {
            GREF(uint16_t, s->pilot + MOBY_MODE) &= (uint16_t)~MODE_NO_UPDATE;
        }
    }
}

void rac4_ship_end(gaddr moby) {
    Ship* s = ship_of(moby);

    if (s != NULL && s->ship == moby) {
        if (is_of(s->pilot, RAC4_PILOT)) {
            func_0046BDD0(s->pilot);
        }

        memset(s, 0, sizeof *s);
    }
}
