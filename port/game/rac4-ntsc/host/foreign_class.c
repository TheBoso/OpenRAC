/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: a moby of any level's, made in the level loaded (openrac_api moby_spawn_from), as Up
 * Your Arsenal's (rac3-pal/host/foreign_class.c). All of it is read from the player's disc when a mod
 * asks for it (foreign_level.c).
 *
 * What a class needs, and where it comes from:
 *   its data        the level's core data or the file of the first mission that has the class; copied
 *                   to the port's memory and registered with the game's own routine, in the slots no
 *                   level or mission reaches
 *   its update      the loaded level's program where that has the class, as most of them have: the
 *                   levels share the code of their enemies. Else the update runs in its own level's
 *                   program, swapped in for the call (openrac_guest_foreign_enter)
 *   its settings    those of the first moby of the class that the level or a mission places. The zones
 *                   they name are their own level's: it looks for its targets everywhere
 *   its start       a wave's enemies are placed asleep and the encounter that sends one sets it up by
 *                   its class's interface (encounter_member_setup): the same is done here
 *
 * A class of another game that is mounted (openrac/mounts.h) is had the same way, by the number it goes by
 * and its mount's level. Its data is the mount's, and its update the port's (mounted.c).
 *
 * A class such a moby makes (its shot, its shield) is imported the same way as it is first made. A
 * function that the foreign code leaves for later (a draw callback, an update set by hand) is the
 * loaded level's copy where it has one, else a stand-in that goes back in for the call.
 *
 * Swapping a program in and out copies some 2 MB, and a fight is dozens of mobys: the updates of one
 * level's mobys that the game runs one after another share a swap, and so do their draw callbacks. */
#include "foreign_class.h"

#include <stdio.h>
#include <string.h>

#include "foreign_arena.h"
#include "foreign_helpers.h"
#include "foreign_effects.h"
#include "foreign_level.h"
#include "foreign_ship.h"
#include "foreign_walker.h"
#include "mp_net.h"
#include "openrac/foreign.h"
#include "openrac/mounts.h"
#include "openrac/sound_engine.h"
#include "rac4_game.h"
#include "rac4_version.h"
#include "render.h"

/* moby_init (libraries.tsv, wrap): every moby is made by it, in every level. */
void func_0046BA60(gaddr moby, int oclass, int is_new);
void func_0046BA60__game(gaddr moby, int oclass, int is_new);

/* callback_list_append, and by it the levels' copies (libraries.tsv, wrap): what draws by itself in the frame. */
void func_004493E8(gaddr list, gaddr function, gaddr argument);
void func_004493E8__game(gaddr list, gaddr function, gaddr argument);

/* particle_alloc, and by it the levels' copy (libraries.tsv, wrap). */
gaddr func_00490968(int type);
gaddr func_00490968__game(int type);

/* moby_change_class, the levels' own (libraries.tsv, wrap). */
int func_L01_005926C8(gaddr moby, int oclass, int sequences_of);
int func_L01_005926C8__game(gaddr moby, int oclass, int sequences_of);
int func_00473DE0(gaddr moby, int oclass);
int func_00473DE0__game(gaddr moby, int oclass);
gaddr func_L01_00588BC0(int oclass);
gaddr func_L01_00588BC0__game(int oclass);

/* moby_class_register_slot, moby_spawn, moby_delete, class_vtable_get, moby_update_bounds and
 * moby_find_light_volume. */
void func_004631B8(gaddr data, gaddr textures, gaddr mapping, int oclass);
gaddr func_0046B930(int oclass, int pvar_size);
void func_0046BDD0(gaddr moby);
gaddr func_0046D428(int oclass, int kind, int size);
int func_0045CEC8(int id); /* text_id_remap: and a class's other look to the class */
int func_0045CEC8__game(int id);
void func_004706F0(gaddr moby);
void func_004723E0(gaddr moby);
void func_00490AC8(gaddr particle); /* particle_free */

int32_t rac4_slot_of(gaddr moby);

/* The classes imported at once, and the class numbers there are. */
#define FOREIGN_MAX 192
#define CLASS_NUMBERS 0x2800u
/* The slots of the classes with data, and of those with none. A level and its mission fill the first
 * ones, 171 and 95 at most (measured); those imported go from the last ones down. */
#define CLASS_SLOTS 240u
#define CLASS_SLOTS_FIRST 176u
#define MODELLESS_SLOTS 128u
#define MODELLESS_SLOTS_FIRST 101u
#define NO_SLOT 0xFFu
/* One of no data and no update, for a class that cannot be had. */
#define DEAD_SLOT 100u

/* Code addresses past the game's 32 MiB, where no program has code: the update of what is made here,
 * that of a moby which ran already, a batch of draw callbacks, a moby's start and how it appears, and
 * the stand-ins of functions left for later. */
#define SPAWNED_UPDATE 0x0FF20000u
#define UPDATE_DONE 0x0FF20010u
#define DRAW_BATCH 0x0FF20020u
#define ARRIVE_CALL 0x0FF20028u
#define SETUP_CALL 0x0FF20030u
#define READY_CALL 0x0FF20038u
#define MOUNTED_UPDATE 0x0FF20040u
#define LATER_BASE 0x0FF30000u
#define LATER_MAX 32

/* The classes' data, and the settings of the live mobys. */
#define BLOBS GUEST_PORT_CLASSES
#define BLOBS_SIZE GUEST_PORT_CLASSES_SIZE
#define SETTINGS GUEST_PORT_LOW
#define SETTINGS_SIZE (RAC4_ARENA_AT + RAC4_ARENA_SIZE) /* the biggest class's is 0x1980 (measured) */
#define SETTINGS_SLOTS 256u

/* A moby (0x100 bytes; moby_init). */
enum {
    MOBY_SIZE = 0x100,
    MOBY_POS = 0x10,
    MOBY_STATE = 0x20,
    MOBY_OPACITY = 0x23, /* RAC4_SOLID for one not seen through */
    MOBY_CLASS_DATA = 0x24,
    MOBY_NEXT = 0x28, /* the next the game updates this frame */
    MOBY_UPDATE_DISTANCE = 0x30,
    MOBY_IN_VIEW = 0x31,
    MOBY_DRAW_DISTANCE = 0x32,
    MOBY_MODE = 0x34,
    MOBY_LIGHT = 0x38, /* its light and colour, eight bytes */
    MOBY_LAYERS = 0x50,
    MOBY_SCALE = 0x70,
    MOBY_OWNER = 0x90, /* the record of the hero or the vehicle it is */
    MOBY_UPDATE = 0xA8,
    MOBY_SETTINGS = 0xAC,
    MOBY_PARENT = 0xB8, /* who made it or holds it */
    MOBY_ROT = 0xF0
};

#define STATE_DEAD 0x80u /* and over: a dead or free moby */
/* Its mode: hidden, with no update, with its settings' header of records, and not animated. */
#define MODE_HIDDEN 0x1u
#define MODE_NO_UPDATE 0x2u
#define MODE_HEADER 0x20u
#define MODE_STILL 0x40u
/* What is taken off one that was stored (moby_list_take_stored). */
#define MODE_STORED (MODE_HIDDEN | MODE_NO_UPDATE | MODE_STILL)
/* It is to run wherever it is put, and to be seen this far at the least. */
#define UPDATE_ALWAYS 0xFFu
#define DRAW_LEAST 0xC0u

/* A class's data: how many sounds, its scale and its sounds. */
enum { CLASS_SOUNDS = 0x0D, CLASS_SCALE = 0x24, CLASS_SOUND_TABLE = 0x28 };

#define SOUND_ROW 0x20u
#define SOUND_NUMBER 0x1Au /* in a row: the sound's number in its bank, -1 none */
#define SOUND_BANK 0x1Cu   /* the bank: a place in SOUND_BANKS */
/* The banks loaded, by place: their handles (sound_bank_slot_load_callback). */
#define SOUND_BANKS 0x001D2290u

/* The settings' header of a moby with MODE_HEADER: where its records are. */
enum { HEADER_TARGET = 0x0C, HEADER_MOTION = 0x10 };

/* In its target record: the zone it looks in, how far, and how high. */
#define TARGET_ZONE 0x30u
#define TARGET_RANGE 0x34u
#define TARGET_HEIGHT 0x38u
#define TARGET_RANGE_LEAST 60.0f
#define TARGET_HEIGHT_LEAST 30.0f
#define MOTION_PATH 0x48u /* in its motion record: the path it walks */
/* A class's interface for the encounters, and in the record it gives: whether it has settings of its
 * own, its two zones, and that an encounter sent it (encounter_member_setup). */
#define INTERFACE_ENCOUNTER 0xE
#define INTERFACE_ENCOUNTER_SIZE 0x1C
/* And the one a wave sends its members out with. */
#define INTERFACE_WAVE 0xD
#define INTERFACE_WAVE_SIZE 4

enum {
    RECORD_OWN = 0x20,
    RECORD_AT_START = 0x21,
    RECORD_PATH = 0x24,
    RECORD_ZONES = 0x28,
    RECORD_PLACE = 0x30,
    RECORD_PLACES = 0x34,
    RECORD_KIT = 0x44,
    RECORD_SENT = 0x4C
};
/* The abilities of one, a byte each: what each number is, its class says. */
#define KIT_SIZE 6u
#define KIT_SHIFT 16
#define KIT_NONE 15u

/* The engine's tables, at the main program's addresses (OPENRAC_DATA). */
#define CLASS_DATA 0x00242C00u       /* by slot: the class's data */
#define CLASS_UPDATES 0x00242FC0u    /* its update */
#define CLASS_INTERFACES 0x00243380u /* its interface's row (a byte) */
#define CLASS_BY_SLOT 0x00243470u    /* its number (s16) */
#define MODELLESS_BY_SLOT 0x00243650u
#define SLOT_BY_CLASS 0x00243750u /* by class number: its slot (a byte) */
#define MODELLESS_UPDATES 0x00245F50u
#define MODELLESS_INTERFACES 0x00246150u
#define CLASS_TEXTURES 0x002469F0u /* by slot: its textures in the GS memory */
#define CLASS_MAPPINGS 0x00247170u
#define CLASS_COUNT 0x002213F8u
#define MODELLESS_COUNT 0x002213FCu
#define MOBYS 0x002213F4u
#define MOBYS_END 0x00221410u
#define LIGHT_VOLUMES 0x002213B8u
#define SOUND_DEFS 0x0022130Cu  /* the sounds the code plays by number */
#define SOUND_COUNT 0x00221308u /* and how many they are */
/* The two packet buffers and how far the display list has come (packet_buffers, display_list_cursor to
 * packet_buffer_index). They are numbers, not places in a program: a match's buffers are where another level
 * has code, and a cursor taken for a function there and moved leaves a list cut in two. */
#define PACKET_BUFFERS 0x00221E18u
#define PACKET_BUFFERS_SIZE 0x18u
/* The calls left for the end of the frame, a level's own (deferred_callbacks_run): a creature puts itself on
 * the tactical map by one. */
#define CALLBACKS_COUNT 0x00222380u
#define CALLBACKS 0x00244F00u
#define CALLBACKS_MAX 32u
#define CALLBACK_SIZE 0x0Cu
#define DYING_COUNT 0x002210C8u
#define DYING 0x00227920u
#define DYING_MAX 64u
#define DYING_SIZE 0x20u
#define DYING_DONE 0x10u             /* in a row: the function called when the moby has faded */
#define PARTICLE_UPDATES 0x002706C0u /* by particle type */
#define PARTICLE_TYPES 150u
#define PARTICLES_MAX 0x800 /* the pool's */
#define PARTICLE_THINNING 0x0021F398u /* counts to the one in four given; negative for all */
/* A particle that calls a function of its own: this word is its address (particle_call_own_handler). */
#define PARTICLE_HANDLER 0x3Cu
/* One that calls a function of a table that this word names, and where that is there. */
#define PARTICLE_TABLE 0x34u
#define PARTICLE_TABLE_FUNCTION 0x14u
#define PARTICLE_TABLE_SIZE 0x20u
/* The same with the word elsewhere (particle_update_custom). */
#define PARTICLE_CUSTOM 0x24u
/* One that changes by keys (particle_update_path_keys): this word names {its colours, a word each, its sizes
 * and its times, two bytes each, the last key but one, its life, its drag}. */
#define PARTICLE_KEYS 0x30u
#define KEYS_SIZES 0x04u
#define KEYS_TIMES 0x08u
#define KEYS_LAST 0x0Cu
#define KEYS_SIZE 0x18u
#define KEYS_MOST 64
/* And one that moves by rules (particle_update_configured): this word names them. */
#define PARTICLE_RULES 0x2Cu
#define PARTICLE_RULES_SIZE 0x80u
#define LAYERS 0x00266B00u /* the layers of the mobys' animation */
#define LAYERS_USED 0x00266F00u
#define LAYER_COUNT 32u
#define LAYER_SIZE 0x20u
#define LAYER_NEXT 0x10u
#define POSES 0x00266FC0u /* the poses kept for the blends; a layer names one first */
#define POSES_SIZE 0x4000u
#define HEROES 0x00339500u
#define HEROES_COUNT 4u
#define HERO_RECORD 0x31F0u
#define HERO_OF 0xE0u    /* in its moby's settings: the record */
#define HERO_NUMBERS 10u /* and how many a table of pointers to them has */
#define CAMERAS 0x00229A80u
#define CAMERAS_SIZE 0x9E90u
#define VIEWS 0x00229C80u /* each player's camera, in the block */
#define VIEWS_COUNT 4u
#define VIEW_SIZE 0x470u
#define VIEW_CAMERAS 0x50u /* the camera it has and the one it had */
#define VEHICLES 0x00345CC0u
#define VEHICLES_SIZE 0xE900u
/* A vehicle's record: who drives it, who rides along and who is about to, and what its kind is like, which
 * is in the program's own data. */
#define VEHICLE_SIZE 0x340u
#define VEHICLES_MOST 20u /* vehicle_list_reset clears as many */
#define VEHICLE_KIND 0x324u
#define VEHICLE_KIND_SIZE 0x200u /* read up to 0xCC */
/* By kind of particle the list of its textures, and the lists (particle_texture_table and
 * particle_texture_data, filled by particle_textures_init); a level's take 0x80 bytes. */
#define PARTICLE_LISTS 0x00270918u
#define PARTICLE_KINDS 150u
#define PARTICLE_TEXTURES 0x00270B70u
#define PARTICLE_TEXTURES_SIZE 0x100u
/* The effect textures (texture_cache_entries), by number: where each is in the GS memory this frame. */
#define EFFECT_TEXTURES 0x00237D40u
#define EFFECT_TEXTURES_SIZE 0x800u
#define FRAME_COUNT 0x0021DDB8u
#define PROGRAM_LOW 0x0021E180u
#define PROGRAM_HIGH 0x00780000u

