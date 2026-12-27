/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */

/*
 * Up Your Arsenal: a mod's camera (interface 1.12, openrac_api.camera_set and camera_view), as
 * Ratchet & Clank's (rac1/host/camera_override.c).
 *
 * Every view a level draws with is built by view_matrices_update (the levels' copies of 0x003865D0,
 * rac3-decomp's name): from the view block's eye and its rotation rows forward, left, up it makes
 * the view and the clip matrices, and the window reads the same eye and rows for the world it draws
 * itself (the profile's camera_rows). A mod's eye and rows are written right before each build, so
 * all of them see that camera. The game's own camera is another record (0x001E2A40), which is copied
 * there every frame: it goes on underneath, and is back the frame after the mod lets go.
 */
#include "camera_override.h"

#include <stdint.h>
#include <string.h>

#include "game_protos.h"
#include "openrac/game_host.h"
#include "openrac/guest.h"
#include "rac3_version.h"

/* The view block's rotation rows, three of four floats each, and its eye 0x20 before them (Veldin's,
 * in the program loaded). */
#define VIEW_ROWS OPENRAC_LDATA(1, (gaddr)RAC3_LADDR(1, 0x001E29E0u))
#define VIEW_EYE (VIEW_ROWS - 0x20u)

uint32_t rac3_program_loads(void); /* program.c */

/* An eye and three rows of three floats, and the program load they are of. */
typedef struct {
    int on;
    uint32_t loads;
    float eye[3], rows[9];
} View;

static View s_mods;  /* a mod's camera, on while it holds it */
static View s_games; /* the camera the game made itself at the last build */

/* Whether a story level is in play: not a scene, a menu or a load. */
static int playing(void) {
    int32_t level = -1;

    return openrac_game_play_host != NULL
           && openrac_game_play_host->phase(&level) == OPENRAC_GAME_PHASE_PLAYING && level >= 1;
}

int rac3_camera_set(const float eye[3], const float rows[9]) {
    /* No eye or rows lets the mod's camera go. */
    if (eye == NULL || rows == NULL) {
        s_mods.on = 0;
        return 1;
    }

    /* Outside a level there is no camera to set. */
    if (!playing()) {
        return 0;
    }

    memcpy(s_mods.eye, eye, sizeof s_mods.eye);
    memcpy(s_mods.rows, rows, sizeof s_mods.rows);
    s_mods.loads = rac3_program_loads();
    s_mods.on = 1;

    return 1;
}

int rac3_camera_view(float eye[3], float rows[9]) {
    /* No view built yet, or only in the program before. */
    if (!s_games.on || s_games.loads != rac3_program_loads()) {
        return 0;
    }

    memcpy(eye, s_games.eye, sizeof s_games.eye);
    memcpy(rows, s_games.rows, sizeof s_games.rows);

    return 1;
}

/* view_matrices_update, the levels' copies: the game's camera noted, then a mod's written over it in
 * play (the pause menu and the scenes keep the game's), then the build. */
void func_L01_00400868(void) {
    const uint32_t loads = rac3_program_loads();

    memcpy(s_games.eye, G(VIEW_EYE), sizeof s_games.eye);

    /* Each row's first three floats. */
    for (unsigned i = 0; i < 3; ++i) {
        memcpy(s_games.rows + 3 * i, G(VIEW_ROWS + 16u * i), 3 * sizeof(float));
    }

    s_games.loads = loads;
    s_games.on = 1;

    /* One set before the program changed was the level's before. */
    if (s_mods.on && s_mods.loads != loads) {
        s_mods.on = 0;
    }

    if (s_mods.on && playing()) {
        memcpy(G(VIEW_EYE), s_mods.eye, sizeof s_mods.eye);

        /* Over the game's, whose fourth floats stay. */
        for (unsigned i = 0; i < 3; ++i) {
            memcpy(G(VIEW_ROWS + 16u * i), s_mods.rows + 3 * i, 3 * sizeof(float));
        }
    }

    func_L01_00400868__game();
}
