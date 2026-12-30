/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * A moby of any story level's, made in the level loaded (openrac_api moby_spawn_from): an enemy of
 * Marcadia in Annihilation Nation. The multiplayer maps have their own way in
 * (mp_foreign_class.c, a pack OpenRAC Editor writes); here nothing is packed: all of it is read
 * from the player's disc when a mod asks for it.
 *
 * What a class needs, and where it comes from (openrac_game_level_part):
 *   its data        the level's core data, by the class table of its core index; copied to the
 *                   port's memory and registered with the loaded level's moby_class_register
 *   its update      the level's program: the update runs in that program, swapped in for the call
 *                   (openrac_guest_foreign_enter), as rac1's imported classes do
 *   its settings    the first placed moby of the class in the level's gameplay file: every
 *                   placement of an enemy class has the same block, the numbers it fights by. What
 *                   it names of its own level (other mobys) is cut
 *   its places      the volumes, zones and paths its settings name by number: all of them are the
 *                   box the caller gives (the arena), so an enemy that waits for the hero to come
 *                   near is awake, and one that walks a path walks a ring in the box. Or they are its
 *                   own level's, moved to where the caller has that level (rac3_moby_home)
 *
 * A class the foreign code spawns (its shot, its shield) is registered the same way as it is first
 * made. A function the foreign code leaves for later (a draw callback, an update set by hand) is
 * the loaded level's copy where it has one, else a stand-in that goes back in for the call.
 *
 * Swapping a program in and out takes some 0.3 ms, and a fight is dozens of mobys (each shot is
 * one): the updates of one level's mobys that the game runs one after another share a swap, and so
 * do their draw callbacks.
 *
 * Its effects: the textures every level has are the loaded one's; those only its level has, and the
 * sprites of the particle types the loaded level lacks, are copied to the port's memory as they are
 * drawn (foreign_textures.h).
 *
 * Its sounds: its level's sound bank is loaded beside the loaded level's, and the class's sounds are
 * numbered in it as its level's loader does. The level's own list of sounds, which its code plays by
 * number, is in place of the loaded level's while that code runs. */
#include "foreign_class.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "foreign_textures.h"
#include "game_protos.h"
#include "openrac/foreign.h"
#include "openrac/game_host.h"
#include "openrac/guest.h"
#include "openrac/sound_engine.h"
#include "pal60_data.h"
#include "rac3_version.h"

int32_t rac3_moby_spawn_from(const openrac_game_spawn_from* spawn);

/* moby_init, the levels' copy (libraries.tsv, wrap): the class the foreign code makes. */
void func_L01_00439058(gaddr moby, int oclass);
void func_L01_00439058__game(gaddr moby, int oclass);

/* enemy_find_target, the levels' copy (libraries.tsv, wrap): who an enemy goes for. */
int func_L01_00456C98(
    gaddr seeker, int zone, gaddr from, int any_state, int no_hero, int skip_class, int team,
    int zone_line, float radius, float height, float scale, unsigned char line,
    unsigned char no_bonus
);
int func_L01_00456C98__game(
    gaddr seeker, int zone, gaddr from, int any_state, int no_hero, int skip_class, int team,
    int zone_line, float radius, float height, float scale, unsigned char line,
    unsigned char no_bonus
);

/* particle_alloc, the levels' copy (libraries.tsv, wrap): the particles the foreign code makes. */
gaddr func_L01_004618E0(int type);
gaddr func_L01_004618E0__game(int type);

/* moby_class_change, the levels' copy (libraries.tsv, wrap): the model an enemy changes to. */
int func_L01_00446058(gaddr moby, int oclass, int base);
int func_L01_00446058__game(gaddr moby, int oclass, int base);

/* enemy_infection_update, the levels' copy (libraries.tsv, wrap): the Infector's hold on an enemy, a
 * frame of it. `record` is the enemy's health and what goes with it. */
int func_L01_00452860(gaddr moby, gaddr record, gaddr target);
int func_L01_00452860__game(gaddr moby, gaddr record, gaddr target);

/* enemy_roster_add, the levels' copy (libraries.tsv, wrap): who can be looked for, and on which side. */
void func_L01_00456BD0(gaddr moby, int side);
void func_L01_00456BD0__game(gaddr moby, int side);

/* moby_anim_blend, the levels' copy: to a sequence from a keyframe of it, in so many ticks. */
void func_L01_00444D90(gaddr moby, int sequence, int keyframe, int ticks);

/* damage_queue_get, the levels' copy (libraries.tsv, wrap): the hit a moby waits with, if it is of one of
 * the kinds in `mask`. */
gaddr func_L01_00447490(gaddr moby, int mask, int keep);
gaddr func_L01_00447490__game(gaddr moby, int mask, int keep);

/* popup_queue_push, the levels' copy (libraries.tsv, wrap): starts a scene of the level's. */
int func_L01_0041A120(gaddr queue, int scene);
int func_L01_0041A120__game(gaddr queue, int scene);

/* moby_damage_record, the levels' copy (libraries.tsv, wrap). */
int func_L01_00443828(gaddr moby);
int func_L01_00443828__game(gaddr moby);

/* hero_tick, the levels' copy (libraries.tsv, wrap): the hero's frame. */
void func_L01_004E20E8(void);
void func_L01_004E20E8__game(void);
/* The same of the levels with one of their own (libraries.tsv, wrap): Marcadia, Aquatos, Tyhrranosis and
 * the Aquatos base, and Florana. */
void func_L04_004F21E8(void);
void func_L04_004F21E8__game(void);
void func_L02_004B8000(void);
void func_L02_004B8000__game(void);

/* hero_set_character, the levels' copy, and hero_enter_body of the program that has Clank and giant Clank
 * (libraries.tsv, wrap): the hero becomes `moby`. */
void func_L01_004ED3F8(int body, int state, gaddr moby);
void func_L01_004ED3F8__game(int body, int state, gaddr moby);
void func_L23_004CF590(int body, int state, gaddr moby);
void func_L23_004CF590__game(int body, int state, gaddr moby);

/* moby_anim_frame, the levels' copy (libraries.tsv, wrap): a key of a moby's sequence, to `out`. */
int func_L01_004DFCC8(gaddr moby, int sequence, int key, int out);
int func_L01_004DFCC8__game(gaddr moby, int sequence, int key, int out);

/* hero_change_state of the program that has Clank and giant Clank (libraries.tsv, wrap). */
int func_L23_004E3428(int state, int animate);
int func_L23_004E3428__game(int state, int animate);

int32_t rac3_hero_body(int32_t body);
int32_t rac3_moby_damage(int32_t slot, float times);
void rac3_post_hit(
    gaddr victim, gaddr attacker, uint32_t mask, float damage, const float position[3], const float velocity[3]
);
int32_t rac3_moby_home(int32_t slot, const float moved[3]);
int32_t rac3_moby_maker(int32_t slot);
int32_t rac3_moby_follow(int32_t slot, int32_t enabled);
int32_t rac3_moby_fight_all(int32_t slot, int32_t enabled);

/* NTSC-U: its levels' class tables are not listed yet (k_levels), so nothing is imported. */
#if !RAC3_PAL

int32_t rac3_moby_spawn_from(const openrac_game_spawn_from* spawn) {
    (void)spawn;
    return -1;
}

int32_t rac3_hero_body(int32_t body) {
    (void)body;
    return -1;
}

int32_t rac3_moby_damage(int32_t slot, float times) {
    (void)slot;
    (void)times;
    return -1;
}

int32_t rac3_moby_home(int32_t slot, const float moved[3]) {
    (void)slot;
    (void)moved;
    return -1;
}

int32_t rac3_moby_maker(int32_t slot) {
    (void)slot;
    return -1;
}

int32_t rac3_moby_follow(int32_t slot, int32_t enabled) {
    (void)slot;
    (void)enabled;
    return -1;
}

int32_t rac3_moby_fight_all(int32_t slot, int32_t enabled) {
    (void)slot;
    (void)enabled;
    return -1;
}

void func_L01_004E20E8(void) {
    func_L01_004E20E8__game();
}

void func_L04_004F21E8(void) {
    func_L04_004F21E8__game();
}

void func_L02_004B8000(void) {
    func_L02_004B8000__game();
}

void func_L01_004ED3F8(int body, int state, gaddr moby) {
    func_L01_004ED3F8__game(body, state, moby);
}

void func_L23_004CF590(int body, int state, gaddr moby) {
    func_L23_004CF590__game(body, state, moby);
}

int func_L01_004DFCC8(gaddr moby, int sequence, int key, int out) {
    return func_L01_004DFCC8__game(moby, sequence, key, out);
}

int func_L23_004E3428(int state, int animate) {
    return func_L23_004E3428__game(state, animate);
}

void func_L01_00439058(gaddr moby, int oclass) {
    func_L01_00439058__game(moby, oclass);
}

int func_L01_00456C98(
    gaddr seeker, int zone, gaddr from, int any_state, int no_hero, int skip_class, int team,
    int zone_line, float radius, float height, float scale, unsigned char line,
    unsigned char no_bonus
) {
    return func_L01_00456C98__game(
        seeker, zone, from, any_state, no_hero, skip_class, team, zone_line, radius, height, scale,
        line, no_bonus
    );
}

gaddr func_L01_004618E0(int type) {
    return func_L01_004618E0__game(type);
}

int func_L01_00446058(gaddr moby, int oclass, int base) {
    return func_L01_00446058__game(moby, oclass, base);
}

int func_L01_00452860(gaddr moby, gaddr record, gaddr target) {
    return func_L01_00452860__game(moby, record, target);
}

void func_L01_00456BD0(gaddr moby, int side) {
    func_L01_00456BD0__game(moby, side);
}

gaddr func_L01_00447490(gaddr moby, int mask, int keep) {
    return func_L01_00447490__game(moby, mask, keep);
}

int func_L01_0041A120(gaddr queue, int scene) {
    return func_L01_0041A120__game(queue, scene);
}

int func_L01_00443828(gaddr moby) {
    return func_L01_00443828__game(moby);
}

int rac3_foreign_effect_image(int n, openrac_game_ui_image* out) {
    (void)n;
    (void)out;
    return 0;
}

int rac3_foreign_particle_texture(int n, uint32_t* pixels, uint32_t* palette, int* log2_side) {
    (void)n;
    (void)pixels;
    (void)palette;
    (void)log2_side;
    return 0;
}

#else

uint32_t rac3_program_loads(void); /* program.c */

/* The classes imported at once, the mobys whose level is noted, and the class numbers there are. */
#define FOREIGN_MAX 256
#define MOBYS_NOTED 4096
#define CLASS_NUMBERS 0x2000u
/* The class slots of a level's tables, and those of the classes with no data. */
#define CLASS_SLOTS 240u
#define MODELLESS_SLOTS 128u
#define NO_SLOT 0xFFu
/* Annihilation Nation, whose own enemies wait in a pool for its challenges, and the Starship Phoenix,
 * whose VR deck's do. */
#define POOL_LEVEL 7
#define VR_LEVEL 3
/* The levels by number; what is read of one takes some 9 MB. */
#define LEVELS 64

/* Code addresses past the game's 32 MiB, where no program has code: the update of every imported
 * class, and the stand-ins of functions left for later. */
#define FOREIGN_UPDATE 0x0FF20000u
#define LATER_BASE 0x0FF30000u
#define LATER_MAX 64
#define UPDATE_DONE (LATER_BASE + LATER_MAX * 16u) /* the update of a moby run already this frame */
#define DRAW_DONE (UPDATE_DONE + 16u)              /* a draw callback run already */
#define HERO_CALL (UPDATE_DONE + 32u)              /* the hero's frame in another body */
#define NATIVE_UPDATE (UPDATE_DONE + 48u)          /* a loaded level's own class, made here */
#define VISIT (UPDATE_DONE + 64u) /* another host file's work (rac3_foreign_visit) */
#define FIGHT_ALL_UPDATE (UPDATE_DONE + 80u) /* a moby of the level's own that fights everybody */

/* The classes' data: some 200 KB each, so for as many as the level has slots for. Then the port's
 * memory, by use: the live mobys' settings, then the arena. */
#define BLOBS GUEST_PORT_CLASSES
#define BLOBS_SIZE GUEST_PORT_CLASSES_SIZE
#define SETTINGS GUEST_PORT_LOW
#define SETTINGS_SIZE 0x2000u /* the biggest class's is 0x1F80 (measured) */
#define SETTINGS_SLOTS 256u
#define ARENA (SETTINGS + SETTINGS_SLOTS * SETTINGS_SIZE)
/* A level's own places (build_home), between the arena and the hero's other body (HERO_COPY): the most
 * a level has is 0x29500 bytes (measured). */
#define HOME (ARENA + 0x00014000u)
#define HOME_END (ARENA + 0x00060000u)

/* A moby (0x100 bytes). */
enum {
    MOBY_SIZE = 0x100,
    MOBY_BALL = 0x00, /* the ball it is in: its middle and how big */
    MOBY_POS = 0x10,
    MOBY_STATE = 0x20,
    MOBY_GROUP = 0x21,
    MOBY_CLASS_DATA = 0x24,
    MOBY_NEXT = 0x28, /* the next the game updates this frame */
    MOBY_SCALE = 0x2C,
    MOBY_UPDATE_DISTANCE = 0x30,
    MOBY_DRAW_DISTANCE = 0x32,
    MOBY_MODE = 0x34,
    MOBY_LIGHT = 0x38, /* its colour and light, eight bytes */
    MOBY_FROM_KEYFRAME = 0x40,
    MOBY_FROM_SEQUENCE = 0x42,
    MOBY_SEQUENCE = 0x43,
    MOBY_FROM = 0x58, /* the pose it blends from */
    MOBY_UPDATE = 0x64,
    MOBY_SETTINGS = 0x68,
    MOBY_OCLASS = 0xAA,
    MOBY_MISSION = 0xB0,
    MOBY_MISSION_PART = 0xB1,
    MOBY_UID = 0xB2,
    MOBY_ROT = 0xF0
};

/* In MOBY_FROM_SEQUENCE: it blends from a kept pose, MOBY_FROM_KEYFRAME its number. */
#define FROM_POSE 0xFFu

/* A particle of these types calls the function its word names (particle_update_via_callback). */
#define PARTICLE_CALLBACK_A 0x55
#define PARTICLE_CALLBACK_B 0x5D
#define PARTICLE_FUNCTION 0x3Cu
/* The particle that changes by keys (a thruster's exhaust), and where it names them: {its colours,
 * its sizes, its times, the last key (s16)}, KEYS_SIZE bytes in all. */
#define PARTICLE_KEYFRAMES 0x56
#define PARTICLE_KEYS 0x30u
/* And the one that has a routine of its own, by a table that this word names. */
#define PARTICLE_CUSTOM 0x75
#define PARTICLE_CUSTOM_LONG 0x78
#define PARTICLE_ROUTINE 0x24u
#define PARTICLE_ROUTINE_LONG 0x34u
#define KEYS_SIZE 24u
#define KEYS_LAST 12u

#define STATE_DEAD 0x80u       /* and over: a dead or free moby */
#define NOT_RECORDED 0x80u     /* in MOBY_MISSION_PART: its death is no part of the save */
#define MODE_ENEMY 0x20u       /* what every placed enemy has (measured) */
#define SETTINGS_REACTIONS 0x10u /* in an enemy's settings: where its reactions are */
#define REACTIONS_COLOUR 4u      /* in those: its own colour */
#define MODE_NO_UPDATE 0x2u    /* the game does not run its update (func_L01_0045E5C0) */
#define MODE_STILL 0x40u       /* nor its animation */
#define RANGE_IN_ARENA 0x60u   /* the least update and draw distance: an arena is wider than 64 */

/* A class's data: its sounds, its scale and its mode bits. */
enum {
    CLASS_SOUNDS = 0x0D,
    CLASS_SCALE = 0x24,
    CLASS_SOUND_TABLE = 0x28,
    CLASS_MODE = 0x44,
    CLASS_TARGET = 0x46 /* how it is aimed at (moby_fade_effect_update sets a look's) */
};

#define SOUND_ROW 0x20u
#define SOUND_NUMBER 0x1Au /* in a row: the sound's number in its bank, -1 none */
#define SOUND_BANK 0x1Cu   /* the bank: a place in SOUND_BANKS */
/* The banks loaded (their handles, 0 or -1 for none): the level's, then its chunks'. */
#define SOUND_BANKS 0x001A3140u
#define BANKS_OF_LEVEL 4u

/* A placed moby's words in the gameplay file (seen in game code: func_L01_00428098). */
enum {
    PLACED_SIZE = 0,
    PLACED_OCLASS = 10,
    PLACED_SCALE = 11,
    PLACED_DRAW = 12,
    PLACED_UPDATE = 13,
    PLACED_SETTINGS = 26,
    PLACED_MODE = 28,
    PLACED_WORDS = 34
};

/* The gameplay file's header words: its mobys, the links from a moby's settings to other mobys, the
 * settings' (offset, size) table, the settings, and the pointers inside them. */
enum {
    FILE_MOBYS = 0x4C,
    FILE_LINKS = 0x58,
    FILE_SETTINGS_TABLE = 0x5C,
    FILE_SETTINGS = 0x60,
    FILE_POINTERS = 0x64,
    /* And its places: the volumes of each kind, the paths, the zones. */
    FILE_CUBOIDS = 0x68,
    FILE_SPHERES = 0x6C,
    FILE_CYLINDERS = 0x70,
    FILE_PATHS = 0x78,
    FILE_ZONES = 0x98
};

/* The core index's words: the count and offset of a class table's rows, and other blocks. */
#define INDEX_MOBYS 0x18u
#define INDEX_MOBY_ROW 32u
/* Its particle sprites and its effect textures: the count and the rows of each, sixteen bytes a row
 * {palette, pixels} in their bank ({palette, -, pixels, side} for a sprite), and the banks. */
#define INDEX_SPRITES 0x50u
#define INDEX_EFFECTS 0x58u
#define INDEX_SPRITE_BANK 0x64u
#define INDEX_EFFECT_BANK 0x68u
/* The sprites each particle type uses: {types, sprites, -, -}, by type the place of its list from
 * the block's start (0 for none), then the lists, a byte a sprite. */
#define INDEX_PARTICLE_TYPES 0x6Cu
/* Its sounds: spans of the block it names, each {offset, count} (s16). First the level's own rows,
 * then their numbers in the bank, then a span for each row of the class table: which bank (-1 the
 * level's, else a chunk's), and the numbers. A number is four bytes, the first two of use. */
#define INDEX_SOUNDS 0x70u

/* The engine's tables, at Veldin's addresses (OPENRAC_LDATA). */
#define L1_TEXTURE_UPLOADS 0x001E7880u   /* the effect textures sent this frame */
#define L1_EFFECT_TEXTURES 0x001E7C80u   /* by number: where each is, 16 bytes */
#define L1_BLOB_SHADOWS 0x001E8C80u      /* the round shadows drawn this frame */
/* Which of the 2048 particles are in use, a bit each, and as many bits again for those drawn apart. */
#define L1_PARTICLES_USED 0x00220840u
#define PARTICLES_USED_SIZE 0x200u
#define L1_PARTICLE_SPRITES 0x00221098u  /* by particle type: its list of sprites */
#define L1_TARGET_CLAIMS 0x0024F9E0u     /* who goes for whom */
#define L1_PROJECTILE_CURVES 0x00250100u /* the flights of shots */
#define L1_CLASS_COUNT 0x001E0000u       /* the classes with data */
/* The eight lights a level's code can have on its world: each one's numbers, which pieces of the world
 * it reaches (how many of each sort, and where their numbers are), and those numbers. */
#define LIGHTS 8u
#define L1_LIGHTS 0x001F1B40u
#define LIGHT_SIZE 0x20u
#define L1_LIGHT_REACHES 0x001F1C40u
#define LIGHT_REACH_SIZE 0x30u
#define LIGHT_REACH_NUMBERS 0x0Cu
#define L1_LIGHT_NUMBERS 0x001F1DC0u
#define LIGHT_NUMBERS_SIZE 0x400u
/* And where the three sorts of pieces are: the shrubs, the terrain's and the ties. */
#define L1_SHRUB_BOUNDS 0x001E0DC8u
#define L1_TERRAIN 0x001E0E90u
#define L1_TIE_BOUNDS 0x001E0ED4u
#define L1_FOG 0x001DF9E4u /* its colour, two distances and two strengths */
#define L1_FOG_SIZE 0x14u
#define L1_MODELLESS_COUNT 0x001E0004u   /* the classes with none */
#define L1_CLASS_DATA 0x001FD180u        /* by slot: the class's data */
#define L1_CLASS_UPDATES 0x001FD540u     /* its update */
#define L1_CLASS_INTERFACES 0x001FD900u  /* its interface's row (a byte) */
#define L1_CLASS_BY_SLOT 0x001FD9F0u     /* its number (s16) */
#define L1_SLOT_BY_CLASS 0x001FDBD0u     /* by class number: its slot (a byte) */
#define L1_MODELLESS_UPDATES 0x001FFBD0u /* the same for the classes with none */
#define L1_MODELLESS_INTERFACES 0x001FFDD0u
#define L1_TEXTURE_PLACES 0x00200670u    /* by slot */
#define L1_TEMPORARY_CLASSES 0x0021F5E0u /* the count of classes on top of the level's own */
#define L1_MOBYS 0x001E001Cu             /* the moby table: its start and its end */
#define L1_MOBYS_END 0x001E0024u
#define L1_DAMAGE_QUEUE 0x001EEC80u
#define L1_QUEUE_NEXT 0x001EAA14u /* and its next place, which the game writes a hit to */
/* The layers of the mobys' animation (0x400 bytes), and right after them the 16 poses kept while a
 * moby blends from one that is no keyframe (0x800 bytes each), and a vector of each. */
#define L1_ANIMATION_LAYERS 0x001F4740u
#define LAYERS 16u
#define LAYER_SIZE 0x40u
#define LAYER_STATE 0x04u /* 0: free */
#define LAYER_NEXT 0x1Cu  /* the moby's next one */
#define MOBY_LAYERS 0x50u /* its first layer, and to MOBY_LAYERS_END what else its animation points at */
#define MOBY_LAYERS_END 0x60u
#define L1_POSES 0x001F4B40u
#define POSES 16u
#define POSE_SIZE 0x800u
/* The arcs of lightning between a wreck's pieces (func_L01_003D4C08): the style they name in their
 * variables, a table of the program that made them. */
#define L1_ARC_STYLE 0x001DF3C0u
#define ARC_CLASS 7142
#define ARC_STYLE 672u
/* The Tyhrranoids' electric shot (arc_shot_spawn): the shape of its curve, named the same way. */
#define SHOT_CLASS 6972
#define SHOT_SHAPE 192u
#define SHOT_SHAPE_SIZE 0x40u
/* enemy_find_target's side when an enemy asks: the hero and who fights beside the hero; and when one
 * of those asks: the enemies. */
#define ENEMIES_LOOK_FOR 1
#define HEROS_LOOK_FOR 3
#define HERO_HEALTH 0x001A7430u
/* How far one that fights everybody looks, at the least. */
#define SIGHT_OF_ALL 60.0f
/* The byte of an enemy's health record that the Infector sets. */
#define RECORD_INFECTED 0x2Fu
/* Who can be looked for (enemy_roster_add): how many, the mobys and the side of each. */
#define L1_ROSTER_COUNT 0x001D6774u
#define L1_ROSTER 0x001EFFE8u
#define L1_ROSTER_SIDES 0x001F01E8u
/* And those signed up for the next frame. */
#define L1_ROSTER_NEXT_COUNT 0x001D6778u
#define L1_ROSTER_NEXT 0x001F00E8u
#define ROSTER 64
/* The hero: where the hero stands, where shots at the hero go, and the hero's moby. */
#define HERO_POSITION 0x001A4C60u
#define HERO_AIMED_AT 0x001A4CB0u
#define HERO_MOBY 0x001A71A0u
/* The updates the hero cannot be hit again for (s16). */
#define HERO_SAFE 0x001A4DBCu
/* A hit in the queue: who made it, of what kind, and whose it is. */
#define HITS 64u
#define HIT_SIZE 0x40u
#define HIT_ATTACKER 0x20u
#define HIT_FLAGS 0x24u
#define HIT_DAMAGE 0x2Cu
#define HIT_VICTIM 0x38u
#define HIT_FROM_HERO 0x10000u
#define HIT_FROM_ENEMY 1u
#define MOBY_CLASS_SLOT 0x22u
#define MOBY_HIT 0xA8u    /* a moby's next hit in the queue, 0xFF for none */
#define MOBY_PARENT 0xB8u /* who fired it */
#define L1_POSE_OWNERS 0x001DFF80u /* by pose: the moby that blends from it; then a word more each */
#define L1_DEATH_COUNT 0x001E1740u /* the dying mobys, and their list */
#define L1_DEATHS 0x00271B40u
/* The grid of the mobys that can be touched: 64 x 64 cells, their lists and the map of free blocks
 * (ball_damage, moby_update_bounds). */
#define L1_MOBY_GRID 0x00201D60u
#define MOBY_GRID_SIZE 0x1C0C0u
#define L1_GROUPS 0x0021DE20u
#define L1_GROUP_LISTS 0x0021E260u
#define L1_TARGETS 0x0021E860u
#define TARGETS_SIZE 0x200u
#define L1_GROUP_COUNT 0x001E0058u
#define L1_CUBOIDS 0x001E0100u
#define L1_CUBOID_COUNT 0x001E0104u
#define L1_SPHERES 0x001E0124u
#define L1_SPHERE_COUNT 0x001E0128u
#define L1_CYLINDERS 0x001E012Cu
#define L1_CYLINDER_COUNT 0x001E0130u
#define L1_PATH_COUNT 0x001E0134u
#define L1_PATHS 0x0021F6C0u
#define L1_ZONES 0x001DFC4Cu
#define L1_SOUND_COUNT 0x001DFB68u /* the level's own sounds, and their rows (level_sound_play) */
#define L1_SOUND_ROWS 0x001DFB6Cu
#define GROUPS 272u
#define PATHS 254u
#define DEATHS 64u
#define DEATH_SIZE 0x20u
#define DEATH_DONE 0x10u /* in a row: the function called when the moby has faded */
/* A carried run reaches this far past an address the code forms (guest.cpp). */
#define RUN_WORDS 64u
/* The code of every level's program. */
#define PROGRAM_LOW 0x001D5680u
#define PROGRAM_HIGH 0x00700000u

/* Each story level's class table (rows {class, update, interface}, ended by -1) and its interfaces
 * (nine words each), read from its own copy of moby_class_set_update (Veldin's func_L01_0045E338). */
