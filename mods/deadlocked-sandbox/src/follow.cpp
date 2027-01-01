// Friends who come along with the hero: on their own feet as far as they can, which OpenRAC sees to (moby_follow), and
// by a fade when he is too far away or they are stuck. Part of the toybox.
#include <algorithm>
#include <cmath>

#include "rac4.hpp"
#include "toybox.hpp"

namespace sandbox {
namespace {

using namespace rac4;

// From the hero, in units (about a metre each).
constexpr float kNear = 9.0f, kTooFar = 32.0f, kGivesUp = 13.0f;
constexpr int kLookEvery = 60;                 // ticks: whether it gets on
constexpr float kGetsOn = 1.5f;
constexpr int kStuckLooks = 3, kAgain = 20, kOneFade = 5;
constexpr float kBeside = 3.0f, kStep = 2.6f, kApart = 1.6f, kChest = 1.0f, kUp = 2.5f, kDown = 4.0f, kLands = 2.0f;
constexpr float kRoomMost = 6.0f;
constexpr int kFadeTicks = 24;

Vec hero_at(const openrac_pose& hero) { return {hero.position[0], hero.position[1], hero.position[2]}; }

}  // namespace

void Toybox::follow(const Pick& pick, bool on) {
    Thing* const thing = pick.id >= 0 ? find(pick.id) : nullptr;
    if (!thing) return;
    thing->stood.how.follow = on;
    thing->since = thing->stuck = 0;
    if (!gone(*thing)) mod_.moby_follow(thing->slot, on);
}

// Whom it has chosen to fight, if anybody.
bool Toybox::busy_fighting(int slot) const {
    const gaddr target = record(mod_, moby(slot), kTargetRecord);
    return target && mod_.memory().read<gaddr>(target + kTarget) != 0;
}

void Toybox::show(const Thing& thing, float part) const {
    for (const int slot : slots({thing.id, -1})) mod_.memory().write<std::uint8_t>(moby(slot) + kOpacity, static_cast<std::uint8_t>(kSolidOpacity * std::clamp(part, 0.0f, 1.0f)));
}

void Toybox::follow_hero() {
    if (std::none_of(things_.begin(), things_.end(), [](const Thing& t) { return t.fetched > 0 || t.arrives || follows(t); })) return;
    openrac_pose hero{};
    hero.size = sizeof hero;
    if (!mod_.hero_pose(hero)) return;
    for (Thing& thing : things_) {
        if (!thing.stood.lives() || gone(thing)) continue;
        if (thing.fetched > 0) {
            go_on_fetching(thing);
        } else if (thing.arrives) {
            // Out of sight until it is up.
            show(thing, 0);
            if (thing.wake_in > 0) continue;
            thing.arrives = false;
            thing.to = place({thing.id, -1});
            thing.fetched = kFadeTicks;
        } else if (!world_.chaos && follows(thing) && thing.wake_in == 0 && !stopped_.count(thing.slot)) {
            walk(thing, hero);
        }
    }
}

void Toybox::walk(Thing& thing, const openrac_pose& hero) {
    const Pick self{thing.id, -1};
    const Vec at = place(self), to = hero_at(hero);
    const float far = length(at - to);
    Vec middle;
    float room = 0;
    if (!ball(self, middle, room)) room = 1;
    room = std::min(room, kRoomMost);
    if (far < kNear + room) {
        // Where it is made again when the hero dies.
        if (ticks_ % kLookEvery == 0) thing.stood.at = to;
        thing.stuck = 0;
    } else if (++thing.since >= kLookEvery) {
        thing.stuck = length(at - thing.was) < kGetsOn && !busy_fighting(thing.slot) ? thing.stuck + 1 : 0;
        thing.was = at;
        thing.since = 0;
    }
    const bool lost = far > kTooFar + room || (thing.stuck >= kStuckLooks && far > kGivesUp + room);
    if (lost && ticks_ % kOneFade == 0 && std::none_of(things_.begin(), things_.end(), [](const Thing& t) { return t.fetched > 0 && t.fetched < kOneFade; })) fetch(thing, hero);
}

// Near the hero, first where he does not look, with ground at his height and nothing in between.
std::optional<Vec> Toybox::beside(const openrac_pose& hero, float room, int id) const {
    const Vec from = hero_at(hero), chest{0, 0, kChest};
    // Not while he falls, or flies.
    if (!ground(from, 1.0f, kLands)) return std::nullopt;
    for (const float out : {kBeside + room, kBeside + room + kStep, kBeside + room + 2 * kStep})
        for (const float aside : {2.6f, -2.6f, 3.14f, 2.0f, -2.0f, 1.4f, -1.4f, 0.8f, -0.8f}) {
            const float way = hero.rotation[2] + aside;
            const auto floor = ground(from + Vec{std::cos(way) * out, std::sin(way) * out, 0}, kUp, kDown);
            Vec hit;
            if (!floor || line(from + chest, *floor + chest, kSolid, hit)) continue;
            const bool taken = std::any_of(things_.begin(), things_.end(), [&](const Thing& other) {
                if (other.id == id || !other.stood.lives()) return false;
                return length((other.fetched > 0 ? other.to : place({other.id, -1})) - *floor) < kApart + room;
            });
            if (!taken) return floor;
        }
    return std::nullopt;
}

bool Toybox::go_to(const Pick& pick) const {
    openrac_pose hero{};
    hero.size = sizeof hero;
    Vec middle;
    float room = 0;
    if (!mod_.hero_pose(hero) || !ball(pick, middle, room)) return false;
    const Vec at = place(pick);
    // The ground under one that flies. As if it stood with its back to the hero, for the near side comes first.
    const auto floor = ground(at, 1.0f, 60.0f);
    if (!floor) return false;
    const float parts[] = {floor->x, floor->y, floor->z};
    const float back = std::atan2(at.y - hero.position[1], at.x - hero.position[0]);
    std::copy(parts, parts + 3, hero.position);
    hero.rotation[2] = back;
    const auto to = beside(hero, std::min(room, kRoomMost), pick.id);
    if (!to) return false;
    const float goal[3] = {to->x, to->y, to->z};
    return mod_.hero_place(goal, std::atan2(at.y - to->y, at.x - to->x));
}

// Out of where it is and in beside the hero. False while there is no place for it.
bool Toybox::fetch(Thing& thing, const openrac_pose& hero) {
    const Pick self{thing.id, -1};
    Vec middle;
    float room = 0;
    if (!ball(self, middle, room)) room = 1;
    const auto to = beside(hero, std::min(room, kRoomMost), thing.id);
    if (!to) return false;
    thing.to = *to;
    thing.fetched = 1;
    thing.stuck = 0;
    return true;
}

void Toybox::go_on_fetching(Thing& thing) {
    const int out = thing.fetched, in = out - kFadeTicks;
    ++thing.fetched;
    show(thing, in <= 0 ? 1.0f - static_cast<float>(out) / kFadeTicks : static_cast<float>(in) / kFadeTicks);
    if (in == 0) move({thing.id, -1}, thing.to);
    if (in >= kFadeTicks) thing.fetched = 0;
}

// One by one, as soon as there is a place beside the hero.
void Toybox::bring_along() {
    openrac_pose hero{};
    hero.size = sizeof hero;
    if (ticks_ % kAgain != 0 || !mod_.hero_pose(hero)) return;
    Stood one = along_.front();
    const auto at = beside(hero, std::min(one.how.scale, 5.0f), -1);
    if (!at) return;
    along_.erase(along_.begin());
    one.at = *at;
    one.yaw = std::atan2(hero.position[1] - at->y, hero.position[0] - at->x);
    if (const std::string wrong = make(one, ++last_group_); !wrong.empty()) return mod_.warn(name_of(one.toy) + ": " + wrong);
    things_.back().arrives = true;
}

}  // namespace sandbox
