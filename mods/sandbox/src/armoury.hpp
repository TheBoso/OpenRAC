// The hero's weapons and gadgets: what there is, by the names the game has for them in the player's language, what
// the hero has of it, and how to give it. The addresses' names are the decomp's.
#pragma once

#include <openrac/mod.hpp>
#include <vector>

#include "armoury_list.hpp"

namespace sandbox {

class Armoury {
public:
    explicit Armoury(openrac::Mod& mod) : mod_(mod) {}

    // Read once, in a level. Empty where the game does not have them where the mod knows them.
    const std::vector<Arm>& all();
    bool has(const Arm& arm) const;
    int level(const Arm& arm) const;     // from 1 on
    // It is the hero's from now on, and in hand.
    void give(const Arm& arm) const;
    void raise(const Arm& arm, int to) const;
    // All that the hero has is full again.
    void fill() const;
    // Fills it again before it is empty.
    void tick(bool endless);

private:
    openrac::gaddr row(int item) const;
    openrac::Mod& mod_;
    std::vector<Arm> all_;
    unsigned ticks_ = 0;
};

}  // namespace sandbox