static const struct {
    int8_t level;
    gaddr classes, interfaces;
} k_levels[] = {
    {1, 0x002F6800u, 0x002F7334u},
    {2, 0x002F4280u, 0x002F4CC4u},
    {3, 0x002F5D00u, 0x002F6A80u},
    {4, 0x002F7080u, 0x002F7CB0u},
    {5, 0x002F9200u, 0x002F9E78u},
    {6, 0x002F4900u, 0x002F5464u},
    {7, 0x002F8680u, 0x002F91CCu},
    {8, 0x002F5F80u, 0x002F6A3Cu},
    {9, 0x002F7080u, 0x002F7C74u},
    {10, 0x002F4900u, 0x002F53C8u},
    {11, 0x002F9680u, 0x002FA0ACu},
    {12, 0x002F6800u, 0x002F72BCu},
    {13, 0x002F5000u, 0x002F5AA4u},
    {14, 0x002F8500u, 0x002F8FE0u},
    {16, 0x00302200u, 0x00302E3Cu},
    {17, 0x002FE100u, 0x002FEA84u},
    {18, 0x002F7080u, 0x002F7BB4u},
    {19, 0x002F9080u, 0x002F9C98u},
    {20, 0x00300480u, 0x00300FF0u},
    {21, 0x002FF280u, 0x002FFC1Cu},
    {22, 0x002F8280u, 0x002F8E44u},
    {23, 0x002F7800u, 0x002F82C8u},
    {24, 0x002F4680u, 0x002F519Cu},
    {26, 0x002F6680u, 0x002F7130u},
    {27, 0x002F8F80u, 0x002F9904u},
    {28, 0x002F3A00u, 0x002F4324u},
    {29, 0x002F6980u, 0x002F7454u},
    {30, 0x002F5180u, 0x002F5ABCu},
    {31, 0x002F6900u, 0x002F7260u},
    {32, 0x002F7180u, 0x002F7B1Cu},
    {33, 0x002F6680u, 0x002F6FECu},
    {34, 0x002F6E00u, 0x002F77C0u},
    {35, 0x002F6F00u, 0x002F786Cu},
    {36, 0x002F7080u, 0x002F7A34u},
};

/* The effect textures from this number up are each level's own; a level has 117 at most (measured,
 * and so are the 129 particle types). */
#define EFFECTS_SHARED 100
#define EFFECTS_OWN 28
#define PARTICLE_TYPES 129u
/* The numbers of the sprites imported: past those of any level's own table (87 at most). */
#define SPRITES_FIRST 128
#define SPRITES_MAX 128
#define PALETTE_SIZE 0x400u

#define INTERFACE_SIZE 36u
#define INTERFACE_LOOKUP 24u /* the only entry the engine calls (func_L01_0043B568) */

/* A level's classes and placed mobys, read once: `index` and `gameplay` as the disc has them, and
 * the block of each class's data (`offset` in the core data). */
typedef struct {
    int tried;
    uint8_t* index;
    size_t index_size;
    uint8_t* gameplay;
    size_t gameplay_size;
    uint32_t classes;    /* rows in the class table */
    uint8_t** data;      /* by row: the class's block, NULL for none */
    uint32_t* data_size; /* by row */
    uint8_t* pictures;   /* its sprites and its effect textures: the core data from `pictures_at` */
    uint32_t pictures_at, pictures_size;
} LevelClasses;

/* An imported class, as one level has it: its update and its settings are that level's. One asked
 * for from two levels is two of these, which share the class's slot and its data. `native`: the
 * loaded level has it with its own update, and only its settings are another's. */
typedef struct {
    int oclass, level;
    int native, modelless;
    uint32_t slot;
    gaddr data;          /* its copy of its data in the port's memory, 0 for none */
    int out;             /* another class has its slot: it is to be registered again */
    uint32_t asked;      /* when it was last asked for, by s_asked */
    gaddr update;        /* in its level's program, 0 for none */
    uint8_t interface;   /* its row in its level's program */
    int said;
    /* Its settings, from its placed moby: `row` that moby's words, NULL when none is placed. */
    const uint8_t* row;
    uint32_t settings_at, settings_size;
    int settings; /* its settings' number, -1 for none */
} Foreign;

/* A function of level `level`'s program left for later. */
typedef struct {
    int level;
    gaddr function;
} Later;

/* All of it is the game thread's. The levels' data is kept from the first ask on; the rest is of
 * the program loaded (`loads`). */
static LevelClasses s_levels[LEVELS];
static Foreign s_foreign[FOREIGN_MAX];
static int s_foreign_count;
static uint32_t s_asked;
static Later s_later[LATER_MAX];
static int s_later_count;
static uint32_t s_loads;
static gaddr s_blobs_end = BLOBS;
/* By place in the moby table: 1 + the level whose code made the moby, or whose class it is, 0 for
 * the loaded level's own (moby_init). A place past the end has the class's first level. */
static uint8_t s_moby_level[MOBYS_NOTED];
/* And the moby whose update made it, 0 for none: not every shot names who fired it. */
static gaddr s_moby_maker[MOBYS_NOTED];
static gaddr s_updating; /* the moby whose update runs, of those run here */
/* The moby whose settings are in each place, 0 for a free one. */
static gaddr s_settings_moby[SETTINGS_SLOTS];
/* And the class whose model a mod gave it for good, 0 when its own update chooses. */
static int s_settings_look[SETTINGS_SLOTS];
/* And the side a mod put it on (OPENRAC_SPAWN_FROM_HOSTILE, _FRIENDLY). */
enum { SIDE_OWN, SIDE_ENEMIES, SIDE_HEROS };
static uint8_t s_settings_side[SETTINGS_SLOTS];
static int s_sides_taken; /* whether any was, in the program loaded */
/* Whether the hero is nobody to it (OPENRAC_SPAWN_FROM_NO_HERO), and the update of one of the loaded
 * level's own classes, which NATIVE_UPDATE runs: 0 for one whose code runs in its own program. */
static uint8_t s_settings_no_hero[SETTINGS_SLOTS];
static uint32_t s_settings_update[SETTINGS_SLOTS];
/* Of one on the hero's: whether its own code knows how to be. Of one with no hero: whether it looks for
 * whom to fight (enemy_find_target). And how many times each ran without showing so. */
static uint8_t s_settings_turns[SETTINGS_SLOTS];
static uint8_t s_settings_finds[SETTINGS_SLOTS];
static uint8_t s_settings_runs[SETTINGS_SLOTS];

/* By place in the moby table, of one that fights everybody (openrac_api.moby_fight_all): its class (a
 * moby of another class that comes in its place does not), whom it is after now, whether it looks for
 * whom to fight and how many times it ran without showing so (as above), and the update of one of the
 * level's own, which FIGHT_ALL_UPDATE runs. */
static struct {
    gaddr prey, update;
    int16_t oclass;
    uint8_t given, finds, runs;
} s_fight_all[MOBYS_NOTED];

static int s_fight_all_given; /* whether any was, in the program loaded */

/* By place in the moby table: how many times its own damage the hits of a moby do, and its class (a
 * moby of another class that comes in its place has its own). */
static struct {
    float times;
    int16_t oclass;
    uint8_t given;
} s_damage[MOBYS_NOTED];
static int s_damage_given; /* whether any was, in the program loaded */
/* The hits in the queue that were changed so, as they are now: one is looked at more than once. */
static struct {
    gaddr by, victim;
    float damage;
} s_damage_done[HITS];
static float s_hero_owed; /* the part of a point that the hero's hits came to */
/* The effect textures copied of each level, 0 for one not drawn yet. */
static gaddr s_effects[LEVELS][EFFECTS_OWN];
/* The sprites copied, whose numbers start at SPRITES_FIRST, and the levels whose types were. */
static struct {
    gaddr palette; /* the pixels follow it */
    int log2_side;
} s_sprites[SPRITES_MAX];
static int s_sprite_count;
static uint64_t s_sprites_from;
/* The sound banks of the levels imported from: the handles, BANKS_OF_LEVEL words a level, 0 for one
 * not asked for yet and -1 for none. The game finds one as it finds its own (SOUND_BANK). */
static gaddr s_banks;
/* And each level's own sounds, 0 for a level not imported from. */
static struct {
    gaddr rows;
    uint32_t count;
} s_sounds[LEVELS];
static uint64_t s_entered_before; /* the levels whose program this one has entered */
/* The level whose code runs now, -1 for the loaded one's own, and the mobys made meanwhile. */
static int s_running = -1;
static gaddr s_made[256];
static int s_made_count;
/* The arcs of lightning made while it is in, whose style is given back after it. */
static gaddr s_arcs[16];
static int s_arc_count;
/* The particles made meanwhile that call a function, or name keys. */
static gaddr s_particles[256];
static int s_particle_count;
/* The keys of such particles, each copied from its level's program once and for all. */
static struct {
    int level;
    gaddr from, copy;
} s_keys[32];
static int s_keys_count;
/* How far across the arena is: as far as an imported class sees. */
static float s_sight;
/* The place each imported moby fights in, its centre and how far it goes, and the one built now. */
typedef struct {
    float centre[3], extent[3];
} FightPlace;

static FightPlace s_settings_fights[SETTINGS_SLOTS];
static FightPlace s_built;

/* Where the engine has a level's places: these words, and a table of the paths. */
typedef struct {
    uint32_t words[8]; /* by k_place_words */
    gaddr paths[PATHS];
} Places;

/* Whether the places of an imported moby are its own level's, and how far that level is moved. */
static uint8_t s_settings_home[SETTINGS_SLOTS];
static uint8_t s_settings_follows[SETTINGS_SLOTS]; /* a friend that goes to the hero now */
static uint8_t s_settings_alone[SETTINGS_SLOTS];   /* OPENRAC_SPAWN_FROM_ALONE */
/* A friend with nobody to fight that would go for the hero (rests): whether it stands at ease, the
 * state it was in the tick before, and the sequence it had when that began. */
static uint8_t s_settings_eases[SETTINGS_SLOTS];
static uint8_t s_settings_state[SETTINGS_SLOTS];
static uint8_t s_settings_sequence[SETTINGS_SLOTS];
static uint8_t s_settings_sent[SETTINGS_SLOTS]; /* an arena's enemy that was sent out of its pool */
static uint8_t
    s_settings_no_record[SETTINGS_SLOTS]; /* no enemy for want of a record (check_record) */
static float s_settings_moved[SETTINGS_SLOTS][3];
/* The level whose own places are at HOME: 1 + its number, 0 for none, and how far it is moved. */
static struct {
    int level;
    float moved[3];
    Places places;
} s_home;
/* Whether the program that runs has those now, and the levels whose program was left with their paths
 * (all but the first RUN_WORDS stay in it). */
static int s_at_home;
/* The arena is in place of the loaded level's places, for one of its own classes. */
static int s_native_arena;
static uint64_t s_left_at_home;
/* An interface row of the loaded level with no lookup (plain_interface). */
static uint8_t s_plain_interface;

/* The most classes of a level's program (the largest table has some 260). */
#define CLASSES_MAX 512

/* The interface rows of a level's program, by class, and one with no lookup. */
typedef struct {
    int tried, count;
    int16_t oclass[CLASSES_MAX];
    uint8_t interface[CLASSES_MAX];
    uint8_t plain;
} InterfaceRows;

static InterfaceRows s_interface_rows[LEVELS];
/* The loaded level's interface rows by slot, both tables, while a foreign program runs. */
static uint8_t s_loaded_interfaces[CLASS_SLOTS + MODELLESS_SLOTS];

/* As many calls as one swap runs. */
#define CALLS_MAX 64

/* The mobys whose update ran with an earlier one's this frame, until the game comes to them: the
 * update each has, and whether the game animates it. */
static struct {
    gaddr moby, update;
    int animated;
} s_done[CALLS_MAX];
static int s_done_count;

/* Returns level `level`'s row of k_levels, or -1. */
static int level_row(int level) {
    for (size_t i = 0; i < sizeof k_levels / sizeof k_levels[0]; ++i) {
        /* The level's row. */
        if (k_levels[i].level == level) {
            return (int)i;
        }
    }

    return -1;
}

/* Returns the word at `at` of `bytes`, 0 past its end. */
static uint32_t word_of(const uint8_t* bytes, size_t size, size_t at) {
    uint32_t value = 0;

    /* A word past the end reads as 0. */
    if (size >= 4 && at <= size - 4) {
        memcpy(&value, bytes + at, 4);
    }

    return value;
}

/* Returns the signed half word at `at` of `bytes`, 0 past its end. */
static int half_of(const uint8_t* bytes, size_t size, size_t at) {
    int16_t value = 0;

    if (size >= 2 && at <= size - 2) {
        memcpy(&value, bytes + at, 2);
    }

    return value;
}

/* Says `text` about class `f` once. */
static void say(Foreign* f, const char* text) {
    char message[200];

    /* Each class says its first run or failure once. */
    if (f->said) {
        return;
    }

    f->said = 1;
    snprintf(message, sizeof message, "moby class %d of level %d %s", f->oclass, f->level, text);
    openrac_game_warn(message);
}

/* ---- A level's classes, from the disc ---- */

/* A copy of a part of a level. */
typedef struct {
    uint8_t* bytes;
    size_t size;
} Part;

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

/* Returns the end of the core data's block at `start`: the nearest block after it, of those the
 * index names (extractor/level.py, core_boundaries). */
static uint32_t block_end(const uint8_t* index, size_t size, uint32_t start, uint32_t end) {
    /* The blocks named by a word of the index, and by the first word of each row of a table
     * {the table's count, a row's size}. The gadgets' table (0x80) names no blocks of this one. */
    static const uint8_t k_words[] = {0x08, 0x0C, 0x10, 0x14, 0x60, 0xB4};
    static const uint8_t k_tables[][2] = {{0x18, 32}, {0x20, 32}, {0x28, 48}};

    for (size_t i = 0; i < sizeof k_words; ++i) {
        const uint32_t at = word_of(index, size, k_words[i]);

        end = at > start && at < end ? at : end;
    }

    /* The class tables. */
    for (size_t t = 0; t < sizeof k_tables / sizeof k_tables[0]; ++t) {
        const uint32_t count = word_of(index, size, k_tables[t][0]);
        const uint32_t rows = word_of(index, size, k_tables[t][0] + 4u);

        /* Each row's block. */
        for (uint32_t k = 0; k < count && k < 0x1000u; ++k) {
            const uint32_t at = word_of(index, size, rows + (size_t)k * k_tables[t][1]);

            end = at > start && at < end ? at : end;
        }
    }

    const uint32_t sequences = word_of(index, size, 0x78);

    /* The hero's sequences. */
    for (uint32_t k = 0; sequences != 0 && k < 256u; ++k) {
        const uint32_t at = word_of(index, size, sequences + k * 4u);

        end = at > start && at < end ? at : end;
    }

    return end;
}

/* Keeps the sprites and the effect textures of `level` out of its core data. */
static void keep_pictures(LevelClasses* level, const uint8_t* bytes, size_t size) {
    const uint32_t start = word_of(level->index, level->index_size, INDEX_SPRITE_BANK);
    const uint32_t bank = word_of(level->index, level->index_size, INDEX_EFFECT_BANK);
    const uint32_t count = word_of(level->index, level->index_size, INDEX_EFFECTS);
    const uint32_t rows = word_of(level->index, level->index_size, INDEX_EFFECTS + 4u);
    const uint32_t last = rows + (count - 1u) * 16u;
    const uint32_t end = bank + word_of(level->index, level->index_size, last + 4u)
                         + (word_of(level->index, level->index_size, last + 8u) & 0xFFFFu)
                               * (word_of(level->index, level->index_size, last + 12u) & 0xFFFFu);

    /* The sprites' bank, then the effects', whose last row's pixels end it (every level's is so). */
    if (count == 0 || start == 0 || start >= bank || end <= bank || end > size) {
        return;
    }

    level->pictures = malloc(end - start);

    /* No memory: the effects are drawn as the loaded level has them. */
    if (level->pictures != NULL) {
        memcpy(level->pictures, bytes + start, end - start);
        level->pictures_at = start;
        level->pictures_size = end - start;
    }
}

/* openrac_game_level_part's `take` for the core data: keeps each class's block. */
static void keep_classes(void* user, const uint8_t* bytes, size_t size) {
    LevelClasses* level = user;

    keep_pictures(level, bytes, size);

    const uint32_t rows = word_of(level->index, level->index_size, INDEX_MOBYS + 4u);

    level->data = calloc(level->classes, sizeof *level->data);
    level->data_size = calloc(level->classes, sizeof *level->data_size);

    /* No memory for the lists. */
    if (level->data == NULL || level->data_size == NULL) {
        return;
    }

    /* Each class of the level's core. */
    for (uint32_t k = 0; k < level->classes; ++k) {
        const uint32_t at =
            word_of(level->index, level->index_size, rows + (size_t)k * INDEX_MOBY_ROW);

        /* A class with no data, or a block outside the core data. */
        if (at == 0 || at >= size) {
            continue;
        }

        const uint32_t end = block_end(level->index, level->index_size, at, (uint32_t)size);

        level->data[k] = malloc(end - at);

        /* No memory: the class reads as one with no data. */
        if (level->data[k] != NULL) {
            memcpy(level->data[k], bytes + at, end - at);
            level->data_size[k] = end - at;
        }
    }
}

/* Returns level `level`'s classes, read from the disc the first time they are asked for; NULL when
 * the disc cannot give them. */
static const LevelClasses* level_classes(int level) {
    /* Not a level. */
    if (level < 0 || level >= LEVELS) {
        return NULL;
    }

    LevelClasses* l = &s_levels[level];

    /* Tried once: a level that cannot be read is not tried again. */
    if (!l->tried) {
        l->tried = 1;
        Part index = {0}, gameplay = {0};

        /* The index and the gameplay file, then the core data by the index. */
        if (openrac_game_level_part(level, OPENRAC_LEVEL_PART_CORE_INDEX, keep_part, &index)
            && openrac_game_level_part(level, OPENRAC_LEVEL_PART_GAMEPLAY, keep_part, &gameplay)
            && index.bytes != NULL && gameplay.bytes != NULL) {
            l->index = index.bytes;
            l->index_size = index.size;
            l->gameplay = gameplay.bytes;
            l->gameplay_size = gameplay.size;
            l->classes = word_of(index.bytes, index.size, INDEX_MOBYS);
            l->classes = l->classes < 0x1000u ? l->classes : 0;
            openrac_game_level_part(level, OPENRAC_LEVEL_PART_CORE_DATA, keep_classes, l);
        } else {
            free(index.bytes);
            free(gameplay.bytes);
        }
    }

    return l->data != NULL && l->data_size != NULL ? l : NULL;
}

/* Returns the row of class `oclass` in level `l`'s class table, or -1. */
static int class_row(const LevelClasses* l, int oclass) {
    const uint32_t rows = word_of(l->index, l->index_size, INDEX_MOBYS + 4u);

    for (uint32_t k = 0; k < l->classes; ++k) {
        /* The row's second word is the class. */
        if ((int)word_of(l->index, l->index_size, rows + (size_t)k * INDEX_MOBY_ROW + 4u)
            == oclass) {
            return (int)k;
        }
    }

    return -1;
}

/* Returns how many of the (settings, offset) pairs of the gameplay file's part `part` are of the
 * settings numbered `settings`; with `out`, also writes at most `max` of their offsets. */
static uint32_t
settings_pairs(const LevelClasses* l, uint32_t part, int settings, uint32_t* out, uint32_t max) {
    const uint32_t first = word_of(l->gameplay, l->gameplay_size, part);
    uint32_t n = 0;

    /* The pairs end at a negative one; a file with no such part has none. */
    for (size_t at = first; first != 0 && at + 8 <= l->gameplay_size; at += 8) {
        const int number = (int)word_of(l->gameplay, l->gameplay_size, at);

        /* The end. */
        if (number < 0) {
            break;
        }

        /* A pair of another moby's settings. */
        if (number != settings) {
            continue;
        }

        /* Counted, and written while there is room. */
        if (out != NULL && n < max) {
            out[n] = word_of(l->gameplay, l->gameplay_size, at + 4);
        }

        ++n;
    }

    return n;
}

/* Finds class `f`'s settings: the placed moby of the class that names the fewest other mobys. */
static void find_settings(Foreign* f, const LevelClasses* l) {
    const uint8_t* g = l->gameplay;
    const size_t size = l->gameplay_size;
    size_t at = word_of(g, size, FILE_MOBYS);
    const uint32_t count = at != 0 ? word_of(g, size, at) : 0;
    uint32_t fewest = UINT32_MAX;

    f->row = NULL;
    f->settings = -1;
    at += 16;

    /* Each placed moby. */
    for (uint32_t k = 0; k < count && at + PLACED_WORDS * 4u <= size && fewest > 0; ++k) {
        const uint32_t bytes = word_of(g, size, at) & ~3u;

        /* A record of no size ends the walk. */
        if (bytes < PLACED_WORDS * 4u) {
            break;
        }

        /* One of the class. */
        if ((int)word_of(g, size, at + PLACED_OCLASS * 4u) == f->oclass) {
            const int settings = (int)word_of(g, size, at + PLACED_SETTINGS * 4u);
            const uint32_t links =
                settings >= 0 ? settings_pairs(l, FILE_LINKS, settings, NULL, 0) : 0;

            /* The first, or one that names fewer. */
            if (links < fewest) {
                fewest = links;
                f->row = g + at;
                f->settings = settings;
            }
        }

        at += bytes;
    }

    /* A class with no settings, or none placed. */
    if (f->settings < 0) {
        return;
    }

    const size_t table = word_of(g, size, FILE_SETTINGS_TABLE) + (size_t)f->settings * 8u;

    f->settings_at = word_of(g, size, table);
    f->settings_size = word_of(g, size, table + 4);

    /* A block outside the file, or bigger than its place in the port's memory. */
    if (f->settings_size > SETTINGS_SIZE
        || (size_t)word_of(g, size, FILE_SETTINGS) + f->settings_at + f->settings_size > size) {
        f->settings = -1;
    }
}

/* ---- The arena: the level's places, as a foreign class sees them ---- */

/* A box, sphere or cylinder (0x80 bytes): its matrix with its centre in the last row, the matrix's
 * inverse and its angles. */
typedef struct {
    float matrix[4][4];
    float inverse[3][4];
    float angles[4];
} Volume;

/* A path: its points, each with a fourth number of -1 as the disc's have. */
typedef struct {
    int32_t count, pad[3];
    float points[8][4];
} Ring;

/* A zone: a sphere round it, then the lists of the paths, boxes, spheres and cylinders it is made
 * of. */
typedef struct {
    float bounds[4];
    int16_t paths, boxes, spheres, cylinders;
    int32_t pad;
    uint32_t path_list, box_list, sphere_list, cylinder_list;
    int32_t end;
} Zone;

#define VOLUMES 512u /* the most a level has is 311 (measured) */
#define RINGS 16u
#define ZONES 128u
#define ZONE_BOXES 4u
/* Room before the volumes: a class with no volume reads the one before the first. */
#define VOLUMES_LEAD 8u

/* The arena in the port's memory. */
typedef struct {
    Volume lead[VOLUMES_LEAD];
    Volume volumes[VOLUMES];
    Ring rings[RINGS];
    int32_t zone_count, zone_pad[7];
    Zone zones[ZONES];
    int32_t numbers[ZONES * ZONE_BOXES]; /* the zones' lists: the volumes and paths by number */
} Arena;

#define ARENA_AT(member) (ARENA + (gaddr)offsetof(Arena, member))

/* The unit circle's points the rings and the volumes' centres go round, in eighths. */
static const float k_circle[8][2] = {
    {1.0f, 0.0f},
    {0.7071068f, 0.7071068f},
    {0.0f, 1.0f},
    {-0.7071068f, 0.7071068f},
    {-1.0f, 0.0f},
    {-0.7071068f, -0.7071068f},
    {0.0f, -1.0f},
    {0.7071068f, -0.7071068f},
};

/* Writes one volume at `v`: `turn` picks where its centre lies. Every volume holds the whole
 * arena, so what waits for the hero to enter one is awake; their centres go round it, so what walks
 * to one of several spreads out. */
static void make_volume(Volume* v, const float centre[3], const float extent[3], uint32_t turn) {
    static const float k_out[4] = {0.0f, 0.35f, 0.6f, 0.8f};
    const float out = k_out[turn / 8u % 4u];

    memset(v, 0, sizeof *v);

    /* The three axes: twice the arena's size, past its far side from any centre. */
    for (unsigned i = 0; i < 3; ++i) {
        const float half = extent[i] * 2.0f;
        const float off = i < 2 ? k_circle[turn % 8u][i] * out * extent[i] : 0.0f;

        v->matrix[i][i] = half;
        v->inverse[i][i] = 1.0f / half;
        v->matrix[3][i] = centre[i] + off;
    }

    v->matrix[3][3] = 0.01f; /* as the disc's have */
}

/* Builds the arena round `centre`, `extent` to each side. */
static void build_arena(const float centre[3], const float extent[3]) {
    Arena* a = (Arena*)G(ARENA);
    float radius = 0;

    memset(a, 0, sizeof *a);

    /* The lead's volumes and the numbered ones. */
    for (uint32_t i = 0; i < VOLUMES_LEAD + VOLUMES; ++i) {
        make_volume(&a->lead[i], centre, extent, i);
    }

    /* The rings, each a little wider and turned from the last. */
    for (uint32_t r = 0; r < RINGS; ++r) {
        const float out = 0.3f + 0.5f * (float)(r % 4u) / 3.0f;

        a->rings[r].count = 8;

        /* Each point of the ring. */
        for (uint32_t p = 0; p < 8; ++p) {
            const float* on = k_circle[(p + r) % 8u];

            a->rings[r].points[p][0] = centre[0] + on[0] * out * extent[0];
            a->rings[r].points[p][1] = centre[1] + on[1] * out * extent[1];
            a->rings[r].points[p][2] = centre[2];
            a->rings[r].points[p][3] = -1.0f;
        }
    }

    memcpy(s_built.centre, centre, sizeof s_built.centre);
    memcpy(s_built.extent, extent, sizeof s_built.extent);

    /* A sphere that holds the box: the sum of its sides is over its diagonal. */
    for (unsigned i = 0; i < 3; ++i) {
        radius += extent[i] * 2.0f;
    }

    s_sight = radius;
    a->zone_count = (int32_t)ZONES;

    /* The zones, each of its own boxes and one path. */
    for (uint32_t z = 0; z < ZONES; ++z) {
        Zone* zone = &a->zones[z];

        memcpy(zone->bounds, centre, 3 * sizeof(float));
        zone->bounds[3] = radius;
        zone->boxes = (int16_t)ZONE_BOXES;
        zone->paths = 1;
        zone->path_list = ARENA_AT(numbers) + z * ZONE_BOXES * 4u;
        zone->box_list = zone->path_list;
        zone->sphere_list = zone->path_list;
        zone->cylinder_list = zone->path_list;
    }

    /* The lists: the numbers in order (a path's is taken modulo the rings, set_places). */
    for (uint32_t i = 0; i < ZONES * ZONE_BOXES; ++i) {
        a->numbers[i] = (int32_t)(i % PATHS);
    }
}

