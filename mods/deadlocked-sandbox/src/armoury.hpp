// The hero's weapons and gadgets: what there is, what he has of it, and giving him more, with the mods they take. The
// game keeps all of it in an inventory for each of its players.
#pragma once

#include <openrac/mod.hpp>
#include <string>
#include <vector>

#include "armoury_list.hpp"
#include "catalogue.hpp"

namespace sandbox {

class Armoury {
public:
    explicit Armoury(openrac::Mod& mod) : mod_(mod) {}

    // Empty until the level has its weapons.
    const std::vector<Arm>& all();
    bool has(const Arm& arm) const;
    int level(const Arm& arm) const;
    // He has it, with all its ammo, and a weapon is in his hand.
    void give(const Arm& arm) const;
    void raise(const Arm& arm, int to) const;
    // Every weapon he has gets all its ammo.
    void fill() const;
    // One more of a mod, in the weapon he holds: what came of it.
    std::string fit(const WeaponMod& mod) const;
    void heal() const;
    void tick(bool endless);

private:
    openrac::gaddr inventory() const;
    openrac::gaddr entry(int item) const;
    void fill(const Arm& arm) const;

    openrac::Mod& mod_;
    std::vector<Arm> all_;
    unsigned ticks_ = 0;
};

}  // namespace sandbox
