// Pictures of the game's mobys for the menu's tiles, made while it runs from the player's own extracted levels:
// the mod ships none. No game in here.
#pragma once

#include <filesystem>
#include <optional>

#include "model.hpp"
#include "pixels.hpp"

namespace sandbox {

// Moby `oclass` of a level as it stands at the start of an animation, all of it; none where the level has no model
// of it.
std::optional<annihilation::Mesh> figure_of(const std::filesystem::path& levels, int oclass, int level);
annihilation::Picture figure_portrait(const std::filesystem::path& levels, int oclass, int level, int width, int height);

}  // namespace sandbox