/* The middle of the ground a boss fights on, which its level's program holds itself: three numbers. */
static const struct {
    int8_t level;
    gaddr at;
} k_middles[] = {
    {5, 0x001DE7B0u},  /* orbit_boss_arena_center: the dropship over Daxx flies round it */
    {21, 0x001DCF40u}, /* obani_arena_center: Courtney Gears looks for the hero from it */
};

/* In level `level`'s program just entered: its boss's ground is the arena. */
static void set_middle(int level) {
    const Arena* a = (const Arena*)G(ARENA);

    for (size_t i = 0; i < sizeof k_middles / sizeof k_middles[0]; ++i) {
        /* A number of this level's: the zones are round the arena's middle. */
        for (uint32_t axis = 0; k_middles[i].level == level && axis < 3; ++axis) {
            uint32_t value;

            memcpy(&value, &a->zones[0].bounds[axis], sizeof value);
            openrac_guest_foreign_set(k_middles[i].at + axis * 4u, value);
        }
    }
}

/* In level `level`'s program just entered: its own sounds in place of the loaded level's. */
static void set_sounds(int level) {
    if (s_sounds[level].rows != 0) {
        openrac_guest_foreign_set(OPENRAC_LDATA(1, L1_SOUND_ROWS), s_sounds[level].rows);
        openrac_guest_foreign_set(OPENRAC_LDATA(1, L1_SOUND_COUNT), s_sounds[level].count);
    }
}

/* ---- A level's own places ---- */

/* The engine's words for a level's places: where each kind is and how many there are. The word of the
 * zones is where their block starts, with how many there are first in it. */
static const gaddr k_place_words[8] = {
    L1_CUBOIDS,   L1_CUBOID_COUNT,   L1_SPHERES,    L1_SPHERE_COUNT,
    L1_CYLINDERS, L1_CYLINDER_COUNT, L1_PATH_COUNT, L1_ZONES,
};

/* Copies `size` bytes at `from` of level `l`'s gameplay file to `*at`, and moves that past them.
 * Returns where they are, 0 when the file or HOME ends first. */
static gaddr home_part(const LevelClasses* l, gaddr* at, size_t from, size_t size) {
    const gaddr start = *at;

    if (from > l->gameplay_size || size > l->gameplay_size - from || size > HOME_END - start) {
        return 0;
    }

    memcpy(G(start), l->gameplay + from, size);
    *at = start + (((gaddr)size + 15u) & ~15u);
    return start;
}

/* Moves the three numbers at `at`. */
static void move_place(gaddr at, const float moved[3]) {
    for (uint32_t axis = 0; axis < 3; ++axis) {
        GREF(float, at + axis * 4u) += moved[axis];
    }
}

/* Builds level `level`'s own volumes, paths and zones at HOME, each `moved` from where the disc has it,
 * unless they are there. Returns 0 when the disc cannot give them, or they do not fit. */
static int build_home(int level, const float moved[3]) {
    static const uint32_t k_volumes[3] = {FILE_CUBOIDS, FILE_SPHERES, FILE_CYLINDERS};
    const LevelClasses* l = level_classes(level);

    if (s_home.level == level + 1 && memcmp(s_home.moved, moved, sizeof s_home.moved) == 0) {
        return 1;
    }

    if (l == NULL) {
        return 0;
    }

    const uint8_t* g = l->gameplay;
    const size_t size = l->gameplay_size;
    /* A class with no volume reads the one before the first: an empty one. */
    gaddr at = HOME + VOLUMES_LEAD * (gaddr)sizeof(Volume);
    Places* places = &s_home.places;

    s_home.level = 0;
    memset(G(HOME), 0, VOLUMES_LEAD * sizeof(Volume));

    /* The volumes: {how many, -, -, -}, then each as the engine has it. */
    for (uint32_t kind = 0; kind < 3; ++kind) {
        const size_t part = word_of(g, size, k_volumes[kind]);
        const uint32_t count = part != 0 ? word_of(g, size, part) : 0;
        const gaddr first =
            count <= VOLUMES ? home_part(l, &at, part + 16u, count * sizeof(Volume)) : 0;

        if (first == 0) {
            return 0;
        }

        for (uint32_t k = 0; k < count; ++k) {
            move_place(first + k * (gaddr)sizeof(Volume) + offsetof(Volume, matrix[3]), moved);
        }

        places->words[kind * 2u] = first;
        places->words[kind * 2u + 1u] = count;
    }

    /* The paths: {how many, where their points start, the size of those, -}, and where each is there:
     * {how many points, -, -, -}, then the points. */
    const size_t part = word_of(g, size, FILE_PATHS);
    const uint32_t count = part != 0 ? word_of(g, size, part) : 0;
    const uint32_t points = part != 0 ? word_of(g, size, part + 8u) : 0;
    const gaddr paths = home_part(l, &at, part + word_of(g, size, part + 4u), points);

    if (paths == 0 || count > PATHS) {
        return 0;
    }

    /* A number past the last is a ring of the arena's. */
    for (uint32_t k = 0; k < PATHS; ++k) {
        places->paths[k] = ARENA_AT(rings) + k % RINGS * (uint32_t)sizeof(Ring);
    }

    for (uint32_t k = 0; k < count; ++k) {
        const uint32_t start = word_of(g, size, part + 16u + k * 4u);
        const uint32_t held = start < points ? GREF(uint32_t, paths + start) : 0;

        if (start >= points || held > (points - start) / 16u) {
            return 0;
        }

        for (uint32_t p = 1; p <= held; ++p) {
            move_place(paths + start + p * 16u, moved);
        }

        places->paths[k] = paths + start;
    }

    places->words[6] = count;

    /* The zones: the block's size, then {how many, where each of the four lists starts}, and from 0x20
     * the zones, whose lists are numbered from there. */
    const size_t block = word_of(g, size, FILE_ZONES);
    const uint32_t held = block != 0 ? word_of(g, size, block) : 0;
    const gaddr zones = home_part(l, &at, block + 4u, held);
    const uint32_t zone_count = zones != 0 && held >= 0x20u ? GREF(uint32_t, zones) : 0;

    if (zones == 0 || zone_count > held / sizeof(Zone)) {
        return 0;
    }

    for (uint32_t k = 0; k < zone_count; ++k) {
        const gaddr zone = zones + 0x20u + k * (gaddr)sizeof(Zone);

        move_place(zone, moved);

        for (uint32_t list = 0; list < 4; ++list) {
            GREF(uint32_t, zone + offsetof(Zone, path_list) + list * 4u) +=
                zones + GREF(uint32_t, zones + 4u + list * 4u);
        }
    }

    places->words[7] = zones;
    memcpy(s_home.moved, moved, sizeof s_home.moved);
    s_home.level = level + 1;
    return 1;
}

/* In the foreign program entered: `places` as its places. `all` writes the whole table of the paths,
 * which stays in the program from call to call but for its first words. */
static void set_words(const Places* places, int all) {
    const gaddr paths = OPENRAC_LDATA(1, L1_PATHS);

    for (size_t i = 0; i < sizeof k_place_words / sizeof k_place_words[0]; ++i) {
        openrac_guest_foreign_set(OPENRAC_LDATA(1, k_place_words[i]), places->words[i]);
    }

    /* The first words are carried in at each call. */
    for (uint32_t i = 0; i < RUN_WORDS; ++i) {
        openrac_guest_foreign_set(paths + i * 4u, places->paths[i]);
    }

    for (uint32_t i = RUN_WORDS; all && i < PATHS; ++i) {
        GREF(uint32_t, paths + i * 4u) = places->paths[i];
    }
}

/* The arena as the engine has a level's places. */
static Places arena_places(void) {
    Places places = {
        {ARENA_AT(volumes), VOLUMES, ARENA_AT(volumes), VOLUMES, ARENA_AT(volumes), VOLUMES, PATHS,
         ARENA_AT(zone_count)},
        {0},
    };

    for (uint32_t i = 0; i < PATHS; ++i) {
        places.paths[i] = ARENA_AT(rings) + i % RINGS * (uint32_t)sizeof(Ring);
    }

    return places;
}

/* In the program of level `level`, just entered or with its own level's places in: the arena as its
 * places. `first`: it was never entered before. */
static void set_arena(int level, int first) {
    const Places places = arena_places();

    set_words(&places, first || ((s_left_at_home >> level) & 1u) != 0);
    s_left_at_home &= ~((uint64_t)1 << level);
    s_at_home = 0;
}

/* In the foreign program just entered: the arena in place of the loaded level's places, and none of
 * its groups (a foreign class's group numbers are its own level's). `first`: the program was never
 * entered before, and all of the tables are written; after that only what each call carries in. */
static void set_places(int level, int first) {
    const gaddr groups = OPENRAC_LDATA(1, L1_GROUPS);

    set_arena(level, first);

    /* The whole table stays in the foreign program from call to call, but for its first words. */
    for (uint32_t i = RUN_WORDS; first && i < GROUPS; ++i) {
        GREF(uint32_t, groups + i * 4u) = 0;
    }

    /* The first words are carried in at each call. */
    for (uint32_t i = 0; i < RUN_WORDS; ++i) {
        openrac_guest_foreign_set(groups + i * 4u, 0);
    }
}

/* ---- Functions left for later ---- */

static void run_later(int k, gaddr argument);