/* Each program's class table: rows {class, update, interface}, ended by a class of -1 whose interface
 * is the first of them all, 32 bytes each. */
static const struct {
    int8_t level;
    gaddr classes;
} k_tables[] = RAC4_CLASS_TABLES;

#define INTERFACE_SIZE 32u

/* An imported class, as one level has it. */
typedef struct {
    int oclass, level;
    int native;    /* the loaded program has its code */
    int own;       /* the loaded level has its data: only its settings are another's */
    int modelless; /* it has no data */
    uint32_t slot;
    uint32_t asked;      /* when it was last asked for, by s_asked */
    gaddr data;          /* its data in the port's memory, 0 for none */
    gaddr update;        /* its update, in the loaded program or its level's; 0 for none */
    gaddr there;         /* its update in its level's program, 0 for none */
    gaddr stored[2];     /* the first and the last of its store, in its level's program */
    rac4_level_class is; /* the disc's */
    const openrac_creature* creature; /* how one of a mounted game behaves, NULL for none */
    int said;
} Foreign;

/* A call in a foreign program: of a moby's update, or of something left for later. */
typedef struct {
    gaddr function, a0, a1;
    int moby;
} Call;

/* A function of level `level`'s program left for later. */
typedef struct {
    int level;
    gaddr function;
} Later;

/* All of it is the game thread's, and of the program loaded (`loads`). */
static uint32_t s_loads;
static int s_loaded = -1; /* its number: another may be in */
static Foreign s_foreign[FOREIGN_MAX];
static int s_foreign_count;
static uint32_t s_asked;
static gaddr s_blobs_end = BLOBS;
static rac4_noted_moby s_noted[RAC4_MOBYS_NOTED];
static gaddr s_settings_moby[SETTINGS_SLOTS]; /* whose settings are in each place, 0 for a free one */
static Later s_later[LATER_MAX];
static int s_later_count;
static gaddr s_updating; /* the moby whose update runs, and the level it is of */
static int s_updating_level;
static int s_running = -1; /* the level whose program is swapped in, -1 for none */

/* What the foreign program makes while it is in. */
static gaddr s_made[256];
static int s_made_count;
/* What a type of particle calls. */
enum { CALLS_NONE, CALLS_TABLE, CALLS_HANDLER, CALLS_CUSTOM, CALLS_KEYS, CALLS_RULES };

static gaddr s_particles[PARTICLES_MAX];
static int s_particle_count;
static uint8_t s_calls[PARTICLE_TYPES]; /* by type: what of its own it calls or reads */

static struct {
    gaddr list, function, argument;
} s_draws[256];

static int s_draw_count;

/* The draw callbacks of a frame, by the run that left them: each run's go in with one swap. */
#define BATCHES 128
#define BATCH_CALLS 1024

static struct {
    int level, first, count;
} s_batches[BATCHES];

static int s_batch_count;
static Call s_batch_calls[BATCH_CALLS];
static int s_batch_call_count;
static uint32_t s_batch_frame;
static int s_drawing; /* one of them runs */

/* What particles name of their level's program, each with one place for its copy. */
static struct {
    int level;
    gaddr from, copy;
} s_tables[128];

static int s_table_count;

/* The sound banks of the levels and missions imported from: each handle is at a place of its own in
 * the port's memory, which a sound names as the game's own are. */
#define BANKS_MAX 64
/* No bank: the game's first place, which no level's sounds are at. */
#define NO_BANK 0

static struct {
    int level, mission;
    gaddr at;
} s_banks[BANKS_MAX];

static int s_bank_count;
/* And each level's sounds by number, 0 for a level not imported from, and how many. */
static gaddr s_sounds[RAC4_FOREIGN_LEVELS];
static uint32_t s_sound_counts[RAC4_FOREIGN_LEVELS];

/* As many updates as one swap runs. */
#define CALLS_MAX 64

/* The mobys whose update ran with an earlier one's this frame, until the game comes to them. */
static struct {
    gaddr moby, update;
} s_done[CALLS_MAX];

static int s_done_count;

/* The interface rows of a level's program, by class. */
#define ROWS_MAX 384

typedef struct {
    int tried, count;
    int16_t oclass[ROWS_MAX];
    uint8_t row[ROWS_MAX];
} InterfaceRows;

static InterfaceRows s_interface_rows[RAC4_FOREIGN_LEVELS];
/* The loaded level's rows by slot, both tables, while a foreign program runs. */
static uint8_t s_loaded_interfaces[CLASS_SLOTS + MODELLESS_SLOTS];

/* ---- The mobys noted ---- */

rac4_noted_moby* rac4_noted(gaddr moby) {
    static uint32_t loads;
    const int32_t slot = rac4_slot_of(moby);

    /* Another program has other mobys. */
    if (loads != rac4_program_loads()) {
        loads = rac4_program_loads();
        memset(s_noted, 0, sizeof s_noted);
    }

    return slot >= 0 && slot < RAC4_MOBYS_NOTED ? &s_noted[slot] : NULL;
}

gaddr rac4_moby_in(int32_t slot) {
    const gaddr moby = GREF(gaddr, OPENRAC_DATA(MOBYS)) + (gaddr)slot * MOBY_SIZE;

    return slot >= 0 && moby < GREF(gaddr, OPENRAC_DATA(MOBYS_END)) ? moby : 0;
}

gaddr rac4_updating(void) {
    return s_updating;
}

int rac4_make_as_of(int level) {
    const int was = s_updating_level;

    s_updating_level = level;
    return was;
}

int rac4_foreign_running(void) {
    return s_running;
}

gaddr rac4_foreign_room(uint32_t size) {
    const gaddr at = s_blobs_end;

    if (size > BLOBS + BLOBS_SIZE - at) {
        return 0;
    }

    s_blobs_end = (at + size + 63u) & ~63u;
    return at;
}

/* ---- The programs' class tables ---- */

/* Returns the class table of level `level`'s program, 0 for a level without one. */
static gaddr class_table(int level) {
    for (size_t i = 0; i < sizeof k_tables / sizeof k_tables[0]; ++i) {
        if (k_tables[i].level == level) {
            return k_tables[i].classes;
        }
    }

    return 0;
}

/* Finds class `oclass` in level `level`'s program and writes its update. Returns whether it is
 * there. */
static int program_has(int level, int oclass, gaddr* update) {
    const gaddr table = class_table(level);

    for (uint32_t i = 0; table != 0 && i < ROWS_MAX; ++i) {
        const int32_t key = (int32_t)openrac_guest_level_word(level, table + i * 12u);

        if (key == -1) {
            break;
        }

        if (key == oclass) {
            *update = openrac_guest_level_word(level, table + i * 12u + 4u);
            return 1;
        }
    }

    return 0;
}

/* Returns the interface rows of level `level`'s program, read once. */
static const InterfaceRows* interface_rows(int level) {
    InterfaceRows* rows = &s_interface_rows[level];
    const gaddr table = class_table(level);
    uint32_t end = 0;

    if (rows->tried || table == 0) {
        return rows;
    }

    rows->tried = 1;

    /* The last row names the first interface. */
    while (end < ROWS_MAX && openrac_guest_level_word(level, table + end * 12u) != 0xFFFFFFFFu) {
        ++end;
    }

    const gaddr first = openrac_guest_level_word(level, table + end * 12u + 8u);

    for (uint32_t i = 0; i < end; ++i) {
        const gaddr at = table + i * 12u;

        rows->oclass[i] = (int16_t)openrac_guest_level_word(level, at);
        rows->row[i] =
            (uint8_t)((openrac_guest_level_word(level, at + 8u) - first) / INTERFACE_SIZE);
    }

    rows->count = (int)end;
    return rows;
}

/* Returns the interface row of class `oclass` in level `level`'s program: the first, which has none,
 * for a class it does not have. */
static uint8_t interface_row(int level, int oclass) {
    const InterfaceRows* rows = interface_rows(level);

    for (int k = 0; k < rows->count; ++k) {
        if (rows->oclass[k] == oclass) {
            return rows->row[k];
        }
    }

    return 0;
}

/* ---- The looks ---- */

/* The classes that are another's in a new look: a planet's own swarmer. Each has a model and that alone; who
 * wears it is of the class `of`, whose code runs them (moby_class_replacement_pairs). One of two mobys has both
 * changed: `part` is what the upper half wears, of class `part_of`. The last is the executioners' leader, which
 * the game's code counts and names and no list of its data has. */
static const struct {
    int16_t look, of, part, part_of;
} k_looks[] = {
    {9877, 8273, 0, 0},       /* Claw Tooth Swarmer */
    {9952, 8273, 0, 0},       /* Rhyno Swarmer */
    {9935, 8496, 9934, 8499}, /* DZ Berserker */
    {9937, 8496, 9936, 8499}, /* DZ Viper */
    {9940, 8496, 9939, 8499}, /* DZ Stinger */
    {9943, 8496, 9942, 8499}, /* DZ Annihilator */
    {9953, 8353, 0, 0},       /* Overlord */
};
#define LOOKS (sizeof k_looks / sizeof k_looks[0])

/* Returns the class that `oclass` is a look of, or itself. */
static int worn_by(int oclass) {
    for (size_t k = 0; k < LOOKS; ++k) {
        if (oclass == k_looks[k].look) {
            return k_looks[k].of;
        }

        if (k_looks[k].part != 0 && oclass == k_looks[k].part) {
            return k_looks[k].part_of;
        }
    }

    return oclass;
}

/* Returns what a moby of class `oclass` made by one of class `maker` is to wear, 0 for its own look. */
static int part_look(int maker, int oclass) {
    for (size_t k = 0; k < LOOKS; ++k) {
        if (maker == k_looks[k].look && k_looks[k].part != 0 && oclass == k_looks[k].part_of) {
            return k_looks[k].part;
        }
    }

    return 0;
}

/* text_id_remap: the class a look is of, which the game asks for a class's code by. It knows all but the one. */
int func_0045CEC8(int id) {
    const int of = func_0045CEC8__game(id);

    return of == id ? worn_by(id) : of;
}

/* Returns the slot class `oclass` is registered in, in the tables of the program that runs, and
 * whether it has no data to `modelless`; NO_SLOT for a class that is not. */
static uint32_t slot_of_class(int oclass, int* modelless) {
    const uint32_t slot = GREF(uint8_t, OPENRAC_DATA(SLOT_BY_CLASS) + (gaddr)(unsigned)oclass);

    if (slot < CLASS_SLOTS && GREF(int16_t, OPENRAC_DATA(CLASS_BY_SLOT) + slot * 2u) == oclass) {
        *modelless = 0;
        return slot;
    }

    if (slot < MODELLESS_SLOTS
        && GREF(int16_t, OPENRAC_DATA(MODELLESS_BY_SLOT) + slot * 2u) == oclass) {
        *modelless = 1;
        return slot;
    }

    return NO_SLOT;
}

/* In level `level`'s program, just swapped in: the interface each class has there. The slots are the
 * loaded level's, and so are the rows they name. */
static void enter_interfaces(int level) {
    const InterfaceRows* rows = interface_rows(level);
    const gaddr with_data = OPENRAC_DATA(CLASS_INTERFACES);
    const gaddr modelless = OPENRAC_DATA(MODELLESS_INTERFACES);

    memcpy(s_loaded_interfaces, G(with_data), CLASS_SLOTS);
    memcpy(s_loaded_interfaces + CLASS_SLOTS, G(modelless), MODELLESS_SLOTS);
    memset(G(with_data), 0, CLASS_SLOTS);
    memset(G(modelless), 0, MODELLESS_SLOTS);

    for (int k = 0; k < rows->count; ++k) {
        int none = 0;
        const uint32_t slot = slot_of_class(rows->oclass[k], &none);

        if (slot != NO_SLOT) {
            GREF(uint8_t, (none ? modelless : with_data) + slot) = rows->row[k];
        }
    }
}

/* Before that program leaves: the loaded level's rows again. */
static void leave_interfaces(void) {
    memcpy(G(OPENRAC_DATA(CLASS_INTERFACES)), s_loaded_interfaces, CLASS_SLOTS);
    memcpy(G(OPENRAC_DATA(MODELLESS_INTERFACES)), s_loaded_interfaces + CLASS_SLOTS, MODELLESS_SLOTS);
}

/* ---- Functions left for later ---- */

/* Returns the stand-in of `function` of level `level`'s program, 0 when there are no more. */
static gaddr stand_in(int level, gaddr function) {
    for (int k = 0; k < s_later_count; ++k) {
        if (s_later[k].level == level && s_later[k].function == function) {
            return LATER_BASE + (gaddr)k * 16u;
        }
    }

    /* No room: said once, and the function is dropped. */
    if (s_later_count == LATER_MAX) {
        static int said;

        if (!said) {
            said = 1;
            openrac_game_warn(
                "imported moby classes left more functions for later than there is room for"
            );
        }

        return 0;
    }

    s_later[s_later_count] = (Later){level, function};
    return LATER_BASE + (gaddr)s_later_count++ * 16u;
}

/* In the foreign program: what the loaded one can call for its function `function`. */
static gaddr callable(gaddr function) {
    if (function < PROGRAM_LOW || function >= PROGRAM_HIGH) {
        return function;
    }

    const gaddr copy = openrac_guest_foreign_code(function);

    return copy != 0 ? copy : stand_in(s_running, function);
}

/* Before the foreign program leaves: a moby whose update the foreign code set by hand calls the
 * loaded level's copy of it, or its stand-in. Moby memory is not carried over, so the copy's address is
 * written here. */
static void leave_update(gaddr moby) {
    const gaddr update = GREF(gaddr, moby + MOBY_UPDATE);
    int none = 0;

    if (GREF(uint8_t, moby + MOBY_STATE) >= STATE_DEAD || update < PROGRAM_LOW
        || update >= PROGRAM_HIGH) {
        return;
    }

    const uint32_t slot = slot_of_class(GREF(int16_t, moby + MOBY_OCLASS), &none);
    const gaddr updates = OPENRAC_DATA(none ? MODELLESS_UPDATES : CLASS_UPDATES);

    /* As moby_init gave it: the loaded level's own. */
    if (slot != NO_SLOT && update == GREF(gaddr, updates + slot * 4u)) {
        return;
    }

    GREF(gaddr, moby + MOBY_UPDATE) = callable(update);
}

static int in_program(gaddr at) { return at >= PROGRAM_LOW && at < PROGRAM_HIGH; }

/* Returns a copy of the `size` bytes at `from` of the program running, as they are now, in the place that is
 * theirs; 0 for no room. */
