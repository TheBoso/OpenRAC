// Enemies that wait for something of their own level (a trigger, a leader, a path) before they fight.
// There is none of it in the arena, so once one has set itself up it is put past the wait.
#pragma once

#include <openrac/mod.hpp>

namespace annihilation {

// Both do nothing for a class that needs none of it: the first before an enemy's first update, the
// second once it has had a few.
void prepare(const openrac::Memory& memory, openrac::gaddr moby, int oclass);
void wake(const openrac::Memory& memory, openrac::gaddr moby, int oclass);

// How high over the floor one of a class that hovers is put, 0 for one that stands.
float hovers(int oclass);
// How high over the ground it finds under it such a one keeps from now on.
void hover(const openrac::Memory& memory, openrac::gaddr moby, float up);
// Lets a walker of another level over the rims of the arena's floor discs, once it is set up.
void let_over_rims(const openrac::Memory& memory, openrac::gaddr moby);
// Each tick of one that fights: takes a Crash-Test Sprayer near enough for its flame to reach.
void step_in(const openrac::Memory& memory, openrac::gaddr moby);

}  // namespace annihilation