/* The stand-in of s_later[k], `k` two octal digits. */
#define LATER(k)                                                                                   \
    static void later_##k(gaddr argument) {                                                        \
        run_later(0##k, argument);                                                                 \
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
LATER_ROW(4)
LATER_ROW(5)
LATER_ROW(6)
LATER_ROW(7)

/* Registers the stand-ins with the guest (at the end of the file). */
static void register_stand_ins(void);

/* Returns the stand-in of `function` of level `level`'s program, 0 when there are no more. */
static gaddr stand_in(int level, gaddr function) {
    /* One stand-in a function. */
    for (int k = 0; k < s_later_count; ++k) {
        /* The same function, left before. */
        if (s_later[k].level == level && s_later[k].function == function) {
            return LATER_BASE + (gaddr)k * 16u;
        }
    }

    /* No room: said once, and the function is dropped. */
    if (s_later_count == LATER_MAX) {
        static int said;

        /* The first one dropped. */
        if (!said) {
            said = 1;
            openrac_game_warn("imported moby classes left more functions for later than there is room for");
        }

        return 0;
    }

    s_later[s_later_count] = (Later){level, function};
    return LATER_BASE + (gaddr)s_later_count++ * 16u;
}

/* Returns what the loaded program can call for the foreign level's function `function`: its own
 * copy's address (carried over as it leaves), or a stand-in's. */
static gaddr callable(gaddr function) {
    /* Not code of a program, or the loaded level has it too. */
    if (function < PROGRAM_LOW || function >= PROGRAM_HIGH
        || openrac_guest_foreign_code(function) != 0) {
        return function;
    }

    return stand_in(s_running, function);
}

/* The lists of functions the engine calls as it draws the frame (func_L01_004048D0 and the rest):
 * each {its count, its functions, their arguments, how many it holds}. */
static const struct {
    gaddr count, functions, arguments;
    uint32_t room;
} k_draw_lists[] = {
    {0x001DF988u, 0x001E8480u, 0x001E8580u, 64},
    {0x001DF98Cu, 0x001E8680u, 0x001E8780u, 64},
    {0x001DF990u, 0x001E8880u, 0x001E8980u, 64},
    {0x001DF994u, 0x001E8A80u, 0x001E8B80u, 64},
    {0x001DF9B8u, 0x001DF998u, 0x001DF9A8u, 4},
};
#define DRAW_LISTS (sizeof k_draw_lists / sizeof k_draw_lists[0])

/* Reads the counts of the draw lists of the program running into `counts`. */
static void read_draw_counts(uint32_t counts[DRAW_LISTS]) {
    for (size_t i = 0; i < DRAW_LISTS; ++i) {
        counts[i] = GREF(uint32_t, OPENRAC_LDATA(1, k_draw_lists[i].count));
    }
}

/* Before the foreign program leaves: each function of a program that it added to a draw list since
 * `before` gives way to its stand-in, the engine's own too: what it draws may name the foreign
 * program's tables (an arc's shape), which only that program has. */
static void leave_draws(const uint32_t before[DRAW_LISTS]) {
    for (size_t i = 0; i < DRAW_LISTS; ++i) {
        const uint32_t now = GREF(uint32_t, OPENRAC_LDATA(1, k_draw_lists[i].count));
        const gaddr functions = OPENRAC_LDATA(1, k_draw_lists[i].functions);

        /* Each function added. */
        for (uint32_t k = before[i]; k < now && k < k_draw_lists[i].room; ++k) {
            const gaddr function = GREF(uint32_t, functions + k * 4u);

            /* Code of the program: with no stand-in left, the loaded level's copy will do. */
            if (function >= PROGRAM_LOW && function < PROGRAM_HIGH) {
                const gaddr later = stand_in(s_running, function);

                GREF(uint32_t, functions + k * 4u) = later != 0 ? later : callable(function);
            }
        }
    }
}

/* Before the foreign program leaves: each dying moby it added to the list since there were `before`
 * goes to a function the loaded program can call when it has faded (death_list_add's on_done). */
static void leave_deaths(uint32_t before) {
    const uint32_t now = GREF(uint32_t, OPENRAC_LDATA(1, L1_DEATH_COUNT));

    for (uint32_t k = before; k < now && k < DEATHS; ++k) {
        const gaddr done = OPENRAC_LDATA(1, L1_DEATHS) + k * DEATH_SIZE + DEATH_DONE;

        const gaddr function = GREF(uint32_t, done);
        const gaddr copy = openrac_guest_foreign_code(function);

        /* The list is carried as it is: the loaded level's own address is written here. */
        GREF(uint32_t, done) = copy != 0 ? copy : callable(function);
    }
}

/* Before the foreign program leaves: a moby whose update the foreign code set by hand calls the
 * loaded level's copy of it, or its stand-in. Moby memory is not carried over, so the copy's
 * address is written here. */
static void leave_update(gaddr moby) {
    const gaddr update = GREF(uint32_t, moby + MOBY_UPDATE);

    /* The class's own (the loaded level's, or FOREIGN_UPDATE), as moby_init gave it. */
    if (update < PROGRAM_LOW || update >= PROGRAM_HIGH) {
        return;
    }

    const int oclass = GREF(int16_t, moby + MOBY_OCLASS);
    const uint32_t slot =
        GREF(uint8_t, OPENRAC_LDATA(1, L1_SLOT_BY_CLASS) + ((gaddr)oclass & (CLASS_NUMBERS - 1u)));

    /* As moby_init gave it. */
    if (slot < CLASS_SLOTS
        && (update == GREF(uint32_t, OPENRAC_LDATA(1, L1_CLASS_UPDATES) + slot * 4u)
            || (slot < MODELLESS_SLOTS
                && update == GREF(uint32_t, OPENRAC_LDATA(1, L1_MODELLESS_UPDATES) + slot * 4u)))) {
        return;
    }

    const gaddr copy = openrac_guest_foreign_code(update);

    GREF(uint32_t, moby + MOBY_UPDATE) = copy != 0 ? copy : stand_in(s_running, update);
}

/* Returns a copy of the particle keys at `from` of the program running, in the port's memory; 0 when
 * they are none that can be copied. */
static gaddr copied_keys(gaddr from) {
    static const uint32_t k_sizes[3] = {4, 2, 2}; /* a colour, a size, a time */
    const int count = GREF(int16_t, from + KEYS_LAST) + 2;

    for (int k = 0; k < s_keys_count; ++k) {
        /* Copied before. */
        if (s_keys[k].level == s_running && s_keys[k].from == from) {
            return s_keys[k].copy;
        }
    }

    if (count < 2 || count > 64 || s_keys_count == (int)(sizeof s_keys / sizeof s_keys[0])) {
        return 0;
    }

    const gaddr copy = openrac_guest_static(KEYS_SIZE + 8u * (uint32_t)count);
    gaddr at = copy + KEYS_SIZE;

    memcpy(G(copy), G(from), KEYS_SIZE);

    /* The three lists. */
    for (unsigned i = 0; i < 3; ++i) {
        memcpy(G(at), G(GREF(gaddr, from + i * 4u)), k_sizes[i] * (uint32_t)count);
        GREF(gaddr, copy + i * 4u) = at;
        at += k_sizes[i] * (uint32_t)count;
    }

    s_keys[s_keys_count].level = s_running;
    s_keys[s_keys_count].from = from;
    s_keys[s_keys_count++].copy = copy;
    return copy;
}

/* Before the foreign program leaves: a particle it made that calls a function of its own calls the
 * loaded level's copy, or its stand-in, and one that names keys of its own names their copy.
 * Particles are no part of what is carried over. */
static void leave_particles(void) {
    for (int k = 0; k < s_particle_count; ++k) {
        /* Keys. */
        if (GREF(uint8_t, s_particles[k]) == PARTICLE_KEYFRAMES) {
            const gaddr keys = GREF(gaddr, s_particles[k] + PARTICLE_KEYS);
            const gaddr copy = keys >= PROGRAM_LOW && keys < PROGRAM_HIGH ? copied_keys(keys) : keys;

            GREF(gaddr, s_particles[k] + PARTICLE_KEYS) = copy;

            /* No keys to name: it is gone. */
            if (copy == 0) {
                func_L01_00461A28(s_particles[k]);
            }

            continue;
        }

        /* Its table and what that calls are its own program's: it is gone. */
        if (GREF(uint8_t, s_particles[k]) == PARTICLE_CUSTOM
            || GREF(uint8_t, s_particles[k]) == PARTICLE_CUSTOM_LONG) {
            const int is_long = GREF(uint8_t, s_particles[k]) == PARTICLE_CUSTOM_LONG;
            const gaddr routine =
                GREF(gaddr, s_particles[k] + (is_long ? PARTICLE_ROUTINE_LONG : PARTICLE_ROUTINE));

            if (routine >= PROGRAM_LOW && routine < PROGRAM_HIGH) {
                func_L01_00461A28(s_particles[k]);
            }

            continue;
        }

        const gaddr at = s_particles[k] + PARTICLE_FUNCTION;
        const gaddr function = GREF(uint32_t, at);
        const gaddr copy = openrac_guest_foreign_code(function);

        GREF(uint32_t, at) = copy != 0 ? copy : callable(function);
    }
}

/* The lights are the engine's, and each program has them in a place of its own: what they reach is
 * named there again after a swap. */
static void relink_lights(void) {
    for (uint32_t k = 0; k < LIGHTS; ++k) {
        const gaddr numbers =
            OPENRAC_LDATA(1, L1_LIGHT_REACHES) + k * LIGHT_REACH_SIZE + LIGHT_REACH_NUMBERS;

        if (GREF(uint32_t, numbers) != 0) {
            GREF(uint32_t, numbers) = OPENRAC_LDATA(1, L1_LIGHT_NUMBERS) + k * LIGHT_NUMBERS_SIZE;
        }
    }
}

/* In the program running: each moby that blends from a kept pose names it at this program's address
 * (the poses are carried over, and each program has them at its own). */
static void relink_poses(void) {
    for (uint32_t i = 0; i < POSES; ++i) {
        const gaddr moby = GREF(uint32_t, OPENRAC_LDATA(1, L1_POSE_OWNERS) + i * 4u);

        /* The pose's moby, still blending from it. */
        if (moby != 0 && GREF(uint8_t, moby + MOBY_FROM_SEQUENCE) == FROM_POSE
            && GREF(uint8_t, moby + MOBY_FROM_KEYFRAME) == i) {
            GREF(uint32_t, moby + MOBY_FROM) = OPENRAC_LDATA(1, L1_POSES) + i * POSE_SIZE;
        }
    }
}

/* In the program running: the layers of the mobys' animation are carried over, and each program has them
 * at an address of its own. A moby's list of them, which the one that ran before it had at `from`, is
 * named here again: the list's start and each layer's next. */
static void relink_layers(gaddr from) {
    const gaddr to = OPENRAC_LDATA(1, L1_ANIMATION_LAYERS);
    int used = 0;

    if (from == to) {
        return;
    }

    for (uint32_t i = 0; i < LAYERS; ++i) {
        const gaddr layer = to + i * LAYER_SIZE;

        if (GREF(uint8_t, layer + LAYER_STATE) == 0) {
            continue;
        }

        used = 1;

        if (GREF(gaddr, layer + LAYER_NEXT) - from < LAYERS * LAYER_SIZE) {
            GREF(gaddr, layer + LAYER_NEXT) += to - from;
        }
    }

    if (!used) {
        return;
    }

    const gaddr end = GREF(gaddr, OPENRAC_LDATA(1, L1_MOBYS_END));

    for (gaddr moby = GREF(gaddr, OPENRAC_LDATA(1, L1_MOBYS)); moby < end; moby += MOBY_SIZE) {
        if (GREF(gaddr, moby + MOBY_LAYERS) - from < LAYERS * LAYER_SIZE) {
            GREF(gaddr, moby + MOBY_LAYERS) += to - from;
        }
    }
}

/* Before the foreign program leaves: notes moby `moby` when it is an arc of lightning it made. */
static void note_arc(gaddr moby) {
    const gaddr vars = GREF(uint32_t, moby + MOBY_SETTINGS);

    /* Arcs draw by the loaded level's own code. */
    if (GREF(int16_t, moby + MOBY_OCLASS) == ARC_CLASS && vars != 0
        && GREF(uint32_t, vars + ARC_STYLE) == OPENRAC_LDATA(1, L1_ARC_STYLE)
        && s_arc_count < (int)(sizeof s_arcs / sizeof s_arcs[0])) {
        s_arcs[s_arc_count++] = vars;
    }
}

/* Before the foreign program leaves: an electric shot it made keeps the shape of its curve in the
 * port's memory. A loaded level that has the shot draws it by code of its own, which need not have
 * that shape at a place that is known: what it finds at the foreign address is no shape. */
static void keep_shot_shape(gaddr moby) {
    static struct {
        int level;
        gaddr from, copy;
    } s_shapes[16];

    static int s_count;
    const gaddr vars = GREF(uint32_t, moby + MOBY_SETTINGS);

    if (GREF(int16_t, moby + MOBY_OCLASS) != SHOT_CLASS || vars == 0) {
        return;
    }

    const gaddr from = GREF(uint32_t, vars + SHOT_SHAPE);

    /* None set, or one kept already. */
    if (from < PROGRAM_LOW || from >= PROGRAM_HIGH) {
        return;
    }

    int k = 0;

    while (k < s_count && (s_shapes[k].level != s_running || s_shapes[k].from != from)) {
        ++k;
    }

    /* The first shot of this program with this shape. */
    if (k == s_count) {
        if (s_count == (int)(sizeof s_shapes / sizeof s_shapes[0])) {
            return;
        }

        s_shapes[k].level = s_running;
        s_shapes[k].from = from;
        s_shapes[k].copy = openrac_guest_static(SHOT_SHAPE_SIZE);
        memcpy(G(s_shapes[k].copy), G(from), SHOT_SHAPE_SIZE);
        ++s_count;
    }

    GREF(uint32_t, vars + SHOT_SHAPE) = s_shapes[k].copy;
}

/* In the loaded program again: the arcs noted name its style, not the foreign program's. */
static void relink_arcs(void) {
    for (int k = 0; k < s_arc_count; ++k) {
        GREF(uint32_t, s_arcs[k] + ARC_STYLE) = OPENRAC_LDATA(1, L1_ARC_STYLE);
    }

    s_arc_count = 0;
}

/* What the enemies of a level wait for that its program keeps: words set each time it
 * is entered, for one of them may clear them as it sets itself up. */
static const struct {
    int8_t level;
    gaddr at;
    uint32_t value;
} k_level_words[] = {
    {20, 0x001DEBECu, 1}, /* final_boss_phase_two_started: Nefarious's soldiers come in then */
};

/* Returns an interface row of level `level`'s program with no lookup of its own: what the loaded
 * level's code finds for a class of another's. */
static uint8_t plain_interface(int level) {
    const int row = level_row(level);

    for (uint32_t i = 0; row >= 0 && i < 255u; ++i) {
        const gaddr at = k_levels[row].interfaces + i * INTERFACE_SIZE;

        /* A row with functions but no lookup. */
        if (openrac_guest_level_word(level, at) != 0
            && openrac_guest_level_word(level, at + INTERFACE_LOOKUP) == 0) {
            return (uint8_t)i;
        }
    }

    return 0;
}

/* Reads which interface row each class of level `level` has in that level's program, once. */
static const InterfaceRows* interface_rows(int level) {
    InterfaceRows* rows = &s_interface_rows[level];
    const int row = level_row(level);

    /* Read before, or no level with a program known. */
    if (rows->tried || row < 0) {
        return rows;
    }

    rows->tried = 1;
    rows->plain = plain_interface(level);

    /* The class table's rows, until -1. */
    while (rows->count < CLASSES_MAX) {
        const gaddr at = k_levels[row].classes + (uint32_t)rows->count * 12u;
        const int32_t oclass = (int32_t)openrac_guest_level_word(level, at);

        /* The table's end. */
        if (oclass < 0 || (uint32_t)oclass >= CLASS_NUMBERS) {
            break;
        }

        const gaddr own = openrac_guest_level_word(level, at + 8u);

        rows->oclass[rows->count] = (int16_t)oclass;
        rows->interface[rows->count] =
            (uint8_t)((own - k_levels[row].interfaces) / INTERFACE_SIZE);
        ++rows->count;
    }

    return rows;
}

/* In level `level`'s program, just swapped in: the interface each class slot has. The slots are the
 * loaded level's and so are the rows they name, which are other rows in this program's table: a
 * class this level has gets its own, any other one with no lookup. */
static void enter_interfaces(int level) {
    const InterfaceRows* rows = interface_rows(level);
    const gaddr with_data = OPENRAC_LDATA(1, L1_CLASS_INTERFACES);
    const gaddr modelless = OPENRAC_LDATA(1, L1_MODELLESS_INTERFACES);

    memcpy(s_loaded_interfaces, G(with_data), CLASS_SLOTS);
    memcpy(s_loaded_interfaces + CLASS_SLOTS, G(modelless), MODELLESS_SLOTS);
    memset(G(with_data), rows->plain, CLASS_SLOTS);
    memset(G(modelless), rows->plain, MODELLESS_SLOTS);

    for (int k = 0; k < rows->count; ++k) {
        const int oclass = rows->oclass[k];
        const uint32_t slot =
            GREF(uint8_t, OPENRAC_LDATA(1, L1_SLOT_BY_CLASS) + (gaddr)(unsigned)oclass);

        /* Not a class loaded now. */
        if (slot == NO_SLOT) {
            continue;
        }

        /* As the engine tells the two tables apart (func_L01_0045E420). */
        if (slot < CLASS_SLOTS
            && GREF(int16_t, OPENRAC_LDATA(1, L1_CLASS_BY_SLOT) + slot * 2u) == oclass) {
            GREF(uint8_t, with_data + slot) = rows->interface[k];
        } else if (slot < MODELLESS_SLOTS) {
            GREF(uint8_t, modelless + slot) = rows->interface[k];
        }
    }
}

/* Before that program leaves: the loaded level's rows again. A class imported has one with no
 * lookup there. */
static void leave_interfaces(void) {
    const gaddr with_data = OPENRAC_LDATA(1, L1_CLASS_INTERFACES);
    const gaddr modelless = OPENRAC_LDATA(1, L1_MODELLESS_INTERFACES);

    memcpy(G(with_data), s_loaded_interfaces, CLASS_SLOTS);
    memcpy(G(modelless), s_loaded_interfaces + CLASS_SLOTS, MODELLESS_SLOTS);

    for (int k = 0; k < s_foreign_count; ++k) {
        const Foreign* f = &s_foreign[k];

        /* An imported class, maybe by the calls just made. */
        if (!f->native && !f->out) {
            GREF(uint8_t, (f->modelless ? modelless : with_data) + f->slot) = s_plain_interface;
        }
    }
}

static uint8_t* moby_level(gaddr moby);

/* A call into a foreign program: a function of it, its argument, and whether that is a moby whose
 * update it is. */
typedef struct Call {
    gaddr function, argument;
    int moby;
} Call;

/* The place of an imported moby's settings, SETTINGS_SLOTS for none. */
static uint32_t settings_place(gaddr moby) {
    const gaddr at = GREF(gaddr, moby + MOBY_SETTINGS);
    const uint32_t place = (at - SETTINGS) / SETTINGS_SIZE;

    return at >= SETTINGS && place < SETTINGS_SLOTS && s_settings_moby[place] == moby
               ? place
               : SETTINGS_SLOTS;
}

/* What an update of an enemy on the hero's side that cannot be put on it changed. */
typedef struct {
    float position[4], aimed_at[4];
    gaddr moby;
    uint8_t hits[HITS * HIT_SIZE];
} StoodIn;

/* Whether an enemy stands where the hero does now. */
static int s_stands_in;

/* The place of `moby` in the moby table, MOBYS_NOTED for what is none of its. */
static uint32_t table_place(gaddr moby) {
    const gaddr first = GREF(gaddr, OPENRAC_LDATA(1, L1_MOBYS));

    return moby >= first && moby < first + MOBYS_NOTED * MOBY_SIZE && (moby - first) % MOBY_SIZE == 0
               ? (moby - first) / MOBY_SIZE
               : MOBYS_NOTED;
}

/* How far back a hit is followed: a shot, the gun it left, who holds that. */
#define FIRED_BY 3

/* Who fired `moby`: whom it names, or else whose update made it. 0 for none. */
static gaddr fired_by(gaddr moby) {
    const uint32_t place = table_place(moby);

    if (place == MOBYS_NOTED) {
        return 0;
    }

    const gaddr named = GREF(gaddr, moby + MOBY_PARENT);

    return table_place(named) != MOBYS_NOTED ? named : s_moby_maker[place];
}

/* Returns whether `moby` fights everybody. */
static int fights_all(gaddr moby) {
    const uint32_t slot = s_fight_all_given ? table_place(moby) : MOBYS_NOTED;

    return slot != MOBYS_NOTED && s_fight_all[slot].given
           && s_fight_all[slot].oclass == GREF(int16_t, moby + MOBY_OCLASS);
}

/* The one behind `moby` that fights everybody: itself, or who fired it. 0 for none. */
static gaddr fights_all_behind(gaddr moby) {
    for (int k = 0; k < FIRED_BY && s_fight_all_given && table_place(moby) != MOBYS_NOTED; ++k) {
        if (fights_all(moby)) {
            return moby;
        }

        moby = fired_by(moby);
    }

    return 0;
}

/* How far `other` is from `moby`, squared. */
static float away_from(gaddr moby, gaddr other) {
    float away = 0.0f;

    for (uint32_t axis = 0; axis < 3; ++axis) {
        const float by =
            GREF(float, other + MOBY_POS + axis * 4u) - GREF(float, moby + MOBY_POS + axis * 4u);

        away += by * by;
    }

    return away;
}

/* Whom `moby` is after, that fights everybody: the nearest of the hero and of all that can be looked for.
 * It stays with the one it has until another is a good deal nearer. 0 for nobody. */
static gaddr nearest_of_all(gaddr moby, gaddr before) {
    enum {
        STAYS = 2
    };

    const int32_t count = GREF(int32_t, OPENRAC_LDATA(1, L1_ROSTER_COUNT));
    const gaddr mobys = OPENRAC_LDATA(1, L1_ROSTER);
    const gaddr hero = GREF(gaddr, HERO_MOBY);
    gaddr nearest = GREF(int32_t, HERO_HEALTH) > 0 ? hero : 0;
    float least = nearest != 0 ? away_from(moby, nearest) : 0.0f;
    float kept = nearest != 0 && nearest == before ? least : -1.0f;

    for (int32_t k = 0; k < count && k < ROSTER; ++k) {
        const gaddr other = GREF(gaddr, mobys + (gaddr)k * 4u);

        if (other == 0 || other == moby || GREF(uint8_t, other + MOBY_STATE) >= STATE_DEAD) {
            continue;
        }

        const float away = away_from(moby, other);

        if (nearest == 0 || away < least) {
            nearest = other;
            least = away;
        }

        if (other == before) {
            kept = away;
        }
    }

    return kept >= 0.0f && kept < least * STAYS ? before : nearest;
}

/* Returns whether the hero is nobody to `moby`, or to the one that fired it. */
static int sees_no_hero(gaddr moby) {
    /* A shot has no settings. */
    for (int k = 0; k < FIRED_BY && table_place(moby) != MOBYS_NOTED; ++k) {
        const uint32_t place = settings_place(moby);

        if (place < SETTINGS_SLOTS) {
            return s_settings_no_hero[place];
        }

        moby = fired_by(moby);
    }

    return 0;
}

/* How much of the hero an enemy is while another runs: where the hero is, or the hero altogether. */
enum { STANDS_NOT, STANDS_THERE, STANDS_IN };

/* Returns which one of its enemies is to be while `moby` runs, when it is on the hero's side or the hero
 * is nobody to it. All of the hero, if its own code knows only the hero. The first updates of one that
 * knows others show it (func_L01_00452860, func_L01_00456C98): such an enemy finds them by itself, and
 * goes by where the hero is only for the rest (whether to begin, how near to come). */
static int needs_stand_in(gaddr moby) {
    enum { RUNS_TO_SHOW = 30 };
    const uint32_t place = settings_place(moby);
    const gaddr all = fights_all_behind(moby);

    /* One that fights everybody. The hero is one of them: he stands for himself when he is the nearest. */
    if (all != 0) {
        const uint32_t slot = table_place(all);

        if (all == moby) {
            s_fight_all[slot].prey = nearest_of_all(moby, s_fight_all[slot].prey);

            if (s_fight_all[slot].runs < RUNS_TO_SHOW) {
                ++s_fight_all[slot].runs;
            }
        }

        if (s_fight_all[slot].prey == 0 || s_fight_all[slot].prey == GREF(gaddr, HERO_MOBY)) {
            return STANDS_NOT;
        }

        return all == moby && (s_fight_all[slot].finds || s_fight_all[slot].runs < RUNS_TO_SHOW)
                   ? STANDS_THERE
                   : STANDS_IN;
    }

    /* A shot of such an enemy's. */
    if (place == SETTINGS_SLOTS) {
        return sees_no_hero(moby) ? STANDS_IN : STANDS_NOT;
    }

    const int no_hero = s_settings_no_hero[place];

    if (s_settings_side[place] == SIDE_HEROS && s_settings_follows[place]) {
        return STANDS_IN;
    }

    if (no_hero ? s_settings_finds[place]
                : s_settings_side[place] != SIDE_HEROS || s_settings_turns[place]) {
        return no_hero ? STANDS_THERE : STANDS_NOT;
    }

    if (s_settings_runs[place] < RUNS_TO_SHOW) {
        ++s_settings_runs[place];
    }

    /* A friend is never to see the hero, not even at first: some choose whom to fight as they are made. */
    return no_hero && s_settings_runs[place] < RUNS_TO_SHOW ? STANDS_THERE : STANDS_IN;
}

/* A moby that is not in the moby table: the hero as a friend of his sees him that has nobody to fight, or
 * comes to him. It is as the hero's own, but far off. A class's code reads where the hero's moby is as
 * well as where the hero is. */
#define NOBODY (ARENA + 0x0006F000u)
/* How far ahead of one that comes to the hero it is: out of the reach of nearly all of their attacks, and
 * in their sight. */
#define COMES_AFTER 45.0f

/* Before the update of one that only knows how to fight the hero and is not to: the nearest of those
 * it fights stands where the hero does, for as long as it runs. `how`: of STANDS_THERE, STANDS_IN. */
static void stand_in_for_hero(gaddr moby, StoodIn* was, int how) {
    const int32_t count = GREF(int32_t, OPENRAC_LDATA(1, L1_ROSTER_COUNT));
    const gaddr mobys = OPENRAC_LDATA(1, L1_ROSTER), sides = OPENRAC_LDATA(1, L1_ROSTER_SIDES);
    const int32_t foes = sees_no_hero(moby) ? ENEMIES_LOOK_FOR : HEROS_LOOK_FOR;
    gaddr nearest = 0;
    float least = 0.0f;

    memcpy(was->position, G(HERO_POSITION), sizeof was->position);
    memcpy(was->aimed_at, G(HERO_AIMED_AT), sizeof was->aimed_at);
    was->moby = GREF(gaddr, HERO_MOBY);
    memcpy(was->hits, G(OPENRAC_LDATA(1, L1_DAMAGE_QUEUE)), sizeof was->hits);

    const uint32_t place = settings_place(moby);
    const gaddr all = fights_all_behind(moby);

    if (all != 0) {
        nearest = s_fight_all[table_place(all)].prey;
    }

    const int follows = all == 0 && place < SETTINGS_SLOTS && s_settings_follows[place];

    for (int32_t k = 0; all == 0 && !follows && k < count && k < ROSTER; ++k) {
        const gaddr other = GREF(gaddr, mobys + (gaddr)k * 4u);

        if (other == 0 || other == moby || GREF(int32_t, sides + (gaddr)k * 4u) != foes
            || GREF(uint8_t, other + MOBY_STATE) >= STATE_DEAD) {
            continue;
        }

        const float x = GREF(float, other + MOBY_POS) - GREF(float, moby + MOBY_POS);
        const float y = GREF(float, other + MOBY_POS + 4u) - GREF(float, moby + MOBY_POS + 4u);
        const float away = x * x + y * y;

        if (nearest == 0 || away < least) {
            nearest = other;
            least = away;
        }
    }

    /* Nobody to fight: the hero is out of its sight. And one that comes to him would strike at him when it
     * is near enough: it goes after somebody a good way past him, on the same line. */
    float ahead[3] = {1000.0f, 1000.0f, 0.0f};

    if (follows) {
        const float x = was->position[0] - GREF(float, moby + MOBY_POS);
        const float y = was->position[1] - GREF(float, moby + MOBY_POS + 4u);
        const float away = sqrtf(x * x + y * y);
        const float past = away > 0.1f && away < COMES_AFTER ? COMES_AFTER / away - 1.0f : 0.0f;

        ahead[0] = x * past;
        ahead[1] = y * past;
    }

    for (uint32_t axis = 0; axis < 3; ++axis) {
        const float at = nearest != 0 ? GREF(float, nearest + MOBY_POS + axis * 4u)
                                      : was->position[axis] + ahead[axis];

        GREF(float, HERO_POSITION + axis * 4u) = at;
        GREF(float, HERO_AIMED_AT + axis * 4u) = at + (axis == 2 ? 1.0f : 0.0f);
    }

    if (nearest == 0) {
        memcpy(G(NOBODY), G(was->moby), MOBY_SIZE);
        memcpy(G(NOBODY + MOBY_BALL), G(HERO_POSITION), 3 * sizeof(float));
        memcpy(G(NOBODY + MOBY_POS), G(HERO_POSITION), 3 * sizeof(float));
        GREF(uint8_t, NOBODY + MOBY_HIT) = 0xFF;
        nearest = NOBODY;
    }

    if (how == STANDS_IN) {
        GREF(gaddr, HERO_MOBY) = nearest;
    }
}

/* After it: the hero is back, and what one on the hero's side hit was hit from there. */
static void stand_back(const StoodIn* was, int from_hero) {
    const gaddr hits = OPENRAC_LDATA(1, L1_DAMAGE_QUEUE);

    memcpy(G(HERO_POSITION), was->position, sizeof was->position);
    memcpy(G(HERO_AIMED_AT), was->aimed_at, sizeof was->aimed_at);
    GREF(gaddr, HERO_MOBY) = was->moby;

    for (uint32_t k = 0; from_hero && k < HITS; ++k) {
        const gaddr hit = hits + k * HIT_SIZE;

        if (memcmp(G(hit), was->hits + k * HIT_SIZE, HIT_SIZE) != 0) {
            GREF(uint32_t, hit + HIT_FLAGS) = (GREF(uint32_t, hit + HIT_FLAGS) & ~HIT_FROM_ENEMY) | HIT_FROM_HERO;
        }
    }
}

typedef struct Pooled Pooled;
static const Pooled* pooled(int oclass);
static int is_pooled(int oclass);
static uint8_t at_ease(int oclass);

/* Whether there is anybody that `moby`, a friend of the hero's or one to whom he is nobody, would find
 * to fight. */
static int has_foe(gaddr moby) {
    const int32_t count = GREF(int32_t, OPENRAC_LDATA(1, L1_ROSTER_COUNT));
    const gaddr mobys = OPENRAC_LDATA(1, L1_ROSTER), sides = OPENRAC_LDATA(1, L1_ROSTER_SIDES);
    const int32_t foes = sees_no_hero(moby) ? ENEMIES_LOOK_FOR : HEROS_LOOK_FOR;

    for (int32_t k = 0; k < count && k < ROSTER; ++k) {
        const gaddr other = GREF(gaddr, mobys + (gaddr)k * 4u);

        if (other != 0 && other != moby && GREF(int32_t, sides + (gaddr)k * 4u) == foes
            && GREF(uint8_t, other + MOBY_STATE) < STATE_DEAD
            && away_from(moby, other) < s_sight * s_sight) {
            return 1;
        }
    }

    return 0;
}

/* Annihilation Nation's own enemies are never without somebody to fight at home, and know no rest: one
 * that finds nobody goes where the hero is and strikes at him. On his side, or where he is nobody to it,
 * it stands at ease instead, once what it is doing is done, and goes on from there when there is somebody.
 * Returns whether it does. */
static int rests(gaddr moby) {
    enum {
        IN_THE_FIGHT = 6,
        BLENDS = 8
    }; /* the first such state; ticks */
    const uint32_t place = settings_place(moby);

    if (place == SETTINGS_SLOTS || (s_settings_side[place] != SIDE_HEROS && !sees_no_hero(moby))
        || !is_pooled(GREF(int16_t, moby + MOBY_OCLASS))) {
        return 0;
    }

    const uint8_t state = GREF(uint8_t, moby + MOBY_STATE), before = s_settings_state[place];

    s_settings_state[place] = state;

    if (state < IN_THE_FIGHT || state >= STATE_DEAD || s_settings_follows[place]
        || GREF(uint8_t, moby + MOBY_HIT) < HITS || fights_all(moby) || has_foe(moby)) {
        if (s_settings_eases[place]) {
            s_settings_eases[place] = 0;
            func_L01_00444D90(moby, s_settings_sequence[place], 0, BLENDS);
        }

        return 0;
    }

    if (!s_settings_eases[place] && state != before) {
        s_settings_eases[place] = 1;
        s_settings_sequence[place] = GREF(uint8_t, moby + MOBY_SEQUENCE);

        const uint8_t ease = at_ease(GREF(int16_t, moby + MOBY_OCLASS));

        if (s_settings_sequence[place] != ease) {
            func_L01_00444D90(moby, ease, 0, BLENDS);
        }
    }

    return s_settings_eases[place];
}

/* The Hovership does not let its pilot off in these two levels: the disc has it carry him there. */
#define HOVERSHIP 0x107E
#define LEVEL_CURRENT 0x001D545Cu
#define NO_WAY_OFF_A 11
#define NO_WAY_OFF_B 20

/* Runs `function`, the update of `moby`, with one of its enemies in the hero's place if it is to be. */
static void run_update(gaddr function, gaddr moby) {
    const int32_t current = GREF(int32_t, LEVEL_CURRENT);
    const int held = GREF(int16_t, moby + MOBY_OCLASS) == HOVERSHIP && s_running >= 0
                     && (current == NO_WAY_OFF_A || current == NO_WAY_OFF_B);
    StoodIn was;
    const int outer = s_stands_in, how = outer ? STANDS_NOT : needs_stand_in(moby);
    const int from_hero = how != STANDS_NOT && !sees_no_hero(moby) && fights_all_behind(moby) == 0;
    const gaddr updating = s_updating;

    if (!outer && rests(moby)) {
        return;
    }

    if (how != STANDS_NOT) {
        stand_in_for_hero(moby, &was, how);
        s_stands_in = how == STANDS_IN;
    }

    /* One brought in is in its own level, by the number it reads. */
    if (held) {
        GREF(int32_t, LEVEL_CURRENT) = s_running;
    }

    s_updating = moby;
    openrac_guest_call_a0(function, moby);
    s_updating = updating;

    if (held) {
        GREF(int32_t, LEVEL_CURRENT) = current;
    }

    if (how != STANDS_NOT) {
        s_stands_in = outer;
        stand_back(&was, from_hero);
    }
}

/* The update of one of the level's own that fights everybody, or did until now. */
static void fight_all_update(gaddr moby) {
    const uint32_t slot = table_place(moby);
    const gaddr update = slot != MOBYS_NOTED ? s_fight_all[slot].update : 0;

    if (update == 0) {
        return;
    }

    if (!fights_all(moby)) {
        s_fight_all[slot].update = 0;
        GREF(uint32_t, moby + MOBY_UPDATE) = update;
    }

    run_update(update, moby);
}

/* The place of the settings of `moby`, or of the one that fired it. */
static uint32_t fighter_place(gaddr moby) {
    uint32_t place = settings_place(moby);

    /* A shot has no settings. */
    for (int k = 0; k < FIRED_BY && place == SETTINGS_SLOTS; ++k) {
        moby = fired_by(moby);

        /* Nobody did, or somebody gone. */
        if (table_place(moby) == MOBYS_NOTED) {
            break;
        }

        place = settings_place(moby);
    }

    return place;
}

/* Builds the places of the moby whose settings are in `place`, its own level's: 0 when it is to have
 * the arena. */
static int enter_home(uint32_t place) {
    if (place >= SETTINGS_SLOTS || !s_settings_home[place]) {
        return 0;
    }

    const uint8_t* level = moby_level(s_settings_moby[place]);

    return level != NULL && *level != 0 && build_home(*level - 1, s_settings_moved[place]);
}

/* The arena is built for the moby whose settings are in `place`, where another's stands. */
static void enter_arena(uint32_t place) {
    if (place < SETTINGS_SLOTS
        && memcmp(&s_settings_fights[place], &s_built, sizeof s_built) != 0) {
        build_arena(s_settings_fights[place].centre, s_settings_fights[place].extent);
    }
}

/* The update of one of the loaded level's own classes, made here: the places its settings name are
 * where the level has its own of that class. The arena is in their place while it runs, as for a class
 * of another level's, or the level's that the caller gave it (rac3_moby_home). Annihilation Nation's
 * own fight where its challenges have them, for the caller to run, unless they are to be alone. */
static gaddr pool_block(gaddr moby);
static void stand_controller(gaddr moby, gaddr block);
static void send_out(gaddr moby, gaddr block);
static int back_in_pool(gaddr moby);

static void native_update(gaddr moby) {
    const uint32_t place = settings_place(moby);
    const gaddr paths = OPENRAC_LDATA(1, L1_PATHS);
    Places was, now;

    if (place == SETTINGS_SLOTS || s_settings_update[place] == 0) {
        return;
    }

    const int home = s_running < 0 && enter_home(place);

    if (s_running >= 0
        || (!home && openrac_game_loaded_overlay() == POOL_LEVEL && !s_settings_alone[place])) {
        run_update(s_settings_update[place], moby);
        return;
    }

    if (home) {
        now = s_home.places;
    } else {
        enter_arena(place);
        now = arena_places();
    }

    for (size_t i = 0; i < sizeof k_place_words / sizeof k_place_words[0]; ++i) {
        const gaddr at = OPENRAC_LDATA(1, k_place_words[i]);

        was.words[i] = GREF(uint32_t, at);
        GREF(uint32_t, at) = now.words[i];
    }

    memcpy(was.paths, G(paths), sizeof was.paths);
    memcpy(G(paths), now.paths, sizeof was.paths);
    s_native_arena = !home;

    const gaddr block = pool_block(moby);

    if (block != 0) {
        stand_controller(moby, block);
    }

    run_update(s_settings_update[place], moby);

    if (block != 0 && GREF(int8_t, moby + MOBY_STATE) >= 0) {
        send_out(moby, block);
    }

    s_native_arena = 0;
    memcpy(G(paths), was.paths, sizeof was.paths);

    for (size_t i = 0; i < sizeof k_place_words / sizeof k_place_words[0]; ++i) {
        GREF(uint32_t, OPENRAC_LDATA(1, k_place_words[i])) = was.words[i];
    }

    if (GREF(int8_t, moby + MOBY_STATE) >= 0 && back_in_pool(moby)) {
        func_L01_00439300(moby);
    }
}

/* In the program of `moby`'s level: the place `moby` fights in is built, when it has one of its own and
 * another's stands, and is in the engine's tables. */
static void enter_fight(gaddr moby) {
    const uint32_t place = fighter_place(moby);
    const int built = s_home.level;

    if (enter_home(place)) {
        /* They stay in for the next of that level's. */
        if (!s_at_home || built != s_home.level) {
            set_words(&s_home.places, 1);
            s_left_at_home |= (uint64_t)1 << s_running;
            s_at_home = 1;
        }

        return;
    }

    if (s_at_home) {
        set_arena(s_running, 0);
    }

    enter_arena(place);
}

/* Annihilation Nation's own enemies set themselves up and then wait out of sight, in a pool, for the
 * challenge's controller to send them out; beaten, they go back there. A block among their settings
 * (enemy_group_block) names the controller, and what sends one out. */
#define IN_POOL 1 /* the state one waits in */

enum {
    BLOCK_CONTROLLER = 0x0,
    BLOCK_SEND = 0x4,
    BLOCK_FADE = 0x18, /* the VR deck's: how many updates one takes to appear (s16) */
    /* A controller, among the settings of the enemy it is for: past what any of these has. */
    CONTROLLER = 0x1000,
    CONTROLLER_SETTINGS = CONTROLLER + MOBY_SIZE,
    CONTROLLER_END = CONTROLLER_SETTINGS + 0x100,
    CONTROLLER_RESTS = 8,     /* its state in which targets are sought everywhere */
    CONTROLLER_GROUPS = 0x1C, /* its groups of enemies and of obstacles, by number */
    CONTROLLER_GROUPS_END = 0x50,
    CONTROLLER_LIMITS = 0x90, /* how many of each group may attack at once */
    CONTROLLER_LIMITS_END = 0x9E,
    /* The VR deck's: its class, its state for the same, and how many more of each group may attack. */
    VR_COURSE = 0x1936,
    VR_RESTS = 9,
    VR_TURNS = 0xB4,
    VR_TURNS_END = 0xF4,
    VR_FADE = 30
};

/* At home the VR deck's Crash-Tests rise out of the floor on a spawner, which calls them (class 0x18EC),
 * and ask the course's controller for a turn to attack (enemy_l03_group_token_take). */
static const struct Pooled {
    int oclass;
    uint32_t block;
    int level;
    uint8_t ease; /* the sequence it stands at ease in */
} k_pooled[] = {
    {0x197A, 0x250u, VR_LEVEL, 0},
    {0x197B, 0x250u, VR_LEVEL, 2},
    {0x197C, 0x250u, VR_LEVEL, 0},
    {0x1769, 0x240u, POOL_LEVEL, 0},
    {0x195E, 0x270u, POOL_LEVEL, 0},
    {0x19BD, 0x240u, POOL_LEVEL, 0},
    {0x19BE, 0x240u, POOL_LEVEL, 0},
    {0x19D2, 0x240u, POOL_LEVEL, 0},
    {0x1A18, 0x190u, POOL_LEVEL, 0},
    {0x1A1C, 0x190u, POOL_LEVEL, 0},
    {0x1A1F, 0x190u, POOL_LEVEL, 0},
    {0x1D88, 0x240u, POOL_LEVEL, 0},
    {0x1D89, 0x240u, POOL_LEVEL, 0},
    {0x1D8A, 0x240u, POOL_LEVEL, 0},
    {0x1D8B, 0x240u, POOL_LEVEL, 0},
    {0x1D8C, 0x270u, POOL_LEVEL, 0},
};

static const Pooled* pooled(int oclass) {
    for (size_t k = 0; k < sizeof k_pooled / sizeof k_pooled[0]; ++k) {
        if (k_pooled[k].oclass == oclass) {
            return &k_pooled[k];
        }
    }

    return NULL;
}

static int is_pooled(int oclass) {
    return pooled(oclass) != NULL;
}

static uint8_t at_ease(int oclass) {
    const Pooled* const one = pooled(oclass);

    return one != NULL ? one->ease : 0;
}

static Foreign* moby_class(gaddr moby);

/* Returns the block of `moby`, 0 for none, and for one that the caller runs. */
static gaddr pool_block(gaddr moby) {
    const int level = s_native_arena ? openrac_game_loaded_overlay() : s_running;
    const Pooled* const one = pooled(GREF(int16_t, moby + MOBY_OCLASS));
    const Foreign* const f = one != NULL && one->level == level ? moby_class(moby) : NULL;

    return f != NULL && f->settings_size <= CONTROLLER && settings_place(moby) < SETTINGS_SLOTS
               ? GREF(gaddr, moby + MOBY_SETTINGS) + one->block
               : 0;
}

/* Before the update of one of those: a controller that no challenge is run by. It lets everybody
 * attack, and stands where the enemy does: that keeps to the ring round the controller. */
static void stand_controller(gaddr moby, gaddr block) {
    const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS), controller = settings + CONTROLLER;
    const gaddr own = settings + CONTROLLER_SETTINGS;
    const int vr = pooled(GREF(int16_t, moby + MOBY_OCLASS))->level == VR_LEVEL;

    if (GREF(gaddr, block + BLOCK_CONTROLLER) != controller) {
        memset(G(controller), 0, CONTROLLER_END - CONTROLLER);
        memset(G(own + CONTROLLER_GROUPS), 0xFF, CONTROLLER_GROUPS_END - CONTROLLER_GROUPS);
        memset(G(own + CONTROLLER_LIMITS), 0xFF, CONTROLLER_LIMITS_END - CONTROLLER_LIMITS);
        GREF(gaddr, controller + MOBY_SETTINGS) = own;
        GREF(uint8_t, controller + MOBY_STATE) = vr ? VR_RESTS : CONTROLLER_RESTS;
        GREF(gaddr, block + BLOCK_CONTROLLER) = controller;

        if (vr) {
            GREF(int16_t, controller + MOBY_OCLASS) = VR_COURSE;

            for (gaddr at = own + VR_TURNS; at < own + VR_TURNS_END; at += 4u) {
                GREF(int32_t, at) = 1; /* it is the only one to ask */
            }
        }
    }

    memcpy(G(controller + MOBY_POS), G(moby + MOBY_POS), 16);
}

