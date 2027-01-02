/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: the moby classes of a level, read from the player's disc: the level's own and those its
 * missions bring, with the mobys the two place (foreign_level.c). */
#ifndef OPENRAC_RAC4_FOREIGN_LEVEL_H
#define OPENRAC_RAC4_FOREIGN_LEVEL_H

#include <stddef.h>
#include <stdint.h>

/* The levels by number that can be read: the story's and the first match map. */
#define RAC4_FOREIGN_LEVELS 64

/* A placed moby's words in a level's or a mission's file (level_mobys_spawn). */
enum {
    RAC4_PLACED_OCLASS = 4,
    RAC4_PLACED_SCALE = 5,
    RAC4_PLACED_DRAW = 6,
    RAC4_PLACED_UPDATE = 7,
    RAC4_PLACED_SETTINGS = 20,
    RAC4_PLACED_MODE = 22,
    RAC4_PLACED_WORDS = 28
};

/* A class as a level has it. The bytes stay for as long as the game runs. */
typedef struct {
    int level;
    int mission; /* which of the level's missions brings it, -1 for the level's own */
    int row;     /* its place in the class table of the two */
    /* Its data, NULL for a class with none. */
    const uint8_t* data;
    uint32_t data_size;
    /* The words of the first moby placed of it, NULL when none is, and that moby's settings. */
    const uint8_t* placed;
    const uint8_t* settings;
    uint32_t settings_size;
    /* Where in the settings a pointer to another place in them is, as pairs {settings' number, place}
     * that end at a negative number, and the settings' number. */
    const uint8_t* pointers;
    size_t pointers_size;
    int settings_number;
} rac4_level_class;

/* Finds class `oclass` of level `level` and writes it to `out`. Returns 0 when neither the level nor a
 * mission of it has the class. */
int rac4_find_level_class(int level, int oclass, rac4_level_class* out);

/* The same for the first one that level `level` places, in its own file or a mission's, whose settings have
 * the `size` bytes at `like` at `at`: its words and settings go to `out`. Returns 0 when none is so. */
int rac4_find_level_placed(
    int level, int oclass, uint32_t at, const uint8_t* like, uint32_t size, rac4_level_class* out
);

/* Returns the number that sound `sound` of the class has in its level's or mission's bank, -1 for
 * none. */
int rac4_class_sound_number(const rac4_level_class* of, uint32_t sound);

/* The sounds the code of `level` plays by number: how many, 32 bytes each, at `*rows`. */
uint32_t rac4_level_sounds(int level, const uint8_t** rows);
/* Returns the number in the level's bank of the sound that such a row names as `sound`, or -1. */
int rac4_level_sound_number(int level, int sound);

/* A picture of a level's effects: eight bits a texel, and a palette of 256 colours. */
typedef struct {
    const uint8_t* pixels;
    const uint8_t* palette;
    uint16_t width, height;
} rac4_level_picture;

/* Effect texture `number` of `level`, and sprite `number` of its particles. Return 0 when it has none. */
int rac4_level_effect(int level, int number, rac4_level_picture* out);
int rac4_level_sprite(int level, int number, rac4_level_picture* out);
/* The sprites that the particles of type `type` have in `level`: their numbers at `*list`. Returns how many, 0
 * for a type with none. */
uint32_t rac4_level_sprites(int level, int type, const uint8_t** list);

#endif
