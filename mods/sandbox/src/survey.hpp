// All the ground that can be got to from a place, both ways, over what the hero jumps: where the things of Roguelike
// Mode stand and its enemies come. It asks for the ground and for what is in between, as walk.hpp does, and needs no game.
#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <unordered_map>
#include <vector>

#include "rogue.hpp"
#include "walk.hpp"

namespace sandbox {

class Survey {
public:
    struct Place {
        Vec at;
        float way = 0;          // how far one goes to it from the start
        int open = 0;           // ways on from it, of four: an edge has fewer
    };
    void start(const Vec& from, const Walk::Floor& floor);
    // A part of it. False once there is no more.
    bool tick(const Walk::Floor& floor, const Walk::Clear& clear);
    bool busy() const { return !edge_.empty(); }
    const std::vector<Place>& places() const { return places_; }
    float farthest() const { return farthest_; }

    // One of them between two parts of the farthest way (or of what is far enough on a large planet), so far from all of `others`, that `room` takes. As near to
    // that as there is where none is so far from them.
    std::optional<Vec> pick(rogue::Dice& dice, float least, float most, float apart, const std::vector<Vec>& others, const std::function<bool(const Vec&)>& room) const;
    // One so far from a point as the crow flies.
    std::optional<Vec> round(rogue::Dice& dice, const Vec& middle, float least, float most, const std::function<bool(const Vec&)>& room) const;

private:
    std::vector<Place> places_;
    std::deque<std::size_t> edge_;
    std::unordered_map<std::uint64_t, std::size_t> seen_;
    float farthest_ = 0;
};

}  // namespace sandbox
