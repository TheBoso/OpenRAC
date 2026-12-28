// Who and what a planet has of its own, besides its ground and its buildings: its enemies, its crates and the
// rest of its mobys, as things of a course that is there.
#pragma once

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

// Those of a sort that are near a place and not on the course yet, the nearest first, no more than the course
// has room for.
std::vector<Thing> residents_near(const std::vector<Resident>& all, const Course& course, const Vec& place, ResidentSort sort);

}  // namespace annihilation
