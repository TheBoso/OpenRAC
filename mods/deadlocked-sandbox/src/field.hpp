// The flat map: a plain field with a wall round it, made here. No game in here (flat.cpp puts it into a level).
#pragma once

#include <cstdint>
#include <vector>

#include "model.hpp"

namespace sandbox {

inline constexpr int kFlatMap = 0;                // its number among the planets
inline constexpr float kFieldHalf = 120.0f;       // units from its middle to its wall
inline constexpr float kFieldWall = 12.0f;        // how high that is

// Around the middle of its ground.
Mesh field_mesh();
// The same where `middle` is, as the game's collision reads it (grid.hpp).
std::vector<std::uint8_t> field_ground(const Vec& middle);

}  // namespace sandbox
