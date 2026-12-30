// Friends who come along with the hero: on their own feet as far as they can, and through the game's teleport
// effect when he is too far away or they are stuck. Part of the toybox.
#include <algorithm>
#include <cmath>
#include <iterator>

#include "arena_memory.hpp"
#include "catalogue.hpp"
#include "shared.hpp"
#include "toybox.hpp"
#include "wake.hpp"

namespace sandbox {
namespace {

using namespace annihilation::level7;
using annihilation::shared;
using annihilation::Shared;

// From the hero, in units (about a metre each).
constexpr float kComesFrom = 9.0f, kFightsUpTo = 20.0f, kThere = 5.0f;  // farther while there is somebody to fight
constexpr float kFoeNear = 16.0f;
constexpr float kTooFar = 32.0f, kCannotWalk = 16.0f, kGivesUp = 13.0f;
constexpr int kLookEvery = 60;                 // ticks: whether it gets on
constexpr float kGetsOn = 1.5f;
constexpr int kStuckLooks = 3, kAgain = 20, kOneFade = 5;
constexpr float kBeside = 3.0f, kStep = 2.6f, kApart = 1.6f, kChest = 1.0f, kUp = 2.5f, kDown = 4.0f, kLands = 2.0f;
constexpr float kStray = 5.0f;

// The game's teleport effect, as Annihilation Nation's fighters come with it.
constexpr int kFadeClass = 0x1B10, kFadeTicks = 0x25;
constexpr std::uint32_t kFadeBright = 0xFF8040, kFadeDark = 0x8F1010;
constexpr gaddr kOpacity = 0x23, kParent = 0xB8;
constexpr std::uint8_t kWholly = 0x80;
constexpr std::uint16_t kUnseen = 0x01, kFadeModes = 0x1042;    // what the effect changes and does not put back

// They come through the effect alone: on the way they would fire at the hero, whom they go after, from as far as they see.
constexpr int kFireFromAfar[] = {
    6577,  // Tyhrranoid Gunship
    6680,  // Scorpio
    7109,  // Courtney Gears
    7243,  // Gun Emplacement
    7343,  // Doctor Nefarious's likenesses
    kMannedTurret,
};
bool walks(int oclass) { return std::find(std::begin(kFireFromAfar), std::end(kFireFromAfar), oclass) == std::end(kFireFromAfar); }

Vec hero_at(const openrac_pose& hero) { return {hero.position[0], hero.position[1], hero.position[2]}; }

}  // namespace

bool Toybox::follows(const Thing& thing) { return is_friend(thing) && thing.stood.how.follow; }

void Toybox::follow(const Pick& pick, bool on) {
    Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr;
    if (!thing) return;
    if (!on && thing->comes) come(*thing, nullptr);
    thing->stood.how.follow = on;
}

// Sends it to the hero, or to its fight again without one. False for one that has no way of its own.
bool Toybox::come(Thing& thing, const openrac_pose* hero) {
    if (annihilation::Online::is(thing.stood.toy.oclass)) return (thing.comes = hero && annihilation::Online::travels(thing.stood.toy.oclass)) || annihilation::Online::travels(thing.stood.toy.oclass);
    const bool can = annihilation::Turncoats::is(thing.stood.toy.oclass) ? turncoats_.come(thing.slot, hero) : mod_.moby_follow(thing.slot, hero != nullptr);
    thing.comes = can && hero;
    return can;
}

void Toybox::look_for_foes() {
    foes_.clear();
    std::vector<int> ours;
    for (const Thing& thing : things_) {
        if (!thing.stood.lives()) continue;
        for (const int slot : slots({thing.id, -1})) ours.push_back(slot);
        if ((thing.stood.how.side == Side::Enemy || world_.chaos) && !gone(thing)) foes_.push_back({thing.slot, place({thing.id, -1}), false});
    }
    const gaddr first = moby(0), end = annihilation::every_mobys_end(mod_);
    for (int slot = 0; first + static_cast<gaddr>(slot) * annihilation::kMobySize < end; ++slot)
        if (!dead(slot) && fights_at_home(slot) && std::find(ours.begin(), ours.end(), slot) == ours.end() && wild(slot)) foes_.push_back({slot, place({-1, slot}), true});
}

void Toybox::follow_hero() {
    const bool any = std::any_of(things_.begin(), things_.end(), [](const Thing& t) { return t.fetched > 0 || t.arrives || t.comes || follows(t); });
    openrac_pose hero{};
    hero.size = sizeof hero;
    if (!any || !mod_.hero_pose(hero)) return;
    for (Thing& thing : things_) {
        if (!thing.stood.lives() || gone(thing)) continue;
        if (thing.fetched > 0) {
            go_on_fetching(thing);
            continue;
        }
        if (thing.arrives) {
            // Out of sight until it is up, and then out of the light.
            for (const int slot : slots({thing.id, -1})) mod_.memory().write<std::uint8_t>(moby(slot) + kOpacity, 0);
            if (thing.wake_in == 0 || thing.stood.how.still) fetch(thing, hero);
            continue;
        }
        const auto stopped = stopped_.find(thing.slot);
        const bool goes = !world_.chaos && follows(thing) && thing.wake_in == 0 && stopped == stopped_.end();
        if (goes) walk(thing, hero);
        else if (thing.comes) come(thing, nullptr);
    }
}

void Toybox::walk(Thing& thing, const openrac_pose& hero) {
    const Pick self{thing.id, -1};
    const Vec at = place(self), to = hero_at(hero);
    const float far = length(at - to);
    Vec middle;
    float room = 0;
    if (!ball(self, middle, room)) room = 1;
    room = std::min(room, 6.0f);
    const bool fights = std::any_of(foes_.begin(), foes_.end(), [&at](const Foe& foe) { return length(foe.at - at) < kFoeNear; });
    if (!thing.comes && walks(thing.stood.toy.oclass) && far > (fights ? kFightsUpTo : kComesFrom) + room) {
        come(thing, &hero);
        thing.was = at;
        thing.since = thing.stuck = 0;
    } else if (thing.comes && far < kThere + room) {
        come(thing, nullptr);
    } else if (thing.comes && (annihilation::Turncoats::is(thing.stood.toy.oclass) || ticks_ % kAgain == 0)) {
        come(thing, &hero);
    }
    if (far < kComesFrom + room) {
        // Where it is made again when the hero dies.
        if (ticks_ % kLookEvery == 0) thing.stood.at = to;
        thing.stuck = 0;
    } else if (++thing.since >= kLookEvery) {
        thing.stuck = length(at - thing.was) < kGetsOn ? thing.stuck + 1 : 0;
        thing.was = at;
        thing.since = 0;
    }
    const bool lost = far > kTooFar + room || (!thing.comes && !fights && far > kCannotWalk + room) || (thing.comes && thing.stuck >= kStuckLooks && far > kGivesUp + room);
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
                const Vec there = other.fetched > 0 && !other.halves.empty() ? other.halves[0].to : place({other.id, -1});
                return length(there - *floor) < kApart + room;
            });
            if (!taken) return floor;
        }
    return std::nullopt;
}

