/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: a level's moby classes from the disc (foreign_level.h), for foreign_class.c.
 *
 * A level has its classes in two places. Its core data has those that are there in every mission, by
 * the class table of its core index. And each of its missions has a file of classes of its own, and a
 * file of the mobys it places: most enemies of the story are there (docs/engine/formats/
 * LATER_GAMES.md, section 2.11). A class that several missions bring is the first one's: the export
 * of the models has that one under the class's plain number. */
#include "foreign_level.h"

#include <stdlib.h>
#include <string.h>

#include "openrac/game_host.h"

/* The core index's words: the count and the place of its moby classes (32 bytes each {data, class, -, -}),
 * the level's own sounds, and the numbers of the classes' sounds. */
#define INDEX_MOBYS 0x18u
#define INDEX_MOBY_ROW 32u
/* The sprites of its particles and its effect textures: the count and the place of the rows of each, 16 bytes a
 * row, then where in the core data the pictures of each start; and the lists of sprites by type of particle:
 * {types, sprites, where the lists start, their size}, then each type's list, 0 for none. */
#define INDEX_SPRITES 0x50u
#define INDEX_EFFECTS 0x58u
#define INDEX_SPRITE_BANK 0x64u
#define INDEX_EFFECT_BANK 0x68u
#define INDEX_SPRITE_LISTS 0x6Cu
#define PICTURE_ROW 16u
#define PALETTE_SIZE 0x400u
#define INDEX_SOUNDS 0x70u
#define INDEX_CLASS_SOUNDS 0xB4u

/* The class sounds' block: where the level's lists are, where the missions' are, and where the
 * numbers start that both name; then, by mission, how many lists it has. */
#define SOUNDS_LISTS 4u
#define SOUNDS_MISSIONS 8u
#define SOUNDS_NUMBERS 12u
#define SOUNDS_LIST_COUNT 16u

/* The gameplay file's header: its mobys, the settings' (place, size) table, the settings, and the
 * pointers inside them. And a mission's file of mobys has the same at these. */
enum {
    FILE_MOBYS = 0x30,
    FILE_SETTINGS_TABLE = 0x40,
    FILE_SETTINGS = 0x44,
    FILE_POINTERS = 0x48
};

enum {
    MISSION_MOBYS = 0x04,
    MISSION_SETTINGS_TABLE = 0x14,
    MISSION_SETTINGS = 0x18,
    MISSION_POINTERS = 0x1C
};

/* A mission's file of classes: how many, then from the 16th byte a row each {class, its data, its
 * pictures, -}. */
#define MISSION_CLASS_ROWS 16u
#define MISSION_CLASS_ROW 16u

/* A file of the disc. */
typedef struct {
    uint8_t* bytes;
    size_t size;
} Part;

/* What is read of a mission: once each. */
typedef struct {
    int tried_classes, tried_mobys;
    Part classes, mobys;
} Mission;

typedef struct {
    int tried, tried_index;
    Part index, core, gameplay;
    Mission missions[OPENRAC_LEVEL_MISSIONS];
} Level;

/* The game thread's; what is read stays. */
static Level s_levels[RAC4_FOREIGN_LEVELS];

/* Returns the word at `at` of `part`, 0 past its end. */
static uint32_t word_of(const Part* part, size_t at) {
    uint32_t value = 0;

    if (part->size >= 4 && at <= part->size - 4) {
        memcpy(&value, part->bytes + at, 4);
    }

    return value;
}

/* Returns the signed half word at `at` of `part`, -1 past its end. */
static int half_of(const Part* part, size_t at) {
    int16_t value = -1;

    if (part->size >= 2 && at <= part->size - 2) {
        memcpy(&value, part->bytes + at, 2);
    }

    return value;
}

/* openrac_game_level_part's `take`: keeps a copy. */
static void keep_part(void* user, const uint8_t* bytes, size_t size) {
    Part* part = user;

    part->bytes = malloc(size);

    /* No memory: the part stays empty. */
    if (part->bytes != NULL) {
        memcpy(part->bytes, bytes, size);
        part->size = size;
    }
}

