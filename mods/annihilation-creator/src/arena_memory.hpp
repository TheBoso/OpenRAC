// Where the PAL disc's Annihilation Nation (level 7) keeps what both kinds of challenge need: the names are
// the decomp's.
#pragma once

#include <openrac/mod.hpp>

namespace annihilation::level7 {

using openrac::gaddr;

inline constexpr gaddr kMobys = 0x001DF41C;            // annihilation_moby_base
inline constexpr gaddr kMobysEnd = 0x001DF420;         // annihilation_moby_end
inline constexpr gaddr kTerminal = 0x001DE550;         // arena_terminal_moby
inline constexpr gaddr kFade = 0x001DED50;             // annihilation_screen_fade: 0 clear, 1 black
inline constexpr gaddr kStartSelected = 0x003C0F40;    // arena_start_selected_challenge(terminal)
inline constexpr gaddr kCollLine = 0x003FBBB0;         // coll_line(from, to, flags, but this moby, ?)
inline constexpr gaddr kCollHit = 0x001E8C20;          // annihilation_collision_hit_position
inline constexpr gaddr kCollMoby = 0x001E8C18;         // and the moby that was hit, 0 for the level
inline constexpr int kSolid = 0x02;                    // of its flags: all there is to stand on
inline constexpr gaddr kLights = 0x001EF940;           // the lights on its mobys: sets of 0x40 bytes
inline constexpr gaddr kUpdateBounds = 0x0043CC00;     // moby_update_bounds(moby)
inline constexpr gaddr kHeroTeleport = 0x004F3E70;     // hero_teleport(position, angles, state, whether the camera follows)
inline constexpr int kHeroIdle = 0;

// A moby's fields.
inline constexpr gaddr kState = 0x20, kPosition = 0x10, kVars = 0x68, kClass = 0xAA, kYaw = 0xF8, kRotation = 0xF0, kUpdateFrom = 0x30;
inline constexpr gaddr kUpdate = 0x64;                 // the function that runs it, 0 for none
inline constexpr gaddr kHits = 0x98;                   // the shape it is hit by, 0 when nothing can touch it
inline constexpr gaddr kMode = 0x34;                   // its flags
inline constexpr gaddr kPrevious = 0x94, kTimer = 0x96, kEntered = 0xBE;   // moby_set_state's

// The terminal's states (arena_terminal_update), and its own fields: the slots of the courses' controller
// and of the arena's, the line of the menu that is on, and what its panel says of how it went.
enum { kWaiting = 1, kMenu = 4, kWatching = 6, kShowing = 7, kFadeOut = 8, kFadeIn = 9 };
inline constexpr gaddr kCourseSlot = 0, kControllerSlot = 4, kSelected = 0x38, kOutcome = 0x30, kAllDone = 0x3B;
// The courses' controller (arena_l07_controller_update).
enum { kCourseFading = 2, kCourseRunning = 3 };
inline constexpr int kLost = 0, kWonNoBolts = -1;

// Where the line between the two first meets something, in `hit`. False when nothing is in between.
inline bool first_hit(openrac::Mod& mod, const float (&from)[3], const float (&to)[3], int flags, gaddr but, float (&hit)[3]) {
    const auto& memory = mod.memory();
    const auto line = mod.function_at<int (*)(gaddr, gaddr, int, gaddr, int)>(kCollLine);
    const gaddr ends = mod.guest_block("away", 32);
    if (!line || !ends) return false;
    for (gaddr i = 0; i < 4; ++i) {
        memory.write<float>(ends + i * 4, i < 3 ? from[i] : 1.0f);
        memory.write<float>(ends + 16 + i * 4, i < 3 ? to[i] : 1.0f);
    }
    if (!line(ends, ends + 16, flags, but, 0)) return false;
    for (gaddr i = 0; i < 3; ++i) hit[i] = memory.read<float>(kCollHit + i * 4);
    return true;
}

}  // namespace annihilation::level7
