// The hand: points at what is there, picks it up, moves, turns and sizes it, and has all that can be done with one
// thing at a right click.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "geometry.hpp"
#include "letters.hpp"
#include "slate.hpp"
#include "spawnmenu.hpp"
#include "toybox.hpp"

namespace sandbox {

class Hand {
public:
    Hand(Toybox& box, const Letters& letters) : box_(box), letters_(letters) {}

    void tick(const Hands& hands, const Eye& eye, const Vec& hero, bool pad, Slate& slate);
    // What was in it stays where it is.
    void leave();
    bool busy() const { return carrying_ || lines_.on(); }
    std::string take_note() { return std::exchange(note_, {}); }
    Noise take_noise() { return std::exchange(noise_, Noise::None); }
    // The spawner whose settings are asked for, below 0: none.
    int take_edit() { return std::exchange(edit_, -1); }
    // Who the player asks to be.
    Toybox::Pick take_guise() { return std::exchange(guise_, {}); }

private:
    void begin(const Ray& ray);
    void carry(const Hands& hands, const Ray& ray);
    void ask(const Hands& hands, const Vec& hero);
    void ask_spawner(const Hands& hands, const Vec& hero, const Stood& one);
    Toybox::Pick label_spawners(const Hands& hands, const Eye& eye, Slate& slate) const;

    Toybox& box_;
    const Letters& letters_;
    Lines lines_;
    Toybox::Pick pick_;
    bool carrying_ = false;
    Vec off_;                       // of its place, from where it was taken
    float lift_ = 0;                // over the ground
    std::vector<Lines::Zone> zones_;
    std::string note_;
    int edit_ = -1;
    Toybox::Pick guise_;
    Noise noise_ = Noise::None;
};

}  // namespace sandbox