bool Toybox::go_to(const Pick& pick) const {
    openrac_pose hero{};
    hero.size = sizeof hero;
    const auto teleport = shared<void (*)(gaddr, gaddr, int, int)>(mod_, Shared::HeroTeleport);
    const gaddr goal = mod_.guest_block("goal", 32);
    Vec middle;
    float room = 0;
    if (!teleport || !goal || !mod_.hero_pose(hero) || !ball(pick, middle, room)) return false;
    const Vec at = place(pick);
    // The ground under one that flies. As if it stood with its back to the hero, for the near side comes first.
    const auto floor = ground(at, 1.0f, 60.0f);
    if (!floor) return false;
    const float back = std::atan2(at.y - hero.position[1], at.x - hero.position[0]);
    const float parts[] = {floor->x, floor->y, floor->z};
    std::copy(parts, parts + 3, hero.position);
    hero.rotation[2] = back;
    const auto to = beside(hero, std::min(room, 6.0f), pick.id);
    if (!to) return false;
    const auto& memory = mod_.memory();
    const float all[8] = {to->x, to->y, to->z, 1.0f, 0.0f, 0.0f, std::atan2(at.y - to->y, at.x - to->x), 0.0f};
    for (gaddr i = 0; i < 8; ++i) memory.write<float>(goal + i * 4, all[i]);
    teleport(goal, goal + 16, annihilation::level7::kHeroIdle, 1);
    return true;
}