/* Returns level `number` with its core index alone, read the first time; NULL when the disc cannot give
 * it. */
static Level* read_index(int number) {
    if (number <= 0 || number >= RAC4_FOREIGN_LEVELS) {
        return NULL;
    }

    Level* l = &s_levels[number];

    if (!l->tried_index) {
        l->tried_index = 1;
        openrac_game_level_part(number, OPENRAC_LEVEL_PART_CORE_INDEX, keep_part, &l->index);
    }

    return l->index.size > 0 ? l : NULL;
}

/* Returns level `number`, its own files read from the disc the first time; NULL when the disc cannot
 * give them. */
static Level* read_level(int number) {
    Level* l = read_index(number);

    if (l == NULL) {
        return NULL;
    }

    /* Tried once: a level that cannot be read is not tried again. */
    if (!l->tried) {
        l->tried = 1;
        openrac_game_level_part(number, OPENRAC_LEVEL_PART_CORE_DATA, keep_part, &l->core);
        openrac_game_level_part(number, OPENRAC_LEVEL_PART_GAMEPLAY, keep_part, &l->gameplay);
    }

    return l->index.size > 0 && l->core.size > 0 && l->gameplay.size > 0 ? l : NULL;
}

/* Returns the classes' file of a mission, read the first time; of no size for a mission without. */
static const Part* mission_classes(Level* l, int number, int mission) {
    Mission* m = &l->missions[mission];

    if (!m->tried_classes) {
        m->tried_classes = 1;
        openrac_game_level_part(
            number, OPENRAC_LEVEL_PART_MISSION_CLASSES + mission, keep_part, &m->classes
        );
    }

    return &m->classes;
}

/* Returns the mobys' file of a mission, as mission_classes. */
static const Part* mission_mobys(Level* l, int number, int mission) {
    Mission* m = &l->missions[mission];

    if (!m->tried_mobys) {
        m->tried_mobys = 1;
        openrac_game_level_part(
            number, OPENRAC_LEVEL_PART_MISSION_MOBYS + mission, keep_part, &m->mobys
        );
    }

    return &m->mobys;
}

/* Returns the end of the core data's block at `start`: the nearest block after it, of those the index
 * names (extractor/level.py, core_boundaries). */
static uint32_t block_end(const Level* l, uint32_t start) {
    /* The blocks named by a word of the index, and by the first word of each row of a table {the
     * table's count, a row's size}. */
    static const uint8_t k_words[] = {0x08, 0x0C, 0x10, 0x14, 0x60};
    static const uint8_t k_tables[][2] = {{0x18, 32}, {0x20, 32}, {0x28, 48}};
    uint32_t end = (uint32_t)l->core.size;

    for (size_t i = 0; i < sizeof k_words; ++i) {
        const uint32_t at = word_of(&l->index, k_words[i]);

        end = at > start && at < end ? at : end;
    }

    for (size_t t = 0; t < sizeof k_tables / sizeof k_tables[0]; ++t) {
        const uint32_t count = word_of(&l->index, k_tables[t][0]);
        const uint32_t rows = word_of(&l->index, k_tables[t][0] + 4u);

        for (uint32_t k = 0; k < count && k < 0x1000u; ++k) {
            const uint32_t at = word_of(&l->index, rows + (size_t)k * k_tables[t][1]);

            end = at > start && at < end ? at : end;
        }
    }

    return end;
}

