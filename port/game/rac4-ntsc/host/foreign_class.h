/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked: mobys of any level's classes, made in the level loaded (foreign_class.c), and the sides
 * they are on (foreign_side.c). */
#ifndef OPENRAC_RAC4_FOREIGN_CLASS_H
#define OPENRAC_RAC4_FOREIGN_CLASS_H

#include <stdint.h>

#include "openrac/game_host.h"
#include "openrac/guest.h"

/* As many mobys as are noted by their place in the moby table. */
#define RAC4_MOBYS_NOTED 4096

/* The level whose program is swapped in, -1 for none. */
int rac4_foreign_running(void);
/* `size` bytes of the port's memory for what is copied of another level, until the next program is loaded; 0
 * for no room. */
gaddr rac4_foreign_room(uint32_t size);

enum { RAC4_SIDE_OWN, RAC4_SIDE_ENEMIES, RAC4_SIDE_HEROS };

/* What is known of a moby a mod made, or that one of those made, by its place in the table. */
typedef struct {
    gaddr maker;       /* the moby whose update made it, 0 for a mod or the level */
    float damage;      /* how many times its own damage its hits do, 0 for as they are */
    int16_t oclass;    /* its class: a moby of another class in its place is another moby */
    int16_t runs;      /* the class it was made of, when it has another's model since; 0 for its own */
    uint8_t level;     /* 1 + the level its class is of, 0 for the loaded one's own */
    uint8_t side;      /* RAC4_SIDE_* */
    uint8_t no_hero;   /* the hero is nobody to it */
    uint8_t due;       /* an encounter's setup is due after its first update, which makes it ready */
    uint8_t fight_all; /* it fights whoever is near, on any side */
    uint8_t looked;    /* updates since it last looked who is nearest, with fight_all */
    uint8_t follow;    /* it goes to the hero when it has nobody to fight */
    uint8_t walks;     /* and is on its way to them */
    uint8_t arrives;   /* it is to appear as the game has one do, after its setup */
    uint8_t solid;     /* a part of one that appears: 1 + its opacity when it does not (FADE_*) */
    uint8_t squad;     /* a combat bot: 1 + its place in the squad */
    uint8_t brought;   /* a creature that its maker let out (rac4_bring) */
    uint8_t there;     /* its level's program runs it, though the loaded one has its class too */
    uint8_t team;      /* 1 + whose it is in a siege (SIEGE_*), 0 outside of one */
    uint8_t unit;      /* and 1 + which of its units it is, 0 for none */
    uint8_t sent;      /* it goes where it is sent (rac4_mounted_send) and nowhere else */
    uint16_t kit;      /* the abilities it was asked for, four bits each (OPENRAC_SPAWN_FROM_KIT) */
    int16_t own_flags; /* its target flags, its team and those it looks for before fight_all */
    int16_t own_team;
    int16_t own_kinds;
} rac4_noted_moby;

/* Returns what is noted of `moby`, NULL for none or past the end. */
rac4_noted_moby* rac4_noted(gaddr moby);

/* Returns the moby in `slot` of the moby table, 0 past its end. */
gaddr rac4_moby_in(int32_t slot);

/* Returns the moby whose update runs now, when it is one of those noted; 0 for none. */
gaddr rac4_updating(void);

/* openrac_game_play's moby_spawn_from and moby_maker (game_host.h). */
int32_t rac4_moby_spawn_from(const openrac_game_spawn_from* spawn);
int32_t rac4_moby_maker(int32_t slot);

/* Makes a creature of class `oclass` of a mounted game at `at`, turned to `yaw`, on the side of `leader`, which
 * lets it out. Returns 0 when there is no room. And how many of those that one let out are about. */
gaddr rac4_bring(int oclass, gaddr leader, gaddr at, float yaw);
int rac4_brought_by(gaddr leader);

/* Whether `moby` waits, hidden, in its class's store: whoever needs one takes it from there. */
int rac4_is_stored(gaddr moby);

/* Returns the first member of the flying pack that `moby` leads, 0 for none. */
gaddr rac4_pack_first(gaddr moby);

/* Deletes the mobys that are only a part of `moby`, which it made: a walker's upper half. */
void rac4_delete_parts(gaddr moby);

/* mounted.c: the creatures of the other games that are mounted (openrac/mounts.h). Gives `moby`, just
 * made with empty settings, what its creature says; its update; and what the game tells of its actions,
 * at a code address of the port's own, past the game's memory. */
struct openrac_creature;
#define RAC4_MOUNTED_ACT 0x0FF20050u
void rac4_mounted_start(gaddr moby, const struct openrac_creature* creature);
void rac4_mounted_update(gaddr moby);
int rac4_mounted_act(gaddr moby, int told);
/* Has it go to `at` from now on, and stand there, whether it fights or not. */
void rac4_mounted_send(gaddr moby, const float at[3]);
/* Something `moby` did hurts `whom`: its swing, its shot or its missile. */
void rac4_mounted_hit(gaddr moby, gaddr whom);
/* openrac_game_play's moby_play_as: a player goes about as the creature in `slot`. */
int32_t rac4_mounted_drive(
    int32_t slot, const float walk[2], float yaw, int32_t attack, int32_t jumps, float climb, int32_t* attack_count,
    int32_t* flies, float size[2]
);

