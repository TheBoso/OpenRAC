#include "walk.hpp"

#include <cmath>

namespace sandbox {
namespace {

constexpr float kStep = 2.0f;                       // from one place to the next
constexpr float kUp = 1.8f, kDown = 2.2f;           // what it may rise and fall by
constexpr float kLeapUp = 3.2f, kLeapDown = 8.0f;
constexpr float kUnderHero = 40.0f;                 // he may be in the air
constexpr float kChest = 1.2f;
constexpr float kMoved = 5.0f;                      // it looks again once he is so far from where he was
constexpr int kOld = 600;                           // or after so many ticks: doors open and bridges come
constexpr int kEachTick = 48;                       // steps
constexpr std::size_t kFew = 6;

std::uint64_t key(const Vec& at) {
    const auto part = [](float value, float size) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(std::floor(value / size + 0.5f)) & 0x1FFFFF); };
    return part(at.x, kStep) | part(at.y, kStep) << 21 | part(at.z, 3.0f) << 42;
}

float across(const Vec& a, const Vec& b) { return std::hypot(a.x - b.x, a.y - b.y); }

}  // namespace

void Walk::start(const Vec& hero, const Floor& floor) {
    const auto under = floor(hero, 1.0f, kUnderHero);
    if (!under) return;
    looking_ = true;
    from_ = hero;
    next_.clear();
    seen_.clear();
    edge_.assign(1, *under);
    seen_.insert(key(*under));
}

bool Walk::enough(float least) const {
    std::size_t far = 0;
    for (const Vec& each : next_)
        if (length(each - from_) >= least && ++far >= kFew) return true;
    return false;
}

void Walk::tick(const Vec& hero, float least, float most, const Floor& floor, const Clear& clear) {
    ++age_;
    const bool moved = length(hero - middle_) > kMoved;
    if (!looking_ && (!whole_ || moved || age_ > kOld || most != most_)) {
        // The next time it tries it without leaps first.
        if (whole_ && moved) leaps_ = false;
        most_ = most;
        start(hero, floor);
    }
    if (!looking_) return;
    for (int steps = 0; steps < kEachTick && !edge_.empty(); steps += 4) {
        const Vec at = edge_.front();
        edge_.pop_front();
        for (int k = 0; k < 4; ++k) {
            const Vec to = at + Vec{k == 0 ? kStep : k == 1 ? -kStep : 0, k == 2 ? kStep : k == 3 ? -kStep : 0, 0};
            if (across(to, from_) > most_) continue;
            const auto there = floor(to, leaps_ ? kLeapUp : kUp, leaps_ ? kLeapDown : kDown);
            if (!there || seen_.count(key(*there))) continue;
            // Over the higher of the two, for the edge of a step is in between.
            const float over = std::fmax(at.z, there->z) + kChest;
            if (!clear({at.x, at.y, at.z + kChest}, {at.x, at.y, over + 0.01f}) || !clear({at.x, at.y, over}, {there->x, there->y, over})) continue;
            seen_.insert(key(*there));
            next_.push_back(*there);
            edge_.push_back(*there);
        }
    }
    if (!edge_.empty()) return;
    looking_ = false;
    if (!leaps_ && !enough(least)) {
        leaps_ = true;
        return start(from_, floor);
    }
    found_.swap(next_);
    middle_ = from_;
    whole_ = true;
    age_ = 0;
}

}  // namespace sandbox
