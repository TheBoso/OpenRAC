// Plays another level's music in the arena. The game knows a level's music by its place in a table that says
// where on the disc each piece is; the arena has four: its menu's, and three that its fights ask for. Those
// three are lent to the music that is wanted, so whatever a fight asks for is that.
#pragma once

#include <openrac/mod.hpp>

#include "music.hpp"

namespace annihilation {

class Jukebox {
public:
    explicit Jukebox(openrac::Mod& mod) : mod_(mod) {}

    // After each of the game's frames. `wanted` is null for the arena's own. `now` is while the menu is up and
    // its music rests: that is what it is heard in the place of. Else the menu's goes on until a fight asks.
    void tick(const Tune* wanted, bool now);
    // The arena's table as it was: the mod is being unloaded.
    void stop();

private:
    static constexpr int kLent = 3, kNumbers = 8;

    bool here() const;
    bool lent() const { return plays_[0] || plays_[1] || plays_[2]; }
    // What is under `index` in the table: null for the arena's own.
    const Tune* under(int index) const;
    // The first of the three with `tune` that is not `but`, -1 for none.
    int with(const Tune* tune, int but) const;
    void lend(int which, const Tune* tune);
    void ask(int index);
    void sound(bool on);

    openrac::Mod& mod_;
    std::uint32_t loads_ = 0;
    const Tune* plays_[kLent] = {};
    std::int32_t before_[kLent][kNumbers] = {};
    int own_ = -1;      // what the arena asked for last,
    int asked_ = -1;    // and what was asked for last, by it or from here
    bool woken_ = false;    // the menu had stopped the music
};

}  // namespace annihilation
