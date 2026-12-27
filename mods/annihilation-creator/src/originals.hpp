// The arena's own eight courses, to begin one of the player's with. They are read out of the level where
// the player is, off their own disc: this mod brings none of it along.
#pragma once

#include <openrac/mod.hpp>
#include <string>
#include <vector>

#include "challenge.hpp"

namespace annihilation {

// Their names, as the arena's menu has them; none when the player is in another level.
std::vector<std::string> original_names(openrac::Mod& mod);

// One of them, as a course that can be built on.
Challenge original(openrac::Mod& mod, int index);

}  // namespace annihilation