static gaddr copied(gaddr from, uint32_t size) {
    int k = 0;

    while (k < s_table_count && (s_tables[k].level != s_running || s_tables[k].from != from)) {
        ++k;
    }

    if (k == s_table_count) {
        const gaddr copy =
            k < (int)(sizeof s_tables / sizeof s_tables[0]) ? rac4_foreign_room(size) : 0;

        if (copy == 0) {
            return 0;
        }

        s_tables[k].level = s_running;
        s_tables[k].from = from;
        s_tables[k].copy = copy;
        ++s_table_count;
    }

    memcpy(G(s_tables[k].copy), G(from), size);
    return s_tables[k].copy;
}

/* The same of a table of functions, whose function is one the loaded program can call. */
static gaddr copied_table(gaddr from) {
    const gaddr copy = copied(from, PARTICLE_TABLE_SIZE);

    if (copy != 0) {
        GREF(gaddr, copy + PARTICLE_TABLE_FUNCTION) =
            callable(GREF(gaddr, from + PARTICLE_TABLE_FUNCTION));
    }

    return copy;
}

/* The same of a particle's keys, and the three lists they name. */
static gaddr copied_keys(gaddr from) {
    const int last = GREF(int16_t, from + KEYS_LAST);
    const gaddr copy = last >= 0 && last < KEYS_MOST ? copied(from, KEYS_SIZE) : 0;

    for (uint32_t at = 0; copy != 0 && at <= KEYS_TIMES; at += 4u) {
        const gaddr list = GREF(gaddr, from + at);

        if (in_program(list)) {
            const gaddr own = copied(list, (uint32_t)(last + 2) * (at == 0 ? 4u : 2u));

            if (own == 0) {
                return 0;
            }

            GREF(gaddr, copy + at) = own;
        }
    }

    return copy;
}

/* Before the foreign program leaves: a particle it made that calls a function of its own, or one of a
 * table of its own, calls what the loaded program can, and one that reads something of its own reads a copy.
 * Its update would run in that, at the foreign program's address. */
static void leave_particles(void) {
    static const uint8_t k_at[] = {
        [CALLS_TABLE] = PARTICLE_TABLE,
        [CALLS_HANDLER] = PARTICLE_HANDLER,
        [CALLS_CUSTOM] = PARTICLE_CUSTOM,
        [CALLS_KEYS] = PARTICLE_KEYS,
        [CALLS_RULES] = PARTICLE_RULES,
    };

    for (int k = 0; k < s_particle_count; ++k) {
        const gaddr particle = s_particles[k];
        const uint8_t calls = s_calls[GREF(uint8_t, particle) % PARTICLE_TYPES];
        const gaddr at = particle + k_at[calls];

        /* One that was freed since, and may be another's. */
        if (calls == CALLS_NONE || (GREF(uint8_t, particle + 1u) & 0x80u) != 0) {
            continue;
        }

        const gaddr names = GREF(gaddr, at);

        if (calls == CALLS_HANDLER) {
            GREF(gaddr, at) = callable(names);
            continue;
        }

        if (!in_program(names)) {
            continue;
        }

        const gaddr copy = calls == CALLS_KEYS    ? copied_keys(names)
                           : calls == CALLS_RULES ? copied(names, PARTICLE_RULES_SIZE)
                                                  : copied_table(names);

        /* No room: it would read what the loaded program has there. */
        if (copy == 0) {
            func_00490AC8(particle);
            continue;
        }

        GREF(gaddr, at) = copy;
    }
}

/* Before the foreign program leaves: each dying moby it added since there were `before` goes to a
 * function the loaded program can call when it has faded (dying_moby_list_add). */
static void leave_dying(uint32_t before) {
    const uint32_t now = GREF(uint32_t, OPENRAC_DATA(DYING_COUNT));

    for (uint32_t k = before; k < now && k < DYING_MAX; ++k) {
        const gaddr done = OPENRAC_DATA(DYING) + k * DYING_SIZE + DYING_DONE;

        GREF(gaddr, done) = callable(GREF(gaddr, done));
    }
}

/* The same for the calls it left for the end of the frame, of which there were `before`: each goes to the
 * loaded level's copy of its function, or to none. What they paint is the loaded level's map: that of the
 * foreign program was never set up. */
static void leave_callbacks(uint32_t before) {
    const uint32_t now = GREF(uint32_t, OPENRAC_LDATA(0, CALLBACKS_COUNT));

    for (uint32_t k = before; k < now && k < CALLBACKS_MAX; ++k) {
        const gaddr action = OPENRAC_LDATA(0, CALLBACKS) + k * CALLBACK_SIZE;
        const gaddr function = GREF(gaddr, action);

        /* The list is carried back, and what names a function then names the copy. */
        if (function >= PROGRAM_LOW && function < PROGRAM_HIGH
            && openrac_guest_foreign_code(function) == 0) {
            GREF(gaddr, action) = 0;
        }
    }
}

/* In the loaded program again: the draw callbacks the foreign code added go in its lists, each list's
 * as one that runs them all in level `level`'s program. What they draw may name that program's tables,
 * so they run there even where the loaded one has a copy. */
static void leave_draws(int level) {
    const uint32_t frame = GREF(uint32_t, FRAME_COUNT);

    /* The last frame's are drawn. The count has gone on by the time the lists run, and a list that runs
     * must not drop the batches of those after it. */
    if (!s_drawing && s_batch_frame != frame) {
        s_batch_frame = frame;
        s_batch_count = 0;
        s_batch_call_count = 0;
    }

    for (int k = 0; k < s_draw_count && s_batch_count < BATCHES; ++k) {
        const gaddr list = s_draws[k].list;

        /* Gone with an earlier one's list. */
        if (list == 0) {
            continue;
        }

        const int batch = s_batch_count++;

        s_batches[batch].level = level;
        s_batches[batch].first = s_batch_call_count;

        for (int i = k; i < s_draw_count && s_batch_call_count < BATCH_CALLS; ++i) {
            if (s_draws[i].list == list) {
                s_batch_calls[s_batch_call_count++] =
                    (Call){s_draws[i].function, s_draws[i].argument, 0, 0};
                s_draws[i].list = 0;
            }
        }

        s_batches[batch].count = s_batch_call_count - s_batches[batch].first;
        func_004493E8__game(OPENRAC_LDATA(level, list), DRAW_BATCH, (gaddr)batch);
    }

    s_draw_count = 0;
}

/* ---- What points into a program ---- */

/* The blocks that other things point into, each at a place of its own in each program: the poses, the
 * layers, the cameras, the vehicles, the heroes and the particles' lists of textures. */
#define PARTS 6

static const struct {
    gaddr at;
    uint32_t size;
} k_parts[PARTS] = {
    {POSES, POSES_SIZE},
    {LAYERS, LAYER_COUNT * LAYER_SIZE},
    {CAMERAS, CAMERAS_SIZE},
    {VEHICLES, VEHICLES_SIZE},
    {HEROES, HEROES_COUNT * HERO_RECORD},
    {PARTICLE_TEXTURES, PARTICLE_TEXTURES_SIZE},
};

/* Where the program that runs has them. */
static void read_parts(gaddr parts[PARTS]) {
    for (int i = 0; i < PARTS; ++i) {
        parts[i] = OPENRAC_DATA(k_parts[i].at);
    }
}

/* Returns `value`, moved on when it points into a part at `from`. */
static gaddr moved_pointer(gaddr value, const gaddr from[PARTS], const gaddr to[PARTS]) {
    for (int i = 0; i < PARTS; ++i) {
        if (value - from[i] < k_parts[i].size) {
            return value - from[i] + to[i];
        }
    }

    return value;
}

/* The moby that the word at `at` names, a hero's or a vehicle's, names its record in turn, a hero's in its
 * settings too: an enemy comes to the hero by that, to see what they ride. */
static void relink_owner(gaddr at, int hero, const gaddr from[PARTS], const gaddr to[PARTS]) {
    const gaddr moby = GREF(gaddr, at);

    if (moby != 0 && rac4_slot_of(moby) >= 0) {
        GREF(gaddr, moby + MOBY_OWNER) = moved_pointer(GREF(gaddr, moby + MOBY_OWNER), from, to);

        const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS);

        if (hero && settings != 0) {
            GREF(gaddr, settings + HERO_OF) =
                moved_pointer(GREF(gaddr, settings + HERO_OF), from, to);
        }
    }
}

/* In the program that runs now: what was carried over from the one that has its parts at `from` names
 * them where this one has them. */
static void relink(const gaddr from[PARTS], const gaddr to[PARTS]) {
    static const uint32_t k_hero_words[] = {HERO_VEHICLE, HERO_SEAT};
    static const uint32_t k_vehicle_words[] = {0x2B8u, 0x2BCu, 0x328u, 0x32Cu};
    const gaddr layers = OPENRAC_DATA(LAYERS), used = OPENRAC_DATA(LAYERS_USED);
    const gaddr end = GREF(gaddr, OPENRAC_DATA(MOBYS_END));
    int any = 0;

    /* Each layer in use names its pose and the next layer of its moby. */
    for (uint32_t i = 0; i < LAYER_COUNT; ++i) {
        if (GREF(uint8_t, used + i) != 0) {
            const gaddr at = layers + i * LAYER_SIZE;

            any = 1;
            GREF(gaddr, at) = moved_pointer(GREF(gaddr, at), from, to);
            GREF(gaddr, at + LAYER_NEXT) = moved_pointer(GREF(gaddr, at + LAYER_NEXT), from, to);
        }
    }

    /* And each such moby its first. */
    for (gaddr m = GREF(gaddr, OPENRAC_DATA(MOBYS)); any && m != 0 && m < end; m += MOBY_SIZE) {
        if (GREF(gaddr, m + MOBY_LAYERS) != 0) {
            GREF(gaddr, m + MOBY_LAYERS) = moved_pointer(GREF(gaddr, m + MOBY_LAYERS), from, to);
        }
    }

    /* Each kind of particle names its list of textures, numbers of the loaded level's: read elsewhere
     * they are some other texture's, and a blue glow is green. */
    for (uint32_t i = 0; i < PARTICLE_KINDS; ++i) {
        const gaddr at = OPENRAC_DATA(PARTICLE_LISTS) + i * 4u;

        GREF(gaddr, at) = moved_pointer(GREF(gaddr, at), from, to);
    }

    /* A hero names a vehicle and a camera. */
    for (uint32_t k = 0; k < HEROES_COUNT; ++k) {
        relink_owner(OPENRAC_DATA(HEROES) + k * HERO_RECORD + HERO_MOBY, 1, from, to);

        for (size_t i = 0; i < sizeof k_hero_words / sizeof k_hero_words[0]; ++i) {
            const gaddr at = OPENRAC_DATA(HEROES) + k * HERO_RECORD + k_hero_words[i];

            GREF(gaddr, at) = moved_pointer(GREF(gaddr, at), from, to);
        }
    }

    /* And a vehicle its heroes. */
    for (uint32_t k = 0; k < VEHICLES_MOST; ++k) {
        relink_owner(OPENRAC_DATA(VEHICLES) + k * VEHICLE_SIZE + VEHICLE_MOBY, 0, from, to);

        for (size_t i = 0; i < sizeof k_vehicle_words / sizeof k_vehicle_words[0]; ++i) {
            const gaddr at = OPENRAC_DATA(VEHICLES) + k * VEHICLE_SIZE + k_vehicle_words[i];

            GREF(gaddr, at) = moved_pointer(GREF(gaddr, at), from, to);
        }
    }

    /* A view names its cameras: whether one runs a scene keeps everybody from looking for targets. */
    for (uint32_t k = 0; k < VIEWS_COUNT; ++k) {
        const gaddr at = OPENRAC_DATA(VIEWS) + k * VIEW_SIZE + VIEW_CAMERAS;

        GREF(gaddr, at) = moved_pointer(GREF(gaddr, at), from, to);
        GREF(gaddr, at + 4u) = moved_pointer(GREF(gaddr, at + 4u), from, to);
    }
}

/* ---- The stores ---- */

/* The flying pack's members: a level places a store of them, hidden, and a pack takes its own out of it
 * (flyer_follower_take_from_pool). Their leader is of the other class. */
#define PACK_MEMBER 0x242C
#define PACK_LEADER 0x24B7
/* In the leader's settings: the first of its members, and of its beams. */
#define PACK_FIRST 0x244u
#define PACK_BEAMS 0x264u
/* In a member's settings: the next one. */
#define PACK_NEXT 0x2A4u
#define PACK_MOST 16
/* What a class's store is (moby_pool_release): its first and its last, and each one's next is where its
 * parent was. */
#define INTERFACE_STORE 0xF
#define INTERFACE_STORE_SIZE 0x10
enum { STORE_FIRST = 0x08, STORE_LAST = 0x0C };
#define STORE_MOST 256

int rac4_is_stored(gaddr moby) {
    return GREF(int16_t, moby + MOBY_OCLASS) == PACK_MEMBER
           && GREF(uint8_t, moby + MOBY_STATE) < STATE_DEAD
           && (GREF(uint16_t, moby + MOBY_MODE) & MODE_NO_UPDATE) != 0;
}

gaddr rac4_pack_first(gaddr moby) {
    const gaddr settings = GREF(int16_t, moby + MOBY_OCLASS) == PACK_LEADER
                               ? GREF(gaddr, moby + MOBY_SETTINGS)
                               : 0;
    const gaddr first = settings != 0 ? GREF(gaddr, settings + PACK_FIRST) : 0;

    return first != 0 && rac4_slot_of(first) >= 0 && GREF(uint8_t, first + MOBY_STATE) < STATE_DEAD
               ? first
               : 0;
}

/* Empties `f`'s store when one in it is gone: the loaded level puts its mobys back when the hero dies,
 * and another's program does not hear of it. */
static void check_store(Foreign* f) {
    gaddr last = 0;

    for (gaddr moby = f->stored[0], k = 0; moby != 0; moby = GREF(gaddr, moby + MOBY_PARENT), ++k) {
        if (k == STORE_MOST || rac4_slot_of(moby) < 0
            || GREF(int16_t, moby + MOBY_OCLASS) != f->oclass
            || GREF(uint8_t, moby + MOBY_STATE) >= STATE_DEAD
            || (f->oclass == PACK_MEMBER && !rac4_is_stored(moby))) {
            f->stored[0] = 0;
            last = 0;
            break;
        }

        last = moby;
    }

    f->stored[1] = last;
}

/* In the program of `f`'s level, which runs: a class that the loaded level does not have keeps its store
 * to itself. The code that returns a store is the same few words in every class that has one, and the
 * runtime may take one class's for another's in the other program. */
