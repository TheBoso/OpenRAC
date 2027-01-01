// A place, and a thing of the levels' scenery that stands at one. Nothing of the game in here.
#pragma once

#include <cmath>

namespace sandbox {

// In the game's units, from where the sandbox counts (toybox.hpp): x, y and up; and the way it faces, in degrees to the
// left of straight ahead.
struct Spot {
    float at[3] = {0, 0, 0};
    float turn = 0;

    bool operator==(const Spot& o) const { return at[0] == o.at[0] && at[1] == o.at[1] && at[2] == o.at[2] && turn == o.turn; }
};

// What a level's scenery is of: a building or a rock, a tie as the level files call it; a plant or another small thing, a
// shrub; or an area, a square of the ground with all that stands there (area.hpp).
enum class ScenerySort { Structure, Detail, Area };

// The nearest of 0 to 359 degrees.
inline float turned(float degrees) {
    const float whole = std::fmod(std::round(degrees), 360.0f);
    return whole < 0 ? whole + 360.0f : whole;
}

}  // namespace sandbox
