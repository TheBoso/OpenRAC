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
inline constexpr gaddr kUpdateBounds = 0x0043CC00;     // moby_update_bounds(moby)
inline constexpr gaddr kHeroTeleport = 0x004F3E70;     // hero_teleport(position, angles, state, whether the camera follows)
inline constexpr int kHeroIdle = 0;

// A moby's fields.
inline constexpr gaddr kState = 0x20, kPosition = 0x10, kVars = 0x68, kClass = 0xAA, kYaw = 0xF8, kRotation = 0xF0;
inline constexpr gaddr kHits = 0x98;                   // the shape it is hit by, 0 when nothing can touch it
inline constexpr gaddr kMode = 0x34;                   // its flags
inline constexpr gaddr kPrevious = 0x94, kTimer = 0x96, kEntered = 0xBE;   // moby_set_state's

// The terminal's states (arena_terminal_update), and its own fields: the slots of the courses' controller
// and of the arena's, the line of the menu that is on, and what its panel says of how it went.
enum { kWaiting = 1, kMenu = 4, kWatching = 6, kShowing = 7, kFadeOut = 8, kFadeIn = 9 };
inline constexpr gaddr kCourseSlot = 0, kControllerSlot = 4, kSelected = 0x38, kOutcome = 0x30, kAllDone = 0x3B;
inline constexpr int kLost = 0, kWonNoBolts = -1;

}  // namespace annihilation::level7