static void swap_store(Foreign* f, int entering) {
    const gaddr store =
        f->own || f->slot == NO_SLOT
            ? 0
            : func_0046D428(f->oclass, INTERFACE_STORE, INTERFACE_STORE_SIZE);

    if (store == 0) {
        return;
    }

    if (entering) {
        check_store(f);
    } else {
        f->stored[0] = GREF(gaddr, store + STORE_FIRST);
        f->stored[1] = GREF(gaddr, store + STORE_LAST);
    }

    openrac_guest_foreign_set(store + STORE_FIRST, f->stored[0]);
    openrac_guest_foreign_set(store + STORE_LAST, f->stored[1]);
}

/* The same for every class of level `level` that was imported. */
static void swap_stores(int level, int entering) {
    for (int k = 0; k < s_foreign_count; ++k) {
        if (s_foreign[k].level == level) {
            swap_store(&s_foreign[k], entering);
        }
    }
}

/* ---- Running a foreign program ---- */

/* Tells the runtime which of the engine's tables a foreign call takes whole: those foreign code reads
 * and writes past the first words of. */
static void carry_tables(void) {
    static const struct {
        gaddr address;
        uint32_t size;
    } k_whole[] = {
        {CLASS_COUNT, 4u},
        {MODELLESS_COUNT, 4u},
        {CLASS_DATA, CLASS_SLOTS * 4u},
        {CLASS_UPDATES, CLASS_SLOTS * 4u},
        {CLASS_INTERFACES, CLASS_SLOTS},
        {CLASS_BY_SLOT, CLASS_SLOTS * 2u},
        {MODELLESS_BY_SLOT, MODELLESS_SLOTS * 2u},
        {SLOT_BY_CLASS, CLASS_NUMBERS},
        {MODELLESS_UPDATES, MODELLESS_SLOTS * 4u},
        {MODELLESS_INTERFACES, MODELLESS_SLOTS},
        {CLASS_TEXTURES, CLASS_SLOTS * 4u},
        {CLASS_MAPPINGS, CLASS_SLOTS * 16u},
        {0x002397C0u, 64u * 0x40u}, /* damage_queue */
        {0x002480E0u, 0x1C000u},    /* moby_grid */
        {0x002640E0u, 0xC0u},       /* moby_grid_block_bitmap */
        {0x002641A0u, 0xA40u},      /* moby_group_lists and the groups' members */
        {0x00264BE0u, 0x800u},      /* target_mobys */
        {0x002653E0u, 0x800u},      /* target_moby_list */
        {LAYERS, 0x440u},           /* the layers and which are in use */
        {0x00266F40u, 0x80u},       /* anim_layer_owners */
        {POSES, POSES_SIZE},
        {0x0026AFC0u, 0x100u}, /* anim_cache_blocks */
        {DYING, DYING_MAX * DYING_SIZE},
        {PACKET_BUFFERS, PACKET_BUFFERS_SIZE},
        {0x002700C0u, 0x200u},  /* particle_used_bitmap */
        {0x002702C0u, 0x400u},  /* particle_texture_coords */
        {PARTICLE_LISTS, PARTICLE_KINDS * 4u},
        {PARTICLE_TEXTURES, PARTICLE_TEXTURES_SIZE},
        {EFFECT_TEXTURES, EFFECT_TEXTURES_SIZE},
        {0x00237540u, 0x400u},  /* shadow_blobs */
        {0x0023F480u, 0x400u},  /* level_directional_lights */
        {0x0023F880u, 0x280u},  /* point_lights and their slots */
        {0x0026F640u, 0x3F8u},  /* level_splines */
        {0x00326A60u, 0x10E0u}, /* projectile_path_slots */
        {0x00328548u, 0x200u},  /* target_claims */
        {0x0023A880u, 0x280u},  /* the occlusion's masks */
        {CAMERAS, CAMERAS_SIZE},
        {HEROES, HEROES_COUNT * HERO_RECORD},
        {VEHICLES, VEHICLES_SIZE},
    };

    /* Each is told once: the runtime knows one it was told before. */
    for (size_t i = 0; i < sizeof k_whole / sizeof k_whole[0]; ++i) {
        openrac_guest_foreign_carry_whole(
            OPENRAC_OVERLAY_EXE, k_whole[i].address, k_whole[i].size
        );
    }

    /* In the levels' own data: who is there to be a target this frame and the next, and what each is
     * (frame_queue_flushed_keys and the two that fill it). */
    openrac_guest_foreign_carry_whole(0, 0x002443C0u, 0x300u);
}

/* Runs the function at `address` with two arguments. */
static uint64_t call2(gaddr address, gaddr a0, gaddr a1) {
    const uint64_t ints[8] = {a0, a1, 0, 0, 0, 0, 0, 0};
    const float floats[8] = {0};
    float result;

    return openrac_guest_call_regs(address, ints, floats, &result, 0);
}

/* This console's hero where the program that runs has the heroes' records, 0 for none. */
static gaddr s_hero;

gaddr rac4_hero_here(void) { return s_running >= 0 ? s_hero : rac4_hero(); }

/* Runs one of the calls of a swap, in the foreign program. */
static void run_call(const Call* call) {
    s_made_count = 0;
    s_particle_count = 0;

    if (!call->moby) {
        /* A draw callback's quads and strips are its own, as when the game runs it. */
        if (s_drawing && !rac4_draw_begins(call->function, call->a0)) {
            return;
        }

        call2(call->function, call->a0, call->a1);
        leave_particles();
        return;
    }

    /* A moby an earlier one of the swap deleted, or gave another update. */
    if (GREF(uint8_t, call->a0 + MOBY_STATE) >= STATE_DEAD
        || GREF(gaddr, call->a0 + MOBY_UPDATE) != SPAWNED_UPDATE) {
        return;
    }

    s_updating = call->a0;
    rac4_enter_arena(call->a0, s_running);
    rac4_helper_before(call->a0);
    rac4_walker_before(call->a0);
    openrac_guest_call_a0(call->function, call->a0);
    rac4_walker_after(call->a0);
    rac4_helper_after(call->a0);
    rac4_leave_arena();
    rac4_ship_leave(call->a0);
    s_updating = 0;
    leave_particles();
    leave_update(call->a0);

    for (int k = 0; k < s_made_count; ++k) {
        leave_update(s_made[k]);
    }

    rac4_apply_side(call->a0);
}

/* What the vehicles' kinds are like, for a foreign program: an enemy asks how near it is to get to one the
 * hero is in. Copied where every program can read it. Returns where the copies are. */
static gaddr copy_kinds(uint32_t* has) {
    static gaddr copies;

    *has = 0;

    if (copies == 0) {
        copies = openrac_guest_static(VEHICLES_MOST * VEHICLE_KIND_SIZE);
    }

    for (uint32_t k = 0; copies != 0 && k < VEHICLES_MOST; ++k) {
        const gaddr kind =
            GREF(gaddr, OPENRAC_DATA(VEHICLES) + k * VEHICLE_SIZE + VEHICLE_KIND);

        if (kind >= PROGRAM_LOW && kind < PROGRAM_HIGH) {
            memcpy(G(copies + k * VEHICLE_KIND_SIZE), G(kind), VEHICLE_KIND_SIZE);
            *has |= 1u << k;
        }
    }

    return copies;
}

/* Runs `count` calls of level `level`'s program, one after another, and comes back. Returns 0 when the
 * program cannot be swapped in. */
static int run_foreign(int level, const Call* calls, int count) {
    const int loaded = openrac_game_loaded_overlay();
    gaddr here[PARTS], there[PARTS], heroes[HERO_NUMBERS];

    /* Already in that program: as it would there. Another's function inside it is left out. */
    if (s_running >= 0) {
        for (int k = 0; s_running == level && k < count; ++k) {
            call2(calls[k].function, calls[k].a0, calls[k].a1);
        }

        return s_running == level;
    }

    /* Which particles call a function of their own: those the loaded level updates so
     * (particle_update_callback, particle_call_own_handler). */
    const gaddr by_table = OPENRAC_LCODE(0, 0x0061AAA0u), by_word = OPENRAC_LCODE(0, 0x00607B58u);
    const gaddr custom = OPENRAC_LCODE(0, 0x0061A5B0u), by_keys = OPENRAC_LCODE(0, 0x00616158u);
    const gaddr by_rules = OPENRAC_LCODE(0, 0x006099C8u);

    for (uint32_t type = 0; type < PARTICLE_TYPES; ++type) {
        const gaddr update = GREF(gaddr, OPENRAC_DATA(PARTICLE_UPDATES) + type * 4u);

        s_calls[type] = update == by_table   ? CALLS_TABLE
                        : update == by_word  ? CALLS_HANDLER
                        : update == custom   ? CALLS_CUSTOM
                        : update == by_keys  ? CALLS_KEYS
                        : update == by_rules ? CALLS_RULES
                                             : CALLS_NONE;
    }

    const gaddr hero = rac4_hero();
    uint32_t has_kind;
    const gaddr kinds = copy_kinds(&has_kind);

    read_parts(here);

    for (uint32_t k = 0; k < HERO_NUMBERS; ++k) {
        heroes[k] = GREF(gaddr, OPENRAC_DATA(HERO_POINTERS) + k * 4u);
    }

    if (openrac_guest_foreign_enter(level, loaded) != 0) {
        return 0;
    }

    openrac_game_restore_overlay(level);
    s_running = level;
    s_updating_level = level;
    read_parts(there);
    relink(here, there);
    s_hero = moved_pointer(hero, here, there);

    /* The heroes by number are where this program has them. */
    for (uint32_t k = 0; k < HERO_NUMBERS; ++k) {
        openrac_guest_foreign_set(
            OPENRAC_DATA(HERO_POINTERS) + k * 4u, moved_pointer(heroes[k], here, there)
        );
    }

    for (uint32_t k = 0; k < VEHICLES_MOST; ++k) {
        if ((has_kind >> k & 1u) != 0) {
            openrac_guest_foreign_set(
                OPENRAC_DATA(VEHICLES) + k * VEHICLE_SIZE + VEHICLE_KIND,
                kinds + k * VEHICLE_KIND_SIZE
            );
        }
    }

    /* Its own sounds in place of the loaded level's. */
    if (s_sounds[level] != 0) {
        openrac_guest_foreign_set(OPENRAC_DATA(SOUND_DEFS), s_sounds[level]);
        openrac_guest_foreign_set(OPENRAC_DATA(SOUND_COUNT), s_sound_counts[level]);
    }

    enter_interfaces(level);
    swap_stores(level, 1);
    s_draw_count = 0;
    const uint32_t dying = GREF(uint32_t, OPENRAC_DATA(DYING_COUNT));
    const uint32_t callbacks = GREF(uint32_t, OPENRAC_LDATA(0, CALLBACKS_COUNT));

    for (int k = 0; k < count; ++k) {
        run_call(&calls[k]);
    }

    leave_dying(dying);
    leave_callbacks(callbacks);
    swap_stores(level, 0);
    leave_interfaces();
    openrac_guest_foreign_leave();
    s_running = -1;
    openrac_game_restore_overlay(loaded);
    relink(there, here);
    leave_draws(level);
    return 1;
}

/* A stand-in's call: its function, in its own level's program. */
static void run_later(int k, gaddr a0, gaddr a1) {
    /* A stand-in of a program gone runs nothing. */
    if (k < s_later_count && s_loads == rac4_program_loads()) {
        const Call call = {s_later[k].function, a0, a1, 0};

        run_foreign(s_later[k].level, &call, 1);
    }
}

/* The draw callbacks that a run left in a list. */
static void draw_batch(gaddr batch) {
    if (batch < (gaddr)s_batch_count && s_loads == rac4_program_loads()) {
        s_drawing = 1;
        run_foreign(
            s_batches[batch].level, s_batch_calls + s_batches[batch].first, s_batches[batch].count
        );
        s_drawing = 0;
    }
}

/* ---- Its sounds ---- */

/* openrac_game_level_part's `take` for a sound bank: loads it, its handle to `user`. */
static void load_bank(void* user, const uint8_t* bytes, size_t size) {
    *(uint32_t*)user = openrac_sound_load_bank(bytes, size);
}

/* Returns the bank of mission `mission` of level `level` (-1: the level's) as a sound's row names it:
 * its place in SOUND_BANKS, though it is far from the game's own and may be below 0. Loads it the first
 * time. NO_BANK for none. */
static int32_t bank_place(int level, int mission) {
    static gaddr places;
    gaddr at = 0;

    for (int k = 0; k < s_bank_count; ++k) {
        if (s_banks[k].level == level && s_banks[k].mission == mission) {
            at = s_banks[k].at;
        }
    }

    if (at == 0) {
        uint32_t handle = 0;

        if (s_bank_count == BANKS_MAX) {
            return NO_BANK;
        }

        if (places == 0) {
            places = openrac_guest_static(BANKS_MAX * 4u);
        }

        /* The sounds of a planet's own classes are in the banks of all its missions, by the same numbers,
         * and not all of them in its own. A map of the multiplayer has its own alone. */
        for (int m = mission < 0 ? 0 : mission;
             handle == 0 && m < (mission < 0 ? OPENRAC_LEVEL_MISSIONS : mission + 1); ++m) {
            openrac_game_level_part(
                level, OPENRAC_LEVEL_PART_MISSION_SOUND_BANK + m, load_bank, &handle
            );
        }

        if (handle == 0 && mission < 0) {
            openrac_game_level_part(level, OPENRAC_LEVEL_PART_SOUND_BANK, load_bank, &handle);
        }

        at = places + (gaddr)s_bank_count * 4u;
        GREF(uint32_t, at) = handle;
        s_banks[s_bank_count].level = level;
        s_banks[s_bank_count].mission = mission;
        s_banks[s_bank_count++].at = at;
    }

    return GREF(uint32_t, at) != 0 ? ((int32_t)at - (int32_t)SOUND_BANKS) / 4 : NO_BANK;
}

/* Unloads the banks of the levels imported from. */
static void unload_banks(void) {
    for (int k = 0; k < s_bank_count; ++k) {
        const uint32_t handle = GREF(uint32_t, s_banks[k].at);

        if (handle != 0) {
            openrac_sound_unload_bank(handle);
        }

        GREF(uint32_t, s_banks[k].at) = 0;
    }

    s_bank_count = 0;
}

/* Whether `level` is that of a mounted game. */
static int is_mount(int level) { return level >= OPENRAC_MOUNT_LEVEL; }

