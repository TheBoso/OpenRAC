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
 *
 * The level hears from that record or from the view block's eye, where the game's is again by the
 * time the sounds are updated: how loud and from which side a sound is, and which of the ambient ones
 * play. Those functions run with the mod's camera in both, and both are put back after each, as the
 * game's camera goes on from where it was.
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

/* The game's own camera, its eye first and its rotation rows after that. */
#define CAMERA_EYE OPENRAC_LDATA(1, (gaddr)RAC3_LADDR(1, 0x001E2A40u))
#define CAMERA_ROWS (CAMERA_EYE + 0x380u)

uint32_t rac3_program_loads(void); /* program.c */

/* An eye and three rows of three floats, and the program load they are of. */
typedef struct {
    int on;
    uint32_t loads;
    float eye[3], rows[9];
} View;

static View s_mods;  /* a mod's camera, on while it holds it */
static View s_games; /* the camera the game made itself at the last build */

static int s_ear_on; /* whether a mod's camera is heard from s_ear, not from its eye */
static float s_ear[3];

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
        s_ear_on = 0;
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

void rac3_camera_ear(const float position[3]) {
    s_ear_on = position != NULL;

    if (position != NULL) {
        memcpy(s_ear, position, sizeof s_ear);
    }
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
        s_ear_on = 0;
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

/* What the game's camera held, and the view block's eye, while the level hears from a mod's. */
typedef struct {
    int on;
    float eye[3], rows[9], view_eye[3];
} Ear;

static Ear ear_to_mods_camera(void) {
    Ear was = {0};

    if (!s_mods.on || s_mods.loads != rac3_program_loads() || !playing()) {
        return was;
    }

    const float* ear = s_ear_on ? s_ear : s_mods.eye;

    was.on = 1;
    memcpy(was.eye, G(CAMERA_EYE), sizeof was.eye);
    memcpy(was.view_eye, G(VIEW_EYE), sizeof was.view_eye);
    memcpy(G(CAMERA_EYE), ear, sizeof was.eye);
    memcpy(G(VIEW_EYE), ear, sizeof was.view_eye);

    for (unsigned i = 0; i < 3; ++i) {
        memcpy(was.rows + 3 * i, G(CAMERA_ROWS + 16u * i), 3 * sizeof(float));
        memcpy(G(CAMERA_ROWS + 16u * i), s_mods.rows + 3 * i, 3 * sizeof(float));
    }

    return was;
}

static void ear_back(const Ear* was) {
    if (!was->on) {
        return;
    }

    memcpy(G(CAMERA_EYE), was->eye, sizeof was->eye);
    memcpy(G(VIEW_EYE), was->view_eye, sizeof was->view_eye);

    for (unsigned i = 0; i < 3; ++i) {
        memcpy(G(CAMERA_ROWS + 16u * i), was->rows + 3 * i, 3 * sizeof(float));
    }
}

/* sound_volume_at, the levels' copies: how loud a sound is where the listener is. */
int func_L01_004A8D08(gaddr slot, gaddr position, gaddr listener, gaddr squared) {
    const Ear was = ear_to_mods_camera();
    const int volume = func_L01_004A8D08__game(slot, position, listener, squared);

    ear_back(&was);

    return volume;
}

/* sound_pan, the levels' copies: from which side it is heard. */
int func_L01_004A8D68(gaddr slot, gaddr position) {
    const Ear was = ear_to_mods_camera();
    const int pan = func_L01_004A8D68__game(slot, position);

    ear_back(&was);

    return pan;
}

/* sound_emitters_update, the levels' copies: the ambient sounds, by how near the listener is. */
void func_L01_004AB0E0(void) {
    const Ear was = ear_to_mods_camera();

    func_L01_004AB0E0__game();
    ear_back(&was);
}
