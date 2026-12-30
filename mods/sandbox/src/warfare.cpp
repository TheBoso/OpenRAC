// Warfare (war.hpp) in the running game: somebody from its list comes every so often, with the game's teleport effect,
// so far from the hero on ground that can be walked to from where he is (walk.hpp). Who is left behind goes, for others
// to come where he is now. Part of the toybox.
#include <algorithm>
#include <cmath>

#include "arena_memory.hpp"
#include "toybox.hpp"

namespace sandbox {
namespace {

using namespace annihilation::level7;

constexpr float kTicks = 60.0f;                 // a second
constexpr int kNoRoom = 20;                     // ticks until it tries again
constexpr int kCramped = 6;                     // tries for nothing, before it says so
constexpr int kTries = 24;
constexpr float kChest = 1.2f, kHead = 2.6f, kAround = 0.9f;
// What the last line met, from where its place is kept, and what it can be made of that is no place to stand: water,
// lava, quicksand, a slide, the two deep liquids and what hurts (hero_floor_material).
constexpr gaddr kHitFace = static_cast<gaddr>(-4), kHitWhose = static_cast<gaddr>(-8), kHitNormal = 0x20;
constexpr std::uint32_t kNoFooting = 1u << 0 | 1u << 1 | 1u << 3 | 1u << 4 | 1u << 11 | 1u << 13 | 1u << 17;
constexpr float kSteepest = 0.72f;              // 44 degrees
constexpr gaddr kDeathHeight = 0x001DFC30;      // Veldin's level_death_height
constexpr float kOverDeath = 2.0f;
constexpr float kLeftBehind = 25.0f;            // beyond where they come
constexpr int kLookEvery = 30;

}  // namespace

void Toybox::set_warfare(const Warfare& war) {
    const bool ended = war_.on && !war.on;
    if (war.on && !war_.on) war_next_ = 0;
    war_ = war;
    if (ended) end_warfare();
}

// All that it has put in goes.
int Toybox::end_warfare() {
    war_.on = false;
    war_room_ = 0;
    std::vector<int> ids;
    for (const Thing& thing : things_)
        if (thing.war) ids.push_back(thing.id);
    for (const int id : ids) remove({id, -1});
    return static_cast<int>(ids.size());
}

int Toybox::fighters() const {
    return static_cast<int>(std::count_if(things_.begin(), things_.end(), [this](const Thing& each) { return each.war && !gone(each); }));
}

float Toybox::lowest() const { return mod_.memory().read<float>(mod_.relocate_level(1, kDeathHeight)); }

bool Toybox::cramped() const { return war_room_ >= kCramped; }

// Ground one can walk on. The game says what a face is made of, and how low the level goes.
std::optional<Vec> Toybox::footing(const Vec& at, float up, float down, bool level_only) const {
    const auto floor = ground(at, up, down);
    if (!floor) return std::nullopt;
    const auto& memory = mod_.memory();
    const gaddr hit = annihilation::here(mod_, kCollHit);
    if (level_only && memory.read<gaddr>(hit + kHitWhose) != 0) return std::nullopt;
    if ((kNoFooting >> (memory.read<std::uint32_t>(hit + kHitFace) & 31u)) & 1u) return std::nullopt;
    // Not of length one.
    const Vec normal{memory.read<float>(hit + kHitNormal), memory.read<float>(hit + kHitNormal + 4), memory.read<float>(hit + kHitNormal + 8)};
    if (!(normal.z >= kSteepest * length(normal))) return std::nullopt;
    if (floor->z < lowest() + kOverDeath) return std::nullopt;
    return floor;
}

// Where he can walk to, with room to stand.
std::optional<Vec> Toybox::war_place(const Vec& hero) {
    const std::vector<Vec>& places = walk_.places();
    if (places.empty()) return std::nullopt;
    std::uniform_int_distribution<std::size_t> any(0, places.size() - 1);
    std::uniform_real_distribution<float> part(-0.7f, 0.7f);
    const auto clear = [this](const Vec& from, const Vec& to) {
        Vec hit;
        return !line(from, to, kSolid, hit);
    };
    for (int i = 0; i < kTries; ++i) {
        const Vec& near = places[any(dice_)];
        const float far = length(near - hero);
        if (far < war_.least || far > war_.most) continue;
        // A bridge will do, but not somebody's head: the level's own ground first.
        const bool level_only = i < kTries / 2;
        const auto floor = footing(near + Vec{part(dice_), part(dice_), 0}, 1.0f, 1.0f, level_only);
        if (!floor) continue;
        const Vec chest = *floor + Vec{0, 0, kChest};
        if (!clear(chest, *floor + Vec{0, 0, kHead})) continue;
        bool room = true;
        for (int k = 0; k < 4 && room; ++k) {
            const Vec aside{k == 0 ? kAround : k == 1 ? -kAround : 0, k == 2 ? kAround : k == 3 ? -kAround : 0, 0};
            // Nor the rim of something to fall off.
            room = clear(chest, chest + aside) && footing(*floor + aside, 1.0f, 1.0f, level_only).has_value();
        }
        if (room) return floor;
    }
    return std::nullopt;
}

bool Toybox::war_spawn(const Vec& hero) {
    const Fighter* const who = war_.draw(std::uniform_real_distribution<float>(0.0f, 1.0f)(dice_));
    const auto at = who ? war_place(hero) : std::nullopt;
    if (!at) return false;
    Stood one;
    one.toy = who->toy;
    one.how.side = who->side;
    one.at = *at;
    one.yaw = std::atan2(hero.y - at->y, hero.x - at->x);
    if (!make(one, kWarGroup).empty()) return false;
    things_.back().arrives = true;
    return true;
}

void Toybox::run_warfare() {
    openrac_pose pose{};
    pose.size = sizeof pose;
    if (!war_.on || down_ || !mod_.hero_pose(pose)) return;
    const Vec hero{pose.position[0], pose.position[1], pose.position[2]};
    walk_.tick(
        hero, war_.least, war_.most, [this](const Vec& at, float up, float down) { return footing(at, up, down, false); },
        [this](const Vec& from, const Vec& to) {
            Vec hit;
            return !line(from, to, kSolid, hit);
        });
    const float lowest = this->lowest();
    // One who fell out of the level goes as well.
    const auto lost = [&](const Vec& at) { return length(at - hero) > war_.most + kLeftBehind || at.z < lowest; };
    if (ticks_ % kLookEvery == 0)
        for (const Thing& thing : things_)
            if (thing.war && thing.fetched == 0 && !gone(thing) && lost(place({thing.id, -1}))) {
                remove({thing.id, -1});
                break;
            }
    int alive = fighters();
    // One less than before leaves room at once for a next one, when its time comes.
    if (--war_next_ > 0 || !walk_.whole()) return;
    if (alive >= war_.alive || std::none_of(war_.who.begin(), war_.who.end(), [](const Fighter& each) { return each.weight > 0; })) {
        war_next_ = 1;
        war_room_ = 0;
        return;
    }
    bool room = false;
    for (int i = 0; i < war_.at_once && alive < war_.alive; ++i, ++alive) {
        if (!war_spawn(hero)) break;
        room = true;
    }
    war_room_ = room ? 0 : war_room_ + 1;
    war_next_ = room ? std::max(1, static_cast<int>(war_.every * kTicks)) : kNoRoom;
}

}  // namespace sandbox