/* Numbers the sounds of a class whose data is at `data`. */
static void number_sounds(const rac4_level_class* of, gaddr data) {
    const gaddr sounds = GREF(gaddr, data + CLASS_SOUND_TABLE);
    const uint32_t count = sounds != 0 ? GREF(uint8_t, data + CLASS_SOUNDS) : 0;

    for (uint32_t k = 0; k < count; ++k) {
        const gaddr at = sounds + k * SOUND_ROW;
        /* The banks of a mounted game are not read yet. */
        const int number = is_mount(of->level) ? -1 : rac4_class_sound_number(of, k);
        const int32_t bank = number >= 0 ? bank_place(of->level, of->mission) : NO_BANK;

        /* A class whose bank cannot be told is silent. */
        GREF(int16_t, at + SOUND_NUMBER) = (int16_t)(bank != NO_BANK ? number : -1);
        GREF(int32_t, at + SOUND_BANK) = bank;
    }
}

/* Copies the sounds level `level`'s code plays by number, as its loader does
 * (level_load_and_start). */
static void import_sounds(int level) {
    const uint8_t* rows = NULL;
    const uint32_t count = s_sounds[level] == 0 ? rac4_level_sounds(level, &rows) : 0;
    const uint32_t size = count * SOUND_ROW;

    if (count == 0 || size > BLOBS + BLOBS_SIZE - s_blobs_end) {
        return;
    }

    const gaddr at = s_blobs_end;
    const int32_t bank = bank_place(level, -1);

    memcpy(G(at), rows, size);
    s_blobs_end = (at + size + 63u) & ~63u;
    s_sounds[level] = at;
    s_sound_counts[level] = count;

    for (gaddr row = at; row < at + size; row += SOUND_ROW) {
        const int number = rac4_level_sound_number(level, GREF(int16_t, row + SOUND_NUMBER));

        GREF(int16_t, row + SOUND_NUMBER) = (int16_t)(bank != NO_BANK ? number : -1);
        GREF(int32_t, row + SOUND_BANK) = bank;
    }
}

/* ---- The classes ---- */

static void register_stand_ins(void);

/* Forgets what was imported into the program before the one loaded. */
static void forget_old_program(void) {
    if (s_loads == rac4_program_loads()) {
        return;
    }

    s_loads = rac4_program_loads();
    s_foreign_count = 0;
    s_later_count = 0;
    s_done_count = 0;
    s_batch_count = 0;
    s_batch_call_count = 0;
    s_table_count = 0;
    s_blobs_end = BLOBS;
    s_running = -1;
    s_updating = 0;
    memset(s_settings_moby, 0, sizeof s_settings_moby);
    memset(s_sounds, 0, sizeof s_sounds);
    rac4_forget_effects();
    unload_banks();
    openrac_guest_forget_foreign();
    register_stand_ins();
}

/* Returns the imported class `oclass` as level `level` has it, or as the first level it came from with
 * a level below 0; NULL for none. */
static Foreign* find_class(int oclass, int level) {
    for (int k = 0; k < s_foreign_count; ++k) {
        if (s_foreign[k].oclass == oclass && (level < 0 || s_foreign[k].level == level)) {
            return &s_foreign[k];
        }
    }

    return NULL;
}

/* Returns the imported class of `moby`, of the level it came from, or NULL: the one it was made of, where
 * it was given another's model since. */
static Foreign* moby_class(gaddr moby) {
    const rac4_noted_moby* noted = rac4_noted(moby);
    const int oclass = noted != NULL && noted->runs != 0 ? noted->runs
                                                         : GREF(int16_t, moby + MOBY_OCLASS);
    Foreign* f = noted != NULL && noted->level != 0 ? find_class(oclass, noted->level - 1) : NULL;

    return f != NULL ? f : find_class(oclass, -1);
}

/* Whether a moby is of class `oclass`, in any look: what wears one moves as its class does. */
static int in_use(int oclass) {
    const gaddr end = GREF(gaddr, OPENRAC_DATA(MOBYS_END));

    for (gaddr m = GREF(gaddr, OPENRAC_DATA(MOBYS)); m != 0 && m < end; m += MOBY_SIZE) {
        if (GREF(uint8_t, m + MOBY_STATE) < STATE_DEAD
            && (GREF(int16_t, m + MOBY_OCLASS) == oclass
                || worn_by(GREF(int16_t, m + MOBY_OCLASS)) == oclass)) {
            return 1;
        }
    }

    return 0;
}

/* Whether one of the imported classes has the slot. */
static int slot_taken(uint32_t slot, int modelless) {
    for (int k = 0; k < s_foreign_count; ++k) {
        const Foreign* f = &s_foreign[k];

        if (!f->own && f->modelless == modelless && f->slot == slot) {
            return 1;
        }
    }

    return 0;
}

/* The classes last asked for keep their slots: a moby is about to be made of them. */
#define ASKED_LATELY 8u

/* Returns a slot for a class: one that has none of those imported, or else that of the class which was
 * not asked for the longest and that no moby is of. NO_SLOT when there is none. */
static uint32_t take_slot(int modelless) {
    const uint32_t first = modelless ? MODELLESS_SLOTS_FIRST : CLASS_SLOTS_FIRST;
    const Foreign* oldest = NULL;

    for (uint32_t slot = (modelless ? MODELLESS_SLOTS : CLASS_SLOTS) - 1u; slot >= first; --slot) {
        if (!slot_taken(slot, modelless)) {
            return slot;
        }
    }

    for (int k = 0; k < s_foreign_count; ++k) {
        const Foreign* f = &s_foreign[k];

        if (!f->own && f->modelless == modelless && f->slot != NO_SLOT
            && s_asked - f->asked >= ASKED_LATELY && (oldest == NULL || f->asked < oldest->asked)
            && !in_use(f->oclass)) {
            oldest = f;
        }
    }

    if (oldest == NULL) {
        return NO_SLOT;
    }

    const uint32_t slot = oldest->slot;
    const int oclass = oldest->oclass;

    GREF(uint8_t, OPENRAC_DATA(SLOT_BY_CLASS) + (gaddr)(unsigned)oclass) = NO_SLOT;

    /* It may have come from several levels. */
    for (int k = 0; k < s_foreign_count; ++k) {
        if (s_foreign[k].oclass == oclass) {
            s_foreign[k].slot = NO_SLOT;
        }
    }

    return slot;
}

/* Registers class `f` in the tables of the program that runs. Returns 0 when there is no room. */
static int register_class(Foreign* f) {
    static gaddr texture_map;
    const uint32_t size = f->is.data_size;

    if (f->data == 0 && size > BLOBS + BLOBS_SIZE - s_blobs_end) {
        return 0;
    }

    f->modelless = f->is.data == NULL;
    f->slot = take_slot(f->modelless);

    if (f->slot == NO_SLOT) {
        return 0;
    }

    /* All of a class's textures are texture 0: the port draws the class's own model. */
    if (texture_map == 0) {
        texture_map = openrac_guest_static(256);
    }

    /* The registering moves the pointers in the data in place, so it starts from the disc's. */
    if (!f->modelless) {
        if (f->data == 0) {
            f->data = s_blobs_end;
            s_blobs_end = (f->data + size + 63u) & ~63u;
        }

        memcpy(G(f->data), f->is.data, size);
    }

    /* The game registers a class after the last one: that is this slot for the call. */
    const gaddr count = OPENRAC_DATA(f->modelless ? MODELLESS_COUNT : CLASS_COUNT);
    const uint32_t was = GREF(uint32_t, count);

    GREF(uint32_t, count) = f->slot;
    func_004631B8(f->data, 0, texture_map, f->oclass);
    GREF(uint32_t, count) = was;

    /* Its update is the stand-in's, and its interface the one the program that runs has for it; the
     * loaded one's goes in when a foreign one leaves. */
    const gaddr updates = OPENRAC_DATA(f->modelless ? MODELLESS_UPDATES : CLASS_UPDATES);
    const gaddr rows = OPENRAC_DATA(f->modelless ? MODELLESS_INTERFACES : CLASS_INTERFACES);

    GREF(gaddr, updates + f->slot * 4u) = f->update != 0 ? SPAWNED_UPDATE : 0;
    GREF(uint8_t, rows + f->slot) =
        interface_row(s_running >= 0 ? s_running : s_loaded, f->oclass);

    if (s_running >= 0) {
        s_loaded_interfaces[(f->modelless ? CLASS_SLOTS : 0) + f->slot] =
            interface_row(s_loaded, f->oclass);
    }

    /* Its textures are not in the GS memory, and its sounds are in its level's bank. */
    if (!f->modelless) {
        GREF(uint32_t, OPENRAC_DATA(CLASS_TEXTURES) + f->slot * 4u) = 0xFFFC0000u;
        number_sounds(&f->is, f->data);
    }

    return 1;
}

/* Gives all that is noted of `f`'s class, which may have come from several levels, its slot. */
static void share_slot(const Foreign* f) {
    for (int k = 0; k < s_foreign_count; ++k) {
        Foreign* other = &s_foreign[k];

        if (other->oclass == f->oclass) {
            other->own = f->own;
            other->slot = f->slot;
            other->data = f->data;
            other->modelless = f->modelless;
            other->asked = s_asked;
        }
    }
}

/* Notes class `oclass` of the mount of level `level`. NULL when it has none. */
static Foreign* note_mounted(int oclass, int level) {
    Foreign made = {.oclass = oclass, .level = level, .native = 1, .slot = NO_SLOT};
    openrac_mounted_class of;

    if (s_foreign_count == FOREIGN_MAX || !openrac_game_mounted_class(oclass, level, &of)) {
        return NULL;
    }

    made.is.level = level;
    made.is.mission = -1;
    made.is.row = -1;
    made.is.data = of.data;
    made.is.data_size = of.data_size;
    made.is.settings_number = -1;
    made.creature = of.creature;
    made.update = of.creature != NULL ? MOUNTED_UPDATE : 0;
    s_foreign[s_foreign_count] = made;
    return &s_foreign[s_foreign_count++];
}

/* Notes class `oclass` as level `level` has it. NULL when the level does not have it or there is no
 * room to. */
static Foreign* note_class(int oclass, int level) {
    Foreign made = {.oclass = oclass, .level = level, .slot = NO_SLOT};
    const Foreign* first = find_class(oclass, -1);
    gaddr there = 0;

    if (s_foreign_count == FOREIGN_MAX) {
        return NULL;
    }

    /* A look is its model: the code is that of the class that wears it. */
    const int of = worn_by(oclass);
    const int in_level = rac4_find_level_class(level, oclass, &made.is);
    const int in_program = program_has(level, of, &there);

    if (!in_level && (!in_program || of != oclass)) {
        return NULL;
    }

    /* The loaded program's own code, or that of the level. */
    made.native = program_has(s_loaded, of, &made.update);
    made.there = there;

    if (!made.native) {
        made.update = there;
    }

    /* A class another level gave has its slot and its data: only its settings are this level's. */
    if (first != NULL) {
        made.own = first->own;
        made.data = first->data;
        made.modelless = first->modelless;
        made.slot = first->slot;
    }

    import_sounds(level);
    rac4_import_sprites(level);
    s_foreign[s_foreign_count] = made;
    return &s_foreign[s_foreign_count++];
}

/* Imports class `oclass` of level `level`, or returns it when it is there. NULL when the level does not
 * have it or there is no room for it. */
static Foreign* import_class(int oclass, int level) {
    int modelless = 0;

    ++s_asked;

    if (oclass <= 0 || (unsigned)oclass >= CLASS_NUMBERS || level <= 0
        || (level >= RAC4_FOREIGN_LEVELS && !is_mount(level))) {
        return NULL;
    }

    Foreign* f = find_class(oclass, level);
    const int asked_in_level = f == NULL && s_running == level;

    f = f != NULL          ? f
        : is_mount(level) ? note_mounted(oclass, level)
                          : note_class(oclass, level);

    if (f == NULL) {
        return NULL;
    }

    const uint32_t slot = slot_of_class(oclass, &modelless);

    /* The level's own, from its start or since a mission that brings it. */
    if (slot != NO_SLOT && slot != f->slot) {
        f->own = 1;
        f->slot = NO_SLOT;
    } else if (slot == NO_SLOT) {
        /* New, or the level started over, or a mission that had it is done. The data is that of the
         * level it came from first, as the model is. */
        Foreign* first = find_class(oclass, -1);

        first->own = 0;
        first->slot = NO_SLOT;

        if (!register_class(first)) {
            /* An enemy may ask for the same class every frame. */
            if (!f->said) {
                char text[200];

                f->said = 1;
                snprintf(
                    text, sizeof text,
                    "moby class %d of level %d is left out: every class slot has a class in use, or "
                    "the port's memory is full",
                    oclass, level
                );
                openrac_game_warn(text);
            }

            return NULL;
        }

        share_slot(first);

        if (!first->modelless) {
            openrac_game_class_imported(oclass, first->level);
        }

    } else {
        share_slot(f);
    }

    /* One that another of its level asks for: its program runs already. */
    if (asked_in_level) {
        swap_store(f, 1);
    }

    return f;
}

/* ---- The updates ---- */

/* Gives the moby of s_done[k] its update back. */
static void give_back(int k) {
    const gaddr moby = s_done[k].moby;

    /* One deleted since, whose slot another has, is that one's. */
    if (GREF(gaddr, moby + MOBY_UPDATE) == UPDATE_DONE) {
        GREF(gaddr, moby + MOBY_UPDATE) = s_done[k].update;
    }
}

/* The game comes to a moby that ran already. */
static void update_done(gaddr moby) {
    for (int k = 0; k < s_done_count; ++k) {
        if (s_done[k].moby == moby) {
            give_back(k);
        }
    }
}

static void setup_call(gaddr moby);
static void arrive_call(gaddr moby);
static void arrive_native(const Foreign* f, gaddr moby);

/* Whether `moby`, of class `f`, is run by its level's program. */
static int runs_there(const Foreign* f, gaddr moby) {
    const rac4_noted_moby* noted = rac4_noted(moby);

    return !f->native || (noted != NULL && noted->there);
}

/* Whether `moby` is to be set up as an encounter sends one out, which is once. */
static int take_due(gaddr moby) {
    rac4_noted_moby* noted = rac4_noted(moby);
    const int due = noted != NULL && noted->due;

    if (due) {
        noted->due = 0;
    }

    return due;
}

/* Some of the game's enemies with nobody to fight do nothing while out of sight (bot_update), and a level
 * places them where the hero comes by. One made here is to fight and follow behind the hero too. What one of
 * those made and hid is left alone: a charge of Ace Hardlight's that is spent lies there unseen for a
 * while, and would go on burning. */
static void stay_awake(gaddr moby) {
    const rac4_noted_moby* noted = rac4_noted(moby);

    if (noted == NULL || noted->maker == 0 || (GREF(uint16_t, moby + MOBY_MODE) & MODE_HIDDEN) == 0) {
        GREF(uint8_t, moby + MOBY_IN_VIEW) = 1;
    }
}

