// What every level has, each at an address of its own: the game's functions that the arena's work needs, and
// its data. The mod names both by where Annihilation Nation has them.
#pragma once

#include <openrac/mod.hpp>

namespace annihilation {

// In the order of shared_data.inc, which has their names in the decomp.
enum class Shared {
    CollLine,       // (from, to, flags, but this moby, ?)
    UpdateBounds,   // (moby)
    HeroTeleport,   // (position, angles, state, whether the camera follows)
    Attach,         // (owner, part, joint, flags)
    RosterAdd,      // (moby, side)
    ClassChange,    // (moby, class, the class whose moves it has)
    SoundsStop,     // (sound, moby)
    ItemRequest,    // (item)
    Explosion,
    Blend,          // (moby, sequence, keyframe, ticks)
    QueueGet,       // (moby, kinds, keep): OpenRAC gives the hit the damage of who made it here
    RecordMotion,   // (record, movement, old angles, new angles)
    ParticleFree,   // (particle)
    FadeStart,      // (moby, place, turn, goes, then six numbers)
    ItemGive,       // (item)
    TextGet,        // (number): the game's own words, in the player's language
    SoundPlay,      // (sound, moby or 0, ?)
    ClassSound,     // (which of the class's, flags, moby, class)
    SpherePush,     // (middle, flags, but this moby, radius)
    Point,          // (moby, point, to): where one of its points is
    BoltsShow,      // (frames): the game's own counter, for so long
    HealthShow,     // (frames): its health bar
    SetText,        // (one of the elements of its menus and HUD, text)
    Count,
};

// The loaded level's, nullptr when it has none.
void* shared_function(const openrac::Mod& mod, Shared which);

template <class Fn>
Fn shared(const openrac::Mod& mod, Shared which) {
    return reinterpret_cast<Fn>(shared_function(mod, which));
}

// Where the loaded level has what the arena has at `address`.
inline openrac::gaddr here(const openrac::Mod& mod, openrac::gaddr address) { return mod.relocate_level(7, address); }

// The moby in `slot` of the level's list, the end of those the level placed, which come first, and the
// end of the list, with those made since.
inline constexpr openrac::gaddr kMobySize = 0x100;
openrac::gaddr moby_in(const openrac::Mod& mod, int slot);
openrac::gaddr mobys_end(const openrac::Mod& mod);
openrac::gaddr every_mobys_end(const openrac::Mod& mod);

}  // namespace annihilation
