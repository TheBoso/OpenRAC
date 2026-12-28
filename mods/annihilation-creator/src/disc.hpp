// The player's own disc, as OpenRAC keeps it beside the game: what a level's makers wrote down for it is read
// from there. No game in here.
#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace annihilation {

// The game's packing undone; empty for anything that is not packed so, or broken.
std::vector<std::uint8_t> unpacked(const std::vector<std::uint8_t>& packed);

// What level `number` has of mobys, places and texts (its gameplay file), empty where there is none.
std::vector<std::uint8_t> level_data(const std::filesystem::path& disc, int number);

}  // namespace annihilation