/* Adds `moby`'s update to `calls`, and its setup when that is due: the game sends out mobys that have
 * run once (moby_list_take_stored). Returns how many calls there are. */
static int add_update(const Foreign* f, gaddr moby, Call calls[CALLS_MAX], int count) {
    stay_awake(moby);
    rac4_move_arena(moby);
    calls[count++] = (Call){f->native ? f->there : f->update, moby, 0, 1};

    if (take_due(moby)) {
        calls[count++] = (Call){SETUP_CALL, moby, 0, 1};
        calls[count++] = (Call){ARRIVE_CALL, moby, 0, 1};
    }

    return count;
}

/* Adds to `calls` the updates the game runs next after `moby`'s, those of the same level's that run in
 * its own program, and returns how many calls there are. The game has animated them all by now
 * (moby_update_all_by_order). */
static int gather_updates(gaddr moby, int level, Call calls[CALLS_MAX], int count) {
    for (gaddr next = GREF(gaddr, moby + MOBY_NEXT); next != 0 && count + 3 <= CALLS_MAX;
         next = GREF(gaddr, next + MOBY_NEXT)) {
        const Foreign* f = moby_class(next);

        /* Not one of them: the run ends. */
        if (GREF(uint8_t, next + MOBY_STATE) >= STATE_DEAD || f == NULL || f->update == 0
            || !runs_there(f, next) || f->level != level
            || GREF(gaddr, next + MOBY_UPDATE) != SPAWNED_UPDATE
            || (GREF(uint16_t, next + MOBY_MODE) & MODE_NO_UPDATE) != 0) {
            break;
        }

        count = add_update(f, next, calls, count);
    }

    return count;
}

/* Runs an update that the loaded program has, and notes what it makes. */
static void run_native(const Foreign* f, gaddr moby) {
    const gaddr outer = s_updating;
    const int outer_level = s_updating_level;

    s_updating = moby;
    s_updating_level = f->level;
    stay_awake(moby);
    rac4_move_arena(moby);
    rac4_enter_arena(moby, s_loaded);
    rac4_helper_before(moby);
    rac4_walker_before(moby);
    openrac_guest_call_a0(f->update, moby);
    rac4_walker_after(moby);
    rac4_helper_after(moby);
    rac4_leave_arena();
    rac4_ship_leave(moby);

    if (take_due(moby) && GREF(uint8_t, moby + MOBY_STATE) < STATE_DEAD) {
        setup_call(moby);
        arrive_native(f, moby);
    }

    s_updating = outer;
    s_updating_level = outer_level;
    rac4_apply_side(moby);
}

/* The update of every moby made here, and of every class imported. */
static void spawned_update(gaddr moby) {
    const Foreign* f = moby_class(moby);
    Call calls[CALLS_MAX];

    /* A moby left from a program gone, or a class with no update. */
    if (f == NULL || f->update == 0 || s_loads != rac4_program_loads()) {
        return;
    }

    if (s_running < 0) {
        rac4_list_heroes();
    }

    if (!runs_there(f, moby)) {
        run_native(f, moby);
        return;
    }

    const int own = add_update(f, moby, calls, 0);

    /* Run from another's update: alone. */
    if (s_running >= 0) {
        run_foreign(f->level, calls, own);
        return;
    }

    /* Any the game did not come to. */
    for (int k = 0; k < s_done_count; ++k) {
        give_back(k);
    }

    s_done_count = 0;
    const int level = f->level, count = gather_updates(moby, level, calls, own);

    /* A level whose program cannot be swapped in leaves the class still. */
    if (!run_foreign(level, calls, count)) {
        static int said;

        if (said != level) {
            said = level;
            openrac_game_warn("imported moby classes do not run: their level's program cannot be had");
        }

        return;
    }

    /* The game comes to the others next, and is to leave them. */
    for (int k = own; k < count; ++k) {
        const gaddr at = calls[k].a0;

        if (calls[k].function != SETUP_CALL && calls[k].function != ARRIVE_CALL
            && GREF(uint8_t, at + MOBY_STATE) < STATE_DEAD) {
            s_done[s_done_count].moby = at;
            s_done[s_done_count++].update = GREF(gaddr, at + MOBY_UPDATE);
            GREF(gaddr, at + MOBY_UPDATE) = UPDATE_DONE;
        }
    }
}

/* Whether class `oclass`, made outside any moby's update, is what an imported one makes and the loaded
 * level lacks: a vehicle fires from its driver's update. Imports it when it can be had, from a level
 * that gave a class the loaded program runs. */
static int import_for_hero(int oclass) {
    int modelless = 0, native = 0;

    if (s_foreign_count == 0 || s_loads != rac4_program_loads()
        || slot_of_class(oclass, &modelless) != NO_SLOT) {
        return 0;
    }

    /* The list grows as a class is imported. */
    for (int k = 0, count = s_foreign_count; k < count; ++k) {
        if (s_foreign[k].native) {
            native = 1;

            if (import_class(oclass, s_foreign[k].level) != NULL) {
                break;
            }
        }
    }

    return native;
}

/* Gives `moby` look `look` in the program that runs (moby_change_class), which its class is imported for. */
static void wear(gaddr moby, int look) {
    const int of = GREF(int16_t, moby + MOBY_OCLASS);
    rac4_noted_moby* noted = rac4_noted(moby);

    func_L01_005926C8__game(moby, look, of);

    if (noted != NULL) {
        noted->oclass = (int16_t)look;
    }
}

/* `moby`, just made by another level's code, of a class that the loaded level has too, is run by that
 * code's program all the same: what its maker tells it may be a place in that program's data (the
 * looks of the ribbons between the Reactor's joints). */
static void keep_there(gaddr moby, int oclass) {
    const gaddr update = GREF(gaddr, moby + MOBY_UPDATE);
    const Foreign* f = s_running >= 0 && update != 0 && update != SPAWNED_UPDATE
                           ? import_class(oclass, s_running)
                           : NULL;
    rac4_noted_moby* noted = rac4_noted(moby);

    if (f != NULL && f->native && f->there != 0 && noted != NULL) {
        noted->level = (uint8_t)(s_running + 1);
        noted->there = 1;
        GREF(gaddr, moby + MOBY_UPDATE) = SPAWNED_UPDATE;
    }
}

/* `moby`'s place in the table is a new moby's: whoever still has the old one for its parent has none.
 * The shots of one a mod deleted are still about, and one that makes its next in that place would be that
 * one's parent and child; the game goes up that chain until it ends. */
static void leave_orphans(gaddr moby) {
    const gaddr end = GREF(gaddr, OPENRAC_DATA(MOBYS_END));

    for (gaddr m = GREF(gaddr, OPENRAC_DATA(MOBYS)); m != 0 && m < end; m += MOBY_SIZE) {
        rac4_noted_moby* noted = rac4_noted(m);

        if (GREF(uint8_t, m + MOBY_STATE) >= STATE_DEAD) {
            continue;
        }

        if (GREF(gaddr, m + MOBY_PARENT) == moby) {
            /* It reads whom it brings in before it looks whether there is anyone. */
            if (GREF(int16_t, m + MOBY_OCLASS) == RAC4_ARRIVAL && m != moby) {
                func_0046BDD0(m);
            }

            GREF(gaddr, m + MOBY_PARENT) = 0;
        }

        if (noted != NULL && noted->maker == moby) {
            noted->maker = 0;
        }
    }
}

/* moby_init: notes who made the moby. What one of those made here makes of a class the loaded level
 * does not have (its shot) has that imported first; one that cannot be is made as a class with no data
 * and no update, a dead moby. */
void func_0046BA60(gaddr moby, int oclass, int is_new) {
    rac4_noted_moby* noted = rac4_noted(moby);
    int modelless = 0;

    if (is_new && s_foreign_count != 0) {
        leave_orphans(moby);
    }

    if (noted != NULL) {
        memset(noted, 0, sizeof *noted);
        noted->oclass = (int16_t)oclass;

        if (s_updating != 0) {
            /* The effect one appears with is no part of it. */
            noted->maker = oclass == RAC4_ARRIVAL ? 0 : s_updating;
            noted->level = (uint8_t)(s_updating_level + 1);
        }
    }

    /* The game's own mobys, in every level that imports nothing. */
    if ((unsigned)oclass >= CLASS_NUMBERS
        || (s_updating == 0 && s_running < 0 && !import_for_hero(oclass))) {
        func_0046BA60__game(moby, oclass, is_new);
        return;
    }

    if (s_running >= 0 && s_made_count < (int)(sizeof s_made / sizeof s_made[0])) {
        s_made[s_made_count++] = moby;
    }

    if ((s_updating != 0 || s_running >= 0) && slot_of_class(oclass, &modelless) == NO_SLOT) {
        import_class(oclass, s_updating_level);
    }

    if (slot_of_class(oclass, &modelless) != NO_SLOT) {
        const int look =
            s_updating != 0 ? part_look(GREF(int16_t, s_updating + MOBY_OCLASS), oclass) : 0;

        func_0046BA60__game(moby, oclass, is_new);
        keep_there(moby, oclass);

        if (look != 0 && import_class(look, s_updating_level) != NULL) {
            wear(moby, look);
        }

        return;
    }

    const gaddr by_class = OPENRAC_DATA(SLOT_BY_CLASS) + (gaddr)(unsigned)oclass;
    const gaddr update = OPENRAC_DATA(MODELLESS_UPDATES) + DEAD_SLOT * 4u;
    const gaddr was = GREF(gaddr, update);
    const uint8_t was_slot = GREF(uint8_t, by_class);

    GREF(uint8_t, by_class) = DEAD_SLOT;
    GREF(gaddr, update) = 0;
    func_0046BA60__game(moby, oclass, is_new);
    GREF(gaddr, update) = was;
    GREF(uint8_t, by_class) = was_slot;
}

/* moby_change_class: a planet has some of its enemies look another way in some missions
 * (moby_apply_class_replacement), and brings that look with those missions only. One a mod made keeps the
 * look of the class that was asked for, and with it the number the mod knows it by. */
int func_L01_005926C8(gaddr moby, int oclass, int sequences_of) {
    int modelless = 0;

    if (s_updating != 0
        || ((unsigned)oclass < CLASS_NUMBERS && slot_of_class(oclass, &modelless) == NO_SLOT)) {
        return 0;
    }

    return func_L01_005926C8__game(moby, oclass, sequences_of);
}

/* moby_change_class of the game's program: the bolts that fly from what is destroyed are a moby of one
 * class with another's model. A match has no bolts, so the model comes from a level whose creature is
 * here. Of a class in no table the game makes a moby that it puts in a list past the last one
 * (moby_update_list_build), and the next frame ends in a crash: a moby keeps its own class then. */
int func_00473DE0(gaddr moby, int oclass) {
    rac4_noted_moby* noted = rac4_noted(moby);
    const int was = GREF(int16_t, moby + MOBY_OCLASS);
    int modelless = 0;

    if (s_foreign_count != 0 && s_loads == rac4_program_loads() && (unsigned)oclass < CLASS_NUMBERS
        && slot_of_class(oclass, &modelless) == NO_SLOT) {
        int found = s_updating != 0 && import_class(oclass, s_updating_level) != NULL;

        /* The list grows as a class is imported. */
        for (int k = 0, count = s_foreign_count; !found && k < count; ++k) {
            found = import_class(oclass, s_foreign[k].level) != NULL;
        }

        if (!found) {
            return 0;
        }
    }

    const int changed = func_00473DE0__game(moby, oclass);

    if (changed && noted != NULL && noted->runs == 0
        && GREF(gaddr, moby + MOBY_UPDATE) == SPAWNED_UPDATE) {
        noted->runs = (int16_t)was;
    }

    return changed;
}

/* callback_list_append: what the foreign program adds is kept for leave_draws. */
void func_004493E8(gaddr list, gaddr function, gaddr argument) {
    if (s_running < 0) {
        func_004493E8__game(list, function, argument);
        return;
    }

    if (s_draw_count < (int)(sizeof s_draws / sizeof s_draws[0])) {
        s_draws[s_draw_count].list = list;
        s_draws[s_draw_count].function = function;
        s_draws[s_draw_count++].argument = argument;
    }
}

/* particle_alloc: notes those the foreign code makes, for leave_particles. A match gives one in four of
 * the particles asked for, and its own code is written for that; what a campaign's moby asks for, it
 * gets. It makes some in pairs (a dark one and the glow over it), of which one in four is always the same
 * half. */
gaddr func_00490968(int type) {
    const gaddr thinned = OPENRAC_DATA(PARTICLE_THINNING);
    const int32_t count = GREF(int32_t, thinned);

    const int all = s_running >= 0 || rac4_glowing();

    if (all) {
        GREF(int32_t, thinned) = -1;
    }

    const gaddr particle = func_00490968__game(type);

    if (all) {
        GREF(int32_t, thinned) = count;
    }

    if (s_running >= 0 && particle != 0 && s_particle_count < PARTICLES_MAX) {
        s_particles[s_particle_count++] = particle;
    }

    return particle;
}

/* ---- Making a moby ---- */

/* Writes the settings of the moby placed as `is` at `at`. */
static void write_settings(const rac4_level_class* is, gaddr at) {
    memcpy(G(at), is->settings, is->settings_size);

    /* The pointers in them are offsets from their start. */
    for (size_t pair = 0; pair + 8 <= is->pointers_size; pair += 8) {
        int32_t number;
        uint32_t offset;

        memcpy(&number, is->pointers + pair, 4);
        memcpy(&offset, is->pointers + pair + 4, 4);

        if (number < 0) {
            break;
        }

        if (number == is->settings_number && offset + 4u <= is->settings_size) {
            GREF(gaddr, at + offset) += at;
        }
    }
}

/* Writes class `f`'s settings for `moby` into the port's memory and returns their address, 0 for no
 * room. */
static gaddr make_settings(const Foreign* f, gaddr moby) {
    static uint32_t s_next; /* the place after the one taken last */
    uint32_t place = s_next, tried = 0;

    /* A place no live moby has: one whose moby died, or whose slot another moby has now. The one free
     * the longest, as what the last one made may still read its settings. */
    while (tried < SETTINGS_SLOTS && s_settings_moby[place] != 0
           && GREF(uint8_t, s_settings_moby[place] + MOBY_STATE) < STATE_DEAD
           && GREF(gaddr, s_settings_moby[place] + MOBY_SETTINGS)
                  == SETTINGS + place * SETTINGS_SIZE) {
        place = (place + 1u) % SETTINGS_SLOTS;
        ++tried;
    }

    if (tried == SETTINGS_SLOTS || f->is.settings_size > RAC4_ARENA_AT) {
        return 0;
    }

    s_next = (place + 1u) % SETTINGS_SLOTS;

    const gaddr at = SETTINGS + place * SETTINGS_SIZE;

    memset(G(at), 0, SETTINGS_SIZE);
    s_settings_moby[place] = moby;

    /* A class placed nowhere (its level's code makes it, and fills its settings) has them empty. */
    if (f->is.settings != NULL) {
        write_settings(&f->is, at);
    }

    return at;
}

