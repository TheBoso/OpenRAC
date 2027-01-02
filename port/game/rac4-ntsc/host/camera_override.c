/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */

/*
 * Deadlocked: a mod's camera (openrac_api.camera_set), as Up Your Arsenal's
 * (rac3-pal/host/camera_override.c).
 *
 * camera_update_view_matrix (0x0043D360) makes the view of a player's camera record: its matrix, and
 * the place and rows that the picture and the game's logic read. A mod's are in the record while it
 * runs, and the game's own are put back after it, so its camera goes on underneath.
 */
#include <stdint.h>
#include <string.h>

#include "mod_calls.h"
#include "openrac/game_host.h"
#include "openrac/guest.h"
#include "rac4_game.h"

void func_0043D360__game(int player);

/* The players' camera records, the first one's: its place, and its forward, left and up rows. */
#define CAMERAS OPENRAC_DATA(0x00229C80u)
#define RECORD_PLACE 0x000u
#define RECORD_ROWS 0x390u

/* A camera: its place and three rows of three floats, and the program load it is of. */
typedef struct {
    int on;
    uint32_t loads;
    float eye[3], rows[9];
} View;

static View s_mods;  /* a mod's, on while it holds the camera */
static View s_games; /* the one the game made itself for the last view */

/* The record's floats, each row's fourth left out, to `view` or from it. */
static void read_record(gaddr record, View* view) {
    memcpy(view->eye, G(record + RECORD_PLACE), sizeof view->eye);

    for (unsigned i = 0; i < 3; ++i) {
        memcpy(view->rows + 3 * i, G(record + RECORD_ROWS + 16u * i), 3 * sizeof(float));
    }
}

static void write_record(gaddr record, const View* view) {
    memcpy(G(record + RECORD_PLACE), view->eye, sizeof view->eye);

    for (unsigned i = 0; i < 3; ++i) {
        memcpy(G(record + RECORD_ROWS + 16u * i), view->rows + 3 * i, 3 * sizeof(float));
    }
}

static int playing(void) {
    int32_t level = -1;

    return openrac_game_play_host != NULL
           && openrac_game_play_host->phase(&level) == OPENRAC_GAME_PHASE_PLAYING;
}

int rac4_mod_camera_set(const float eye[3], const float rows[9]) {
    /* Neither lets the mod's camera go. */
    if (eye == NULL || rows == NULL) {
        s_mods.on = 0;
        return 1;
    }

    if (!rac4_in_level() || !playing()) {
        return 0;
    }

    memcpy(s_mods.eye, eye, sizeof s_mods.eye);
    memcpy(s_mods.rows, rows, sizeof s_mods.rows);
    s_mods.loads = rac4_program_loads();
    s_mods.on = 1;
    return 1;
}

int rac4_mod_camera_view(float eye[3], float rows[9]) {
    /* No view made yet, or only in the program before. */
    if (!rac4_in_level() || !s_games.on || s_games.loads != rac4_program_loads()) {
        return 0;
    }

    memcpy(eye, s_games.eye, sizeof s_games.eye);
    memcpy(rows, s_games.rows, sizeof s_games.rows);
    return 1;
}

void func_0043D360(int player) {
    /* A mod's is the first player's, who has the screen alone. */
    if (player != 0) {
        func_0043D360__game(player);
        return;
    }

    read_record(CAMERAS, &s_games);
    s_games.loads = rac4_program_loads();
    s_games.on = 1;

    /* One set before the program changed was the level's before. */
    s_mods.on = s_mods.on && s_mods.loads == s_games.loads;

    const int over = s_mods.on && playing();

    if (over) {
        write_record(CAMERAS, &s_mods);
    }

    func_0043D360__game(player);

    if (over) {
        write_record(CAMERAS, &s_games);
    }
}
