// The player goes about as a creature of a mounted game: the pad is its, the camera is on it, and the hero is with it,
// unseen and hurt by nothing, until it is dead or the player leaves it (openrac_api.moby_play_as).
#pragma once

#include <cstdint>
#include <openrac/mod.hpp>
#include <string>

#include "toybox.hpp"

namespace sandbox {

class Guise {
public:
    Guise(openrac::Mod& mod, Toybox& box) : mod_(mod), box_(box) {}

    bool on() const { return pick_.id >= 0; }
    // Says what the player is to know, or why not.
    std::string begin(const Toybox::Pick& pick);
    void end();
    // What the pad says: the stick, to the right and ahead, and its buttons.
    struct Pad {
        float right = 0, ahead = 0;
        std::uint32_t held = 0, pressed = 0;
    };
    // Each tick of play; `yaw`: where the camera looks. Returns what the player is to know.
    std::string tick(const Pad& pad, float yaw);
    // The hero is where it is: each tick, and about the hero's own update.
    void hold_hero() const;
    // Another level: it is gone.
    void forget();

private:
    std::string button(std::uint32_t which, const char* name) const;
    void show_hero(bool shown) const;
    void look(const openrac_play_as& who);

    openrac::Mod& mod_;
    Toybox& box_;
    Toybox::Pick pick_;
    Side side_ = Side::Enemy;    // the one it was on before
    int deaf_ = 0;              // ticks without an answer: one that has just been made has none yet
    bool told_ = false;
    bool flies_ = false;
    bool away_ = false;         // the camera is the mod's: farther from it than from the hero
    Vec seen_;                  // where it was when the game's camera looked at it last
};

// Whether one can be played as: a creature of another game.
bool has_guise(const Toy& toy);

}  // namespace sandbox
