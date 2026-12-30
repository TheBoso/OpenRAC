// What the player has got to in their game: put aside for as long as a run of Roguelike Mode lasts, in which they begin
// with nothing, and given back after it. It is what the game itself saves, by the places its save has it from; the save
// on the card is not touched. The addresses' names are the decomp's.
#pragma once

#include <cstdint>
#include <openrac/mod.hpp>
#include <vector>

namespace sandbox {

class Loadout {
public:
    explicit Loadout(openrac::Mod& mod) : mod_(mod) {}

    // In a level.
    void keep();
    bool kept() const { return !kept_.empty(); }
    // No weapons and gadgets but the wrench, no armour, no experience, no bolts. What he needs to walk and jump stays.
    void strip();
    // What a level gives him as it begins goes again.
    void take_gadgets(const std::vector<int>& but) const;
    // As it was: before the level he goes back to is loaded, and again once he is there, for the last level puts its own
    // away as he leaves. `there`: the level it is by then, whose own is left as it loaded, or -1.
    void give_back(int there);
    void forget() { kept_.clear(); }

    void set_bolts(int bolts) const;
    int bolts() const;
    // The planets' first scenes are over with, and those on the way.
    void skip_scenes() const;
    // His own ship would take him away from the planet.
    void close_ship() const;

private:
    openrac::Mod& mod_;
    std::vector<std::vector<std::uint8_t>> kept_;
};

}  // namespace sandbox
