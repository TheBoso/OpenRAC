// The ground round the hero that somebody can walk to him over: found from where he stands, step by step, a part of it
// each tick. It asks for the ground and for what is in between, and needs no game.
#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <unordered_set>
#include <vector>

#include "toy.hpp"

namespace sandbox {

class Walk {
public:
    // The ground to walk on at a place, from so far over it to so far under it: nullopt for none, or for ground that
    // kills or that nobody can stand on. And whether nothing is between two places.
    using Floor = std::function<std::optional<Vec>(const Vec& at, float up, float down)>;
    using Clear = std::function<bool(const Vec& from, const Vec& to)>;

    // Looks further: all within `most` of the hero, and again when he has moved.
    void tick(const Vec& hero, float least, float most, const Floor& floor, const Clear& clear);
    void clear() { *this = Walk(); }
    // Where one can stand, as last found.
    const std::vector<Vec>& places() const { return found_; }
    // Whether it has looked at all there is, for now.
    bool whole() const { return whole_; }

private:
    void start(const Vec& hero, const Floor& floor);
    bool enough(float least) const;

    std::vector<Vec> found_, next_;
    std::deque<Vec> edge_;                    // those whose neighbours are still to be looked at
    std::unordered_set<std::uint64_t> seen_;
    Vec from_, middle_;                       // where the hero was for each of the two
    float most_ = 0;
    int age_ = 0;
    bool looking_ = false, whole_ = false;
    bool leaps_ = false;                      // where no walk leads on: over what the hero can jump and drop
};

}  // namespace sandbox