/* Finds `oclass` in the level's own class table. Returns whether it is there. */
static int find_own(const Level* l, int oclass, rac4_level_class* out) {
    const uint32_t count = word_of(&l->index, INDEX_MOBYS);
    const uint32_t rows = word_of(&l->index, INDEX_MOBYS + 4u);

    for (uint32_t k = 0; k < count && k < 0x1000u; ++k) {
        const size_t row = rows + (size_t)k * INDEX_MOBY_ROW;

        if ((int)word_of(&l->index, row + 4u) != oclass) {
            continue;
        }

        const uint32_t at = word_of(&l->index, row);

        out->mission = -1;
        out->row = (int)k;

        /* A class with no data has none. */
        if (at != 0 && at < l->core.size) {
            out->data = l->core.bytes + at;
            out->data_size = block_end(l, at) - at;
        }

        return 1;
    }

    return 0;
}

/* Finds `oclass` in the classes' file of mission `mission`. Returns whether it is there. */
static int find_in_mission(const Part* file, int mission, int oclass, rac4_level_class* out) {
    const uint32_t count = word_of(file, 0);

    for (uint32_t k = 0; k < count && k < 0x100u; ++k) {
        const size_t row = MISSION_CLASS_ROWS + (size_t)k * MISSION_CLASS_ROW;

        if ((int)word_of(file, row) != oclass) {
            continue;
        }

        const uint32_t at = word_of(file, row + 4u);
        uint32_t end = (uint32_t)file->size;

        /* It ends where the next block starts, a class's data or its pictures. */
        for (uint32_t i = 0; i < count && i < 0x100u; ++i) {
            for (uint32_t w = 4; w <= 8; w += 4) {
                const uint32_t other =
                    word_of(file, MISSION_CLASS_ROWS + (size_t)i * MISSION_CLASS_ROW + w);

                end = other > at && other < end ? other : end;
            }
        }

        out->mission = mission;
        out->row = (int)k;

        if (at != 0 && at < file->size) {
            out->data = file->bytes + at;
            out->data_size = end - at;
        }

        return 1;
    }

    return 0;
}

/* What the settings of a placed moby are to have: `size` bytes at `at`. */
typedef struct {
    const uint8_t* bytes;
    uint32_t at, size;
} Like;

/* Finds the first moby of `oclass` placed in `file`, whose mobys, settings' table, settings and
 * pointers are named at the four places given, with settings like `like` unless that is NULL. Returns
 * whether one is. */
static int find_placed(
    const Part* file, int oclass, size_t mobys, size_t table, size_t block, size_t pointers,
    const Like* like, rac4_level_class* out
) {
    size_t at = word_of(file, mobys);
    const uint32_t count = at != 0 ? word_of(file, at) : 0;

    at += 16;

    for (uint32_t k = 0; k < count && at + RAC4_PLACED_WORDS * 4u <= file->size; ++k) {
        const uint32_t bytes = word_of(file, at) & ~3u;

        /* A record of no size ends the walk. */
        if (bytes < RAC4_PLACED_WORDS * 4u) {
            break;
        }

        if ((int)word_of(file, at + RAC4_PLACED_OCLASS * 4u) != oclass) {
            at += bytes;
            continue;
        }

        const int number = (int)word_of(file, at + RAC4_PLACED_SETTINGS * 4u);

        out->placed = file->bytes + at;
        out->settings = NULL;
        out->settings_number = number;

        /* Its settings, when it has any. */
        if (number >= 0) {
            const size_t pair = word_of(file, table) + (size_t)number * 8u;
            const size_t from = (size_t)word_of(file, block) + word_of(file, pair);
            const uint32_t size = word_of(file, pair + 4u);
            const uint32_t list = word_of(file, pointers);

            if (size > 0 && from < file->size && size <= file->size - from) {
                out->settings = file->bytes + from;
                out->settings_size = size;
                out->pointers = list != 0 && list < file->size ? file->bytes + list : NULL;
                out->pointers_size = out->pointers != NULL ? file->size - list : 0;
            }
        }

        if (like != NULL
            && (out->settings == NULL || like->at + like->size > out->settings_size
                || memcmp(out->settings + like->at, like->bytes, like->size) != 0)) {
            at += bytes;
            continue;
        }

        return 1;
    }

    return 0;
}