/* Returns the record named by the word at `at` of `moby`'s settings' header, 0 for none. */
static gaddr header_record(gaddr moby, uint32_t at) {
    const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS);

    return settings != 0 && (GREF(uint16_t, moby + MOBY_MODE) & MODE_HEADER) != 0
               ? GREF(gaddr, settings + at)
               : 0;
}

/* In the program that has the moby's code: the spawn record in `moby`'s settings, 0 for none. A class
 * that is another's in a new look has that one's interface. */
static gaddr spawn_record(gaddr moby, gaddr* table) {
    *table = func_0046D428(
        func_0045CEC8(GREF(int16_t, moby + MOBY_OCLASS)), INTERFACE_ENCOUNTER, INTERFACE_ENCOUNTER_SIZE
    );

    const gaddr get = *table != 0 ? GREF(gaddr, *table) : 0;

    return get != 0 ? (gaddr)call2(get, moby, 0) : 0;
}

/* A pack's leader empties the store of beams that all the packs share as it starts (flyer_leader_init):
 * the level's all start at once. The others about would have beams in their lists that it gives out
 * again, and a list that comes back on itself. */
static void drop_beams(void) {
    const gaddr end = GREF(gaddr, OPENRAC_DATA(MOBYS_END));

    for (gaddr m = GREF(gaddr, OPENRAC_DATA(MOBYS)); m != 0 && m < end; m += MOBY_SIZE) {
        if (GREF(int16_t, m + MOBY_OCLASS) == PACK_LEADER
            && GREF(uint8_t, m + MOBY_STATE) < STATE_DEAD && GREF(gaddr, m + MOBY_SETTINGS) != 0) {
            GREF(gaddr, GREF(gaddr, m + MOBY_SETTINGS) + PACK_BEAMS) = 0;
        }
    }
}

static void free_from_level(gaddr moby);

/* In the program that has its code: gives `moby`, with the spawn record `record`, the abilities it was asked
 * for. Where the level places one with just those at another size it is that one, with its health (the King
 * Leviathan); else it is the usual one with them, which keeps to no place of its level's (a Ghost Striker with
 * a rifle has a perch). KIT_NONE stands for no ability, in a class whose usual one
 * has some. */
static void give_kit(gaddr moby, gaddr record) {
    const rac4_noted_moby* noted = rac4_noted(moby);
    const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS);
    const uint32_t at = record + RECORD_KIT - settings;
    uint8_t kit[KIT_SIZE] = {0};
    const Foreign* f = moby_class(moby);
    rac4_level_class is;

    for (uint32_t k = 0; k < 3u; ++k) {
        kit[k] = (uint8_t)(noted->kit >> (4u * k) & 15u);
        kit[k] = kit[k] == KIT_NONE ? 0 : kit[k];
    }

    if (f != NULL && f->is.placed != NULL
        && rac4_find_level_placed(f->level, f->oclass, at, kit, KIT_SIZE, &is)
        && is.settings_size == f->is.settings_size) {
        float usual, scale;

        memcpy(&usual, f->is.placed + RAC4_PLACED_SCALE * 4, 4);
        memcpy(&scale, is.placed + RAC4_PLACED_SCALE * 4, 4);

        if (usual > 0.0f && scale != usual) {
            GREF(float, moby + MOBY_SCALE) *= scale / usual;
            write_settings(&is, settings);
            free_from_level(moby);
        }
    }

    memcpy(G(settings + at), kit, KIT_SIZE);
}

/* Before its first update: `moby` is of no encounter, and is to be up from the start. */
static void ready_call(gaddr moby) {
    gaddr table;
    gaddr record = spawn_record(moby, &table);

    if (record != 0 && rac4_noted(moby) != NULL && rac4_noted(moby)->kit != 0) {
        give_kit(moby, record);
        record = spawn_record(moby, &table);
    }

    if (GREF(int16_t, moby + MOBY_OCLASS) == PACK_LEADER) {
        drop_beams();
    }

    if (record != 0) {
        GREF(uint8_t, record + RECORD_OWN) = 1;
        GREF(uint8_t, record + RECORD_AT_START) = 1;
        GREF(int32_t, record + RECORD_ZONES) = -1;
        GREF(int32_t, record + RECORD_ZONES + 4u) = -1;
        /* And goes to no place: what its settings name is its own level's. */
        GREF(int32_t, record + RECORD_PATH) = -1;
        GREF(int32_t, record + RECORD_PLACE) = -1;
        GREF(int32_t, record + RECORD_PLACES) = -1;
    }
}

/* After it: sends `moby` out as an encounter does, in no wave and from no place
 * (encounter_member_setup). */
static void setup_call(gaddr moby) {
    gaddr table;
    const gaddr record = spawn_record(moby, &table);

    rac4_helper_setup(moby);

    if (record != 0) {
        GREF(uint8_t, record + RECORD_SENT) = 1;
    }

    if (table == 0) {
        return;
    }

    const gaddr setup = GREF(gaddr, table + 8u), send = GREF(gaddr, table + 12u);

    if (setup != 0) {
        call2(setup, moby, 0);
    }

    if (send != 0 && GREF(uint8_t, moby + MOBY_STATE) < STATE_DEAD) {
        call2(send, moby, 0);
    }

    /* A pack is up from its first update: started over, it takes as many again and loses the first. */
    if (GREF(int16_t, moby + MOBY_OCLASS) == PACK_LEADER) {
        return;
    }

    const gaddr restart = GREF(gaddr, table + 24u);

    /* One that waves send out (encounter_wave_spawn_one) has its looks from that, which starts it over:
     * a robot zombie its head and its plates. */
    if (restart != 0 && GREF(uint8_t, moby + MOBY_STATE) < STATE_DEAD
        && func_0046D428(
               func_0045CEC8(GREF(int16_t, moby + MOBY_OCLASS)), INTERFACE_WAVE, INTERFACE_WAVE_SIZE
           ) != 0) {
        /* Some wait for the wave in their setup, still (the Ghost Zombie). */
        if ((GREF(uint16_t, moby + MOBY_MODE) & MODE_NO_UPDATE) != 0) {
            call2(OPENRAC_LCODE(1, 0x005A8A28u), moby, 0); /* moby_unit_enable */
            GREF(uint16_t, moby + MOBY_MODE) &= (uint16_t)~MODE_NO_UPDATE;
        }

        call2(restart, moby, 0);
        return;
    }

    /* One with no record is not an encounter's but waits, hidden, for whoever brings it in: that
     * shows it and starts it over. */
    if (record == 0 && restart != 0 && GREF(uint8_t, moby + MOBY_STATE) < STATE_DEAD
        && (GREF(uint16_t, moby + MOBY_MODE) & MODE_HIDDEN) != 0) {
        call2(OPENRAC_LCODE(1, 0x005A8A28u), moby, 0); /* moby_unit_enable */
        GREF(uint16_t, moby + MOBY_MODE) &= (uint16_t)~MODE_NO_UPDATE;
        call2(restart, moby, 0);
    }
}

/* After its setup, in the program that has the effect: `moby` appears as the game has those it sends out
 * do, when the mod asked for that. */
static void arrive_call(gaddr moby) {
    rac4_noted_moby* noted = rac4_noted(moby);

    if (noted == NULL || !noted->arrives) {
        return;
    }

    noted->arrives = 0;

    /* Of a pack it is the members that are seen. */
    if (GREF(int16_t, moby + MOBY_OCLASS) == PACK_LEADER) {
        gaddr member = rac4_pack_first(moby);

        GREF(uint8_t, moby + MOBY_OPACITY) = RAC4_SOLID;

        for (int k = 0; k < PACK_MOST && member != 0 && rac4_slot_of(member) >= 0; ++k) {
            rac4_appear(member);
            member = GREF(gaddr, GREF(gaddr, member + MOBY_SETTINGS) + PACK_NEXT);
        }

        return;
    }

    rac4_appear(moby);
}

/* The level whose effect a moby of class `f` appears with: its own, or for one of a mounted game the
 * loaded one, else the first. */
static int arrival_level(const Foreign* f) {
    gaddr update = 0;

    return !is_mount(f->level)                          ? f->level
           : program_has(s_loaded, RAC4_ARRIVAL, &update) ? s_loaded
                                                        : 1;
}

/* The same from the loaded program, which a match's map may have without the effect. */
static void arrive_native(const Foreign* f, gaddr moby) {
    const Foreign* effect = find_class(RAC4_ARRIVAL, arrival_level(f));

    if (effect == NULL || effect->native) {
        arrive_call(moby);
    } else {
        const Call call = {ARRIVE_CALL, moby, 0, 0};

        run_foreign(effect->level, &call, 1);
    }
}

/* Gives `moby` the light of where it stands: a volume's, or as the nearest lit moby has it. */
static void light_up(gaddr moby) {
    const gaddr end = GREF(gaddr, OPENRAC_DATA(MOBYS_END));
    float nearest = -1.0f;

    if (GREF(gaddr, OPENRAC_DATA(LIGHT_VOLUMES)) != 0) {
        func_004723E0(moby);
        return;
    }

    for (gaddr m = GREF(gaddr, OPENRAC_DATA(MOBYS)); m != 0 && m < end; m += MOBY_SIZE) {
        const uint8_t* colour = G(m + MOBY_LIGHT + 4u);
        float d = 0.0f;

        /* One with no colour of its own is not lit, or as any new moby. */
        if (GREF(uint8_t, m + MOBY_STATE) >= STATE_DEAD || m == moby
            || (colour[0] == colour[1] && colour[1] == colour[2])) {
            continue;
        }

        for (unsigned i = 0; i < 3; ++i) {
            const float by =
                GREF(float, m + MOBY_POS + 4u * i) - GREF(float, moby + MOBY_POS + 4u * i);

            d += by * by;
        }

        if (nearest < 0.0f || d < nearest) {
            nearest = d;
            memcpy(G(moby + MOBY_LIGHT), G(m + MOBY_LIGHT), 8);
        }
    }
}

/* Returns the word `word` of the moby placed of class `f`, 0 when none is. */
static uint32_t placed_word(const Foreign* f, int word) {
    uint32_t value = 0;

    if (f->is.placed != NULL) {
        memcpy(&value, f->is.placed + word * 4, 4);
    }

    return value;
}

/* Gives `moby`, of class `f`, what the level's file gives the one it places, as the level's loader
 * sets it (level_mobys_spawn), and the place asked for. */
static void place_moby(const Foreign* f, gaddr moby, const openrac_game_spawn_from* spawn) {
    const gaddr data = GREF(gaddr, moby + MOBY_CLASS_DATA);
    const uint32_t mode = placed_word(f, RAC4_PLACED_MODE), draw = placed_word(f, RAC4_PLACED_DRAW);

    GREF(uint16_t, moby + MOBY_MODE) =
        (uint16_t)((GREF(uint16_t, moby + MOBY_MODE) | mode) & ~(mode & MODE_STORED));

    if (f->is.placed != NULL && data != 0) {
        float scale;

        memcpy(&scale, f->is.placed + RAC4_PLACED_SCALE * 4, 4);
        GREF(float, moby + MOBY_SCALE) = GREF(float, data + CLASS_SCALE) * scale;
    }

    /* A caller's scale is times the moby's own. */
    if (spawn->scale > 0.0f) {
        GREF(float, moby + MOBY_SCALE) *= spawn->scale;
    }

    GREF(int16_t, moby + MOBY_DRAW_DISTANCE) =
        (int16_t)(draw > DRAW_LEAST && draw < 0x400u ? draw : DRAW_LEAST);
    GREF(uint8_t, moby + MOBY_UPDATE_DISTANCE) = UPDATE_ALWAYS;
    GREF(uint8_t, moby + MOBY_IN_VIEW) = 1;

    for (unsigned i = 0; i < 3; ++i) {
        GREF(float, moby + MOBY_POS + 4u * i) = spawn->position[i];
        GREF(float, moby + MOBY_ROT + 4u * i) = i == 2 ? spawn->yaw : 0.0f;
    }

    light_up(moby);

    /* Its bounds, from its data. */
    if (data != 0) {
        func_004706F0(moby);
    }
}

/* `moby` looks for its targets everywhere, and walks no path: what its settings name is its own
 * level's. */
static void free_from_level(gaddr moby) {
    const gaddr target = header_record(moby, HEADER_TARGET);
    const gaddr motion = header_record(moby, HEADER_MOTION);

    if (target != 0) {
        const float range = GREF(float, target + TARGET_RANGE);
        const float height = GREF(float, target + TARGET_HEIGHT);

        GREF(int32_t, target + TARGET_ZONE) = -1;
        GREF(float, target + TARGET_RANGE) =
            range < TARGET_RANGE_LEAST ? TARGET_RANGE_LEAST : range;
        GREF(float, target + TARGET_HEIGHT) =
            height < TARGET_HEIGHT_LEAST ? TARGET_HEIGHT_LEAST : height;
    }

    if (motion != 0) {
        GREF(int32_t, motion + MOTION_PATH) = -1;
    }
}

/* In the program that runs: makes one of class `oclass`, as the level places it, and runs its first
 * update, which puts one of a store in that. Returns it, 0 when it cannot. */
static gaddr make_placed(int oclass) {
    const Foreign* f = import_class(oclass, s_updating_level);
    openrac_game_spawn_from spawn = {0};

    if (f == NULL || f->is.placed == NULL || f->update == 0) {
        return 0;
    }

    const gaddr moby = func_0046B930(oclass, 0);
    const gaddr settings = moby != 0 ? make_settings(f, moby) : 0;
    rac4_noted_moby* noted = moby != 0 ? rac4_noted(moby) : NULL;

    if (settings == 0 || noted == NULL) {
        if (moby != 0) {
            func_0046BDD0(moby);
        }

        return 0;
    }

    for (unsigned i = 0; i < 3; ++i) {
        spawn.position[i] = GREF(float, s_updating + MOBY_POS + 4u * i);
    }

    noted->level = (uint8_t)(f->level + 1);
    GREF(gaddr, moby + MOBY_SETTINGS) = settings;
    GREF(gaddr, moby + MOBY_UPDATE) = SPAWNED_UPDATE;
    place_moby(f, moby, &spawn);
    free_from_level(moby);

    openrac_guest_call_a0(s_running >= 0 ? f->there : f->update, moby);
    return moby;
}

