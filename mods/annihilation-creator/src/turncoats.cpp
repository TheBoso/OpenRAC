#include "turncoats.hpp"

#include <algorithm>
#include <cmath>

#include "shared.hpp"

namespace annihilation {
namespace {

using openrac::gaddr;

constexpr int kTurret = 0x1B29, kRanger = 0x1A92, kTorso = 0x19C1;
// A moby.
constexpr gaddr kPosition = 0x10, kState = 0x20, kScale = 0x2C, kMode = 0x34, kLight = 0x38, kVars = 0x68,
                kColour = 0x78, kPrevious = 0x94, kSubstate = 0x95, kTimer = 0x96, kOclass = 0xAA, kOwner = 0xB8,
                kEntered = 0xBE, kYaw = 0xF8;
constexpr std::uint16_t kLooks = 0x20;     // enemy_find_target answers only a moby with this bit
constexpr std::uint16_t kTakesHits = 0x4000;

// The turret's variables, as auto_turret_spawn sets them, and its states.
constexpr gaddr kTargetAt = 0x0C, kTarget = 0x30, kLookZone = 0x50, kLookRange = 0x54, kFireZone = 0x58,
                kFireRange = 0x5C, kAimYaw = 0x64, kDamage = 0x6C;
enum { kTurretOff = 1, kTurretOn = 2, kTurretFiring = 6 };
constexpr int kFiringMoves = 3;         // its sequence as it fires: a shot each time round, right after its start
constexpr gaddr kKeyframe = 0x40, kFrom = 0x42, kSequence = 0x43, kPart = 0x44, kSpeed = 0x48;
// From a shot of the multiplayer's node turret (node_turret_update, 1A63) to its next: the same
// sequence, blended to in 5 ticks and played to its last key, then the 30 its maps have it wait.
constexpr int kTurretPeriod = 46;
constexpr float kRange = 60.0f, kTurretDamage = 4.0f;

// The Ranger's variables (galactic_ranger_solo_update), and his states.
constexpr gaddr kHealth = 0x30, kMostHealth = 0x34, kAimedAt = 0x40, kWalkerFlags = 0xA8, kHandedOver = 0x240, kZone = 0x2E0,
                kSight = 0x2E4, kFirstZone = 0x2E8, kFirstSight = 0x2EC, kTorsoAt = 0x300, kAimZone = 0x304,
                kHurtZone = 0x308, kRunLimit = 0x310, kRunHeading = 0x314;
// How his walker speeds up, brakes and how fast it goes at most.
constexpr gaddr kWalkerFaster = 0x90, kWalkerSlower = 0x94, kWalkerMost = 0x98;
enum { kNew = 0, kChoosing = 2, kKneeling = 4, kRising = 6, kShooting = 10, kKnocked = 12, kWaiting = 13, kRunning = 14 };
enum { kFights = 1, kNoPlan = 3 };      // his substates: what he does next, and nothing by himself
constexpr float kRangerDamage = 4.0f;
constexpr float kShowAbove = 1.0f;      // how far over his target he aims for show
constexpr float kChest = 1.2f;          // over his feet: at home who aims at him aims over his head
constexpr int kShotTick = 3;            // of the shooting: when the gun kicks

// Between two volleys he may walk a few steps round the hero and shoots as he goes, his upper half turned
// to the hero: as the Rangers of the multiplayer sieges do, whose legs and gun arm move by themselves.
constexpr float kStepsNear = 3.0f, kStepsFar = 6.0f, kStepsLeast = 2.0f;
constexpr float kTooClose = 7.0f, kTooFar = 17.0f;  // from the hero: he backs off to the side, or comes nearer
constexpr float kArrived = 0.8f;
constexpr int kWalkTicks = 180;         // before he fights from where he is
constexpr int kWalkShotTicks = 26, kFirstShotTicks = 16;
constexpr float kWalkSpeed = 0.05f, kWalkGain = 0.0028f;    // galactic_ranger_update's walk, state 9
constexpr float kFollowRate = 0.06f;
constexpr float kTwistMost = 1.7f, kTwistRate = 0.1f, kOnTarget = 0.3f;
enum { kWalkMoves = 6, kGunMoves = 2 };

// Their shot (galactic_ranger_shot_spawn).
constexpr gaddr kShotFrom = 0x00, kShotAlong = 0x20, kShotLength = 0x34, kShotAge = 0x38, kShotDamage = 0x3C,
                kShotColours = 0x44, kShotWidth = 0x54;
constexpr float kMuzzleUp = 0.9f, kMuzzleAhead = 1.1f, kHeroMiddle = 1.0f, kSpray = 0.7f;

// The ring of hits: a moby's stays there until it asks for one of the kinds it takes. The hero's side's
// are of one kind, the enemies' of another.
constexpr gaddr kRing = 0x001ECE80, kHitSize = 0x40, kHitCount = 64;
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

gaddr Turncoats::moby(int slot) const { return moby_in(mod_, slot); }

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

// The angle `a` as -pi to pi.
static float turn(float a) { return std::remainder(a, 6.2831853f); }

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

void Turncoats::add(int slot, bool friendly, int health, const Ground& ground) {
    const auto& memory = mod_.memory();
    const gaddr at = moby(slot), vars = memory.read<gaddr>(at + kVars);
    const int oclass = memory.read<std::uint16_t>(at + kOclass);
    if (vars == 0 || !is(oclass)) return;
    all_.erase(std::remove_if(all_.begin(), all_.end(), [slot](const Turncoat& each) { return each.slot == slot; }), all_.end());
    all_.push_back({slot, oclass == kRanger, friendly && !fight_all_, friendly, memory.read<std::uint32_t>(at + kColour), static_cast<float>(health), health});
    all_.back().ground = ground;
    forget_hits(at);
    if (!friendly) memory.write<std::uint32_t>(at + kColour, kRed);
    if (oclass == kRanger) {
        memory.write<float>(vars + kHealth, static_cast<float>(health));
        memory.write<std::int16_t>(vars + kMostHealth, static_cast<std::int16_t>(health));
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

void Turncoats::fight_all(bool on) {
    if (on == fight_all_) return;
    for (Turncoat& each : all_)
        if (each.comes) come(each.slot, nullptr);
    fight_all_ = on;
    const auto& memory = mod_.memory();
    for (Turncoat& each : all_) {
        if (!each.ally || gone(each)) continue;
        each.friendly = !on;
        each.hit = each.next_hit = 0;
        each.was = -1;
        if (!each.ranger) {
            memory.write<std::uint32_t>(moby(each.slot) + kColour, each.colour);
            continue;
        }
        if (each.twist != 0.0f) twist(each, 0.0f);
        // On a walk of the mod's own, which an ally does not have.
        if (!on && each.started && memory.read<std::uint8_t>(moby(each.slot) + kState) == kRunning) {
            const gaddr vars = memory.read<gaddr>(moby(each.slot) + kVars);
            memory.write<std::uint32_t>(vars + kWalkerFlags, memory.read<std::uint32_t>(vars + kWalkerFlags) & ~1u);
            set_state(moby(each.slot), kChoosing, kFights);
        }
    }
}

gaddr Turncoats::upper_half(int slot) const {
    const auto each = std::find_if(all_.begin(), all_.end(), [slot](const Turncoat& one) { return one.slot == slot; });
    return each == all_.end() || !each->ranger ? 0 : mod_.memory().read<gaddr>(mod_.memory().read<gaddr>(moby(slot) + kVars) + kTorsoAt);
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

// The state's own run-up, with both halves in step, has no end but the one given here.
bool Turncoats::come(int slot, const openrac_pose* to) {
    const auto each = std::find_if(all_.begin(), all_.end(), [slot](const Turncoat& one) { return one.slot == slot; });
    if (each == all_.end() || !each->ranger || !each->friendly || !each->started || gone(*each)) return false;
    const auto& memory = mod_.memory();
    const gaddr at = moby(slot), vars = memory.read<gaddr>(at + kVars);
    const int state = memory.read<std::uint8_t>(at + kState);
    if (!to) {
        if (each->comes && state == kRunning) {
            memory.write<std::uint32_t>(vars + kWalkerFlags, memory.read<std::uint32_t>(vars + kWalkerFlags) & ~1u);
            set_state(at, kChoosing, kFights);
        }
        each->comes = false;
        return true;
    }
    if (state != kRunning && (!each->torso || (state != kChoosing && state != kKneeling && state != kRising && state != kShooting))) return true;
    memory.write<float>(vars + kRunLimit, 1.0e9f);
    memory.write<float>(vars + kRunHeading, std::atan2(to->position[1] - memory.read<float>(at + kPosition + 4), to->position[0] - memory.read<float>(at + kPosition)));
    if (state != kRunning) set_state(at, kRunning, kNoPlan);
    each->comes = true;
    return true;
}

// What they were hit by, and what their shots hit: at home those are the hero's side's, which neither
// the hero nor they take.
void Turncoats::hits() {
    const auto& memory = mod_.memory();
    const gaddr hero = memory.read<gaddr>(kHero), ring = here(mod_, kRing);
    for (gaddr at = ring; at < ring + kHitCount * kHitSize; at += kHitSize) {
        const gaddr victim = memory.read<gaddr>(at + kHitVictim);
        const auto flags = memory.read<std::uint32_t>(at + kHitFlags);
        if (victim == 0 || (flags & kFriendly) == 0) continue;
        Turncoat* hit = find(victim);
        const gaddr by = memory.read<gaddr>(at + kHitAttacker);
        const bool ours = by != 0 && memory.read<std::uint16_t>(by + kOclass) == kShot && find(memory.read<gaddr>(by + kOwner));
        // What their shots hit of the hero's allies is hit by an enemy too.
        if (!hit && victim != hero && !ours) continue;
        // Where all fight all the game itself knows whom a hit is for, and it stays of both kinds.
        const bool spared = ours && !fight_all_;
        if (fight_all_) {
            if (!hit && (victim != hero || (flags & kHostile))) continue;
            Hit now;
            for (gaddr i = 0; i < now.size(); ++i) now[i] = i == kHitFlags / 4 ? 0 : memory.read<std::uint32_t>(at + i * 4);
            Hit& before = counted_[(at - ring) / kHitSize];
            if (hit && now == before) continue;
            before = now;
        }
        if (hit && !spared) {
            // The turret never asks for its hits, and the Ranger may not have yet.
            if (memory.read<std::uint8_t>(victim + kPending) == (at - ring) / kHitSize)
                if (const auto get = shared<gaddr (*)(gaddr, int, int)>(mod_, Shared::QueueGet)) get(victim, 0, 1);
            hit->health -= memory.read<float>(at + kHitDamage);
            hit->flash = kFlashTicks;
        }
        if (hit ? spared || !hit->ranger : !ours) {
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
            memory.write<std::uint8_t>(victim + kPending, static_cast<std::uint8_t>((at - ring) / kHitSize));
    }
}

// The hardest hit on each ally of the last two ticks.
void Turncoats::hits_on_allies() {
    const auto& memory = mod_.memory();
    const gaddr ring = here(mod_, kRing);
    for (Turncoat& each : all_) {
        each.hit = each.next_hit;
        each.next_hit = 0;
    }
    for (std::size_t k = 0; k < seen_.size(); ++k) {
        Hit hit;
        for (gaddr i = 0; i < hit.size(); ++i) hit[i] = memory.read<std::uint32_t>(ring + static_cast<gaddr>(k) * kHitSize + i * 4);
        // One of his own side's, unless whoever it hit has yet to say whose it is.
        if ((hit[kHitFlags / 4] & kHostile) == 0) continue;
        // The ring keeps them all, and where it was says one from another.
        hit[kHitFlags / 4] = 0;
        const bool fresh = hit != seen_[k];
        seen_[k] = hit;
        if (!fresh) continue;
        for (Turncoat& each : all_) {
            if (!each.friendly || moby(each.slot) != hit[kHitVictim / 4]) continue;
            const float damage = memory.read<float>(ring + static_cast<gaddr>(k) * kHitSize + kHitDamage);
            each.next_hit = std::max(each.next_hit, damage);
            each.hit = std::max(each.hit, damage);
        }
    }
}

// A new moby has the place of one that died, whose last hits still name it in the ring.
void Turncoats::forget_hits(gaddr moby) const {
    const auto& memory = mod_.memory();
    const gaddr ring = here(mod_, kRing);
    for (gaddr at = ring; at < ring + kHitCount * kHitSize; at += kHitSize)
        if (memory.read<gaddr>(at + kHitVictim) == moby) memory.write<gaddr>(at + kHitVictim, 0);
}

// The turret of the story fires each time its sequence comes round, five times a second: it is held at
// the start of it until the next shot is due, and aims on meanwhile.
void Turncoats::pace(Turncoat& each) const {
    const auto& memory = mod_.memory();
    const gaddr at = moby(each.slot);
    ++each.since_shot;
    if (memory.read<std::uint8_t>(at + kState) != kTurretFiring || memory.read<std::uint8_t>(at + kFrom) != kFiringMoves ||
        memory.read<std::uint8_t>(at + kSequence) != kFiringMoves || memory.read<std::uint8_t>(at + kKeyframe) != 0)
        return;
    if (memory.read<float>(at + kPart) > 0.0f) {
        each.since_shot = 0;
        return;
    }
    // From the start of the sequence to its shot is a tick.
    memory.write<float>(at + kSpeed, each.since_shot + 1 < kTurretPeriod ? 0.0f : 1.0f);
}

void Turncoats::turret(Turncoat& each) {
    if (each.health <= 0) ++each.dying;
    if (each.flash > 0) --each.flash;
    const bool white = each.flash > 0 || each.dying / 3 % 2 != 0;
    mod_.memory().write<std::uint32_t>(moby(each.slot) + kColour, white ? kWhite : each.ally ? each.colour : kRed);
    if (each.dying >= kDyingTicks) mod_.moby_kill(each.slot);
}

void Turncoats::ranger(Turncoat& each) {
    const auto& memory = mod_.memory();
    const gaddr at = moby(each.slot), vars = memory.read<gaddr>(at + kVars);
    each.torso = memory.read<gaddr>(vars + kTorsoAt);
    memory.write<float>(vars + kAimedAt, kChest);
    if (each.friendly && each.started) {
        // At home a hit that knocks him over leaves him all his health, unless the hero is somewhere: here
        // as much as he has left. The hit is gone by now, but for what came to the ring.
        if (memory.read<std::uint8_t>(at + kState) != kKnocked) each.health = std::min(each.health, memory.read<float>(vars + kHealth));
        else if (each.was != kKnocked) each.health -= each.hit;
        each.was = memory.read<std::uint8_t>(at + kState);
        memory.write<std::int16_t>(vars + kMostHealth, static_cast<std::int16_t>(std::ceil(std::max(each.health, 0.0f))));
        return;
    }
    if (!each.ally) memory.write<std::uint32_t>(at + kColour, kRed);
    if (each.torso && !each.ally) memory.write<std::uint32_t>(each.torso + kColour, kRed);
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
        memory.write<std::int16_t>(vars + kMostHealth, static_cast<std::int16_t>(each.most));
    }
    if (each.health <= 0) memory.write<float>(vars + kHealth, 0.01f);

    openrac_pose hero{};
    hero.size = sizeof hero;
    const bool seen = prey_(each.slot, hero);
    // At home he turns to whom he shoots at before each shot only: he follows the hero here while he kneels
    // and shoots.
    if (seen && each.torso && ((state >= kKneeling && state <= kRising) || state == kShooting)) {
        const float yaw = memory.read<float>(at + kYaw);
        const float off = turn(std::atan2(hero.position[1] - memory.read<float>(at + kPosition + 4),
                                          hero.position[0] - memory.read<float>(at + kPosition)) - yaw);
        memory.write<float>(at + kYaw, turn(yaw + std::clamp(off, -kFollowRate, kFollowRate)));
    }
    if (state == kShooting && memory.read<std::int16_t>(at + kTimer) == kShotTick && seen)
        shoot(each, memory.read<float>(at + kYaw));
    if (state == kKneeling && each.was != kKneeling && seen && each.torso && random_() % 5 < 2 && plan_walk(each, hero)) {
        memory.write<float>(vars + kRunLimit, 1.0e9f);
        set_state(at, kRunning, kNoPlan);
        state = kRunning;
    }
    if (state != kRunning && each.twist != 0.0f) twist(each, 0.0f);
    if (state == kRunning) {
        walk(each, hero, seen);
    } else if (state != kKnocked && memory.read<std::uint8_t>(at + kSubstate) == kNoPlan) {
        // Knocked over on the run.
        set_state(at, kChoosing, kFights);
    }
    each.was = state;
}

// Picks where he walks to: a few steps to a side of the hero, or nearer when far. False when the arena
// leaves no room for them.
bool Turncoats::plan_walk(Turncoat& each, const openrac_pose& hero) {
    const float (&centre)[3] = each.ground.centre, reach = each.ground.reach;
    const auto& memory = mod_.memory();
    const gaddr at = moby(each.slot);
    const float from[2] = {memory.read<float>(at + kPosition), memory.read<float>(at + kPosition + 4)};
    const float x = hero.position[0] - from[0], y = hero.position[1] - from[1], away = std::hypot(x, y);
    const float side = away < kTooClose ? random(1.3f, 1.6f) : away > kTooFar ? random(0.2f, 0.7f) : random(0.8f, 1.4f);
    const float steps = random(kStepsNear, kStepsFar);
    float way = random_() % 2 ? side : -side;
    // The one side, or else the other.
    for (int i = 0; i < 2; ++i, way = -way) {
        const float heading = std::atan2(y, x) + way;
        float to[2] = {from[0] + std::cos(heading) * steps - centre[0], from[1] + std::sin(heading) * steps - centre[1]};
        const float out = std::max(1.0f, std::hypot(to[0], to[1]) / reach);
        for (int k = 0; k < 2; ++k) each.to[k] = centre[k] + to[k] / out;
        each.running = kWalkTicks;
        each.next_shot = kFirstShotTicks;
        if (std::hypot(each.to[0] - from[0], each.to[1] - from[1]) >= kStepsLeast) return true;
    }
    return false;
}

// Turns his upper half by `angle` from where his legs point; 0 gives it back.
void Turncoats::twist(Turncoat& each, float angle) {
    each.twist = angle;
    if (!each.torso) return;
    const int slot = static_cast<int>((each.torso - moby_in(mod_, 0)) / kMobySize);
    std::vector<openrac_joint_offset> joints;
    if (angle != 0.0f) joints.push_back({0, {0.0f, 0.0f, -std::sin(angle / 2), std::cos(angle / 2)}, {}});
    mod_.moby_set_joints(slot, joints);
}

// A tick of his walk. The game's state is a run-up with both halves in step: here his legs walk and his
// upper half aims and fires.
void Turncoats::walk(Turncoat& each, const openrac_pose& hero, bool seen) {
    const auto& memory = mod_.memory();
    const gaddr at = moby(each.slot), vars = memory.read<gaddr>(at + kVars);
    const float from[2] = {memory.read<float>(at + kPosition), memory.read<float>(at + kPosition + 4)};
    const float x = each.to[0] - from[0], y = each.to[1] - from[1];
    memory.write<float>(vars + kRunHeading, std::atan2(y, x));
    if (--each.running <= 0 || std::hypot(x, y) < kArrived || !seen || !each.torso) {
        memory.write<std::uint32_t>(vars + kWalkerFlags, memory.read<std::uint32_t>(vars + kWalkerFlags) & ~1u);
        set_state(at, kChoosing, kFights);
        return;
    }
    const auto blend = shared<void (*)(gaddr, int, int, int)>(mod_, Shared::Blend);
    if (!blend) return;
    // The state's first update has set him running.
    if (each.running < kWalkTicks - 1) {
        memory.write<float>(vars + kWalkerFaster, kWalkGain);
        memory.write<float>(vars + kWalkerSlower, kWalkGain);
        memory.write<float>(vars + kWalkerMost, kWalkSpeed);
        if (memory.read<std::uint8_t>(at + kSequence) != kWalkMoves) {
            blend(at, kWalkMoves, 0, 8);
            blend(each.torso, kGunMoves, 0, 8);
        }
    }
    const float yaw = memory.read<float>(at + kYaw);
    const float bearing = std::atan2(hero.position[1] - from[1], hero.position[0] - from[0]);
    const float want = std::clamp(turn(bearing - yaw), -kTwistMost, kTwistMost);
    twist(each, each.twist + std::clamp(want - each.twist, -kTwistRate, kTwistRate));
    if (--each.next_shot > 0 || std::fabs(turn(bearing - yaw - each.twist)) > kOnTarget) return;
    each.next_shot = kWalkShotTicks;
    blend(each.torso, kGunMoves, 0, 2);
    shoot(each, yaw + each.twist);
}

// At home his gun stays silent when it is the hero he looks at. `yaw`: where it points.
void Turncoats::shoot(const Turncoat& each, float yaw) {
    const auto& memory = mod_.memory();
    openrac_pose hero{};
    hero.size = sizeof hero;
    const gaddr at = moby(each.slot);
    if (!each.torso || !prey_(each.slot, hero)) return;
    openrac_spawn_from from{};
    from.oclass = kShot;
    from.level = kShotLevel;
    std::copy(each.ground.centre, each.ground.centre + 3, from.centre);
    std::copy(each.ground.extent, each.ground.extent + 3, from.extent);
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

// The hostile ones' shots are red. The allies' do harm: at home most of a Ranger's are for show, and only
// near the hero a few are not.
void Turncoats::see_to_shots() {
    const auto& memory = mod_.memory();
    // The array ends with one in state 255.
    for (gaddr at = moby_in(mod_, 0); memory.read<std::uint8_t>(at + kState) != 0xFF; at += kMobySize) {
        if (memory.read<std::uint16_t>(at + kOclass) != kShot || memory.read<std::uint8_t>(at + kState) >= 0x80) continue;
        const gaddr vars = memory.read<gaddr>(at + kVars), owner = memory.read<gaddr>(at + kOwner);
        if (vars == 0) continue;
        if (const Turncoat* const from = find(owner); from && from->ally)
            continue;
        else if (from)
            for (gaddr i = 0; i < 4; ++i) memory.write<std::uint32_t>(vars + kShotColours + i * 4, kShotRed[i]);
        else if (std::any_of(all_.begin(), all_.end(), [&](const Turncoat& each) { return each.friendly && moby(each.slot) == owner; })) {
            // One for show has no damage yet, and goes over its target's head.
            if (memory.read<float>(vars + kShotDamage) == 0.0f)
                memory.write<float>(vars + kShotAlong + 8, memory.read<float>(vars + kShotAlong + 8) - kShowAbove);
            memory.write<float>(vars + kShotDamage, kRangerDamage);
        }
    }
}

// A Ranger's own end takes his upper half along; the arena's does not.
void Turncoats::drop_torso(const Turncoat& each) const {
    const auto& memory = mod_.memory();
    if (each.torso && memory.read<std::uint16_t>(each.torso + kOclass) == kTorso && memory.read<std::uint8_t>(each.torso + kState) < 0x80)
        mod_.moby_kill(static_cast<int>((each.torso - moby_in(mod_, 0)) / kMobySize));
}

void Turncoats::tick() {
    if (all_.empty()) return;
    all_.erase(std::remove_if(all_.begin(), all_.end(),
                              [this](const Turncoat& each) {
                                  if (!gone(each)) return false;
                                  drop_torso(each);
                                  return true;
                              }),
               all_.end());
    hits();
    hits_on_allies();
    for (Turncoat& each : all_) {
        if (each.ranger)
            ranger(each);
        else {
            pace(each);
            if (!each.friendly) turret(each);
        }
    }
    see_to_shots();
}

void Turncoats::remove() {
    for (const Turncoat& each : all_) drop_torso(each);
    all_.clear();
}

}  // namespace annihilation