/* After it: one that has set itself up is sent out. */
static void send_out(gaddr moby, gaddr block) {
    const uint32_t place = settings_place(moby);
    const gaddr send = GREF(gaddr, block + BLOCK_SEND);

    if (GREF(uint8_t, moby + MOBY_STATE) != IN_POOL || s_settings_sent[place] || send == 0) {
        return;
    }

    const float scale = GREF(float, moby + MOBY_SCALE);
    const int vr = pooled(GREF(int16_t, moby + MOBY_OCLASS))->level == VR_LEVEL;
    float turned[4];

    memcpy(turned, G(moby + MOBY_ROT), sizeof turned);

    if (vr) {
        GREF(int16_t, block + BLOCK_FADE) = VR_FADE;
    }

    /* The gear it is given (a gladiator's) is its own. */
    const gaddr updating = s_updating;

    s_updating = moby;
    openrac_guest_call_a0(send, moby);
    s_updating = updating;
    /* It takes its class's. */
    GREF(float, moby + MOBY_SCALE) = scale;

    /* And these are turned to north: their spawner turns them again. */
    if (vr) {
        memcpy(G(moby + MOBY_ROT), turned, sizeof turned);
    }

    s_settings_sent[place] = 1;
}

/* Whether `record` is where a damage record may be: none yet, or one in the game's memory or among the
 * settings. */
static int is_record(gaddr record) {
    return (record & 3u) == 0
           && (record == 0 || (record >= 0x00100000u && record < GUEST_RAM_SIZE)
               || record - SETTINGS < ARENA - SETTINGS);
}

/* An enemy's settings begin with the address of the record of its health, and what every level's code
 * knows an enemy by says that it has one (moby_damage_record). Some levels' (the Vid-Comics') have
 * something else there, which their own level's code never asks for. The one loaded does: to it such
 * a moby is no enemy, unless its first updates have it one. */
static void check_record(gaddr moby) {
    const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS);
    const uint32_t place = settings_place(moby);

    if (settings == 0) {
        return;
    }

    const gaddr record = GREF(gaddr, settings);
    const int good = is_record(record);

    if (!good && (GREF(uint16_t, moby + MOBY_MODE) & MODE_ENEMY) != 0) {
        GREF(uint16_t, moby + MOBY_MODE) &= (uint16_t)~MODE_ENEMY;

        if (place < SETTINGS_SLOTS) {
            s_settings_no_record[place] = 1;
        }
    } else if (good && record != 0 && place < SETTINGS_SLOTS && s_settings_no_record[place]) {
        GREF(uint16_t, moby + MOBY_MODE) |= MODE_ENEMY;
        s_settings_no_record[place] = 0;
    }
}

/* Whether `moby` is one that was sent out and has gone back: nobody sends it again. */
static int back_in_pool(gaddr moby) {
    const uint32_t place = settings_place(moby);

    return place < SETTINGS_SLOTS && s_settings_sent[place]
           && GREF(uint8_t, moby + MOBY_STATE) == IN_POOL;
}

/* Runs one of the calls of a swap, in the foreign program. */
static void run_call(const Call* call) {
    s_made_count = 0;
    s_particle_count = 0;

    /* An update of a moby an earlier one of the swap deleted, or gave another update. */
    if (call->moby
        && (GREF(int8_t, call->argument + MOBY_STATE) < 0
            || GREF(uint32_t, call->argument + MOBY_UPDATE) != FOREIGN_UPDATE)) {
        return;
    }

    if (call->moby) {
        const gaddr block = pool_block(call->argument);

        enter_fight(call->argument);

        if (block != 0) {
            stand_controller(call->argument, block);
        }

        run_update(call->function, call->argument);

        if (block != 0 && GREF(int8_t, call->argument + MOBY_STATE) >= 0) {
            send_out(call->argument, block);
        }

        check_record(call->argument);
    } else {
        openrac_guest_call_a0(call->function, call->argument);
    }

    leave_particles();

    /* The moby itself, and those it made. */
    if (call->moby) {
        leave_update(call->argument);
    }

    for (int k = 0; k < s_made_count; ++k) {
        leave_update(s_made[k]);
        check_record(s_made[k]);
        note_arc(s_made[k]);
        keep_shot_shape(s_made[k]);
        /* No placed moby of the loaded level's, whatever number its maker gave it: that is a row of
         * the level's saved kills, and moby_killed shows the bolts by the loaded program's HUD. */
        GREF(int16_t, s_made[k] + MOBY_UID) = -1;
    }
}

/* The vehicles, whose code changes what the hero does: that sets his animation, whose poses and whose
 * joints' springs each program has at places of its own. They go in with him and out again, by way of a
 * copy in the port's memory. */
#define HERO_PARTS 2
#define HERO_STATE 0x001A71A4u
#define HERO_RIDES 0x31u
#define HERO_VEHICLE 0x001A65C0u
#define CLASS_TURRET 0x1AD5
#define L1_HEALTH_HUD 0x001D80A4u /* whether hud_health_show has a HUD to show it on */
#define VEHICLE_HEALTH_SHOWN 30
#define L1_HERO_POSES 0x00252880u
#define L1_HERO_SPRINGS 0x002F4540u
#define HERO_POSES_SIZE 0x73C0u
#define HERO_SPRINGS_SIZE 0x1D90u
#define HERO_VISITS (ARENA + 0x00070000u)
#define HERO_RATCHET 0x001A57D8u
#define HERO_BACK_CLANK 0x001A5ED4u
#define HERO_HELD_ITEM 0x001A5DE0u

static int is_vehicle(int oclass) {
    return oclass == 0x107E || oclass == 0x1A17 || oclass == 0x107C || oclass == CLASS_TURRET;
}

/* Where the program in memory has the two. */
static void hero_parts(gaddr parts[HERO_PARTS]) {
    parts[0] = OPENRAC_LDATA(1, L1_HERO_POSES);
    parts[1] = OPENRAC_LDATA(1, L1_HERO_SPRINGS);
}

/* Moves the word at `at`, if it points into a part at `from`, on to the part at `to`. */
static void move_part_word(gaddr at, const gaddr from[HERO_PARTS], const gaddr to[HERO_PARTS]) {
    static const uint32_t k_sizes[HERO_PARTS] = {HERO_POSES_SIZE, HERO_SPRINGS_SIZE};
    const uint32_t value = GREF(uint32_t, at);

    for (int i = 0; i < HERO_PARTS; ++i) {
        if (value >= from[i] && value - from[i] < k_sizes[i]) {
            GREF(uint32_t, at) = value - from[i] + to[i];
            return;
        }
    }
}

/* Copies the hero's parts, and has what points at them point at the new ones: the springs turn joints
 * of the Clank on his back and of what he holds, too. */
static void move_hero_parts(const gaddr from[HERO_PARTS], const gaddr to[HERO_PARTS]) {
    static const gaddr k_mobys[] = {HERO_RATCHET, HERO_BACK_CLANK, HERO_HELD_ITEM};

    memcpy(G(to[0]), G(from[0]), HERO_POSES_SIZE);
    memcpy(G(to[1]), G(from[1]), HERO_SPRINGS_SIZE);

    /* The springs are a list. */
    for (uint32_t at = 0; at < HERO_SPRINGS_SIZE; at += 4u) {
        move_part_word(to[1] + at, from, to);
    }

    for (size_t i = 0; i < sizeof k_mobys / sizeof k_mobys[0]; ++i) {
        const gaddr moby = GREF(gaddr, k_mobys[i]);

        for (uint32_t at = MOBY_LAYERS; moby != 0 && at < MOBY_LAYERS_END; at += 4u) {
            move_part_word(moby + at, from, to);
        }
    }

    for (uint32_t at = 0; at < POSES * 0x40u; at += 4u) {
        move_part_word(OPENRAC_LDATA(1, L1_ANIMATION_LAYERS) + at, from, to);
    }
}

/* Runs `count` calls of level `level`'s program, one after another, and comes back. Returns 0 when
 * the program cannot be swapped in. */
static int run_foreign(int level, const Call* calls, int count) {
    const int loaded = openrac_game_loaded_overlay();
    const int outer = s_running;

    /* Already in that program (a foreign update that runs another's): as it would there. */
    if (outer == level) {
        for (int k = 0; k < count; ++k) {
            openrac_guest_call_a0(calls[k].function, calls[k].argument);
        }

        return 1;
    }

    /* One foreign program at a time: another's function inside it is left out. */
    if (outer >= 0) {
        return 0;
    }

    const gaddr layers = OPENRAC_LDATA(1, L1_ANIMATION_LAYERS);
    const gaddr aside[HERO_PARTS] = {HERO_VISITS, HERO_VISITS + 0x8000u};
    gaddr here[HERO_PARTS], there[HERO_PARTS];
    int vehicle = 0;
    uint8_t has_hud = 0;

    for (int k = 0; k < count; ++k) {
        vehicle |= calls[k].moby && is_vehicle(GREF(int16_t, calls[k].argument + MOBY_OCLASS));
    }

    if (vehicle) {
        hero_parts(here);
        move_hero_parts(here, aside);
    }

    if (openrac_guest_foreign_enter(level, loaded) != 0) {
        if (vehicle) {
            move_hero_parts(aside, here);
        }

        return 0;
    }

    openrac_game_restore_overlay(level);

    if (vehicle) {
        hero_parts(there);
        move_hero_parts(aside, there);
        /* Its HUD was never made: the level's own shows the vehicle's health. */
        has_hud = GREF(uint8_t, OPENRAC_LDATA(1, L1_HEALTH_HUD));
        GREF(uint8_t, OPENRAC_LDATA(1, L1_HEALTH_HUD)) = 0;
    }

    s_running = level;

    const int first = ((s_entered_before >> level) & 1u) == 0;

    /* The program's own numbers at 60 Hz, as the loaded one's are (pal60.c). They stay in it. */
    if (first) {
        s_entered_before |= (uint64_t)1 << level;
        rac3_pal60_program(level);
    }

    for (size_t i = 0; i < sizeof k_level_words / sizeof k_level_words[0]; ++i) {
        /* A word of this level's. */
        if (k_level_words[i].level == level) {
            GREF(uint32_t, k_level_words[i].at) = k_level_words[i].value;
        }
    }

    set_places(level, first);
    set_middle(level);
    set_sounds(level);
    enter_interfaces(level);
    relink_poses();
    relink_layers(layers);
    relink_lights();
    const gaddr foreign_layers = OPENRAC_LDATA(1, L1_ANIMATION_LAYERS);
    uint32_t draws[DRAW_LISTS];

    read_draw_counts(draws);
    const uint32_t deaths = GREF(uint32_t, OPENRAC_LDATA(1, L1_DEATH_COUNT));

    for (int k = 0; k < count; ++k) {
        run_call(&calls[k]);
    }

    leave_draws(draws);
    leave_deaths(deaths);
    leave_interfaces();

    if (vehicle) {
        move_hero_parts(there, aside);
        GREF(uint8_t, OPENRAC_LDATA(1, L1_HEALTH_HUD)) = has_hud;
    }

    openrac_guest_foreign_leave();
    s_running = -1;
    openrac_game_restore_overlay(loaded);

    if (vehicle) {
        move_hero_parts(aside, here);

        /* As the damage code of the two that drive asks for each frame; the turret has a HUD of its own
         * (ride_hud.c). */
        if (GREF(uint32_t, HERO_STATE) == HERO_RIDES
            && GREF(int16_t, GREF(gaddr, HERO_VEHICLE) + MOBY_OCLASS) != CLASS_TURRET) {
            func_L01_0047B388(VEHICLE_HEALTH_SHOWN);
        }
    }

    relink_poses();
    relink_layers(foreign_layers);
    relink_lights();
    relink_arcs();
    return 1;
}

/* What rac3_foreign_visit runs. */
static void (*s_visit)(gaddr moby);

static void run_visit(gaddr moby) {
    s_visit(moby);
}

int rac3_foreign_visit(gaddr moby, void (*work)(gaddr moby)) {
    const Foreign* f = moby_class(moby);
    const Call call = {VISIT, moby, 0};

    if (f == NULL || s_loads != rac3_program_loads() || s_running >= 0) {
        return 0;
    }

    s_visit = work;
    return run_foreign(f->level, &call, 1);
}

gaddr rac3_foreign_updating(void) {
    return s_running >= 0 ? s_updating : 0;
}

/* Returns the stand-in at `address`, or NULL when it is none that can run. */
static const Later* later_at(gaddr address) {
    const uint32_t k = (address - LATER_BASE) / 16u;

    return address >= LATER_BASE && k < (uint32_t)s_later_count ? &s_later[k] : NULL;
}

/* Adds to `calls` the draw callbacks that the engine runs next after its stand-in `k` with
 * `argument`, those of the same level's program, and marks them as run. Returns how many calls
 * there are, that one the first. */
static int gather_draws(int k, gaddr argument, Call calls[CALLS_MAX]) {
    int count = 1;

    for (size_t i = 0; i < DRAW_LISTS; ++i) {
        const uint32_t held = GREF(uint32_t, OPENRAC_LDATA(1, k_draw_lists[i].count));
        const uint32_t size = held < k_draw_lists[i].room ? held : k_draw_lists[i].room;
        const gaddr functions = OPENRAC_LDATA(1, k_draw_lists[i].functions);
        const gaddr arguments = OPENRAC_LDATA(1, k_draw_lists[i].arguments);
        uint32_t at = 0;

        /* Its place in the list, when it is the list that runs. */
        while (at < size
               && (GREF(uint32_t, functions + at * 4u) != LATER_BASE + (gaddr)k * 16u
                   || GREF(uint32_t, arguments + at * 4u) != argument)) {
            ++at;
        }

        /* Another list's. */
        if (at == size) {
            continue;
        }

        GREF(uint32_t, functions + at * 4u) = DRAW_DONE;

        for (++at; at < size && count < CALLS_MAX; ++at) {
            const Later* next = later_at(GREF(uint32_t, functions + at * 4u));

            /* The loaded level's own, or another level's. */
            if (next == NULL || next->level != s_later[k].level) {
                break;
            }

            calls[count++] = (Call){next->function, GREF(uint32_t, arguments + at * 4u), 0};
            GREF(uint32_t, functions + at * 4u) = DRAW_DONE;
        }

        break;
    }

    return count;
}

/* A stand-in's call: its function, in its own level's program. */
static void run_later(int k, gaddr argument) {
    Call calls[CALLS_MAX];

    /* A stand-in of a program gone (a level loaded since) runs nothing. */
    if (k >= s_later_count || s_loads != rac3_program_loads()) {
        return;
    }

    calls[0] = (Call){s_later[k].function, argument, 0};
    run_foreign(s_later[k].level, calls, s_running < 0 ? gather_draws(k, argument, calls) : 1);
}

/* ---- Its sounds ---- */

/* openrac_game_level_part's `take` for a sound bank: loads it, its handle to `user`. */
static void load_bank(void* user, const uint8_t* bytes, size_t size) {
    *(uint32_t*)user = openrac_sound_load_bank(bytes, size);
}

/* Returns level `level`'s bank `bank` (0 its own, 1 to 3 its chunks') as a sound's row names it: its
 * place in SOUND_BANKS, though it is past the game's own. Loads it the first time. */
static int32_t bank_place(int level, uint32_t bank) {
    if (s_banks == 0) {
        s_banks = openrac_guest_static(LEVELS * BANKS_OF_LEVEL * 4u);
    }

    const gaddr at = s_banks + ((uint32_t)level * BANKS_OF_LEVEL + bank) * 4u;

    if (GREF(uint32_t, at) == 0) {
        uint32_t handle = 0;

        openrac_game_level_part(
            level, OPENRAC_LEVEL_PART_SOUND_BANK + (int)bank, load_bank, &handle
        );
        GREF(uint32_t, at) = handle != 0 ? handle : 0xFFFFFFFFu;
    }

    return ((int32_t)at - (int32_t)SOUND_BANKS) / 4;
}

/* Unloads the banks of the levels imported from. */
static void unload_banks(void) {
    for (uint32_t k = 0; s_banks != 0 && k < LEVELS * BANKS_OF_LEVEL; ++k) {
        const uint32_t handle = GREF(uint32_t, s_banks + k * 4u);

        if (handle != 0 && handle != 0xFFFFFFFFu) {
            openrac_sound_unload_bank(handle);
        }

        GREF(uint32_t, s_banks + k * 4u) = 0;
    }
}

/* Copies the sounds level `level`'s code plays by number, as its loader does (level_load_core). */
static void import_sounds(int level, const LevelClasses* l) {
    const uint32_t block = word_of(l->index, l->index_size, INDEX_SOUNDS);
    const int rows = half_of(l->index, l->index_size, block);
    const int count = half_of(l->index, l->index_size, block + 2u);
    const int numbers = half_of(l->index, l->index_size, block + 4u);
    const int numbered = half_of(l->index, l->index_size, block + 6u);
    const uint32_t size = count > 0 ? (uint32_t)count * SOUND_ROW : 0;

    /* Copied already, none, or no room. */
    if (s_sounds[level].rows != 0 || block == 0 || size == 0 || block + rows + size > l->index_size
        || size > BLOBS + BLOBS_SIZE - s_blobs_end) {
        return;
    }

    const gaddr at = s_blobs_end;

    memcpy(G(at), l->index + block + rows, size);
    s_blobs_end = (at + size + 63u) & ~63u;
    s_sounds[level].rows = at;
    s_sounds[level].count = (uint32_t)count;

    for (uint32_t row = at; row < at + size; row += SOUND_ROW) {
        const int k = GREF(int16_t, row + SOUND_NUMBER);

        GREF(int16_t, row + SOUND_NUMBER) =
            k >= 0 && k < numbered
                ? (int16_t)half_of(l->index, l->index_size, block + numbers + (uint32_t)k * 4u)
                : -1;
        GREF(int32_t, row + SOUND_BANK) = bank_place(level, 0);
    }
}

/* Numbers the sounds of the class of row `row` of level `level`'s table, its data at `data`. */
static void number_sounds(int level, const LevelClasses* l, int row, gaddr data) {
    const uint32_t block = word_of(l->index, l->index_size, INDEX_SOUNDS);
    const int span = half_of(l->index, l->index_size, block + 8u + (uint32_t)row * 4u);
    const uint32_t bank = word_of(l->index, l->index_size, block + span) + 1u;
    const gaddr sounds = GREF(uint32_t, data + CLASS_SOUND_TABLE);
    const uint32_t count = sounds != 0 ? GREF(uint8_t, data + CLASS_SOUNDS) : 0;
    const int known = block != 0 && bank < BANKS_OF_LEVEL;

    for (uint32_t k = 0; k < count; ++k) {
        const gaddr at = sounds + k * SOUND_ROW;

        /* A class whose bank cannot be told is silent. */
        GREF(int16_t, at + SOUND_NUMBER) =
            known ? (int16_t)half_of(l->index, l->index_size, block + span + 4u + k * 4u) : -1;
        GREF(int32_t, at + SOUND_BANK) = known ? bank_place(level, bank) : 0;
    }
}

/* ---- The classes ---- */

/* Forgets what was imported into the program before the one loaded. */
static void forget_old_program(void) {
    /* The same program still runs. */
    if (s_loads == rac3_program_loads()) {
        return;
    }

    s_loads = rac3_program_loads();
    s_foreign_count = 0;
    s_later_count = 0;
    s_done_count = 0;
    s_sides_taken = 0;
    s_damage_given = 0;
    s_fight_all_given = 0;
    memset(s_fight_all, 0, sizeof s_fight_all);
    s_hero_owed = 0.0f;
    memset(s_damage, 0, sizeof s_damage);
    memset(s_damage_done, 0, sizeof s_damage_done);
    s_blobs_end = BLOBS;
    s_entered_before = 0;
    s_left_at_home = 0;
    s_home.level = 0;
    s_running = -1;
    memset(s_settings_moby, 0, sizeof s_settings_moby);
    memset(s_moby_level, 0, sizeof s_moby_level);
    memset(s_moby_maker, 0, sizeof s_moby_maker);
    memset(s_effects, 0, sizeof s_effects);
    memset(s_sounds, 0, sizeof s_sounds);
    unload_banks();
    s_sprite_count = 0;
    s_sprites_from = 0;
    openrac_guest_forget_foreign();

    /* Leaving multiplayer drops every function registered, and starts another program. */
    register_stand_ins();
    s_plain_interface = plain_interface(openrac_game_loaded_overlay());
}

/* Returns nonzero while the loaded level's tables still have class `f` as it was registered: a
 * level that starts over registers its own classes again, and the imported ones are gone. */
static int still_registered(const Foreign* f) {
    const uint32_t slot =
        GREF(uint8_t, OPENRAC_LDATA(1, L1_SLOT_BY_CLASS) + (gaddr)(unsigned)f->oclass);

    /* The loaded level's own class is always there, and one that is out is not missed. */
    if (f->native || f->out) {
        return 1;
    }

    /* Its number names its slot. */
    if (slot != f->slot) {
        return 0;
    }

    const gaddr updates =
        OPENRAC_LDATA(1, f->modelless ? L1_MODELLESS_UPDATES : L1_CLASS_UPDATES);

    return f->update == 0 || GREF(uint32_t, updates + slot * 4u) == FOREIGN_UPDATE;
}

/* Returns the imported class `oclass`, of the first level it came from, or NULL. */
static Foreign* find_class(int oclass) {
    for (int k = 0; k < s_foreign_count; ++k) {
        /* The class. */
        if (s_foreign[k].oclass == oclass) {
            return &s_foreign[k];
        }
    }

    return NULL;
}

/* Returns the imported class `oclass` as level `level` has it, or NULL. */
static Foreign* find_class_of(int oclass, int level) {
    for (int k = 0; k < s_foreign_count; ++k) {
        /* The class, of that level. */
        if (s_foreign[k].oclass == oclass && s_foreign[k].level == level) {
            return &s_foreign[k];
        }
    }

    return NULL;
}

/* Returns where s_moby_level notes `moby`, NULL when it is past the end. */
static uint8_t* moby_level(gaddr moby) {
    const gaddr first = GREF(gaddr, OPENRAC_LDATA(1, L1_MOBYS));
    const uint32_t k = (moby - first) / MOBY_SIZE;

    return moby >= first && k < MOBYS_NOTED ? &s_moby_level[k] : NULL;
}

/* Returns the imported class of `moby`, of the level it came from, or NULL. */
static Foreign* moby_class(gaddr moby) {
    const int oclass = GREF(int16_t, moby + MOBY_OCLASS);
    const uint8_t* level = moby_level(moby);
    Foreign* f = level != NULL && *level != 0 ? find_class_of(oclass, *level - 1) : NULL;

    return f != NULL ? f : find_class(oclass);
}

/* Finds class `f`'s update and interface row in its own level's program. Returns 0 when the
 * level's program has no such class. */
static int find_update(Foreign* f) {
    const int row = level_row(f->level);

    /* The table's rows, until -1. */
    for (uint32_t i = 0; row >= 0 && i < 1024u; ++i) {
        const gaddr at = k_levels[row].classes + i * 12u;
        const int32_t key = (int32_t)openrac_guest_level_word(f->level, at);

        /* The table's end. */
        if (key == -1) {
            break;
        }

        /* The class's row. */
        if (key == f->oclass) {
            const gaddr own = openrac_guest_level_word(f->level, at + 8u);

            f->update = openrac_guest_level_word(f->level, at + 4u);
            f->interface = (uint8_t)((own - k_levels[row].interfaces) / INTERFACE_SIZE);
            return 1;
        }
    }

    return 0;
}

/* Whether a moby is of the imported class `f`, or looks like one. */
static int in_use(const Foreign* f) {
    const gaddr end = GREF(gaddr, OPENRAC_LDATA(1, L1_MOBYS_END));

    for (gaddr m = GREF(gaddr, OPENRAC_LDATA(1, L1_MOBYS)); m != 0 && m < end; m += MOBY_SIZE) {
        if (GREF(uint8_t, m + MOBY_STATE) < STATE_DEAD
            && (GREF(int16_t, m + MOBY_OCLASS) == f->oclass
                || (f->data != 0 && GREF(gaddr, m + MOBY_CLASS_DATA) == f->data))) {
            return 1;
        }
    }

    return 0;
}

/* The classes last asked for keep their slots: a moby is about to be made of them. */
#define ASKED_LATELY 8u

/* Takes the slot of the imported class that was not asked for the longest and that no moby is of.
 * Returns its slot, NO_SLOT when there is none. */
static uint32_t take_slot(int modelless) {
    const Foreign* oldest = NULL;

    for (int k = 0; k < s_foreign_count; ++k) {
        const Foreign* f = &s_foreign[k];

        if (!f->native && !f->out && f->modelless == modelless && s_asked - f->asked >= ASKED_LATELY
            && (oldest == NULL || f->asked < oldest->asked) && !in_use(f)) {
            oldest = f;
        }
    }

    if (oldest == NULL) {
        return NO_SLOT;
    }

    const int oclass = oldest->oclass;

    GREF(uint8_t, OPENRAC_LDATA(1, L1_SLOT_BY_CLASS) + (gaddr)(unsigned)oclass) = NO_SLOT;

    /* It may have come from several levels. */
    for (int k = 0; k < s_foreign_count; ++k) {
        if (s_foreign[k].oclass == oclass) {
            s_foreign[k].out = 1;
        }
    }

    return oldest->slot;
}

/* Registers class `f` in the tables of the program running, after its own classes or in the place
 * of one no longer used, with row `row` of its level's classes `l` (-1: a class with no data).
 * Returns 0 when there is no room. */
