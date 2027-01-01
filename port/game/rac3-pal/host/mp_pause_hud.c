/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * A match's pause menu, in local play and online: its OPTIONS entry opens the port's settings in place
 * of the game's own options pages, whose settings are all in them (mp_pause_options.c). Square opens
 * them too, as the menu has no use for it (seen in game code: func_L39_005E4150). */
#include <rac3_version.h>
#include <string.h>

#include "game/common/lib/pad_report.h"
#include "mp_front.h"
#include "mp_hud_panel.h"
#include "mp_pause_options.h"
#include "mp_ping.h"
#include "openrac/frame.h"
#include "openrac/game_host.h"
#include "openrac/guest.h"
#include "openrac/mp_front_input.h"
#include "openrac/mp_front_settings.h"
#include "openrac/mp_ui.h"

/* In a pad's record: the buttons that went down in this update. */
#define PAD_PRESSED 0x1C4u
#define PAD_SQUARE 0x80u
#define PAD_CROSS 0x40u
#define PAD_UP 0x1000u
#define PAD_DOWN 0x4000u

/* The pause menu of each local player. */
static struct {
    int options;     /* It is up, with OPTIONS chosen, in the last picture. */
    uint32_t held;   /* The buttons of the last report. */
    uint32_t hidden; /* Presses the game must not see, until they are let go. */
} g_menu[MP_PANEL_PAUSE_PLAYERS];

/* Bit k: local player k has asked for the settings since its last picture. A slow machine runs more than
 * one update for a picture, so a press seen only while drawing would be lost. */
static unsigned g_pressed;

/* The settings own one paused player and leave the other player's controller alone. */
static int g_owner = -1;
static openrac_front_pad g_pad;
static int g_release = -1;

/* The page has not had a frame yet. */
static int g_opening;

void mp_pause_reset(void) {
    /* A map can end with the chat editor or the settings open. */
    if (g_owner >= 0) {
        openrac_game_text_input(0);
        openrac_mp_ui_blur();
        openrac_front_reset();
    }

    g_owner = -1;
    g_release = -1;
    g_opening = 0;
    g_pad = (openrac_front_pad){0};
    g_pressed = 0;
}

/* Returns the buttons a report holds. */
static uint32_t held_buttons(const uint8_t* report, int analog) {
    /* The game's menu bits are the active-low report bytes inverted and swapped (pad_report.h). */
    uint32_t held = ((uint32_t)report[0] << 8 | report[1]) ^ 0xFFFFu;

    /* Digital mode has no axes. The middle half of an analog axis is at rest. */
    if (analog) {
        held |= report[4] < 64 ? 0x8000u : 0;
        held |= report[4] > 192 ? 0x2000u : 0;
        held |= report[5] < 64 ? PAD_UP : 0;
        held |= report[5] > 192 ? PAD_DOWN : 0;
    }

    return held;
}

/* Takes the press that chooses OPTIONS, before the game opens its own page. */
static void filter_options(int port, uint8_t* report, int analog) {
    const uint32_t held = held_buttons(report, analog);
    const uint32_t pressed = held & ~g_menu[port].held;

    g_menu[port].held = held;
    g_menu[port].hidden &= held;

    /* A button held since before the menu came up is no press in it. */
    if (g_menu[port].options && (pressed & PAD_CROSS) && rac3_mp_paused_pad(port) != 0) {
        g_menu[port].hidden |= PAD_CROSS;
        g_pressed |= 1u << port;
    }

    if (g_menu[port].hidden) {
        report[1] |= PAD_CROSS;
        memset(report + 6, 0, OPENRAC_PAD_REPORT - 6);
    }
}

