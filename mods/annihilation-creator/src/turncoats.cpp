#include "turncoats.hpp"

#include <algorithm>
#include <cmath>

namespace annihilation {
namespace {

using openrac::gaddr;

constexpr int kTurret = 0x1B29, kRanger = 0x1A92, kTorso = 0x19C1;
// A moby.
constexpr gaddr kMobys = 0x001DF41C, kMobysEnd = 0x001DF424, kMobySize = 0x100;
constexpr gaddr kPosition = 0x10, kState = 0x20, kScale = 0x2C, kMode = 0x34, kLight = 0x38, kVars = 0x68,
                kColour = 0x78, kPrevious = 0x94, kSubstate = 0x95, kTimer = 0x96, kOclass = 0xAA, kOwner = 0xB8,
                kEntered = 0xBE, kYaw = 0xF8;
constexpr std::uint16_t kLooks = 0x20;     // enemy_find_target answers only a moby with this bit
constexpr std::uint16_t kTakesHits = 0x4000;

// The turret's variables, as auto_turret_spawn sets them, and its states.
constexpr gaddr kTargetAt = 0x0C, kTarget = 0x30, kLookZone = 0x50, kLookRange = 0x54, kFireZone = 0x58,
                kFireRange = 0x5C, kAimYaw = 0x64, kDamage = 0x6C;
enum { kTurretOff = 1, kTurretOn = 2 };
constexpr float kRange = 60.0f, kTurretDamage = 4.0f, kTurretHealth = 60.0f;

// The Ranger's variables (galactic_ranger_solo_update), and his states.
constexpr gaddr kHealth = 0x30, kMostHealth = 0x34, kWalkerFlags = 0xA8, kHandedOver = 0x240, kZone = 0x2E0,
                kSight = 0x2E4, kFirstZone = 0x2E8, kFirstSight = 0x2EC, kTorsoAt = 0x300, kAimZone = 0x304,
                kHurtZone = 0x308, kRunLimit = 0x310, kRunHeading = 0x314;
enum { kNew = 0, kChoosing = 2, kKneeling = 4, kShooting = 10, kKnocked = 12, kWaiting = 13, kRunning = 14 };
enum { kFights = 1, kNoPlan = 3 };      // his substates: what he does next, and nothing by himself
constexpr float kRangerHealth = 40.0f, kRangerDamage = 4.0f;
constexpr float kRunNear = 8.0f, kRunFar = 16.0f;   // from the hero, where he runs to
constexpr float kArrived = 1.5f;
constexpr int kRunTicks = 150;          // before he fights from where he is
constexpr int kShotTick = 3;            // of the shooting: when the gun kicks

// Their shot (galactic_ranger_shot_spawn).
constexpr gaddr kShotFrom = 0x00, kShotAlong = 0x20, kShotLength = 0x34, kShotAge = 0x38, kShotDamage = 0x3C,
                kShotColours = 0x44, kShotWidth = 0x54;
constexpr float kMuzzleUp = 0.9f, kMuzzleAhead = 1.1f, kHeroMiddle = 1.0f, kSpray = 0.7f;

// The ring of hits: a moby's stays there until it asks for one of the kinds it takes. The hero's side's
// are of one kind, the enemies' of another.
constexpr gaddr kHits = 0x001ECE80, kHitSize = 0x40, kHitCount = 64;
constexpr gaddr kHitAttacker = 0x20, kHitFlags = 0x24, kHitDamage = 0x2C, kHitVictim = 0x38;
constexpr std::uint32_t kFriendly = 0x10000, kHostile = 1;
constexpr gaddr kHero = 0x001A71A0;     // the hero's moby
constexpr gaddr kPending = 0xA8;        // a moby's hit in the ring, 0xFF for none

// Colours, red in the low byte: the game's own are these with red and blue the other way round.
constexpr std::uint32_t kRed = 0x7F3838FF, kWhite = 0x7FFFFFFF;
constexpr std::uint32_t kShotRed[] = {0x601010FF, 0x60DDDDDD, 0x0010107F, 0x001010FF};
constexpr int kFlashTicks = 4, kDyingTicks = 24;

}  // namespace

bool Turncoats::is(int oclass) { return oclass == kTurret || oclass == kRanger; }
bool Turncoats::waits(int oclass) { return oclass == kRanger; }

gaddr Turncoats::moby(int slot) const { return mod_.memory().read<gaddr>(kMobys) + static_cast<gaddr>(slot) * kMobySize; }

Turncoats::Turncoat* Turncoats::find(gaddr at) {
    for (Turncoat& each : all_)
        if (!each.friendly && moby(each.slot) == at) return &each;
    return nullptr;
}

bool Turncoats::gone(const Turncoat& each) const {
    const gaddr at = moby(each.slot);
    return mod_.memory().read<std::uint8_t>(at + kState) >= 0x80 ||
           mod_.memory().read<std::uint16_t>(at + kOclass) != (each.ranger ? kRanger : kTurret);
}

float Turncoats::random(float from, float to) { return std::uniform_real_distribution<float>(from, to)(random_); }

// As the game's moby_set_state: a state it has not been in yet.
void Turncoats::set_state(gaddr moby, int state, int substate) const {
    const auto& memory = mod_.memory();
    memory.write<std::uint8_t>(moby + kPrevious, memory.read<std::uint8_t>(moby + kState));
    memory.write<std::uint8_t>(moby + kState, static_cast<std::uint8_t>(state));
    memory.write<std::uint8_t>(moby + kSubstate, static_cast<std::uint8_t>(substate));
    memory.write<std::int16_t>(moby + kTimer, 0);
    memory.write<std::uint8_t>(moby + kEntered, static_cast<std::uint8_t>(memory.read<std::uint8_t>(moby + kEntered) & ~3u));
}

void Turncoats::add(int slot, bool friendly) {
    const auto& memory = mod_.memory();
    const gaddr at = moby(slot), vars = memory.read<gaddr>(at + kVars);
    const int oclass = memory.read<std::uint16_t>(at + kOclass);
    if (vars == 0 || !is(oclass)) return;
    all_.erase(std::remove_if(all_.begin(), all_.end(), [slot](const Turncoat& each) { return each.slot == slot; }), all_.end());
    all_.push_back({slot, oclass == kRanger, friendly, oclass == kRanger ? kRangerHealth : kTurretHealth});
    if (!friendly) memory.write<std::uint32_t>(at + kColour, kRed);
    if (oclass == kRanger) {
        memory.write<float>(vars + kHealth, kRangerHealth);
        memory.write<std::int16_t>(vars + kMostHealth, static_cast<std::int16_t>(kRangerHealth));
        for (const gaddr zone : {kZone, kFirstZone, kAimZone, kHurtZone}) memory.write<std::int32_t>(vars + zone, -1);
        for (const gaddr sight : {kSight, kFirstSight}) memory.write<float>(vars + sight, kRange);
        memory.write<std::int32_t>(vars + kHandedOver, 0);
        memory.write<gaddr>(vars + kTorsoAt, 0);
        return;
    }
    memory.write<float>(at + kScale, memory.read<float>(at + kScale) * 2);
    memory.write<std::uint16_t>(at + kMode, static_cast<std::uint16_t>(memory.read<std::uint16_t>(at + kMode) | kLooks | kTakesHits));
    memory.write<gaddr>(vars + kTargetAt, vars + kTarget);
    memory.write<std::int32_t>(vars + kLookZone, -1);
    memory.write<float>(vars + kLookRange, kRange);
    memory.write<std::int32_t>(vars + kFireZone, -1);
    memory.write<float>(vars + kFireRange, kRange);
    memory.write<float>(vars + kAimYaw, memory.read<float>(at + kYaw));
    memory.write<float>(vars + kDamage, kTurretDamage);
    memory.write<std::uint8_t>(at + kState, kTurretOff);
}

void Turncoats::start(int slot) {
    const gaddr at = moby(slot);
    const auto each = std::find_if(all_.begin(), all_.end(), [slot](const Turncoat& one) { return one.slot == slot; });
    if (each == all_.end()) return;
    each->started = true;
    if (each->ranger)
        set_state(at, kChoosing, kFights);
    else
        set_state(at, kTurretOn, 0xFF);
}

// What they were hit by, and what their shots hit: at home those are the hero's side's, which neither
// the hero nor they take.
void Turncoats::hits() {
    const auto& memory = mod_.memory();
    const gaddr hero = memory.read<gaddr>(kHero);
    for (gaddr at = kHits; at < kHits + kHitCount * kHitSize; at += kHitSize) {
        const gaddr victim = memory.read<gaddr>(at + kHitVictim);
        const auto flags = memory.read<std::uint32_t>(at + kHitFlags);
        if (victim == 0 || (flags & kFriendly) == 0) continue;
        Turncoat* hit = find(victim);
        if (!hit && victim != hero) continue;
        const gaddr by = memory.read<gaddr>(at + kHitAttacker);
        const bool ours = by != 0 && memory.read<std::uint16_t>(by + kOclass) == kShot && find(memory.read<gaddr>(by + kOwner));
        if (hit && !ours) {
            hit->health -= memory.read<float>(at + kHitDamage);
            hit->flash = kFlashTicks;
        }
        if (hit ? ours || !hit->ranger : !ours) {
            // The turret has no use for its hits, and they do not hurt each other. What else hits the
            // hero is not for here.
            if (!hit) continue;
            memory.write<gaddr>(at + kHitVictim, 0);
            memory.write<std::uint8_t>(victim + kPending, 0xFF);
            continue;
        }
        memory.write<std::uint32_t>(at + kHitFlags, (flags & ~kFriendly) | kHostile);
        // Whoever was hit has looked at it by now and left it: it is to be looked at again.
        if (memory.read<std::uint8_t>(victim + kPending) == 0xFF)
            memory.write<std::uint8_t>(victim + kPending, static_cast<std::uint8_t>((at - kHits) / kHitSize));
    }
}

void Turncoats::turret(Turncoat& each) {
    if (each.health <= 0) ++each.dying;
    if (each.flash > 0) --each.flash;
    const bool white = each.flash > 0 || each.dying / 3 % 2 != 0;
    mod_.memory().write<std::uint32_t>(moby(each.slot) + kColour, white ? kWhite : kRed);
    if (each.dying >= kDyingTicks) mod_.moby_kill(each.slot);
}

void Turncoats::ranger(Turncoat& each, const float (&centre)[3], const float (&extent)[3], float reach) {
    const auto& memory = mod_.memory();
    const gaddr at = moby(each.slot), vars = memory.read<gaddr>(at + kVars);
    each.torso = memory.read<gaddr>(vars + kTorsoAt);
    if (each.friendly && each.started) return;
    if (!each.friendly) memory.write<std::uint32_t>(at + kColour, kRed);
    if (each.torso && !each.friendly) memory.write<std::uint32_t>(each.torso + kColour, kRed);
    int state = memory.read<std::uint8_t>(at + kState);
    if (!each.started) {
        // Set up by now, he stands until his turn.
        if (each.torso && state != kNew && state != kWaiting) set_state(at, kWaiting, kNoPlan);
        return;
    }
    // At home each hit he gets up from heals him, unless the hero is somewhere: his health is kept here.
    if (each.flash > 0) {
        --each.flash;
    } else if (state != kKnocked) {
        memory.write<float>(vars + kHealth, std::max(each.health, 0.01f));
        memory.write<std::int16_t>(vars + kMostHealth, static_cast<std::int16_t>(kRangerHealth));
    }
    if (each.health <= 0) memory.write<float>(vars + kHealth, 0.01f);

    openrac_pose hero{};
    hero.size = sizeof hero;
    const bool seen = mod_.hero_pose(hero);
    if (state == kShooting && memory.read<std::int16_t>(at + kTimer) == kShotTick && seen) shoot(each, centre, extent);
    if (state == kKneeling && each.was != kKneeling && seen && random_() % 5 < 3) {
        // Up, and to another side of the hero.
        const float round = random(-3.1416f, 3.1416f), away = random(kRunNear, kRunFar);
        float x = hero.position[0] + std::cos(round) * away - centre[0], y = hero.position[1] + std::sin(round) * away - centre[1];
        const float out = std::max(1.0f, std::hypot(x, y) / reach);
        each.to[0] = centre[0] + x / out;
        each.to[1] = centre[1] + y / out;
        each.running = kRunTicks;
        memory.write<float>(vars + kRunLimit, 1.0e9f);
        set_state(at, kRunning, kNoPlan);
        state = kRunning;
    }
    if (state == kRunning) {
        const float x = each.to[0] - memory.read<float>(at + kPosition), y = each.to[1] - memory.read<float>(at + kPosition + 4);
        memory.write<float>(vars + kRunHeading, std::atan2(y, x));
        if (--each.running <= 0 || std::hypot(x, y) < kArrived) {
            memory.write<std::uint32_t>(vars + kWalkerFlags, memory.read<std::uint32_t>(vars + kWalkerFlags) & ~1u);
            set_state(at, kChoosing, kFights);
        }
    } else if (state != kKnocked && memory.read<std::uint8_t>(at + kSubstate) == kNoPlan) {
        // Knocked over on the run.
        set_state(at, kChoosing, kFights);
    }
    each.was = state;
}

// At home his gun stays silent when it is the hero he looks at.
void Turncoats::shoot(const Turncoat& each, const float (&centre)[3], const float (&extent)[3]) {
    const auto& memory = mod_.memory();
    openrac_pose hero{};
    hero.size = sizeof hero;
    const gaddr at = moby(each.slot);
    if (!each.torso || !mod_.hero_pose(hero)) return;
    const float yaw = memory.read<float>(at + kYaw);
    openrac_spawn_from from{};
    from.oclass = kShot;
    from.level = kShotLevel;
    std::copy(centre, centre + 3, from.centre);
    std::copy(extent, extent + 3, from.extent);
    from.yaw = yaw;
    from.flags = OPENRAC_SPAWN_FROM_HOSTILE;
    from.position[0] = memory.read<float>(each.torso + kPosition) + std::cos(yaw) * kMuzzleAhead;
    from.position[1] = memory.read<float>(each.torso + kPosition + 4) + std::sin(yaw) * kMuzzleAhead;
    from.position[2] = memory.read<float>(each.torso + kPosition + 8) + kMuzzleUp;
    const int slot = mod_.moby_spawn_from(from);
    if (slot < 0) return;
    const gaddr shot = moby(slot), vars = memory.read<gaddr>(shot + kVars);
    if (vars == 0) return;
    memory.write<gaddr>(shot + kOwner, at);
    for (gaddr i = 0; i < 8; i += 4) memory.write<std::uint32_t>(shot + kLight + i, memory.read<std::uint32_t>(at + kLight + i));
    for (gaddr i = 0; i < 3; ++i) {
        const float aim = hero.position[i] + (i == 2 ? kHeroMiddle : 0.0f) + random(-kSpray, kSpray);
        memory.write<float>(vars + kShotFrom + i * 4, from.position[i]);
        memory.write<float>(vars + kShotAlong + i * 4, aim - from.position[i]);
    }
    memory.write<float>(vars + kShotLength, 0.0f);
    memory.write<float>(vars + kShotAge, 0.0f);
    memory.write<float>(vars + kShotDamage, kRangerDamage);
    memory.write<float>(vars + kShotWidth, 0.65f);
}

void Turncoats::colour_shots() {
    const auto& memory = mod_.memory();
    const gaddr end = memory.read<gaddr>(kMobysEnd);
    for (gaddr at = memory.read<gaddr>(kMobys); at < end; at += kMobySize) {
        if (memory.read<std::uint16_t>(at + kOclass) != kShot || memory.read<std::uint8_t>(at + kState) >= 0x80) continue;
        if (!find(memory.read<gaddr>(at + kOwner))) continue;
        const gaddr vars = memory.read<gaddr>(at + kVars);
        for (gaddr i = 0; vars != 0 && i < 4; ++i) memory.write<std::uint32_t>(vars + kShotColours + i * 4, kShotRed[i]);
    }
}

// A Ranger's own end takes his upper half along; the arena's does not.
void Turncoats::drop_torso(const Turncoat& each) const {
    const auto& memory = mod_.memory();
    if (each.torso && memory.read<std::uint16_t>(each.torso + kOclass) == kTorso && memory.read<std::uint8_t>(each.torso + kState) < 0x80)
        mod_.moby_kill(static_cast<int>((each.torso - memory.read<gaddr>(kMobys)) / kMobySize));
}

void Turncoats::tick(const float (&centre)[3], const float (&extent)[3], float reach) {
    if (all_.empty()) return;
    all_.erase(std::remove_if(all_.begin(), all_.end(),
                              [this](const Turncoat& each) {
                                  if (!gone(each)) return false;
                                  drop_torso(each);
                                  return true;
                              }),
               all_.end());
    hits();
    for (Turncoat& each : all_) {
        if (each.ranger)
            ranger(each, centre, extent, reach);
        else if (!each.friendly)
            turret(each);
    }
    colour_shots();
}

void Turncoats::remove() {
    for (const Turncoat& each : all_) drop_torso(each);
    all_.clear();
}

}  // namespace annihilation