static int register_class(Foreign* f, const LevelClasses* l, int row) {
    static gaddr texture_map;
    const uint8_t* data = row >= 0 ? l->data[row] : NULL;
    const uint32_t size = data != NULL ? l->data_size[row] : 0;
    const gaddr count = OPENRAC_LDATA(1, data != NULL ? L1_CLASS_COUNT : L1_MODELLESS_COUNT);

    const uint32_t registered = GREF(uint32_t, count);

    /* The port's memory is full; or a class the game takes away again is on top of the level's own
     * (a menu's), and would take this one's slot with it. */
    if ((f->data == 0 && size > BLOBS + BLOBS_SIZE - s_blobs_end)
        || GREF(uint32_t, OPENRAC_LDATA(1, L1_TEMPORARY_CLASSES)) != 0) {
        return 0;
    }

    f->slot = registered;

    /* The slots are full: one that an imported class needs no longer. */
    if (registered >= (data != NULL ? CLASS_SLOTS - 8u : MODELLESS_SLOTS)) {
        f->slot = take_slot(data == NULL);

        if (f->slot == NO_SLOT) {
            return 0;
        }

        GREF(uint32_t, count) = f->slot;
    }

    /* All of a class's textures are texture 0: the port draws the class's own model. */
    if (texture_map == 0) {
        texture_map = openrac_guest_static(256);
        memset(G(texture_map), 0, 256);
    }

    gaddr at = 0;

    /* moby_class_register moves the pointers in the data in place, so each class has its copy. */
    if (data != NULL) {
        /* One that had a slot before has its place there. */
        at = f->data != 0 ? f->data : s_blobs_end;
        memcpy(G(at), data, size);

        if (f->data == 0) {
            s_blobs_end = (at + size + 63u) & ~63u;
        }
    }

    f->data = at;
    f->out = 0;
    f->modelless = data == NULL;
    func_L01_00427110(at, 0, texture_map, f->oclass);

    /* The next takes the next free one, whatever slot this one was given. */
    if (f->slot != registered) {
        GREF(uint32_t, count) = registered;
    }

    /* Its update is the stand-in's, and its interface one the loaded level's code can use. */
    GREF(uint32_t,
         OPENRAC_LDATA(1, f->modelless ? L1_MODELLESS_UPDATES : L1_CLASS_UPDATES) + f->slot * 4u) =
        f->update != 0 ? FOREIGN_UPDATE : 0;
    GREF(uint8_t,
         OPENRAC_LDATA(1, f->modelless ? L1_MODELLESS_INTERFACES : L1_CLASS_INTERFACES) + f->slot) =
        s_running >= 0 ? f->interface : s_plain_interface;

    /* Its textures are not in the GS memory, and its sounds are in its level's bank. */
    if (!f->modelless) {
        GREF(uint32_t, OPENRAC_LDATA(1, L1_TEXTURE_PLACES) + f->slot * 4u) = 0xFFFC0000u;
        number_sounds(f->level, l, row, at);
    }

    return 1;
}

/* ---- Its effects' pictures ---- */

/* Copies a picture of `pixels_size` pixels, a byte each, and its palette from level `l`'s core data
 * to the port's memory: the palette, then the pixels. Returns its address, 0 when it is not there
 * or there is no room. */
static gaddr
copy_picture(const LevelClasses* l, uint32_t palette, uint32_t pixels, uint32_t pixels_size) {
    const uint32_t from_palette = palette - l->pictures_at, from_pixels = pixels - l->pictures_at;

    /* Not in what is kept of the level, or no room. */
    if (l->pictures == NULL || pixels_size == 0 || l->pictures_size < PALETTE_SIZE
        || pixels_size > l->pictures_size || from_palette > l->pictures_size - PALETTE_SIZE
        || from_pixels > l->pictures_size - pixels_size
        || PALETTE_SIZE + pixels_size > BLOBS + BLOBS_SIZE - s_blobs_end) {
        return 0;
    }

    const gaddr at = s_blobs_end;

    memcpy(G(at), l->pictures + from_palette, PALETTE_SIZE);
    memcpy(G(at + PALETTE_SIZE), l->pictures + from_pixels, pixels_size);
    s_blobs_end = (at + PALETTE_SIZE + pixels_size + 63u) & ~63u;
    return at;
}

int rac3_foreign_effect_image(int n, openrac_game_ui_image* out) {
    const int own = n - EFFECTS_SHARED;

    /* The loaded level's code, or a texture every level has. */
    if (s_running < 0 || own < 0 || own >= EFFECTS_OWN) {
        return 0;
    }

    const LevelClasses* l = level_classes(s_running);

    /* Not one of the level's. */
    if (l == NULL || (uint32_t)n >= word_of(l->index, l->index_size, INDEX_EFFECTS)) {
        return 0;
    }

    const uint32_t bank = word_of(l->index, l->index_size, INDEX_EFFECT_BANK);
    const uint32_t row =
        word_of(l->index, l->index_size, INDEX_EFFECTS + 4u) + (uint32_t)n * 16u;
    const uint32_t width = word_of(l->index, l->index_size, row + 8u) & 0xFFFFu;
    const uint32_t height = word_of(l->index, l->index_size, row + 12u) & 0xFFFFu;
    gaddr* copy = &s_effects[s_running][own];

    /* Drawn for the first time. */
    if (*copy == 0) {
        *copy = copy_picture(
            l,
            bank + word_of(l->index, l->index_size, row),
            bank + word_of(l->index, l->index_size, row + 4u),
            width * height
        );
    }

    /* It cannot be had. */
    if (*copy == 0) {
        return 0;
    }

    memset(out, 0, sizeof *out);
    out->palette = *copy;
    out->pixels = *copy + PALETTE_SIZE;
    out->width = (uint16_t)width;
    out->height = (uint16_t)height;
    out->bits = 8;
    out->swizzled = 1;
    return 1;
}

int rac3_foreign_particle_texture(int n, uint32_t* pixels, uint32_t* palette, int* log2_side) {
    const int k = n - SPRITES_FIRST;

    /* The loaded level's, or one of a program gone. */
    if (k < 0 || k >= s_sprite_count || s_loads != rac3_program_loads()) {
        return 0;
    }

    *palette = s_sprites[k].palette;
    *pixels = s_sprites[k].palette + PALETTE_SIZE;
    *log2_side = s_sprites[k].log2_side;
    return 1;
}

/* Copies sprite `number` of level `l` and returns the number a particle's record can name it by, 0
 * (the loaded level's first) when it cannot be had. */
static uint8_t import_sprite(const LevelClasses* l, uint8_t number) {
    const uint32_t bank = word_of(l->index, l->index_size, INDEX_SPRITE_BANK);
    const uint32_t row = word_of(l->index, l->index_size, INDEX_SPRITES + 4u) + number * 16u;
    const uint32_t side = word_of(l->index, l->index_size, row + 12u);
    int log2_side = 0;

    while (log2_side < 8 && (1u << log2_side) < side) {
        ++log2_side;
    }

    /* Not one of the level's, or no number left. */
    if (number >= word_of(l->index, l->index_size, INDEX_SPRITES) || (1u << log2_side) != side
        || s_sprite_count == SPRITES_MAX) {
        return 0;
    }

    const gaddr at = copy_picture(
        l,
        bank + word_of(l->index, l->index_size, row),
        bank + word_of(l->index, l->index_size, row + 8u),
        side * side
    );

    /* No room. */
    if (at == 0) {
        return 0;
    }

    s_sprites[s_sprite_count].palette = at;
    s_sprites[s_sprite_count].log2_side = log2_side;
    return (uint8_t)(SPRITES_FIRST + s_sprite_count++);
}

/* Gives the particle types the loaded level has no sprites for those of level `level`: its mobys'
 * code makes such particles. A type both have is the loaded level's. */
static void import_sprites(int level, const LevelClasses* l) {
    const uint32_t block = word_of(l->index, l->index_size, INDEX_PARTICLE_TYPES);
    const uint32_t end = word_of(l->index, l->index_size, block + 12u);
    const gaddr lists = OPENRAC_LDATA(1, L1_PARTICLE_SPRITES);

    /* Once a level, and in the loaded one's own tables. */
    if (s_running >= 0 || ((s_sprites_from >> level) & 1u) != 0
        || word_of(l->index, l->index_size, block) != PARTICLE_TYPES) {
        return;
    }

    s_sprites_from |= (uint64_t)1 << level;

    for (uint32_t type = 0; type < PARTICLE_TYPES; ++type) {
        const uint32_t at = word_of(l->index, l->index_size, block + 16u + type * 4u);
        uint32_t next = end;

        /* The loaded level has it, or this one does not. */
        if (GREF(gaddr, lists + type * 4u) != 0 || at == 0) {
            continue;
        }

        /* Its list ends where the nearest after it starts. */
        for (uint32_t k = 0; k < PARTICLE_TYPES; ++k) {
            const uint32_t other = word_of(l->index, l->index_size, block + 16u + k * 4u);

            next = other > at && (other < next || next <= at) ? other : next;
        }

        const uint32_t count = next > at && next - at <= 64u ? next - at : 1u;

        /* No room for the list, or not in the index. */
        if (block + at + count > l->index_size || count > BLOBS + BLOBS_SIZE - s_blobs_end) {
            continue;
        }

        const gaddr list = s_blobs_end;

        s_blobs_end = (list + count + 63u) & ~63u;

        for (uint32_t k = 0; k < count; ++k) {
            GREF(uint8_t, list + k) = import_sprite(l, l->index[block + at + k]);
        }

        GREF(gaddr, lists + type * 4u) = list;
    }
}

/* Gives the imported class `oclass` a slot again when another has had it. Returns 0 when there is
 * none. */
static int bring_back(int oclass) {
    Foreign* first = find_class(oclass);

    if (first == NULL || !first->out) {
        return 1;
    }

    /* Its data is that of the level it came from first. */
    const LevelClasses* l = level_classes(first->level);

    if (l == NULL || !register_class(first, l, class_row(l, oclass))) {
        return 0;
    }

    for (int k = 0; k < s_foreign_count; ++k) {
        Foreign* f = &s_foreign[k];

        if (f->oclass != oclass) {
            continue;
        }

        f->slot = first->slot;
        f->data = first->data;
        f->out = 0;

        /* The first may have none, and another level's one. */
        if (f->update != 0) {
            GREF(
                uint32_t,
                OPENRAC_LDATA(1, f->modelless ? L1_MODELLESS_UPDATES : L1_CLASS_UPDATES)
                    + f->slot * 4u
            ) = FOREIGN_UPDATE;
        }
    }

    return 1;
}

/* Imports class `oclass` of level `level`, or returns it when it is there. NULL when the level does
 * not have it or there is no room for it. */
static Foreign* import_class(int oclass, int level) {
    ++s_asked;

    if (!bring_back(oclass)) {
        return NULL;
    }

    /* Those of the same number share a slot. */
    for (int k = 0; k < s_foreign_count; ++k) {
        if (s_foreign[k].oclass == oclass) {
            s_foreign[k].asked = s_asked;
        }
    }

    Foreign* known = find_class_of(oclass, level);

    /* Imported before. */
    if (known != NULL) {
        return known;
    }

    known = find_class(oclass);

    const LevelClasses* l = level_classes(level);

    /* No such class or level, or no room to note it. */
    if (oclass <= 0 || (unsigned)oclass >= CLASS_NUMBERS || l == NULL
        || s_foreign_count == FOREIGN_MAX) {
        return NULL;
    }

    import_sprites(level, l);
    import_sounds(level, l);

    Foreign f = {.oclass = oclass, .level = level, .settings = -1, .asked = s_asked};
    const int row = class_row(l, oclass);
    const int listed = find_update(&f);

    /* The level's program does not run it and its core does not load it. */
    if (row < 0 && !listed) {
        return NULL;
    }

    const uint32_t slot =
        GREF(uint8_t, OPENRAC_LDATA(1, L1_SLOT_BY_CLASS) + (gaddr)(unsigned)oclass);

    /* A class another level gave has its slot, and its data: only the update and the settings are
     * this level's. */
    if (known != NULL) {
        f.native = known->native;
        f.modelless = known->modelless;
        f.slot = known->slot;
        f.data = known->data;

        if (!f.native && f.update != 0) {
            GREF(
                uint32_t,
                OPENRAC_LDATA(1, f.modelless ? L1_MODELLESS_UPDATES : L1_CLASS_UPDATES)
                    + f.slot * 4u
            ) = FOREIGN_UPDATE;
        }

        find_settings(&f, l);
        s_foreign[s_foreign_count] = f;
        return &s_foreign[s_foreign_count++];
    }

    f.native = slot != NO_SLOT;

    /* A class the loaded level has runs as its own; another is registered. */
    if (!f.native && !register_class(&f, l, row)) {
        /* An enemy may ask for the same look every frame. */
        static int said;

        if (said != oclass) {
            said = oclass;
            say(&f,
                "is left out: every class slot has a class in use, or the port's memory is full");
        }

        return NULL;
    }

    find_settings(&f, l);
    s_foreign[s_foreign_count] = f;
    openrac_game_class_imported(oclass, level);
    return &s_foreign[s_foreign_count++];
}

/* Gives the moby of s_done[k] its update back. */
static void give_back(int k) {
    const gaddr moby = s_done[k].moby;

    /* One deleted since, whose slot another has, is that one's. */
    if (GREF(uint32_t, moby + MOBY_UPDATE) == UPDATE_DONE) {
        GREF(uint32_t, moby + MOBY_UPDATE) = s_done[k].update;

        if (s_done[k].animated) {
            GREF(uint16_t, moby + MOBY_MODE) &= (uint16_t)~MODE_STILL;
        }
    }
}

/* The game comes to a moby that ran already (UPDATE_DONE). */
static void update_done(gaddr moby) {
    for (int k = 0; k < s_done_count; ++k) {
        if (s_done[k].moby == moby) {
            give_back(k);
        }
    }
}

/* A draw callback that ran already (DRAW_DONE). */
static void draw_done(gaddr argument) {
    (void)argument;
}

/* Adds to `calls` the updates the game runs next after `moby`'s, those of the same level's imported
 * classes, and returns how many calls there are, `moby`'s the first. The game animates each moby
 * before its update (func_L01_0045E5C0): that is done here for them. */
static int gather_updates(gaddr moby, int level, Call calls[CALLS_MAX]) {
    int count = 1;

    for (gaddr next = GREF(gaddr, moby + MOBY_NEXT); next != 0 && count < CALLS_MAX;
         next = GREF(gaddr, next + MOBY_NEXT)) {
        const Foreign* f = moby_class(next);

        /* Not one of them: the run ends. */
        if (GREF(int8_t, next + MOBY_STATE) < 0 || f == NULL || f->update == 0 || f->level != level
            || GREF(uint32_t, next + MOBY_UPDATE) != FOREIGN_UPDATE
            || (GREF(uint16_t, next + MOBY_MODE) & MODE_NO_UPDATE) != 0) {
            break;
        }

        if ((GREF(uint16_t, next + MOBY_MODE) & MODE_STILL) == 0) {
            func_L01_0043BAB8(next);
        }

        calls[count++] = (Call){f->update, next, 1};
    }

    return count;
}

/* The update of every imported class: its own, in its own level's program. */
static void foreign_update(gaddr moby) {
    Foreign* f = moby_class(moby);
    Call calls[CALLS_MAX];

    /* A moby left from a program gone, or a class with no update. */
    if (f == NULL || f->update == 0 || s_loads != rac3_program_loads()) {
        return;
    }

    calls[0] = (Call){f->update, moby, 1};

    /* Run from another's update: alone. */
    if (s_running >= 0) {
        run_foreign(f->level, calls, 1);
        return;
    }

    /* Any the game did not come to. */
    for (int k = 0; k < s_done_count; ++k) {
        give_back(k);
    }

    s_done_count = 0;
    const int count = gather_updates(moby, f->level, calls);

    /* A level whose program cannot be swapped in leaves the class still. */
    if (!run_foreign(f->level, calls, count)) {
        say(f, "does not run: its level's program is missing or too big");
        return;
    }

    for (int k = 0; k < count; ++k) {
        if (GREF(int8_t, calls[k].argument + MOBY_STATE) >= 0 && back_in_pool(calls[k].argument)) {
            func_L01_00439300(calls[k].argument);
        }
    }

    /* The game comes to the others next, and is to leave them. */
    for (int k = 1; k < count; ++k) {
        const gaddr at = calls[k].argument;
        const uint16_t mode = GREF(uint16_t, at + MOBY_MODE);

        if (GREF(int8_t, at + MOBY_STATE) < 0) {
            continue;
        }

        s_done[s_done_count].moby = at;
        s_done[s_done_count].update = GREF(uint32_t, at + MOBY_UPDATE);
        s_done[s_done_count++].animated = (mode & MODE_STILL) == 0;
        GREF(uint32_t, at + MOBY_UPDATE) = UPDATE_DONE;
        GREF(uint16_t, at + MOBY_MODE) = (uint16_t)(mode | MODE_STILL);
    }
}

/* moby_init, the levels' copy. The foreign code makes a class the loaded level does not have (its
 * shot): the class is imported first. One that cannot be is made as a class with no data and no
 * update, a dead moby. */
void func_L01_00439058(gaddr moby, int oclass) {
    uint8_t* level = moby_level(moby);

    /* Whose it is, whatever moby had its place before. */
    if (level != NULL) {
        *level = (uint8_t)(s_running + 1);
        s_moby_maker[level - s_moby_level] = s_updating;
    }

    /* The game's own mobys, in every level that imports nothing. */
    if (s_running < 0 || (unsigned)oclass >= CLASS_NUMBERS) {
        func_L01_00439058__game(moby, oclass);
        return;
    }

    const gaddr slot = OPENRAC_LDATA(1, L1_SLOT_BY_CLASS) + (gaddr)(unsigned)oclass;

    /* The mobys made, for leave_update. */
    if (s_made_count < (int)(sizeof s_made / sizeof s_made[0])) {
        s_made[s_made_count++] = moby;
    } else {
        static int said;

        if (!said) {
            said = 1;
            openrac_game_warn("an imported moby made more mobys in one update than are looked after");
        }
    }

    const Foreign* known = find_class(oclass);

    /* A class not here yet, or one another level gave: as the level that makes it has it. */
    if (GREF(uint8_t, slot) == NO_SLOT || (known != NULL && !known->native)) {
        import_class(oclass, s_running);
    }

    /* A class the loaded level has, or one imported. */
    if (GREF(uint8_t, slot) != NO_SLOT) {
        func_L01_00439058__game(moby, oclass);
        return;
    }

    const gaddr update = OPENRAC_LDATA(1, L1_MODELLESS_UPDATES) + NO_SLOT * 4u;
    const uint32_t was = GREF(uint32_t, update);

    GREF(uint32_t, update) = 0;
    func_L01_00439058__game(moby, oclass);
    GREF(uint32_t, update) = was;

    /* The game sorts the mobys by slot each frame, into lists it empties for the slots there are. */
    GREF(uint8_t, moby + MOBY_CLASS_SLOT) = CLASS_SLOTS - 1u;
}

/* particle_alloc, the levels' copy: notes those that call a function or name keys, for
 * leave_particles. */
gaddr func_L01_004618E0(int type) {
    const gaddr particle = func_L01_004618E0__game(type);

    if (s_running >= 0 && particle != 0
        && (type == PARTICLE_CALLBACK_A || type == PARTICLE_CALLBACK_B || type == PARTICLE_KEYFRAMES
            || type == PARTICLE_CUSTOM || type == PARTICLE_CUSTOM_LONG)
        && s_particle_count < (int)(sizeof s_particles / sizeof s_particles[0])) {
        s_particles[s_particle_count++] = particle;
    }

    return particle;
}

/* enemy_find_target, the levels' copy. The range an enemy looks in, and the zone it looks in
 * instead, are its own level's (the room it guards): an imported one looks through the arena, unless it
 * has that level's places. */
int func_L01_00456C98(
    gaddr seeker, int zone, gaddr from, int any_state, int no_hero, int skip_class, int team,
    int zone_line, float radius, float height, float scale, unsigned char line,
    unsigned char no_bonus
) {
    /* A range of 0 looks for nobody: but for one of Annihilation Nation's own (is_pooled), which looks where
     * its controller has it. The one that stands in for that here has no such place. */
    if ((s_running >= 0 ? !s_at_home : s_native_arena)
        && (zone != -1 || radius > 0.0f || is_pooled(GREF(int16_t, seeker + MOBY_OCLASS)))) {
        zone = -1;
        radius = radius > s_sight ? radius : s_sight;
        height = height > s_sight ? height : s_sight;
    }

    /* Whoever is nearest, on any side: for as long as this looks, all are on the one that is looked for.
     * The hero is left out while another is nearer, and stands where he does (stand_in_for_hero). */
    if (fights_all(seeker)) {
        const uint32_t slot = table_place(seeker);
        const gaddr sides = OPENRAC_LDATA(1, L1_ROSTER_SIDES), prey = s_fight_all[slot].prey;
        int32_t was[ROSTER];

        s_fight_all[slot].finds = 1;

        if (zone != -1 || radius > 0.0f) {
            zone = -1;
            radius = radius > SIGHT_OF_ALL ? radius : SIGHT_OF_ALL;
            height = height > SIGHT_OF_ALL ? height : SIGHT_OF_ALL;
        }

        memcpy(was, G(sides), sizeof was);

        for (uint32_t k = 0; k < ROSTER; ++k) {
            GREF(int32_t, sides + k * 4u) = ENEMIES_LOOK_FOR;
        }

        const int found = func_L01_00456C98__game(
            seeker,
            zone,
            from,
            any_state,
            prey != 0 && prey != GREF(gaddr, HERO_MOBY) && !s_stands_in,
            0,
            ENEMIES_LOOK_FOR,
            zone_line,
            radius,
            height,
            scale,
            line,
            no_bonus
        );

        memcpy(G(sides), was, sizeof was);
        return found;
    }

    const uint32_t own = settings_place(seeker);
    /* The loaded level's own classes only where the hero is nobody to them, or a friend. */
    const uint32_t place =
        s_running >= 0
                || (own < SETTINGS_SLOTS
                    && (s_settings_no_hero[own] || s_settings_side[own] == SIDE_HEROS))
            ? own
            : SETTINGS_SLOTS;

    /* A friend of the hero's at home looks for the enemies' side: here it is asked to be on it, and
     * looks for whom enemies do. */
    if (place < SETTINGS_SLOTS && s_settings_side[place] == SIDE_ENEMIES) {
        s_settings_finds[place] = 1;
        no_hero = s_settings_no_hero[place] && !s_stands_in;
        team = ENEMIES_LOOK_FOR;
    }

    /* And the other way round. The nearest of them may stand where the hero does (run_call), and is
     * then found as the hero is. */
    if (place < SETTINGS_SLOTS && s_settings_side[place] == SIDE_HEROS) {
        no_hero = !s_stands_in && !s_settings_follows[place];
        team = s_settings_follows[place] ? 0 : HEROS_LOOK_FOR;
        /* What it goes after then may be behind a wall. */
        line = s_settings_follows[place] ? 0 : line;
        zone_line = s_settings_follows[place] ? 0 : zone_line;
    }

    /* Its own kind may be on the other side. */
    if ((s_running >= 0 || place < SETTINGS_SLOTS) && team != 0) {
        skip_class = 0;
    }

    return func_L01_00456C98__game(
        seeker, zone, from, any_state, no_hero, skip_class, team, zone_line, radius, height, scale,
        line, no_bonus
    );
}

/* enemy_infection_update, the levels' copy. The Infector turns an enemy on the others for a while,
 * and their code knows it: whom it looks for, and whom its attacks hurt. One a mod put on the hero's
 * side is so from the start, for good and in good health: it does not smoke, nor does it die of it. */
int func_L01_00452860(gaddr moby, gaddr record, gaddr target) {
    const uint32_t place = moby != 0 ? settings_place(moby) : SETTINGS_SLOTS;

    if (place == SETTINGS_SLOTS || s_settings_side[place] != SIDE_HEROS || record == 0) {
        return func_L01_00452860__game(moby, record, target);
    }

    GREF(uint8_t, record + RECORD_INFECTED) = 1;
    s_settings_turns[place] = 1;
    return 1;
}

/* enemy_roster_add, the levels' copy: one a mod put on a side is found by those who fight that side. */
void func_L01_00456BD0(gaddr moby, int side) {
    const uint32_t place = moby != 0 ? settings_place(moby) : SETTINGS_SLOTS;

    if (place < SETTINGS_SLOTS && s_settings_side[place] != SIDE_OWN) {
        side = s_settings_side[place] == SIDE_HEROS ? ENEMIES_LOOK_FOR : HEROS_LOOK_FOR;
    }

    /* One that fights everybody is there once: a mod signs up those that do not do it themselves, and
     * there is room for no more than so many. */
    if (moby != 0 && fights_all(moby)) {
        const int32_t count = GREF(int32_t, OPENRAC_LDATA(1, L1_ROSTER_NEXT_COUNT));
        const gaddr mobys = OPENRAC_LDATA(1, L1_ROSTER_NEXT);

        for (int32_t k = 0; k < count && k < ROSTER; ++k) {
            if (GREF(gaddr, mobys + (gaddr)k * 4u) == moby) {
                return;
            }
        }
    }

    func_L01_00456BD0__game(moby, side);
}

/* The side a mod put `moby` on. */
static int side_of(gaddr moby) {
    /* None, or no moby of the level's. */
    if (table_place(moby) == MOBYS_NOTED) {
        return SIDE_OWN;
    }

    const uint32_t place = settings_place(moby);

    return place < SETTINGS_SLOTS ? s_settings_side[place] : SIDE_OWN;
}

/* The side of `moby`, or of who fired it. */
static int side_behind(gaddr moby) {
    int side = side_of(moby);

    for (int k = 1; k < FIRED_BY && side == SIDE_OWN && moby != 0; ++k) {
        moby = fired_by(moby);
        side = side_of(moby);
    }

    return side;
}

/* How many times its own damage a hit by `moby` does: what a mod gave it, or whoever fired it. */
static float damage_times(gaddr moby) {
    for (int k = 0; k < FIRED_BY && table_place(moby) != MOBYS_NOTED; ++k) {
        const uint32_t slot = table_place(moby);

        if (s_damage[slot].given && s_damage[slot].oclass == GREF(int16_t, moby + MOBY_OCLASS)) {
            return s_damage[slot].times;
        }

        moby = fired_by(moby);
    }

    return 1.0f;
}

/* Gives the hit `moby` waits with the damage of the one that made it (openrac_api.moby_damage_set),
 * once. The hero loses whole points, and many hits are of one: what is over is kept for the next. */
static void scale_hit(gaddr moby) {
    const uint32_t at = s_damage_given && moby != 0 ? GREF(uint8_t, moby + MOBY_HIT) : HITS;
    const gaddr hit = OPENRAC_LDATA(1, L1_DAMAGE_QUEUE) + at * HIT_SIZE;

    if (at >= HITS || GREF(gaddr, hit + HIT_VICTIM) != moby) {
        return;
    }

    const gaddr by = GREF(gaddr, hit + HIT_ATTACKER);
    const float own = GREF(float, hit + HIT_DAMAGE);

    if (s_damage_done[at].by == by && s_damage_done[at].victim == moby
        && s_damage_done[at].damage == own) {
        return;
    }

    const float times = damage_times(by);
    float damage = own * times;

    /* Some end themselves with a hit of their own. */
    if (times == 1.0f || by == moby) {
        return;
    }

    if (moby == GREF(gaddr, HERO_MOBY)) {
        const float whole = floorf(damage + s_hero_owed + 0.001f);

        /* A hit that comes while the hero cannot be hit is lost. */
        if (GREF(int16_t, HERO_SAFE) == 0) {
            s_hero_owed += damage - whole;
        }

        damage = whole;
    }

    GREF(float, hit + HIT_DAMAGE) = damage;
    s_damage_done[at].by = by;
    s_damage_done[at].victim = moby;
    s_damage_done[at].damage = damage;
}

