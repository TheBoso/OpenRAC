// What the hero has to do on a course that has objectives, one after another (course.hpp): when each is done,
// who the player is shown the way to, and the line about it. The canyon and everything else of a course is in
// arena_course.cpp.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "arena.hpp"
#include "arena_memory.hpp"

namespace annihilation {
namespace {

using namespace level7;

constexpr float kUpLeast = 6.0f;                 // of a place to reach, up and down
constexpr float kFrom = 1.0f, kDown = 6.0f;      // how far over and under the hero there is a floor to go on from
constexpr float kLeftBehind = 45.0f;             // units from the hero: an ally comes after then,
constexpr float kBeside = 4.0f, kBehind = 2.2f;  // so far from the hero, and so far round
constexpr int kFollows = 30;                     // ticks until it does
constexpr float kUp = 1.2f, kTallest = 20.0f;     // from a place up, and over the head of anyone the game has a ball round
constexpr gaddr kBallUp = 0x08, kBallRadius = 0x0C;

float away_from(const openrac_pose& hero, const float (&at)[3]) {
    return length(Vec{hero.position[0] - at[0], hero.position[1] - at[1], hero.position[2] - at[2]});
}

}  // namespace

void Arena::begin_orders() {
    run_.objective = challenge_.course->objectives.empty() ? -1 : 0;
    run_.on_it = 0;
    run_.aim.reset();
}

bool Arena::floor_at(const float (&position)[3], float (&floor)[3]) const {
    const float from[3] = {position[0], position[1], position[2] + kFrom}, to[3] = {position[0], position[1], position[2] - kDown};
    return first_hit(mod_, from, to, kSolid, 0, floor);
}

// Behind the hero, each of several at a place of its own. False without a floor there.
bool Arena::beside(const openrac_pose& hero, int index, float (&floor)[3]) const {
    const float round = hero.rotation[2] + 3.1415927f + (static_cast<float>(index % 5) - 2.0f) * (kBehind / 4);
    return floor_at({hero.position[0] + std::cos(round) * kBeside, hero.position[1] + std::sin(round) * kBeside, hero.position[2]}, floor);
}

void Arena::run_orders(const openrac_pose& hero) {
    const auto& list = challenge_.course->objectives;
    const Objective& now = list[static_cast<std::size_t>(run_.objective)];
    ++run_.on_it;
    call_after(hero);
    aim_at(hero);
    bool done = false;
    switch (now.goal) {
        case Objective::Goal::Reach: {
            float middle[3];
            Track::place(now.spot, middle);
            const float within = static_cast<float>(now.within);
            done = std::hypot(hero.position[0] - middle[0], hero.position[1] - middle[1]) < within && std::fabs(hero.position[2] - middle[2]) < std::max(within, kUpLeast);
            break;
        }
        case Objective::Goal::Defeat: done = !held(); break;
        case Objective::Goal::Hold: done = run_.on_it >= now.seconds * 60; break;
    }
    if (!done) return;
    if (run_.objective + 1 == static_cast<int>(list.size())) return end_course("You won! \"" + challenge_.name + "\" complete.", true);
    ++run_.objective;
    run_.on_it = 0;
    // From here on after a fall, where there is something to stand on.
    const float here[3] = {hero.position[0], hero.position[1], hero.position[2]};
    float floor[3];
    if (!floor_at(here, floor)) return;
    run_.from = Track::spot_at(floor);
    run_.from->turn = turned((hero.rotation[2] - Track::yaw({})) * 57.29578f);
    run_.checkpoint = -1;
}

// The hero's own of an objective, as a squad, do not stay behind: one that is far away teleports after.
void Arena::call_after(const openrac_pose& hero) {
    const auto& memory = mod_.memory();
    const float here[3] = {hero.position[0], hero.position[1], hero.position[2]};
    for (auto fighter = fighters_.begin(); fighter != fighters_.end(); ++fighter) {
        // A dropship brings its own.
        if (!fighter->ally || fighter->came < 0 || fighter->brought != -1 || Bosses::lands_crew(fighter->oclass)) continue;
        Coming& each = coming_[static_cast<std::size_t>(fighter->came)];
        const gaddr place = moby(fighter->slot) + kPosition;
        const float at[3] = {memory.read<float>(place), memory.read<float>(place + 4), memory.read<float>(place + 8)};
        if (each.placed.objective == 0 || away_from(hero, at) < kLeftBehind) continue;
        float floor[3];
        if (!beside(hero, fighter->came, floor) && !floor_at(here, floor)) return;
        const float turn = each.placed.spot.turn;
        each.placed.spot = Track::spot_at(floor);
        each.placed.spot.turn = turn;
        each.here = false;
        each.pause = kFollows;
        // It is the same one.
        if (each.left >= 0) ++each.left;
        each.placed.objective = run_.objective + 1;
        drop_part(*fighter);
        mod_.moby_kill(fighter->slot);
        fighters_.erase(fighter);
        return;
    }
}

int Arena::left_to_defeat() const {
    int left = static_cast<int>(std::count_if(fighters_.begin(), fighters_.end(), [](const Fighter& each) { return each.required; }));
    // One that leaves only counts for those aboard.
    for (const Ship& ship : ships_) left += aboard(ship) - (ship.leaves && aboard(ship) > 0 ? 1 : 0);
    for (const Coming& each : coming_)
        if (each.placed.counts() && each.left > 0 && each.placed.objective <= run_.objective + 1) left += each.left * heads_of(each.placed.group);
    return left;
}

// A place to reach; or the nearest of those there are to fight, and without one the nearest place that some come to.
void Arena::aim_at(const openrac_pose& hero) {
    const auto& memory = mod_.memory();
    const Objective& now = challenge_.course->objectives[static_cast<std::size_t>(run_.objective)];
    const bool defeat = now.goal == Objective::Goal::Defeat;
    float best[3];
    Track::place(now.spot, best);
    float least = 1e9f, up = kUp;
    const auto nearer = [&](const float (&at)[3], float over = kUp) {
        const float away = away_from(hero, at);
        if (away >= least) return;
        least = away;
        up = over;
        std::copy(at, at + 3, best);
    };
    if (now.goal != Objective::Goal::Reach) {
        for (const Fighter& each : fighters_) {
            if (each.ally || (defeat && !each.required)) continue;
            const gaddr one = moby(each.slot), place = one + kPosition;
            const float foot = memory.read<float>(place + 8), top = memory.read<float>(one + kBallUp) + memory.read<float>(one + kBallRadius) * 0.8f - foot;
            nearer({memory.read<float>(place), memory.read<float>(place + 4), foot}, top > kUp && top < kTallest ? top : kUp);
        }
        if (least > 1e8f)
            for (const Coming& each : coming_) {
                if (each.placed.ally || each.left == 0 || each.placed.objective > run_.objective + 1 || (defeat && !each.placed.counts())) continue;
                float at[3];
                Track::place(each.placed.spot, at);
                nearer(at);
            }
    }
    run_.away = away_from(hero, best);
    run_.aim = Aim{{best[0], best[1], best[2] + up}, now.goal};
}

// "Defeat them all: 7 left", "Hold out: 0:23", "Go there: 45 away".
std::string Arena::order_status() const {
    const Objective& now = challenge_.course->objectives[static_cast<std::size_t>(run_.objective)];
    char text[32];
    if (now.goal == Objective::Goal::Defeat) std::snprintf(text, sizeof text, "%d left", left_to_defeat());
    else if (now.goal == Objective::Goal::Reach) std::snprintf(text, sizeof text, "%d away", static_cast<int>(run_.away));
    else {
        const int left = std::max(0, now.seconds - run_.on_it / 60);
        std::snprintf(text, sizeof text, "%d:%02d", left / 60, left % 60);
    }
    return order_of(now) + ": " + text;
}

}  // namespace annihilation
