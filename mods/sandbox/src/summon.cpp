// The toybox for a mode that fills a level itself (roguerun.cpp): what it puts in is not undone, saved or brought back,
// and the level's own fighters make way for it. Part of the toybox.
#include <algorithm>
#include <cmath>

#include "arena_memory.hpp"
#include "catalogue.hpp"
#include "toybox.hpp"

namespace sandbox {
namespace {

using namespace annihilation::level7;

constexpr float kChest = 1.2f, kHead = 2.6f;
constexpr gaddr kMostHealth = 4, kLastHitBy = 0x18;   // of a damage record
constexpr std::uint16_t kTakesHits = 0x20;
constexpr gaddr kHeroMoby = 0x001A71A0;
constexpr int kVendor = 11, kMakers = 4;
constexpr int kMissions = 0x19E1;                // it shows the planet's missions as soon as he is there
constexpr int kStarport = 0x1C6F;                // it takes the hero to the other half of Zeldrin Starport, and counts down to its end

}  // namespace

int Toybox::summon(const Stood& one, bool fades) {
    if (const std::string wrong = make(one, kWarGroup); !wrong.empty()) {
        mod_.debug(name_of(one.toy) + ": " + wrong);
        return -1;
    }
    things_.back().arrives = fades && one.lives();
    return things_.back().id;
}

int Toybox::slot_of(int id) const {
    const std::vector<int> all = slots({id, -1});
    return all.empty() ? -1 : all[0];
}

bool Toybox::ready(int id) const {
    const Thing* thing = find(id);
    return thing && !gone(*thing) && thing->wake_in == 0 && !thing->arrives;
}

int Toybox::whose(int slot) const {
    for (int i = 0; i < kMakers && slot >= 0; ++i) {
        for (const Thing& thing : things_)
            if (thing.stood.lives() ? thing.slot == slot || thing.part == slot : track_.slot(thing.piece) == slot) return thing.id;
        for (const Made& each : made_)
            if (each.slot == slot) return each.id;
        // What it holds or fired names it, or was made as it ran.
        const gaddr named = mod_.memory().read<gaddr>(moby(slot) + 0xB8), first = moby(0);
        const int parent = named >= first && named < annihilation::every_mobys_end(mod_) ? static_cast<int>((named - first) / annihilation::kMobySize) : -1;
        slot = parent >= 0 && parent != slot ? parent : mod_.moby_maker(slot);
    }
    return -1;
}

openrac::gaddr Toybox::record(int id) const {
    const Thing* thing = find(id);
    if (!thing || !thing->stood.lives() || gone(*thing)) return 0;
    const auto& memory = mod_.memory();
    const gaddr at = moby(thing->slot), vars = memory.read<gaddr>(at + kVars);
    return vars && (memory.read<std::uint16_t>(at + kMode) & kTakesHits) ? memory.read<gaddr>(vars) : 0;
}

float Toybox::health(int id) const {
    const gaddr at = record(id);
    return at ? mod_.memory().read<float>(at) : -1.0f;
}

void Toybox::set_health(int id, float health) const {
    if (const gaddr at = record(id)) mod_.memory().write<float>(at, health);
}

// The next hit counts, whoever made the last one: the game leaves out one by the same that comes too soon after.
void Toybox::feel_next(int id) const {
    if (const gaddr at = record(id)) mod_.memory().write<gaddr>(at + kLastHitBy, 0);
}

std::optional<Vec> Toybox::foothold(const Vec& at, float up, float down) const { return footing(at, up, down, false); }

bool Toybox::clear_between(const Vec& from, const Vec& to) const {
    Vec hit;
    return !line(from, to, kSolid, hit);
}

// So much room round it, on the level's own ground, and none of it a rim to fall off.
bool Toybox::room_at(const Vec& at, float round) const {
    const Vec chest = at + Vec{0, 0, kChest};
    if (!clear_between(chest, at + Vec{0, 0, kHead})) return false;
    for (int k = 0; k < 8; ++k) {
        const float way = static_cast<float>(k) * 0.785398f;
        const Vec aside{std::cos(way) * round, std::sin(way) * round, 0};
        if (!clear_between(chest, chest + aside) || !footing(at + aside, 1.0f, 1.0f, true)) return false;
    }
    return true;
}

// Those the level put in: where one can stand, and who is there to fight.
std::vector<Vec> Toybox::placed() const {
    std::vector<Vec> all;
    const auto& memory = mod_.memory();
    const gaddr first = moby(0), end = annihilation::mobys_end(mod_), hero = memory.read<gaddr>(kHeroMoby);
    for (gaddr at = first; at < end; at += annihilation::kMobySize) {
        if (memory.read<std::uint8_t>(at + kState) >= 0x80 || at == hero) continue;
        const std::string kind = annihilation::class_kind(memory.read<std::uint16_t>(at + kClass));
        if (kind != "Enemy" && kind != "Boss" && kind != "Character") continue;
        all.push_back({memory.read<float>(at + kPosition), memory.read<float>(at + kPosition + 4), memory.read<float>(at + kPosition + 8)});
    }
    return all;
}

bool Toybox::place_hero(const Vec& at, float yaw) const {
    const auto& memory = mod_.memory();
    const auto teleport = annihilation::shared<void (*)(gaddr, gaddr, int, int)>(mod_, annihilation::Shared::HeroTeleport);
    const gaddr goal = mod_.guest_block("goal", 32);
    if (!teleport || !goal) return false;
    const float all[8] = {at.x, at.y, at.z, 1.0f, 0.0f, 0.0f, yaw, 0.0f};
    for (gaddr i = 0; i < 8; ++i) memory.write<float>(goal + i * 4, all[i]);
    teleport(goal, goal + 16, kHeroIdle, 1);
    return true;
}

int Toybox::clear_level(bool missions) {
    std::vector<int> ours;
    for (const Thing& thing : things_)
        for (const int slot : slots({thing.id, -1})) ours.push_back(slot);
    for (const Made& each : made_) ours.push_back(each.slot);
    const gaddr first = moby(0), end = annihilation::every_mobys_end(mod_), hero = mod_.memory().read<gaddr>(kHeroMoby);
    int count = 0;
    for (int slot = 0; first + static_cast<gaddr>(slot) * annihilation::kMobySize < end; ++slot) {
        if (dead(slot) || moby(slot) == hero || std::find(ours.begin(), ours.end(), slot) != ours.end()) continue;
        const std::string kind = annihilation::class_kind(class_in(slot));
        const int oclass = class_in(slot);
        if (missions && oclass != kMissions && oclass != kStarport) continue;
        const bool ally = annihilation::find_ally(oclass) || annihilation::upper_of(oclass) > 0;
        if (kind != "Enemy" && kind != "Boss" && oclass != kVendor && oclass != kMissions && oclass != kStarport && !ally) continue;
        // One of two halves looks after the other as long as it is there: both at once.
        if (const int other = upper(slot); other >= 0) mod_.moby_kill(other);
        mod_.moby_kill(slot);
        ++count;
    }
    return count;
}

}  // namespace sandbox