/* `noted`, made for or by `leader`, goes with that one and is on its side. */
static void join_leader(rac4_noted_moby* noted, gaddr leader) {
    const rac4_noted_moby* of = rac4_noted(leader);

    if (noted != NULL && of != NULL) {
        noted->maker = leader;
        noted->side = of->side;
        noted->no_hero = of->no_hero;
        noted->fight_all = of->fight_all;
        noted->team = of->team;
    }
}

gaddr rac4_make_member(int oclass, gaddr leader) {
    const gaddr moby = make_placed(oclass);

    join_leader(moby != 0 ? rac4_noted(moby) : NULL, leader);
    return moby;
}

/* moby_list_take_stored: a pack made here finds the store empty on a planet that has none, and after
 * its level's are all out. What it takes is on its side, and goes when it is deleted. A class the loaded
 * level does not have has no store: the game would take one out of another class's. */
gaddr func_L01_00588BC0(int oclass) {
    int modelless = 0;

    if (s_updating == 0) {
        return func_L01_00588BC0__game(oclass);
    }

    const gaddr ship = rac4_ship_board(s_updating, oclass);

    if (ship != 0) {
        return ship;
    }

    if (oclass == PACK_MEMBER) {
        import_class(oclass, s_updating_level);
    }

    if (slot_of_class(oclass, &modelless) == NO_SLOT) {
        return 0;
    }

    if (oclass != PACK_MEMBER) {
        return func_L01_00588BC0__game(oclass);
    }

    gaddr moby = func_L01_00588BC0__game(oclass);

    if (moby == 0 && make_placed(oclass) != 0) {
        moby = func_L01_00588BC0__game(oclass);
    }

    join_leader(moby != 0 ? rac4_noted(moby) : NULL, s_updating);
    return moby;
}

/* `ship`, of class `f`, which `spawn` put on a side, is to fly and fight, with a pilot of its level. Returns 0
 * when it cannot. */
static int make_fly(const Foreign* f, gaddr ship, const openrac_game_spawn_from* spawn) {
    const Foreign* of = import_class(RAC4_PILOT, f->level);
    const gaddr pilot = of != NULL && of->update != 0 ? func_0046B930(RAC4_PILOT, 0) : 0;
    const gaddr settings = pilot != 0 ? make_settings(of, pilot) : 0;
    rac4_noted_moby* noted = pilot != 0 ? rac4_noted(pilot) : NULL;

    if (settings != 0 && noted != NULL) {
        noted->level = (uint8_t)(of->level + 1);
        join_leader(noted, ship);
        GREF(gaddr, pilot + MOBY_SETTINGS) = settings;
        GREF(gaddr, pilot + MOBY_UPDATE) = SPAWNED_UPDATE;
        place_moby(of, pilot, spawn);
        free_from_level(pilot);

        if (rac4_ship_make(ship, pilot)) {
            /* Its pilot sends it out. */
            rac4_noted(ship)->due = 0;
            rac4_noted(ship)->arrives = 0;
            return 1;
        }
    }

    if (pilot != 0) {
        func_0046BDD0(pilot);
    }

    return 0;
}

/* `gun`, of class `f`, which `spawn` put on a side, is to go and fight, with a gunner of its level. Returns 0
 * when it cannot. */
static int make_walk(const Foreign* f, gaddr gun, const openrac_game_spawn_from* spawn) {
    const Foreign* of = import_class(RAC4_GUNNER, f->level);
    const gaddr gunner = of != NULL && of->update != 0 ? func_0046B930(RAC4_GUNNER, 0) : 0;
    const gaddr settings = gunner != 0 ? make_settings(of, gunner) : 0;
    rac4_noted_moby* noted = gunner != 0 ? rac4_noted(gunner) : NULL;

    if (settings != 0 && noted != NULL) {
        noted->level = (uint8_t)(of->level + 1);
        noted->maker = gun;
        /* A match's program has the gunner and no gun: the two are to be in one. */
        noted->there = of->native && !f->native && of->there != 0;
        GREF(gaddr, gunner + MOBY_SETTINGS) = settings;
        GREF(gaddr, gunner + MOBY_UPDATE) = SPAWNED_UPDATE;
        place_moby(of, gunner, spawn);

        if (rac4_walker_make(gun, gunner)) {
            return 1;
        }
    }

    if (gunner != 0) {
        func_0046BDD0(gunner);
    }

    return 0;
}

int32_t rac4_moby_spawn_from(const openrac_game_spawn_from* spawn) {
    const int loaded = openrac_game_loaded_overlay();
    const struct mp_client* network = rac4_mp_client();

    /* Only in a level, between the game's own updates, and in no match over the network. */
    if (class_table(loaded) == 0 || s_running >= 0 || !rac4_in_level()
        || (network != NULL && network->room.in)) {
        return -1;
    }

    carry_tables();
    forget_old_program();
    s_loaded = loaded;

    const int of = worn_by(spawn->oclass);
    const Foreign* f = import_class(of, spawn->level);

    /* The level has no such class, or there is no room. */
    if (f == NULL || (of != spawn->oclass && import_class(spawn->oclass, spawn->level) == NULL)) {
        return -1;
    }

    /* Only the class is asked for. */
    if ((spawn->flags & OPENRAC_GAME_SPAWN_FROM_PREPARE) != 0) {
        return 0;
    }

    const gaddr moby = func_0046B930(f->oclass, 0);

    /* The level's moby table is full. */
    if (moby == 0) {
        return -1;
    }

    const gaddr settings = make_settings(f, moby);

    /* No room for its settings: a moby that reads them would read address 0. */
    if (settings == 0) {
        func_0046BDD0(moby);
        return -1;
    }

    rac4_noted_moby* noted = rac4_noted(moby);

    if (noted != NULL) {
        const int hostile = (spawn->flags
                             & (OPENRAC_GAME_SPAWN_FROM_HOSTILE | OPENRAC_GAME_SPAWN_FROM_NO_HERO))
                            != 0;

        noted->level = (uint8_t)(f->level + 1);
        noted->side = (spawn->flags & OPENRAC_GAME_SPAWN_FROM_FRIENDLY) != 0 ? RAC4_SIDE_HEROS
                      : hostile                                             ? RAC4_SIDE_ENEMIES
                                                                            : RAC4_SIDE_OWN;
        noted->no_hero = (spawn->flags & OPENRAC_GAME_SPAWN_FROM_NO_HERO) != 0;
        noted->kit = (uint16_t)((spawn->flags & OPENRAC_GAME_SPAWN_FROM_KIT) >> KIT_SHIFT);
        noted->due = f->update != 0;

        /* Nobody sees it before the effect does its part. */
        if ((spawn->flags & OPENRAC_GAME_SPAWN_FROM_ARRIVE) != 0
            && import_class(RAC4_ARRIVAL, arrival_level(f)) != NULL) {
            noted->arrives = 1;
            GREF(uint8_t, moby + MOBY_OPACITY) = 0;
        }
    }

    GREF(gaddr, moby + MOBY_SETTINGS) = settings;

    if (GREF(gaddr, moby + MOBY_UPDATE) != 0) {
        GREF(gaddr, moby + MOBY_UPDATE) = SPAWNED_UPDATE;
    }

    place_moby(f, moby, spawn);

    if (f->creature != NULL) {
        rac4_mounted_start(moby, f->creature);
    } else {
        free_from_level(moby);
    }

    rac4_make_arena(moby, of);

    if (rac4_ship_fights(f->oclass, spawn->flags) && !make_fly(f, moby, spawn)) {
        func_0046BDD0(moby);
        return -1;
    }

    if (rac4_walker_fights(f->oclass, spawn->flags) && !make_walk(f, moby, spawn)) {
        func_0046BDD0(moby);
        return -1;
    }

    if (of != spawn->oclass) {
        wear(moby, spawn->oclass);
    }

    if (f->native) {
        ready_call(moby);
    } else if (f->update != 0) {
        const Call call = {READY_CALL, moby, 0, 0};

        run_foreign(f->level, &call, 1);
    }

    /* One that nobody sends out (it only stands there, or is on no side) appears as it is. */
    if (noted != NULL && noted->arrives && (!noted->due || noted->side == RAC4_SIDE_OWN)) {
        arrive_native(f, moby);
    }

    rac4_apply_side(moby);
    return rac4_slot_of(moby);
}

gaddr rac4_bring(int oclass, gaddr leader, gaddr at, float yaw) {
    const rac4_noted_moby* of = rac4_noted(leader);
    openrac_game_spawn_from spawn = {.oclass = oclass, .yaw = yaw};

    if (of == NULL) {
        return 0;
    }

    spawn.level = of->level - 1;

    for (unsigned k = 0; k < 3; ++k) {
        spawn.position[k] = GREF(float, at + 4u * k);
    }

    const int32_t slot = rac4_moby_spawn_from(&spawn);
    const gaddr moby = slot >= 0 ? rac4_moby_in(slot) : 0;

    if (moby != 0) {
        rac4_noted_moby* noted = rac4_noted(moby);

        join_leader(noted, leader);
        rac4_apply_side(moby);

        if (noted != NULL) {
            noted->brought = 1;
        }
    }

    return moby;
}

int rac4_brought_by(gaddr leader) {
    const gaddr end = GREF(gaddr, OPENRAC_DATA(MOBYS_END));
    int count = 0;

    for (gaddr m = GREF(gaddr, OPENRAC_DATA(MOBYS)); m != 0 && m < end; m += MOBY_SIZE) {
        const rac4_noted_moby* noted = rac4_noted(m);

        count += noted != NULL && noted->brought && noted->maker == leader
                 && GREF(uint8_t, m + MOBY_STATE) < STATE_DEAD;
    }

    return count;
}

int32_t rac4_moby_maker(int32_t slot) {
    const gaddr moby = rac4_in_level() ? rac4_moby_in(slot) : 0;
    const rac4_noted_moby* noted = moby != 0 ? rac4_noted(moby) : NULL;

    if (noted == NULL || noted->maker == 0 || GREF(uint8_t, moby + MOBY_STATE) >= STATE_DEAD
        || rac4_is_stored(moby)) {
        return -1;
    }

    return rac4_slot_of(noted->maker);
}

void rac4_delete_parts(gaddr moby) {
    const gaddr end = GREF(gaddr, OPENRAC_DATA(MOBYS_END));

    rac4_end_arena(moby);
    rac4_ship_end(moby);
    rac4_walker_end(moby);

    /* A part has no settings and no update: its maker moves it. A pack's member out of the store has
     * both, and only its leader moves it; so has a drone of a ring. */
    for (gaddr m = GREF(gaddr, OPENRAC_DATA(MOBYS)); m != 0 && m < end; m += MOBY_SIZE) {
        const rac4_noted_moby* noted = rac4_noted(m);

        if (noted != NULL && noted->maker == moby && GREF(uint8_t, m + MOBY_STATE) < STATE_DEAD
            && ((GREF(gaddr, m + MOBY_SETTINGS) == 0 && GREF(gaddr, m + MOBY_UPDATE) == 0)
                || (noted->oclass == PACK_MEMBER && !rac4_is_stored(m)) || rac4_helper_member(m))) {
            func_0046BDD0(m);
        }
    }
}

/* ---- The stand-ins' addresses ---- */

/* The stand-in of s_later[k], `k` two octal digits. */
#define LATER(k)                                                                                   \
    static void later_##k(gaddr a0, gaddr a1) {                                                    \
        run_later(0##k, a0, a1);                                                                   \
    }
#define LATER_ROW(k)                                                                               \
    LATER(k##0)                                                                                    \
    LATER(k##1)                                                                                    \
    LATER(k##2)                                                                                    \
    LATER(k##3)                                                                                    \
    LATER(k##4)                                                                                    \
    LATER(k##5)                                                                                    \
    LATER(k##6)                                                                                    \
    LATER(k##7)
LATER_ROW(0)
LATER_ROW(1)
LATER_ROW(2)
LATER_ROW(3)

#define LATER_NAMES(k)                                                                             \
    later_##k##0, later_##k##1, later_##k##2, later_##k##3, later_##k##4, later_##k##5,            \
        later_##k##6, later_##k##7

static void register_stand_ins(void) {
    static void (*const k_later[LATER_MAX])(gaddr, gaddr) = {
        LATER_NAMES(0), LATER_NAMES(1), LATER_NAMES(2), LATER_NAMES(3)
    };
    static const struct {
        gaddr address;
        void (*fn)(gaddr);
        const char* name;
    } k_own[] = {
        {SPAWNED_UPDATE, spawned_update, "foreign_class_update"},
        {UPDATE_DONE, update_done, "foreign_class_update_done"},
        {DRAW_BATCH, draw_batch, "foreign_class_draw"},
        {SETUP_CALL, setup_call, "foreign_class_setup"},
        {READY_CALL, ready_call, "foreign_class_ready"},
        {ARRIVE_CALL, arrive_call, "foreign_class_arrive"},
        {MOUNTED_UPDATE, rac4_mounted_update, "mounted_update"},
        {RAC4_MISSILE_UPDATE, rac4_mounted_missile_update, "mounted_missile_update"},
        {RAC4_MARK_DRAW, rac4_mounted_mark_draw, "mounted_mark_draw"},
        {RAC4_BOLT_UPDATE, rac4_mounted_bolt_update, "mounted_bolt_update"},
        {RAC4_BOLT_DRAW, rac4_mounted_bolt_draw, "mounted_bolt_draw"},
        {RAC4_BLADES_DRAW, rac4_mounted_blades_draw, "mounted_blades_draw"},
        {RAC4_PUFF_UPDATE, rac4_mounted_puff_update, "mounted_puff_update"},
    };
    openrac_fn_entry entries[LATER_MAX + sizeof k_own / sizeof k_own[0] + 1];
    size_t n = 0;

    /* Each has its address, 16 bytes apart. */
    for (int k = 0; k < LATER_MAX; ++k, ++n) {
        entries[n].address = LATER_BASE + (gaddr)k * 16u;
        entries[n].fn = (openrac_host_fn)k_later[k];
        entries[n].name = "foreign_class_later";
    }

    for (size_t i = 0; i < sizeof k_own / sizeof k_own[0]; ++i, ++n) {
        entries[n].address = k_own[i].address;
        entries[n].fn = (openrac_host_fn)k_own[i].fn;
        entries[n].name = k_own[i].name;
    }

    entries[n].address = RAC4_MOUNTED_ACT;
    entries[n].fn = (openrac_host_fn)rac4_mounted_act;
    entries[n++].name = "mounted_act";
    openrac_guest_register(OPENRAC_OVERLAY_EXE, entries, n);
}