/* The hits of the queue that need not be told to a mod (openrac_api.on_moby_hit): it was, or they are its
 * own. And the queue's next place as it was then. */
static uint8_t s_hit_told[HITS];
static uint32_t s_hits_seen;

/* What was written to the queue since is new. */
static void follow_queue(void) {
    const uint32_t next = GREF(uint32_t, OPENRAC_LDATA(1, L1_QUEUE_NEXT)) % HITS;

    for (; s_hits_seen != next; s_hits_seen = (s_hits_seen + 1u) % HITS) {
        s_hit_told[s_hits_seen] = 0;
    }
}

/* Tells the mods of the hit `moby` waits with, once, as it is about to feel it: whatever queued it, all come
 * by here. A mod that takes it back may have posted another in its place, which `moby` feels at once. */
static void tell_hit(gaddr moby) {
    follow_queue();

    const uint32_t at = openrac_game_moby_hit != NULL && moby != 0 ? GREF(uint8_t, moby + MOBY_HIT) : HITS;
    const gaddr hit = OPENRAC_LDATA(1, L1_DAMAGE_QUEUE) + at * HIT_SIZE;

    if (at >= HITS || s_hit_told[at] || GREF(gaddr, hit + HIT_VICTIM) != moby || table_place(moby) == MOBYS_NOTED) {
        return;
    }

    const uint32_t by = table_place(GREF(gaddr, hit + HIT_ATTACKER));
    float position[3], push[3];

    memcpy(position, G(hit), sizeof position);
    memcpy(push, G(hit + 0x10u), sizeof push);
    s_hit_told[at] = 1;
    /* One the mod posts now is not added to it. */
    GREF(uint8_t, moby + MOBY_HIT) = 0xFF;

    if (openrac_game_moby_hit(
            (int32_t)table_place(moby), by == MOBYS_NOTED ? -1 : (int32_t)by,
            GREF(uint32_t, hit + HIT_FLAGS), GREF(float, hit + HIT_DAMAGE), position, push
        ) == 0
        && GREF(uint8_t, moby + MOBY_HIT) == 0xFF) {
        GREF(uint8_t, moby + MOBY_HIT) = (uint8_t)at;
    }
}

/* openrac_game_play's post_hit. */
void rac3_post_hit(
    gaddr victim, gaddr attacker, uint32_t mask, float damage, const float position[3], const float velocity[3]
) {
    GFRAME(vectors, 32);

    for (uint32_t c = 0; c < 4; ++c) {
        GREF(float, vectors + 4u * c) = c < 3 ? position[c] : 1.0f;
        GREF(float, vectors + 0x10u + 4u * c) = c < 3 ? velocity[c] : 0.0f;
    }

    follow_queue();
    /* damage_queue_add. */
    func_L01_00446A70(victim, (int)attacker, (int)mask, vectors, vectors + 0x10u, damage);

    const uint32_t next = GREF(uint32_t, OPENRAC_LDATA(1, L1_QUEUE_NEXT)) % HITS;

    /* A weaker one than what it already waits with took no place. */
    if (next != s_hits_seen) {
        s_hit_told[s_hits_seen] = 1;
        s_hits_seen = next;
    }
}

/* openrac_game_play's moby_damage. */
int32_t rac3_moby_damage(int32_t slot, float times) {
    const gaddr moby = GREF(gaddr, OPENRAC_LDATA(1, L1_MOBYS)) + (gaddr)slot * MOBY_SIZE;

    forget_old_program();

    if (slot < 0 || slot >= MOBYS_NOTED) {
        return -1;
    }

    /* Its own again, also after its end: the next one in its place may be of its class. */
    s_damage[slot].given = 0;

    if (times == 1.0f) {
        return 0;
    }

    if (GREF(uint8_t, moby + MOBY_STATE) >= STATE_DEAD) {
        return -1;
    }

    s_damage[slot].times = times;
    s_damage[slot].oclass = GREF(int16_t, moby + MOBY_OCLASS);
    s_damage[slot].given = 1;
    s_damage_given = 1;
    return 0;
}

/* damage_queue_get, the levels' copy. The kind of a hit says who it can hurt: the hero, or enemies. Many
 * enemies' attacks are of the first kind whoever they fight for, so between those a mod put on a side and
 * the rest it goes by who hit whom: an enemy on the hero's side hurts the others and they it, and neither
 * it nor the hero is hurt by its own side. */
gaddr func_L01_00447490(gaddr moby, int mask, int keep) {
    scale_hit(moby);
    tell_hit(moby);

    const int sides = s_sides_taken || s_fight_all_given;
    const gaddr hit = OPENRAC_LDATA(1, L1_DAMAGE_QUEUE)
                      + (sides && moby != 0 ? GREF(uint8_t, moby + MOBY_HIT) : 0u) * HIT_SIZE;

    if (!sides || moby == 0 || GREF(uint8_t, moby + MOBY_HIT) >= HITS
        || GREF(gaddr, hit + HIT_VICTIM) != moby) {
        return func_L01_00447490__game(moby, mask, keep);
    }

    const gaddr by = GREF(gaddr, hit + HIT_ATTACKER), hero = GREF(gaddr, HERO_MOBY);
    const int by_side = side_behind(by);
    const int side = side_of(moby);
    const uint32_t flags = GREF(uint32_t, hit + HIT_FLAGS);
    int spared = 0;

    /* What one that fights everybody hits is hurt by it, and so is it by all: but not by what it fired
     * itself, nor the hero by his own. */
    if (fights_all(moby) || fights_all_behind(by) != 0) {
        if (by != 0 && by != moby && fired_by(by) != moby) {
            GREF(uint32_t, hit + HIT_FLAGS) = flags | HIT_FROM_HERO | HIT_FROM_ENEMY;
        }
    } else if (side == SIDE_HEROS) {
        const int heros = by == hero || fired_by(by) == hero
                          || (flags & (HIT_FROM_HERO | HIT_FROM_ENEMY)) == HIT_FROM_HERO;

        spared = by_side == SIDE_HEROS || (heros && by_side != SIDE_ENEMIES);

        if (!spared) {
            GREF(uint32_t, hit + HIT_FLAGS) = flags | HIT_FROM_HERO | HIT_FROM_ENEMY;
        }
    } else if (by_side == SIDE_HEROS) {
        spared = moby == hero;

        if (!spared) {
            GREF(uint32_t, hit + HIT_FLAGS) = (flags & ~HIT_FROM_ENEMY) | HIT_FROM_HERO;
        }
    }

    if (spared) {
        GREF(uint8_t, moby + MOBY_HIT) = 0xFF;
        return 0;
    }

    return func_L01_00447490__game(moby, mask, keep);
}

/* popup_queue_push, the levels' copy: a scene an imported moby starts (a boss's end) is its own
 * level's, and its number another scene's here. None starts. */
int func_L01_0041A120(gaddr queue, int scene) {
    return s_running >= 0 ? 0 : func_L01_0041A120__game(queue, scene);
}

/* ---- Looks ---- */

/* Whether the class has data in the level loaded, once `level`'s is asked for it. */
static int have_class_data(int oclass, int level) {
    if (oclass <= 0 || (unsigned)oclass >= CLASS_NUMBERS
        || (GREF(uint8_t, OPENRAC_LDATA(1, L1_SLOT_BY_CLASS) + (gaddr)(unsigned)oclass) == NO_SLOT
            && import_class(oclass, level) == NULL)) {
        return 0;
    }

    const uint8_t slot = GREF(uint8_t, OPENRAC_LDATA(1, L1_SLOT_BY_CLASS) + (gaddr)(unsigned)oclass);

    /* The two tables' slots are both numbered from 0: a class with no data has another's here. */
    return slot < CLASS_SLOTS
           && GREF(int16_t, OPENRAC_LDATA(1, L1_CLASS_BY_SLOT) + slot * 2u) == oclass
           && GREF(gaddr, OPENRAC_LDATA(1, L1_CLASS_DATA) + slot * 4u) != 0;
}

/* moby_class_change, the levels' copy: some enemies put another class's model on (the robots a
 * Tyhrranoid turns into late in the story). The class it changes to is imported first, and one a
 * mod chose the look of keeps it. */
int func_L01_00446058(gaddr moby, int oclass, int base) {
    /* The game's own mobys. */
    if (s_running < 0) {
        return func_L01_00446058__game(moby, oclass, base);
    }

    const uint32_t place = settings_place(moby);

    /* Chosen, or a class that cannot come: it stays as it is. */
    if ((place < SETTINGS_SLOTS && s_settings_look[place] != 0)
        || !have_class_data(oclass, s_running)) {
        return 0;
    }

    return func_L01_00446058__game(moby, oclass, base);
}

/* Gives a moby just made the model of class `look`, of level `level`, for good. It stays its own
 * class in all else, as the game's own changes leave it. Returns 0 when the class cannot come. */
static int put_on(gaddr moby, int look, int level) {
    const int own = GREF(int16_t, moby + MOBY_OCLASS);
    const uint32_t place = settings_place(moby);
    const gaddr base = GREF(gaddr, moby + MOBY_CLASS_DATA);

    if (place == SETTINGS_SLOTS || base == 0) {
        return 0;
    }

    /* Its own look is a choice too: its update is not to change it. */
    if (look != own) {
        if (!have_class_data(look, level)) {
            return 0;
        }

        func_L01_00446058__game(moby, look, own);

        const gaddr data = GREF(gaddr, moby + MOBY_CLASS_DATA);

        GREF(uint16_t, data + CLASS_MODE) |= GREF(uint16_t, base + CLASS_MODE);
        GREF(uint8_t, data + CLASS_TARGET) = GREF(uint8_t, base + CLASS_TARGET);
        GREF(int16_t, moby + MOBY_OCLASS) = (int16_t)own;
    }

    s_settings_look[place] = look;
    return 1;
}

/* ---- Making a moby ---- */

/* Where a class's settings say which wave of a Ranger mission's challenge it belongs to: above 0,
 * it waits for the challenge (class 0x19E1) to send it. The missions' levels place all of theirs so. */
static const struct {
    int oclass;
    uint32_t at;
} k_waves[] = {
    {0x16BD, 0x240u},
    {0x1B39, 0x260u},
    {0x16E5, 0x250u},
    {0x18A2, 0x240u},
    {0x18AD, 0x240u},
    {0x107E, 0x080u},
    {0x1A17, 0x1D0u},
    {0x1AD5, 0x070u},
};

/* Writes class `f`'s settings for `moby` into the port's memory and returns their address, 0 for
 * none. */
static gaddr make_settings(const Foreign* f, gaddr moby) {
    const LevelClasses* l = level_classes(f->level);
    uint32_t place = SETTINGS_SLOTS;

    /* No such level. */
    if (l == NULL) {
        return 0;
    }

    /* A place no live moby has: one whose moby died, or whose slot another moby has now. */
    for (uint32_t k = 0; k < SETTINGS_SLOTS && place == SETTINGS_SLOTS; ++k) {
        const gaddr owner = s_settings_moby[k];
        const gaddr at = SETTINGS + k * SETTINGS_SIZE;

        /* Free, or its moby is gone. */
        if (owner == 0 || GREF(uint8_t, owner + MOBY_STATE) >= STATE_DEAD
            || GREF(uint32_t, owner + MOBY_SETTINGS) != at) {
            place = k;
        }
    }

    /* Every place is a live moby's. */
    if (place == SETTINGS_SLOTS) {
        return 0;
    }

    const gaddr at = SETTINGS + place * SETTINGS_SIZE;
    uint32_t offsets[64];

    memset(G(at), 0, SETTINGS_SIZE);
    s_settings_moby[place] = moby;
    s_settings_look[place] = 0;
    s_settings_side[place] = SIDE_OWN;
    s_settings_turns[place] = 0;
    s_settings_finds[place] = 0;
    s_settings_runs[place] = 0;
    s_settings_no_hero[place] = 0;
    s_settings_update[place] = 0;
    s_settings_home[place] = 0;
    s_settings_sent[place] = 0;
    s_settings_no_record[place] = 0;
    s_settings_follows[place] = 0;
    s_settings_alone[place] = 0;
    s_settings_eases[place] = 0;
    s_settings_state[place] = 0;

    /* A class placed nowhere (its level's code makes it, and fills its settings), or placed with
     * none: they are empty, for the caller to fill. */
    if (f->settings < 0) {
        return at;
    }

    memcpy(
        G(at),
        l->gameplay + word_of(l->gameplay, l->gameplay_size, FILE_SETTINGS) + f->settings_at,
        f->settings_size
    );
    rac3_pal60_class_settings(f->level, at, f->settings_at, f->settings_size);

    /* It is in no challenge's wave. */
    for (size_t k = 0; k < sizeof k_waves / sizeof k_waves[0]; ++k) {
        if (k_waves[k].oclass == f->oclass) {
            GREF(int32_t, at + k_waves[k].at) = 0;
        }
    }

    /* The mobys they name are the other level's: none. */
    uint32_t n = settings_pairs(l, FILE_LINKS, f->settings, offsets, 64);

    for (uint32_t k = 0; k < n && k < 64; ++k) {
        /* A link inside the block. */
        if (offsets[k] + 4u <= f->settings_size) {
            GREF(int32_t, at + offsets[k]) = -1;
        }
    }

    /* The pointers in them are offsets from their start. */
    n = settings_pairs(l, FILE_POINTERS, f->settings, offsets, 64);

    for (uint32_t k = 0; k < n && k < 64; ++k) {
        /* A pointer inside the block. */
        if (offsets[k] + 4u <= f->settings_size) {
            GREF(uint32_t, at + offsets[k]) += at;
        }
    }

    return at;
}

/* Writes the light and colour of the lit moby of the level nearest to `at` to `out`, the hero's too:
 * a level is lit in parts, each with its own set of lights, and its mobys say which. */
static void light_near(const float at[3], uint8_t out[8]) {
    const gaddr end = GREF(gaddr, OPENRAC_LDATA(1, L1_MOBYS_END));
    float nearest = -1.0f;

    for (gaddr m = GREF(gaddr, OPENRAC_LDATA(1, L1_MOBYS)); m != 0 && m < end; m += MOBY_SIZE) {
        const uint8_t* colour = G(m + MOBY_LIGHT + 4u);
        float d = 0.0f;

        /* One with no colour of its own is not lit, or as any new moby. */
        if (GREF(uint8_t, m + MOBY_STATE) >= STATE_DEAD
            || (colour[0] == colour[1] && colour[1] == colour[2])
            || find_class(GREF(int16_t, m + MOBY_OCLASS)) != NULL) {
            continue;
        }

        for (unsigned i = 0; i < 3; ++i) {
            const float by = GREF(float, m + MOBY_POS + 4u * i) - at[i];

            d += by * by;
        }

        if (nearest < 0.0f || d < nearest) {
            nearest = d;
            memcpy(out, G(m + MOBY_LIGHT), 8);
        }
    }
}

/* Gives `moby` this light and colour. An enemy's reactions have its own colour too: it takes that again
 * after a flash of another, and the pieces that break off it are given it (func_L01_003F79D8). Without
 * one they are black. */
static void set_light(gaddr moby, const uint8_t light[8]) {
    const gaddr settings = GREF(gaddr, moby + MOBY_SETTINGS);

    memcpy(G(moby + MOBY_LIGHT), light, 8);

    if ((GREF(uint16_t, moby + MOBY_MODE) & MODE_ENEMY) == 0
        || settings - SETTINGS >= ARENA - SETTINGS) {
        return;
    }

    const gaddr reactions = GREF(gaddr, settings + SETTINGS_REACTIONS);

    if (reactions - SETTINGS < ARENA - SETTINGS) {
        memcpy(G(reactions + REACTIONS_COLOUR), light + 4, 3);
    }
}

/* Tells the runtime which tables a foreign call takes whole. */
static void carry_tables(void) {
    /* What foreign code reads and writes past the first words of: the class tables and their counts
     * (a moby it makes, of a class imported there and then), the hits waiting for a moby, the
     * layers of a moby's animation and the poses kept for its blends, the mobys that can be aimed
     * at, those that are dying, the grid an attack finds the hero by and a shot of the hero's the
     * moby, what its effects are drawn from, which particles are in use, its lights, and the fog
     * that a blast's flash goes back to. */
    static const struct {
        gaddr address;
        uint32_t size;
    } k_whole[] = {
        {L1_CLASS_COUNT, 4u},
        {L1_MODELLESS_COUNT, 4u},
        {L1_TEMPORARY_CLASSES, 4u},
        {L1_CLASS_DATA, CLASS_SLOTS * 4u},
        {L1_CLASS_UPDATES, CLASS_SLOTS * 4u},
        {L1_CLASS_INTERFACES, CLASS_SLOTS},
        {L1_CLASS_BY_SLOT, CLASS_SLOTS * 2u},
        {L1_SLOT_BY_CLASS, CLASS_NUMBERS},
        {L1_MODELLESS_UPDATES, MODELLESS_SLOTS * 4u},
        {L1_MODELLESS_INTERFACES, MODELLESS_SLOTS},
        {L1_TEXTURE_PLACES, CLASS_SLOTS * 4u},
        {L1_DAMAGE_QUEUE, 64u * 0x40u},
        {L1_ANIMATION_LAYERS, 0x400u + POSES * (POSE_SIZE + 16u)},
        {L1_POSE_OWNERS, POSES * 8u},
        {L1_TARGETS, TARGETS_SIZE},
        {L1_DEATHS, DEATHS * DEATH_SIZE},
        {L1_MOBY_GRID, MOBY_GRID_SIZE},
        {L1_TEXTURE_UPLOADS, 0x400u},
        {L1_EFFECT_TEXTURES, 128u * 16u},
        {L1_BLOB_SHADOWS, 0x400u},
        {L1_PARTICLE_SPRITES, PARTICLE_TYPES * 4u},
        {L1_PARTICLES_USED, PARTICLES_USED_SIZE},
        {L1_LIGHTS, LIGHTS * LIGHT_SIZE},
        {L1_LIGHT_REACHES, LIGHTS * LIGHT_REACH_SIZE},
        {L1_LIGHT_NUMBERS, LIGHTS * LIGHT_NUMBERS_SIZE},
        {L1_SHRUB_BOUNDS, 4u},
        {L1_TERRAIN, 4u},
        {L1_TIE_BOUNDS, 4u},
        {L1_FOG, L1_FOG_SIZE},
        {L1_TARGET_CLAIMS, 0x200u},
        {L1_PROJECTILE_CURVES, 0x1000u},
    };

    /* Each is told once: the runtime knows one it was told before. */
    for (size_t i = 0; i < sizeof k_whole / sizeof k_whole[0]; ++i) {
        openrac_guest_foreign_carry_whole(1, k_whole[i].address, k_whole[i].size);
    }
}

/* openrac_game_play's moby_spawn_from. */
int32_t rac3_moby_spawn_from(const openrac_game_spawn_from* spawn) {
    const int loaded = openrac_game_loaded_overlay();

    /* Only in a story level, and between the game's own updates. */
    if (level_row(loaded) < 0 || s_running >= 0) {
        return -1;
    }

    carry_tables();
    forget_old_program();

    /* A level that started over has none of them: all are imported again as they are asked for. */
    for (int k = 0; k < s_foreign_count; ++k) {
        /* One is gone, and so are the rest. */
        if (!still_registered(&s_foreign[k])) {
            s_loads = ~rac3_program_loads();
            forget_old_program();
            break;
        }
    }

    Foreign* f = import_class(spawn->oclass, spawn->level);

    /* The level has no such class, or there is no room. */
    if (f == NULL) {
        return -1;
    }

    /* Nor is a moby made without the look it was to have. */
    if (spawn->look != 0 && spawn->look != f->oclass
        && !have_class_data(spawn->look, spawn->look_level)) {
        return -1;
    }

    /* Only the class is asked for. */
    if ((spawn->flags & OPENRAC_GAME_SPAWN_FROM_PREPARE) != 0) {
        return 0;
    }

    build_arena(spawn->centre, spawn->extent);

    uint8_t light[8];
    const gaddr moby = (gaddr)func_L01_00438F30(f->oclass, 0);

    /* The level's moby table is full. */
    if (moby == 0) {
        return -1;
    }

    memcpy(light, G(moby + MOBY_LIGHT), sizeof light);

    uint8_t* from = moby_level(moby);

    if (from != NULL) {
        *from = (uint8_t)(f->level + 1);
    }

    const gaddr settings = make_settings(f, moby);

    /* No room for its settings: a moby that reads them would read address 0. */
    if (settings == 0) {
        func_L01_00439300(moby);
        return -1;
    }

    GREF(uint32_t, moby + MOBY_SETTINGS) = settings;

    const uint32_t place = settings_place(moby);

    s_settings_fights[place] = s_built;

    const int friendly = (spawn->flags & OPENRAC_GAME_SPAWN_FROM_FRIENDLY) != 0;
    const int no_hero = !friendly && (spawn->flags & OPENRAC_GAME_SPAWN_FROM_NO_HERO) != 0;
    const int hostile = no_hero || (spawn->flags & OPENRAC_GAME_SPAWN_FROM_HOSTILE) != 0;

    s_sides_taken |= friendly || hostile;
    s_settings_side[place] = hostile ? SIDE_ENEMIES : friendly ? SIDE_HEROS : SIDE_OWN;
    s_settings_no_hero[place] = (uint8_t)no_hero;
    s_settings_alone[place] = (spawn->flags & OPENRAC_GAME_SPAWN_FROM_ALONE) != 0;

    /* The game runs its own classes itself: in the place given here, for this one. */
    if (f->native && GREF(uint32_t, moby + MOBY_UPDATE) != 0) {
        s_settings_update[place] = GREF(uint32_t, moby + MOBY_UPDATE);
        GREF(uint32_t, moby + MOBY_UPDATE) = NATIVE_UPDATE;
    }

    const gaddr data = GREF(uint32_t, moby + MOBY_CLASS_DATA);
    const uint8_t* row = f->row;
    uint32_t draw = RANGE_IN_ARENA, update = RANGE_IN_ARENA;

    /* What the level's file gives its placed moby, as the level's loader sets it. */
    if (row != NULL) {
        const uint32_t mode = word_of(row, PLACED_WORDS * 4u, PLACED_MODE * 4u);
        const uint32_t placed_draw = word_of(row, PLACED_WORDS * 4u, PLACED_DRAW * 4u);
        const uint32_t placed_update = word_of(row, PLACED_WORDS * 4u, PLACED_UPDATE * 4u);
        float scale;

        memcpy(&scale, row + PLACED_SCALE * 4u, 4);
        GREF(uint16_t, moby + MOBY_MODE) |= (uint16_t)mode;
        draw = placed_draw > draw && placed_draw < 0x400u ? placed_draw : draw;
        update = placed_update > update && placed_update < 0x100u ? placed_update : update;

        /* A class with data has its mode bits and its scale. */
        if (data != 0) {
            GREF(uint16_t, data + CLASS_MODE) |= (uint16_t)mode;
            GREF(float, moby + MOBY_SCALE) = GREF(float, data + CLASS_SCALE) * scale;
        }
    }

    /* A caller's scale is times the moby's own. */
    if (spawn->scale > 0.0f) {
        GREF(float, moby + MOBY_SCALE) *= spawn->scale;
    }

    GREF(uint16_t, moby + MOBY_DRAW_DISTANCE) = (uint16_t)draw;
    GREF(uint8_t, moby + MOBY_UPDATE_DISTANCE) = (uint8_t)update;
    check_record(moby);
    GREF(uint8_t, moby + MOBY_GROUP) = 0xFF;
    GREF(uint8_t, moby + MOBY_MISSION) = 0xFF;
    GREF(uint8_t, moby + MOBY_MISSION_PART) = NOT_RECORDED;
    GREF(int16_t, moby + MOBY_UID) = -1;
    light_near(spawn->position, light);
    set_light(moby, light);

    for (unsigned i = 0; i < 3; ++i) {
        GREF(float, moby + MOBY_POS + 4u * i) = spawn->position[i];
        GREF(float, moby + MOBY_ROT + 4u * i) = i == 2 ? spawn->yaw : 0.0f;
    }

    /* Its bounds, from its data. */
    if (data != 0) {
        func_L01_0043C710(moby);
    }

    /* A class with no model of its own has no other. */
    if (spawn->look != 0) {
        put_on(moby, spawn->look, spawn->look_level);
    }

    const gaddr first = GREF(gaddr, OPENRAC_LDATA(1, L1_MOBYS));

    return (int32_t)((moby - first) / MOBY_SIZE);
}

/* openrac_game_play's moby_home. */
int32_t rac3_moby_home(int32_t slot, const float moved[3]) {
    const gaddr moby = GREF(gaddr, OPENRAC_LDATA(1, L1_MOBYS)) + (gaddr)slot * MOBY_SIZE;

    if (slot < 0 || slot >= MOBYS_NOTED || s_running >= 0 || s_loads != rac3_program_loads()
        || GREF(uint8_t, moby + MOBY_STATE) >= STATE_DEAD) {
        return -1;
    }

    const uint32_t place = settings_place(moby);

    /* Not one of these. */
    if (place == SETTINGS_SLOTS) {
        return -1;
    }

    memcpy(s_settings_moved[place], moved, sizeof s_settings_moved[place]);
    s_settings_home[place] = 1;

    /* Its level's places cannot be read, or there are too many: it stays in the arena. */
    if (!enter_home(place)) {
        s_settings_home[place] = 0;
        return -1;
    }

    const Foreign* f = moby_class(moby);

    /* The game runs its own classes itself: with the other level's places, for this one. */
    if (f != NULL && f->native && s_settings_update[place] == 0
        && GREF(uint32_t, moby + MOBY_UPDATE) != 0) {
        s_settings_update[place] = GREF(uint32_t, moby + MOBY_UPDATE);
        GREF(uint32_t, moby + MOBY_UPDATE) = NATIVE_UPDATE;
    }

    return 0;
}

/* openrac_game_play's moby_maker. */
int32_t rac3_moby_maker(int32_t slot) {
    const gaddr first = GREF(gaddr, OPENRAC_LDATA(1, L1_MOBYS));

    if (slot < 0 || slot >= MOBYS_NOTED || s_loads != rac3_program_loads()
        || GREF(uint8_t, first + (gaddr)slot * MOBY_SIZE + MOBY_STATE) >= STATE_DEAD
        || s_moby_maker[slot] < first) {
        return -1;
    }

    return (int32_t)((s_moby_maker[slot] - first) / MOBY_SIZE);
}