static int find_in_level(const Level* l, int oclass, const Like* like, rac4_level_class* out) {
    return find_placed(
        &l->gameplay, oclass, FILE_MOBYS, FILE_SETTINGS_TABLE, FILE_SETTINGS, FILE_POINTERS, like, out
    );
}

static int find_placed_in_mission(
    Level* l, int level, int mission, int oclass, const Like* like, rac4_level_class* out
) {
    return find_placed(
        mission_mobys(l, level, mission), oclass, MISSION_MOBYS, MISSION_SETTINGS_TABLE,
        MISSION_SETTINGS, MISSION_POINTERS, like, out
    );
}

int rac4_find_level_placed(
    int level, int oclass, uint32_t at, const uint8_t* like, uint32_t size, rac4_level_class* out
) {
    Level* l = read_level(level);
    const Like is = {like, at, size};

    memset(out, 0, sizeof *out);
    out->level = level;
    out->mission = -1;
    out->settings_number = -1;

    if (l == NULL) {
        return 0;
    }

    int placed = find_in_level(l, oclass, &is, out);

    for (int m = 0; m < OPENRAC_LEVEL_MISSIONS && !placed; ++m) {
        placed = find_placed_in_mission(l, level, m, oclass, &is, out);
    }

    return placed;
}

int rac4_find_level_class(int level, int oclass, rac4_level_class* out) {
    Level* l = read_level(level);

    memset(out, 0, sizeof *out);
    out->level = level;
    out->mission = -1;
    out->settings_number = -1;

    if (l == NULL) {
        return 0;
    }

    int found = find_own(l, oclass, out);

    /* Else the first mission that brings it. */
    for (int m = 0; m < OPENRAC_LEVEL_MISSIONS && !found; ++m) {
        found = find_in_mission(mission_classes(l, level, m), m, oclass, out);
    }

    if (!found) {
        return 0;
    }

    /* One that its own file places; a mission's class is placed by the mission. */
    int placed =
        out->mission >= 0 && find_placed_in_mission(l, level, out->mission, oclass, NULL, out);

    placed = placed || find_in_level(l, oclass, NULL, out);

    /* Or the first mission that places it. */
    for (int m = 0; m < OPENRAC_LEVEL_MISSIONS && !placed; ++m) {
        placed = find_placed_in_mission(l, level, m, oclass, NULL, out);
    }

    return 1;
}

int rac4_class_sound_number(const rac4_level_class* of, uint32_t sound) {
    const Level* l = read_level(of->level);

    if (l == NULL || of->row < 0) {
        return -1;
    }

    const size_t block = word_of(&l->index, INDEX_CLASS_SOUNDS);
    size_t lists = 0;

    if (block == 0) {
        return -1;
    }

    if (of->mission < 0) {
        /* The level's: a list for each row of its class table. */
        if ((uint32_t)of->row >= word_of(&l->index, block + SOUNDS_LIST_COUNT)) {
            return -1;
        }

        lists = block + word_of(&l->index, block + SOUNDS_LISTS);
    } else {
        /* A mission's: for each row of its file, -1 for a mission with no lists. */
        const uint32_t at = word_of(
            &l->index,
            block + word_of(&l->index, block + SOUNDS_MISSIONS) + (size_t)of->mission * 4u
        );

        if (at == 0xFFFFFFFFu) {
            return -1;
        }

        lists = block + at;
    }

    const uint32_t list = word_of(&l->index, lists + (size_t)of->row * 4u);

    /* A class with no sounds. */
    if (list == 0xFFFFFFFFu) {
        return -1;
    }

    return half_of(
        &l->index, block + word_of(&l->index, block + SOUNDS_NUMBERS) + list + (size_t)sound * 4u
    );
}

