// The dropships: whom they bring and where, in the arena and on a course. How one flies is in bosses.cpp.
#include <algorithm>
#include <cmath>

#include "arena.hpp"
#include "arena_memory.hpp"

namespace annihilation {
namespace {

using namespace level7;

constexpr int kHatchJoint = 8;
constexpr int kNextOut = 40, kNoRoom = 8 * 60, kNextLoad = 12 * 60;     // ticks
constexpr float kBehind = 5.0f, kAside = 2.2f;  // where they land, from its middle: of one as big as the arena's
constexpr float kArenaSize = 0.5f;
constexpr int kLeapTicks = 45;
constexpr float kLeapHeight = 1.0f;
// Where one comes from on a course: out and up from where it goes, the first of these with nothing between.
constexpr float kFrom[][2] = {{75.0f, 30.0f}, {55.0f, 26.0f}, {40.0f, 24.0f}, {24.0f, 34.0f}};
constexpr int kWays = 12;
constexpr float kOverStop = 7.0f;

}  // namespace

// The ship just made has these to bring. `placed`: of a course.
void Arena::man(int slot, const Group& group, const Placed* placed) {
    Ship ship;
    ship.slot = slot;
    ship.ally = fighters_.back().ally;
    ship.required = group.required && !ship.ally;
    ship.crew = crew_one_by_one(group);
    ship.loads = group.loads;
    ship.leaves = group.leaves;
    ship.size = group.scale * (placed ? 1.0f : kArenaSize);
    if (placed) {
        ship.placed = *placed;
        const auto stop = [&ship](const Spot& spot) {
            float at[3];
            Track::place(spot, at);
            ship.stops.push_back({{at[0], at[1], at[2]}, Track::yaw(spot)});
        };
        stop(placed->spot);
        for (const Spot& each : placed->stops) stop(each);
        // No further than there are any for.
        if (!ship.crew.empty() && ship.loads > 0 && ship.stops.size() > ship.crew.size()) ship.stops.resize(ship.crew.size());
        bosses_.send(slot, ship.stops, ship.size);
    }
    ships_.push_back(std::move(ship));
}

// One of a course flies in from where nothing is in its way.
void Arena::fly_in(int index) {
    Coming& each = coming_[static_cast<std::size_t>(index)];
    float to[3];
    Track::place(each.placed.spot, to);
    const float over[3] = {to[0], to[1], to[2] + kOverStop};
    const float first = static_cast<float>(random_() % 6283) / 1000.0f;
    float from[3] = {to[0], to[1], to[2] + kFrom[0][1]}, hit[3];
    bool clear = false;
    for (const auto& way : kFrom)
        for (int i = 0; i < kWays && !clear; ++i) {
            const float bearing = first + static_cast<float>(i) * 6.2831853f / kWays;
            const float at[3] = {to[0] + std::cos(bearing) * way[0], to[1] + std::sin(bearing) * way[0], to[2] + way[1]};
            clear = !first_hit(mod_, at, over, kSolid, 0, hit);
            if (clear) std::copy(at, at + 3, from);
        }
    const int slot = make(each.placed.group, from, each.placed.ally, &each.placed);
    if (slot < 0) {
        each.pause = kTryAgain;
        if (++each.failed >= kTriesMost) each.left = 0;
        return;
    }
    Fighter& fighter = fighters_.back();
    fighter.required = each.placed.counts();
    fighter.roams = each.placed.roams;
    fighter.came = index;
    fighter.wake_in = kComesIn;
    man(slot, each.placed.group, &each.placed);
    bosses_.start(slot);
    each.here = true;
    each.waited = 0;
    if (each.left > 0) --each.left;
}

// How many of its crew an objective or a round still waits for.
int Arena::aboard(const Ship& ship) const {
    return ship.required ? std::max(0, ship.loads - ship.done) * static_cast<int>(ship.crew.size()) - ship.out : 0;
}

// A dropship that hangs still with its hatch open lets some of its crew out one by one, as many as there is
// room for, and the rest where it goes next. Once they are beaten it brings as many again.
void Arena::unload_dropships() {
    for (std::size_t i = 0; i < ships_.size();) {
        const int slot = ships_[i].slot;
        const auto self = std::find_if(fighters_.begin(), fighters_.end(), [slot](const Fighter& f) { return f.slot == slot && Bosses::lands_crew(f.oclass); });
        if (self == fighters_.end()) {
            // Another may be in its place later.
            for (Fighter& each : fighters_)
                if (each.brought == slot) each.brought = kShipGone;
            ships_.erase(ships_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        unload(ships_[i], *self);
        ++i;
    }
}

void Arena::unload(Ship& ship, Fighter& self) {
    ++ship.pause;
    // Nobody waits for an empty one that is on its way out.
    if (ship.leaves && aboard(ship) == 0) self.required = false;
    const int all = ship.loads > 0 ? static_cast<int>(ship.crew.size()) : 0, stops = std::max(1, static_cast<int>(ship.stops.size()));
    if (!bosses_.unloading(ship.slot)) {
        const bool any = std::any_of(fighters_.begin(), fighters_.end(), [&ship](const Fighter& f) { return f.brought == ship.slot; });
        if (any || ship.done == 0 || ship.done >= ship.loads) ship.pause = 0;
        if (ship.pause < kNextLoad) return;
        ship.pause = ship.out = ship.stop = 0;
        bosses_.unload_again(ship.slot);
        return;
    }
    const int side = static_cast<int>(std::count_if(fighters_.begin(), fighters_.end(), [&ship](const Fighter& f) { return f.ally == ship.ally; }));
    const bool room = ship.placed ? static_cast<int>(fighters_.size()) < kPlacedAtOnce : side < (ship.ally ? allies_most() : challenge_.rules.max_alive);
    // Its share of them.
    const int until = all * (ship.stop + 1) / stops;
    if (ship.pause < kNextOut) return;
    if (ship.out >= until || (!room && ship.pause > kNoRoom)) {
        ship.pause = 0;
        ship.out = until;
        if (++ship.stop < stops && all > 0) return bosses_.unloaded(ship.slot, Bosses::Next::Stop);
        ++ship.done;
        ship.out = 0;
        const bool over = ship.done >= ship.loads;
        return bosses_.unloaded(ship.slot, over && ship.leaves ? Bosses::Next::Leave : Bosses::Next::Fight);
    }
    if (!room) return;
    ship.pause = 0;
    let_out(ship, self.came);
}

// The next of its crew leaps from the hatch, behind it and now to one side and now to the other.
void Arena::let_out(Ship& ship, int came) {
    const auto& memory = mod_.memory();
    const int out = ship.out++;
    const gaddr at = moby(ship.slot);
    float place[3], hatch[3];
    for (gaddr k = 0; k < 3; ++k) place[k] = memory.read<float>(at + kPosition + k * 4);
    if (!mod_.moby_joint_position(ship.slot, kHatchJoint, hatch)) std::copy(place, place + 3, hatch);
    const float yaw = memory.read<float>(at + kYaw), c = std::cos(yaw), s = std::sin(yaw), big = ship.size / kArenaSize;
    const float back = kBehind * big, aside = static_cast<float>(out % 3 - 1) * kAside * big;
    float to[3] = {place[0] - c * back - s * aside, place[1] - s * back + c * aside, 0};
    Group one = ship.crew[static_cast<std::size_t>(out)];
    one.required = ship.required;
    std::optional<Placed> placed;
    if (ship.placed) {
        // Where there is a floor: beside it, under it, or where it was sent.
        const Vec& stop = ship.stops[static_cast<std::size_t>(ship.stop)].at;
        const float under[3] = {place[0] + static_cast<float>(out % 3 - 1), place[1] + static_cast<float>(out / 3 % 3 - 1), stop.z}, there[3] = {to[0], to[1], stop.z};
        float floor[3] = {stop.x, stop.y, stop.z};
        if (!floor_at(there, floor) && !floor_at(under, floor)) std::copy(&stop.x, &stop.x + 3, floor);
        std::copy(floor, floor + 3, to);
        placed = *ship.placed;
        placed->group = one;
        placed->spot = Track::spot_at(to);
        placed->stops.clear();
    } else {
        const Vec landing = land_in_arena(to[0], to[1]);
        std::copy(&landing.x, &landing.x + 3, to);
    }
    if (make(one, hatch, ship.ally, placed ? &*placed : nullptr) < 0) return;
    Fighter& fighter = fighters_.back();
    fighter.required = one.required;
    fighter.brought = ship.slot;
    fighter.came = came;
    // The marks are of the crew, one by one.
    if (ship.placed && !ship.placed->marks.empty() && one.level == challenge_.course->planet) {
        Placed marked = *placed;
        marked.group = one;
        marked.marks = {ship.placed->marks[static_cast<std::size_t>(out) % ship.placed->marks.size()]};
        if (const Marked* mark = mark_for(marked, 0)) follow(fighter, *mark);
    }
    if (ship.placed && !fighter.marked) {
        fighter.roams = ship.placed->roams;
        std::copy(to, to + 3, fighter.stood);
        fighter.stands = true;
    }
    hold(fighter);
    memory.write<float>(moby(fighter.slot) + kYaw, std::remainder(yaw + 3.1415927f, 6.2831853f));
    leap(fighter, to, kLeapHeight, kLeapTicks, 0);
}

}  // namespace annihilation