/* mounted_missile.c: what a creature fires. Who does and whom after (0 for nobody), from where, to where and
 * which way, and the kind of its hits. */
struct openrac_creature_attack;
#define RAC4_MISSILE_UPDATE 0x0FF20060u
#define RAC4_MARK_DRAW 0x0FF200B0u
typedef struct rac4_missile_launch {
    const struct openrac_creature_attack* attack;
    gaddr by, after;
    gaddr at, target_at;
    gaddr velocity; /* as fast as it goes, for a tick */
    float way[3];
    int kind;
} rac4_missile_launch;
void rac4_mounted_launch(const rac4_missile_launch* launch);
void rac4_mounted_missile_update(gaddr moby);
/* The mark where it is to come down, and whether what `by` fires with `attack` comes down from above. */
void rac4_mounted_mark_draw(gaddr moby);
int rac4_mounted_drops(gaddr by, const struct openrac_creature_attack* attack);
/* A blast at `at`, which hurts nobody: pieces, smoke and sparks, the more the bigger it is. */
void rac4_mounted_blast(gaddr at, float size);
/* Drops of a colour that fly off from `at`, `far` far; `room` is for a velocity. */
void rac4_mounted_splash(gaddr at, gaddr room, float far, uint32_t colour);

/* mounted_bolt.c: a shot drawn as its own game does (openrac_bolt). Makes `shot`, just fired by `by`
 * from the joint of `of`, into the bolt `index` of its mount; a spark from a joint to a place, which
 * is there when `first`, and what it sheds each tick; what is at a joint while it is loaded, `ticks`
 * after it began; and the blades of a creature, each tick. Returns whether there is such a bolt. */
#define RAC4_BOLT_UPDATE 0x0FF20070u
#define RAC4_BOLT_DRAW 0x0FF20080u
#define RAC4_BLADES_DRAW 0x0FF20090u
#define RAC4_PUFF_UPDATE 0x0FF200A0u
int rac4_mounted_bolt(gaddr shot, gaddr by, gaddr of, int joint, int index, int side);
void rac4_mounted_bolt_spark(
    gaddr by, gaddr of, int joint, const float from[3], const float to[3], int index, int side, int first
);
void rac4_mounted_bolt_charge(gaddr by, gaddr of, int joint, int index, int side, int ticks);
void rac4_mounted_blades(gaddr moby, const struct openrac_creature* creature, int side, int fights, int swings);
void rac4_mounted_bolt_update(gaddr moby);
void rac4_mounted_bolt_draw(gaddr moby);
void rac4_mounted_blades_draw(gaddr moby);
void rac4_mounted_puff_update(gaddr particle);
/* In a draw callback: an effect picture that lies level about the point at `at`. */
void rac4_mounted_square(gaddr at, float half, float turn, int picture, uint32_t colour);

/* A glow of a colour at `at` for a moment. */
void rac4_mounted_glow(gaddr at, gaddr still, float size, uint32_t colour);

/* What an update makes from here on is of level `level`, as if a creature of it did. Returns the level it was. */
int rac4_make_as_of(int level);

/* foreign_arrive.c: the effect one appears with, a moby fastened to it (bone_effect_update), and the
 * opacity of one not seen through. */
#define RAC4_ARRIVAL 0x1E29
#define RAC4_SOLID 0x80u

/* In the program that has the effect: `moby`, which was set up, appears with it. */
void rac4_appear(gaddr moby);
/* After an update of `moby`, which may make it or its parts solid (a Landstalker's body), and each frame:
 * the parts of those that appear. */
void rac4_appear_updated(gaddr moby);
void rac4_appear_tick(void);
/* Whether the glows of one that appears are made now. */
int rac4_glowing(void);

/* foreign_side.c: puts `moby` on the side noted for it, which its own code sets each time it starts
 * over; called after each of its updates. */
void rac4_apply_side(gaddr moby);

/* foreign_side.c: lets those who look for a hero find the heroes of a match; called in the loaded program
 * before the update of a moby made by a mod. */
void rac4_list_heroes(void);

/* Returns how many times its own damage a hit by `attacker` does. */
float rac4_damage_times(gaddr attacker);

/* Returns the flags a hit by `attacker` on `moby` is queued with: `flags`, and that of a kind that counts for
 * `moby` where a mod has the two fight. */
int rac4_hit_flags(gaddr moby, gaddr attacker, int flags);

/* Returns the place of the next hit in the queue, and does the above with those put there since `first` was
 * it: a collision query's (foreign_side.c). */
uint32_t rac4_hits_next(void);
void rac4_told_hits(uint32_t first);

/* openrac_game_play's calls of the same names. */
int32_t rac4_moby_damage(int32_t slot, float times);
int32_t rac4_moby_follow(int32_t slot, int32_t enabled);
int32_t rac4_moby_fight_all(int32_t slot, int32_t enabled);

/* This console's hero, in the loaded level's program and in a foreign one while that runs; 0 for none. */
gaddr rac4_hero_here(void);

#endif