uint32_t rac4_level_sounds(int level, const uint8_t** rows) {
    const Level* l = read_level(level);

    if (l == NULL) {
        return 0;
    }

    /* The block opens with the rows' {place, count}, both from its start. */
    const size_t block = word_of(&l->index, INDEX_SOUNDS);
    const int at = half_of(&l->index, block), count = half_of(&l->index, block + 2u);

    if (block == 0 || at <= 0 || count <= 0 || block + at + (size_t)count * 32u > l->index.size) {
        return 0;
    }

    *rows = l->index.bytes + block + at;
    return (uint32_t)count;
}

int rac4_level_sound_number(int level, int sound) {
    const Level* l = read_level(level);

    if (l == NULL) {
        return -1;
    }

    /* Then come the numbers' {place, count}. */
    const size_t block = word_of(&l->index, INDEX_SOUNDS);
    const int at = half_of(&l->index, block + 4u), count = half_of(&l->index, block + 6u);

    return sound >= 0 && sound < count ? half_of(&l->index, block + at + (size_t)sound * 4u) : -1;
}

/* Writes the picture of `width` by `height` at the two places of the core data to `out`. Returns 0 when it is
 * not there. */
static int picture_at(
    const Level* l, uint32_t palette, uint32_t pixels, uint32_t width, uint32_t height, rac4_level_picture* out
) {
    const size_t size = l->core.size;

    if (width == 0 || height == 0 || width > 1024u || height > 1024u || size < PALETTE_SIZE
        || palette > size - PALETTE_SIZE || pixels > size || width * height > size - pixels) {
        return 0;
    }

    out->palette = l->core.bytes + palette;
    out->pixels = l->core.bytes + pixels;
    out->width = (uint16_t)width;
    out->height = (uint16_t)height;
    return 1;
}

int rac4_level_effect(int level, int number, rac4_level_picture* out) {
    const Level* l = read_level(level);

    if (l == NULL || number < 0 || (uint32_t)number >= word_of(&l->index, INDEX_EFFECTS)) {
        return 0;
    }

    /* {palette, pixels, width, height} */
    const size_t row = word_of(&l->index, INDEX_EFFECTS + 4u) + (size_t)number * PICTURE_ROW;
    const uint32_t bank = word_of(&l->index, INDEX_EFFECT_BANK);

    return picture_at(
        l, bank + word_of(&l->index, row), bank + word_of(&l->index, row + 4u),
        word_of(&l->index, row + 8u), word_of(&l->index, row + 12u), out
    );
}

int rac4_level_sprite(int level, int number, rac4_level_picture* out) {
    const Level* l = read_level(level);

    if (l == NULL || number < 0 || (uint32_t)number >= word_of(&l->index, INDEX_SPRITES)) {
        return 0;
    }

    /* {palette, -, pixels, side} */
    const size_t row = word_of(&l->index, INDEX_SPRITES + 4u) + (size_t)number * PICTURE_ROW;
    const uint32_t bank = word_of(&l->index, INDEX_SPRITE_BANK);
    const uint32_t side = word_of(&l->index, row + 12u);

    return picture_at(
        l, bank + word_of(&l->index, row), bank + word_of(&l->index, row + 8u), side, side, out
    );
}

uint32_t rac4_level_sprites(int level, int type, const uint8_t** list) {
    const Level* l = read_index(level);

    if (l == NULL) {
        return 0;
    }

    const size_t block = word_of(&l->index, INDEX_SPRITE_LISTS);
    const uint32_t types = word_of(&l->index, block);

    if (block == 0 || type < 0 || (uint32_t)type >= types) {
        return 0;
    }

    const uint32_t at = word_of(&l->index, block + 16u + (size_t)type * 4u);
    uint32_t end = word_of(&l->index, block + 8u) + word_of(&l->index, block + 12u);

    /* Its list ends where the nearest after it starts. */
    for (uint32_t k = 0; k < types && k < 0x100u; ++k) {
        const uint32_t other = word_of(&l->index, block + 16u + (size_t)k * 4u);

        end = other > at && other < end ? other : end;
    }

    if (at == 0 || end <= at || block + end > l->index.size) {
        return 0;
    }

    *list = l->index.bytes + block + at;
    return end - at;
}
