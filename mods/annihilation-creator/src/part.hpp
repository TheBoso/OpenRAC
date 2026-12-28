// Enemies that hold something their own code gives them on their own level only: the Two-Eyed
// Tyhrranoid's cannon (tyhrranoid_two_eyed_init, which asks for Veldin). It keeps it in its variables, and
// from then on carries it, fires it and takes it along by itself.
#pragma once

#include <openrac/mod.hpp>

namespace annihilation {

struct Part {
    int oclass;
    int part, level;
    int joint;
    openrac::gaddr at[2];
};
// What one of the class holds, null for nothing.
const Part* part_of(int oclass);

// Gives one just made what it holds: that one's slot, -1 for none. The box is the enemy's own ground.
int give_part(openrac::Mod& mod, int slot, int oclass, float scale, const float (&centre)[3], const float (&extent)[3]);
// Takes it away, if it is still there and that enemy's.
void take_part(openrac::Mod& mod, int slot, int oclass, int part);

}  // namespace annihilation
