// Enemies that wait for something of their own level (a trigger, a leader, a path) before they fight.
// There is none of it in the arena, so once one has set itself up it is put past the wait.
#pragma once

#include <openrac/mod.hpp>

namespace annihilation {

// Both do nothing for a class that needs none of it: the first before an enemy's first update, the
// second once it has had a few.
void prepare(const openrac::Memory& memory, openrac::gaddr moby, int oclass);
void wake(const openrac::Memory& memory, openrac::gaddr moby, int oclass);

// The arena's bosses multiply their health by the hero's level there (annihilation_scale_curve) as they start, up to
// 68 times, in 16 bits. What is asked for goes in once they have: before, it can come out below 0, and they are then
// taken back to their pool as dead, where nothing hits them, while they go on fighting.
bool raises_own_health(int oclass);

// How high over the floor one of a class that hovers is put, 0 for one that stands.
float hovers(int oclass);
// How high over the ground it finds under it such a one keeps from now on.
void hover(const openrac::Memory& memory, openrac::gaddr moby, float up);
// Lets a walker of another level over the rims of the arena's floor discs, once it is set up.
void let_over_rims(const openrac::Memory& memory, openrac::gaddr moby);
// Each tick of one that fights: takes a Crash-Test Sprayer near enough for its flame to reach, and calls an arena boss
// back that waits for a partner it does not have.
void step_in(const openrac::Memory& memory, openrac::gaddr moby);

// Takes away the shells the Twins threw that have nobody left who threw them: each looks at them again while it is in
// the air (mortar_shell_pick_landing), and at home they are never gone. Each tick, after those who died are.
void clear_shells(openrac::Mod& mod);

}  // namespace annihilation
