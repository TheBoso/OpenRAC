/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The CAMERA page of the pause menu's options (mp_pause_options.h). It comes before the settings the
 * port shows for every game, which have pages of their own. */
#include "mp_pause_options.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mpui/words.h"

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define SPEED_MOST 100
#define SPEED_STEP 2
#define PAGES 16

/* Between the online rows and the window's (mp_front_settings.h). */
enum {
    ROW_FIRST = 900,
    ROW_MODE = ROW_FIRST,
    ROW_UP_DOWN,
    ROW_LEFT_RIGHT,
    ROW_SPEED,
    ROW_VIBRATION,
    ROW_HELP_TEXT,
    ROW_END
};

static const struct {
    int kind;
    const char* label;
    const char* help;
} k_rows[] = {
    {OPENRAC_FRONT_OPTION_CHOICE,
     "Camera mode",
     "Where you see your hero from. The three options below are kept for each mode."},
    {OPENRAC_FRONT_OPTION_CHOICE, "Up/down movement", "Which way up and down turn the camera."},
    {OPENRAC_FRONT_OPTION_CHOICE,
     "Left/right movement",
     "Which way left and right turn the camera."},
    {OPENRAC_FRONT_OPTION_SLIDER, "Rotation speed", "How fast the camera turns."},
    {OPENRAC_FRONT_OPTION_TOGGLE,
     "Controller vibration",
     "Your controller vibrates in matches. Controls sets how strongly."},
    {OPENRAC_FRONT_OPTION_TOGGLE,
     "Helpdesk text",
     "Shows the helpdesk's hints, for every player on this screen."},
};

static const char* const k_modes[MP_CAMERA_MODES] = {"Third person", "Lock-strafe", "First person"};

/* The page's rows and then the others'. */
static openrac_front_option* g_rows;
static int g_room;

static void fill_row(openrac_front_option* row, int index, const MpPlayerOptions* now) {
    const int id = ROW_FIRST + index;

    *row = (openrac_front_option){.id = id, .kind = k_rows[index].kind, .enabled = 1};
    openrac_say_with(row->label, sizeof row->label, k_rows[index].label, NULL);
    openrac_to_capitals(row->label);
    openrac_say_with(row->help, sizeof row->help, k_rows[index].help, NULL);

    const char* value = NULL;

    switch (id) {
        case ROW_MODE:
            value = k_modes[now->mode];
            break;
        case ROW_UP_DOWN:
            value = now->up_down ? "Inverted" : "Normal";
            break;
        case ROW_LEFT_RIGHT:
            value = now->left_right ? "Inverted" : "Normal";
            break;
        case ROW_SPEED:
            row->share = (float)now->speed / SPEED_MOST;
            row->step = (float)SPEED_STEP / SPEED_MOST;
            snprintf(row->value, sizeof row->value, "%d%%", now->speed);
            break;
        case ROW_VIBRATION:
            row->on = now->vibration;
            break;
        case ROW_HELP_TEXT:
            row->on = now->help_text;
            break;
    }

    if (value != NULL) {
        openrac_say_with(row->value, sizeof row->value, value, NULL);
    }
}

void mp_pause_options_fill(int local, openrac_front_state* state) {
    static const char* names[PAGES];
    MpPlayerOptions now;

    if (state->setting_page_count >= PAGES || !rac3_mp_player_options(local, &now)) {
        return;
    }

    const int count = COUNT(k_rows) + state->setting_count;

    if (count > g_room) {
        openrac_front_option* more = realloc(g_rows, (size_t)count * sizeof *more);

        /* The other pages work without this one. */
        if (more == NULL) {
            return;
        }

        g_rows = more;
        g_room = count;
    }

    for (int i = 0; i < COUNT(k_rows); i++) {
        fill_row(&g_rows[i], i, &now);
    }

    for (int i = 0; i < state->setting_count; i++) {
        openrac_front_option* row = &g_rows[COUNT(k_rows) + i];

        *row = state->settings[i];
        row->page++;
    }

    names[0] = openrac_say("CAMERA");

    for (int i = 0; i < state->setting_page_count; i++) {
        names[i + 1] = state->setting_pages[i];
    }

    state->settings = g_rows;
    state->setting_count = count;
    state->setting_pages = names;
    state->setting_page_count++;

    /* The tab to open is counted from 1, and 0 opens none. */
    if (state->setting_start > 0) {
        state->setting_start++;
    }
}

int mp_pause_options_command(int local, const openrac_front_command* command) {
    if (command->kind != OPENRAC_FRONT_DO_SETTING || command->id < ROW_FIRST
        || command->id >= ROW_END) {
        return 0;
    }

    MpPlayerOptions now;

    if (!rac3_mp_player_options(local, &now)) {
        return 1;
    }

    const int step = (command->value > 0) - (command->value < 0);

    switch (command->id) {
        case ROW_MODE:
            now.mode = (now.mode + MP_CAMERA_MODES + step) % MP_CAMERA_MODES;
            break;
        case ROW_UP_DOWN:
            now.up_down ^= step != 0;
            break;
        case ROW_LEFT_RIGHT:
            now.left_right ^= step != 0;
            break;
        case ROW_SPEED:
            if (command->value == OPENRAC_FRONT_SLIDER_RELEASE || !isfinite(command->share)) {
                return 1;
            }

            now.speed = (int)(fminf(1, fmaxf(0, command->share)) * SPEED_MOST + 0.5f);
            break;
        case ROW_VIBRATION:
            now.vibration = command->value != 0;
            break;
        case ROW_HELP_TEXT:
            now.help_text = command->value != 0;
            break;
    }

    rac3_mp_set_player_options(local, &now);

    return 1;
}
