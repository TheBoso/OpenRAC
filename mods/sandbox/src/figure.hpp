// Pictures of the game's mobys for the menu's tiles, made while it runs from the player's own extracted levels:
// the mod ships none. No game in here.
#pragma once

#include <filesystem>
#include <optional>

#include "model.hpp"
#include "pixels.hpp"

namespace sandbox {

// Moby `oclass` of a level as it stands at the start of an animation, all of it; none where the level has no model
// of it. `palette`: which of its class's palettes it is in, 0 for its own.
std::optional<annihilation::Mesh> figure_of(const std::filesystem::path& levels, int oclass, int level, int palette = 0);
annihilation::Picture figure_portrait(const std::filesystem::path& levels, int oclass, int level, int width, int height, int palette = 0);

}  // namespace sandbox
