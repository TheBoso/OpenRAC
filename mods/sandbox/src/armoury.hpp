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
    // The same, with what is in his hand staying there and its ammo as it is.
    void set_level(const Arm& arm, int to) const;
    // How far it is on the way to its next level, for the game's own bar under the ammo.
    void show_progress(const Arm& arm, float part) const;
    // Of the weapons in the list, by its item: nullptr for none of them.
    const Arm* find(int item) const;
    int held() const;                    // the item in his hand
    int ammo(const Arm& arm) const;
    int most_ammo(const Arm& arm) const; // 0 for one that needs none
    void set_ammo(const Arm& arm, int to) const;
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
