#include "gunners.hpp"

#include <algorithm>
#include <cmath>

#include "arena_memory.hpp"
#include "shared.hpp"

namespace sandbox {
namespace {

using namespace annihilation::level7;
using annihilation::here;
using annihilation::kMobySize;
using annihilation::moby_in;
using annihilation::shared;
using annihilation::Shared;

// The Ranger of the missions, his upper half, and the sequence he works a turret in.
constexpr int kLegs = 0x1AE6, kBody = 0x19C1, kAtTurret = 0x14;
constexpr gaddr kSequence = 0x43, kColour = 0x78, kLight = 0x38, kParent = 0xB8, kWaitingHit = 0xA8;
constexpr std::uint16_t kUnseen = 0x43, kHasTarget = 0x20;     // of a moby's flags

// The turret's variables (turret_init, turret_damage_update), and its states.
constexpr gaddr kHealth = 0x30, kMostHealth = 0x34, kDamage = 0x44, kDeadAtOnce = 0x80, kForces = 0x81, kBoarding = 0x82, kUntouched = 0x84,
                kStandsAt = 0xB8, kMaker = 0xD0, kGunner = 0xD4, kNextAim = 0xE0;
enum { kManned = 3, kWreck = 5 };
constexpr std::uint8_t kNoHero = 2;             // of kBoarding
constexpr float kTakesTimes = 2.0f;             // what the turret makes of a hit while a gunner works it
constexpr int kUsualHealth = 100;
constexpr std::uint8_t kBoltDamage = 40, kBoltDamageToHero = 20;     // in tenths: a hero starts with ten
constexpr int kAimsAgain = 10;                  // ticks at most, at home 25 to 50
constexpr int kWreckTicks = 240;

// Where he stands: from the turret's fourth point, back from where it points and up (turret_place_gunner).
constexpr int kSeatPoint = 4;
constexpr float kSeatBack = 0.87f, kSeatUp = 0.22f;

// The made up gunner: a moby's record, of which so much is read, its variables, and in those whom he is after, his
// own number among the mobys, and himself as what his maker made last.
constexpr int kPlaces = 48;
constexpr gaddr kPlaceSize = 0x380, kStandInVars = 0x100, kStandInTarget = 0x240, kStandInSize = 0x260;
constexpr gaddr kVarsTarget = 0x0C, kVarsMoby = 0x50, kVarsMade = 0x11C;
constexpr gaddr kTargetMoby = 0x10, kTargetThere = 0x14, kTargetSeen = 0x1C;

constexpr float kReach = 60.0f, kMuzzleUp = 1.6f;
constexpr float kInTheWay = 0.6f;
constexpr int kLookEvery = 8, kLevelOnly = 0x01;

// Its bolt (energy_l04_bolt_spawn), and the hits (turncoats.cpp).
constexpr int kBolt = 0xEA7;
constexpr gaddr kBoltAlong = 0x00, kBoltFrom = 0x10, kBoltAge = 0x24, kBoltFlags = 0x2C, kBoltColours = 0x40;
constexpr gaddr kRing = 0x001ECE80, kHitSize = 0x40, kHitCount = 64, kHitAttacker = 0x20, kHitFlags = 0x24, kHitDamage = 0x2C, kHitVictim = 0x38;
constexpr std::uint32_t kFriendly = 0x10000, kHostile = 1;
constexpr float kOnTarget = 0.9f, kSpray = 0.35f;     // the cosine of how far off its barrel may be, and units at the target
constexpr std::uint32_t kRed = 0x7F3838FF, kBoltRed[] = {0x601010FF, 0x0010107F, 0x801010FF};

}  // namespace

gaddr Gunners::moby(int slot) const { return moby_in(mod_, slot); }

bool Gunners::gone(int slot, int oclass) const {
    const gaddr at = moby(slot);
    return slot < 0 || mod_.memory().read<std::uint8_t>(at + kState) >= 0x80 || mod_.memory().read<std::uint16_t>(at + kClass) != oclass;
}

const Gunners::Gunner* Gunners::find(int slot) const {
    const auto at = std::find_if(all_.begin(), all_.end(), [slot](const Gunner& each) { return each.slot == slot; });
    return at == all_.end() ? nullptr : &*at;
}

bool Gunners::wrecked(int slot) const {
    const Gunner* const each = find(slot);
    return each && each->wreck > 0;
}

std::vector<int> Gunners::crew(int slot) const {
    std::vector<int> list;
    if (const Gunner* const each = find(slot)) {
        if (!gone(each->legs, kLegs)) list.push_back(each->legs);
        if (!gone(each->body, kBody)) list.push_back(each->body);
    }
    return list;
}

// The turret finds him by his number, as so many records from the first of the level's mobys: he lies as they do.
gaddr Gunners::stand_in(int place) const {
    const gaddr all = mod_.guest_block("gunners", kPlaces * kPlaceSize, 0x100);
    if (all == 0) return 0;
    const gaddr at = all + static_cast<gaddr>(place) * kPlaceSize;
    return at + ((moby(0) - at) & (kMobySize - 1));
}

// A half of the Ranger: he does nothing by himself, and nothing touches him.
int Gunners::half(const openrac_spawn_from& turret, int oclass, float scale) const {
    openrac_spawn_from from = turret;
    from.oclass = oclass;
    from.look = from.look_level = 0;
    from.flags = OPENRAC_SPAWN_FROM_ALONE;
    from.scale = scale == 1.0f ? 0.0f : scale;
    const int slot = mod_.moby_spawn_from(from);
    if (slot < 0) return -1;
    const auto& memory = mod_.memory();
    memory.write<gaddr>(moby(slot) + kUpdate, 0);
    memory.write<gaddr>(moby(slot) + kHits, 0);
    memory.write<std::uint16_t>(moby(slot) + kMode, static_cast<std::uint16_t>(memory.read<std::uint16_t>(moby(slot) + kMode) & ~kUnseen));
    if (const auto blend = shared<void (*)(gaddr, int, int, int)>(mod_, Shared::Blend)) blend(moby(slot), kAtTurret, 0, 1);
    return slot;
}

bool Gunners::add(int slot, const How& how, const openrac_spawn_from& turret) {
    const auto& memory = mod_.memory();
    remove(slot);
    Gunner each;
    each.slot = slot;
    while (std::any_of(all_.begin(), all_.end(), [&each](const Gunner& other) { return other.place == each.place; })) ++each.place;
    const gaddr gunner = each.place < kPlaces ? stand_in(each.place) : 0, vars = memory.read<gaddr>(moby(slot) + kVars);
    if (gunner == 0 || vars == 0) return false;
    each.side = how.side;
    each.scale = how.scale;
    each.legs = half(turret, kLegs, how.scale);
    each.body = each.legs < 0 ? -1 : half(turret, kBody, how.scale);
    if (each.body < 0) {
        take(each);
        return false;
    }
    memory.write<gaddr>(moby(each.body) + kParent, moby(each.legs));
    if (how.side == Side::Enemy)
        for (const int part : {each.legs, each.body}) memory.write<std::uint32_t>(moby(part) + kColour, kRed);

    for (gaddr i = 0; i < kStandInSize; i += 4) memory.write<std::uint32_t>(gunner + i, 0);
    const gaddr own = gunner + kStandInVars, target = gunner + kStandInTarget;
    memory.write<std::uint16_t>(gunner + kMode, kHasTarget);
    memory.write<gaddr>(gunner + kVars, own);
    memory.write<gaddr>(own + kVarsTarget, target);
    memory.write<std::int32_t>(own + kVarsMoby, static_cast<std::int32_t>(gunner - moby(0)) / static_cast<std::int32_t>(kMobySize));
    memory.write<gaddr>(own + kVarsMade, gunner);

    const int health = how.health ? how.health : kUsualHealth;
    memory.write<std::int16_t>(vars + kMostHealth, static_cast<std::int16_t>(static_cast<float>(health) * kTakesTimes));
    memory.write<std::uint8_t>(vars + kDamage, how.side == Side::Enemy ? kBoltDamageToHero : kBoltDamage);
    memory.write<std::uint8_t>(vars + kDeadAtOnce, 0);
    memory.write<std::uint8_t>(vars + kForces, 0);
    memory.write<std::uint8_t>(vars + kBoarding, kNoHero);
    memory.write<std::int32_t>(vars + kMaker, memory.read<std::int32_t>(own + kVarsMoby));
    // The last hits of whoever had its place before still name it.
    for (gaddr at = here(mod_, kRing), end = at + kHitCount * kHitSize; at < end; at += kHitSize)
        if (memory.read<gaddr>(at + kHitVictim) == moby(slot)) memory.write<gaddr>(at + kHitVictim, 0);
    all_.push_back(each);
    seat(all_.back());
    return true;
}

void Gunners::take(const Gunner& each) const {
    if (!gone(each.body, kBody)) mod_.moby_kill(each.body);
    if (!gone(each.legs, kLegs)) mod_.moby_kill(each.legs);
}

void Gunners::remove(int slot) {
    all_.remove_if([&](const Gunner& each) {
        if (each.slot != slot) return false;
        take(each);
        return true;
    });
}

// He turns with it.
void Gunners::seat(const Gunner& each) const {
    const auto& memory = mod_.memory();
    const auto point = shared<void (*)(gaddr, int, gaddr)>(mod_, Shared::Point);
    const auto attach = shared<void (*)(gaddr, gaddr, int, int)>(mod_, Shared::Attach);
    const auto bounds = shared<void (*)(gaddr)>(mod_, Shared::UpdateBounds);
    const gaddr to = mod_.guest_block("point", 16), turret = moby(each.slot), legs = moby(each.legs), body = moby(each.body);
    if (!point || !attach || to == 0) return;
    point(turret, kSeatPoint, to);
    const float yaw = memory.read<float>(turret + kYaw);
    const float parts[] = {-std::cos(yaw) * kSeatBack, -std::sin(yaw) * kSeatBack, kSeatUp};
    for (gaddr i = 0; i < 3; ++i) memory.write<float>(legs + kPosition + i * 4, memory.read<float>(to + i * 4) + parts[i] * each.scale);
    memory.write<float>(legs + kYaw, yaw);
    for (gaddr i = 0; i < 8; i += 4) {
        const auto light = memory.read<std::uint32_t>(turret + kLight + i);
        memory.write<std::uint32_t>(legs + kLight + i, light);
        memory.write<std::uint32_t>(body + kLight + i, light);
    }
    attach(legs, body, 0, 0);
    if (bounds) {
        bounds(legs);
        bounds(body);
    }
}

// Nothing of the level is in between: what a line meets may be the one looked for.
bool Gunners::sees(const Gunner& each, const Vec& from) const {
    if (!each.target) return false;
    const Vec& to = each.target.at;
    float hit[3];
    if (!first_hit(mod_, {from.x, from.y, from.z}, {to.x, to.y, to.z}, kLevelOnly, moby(each.slot), hit)) return true;
    return length(Vec{hit[0], hit[1], hit[2]} - to) < each.target.room + kInTheWay;
}

void Gunners::aim(Gunner& each) {
    const auto& memory = mod_.memory();
    const gaddr turret = moby(each.slot), vars = memory.read<gaddr>(turret + kVars), info = stand_in(each.place) + kStandInTarget;
    if ((each.age + each.slot) % kLookEvery == 0) {
        const Vec from{memory.read<float>(turret + kPosition), memory.read<float>(turret + kPosition + 4), memory.read<float>(turret + kPosition + 8) + kMuzzleUp * each.scale};
        each.target = world_.look(each.slot, from, kReach);
        each.seen = sees(each, from);
    }
    const float parts[] = {each.target.at.x, each.target.at.y, each.target.at.z, 1.0f};
    for (gaddr i = 0; i < 4; ++i) memory.write<float>(info + i * 4, parts[i]);
    memory.write<gaddr>(info + kTargetMoby, each.seen ? moby(each.target.slot) : 0);
    memory.write<std::int32_t>(info + kTargetThere, each.seen);
    memory.write<std::int16_t>(info + kTargetSeen, each.seen ? 1 : 0);
    if (each.seen) memory.write<std::int32_t>(vars + kNextAim, std::min(memory.read<std::int32_t>(vars + kNextAim), kAimsAgain));
}

// At home it is the hero's side's, and only an enemy's hit does anything to it: it lets go of any other, which stays
// in the ring. One that is not has the hits of the hero's side done to it as an enemy's, all of a tick as one, once
// OpenRAC has given each the damage of who made it.
void Gunners::hits(const Gunner& each) const {
    const auto& memory = mod_.memory();
    const gaddr turret = moby(each.slot), ring = here(mod_, kRing);
    // It would lose most of what comes from several at once.
    memory.write<std::int32_t>(memory.read<gaddr>(turret + kVars) + kUntouched, 0);
    const auto get = shared<gaddr (*)(gaddr, int, int)>(mod_, Shared::QueueGet);
    if (fight_all_ || each.side == Side::Friend || !get) return;
    gaddr whole = 0;
    float damage = 0;
    for (gaddr k = 0; k < kHitCount; ++k) {
        const gaddr at = ring + k * kHitSize;
        if (memory.read<gaddr>(at + kHitVictim) != turret || (memory.read<std::uint32_t>(at + kHitFlags) & kFriendly) == 0) continue;
        memory.write<std::uint8_t>(turret + kWaitingHit, static_cast<std::uint8_t>(k));
        get(turret, 0, 1);
        damage += memory.read<float>(at + kHitDamage);
        if (whole) memory.write<gaddr>(at + kHitVictim, 0);
        else whole = at;
    }
    if (whole == 0) return;
    memory.write<std::uint8_t>(turret + kWaitingHit, static_cast<std::uint8_t>((whole - ring) / kHitSize));
    memory.write<gaddr>(whole + kHitAttacker, 0);
    memory.write<std::uint32_t>(whole + kHitFlags, kHostile);
    memory.write<float>(whole + kHitDamage, damage);
}

// The two barrels point the same way, a man's width and more to either side of whom it aims at: each bolt goes to him
// from its own. Those of one that is not on the hero's side hurt him and his side, and are red.
void Gunners::see_to_bolts() {
    const auto& memory = mod_.memory();
    for (gaddr at = moby(0), end = annihilation::every_mobys_end(mod_); at < end; at += kMobySize) {
        if (memory.read<std::uint16_t>(at + kClass) != kBolt || memory.read<std::uint8_t>(at + kState) >= 0x80) continue;
        const gaddr vars = memory.read<gaddr>(at + kVars), from = vars ? memory.read<gaddr>(vars + kBoltFrom) : 0;
        const auto by = std::find_if(all_.begin(), all_.end(), [&](const Gunner& each) { return moby(each.slot) == from; });
        if (from == 0 || by == all_.end()) continue;
        if (by->seen && memory.read<std::int32_t>(vars + kBoltAge) <= 1) send(at, vars, by->target.at);
        if (fight_all_) memory.write<std::uint32_t>(vars + kBoltFlags, kFriendly | kHostile);
        if (by->side == Side::Friend) continue;
        if (!fight_all_) memory.write<std::uint32_t>(vars + kBoltFlags, kHostile);
        for (gaddr i = 0; i < 3; ++i) memory.write<std::uint32_t>(vars + kBoltColours + i * 4, kBoltRed[i]);
    }
}

// As fast as it is, if it goes about there already.
void Gunners::send(gaddr bolt, gaddr vars, const Vec& to) {
    const auto& memory = mod_.memory();
    Vec way, along;
    float* const ways[] = {&way.x, &way.y, &way.z};
    float* const alongs[] = {&along.x, &along.y, &along.z};
    const float goal[] = {to.x, to.y, to.z};
    for (gaddr i = 0; i < 3; ++i) {
        *ways[i] = goal[i] + std::uniform_real_distribution<float>(-kSpray, kSpray)(dice_) - memory.read<float>(bolt + kPosition + i * 4);
        *alongs[i] = memory.read<float>(vars + kBoltAlong + i * 4);
    }
    const float far = length(way), speed = length(along);
    if (far < 0.1f || speed < 0.01f || dot(way, along) < kOnTarget * far * speed) return;
    for (gaddr i = 0; i < 3; ++i) memory.write<float>(vars + kBoltAlong + i * 4, *ways[i] * (speed / far));
}

void Gunners::tick() {
    if (all_.empty()) return;
    const auto& memory = mod_.memory();
    all_.remove_if([&](const Gunner& each) {
        if (!gone(each.slot, kMannedTurret)) return false;
        take(each);
        return true;
    });
    for (Gunner& each : all_) {
        const gaddr turret = moby(each.slot), vars = memory.read<gaddr>(turret + kVars);
        ++each.age;
        if (memory.read<std::uint8_t>(turret + kState) == kWreck) {
            // Its code would hit a gunner that is one: this one goes with the explosion.
            memory.write<gaddr>(vars + kGunner, 0);
            if (each.wreck == 0) take(each);
            if (++each.wreck > kWreckTicks) mod_.moby_kill(each.slot);
            continue;
        }
        // It may have been picked up.
        memory.write<float>(vars + kStandsAt, memory.read<float>(turret + kPosition + 8));
        seat(each);
        if (world_.runs(each.slot)) aim(each);
        hits(each);
    }
    see_to_bolts();
}

}  // namespace sandbox