// Out of where it is and in beside the hero, in a blue light. False while there is no place for it.
bool Toybox::fetch(Thing& thing, const openrac_pose& hero) {
    const auto& memory = mod_.memory();
    const Pick self{thing.id, -1};
    const std::vector<int> all = slots(self);
    if (all.empty()) return false;
    const Vec at = place(self);
    Vec middle;
    float room = 0;
    if (!ball(self, middle, room)) room = 1;
    auto to = thing.arrives ? std::optional<Vec>(at) : beside(hero, std::min(room, 6.0f), thing.id);
    if (!to) return false;
    if (!thing.arrives) to->z += annihilation::hovers(thing.stood.toy.oclass) + annihilation::Online::height(thing.stood.toy.oclass);
    const float yaw = std::atan2(hero.position[1] - to->y, hero.position[0] - to->x);
    const bool hidden = !thing.arrives && (memory.read<std::uint16_t>(moby(all[0]) + kMode) & kUnseen);
    const auto fade = shared<int (*)(gaddr, gaddr, gaddr, int, int, int, int, int, std::uint32_t, std::uint32_t)>(mod_, Shared::FadeStart);
    const gaddr goal = mod_.guest_block("goal", 32);
    if (!fade || !goal || hidden) {
        move(self, *to);
        // Where the level has no such effect, it is there at once.
        if (thing.arrives)
            for (const int slot : all) memory.write<std::uint8_t>(moby(slot) + kOpacity, kWholly);
    } else {
        for (const int slot : all) {
            const gaddr half = moby(slot);
            const Vec by = place({-1, slot}) - at;
            Thing::Half one{slot, memory.read<std::uint8_t>(half + kOpacity), memory.read<std::uint16_t>(half + kMode), memory.read<gaddr>(half + kHits), *to + by};
            if (thing.arrives) {
                one.opacity = kWholly;
                // The effect gives back what it had at its start. And one that is seen would go first.
                memory.write<std::uint8_t>(half + kOpacity, one.opacity);
                memory.write<std::uint16_t>(half + kMode, static_cast<std::uint16_t>(one.mode | kUnseen));
            }
            const float parts[] = {one.to.x, one.to.y, one.to.z};
            for (gaddr i = 0; i < 4; ++i) {
                memory.write<float>(goal + i * 4, i < 3 ? parts[i] : memory.read<float>(half + kPosition + 12));
                memory.write<float>(goal + 16 + i * 4, i == 2 && !thing.arrives ? yaw : memory.read<float>(half + kRotation + i * 4));
            }
            thing.halves.push_back(one);
            fade(half, goal, goal + 16, 0, 2, 3, kFadeTicks, kFadeTicks, kFadeBright, kFadeDark);
        }
        thing.fetched = thing.arrives ? kFadeTicks + 2 : 1;
    }
    thing.arrives = false;
    thing.stood.at = *to;
    thing.stuck = 0;
    // Its fight is here from now on.
    if (come(thing, &hero)) come(thing, nullptr);
    return true;
}

// The effect ends at once with one it finds no place for its sparks on, and leaves it where it is. So how clear it is,
// and that it gets there, comes from here. In the end what the effect has changed is put back.
void Toybox::go_on_fetching(Thing& thing) {
    const auto& memory = mod_.memory();
    const int out = thing.fetched, in = out - kFadeTicks - 2;
    const float seen = in <= 0 ? 1.0f - static_cast<float>(out) / kFadeTicks : static_cast<float>(in) / kFadeTicks;
    ++thing.fetched;
    for (const Thing::Half& half : thing.halves) {
        const gaddr at = moby(half.slot);
        if (dead(half.slot)) continue;
        memory.write<std::uint8_t>(at + kOpacity, static_cast<std::uint8_t>(half.opacity * std::clamp(seen, 0.0f, 1.0f)));
        if (in == 1 && length(place({-1, half.slot}) - half.to) > kStray) {
            const float parts[] = {half.to.x, half.to.y, half.to.z};
            for (gaddr i = 0; i < 3; ++i) memory.write<float>(at + kPosition + i * 4, parts[i]);
        }
        if (in < kFadeTicks) continue;
        memory.write<std::uint8_t>(at + kOpacity, half.opacity);
        memory.write<std::uint16_t>(at + kMode, static_cast<std::uint16_t>((memory.read<std::uint16_t>(at + kMode) & ~kFadeModes) | (half.mode & kFadeModes)));
        if (memory.read<gaddr>(at + kHits) == 0) memory.write<gaddr>(at + kHits, half.hits);
    }
    if (in < kFadeTicks) return;
    thing.fetched = 0;
    thing.halves.clear();
}

// The effect must not move whoever has the slot next.
void Toybox::drop_fade(const Thing& thing) {
    if (thing.fetched <= 0) return;
    const auto& memory = mod_.memory();
    const gaddr first = moby(0), end = annihilation::every_mobys_end(mod_);
    for (int slot = 0; first + static_cast<gaddr>(slot) * annihilation::kMobySize < end; ++slot) {
        if (dead(slot) || class_in(slot) != kFadeClass) continue;
        const gaddr whose = memory.read<gaddr>(moby(slot) + kParent);
        if (std::any_of(thing.halves.begin(), thing.halves.end(), [&](const Thing::Half& half) { return moby(half.slot) == whose; })) mod_.moby_kill(slot);
    }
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
