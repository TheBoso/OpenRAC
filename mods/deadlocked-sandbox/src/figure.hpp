// Pictures of the game's mobys for the menu's tiles, made while it runs from the player's own extracted levels:
// the mod ships none. No game in here.
#pragma once

#include <filesystem>
#include <optional>

#include "model.hpp"
#include "pixels.hpp"

namespace sandbox {

// A moment of one of a class's sequences.
struct Stance {
    int sequence = 0, key = 0;
};
// How moby `oclass` is while it does nothing, as far as is known: else as its first sequence starts.
Stance rest_of(int oclass);

// Moby `oclass` of a level as it is at `stance`, all of it; none where the level has no model
// of it. `palette`: which of its class's palettes it is in, 0 for its own.
std::optional<Mesh> figure_of(const std::filesystem::path& levels, int oclass, int level, int palette = 0, const Stance& stance = {});
Picture figure_portrait(const std::filesystem::path& levels, int oclass, int level, int width, int height, int palette = 0);
// The same of moby `oclass` of another game's level, by the numbers it has there.
Picture mounted_portrait(const std::filesystem::path& levels, int oclass, int level, int width, int height);

}  // namespace sandbox
