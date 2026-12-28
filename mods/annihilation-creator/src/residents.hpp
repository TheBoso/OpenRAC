// Who and what a planet has of its own, besides its ground and its buildings: its enemies, its crates and the
// rest of its mobys, as things of a course that is there.
#pragma once

#include <functional>
#include <vector>

#include "builder.hpp"
#include "catalogue.hpp"
#include "scenery.hpp"

namespace annihilation {

// The enemy a class is, or is another look of; null for none.
struct Who {
    const Enemy* enemy = nullptr;
    int look = 0;
};
Who who_is(int oclass);

enum class ResidentSort { Enemy, Crate, Object, None };
ResidentSort resident_sort(const Resident& resident, int planet);

// How far from a place they are brought from, in units, and the most of a sort at once.
inline constexpr float kResidentsFrom = 60.0f;
int residents_at_once(ResidentSort sort);

// Marks the enemies and crates that only wait for the level's code to send for them, and are nowhere to be met: they
// stand in rows with no ground below. `floors`: the heights of the ground under a place.
void find_spares(std::vector<Resident>& all, int planet, const std::function<std::vector<float>(const Vec&)>& floors);

// Those of a sort that are near a place and not on the course yet, the nearest first, no more than the course
// has room for. No spares.
std::vector<Thing> residents_near(const std::vector<Resident>& all, const Course& course, const Vec& place, ResidentSort sort);

// The course goes to a planet, 0 for the canyon. The planet's own enemies, crates and scenery are on it then, where they
// stand there, and those of the planet it was on are not, unless something was changed about them. The floors that a new
// course begins with are for the canyon alone.
void go_to(Course& course, int planet, const std::function<const std::vector<Resident>&(int)>& residents);

}  // namespace annihilation