/* openrac_game_play's moby_fight_all. */
int32_t rac3_moby_fight_all(int32_t slot, int32_t enabled) {
    /* Other levels' classes are forgotten with the program, and so are these. */
    if (level_row(openrac_game_loaded_overlay()) < 0 || s_running >= 0) {
        return -1;
    }

    forget_old_program();

    const gaddr moby = GREF(gaddr, OPENRAC_LDATA(1, L1_MOBYS)) + (gaddr)slot * MOBY_SIZE;

    if (slot < 0 || slot >= MOBYS_NOTED || GREF(uint8_t, moby + MOBY_STATE) >= STATE_DEAD) {
        return -1;
    }

    if (!enabled) {
        s_fight_all[slot].given = 0;
        return 0;
    }

    if (!fights_all(moby)) {
        s_fight_all[slot].prey = 0;
        s_fight_all[slot].finds = 0;
        s_fight_all[slot].runs = 0;
        s_fight_all[slot].oclass = GREF(int16_t, moby + MOBY_OCLASS);
        s_fight_all[slot].given = 1;
        s_fight_all_given = 1;
    }

    /* The game runs the level's own itself. One that does not run now is left so. */
    const gaddr update = GREF(uint32_t, moby + MOBY_UPDATE);

    if (update != 0 && update != FOREIGN_UPDATE && update != NATIVE_UPDATE && update != UPDATE_DONE
        && update != FIGHT_ALL_UPDATE) {
        s_fight_all[slot].update = update;
        GREF(uint32_t, moby + MOBY_UPDATE) = FIGHT_ALL_UPDATE;
    }

    return 0;
}

#define HERO_OWN_MOBY 0x001A57D8u /* Ratchet's, whatever body he has */

/* openrac_game_play's moby_follow. */
int32_t rac3_moby_follow(int32_t slot, int32_t enabled) {
    if (slot < 0 || slot >= MOBYS_NOTED || s_loads != rac3_program_loads()) {
        return -1;
    }

    const gaddr moby = GREF(gaddr, OPENRAC_LDATA(1, L1_MOBYS)) + (gaddr)slot * MOBY_SIZE;
    const uint32_t place = settings_place(moby);

    /* One that is no friend goes for the hero by itself, or has nothing to do with him. */
    if (GREF(uint8_t, moby + MOBY_STATE) >= STATE_DEAD || place == SETTINGS_SLOTS
        || s_settings_side[place] != SIDE_HEROS) {
        return -1;
    }

    s_settings_follows[place] = enabled != 0;

    /* Its fight comes along, or it would go back to where that was. */
    if (enabled) {
        memcpy(s_settings_fights[place].centre, G(HERO_POSITION), 3 * sizeof(float));

        /* Lit as the hero is, where he goes. */
        const gaddr hero = GREF(gaddr, HERO_OWN_MOBY);

        if (hero != 0 && GREF(uint32_t, moby + MOBY_LIGHT) != GREF(uint32_t, hero + MOBY_LIGHT)) {
            set_light(moby, G(hero + MOBY_LIGHT));
        }
    }

    return 0;
}

/* ---- The hero in another body ---- */

/* Level 23's program has the hero as Ratchet, as Clank and as giant Clank, in one hero_tick
 * (rac3-decomp's hero_frame_update); most levels' have only Ratchet's. While a mod has the hero in
 * another body, the hero's frame is that program's, on a moby of that body's class made in the level
 * loaded. The hero's own record is in the memory every program shares. */
#define BODY_LEVEL 23
#define BODY_TICK 0x004C4280u   /* hero_tick there */
#define BODY_ENTER 0x004CF590u  /* hero_enter_body(body, state, moby) */
#define BODY_LEAVE 0x004CF810u  /* hero_leave_body() */
#define L1_SPRINGS_RESET 0x004E04E8u /* hero_joint_springs_reset */

#define BODY_IDLE 0x004E8188u   /* hero_change_to_idle(1): to the first state of the body he has */
/* The states each has of his own there: the first, the last, and dead. */
#define CLANK_FIRST 0x3Fu
#define CLANK_LAST 0x50u
#define CLANK_BURNT 0x7Fu
#define CLANK_DEAD 0x43u
#define GIANT_CLANK_FIRST 0x5Au
#define GIANT_CLANK_LAST 0x63u
#define GIANT_CLANK_DEAD 0x63u

#define L1_HEALTH_SHOW 0x0047B388u /* hud_health_show(frames) */
#define HEALTH_SHOWN_FOR 360

#define HERO_GIANT_HEALTH 0x001A6664u /* giant Clank's own */
#define HERO_BODY_KIND 0x001A71C4u
#define HERO_UNTOUCHED 0x001A4DBCu /* frames until he can be hit again, and those after a hit */
#define UNTOUCHED_FOR 64
#define HERO_DEATH_WAIT 0x001A4DFEu /* frames from the end of his death to the level starting over */
#define DEATH_WAIT 60
#define HERO_MAX_HEALTH 0x00142668u
#define HERO_IDLE 0u /* Ratchet's states: at rest, and dead */
#define HERO_DEAD 57u

#define CLANK 1
#define GIANT_CLANK 2
#define CLANK_HEALTH 4.0f
#define GIANT_CLANK_HEALTH 1500.0f
/* How much more than Ratchet giant Clank takes. */
#define GIANT_CLANK_TOUGH 12.0f

#define HIT_TO_GIANT_CLANK 2u        /* a hit giant Clank feels; he feels no other */
#define HIT_TO_HERO (HIT_FROM_ENEMY | 8u) /* one Ratchet and Clank feel */
#define HERO_MOBY_MODE 0x34u
#define MODE_HIDDEN 0x41u

/* What the hero's moby points at in that program: its poses and what its layers blend in, and its
 * joints' springs. The level loaded has other things at their addresses, so its moby points at a
 * copy while that level's code runs. */
#define HERO_COPY (ARENA + 0x00060000u)

static const struct {
    gaddr from;
    uint32_t size;
    gaddr copy;
} k_hero_parts[] = {
    {0x00250540u, 0x73C0u, HERO_COPY},
    {0x002F5540u, 0x1D90u, HERO_COPY + 0x8000u},
};

/* The shape a moby is touched by: a head, then upright capsules, each with how high it is, its foot's
 * middle and its radius, in 1024ths of the moby's size. */
#define MOBY_SIZE_SCALE 0x2Cu
#define MOBY_SHAPE 0x98u
#define SHAPE_PART 0x10u
#define SHAPE_PART_SIZE 0x20u
#define SHAPE_PARTS 2u
#define PART_HEIGHT 0x04u
#define PART_FOOT 0x18u
#define PART_RADIUS 0x1Cu
/* The hero's radius, how fast it changes, and Ratchet's. Giant Clank has that one too: most enemies hit
 * from a step away from the hero's middle, and round his own, five times that, none comes so near. */
#define HERO_RADIUS 0x001A4E64u
#define HERO_RADIUS_SPEED 0x001A4E68u
#define RATCHET_RADIUS 0.45f

/* A class's sequences, a sequence's keys, and a key's size less one in sixteens. */
#define CLASS_SEQUENCE 0x48u
#define SEQUENCE_KEY 0x1Cu
#define KEY_BLOCKS 6u

/* The body the hero has, 0 his own, and its moby; the program it was loaded with. */
static int s_body;
static gaddr s_body_moby;
static uint32_t s_body_loads;

/* That body's health, 1 all of it, and the hero's health as the level's code was last shown it. */
static float s_body_health;
static int s_health_shown;
/* Ratchet's own health, for when he is back. */
static int s_own_health;
/* The body's state when dead, which the level's code was shown as Ratchet's; 0 for none. */
static uint32_t s_dead_state;

/* Moves the word at `at` between the body's program and the copy when it points into one. */
static void move_hero_word(gaddr at, int out) {
    const uint32_t value = GREF(uint32_t, at);

    for (size_t i = 0; i < sizeof k_hero_parts / sizeof k_hero_parts[0]; ++i) {
        const gaddr from = out ? k_hero_parts[i].from : k_hero_parts[i].copy;
        const gaddr to = out ? k_hero_parts[i].copy : k_hero_parts[i].from;

        if (value >= from && value < from + k_hero_parts[i].size) {
            GREF(uint32_t, at) = value - from + to;
            return;
        }
    }
}

/* In the body's program: `out` 1 copies what the hero's moby points at there and points it at the copy,
 * before that program leaves; 0 puts both back. The copy is put back whole, for a foreign call takes the
 * first words of some of it for the level's globals. */
static void move_hero(int out) {
    for (size_t i = 0; i < sizeof k_hero_parts / sizeof k_hero_parts[0]; ++i) {
        const gaddr from = out ? k_hero_parts[i].from : k_hero_parts[i].copy;
        const gaddr to = out ? k_hero_parts[i].copy : k_hero_parts[i].from;

        memcpy(G(to), G(from), k_hero_parts[i].size);

        /* The springs are a list. */
        for (uint32_t at = 0; i == 1 && at < k_hero_parts[i].size; at += 4) {
            move_hero_word(to + at, out);
        }
    }

    /* Their layers, their joints' layers and their two poses. */
    for (uint32_t at = 0x50; at <= 0x5C; at += 4) {
        move_hero_word(s_body_moby + at, out);
        move_hero_word(GREF(gaddr, HERO_OWN_MOBY) + at, out);
    }

    for (uint32_t at = 0; at < POSES * 0x40u; at += 4) {
        move_hero_word(OPENRAC_LDATA(1, L1_ANIMATION_LAYERS) + at, out);
    }
}

/* The body's health as its own program counts it. */
static int body_health(void) {
    return (int)ceilf(s_body_health * (s_body == CLANK ? CLANK_HEALTH : GIANT_CLANK_HEALTH));
}

/* Shows the level's code the body's health: Clank's as it is, since the HUD counts his in fours;
 * giant Clank's as that share of Ratchet's, which is all of it only while he has lost none. */
static void show_health(void) {
    const int whole = GREF(int32_t, HERO_MAX_HEALTH);

    s_health_shown = s_body == CLANK ? body_health() : (int)ceilf(s_body_health * (float)whole);

    if (s_body == GIANT_CLANK && s_body_health < 1.0f && s_health_shown == whole) {
        s_health_shown = whole - 1;
    }

    GREF(int32_t, HERO_HEALTH) = s_health_shown;
}

/* Makes the hit the hero waits with one for the body. Clank loses one of his four whatever hit him;
 * giant Clank feels only hits meant for one his size, and loses the share of his health Ratchet would
 * have, less what he is tougher. */
static void hit_body(void) {
    const uint8_t at = GREF(uint8_t, s_body_moby + MOBY_HIT);
    const gaddr hit = OPENRAC_LDATA(1, L1_DAMAGE_QUEUE) + at * HIT_SIZE;

    if (at >= HITS || GREF(gaddr, hit + HIT_VICTIM) != s_body_moby) {
        return;
    }

    const uint32_t flags = GREF(uint32_t, hit + HIT_FLAGS);
    float* const damage = (float*)G(hit + HIT_DAMAGE);

    if (s_body == CLANK && *damage > 1.0f) {
        *damage = 1.0f;
    }

    if (s_body == GIANT_CLANK && (flags & HIT_TO_HERO) != 0 && (flags & HIT_TO_GIANT_CLANK) == 0) {
        GREF(uint32_t, hit + HIT_FLAGS) = flags | HIT_TO_GIANT_CLANK;
        *damage *= GIANT_CLANK_HEALTH / (GIANT_CLANK_TOUGH * (float)GREF(int32_t, HERO_MAX_HEALTH));
    }
}

/* Whether `state` is one of the bodies' deaths. */
static int body_dead(uint32_t state) {
    return state == CLANK_DEAD || state == CLANK_BURNT || state == GIANT_CLANK_DEAD;
}

/* The body's state for `state`, which that program's code or the level's asks for. The ground and the
 * water ask for Ratchet's whatever body he has, and the bodies have not his sequences: the ways he dies
 * are the body's death, and the rest are none of its. */
static uint32_t body_state(uint32_t state) {
    const uint32_t first = s_body == CLANK ? CLANK_FIRST : GIANT_CLANK_FIRST;
    const uint32_t last = s_body == CLANK ? CLANK_LAST : GIANT_CLANK_LAST;

    if ((state >= first && state <= last) || (s_body == CLANK && state == CLANK_BURNT)) {
        return state;
    }

    switch (state) {
        case HERO_IDLE:
            return first;
        /* Looking round, and held still. */
        case 1:
        case 0x31:
        case 0x64:
        case 0x65:
        case 0x74:
        case 0x7A:
            return state;
        /* Burnt, dead, sunk, fallen, dissolved. */
        case 0x38:
        case HERO_DEAD:
        case 0x6A:
        case 0x79:
        case 0x7D:
        case 0x7E:
        case CLANK_BURNT:
            GREF(int32_t, s_body == CLANK ? HERO_HEALTH : HERO_GIANT_HEALTH) = 0;
            return s_body == CLANK ? CLANK_DEAD : GIANT_CLANK_DEAD;
        default:
            return GREF(uint32_t, HERO_STATE);
    }
}

/* Before the body's frame: what the level's code did to Ratchet's health and state is done to the
 * body's. */
static void body_from_level(void) {
    const int change = GREF(int32_t, HERO_HEALTH) - s_health_shown;
    float share = (float)change / (float)GREF(int32_t, HERO_MAX_HEALTH);

    /* A nanotech crate gives Clank one of his four at the least. */
    if (s_body == CLANK && change > 0 && share < 1.0f / CLANK_HEALTH) {
        share = 1.0f / CLANK_HEALTH;
    }

    s_body_health = fminf(1.0f, fmaxf(0.0f, s_body_health + share));
    GREF(int32_t, s_body == CLANK ? HERO_HEALTH : HERO_GIANT_HEALTH) = body_health();

    if (s_dead_state != 0 && GREF(uint32_t, HERO_STATE) == HERO_DEAD) {
        GREF(uint32_t, HERO_STATE) = s_dead_state;
    }

    s_dead_state = 0;
    hit_body();
}

/* Makes giant Clank, and the shape he is touched by, as thin as Ratchet, from the floor to its top. His
 * program sets both anew each frame. */
static void slim_giant_clank(void) {
    const gaddr shape = GREF(gaddr, s_body_moby + MOBY_SHAPE);
    const float radius = RATCHET_RADIUS * 1024.0f / GREF(float, s_body_moby + MOBY_SIZE_SCALE);

    GREF(float, HERO_RADIUS) = RATCHET_RADIUS;
    GREF(float, HERO_RADIUS_SPEED) = 0.0f;

    for (uint32_t k = 0; k < SHAPE_PARTS; ++k) {
        const gaddr part = shape + SHAPE_PART + k * SHAPE_PART_SIZE;
        const float top = GREF(float, part + PART_FOOT) + GREF(float, part + PART_HEIGHT);

        GREF(float, part + PART_RADIUS) = radius;
        GREF(float, part + PART_FOOT) = radius;
        GREF(float, part + PART_HEIGHT) = top - radius;
    }
}

/* After it: the body's health and death are shown the level's code as Ratchet's. */
static void body_to_level(void) {
    const int before = body_health();
    const int after = GREF(int32_t, s_body == CLANK ? HERO_HEALTH : HERO_GIANT_HEALTH);
    const uint32_t state = GREF(uint32_t, HERO_STATE);

    if (after != before) {
        s_body_health = (float)after / (s_body == CLANK ? CLANK_HEALTH : GIANT_CLANK_HEALTH);
        s_body_health = fminf(1.0f, fmaxf(0.0f, s_body_health));
    }

    show_health();

    if (after < before) {
        /* Giant Clank's program leaves him open to the next hit, a frame later. */
        if (s_body == GIANT_CLANK) {
            GREF(int16_t, HERO_UNTOUCHED) = UNTOUCHED_FOR;
        }

        openrac_guest_call_a0(OPENRAC_LCODE(1, L1_HEALTH_SHOW), HEALTH_SHOWN_FOR);
    }

    if (body_dead(state)) {
        s_dead_state = state;
        GREF(uint32_t, HERO_STATE) = HERO_DEAD;
    }

    /* That program has Ratchet ride on giant Clank, with a sequence that no level's Ratchet has. */
    if (s_body == GIANT_CLANK) {
        GREF(uint16_t, GREF(gaddr, HERO_OWN_MOBY) + HERO_MOBY_MODE) |= MODE_HIDDEN;
        slim_giant_clank();
    }
}

/* A frame of the hero in the body's program, run by run_foreign. */
static void hero_call(gaddr function, int a0, int a1, gaddr a2) {
    const uint64_t ints[8] = {(uint64_t)(int64_t)a0, (uint64_t)(int64_t)a1, a2, 0, 0, 0, 0, 0};
    const float floats[8] = {0};
    float result;

    /* Entering makes the body its own. */
    if (function != BODY_ENTER) {
        move_hero(0);
    }

    /* Its HUD was never made: the level's own, which hero_foreign puts back, shows his health. */
    GREF(uint8_t, OPENRAC_LDATA(1, L1_HEALTH_HUD)) = 0;

    /* The level's code puts Ratchet at rest (a round's start, a menu closed), which is no state of the
     * body's. */
    if (function == BODY_TICK && GREF(uint32_t, HERO_STATE) == HERO_IDLE) {
        openrac_guest_call_a0(BODY_IDLE, 1);
    }

    /* That program looks at giant Clank's health only when he is hit; the level's code can take it. */
    if (function == BODY_TICK && s_body == GIANT_CLANK && GREF(int32_t, HERO_GIANT_HEALTH) <= 0
        && GREF(uint32_t, HERO_STATE) != GIANT_CLANK_DEAD) {
        func_L23_004E3428((int)GIANT_CLANK_DEAD, 1);
    }

    (void)openrac_guest_call_regs(function, ints, floats, &result, 0);
    move_hero(1);
}

/* What the next foreign call of the hero is: run_foreign's calls take one argument. */
static struct {
    gaddr function;
    int a0, a1;
    gaddr a2;
} s_hero_call;

static void run_hero(gaddr unused) {
    (void)unused;
    hero_call(s_hero_call.function, s_hero_call.a0, s_hero_call.a1, s_hero_call.a2);
}

static int hero_foreign(gaddr function, int a0, int a1, gaddr a2) {
    const Call call = {HERO_CALL, 0, 0};
    const gaddr hud = OPENRAC_LDATA(1, L1_HEALTH_HUD);
    const uint8_t has_hud = GREF(uint8_t, hud);

    s_hero_call.function = function;
    s_hero_call.a0 = a0;
    s_hero_call.a1 = a1;
    s_hero_call.a2 = a2;

    const int ran = run_foreign(BODY_LEVEL, &call, 1);

    GREF(uint8_t, hud) = has_hud;
    return ran;
}

/* Whether he still has the body: a level that starts, or starts over, makes him anew in his own. */
static void body_check(void) {
    if (s_body_loads != rac3_program_loads() || GREF(uint8_t, HERO_BODY_KIND) != s_body) {
        s_body = 0;
    }
}

/* openrac_game_play's hero_body. */
int32_t rac3_hero_body(int32_t body) {
    static const struct {
        int oclass, state;
    } k_bodies[] = {{0, 0}, {87, 0x3F}, {637, 0x5A}};

    if (level_row(openrac_game_loaded_overlay()) < 0 || s_running >= 0 || body < 0 || body > 2) {
        return -1;
    }

    body_check();

    if (body == s_body) {
        return 0;
    }

    if (s_body != 0) {
        hero_foreign(BODY_LEAVE, 0, 0, 0);
        s_body = 0;
        GREF(int32_t, HERO_HEALTH) = s_own_health;
        func_L01_00439300(s_body_moby);
    }

    if (body == 0) {
        return 0;
    }

    /* The level itself has him as somebody else. */
    if (GREF(uint8_t, HERO_BODY_KIND) != 0) {
        return -1;
    }

    openrac_game_spawn_from spawn = {0};

    spawn.oclass = k_bodies[body].oclass;
    spawn.level = BODY_LEVEL;

    for (unsigned i = 0; i < 3; ++i) {
        spawn.position[i] = spawn.centre[i] = GREF(float, HERO_POSITION + i * 4u);
        spawn.extent[i] = 64.0f;
    }

    const int32_t slot = rac3_moby_spawn_from(&spawn);

    if (slot < 0) {
        return -1;
    }

    s_body_moby = GREF(gaddr, OPENRAC_LDATA(1, L1_MOBYS)) + (gaddr)slot * MOBY_SIZE;
    s_body = body;
    memcpy(G(s_body_moby + MOBY_LIGHT), G(GREF(gaddr, HERO_OWN_MOBY) + MOBY_LIGHT), 8);
    openrac_guest_call_a0(OPENRAC_LCODE(1, L1_SPRINGS_RESET), 0);
    s_own_health = GREF(int32_t, HERO_HEALTH);
    s_body_loads = rac3_program_loads();
    s_body_health = 1.0f;
    s_dead_state = 0;
    hero_foreign(BODY_ENTER, body, k_bodies[body].state, s_body_moby);
    show_health();
    return 0;
}

/* moby_anim_frame */
int func_L01_004DFCC8(gaddr moby, int sequence, int key, int out) {
    const gaddr data = GREF(uint32_t, moby + MOBY_CLASS_DATA);

    if (data < BLOBS || data >= BLOBS + BLOBS_SIZE) {
        return func_L01_004DFCC8__game(moby, sequence, key, out);
    }

    const gaddr keys = GREF(uint32_t, data + CLASS_SEQUENCE + (uint32_t)sequence * 4u);
    const gaddr from = GREF(uint32_t, keys + SEQUENCE_KEY + (uint32_t)key * 4u);

    memcpy(G((gaddr)out), G(from), (GREF(uint16_t, from + KEY_BLOCKS) + 1u) * 16u);
    return out;
}

/* hero_change_state of the bodies' program */
int func_L23_004E3428(int state, int animate) {
    /* As he leaves the body it puts Ratchet at rest. */
    const int in_body = s_body != 0 && s_hero_call.function != BODY_LEAVE;

    if (in_body) {
        const uint32_t held = body_state((uint32_t)state);

        /* None of the body's: he stays as he is. */
        if (held != (uint32_t)state && held == GREF(uint32_t, HERO_STATE)) {
            return 0;
        }

        state = (int)held;
    }

    const int changed = func_L23_004E3428__game(state, animate);

    /* The end of the sequence before would pass for the end of the death's. */
    if (in_body && body_dead((uint32_t)state)) {
        GREF(int16_t, HERO_DEATH_WAIT) = DEATH_WAIT;
    }

    return changed;
}

/* moby_damage_record, the levels' copy: an imported enemy's settings may begin with something else than
 * the address of its record (check_record), which only its own level's code knows. To the level loaded
 * it has none. */
int func_L01_00443828(gaddr moby) {
    const int record = func_L01_00443828__game(moby);

    return s_running >= 0 || s_foreign_count == 0 || is_record((gaddr)record) ? record : 0;
}

/* The body of another level's hero, that he becomes as he comes near it: an imported one is only there to
 * be seen. Its level's code would have him be it with that level's data, which the loaded one has not. */
void func_L01_004ED3F8(int body, int state, gaddr moby) {
    if (s_running < 0) {
        func_L01_004ED3F8__game(body, state, moby);
    }
}

/* The hero enters the one a mod gives him with this, too. */
void func_L23_004CF590(int body, int state, gaddr moby) {
    if (s_running < 0 || moby == s_body_moby) {
        func_L23_004CF590__game(body, state, moby);
    }
}

/* The hero's frame, `own` the loaded level's. */
static void hero_frame(void (*own)(void)) {
    body_check();
    /* He looks at the hit he waits with himself, without damage_queue_get: a friend's stray shot would knock
     * him back and hurt him. Asked for here, one that he is spared is gone. */
    func_L01_00447490(GREF(gaddr, HERO_MOBY), -1, 1);

    if (s_body == 0 || s_running >= 0) {
        own();
        return;
    }

    body_from_level();
    hero_foreign(BODY_TICK, 0, 0, 0);
    body_to_level();
}

/* hero_tick */
void func_L01_004E20E8(void) {
    hero_frame(func_L01_004E20E8__game);
}

void func_L04_004F21E8(void) {
    hero_frame(func_L04_004F21E8__game);
}

void func_L02_004B8000(void) {
    hero_frame(func_L02_004B8000__game);
}

/* The names of a row of eight stand-ins. */
#define LATER_NAMES(k)                                                                               \
    later_##k##0, later_##k##1, later_##k##2, later_##k##3, later_##k##4, later_##k##5,            \
        later_##k##6, later_##k##7

static void register_stand_ins(void) {
    static void (*const k_later[LATER_MAX])(gaddr) = {
        LATER_NAMES(0), LATER_NAMES(1), LATER_NAMES(2), LATER_NAMES(3),
        LATER_NAMES(4), LATER_NAMES(5), LATER_NAMES(6), LATER_NAMES(7),
    };
    openrac_fn_entry entries[LATER_MAX + 7];

    /* Each has its address, 16 bytes apart. */
    for (int k = 0; k < LATER_MAX; ++k) {
        entries[k].address = LATER_BASE + (gaddr)k * 16u;
        entries[k].fn = (openrac_host_fn)k_later[k];
        entries[k].name = "foreign_class_later";
    }

    entries[LATER_MAX].address = FOREIGN_UPDATE;
    entries[LATER_MAX].fn = (openrac_host_fn)foreign_update;
    entries[LATER_MAX].name = "foreign_class_update";
    entries[LATER_MAX + 1].address = UPDATE_DONE;
    entries[LATER_MAX + 1].fn = (openrac_host_fn)update_done;
    entries[LATER_MAX + 1].name = "foreign_class_update_done";
    entries[LATER_MAX + 2].address = DRAW_DONE;
    entries[LATER_MAX + 2].fn = (openrac_host_fn)draw_done;
    entries[LATER_MAX + 2].name = "foreign_class_draw_done";
    entries[LATER_MAX + 3].address = HERO_CALL;
    entries[LATER_MAX + 3].fn = (openrac_host_fn)run_hero;
    entries[LATER_MAX + 3].name = "foreign_hero";
    entries[LATER_MAX + 4].address = NATIVE_UPDATE;
    entries[LATER_MAX + 4].fn = (openrac_host_fn)native_update;
    entries[LATER_MAX + 4].name = "foreign_native_update";
    entries[LATER_MAX + 5].address = VISIT;
    entries[LATER_MAX + 5].fn = (openrac_host_fn)run_visit;
    entries[LATER_MAX + 5].name = "foreign_visit";
    entries[LATER_MAX + 6].address = FIGHT_ALL_UPDATE;
    entries[LATER_MAX + 6].fn = (openrac_host_fn)fight_all_update;
    entries[LATER_MAX + 6].name = "foreign_fight_all_update";
    openrac_guest_register(OPENRAC_OVERLAY_EXE, entries, LATER_MAX + 7);
}

#endif