void mp_pause_report(int port, uint8_t* report, int analog) {
    /* The host has one port per local player. Keep Back from closing the underlying pause. */
    if (port != g_owner && port != g_release) {
        if ((unsigned)port < MP_PANEL_PAUSE_PLAYERS) {
            filter_options(port, report, analog);
        }

        return;
    }

    const uint32_t held = held_buttons(report, analog);

    /* What closes the settings is not a press in the menu under them. */
    if ((unsigned)port < MP_PANEL_PAUSE_PLAYERS) {
        g_menu[port].held = held;
    }

    /* Accumulate presses until a picture is drawn. */
    if (port == g_owner) {
        g_pad.pressed |= held & ~g_pad.held;
        g_pad.held = held;
    } else if ((held & 0x10u) == 0) { /* Triangle, the menu's Back button. */
        g_release = -1;
    }

    /* No buttons, centred sticks and released pressure sensors (pad_report.h). */
    memset(report, 0xFF, 2);
    memset(report + 2, analog ? 0x80 : 0, 4);
    memset(report + 6, 0, OPENRAC_PAD_REPORT - 6);
}

/* Gives the shared input reader just the presses since its last poll. */
static int pause_pad(openrac_front_pad* out) {
    *out = g_pad;
    g_pad.pressed = 0;
    return 1;
}

int mp_pause_covers(void) {
    /* Both views lose their reticles on the opening frame, before mp_pause_view takes the press. */
    return g_owner >= 0 || g_pressed != 0;
}

void mp_pause_settings(void) {
    /* Neither the lobby's data nor its commands are valid on a map. */
    if (g_owner < 0) {
        return;
    }

    openrac_front_state state = {.stage = OPENRAC_FRONT_STAGE_PAUSE, .local = 1};
    openrac_front_fill_settings(&state);
    mp_pause_options_fill(g_owner, &state);
    openrac_front_input input =
        openrac_front_read_input(openrac_game_loaded_overlay(), pause_pad, 0);

    /* The keyboard and the mouse are read apart from the pad, and may have opened the page. */
    if (g_opening) {
        input.presses = 0;
        input.pointer_pressed = 0;
        g_opening = 0;
    }

    rac3_front_shapes_kept(1);
    const uint32_t sounds = openrac_front_frame(&state, &input);
    rac3_front_shapes_kept(0);
    openrac_frame_anchor(0);

    /* Only preference edits are accepted while paused. */
    for (openrac_front_command command; openrac_front_take(&command);) {
        if (!mp_pause_options_command(g_owner, &command)) {
            openrac_front_settings_command(&command);
        }
    }

    /* A closed page returns to the same player's pause, without leaving the match. */
    if (openrac_front_screen() == OPENRAC_FRONT_CLOSED) {
        const int owner = g_owner;
        mp_pause_reset();
        g_release = owner;
    }

    rac3_front_play_sounds(sounds);
}

void mp_pause_pads(void) {
    /* Losing the pause also releases its input, even when no HUD is drawn. */
    if (g_owner >= 0 && !rac3_mp_paused_pad(g_owner)) {
        mp_pause_reset();
    }

    for (int local = 0; local < MP_PANEL_PAUSE_PLAYERS; local++) {
        const gaddr pad = rac3_mp_paused_pad(local);

        if (pad != 0 && (GREF(uint32_t, pad + PAD_PRESSED) & PAD_SQUARE)) {
            g_pressed |= 1u << local;
        }
    }
}

void mp_pause_view(int local) {
    if ((unsigned)local >= MP_PANEL_PAUSE_PLAYERS) {
        return;
    }

    const unsigned bit = 1u << local;
    const int pressed = (g_pressed & bit) != 0;
    const int paused = rac3_mp_paused_pad(local) != 0;

    g_pressed &= ~bit;
    g_menu[local].options = paused && mp_panel_pause_entry(local) == MP_PANEL_PAUSE_OPTIONS;

    /* Only the player who opened the page can operate it. */
    if (pressed && g_owner < 0 && paused) {
        g_owner = local;
        g_opening = 1;
        /* The press that opens the page is not one in it, however long it is held. */
        g_pad.held = g_menu[local].held;
        rac3_front_install();
        rac3_front_play_sounds(OPENRAC_FRONT_SOUND_SELECT);
    }
}
