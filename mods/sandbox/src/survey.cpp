#include "survey.hpp"

#include <algorithm>
#include <cmath>

namespace sandbox {
namespace {

constexpr float kStep = 2.5f;                       // from one place to the next
constexpr float kLeap = 2.9f;                       // what he gets up with two jumps, and so down as well
constexpr float kUnder = 40.0f, kChest = 1.2f;
constexpr int kEachTick = 160;                      // places a tick looks on from
constexpr std::size_t kPlacesMost = 6000;
constexpr int kTries = 60;
constexpr float kReach = 150.0f;                    // what is to be found is no farther from the start, however large the planet

std::uint64_t key(const Vec& at) {
    const auto part = [](float value, float size) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(std::floor(value / size + 0.5f)) & 0x1FFFFF); };
    return part(at.x, kStep) | part(at.y, kStep) << 21 | part(at.z, 3.0f) << 42;
}

float nearest(const Vec& at, const std::vector<Vec>& others) {
    float least = 1.0e9f;
    for (const Vec& each : others) least = std::min(least, length(each - at));
    return least;
}

}  // namespace

void Survey::start(const Vec& from, const Walk::Floor& floor) {
    *this = Survey();
    const auto under = floor(from, 1.5f, kUnder);
    if (!under) return;
    places_.push_back({*under, 0, 0});
    seen_[key(*under)] = 0;
    edge_.push_back(0);
}

bool Survey::tick(const Walk::Floor& floor, const Walk::Clear& clear) {
    for (int i = 0; i < kEachTick && !edge_.empty(); ++i) {
        const std::size_t from = edge_.front();
        edge_.pop_front();
        const Vec at = places_[from].at;
        for (int k = 0; k < 4; ++k) {
            const Vec to = at + Vec{k == 0 ? kStep : k == 1 ? -kStep : 0, k == 2 ? kStep : k == 3 ? -kStep : 0, 0};
            const auto there = floor(to, kLeap, kLeap);
            if (!there) continue;
            const auto known = seen_.find(key(*there));
            // Over the higher of the two, for the edge of a step is in between.
            const float over = std::fmax(at.z, there->z) + kChest;
            if (!clear({at.x, at.y, at.z + 0.4f}, {at.x, at.y, over + 0.01f}) || !clear({at.x, at.y, over}, {there->x, there->y, over}) || !clear({there->x, there->y, over}, {there->x, there->y, there->z + 0.4f})) continue;
            ++places_[from].open;
            if (known != seen_.end() || places_.size() >= kPlacesMost) continue;
            const float way = places_[from].way + kStep;
            seen_[key(*there)] = places_.size();
            edge_.push_back(places_.size());
            places_.push_back({*there, way, 0});
            farthest_ = std::max(farthest_, way);
        }
    }
    return !edge_.empty();
}

std::optional<Vec> Survey::pick(rogue::Dice& dice, float least, float most, float apart, const std::vector<Vec>& others, const std::function<bool(const Vec&)>& room) const {
    if (places_.empty()) return std::nullopt;
    std::optional<Vec> best;
    float best_far = -1;
    const float whole = std::min(farthest_, kReach);
    // They are in the order of how far they are.
    const auto end = std::partition_point(places_.begin(), places_.end(), [whole](const Place& each) { return each.way <= whole; });
    const int count = std::max(1, static_cast<int>(end - places_.begin()));
    for (int i = 0; i < kTries * 4; ++i) {
        const Place& one = places_[static_cast<std::size_t>(dice.below(count))];
        // From half of the tries on wherever there is room.
        const bool strict = i < kTries * 2;
        if (one.way > whole || (strict && (one.way < whole * least || one.way > whole * most || one.open < 4))) continue;
        const float far = nearest(one.at, others);
        if (far <= best_far || !room(one.at)) continue;
        best = one.at;
        best_far = far;
        if (far >= apart) break;
    }
    return best;
}

std::optional<Vec> Survey::round(rogue::Dice& dice, const Vec& middle, float least, float most, const std::function<bool(const Vec&)>& room) const {
    std::vector<std::size_t> all;
    for (std::size_t i = 0; i < places_.size(); ++i)
        if (const float far = length(places_[i].at - middle); far >= least && far <= most) all.push_back(i);
    for (int i = 0; i < kTries / 3 && !all.empty(); ++i) {
        const Vec& at = places_[all[static_cast<std::size_t>(dice.below(static_cast<int>(all.size())))]].at;
        if (room(at)) return at;
    }
    return std::nullopt;
}

}  // namespace sandbox
