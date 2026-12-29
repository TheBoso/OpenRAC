#include "online.hpp"

#include <algorithm>
#include <cmath>

#include "arena_memory.hpp"
#include "catalogue.hpp"
#include "shared.hpp"

namespace annihilation {
namespace {

using namespace level7;

// A moby.
constexpr gaddr kScale = 0x2C, kWhole = 0x30, kFar = 0x32, kKey = 0x40, kFrom = 0x42, kMoves = 0x43, kPart = 0x44, kPace = 0x48, kPlayed = 0x60,
                kColour = 0x78, kOwner = 0xB8;
constexpr gaddr kTeam = 0x7E;           // which of its class's palettes it is in
constexpr std::uint8_t kRanOut = 2;     // of kPlayed: its sequence has come to its end
constexpr std::uint16_t kUnseen = 0x41;
constexpr int kLevelOnly = 1;           // of the collision's flags
constexpr gaddr kHeroMoby = 0x001A71A0;         // the hero's moby
constexpr gaddr kPushedOut = 0x001EAAB0;        // coll_sphere_push's answer, where Veldin has it

// The hits (damage_queue_get), and the ring they are all in.
constexpr gaddr kRing = 0x001ECE80, kHitSize = 0x40, kHitCount = 64;
constexpr gaddr kHitAttacker = 0x20, kHitFlags = 0x24, kHitDamage = 0x2C, kHitVictim = 0x38, kPending = 0xA8;
constexpr std::uint32_t kFriendly = 0x10000, kHostile = 1;
constexpr gaddr kMost = 4, kTouch = 0x14;       // of its health's record: what it began with, and what its zap does

constexpr std::uint32_t kWhite = 0x7FFFFFFF;
constexpr int kFlashTicks = 4;
constexpr int kHitAgain = 8;
constexpr std::uint8_t kGone = 0xFD;    // the state of a moby that is no more
constexpr int kLastTicks = 40;          // from its end until its moby goes: what it leaves behind asks whose it is
constexpr float kQuarter = kPi / 2;
constexpr float kInTheWay = 0.5f;
constexpr float kMoved = 0.35f;         // in a tick, and not by itself

// The Rangers' shot of the campaign, which is the multiplayer's in all but its name (galactic_ranger_shot_spawn).
constexpr int kShot = 0x19C5, kShotLevel = 4;
constexpr gaddr kShotFrom = 0x00, kShotAlong = 0x20, kShotLength = 0x34, kShotAge = 0x38, kShotDamage = 0x3C, kShotColours = 0x44, kShotWidth = 0x54;
constexpr std::uint32_t kBlueShot[] = {0x60FF1010, 0x60DDDDDD, 0x007F1010, 0x00FF1010};
constexpr std::uint32_t kRedShot[] = {0x601010FF, 0x60DDDDDD, 0x0010107F, 0x001010FF};
constexpr std::uint32_t kGreyShot[] = {0x6080C0C0, 0x60DDDDDD, 0x00205050, 0x0080C0C0};

// The bolt of the campaign's shock droids (scoutbot_zap).
constexpr int kZap = 0x1B6F, kZapLevel = 5, kZapSlots = 10, kZapTicks = 20;
constexpr gaddr kZapTurns = 0x00, kZapLeft = 0x10, kZapPart = 0x14, kZapJoint = 0x1C, kZapTo = 0x30, kZapSlot = 0x60;

// Roller ball (ball_bot_net_update and ball_bot_pick_waypoint).
enum { kRises, kHovers, kRolls };
constexpr int kRiseTicks = 60, kRollTicks = 280;
constexpr float kRise = 0.025f, kRollFaster = 0.0125f, kRollMost = 0.3167f, kBallTurn = 0.0069813f, kBallTurnMost = 0.2094f;
constexpr float kBallSees = 40.0f, kBallNear = 1.4f, kBallMiddle = 0.5f, kBallWide = 0.55f, kBallDamage = 2.0f, kBallReach = 2.0f;
constexpr float kFall = 0.0125f, kFallMost = 0.6f, kStep = 1.2f;
// What makes them (ball_bot_spawner_net_think).
constexpr float kMakerSees = 50.0f;
constexpr int kNextBall = 250, kBallOut = 8;

// Shock droid (shock_droid_net_update, shock_droid_hover_step).
enum { kWaits, kWanders, kChases, kStrikes, kReturns };
constexpr float kDroidUp = 0.8f, kDroidBob = 0.5f, kDroidBobs = 0.0349f, kDroidMost = 0.1333f, kDroidSlower = 0.00167f, kDroidStops = 0.012f, kDroidClimb = 0.05f;
constexpr float kDroidGently = 0.0033f, kDroidFast = 0.0056f, kDroidTurn = 0.007f, kDroidTurnMost = 0.29f;
constexpr float kDroidSees = 28.0f, kDroidLeash = 35.0f, kDroidNear = 3.5f, kDroidDamage = 3.0f;
constexpr int kDroidRests = 200, kDroidJoint = 3;
// What makes them (droid_spawner_net_think).
constexpr int kNextDroid = 300, kDroidOut = 51, kDroidsMost = 6;

// Battledrone (squad_bot_steer_to, squad_bot_update).
enum { kAims, kFires, kRecovers, kReels, kFalls };
constexpr float kDroneUp = 1.5f, kDroneSees = 43.0f, kDroneDamage = 2.0f, kDronePull = 0.04f, kDroneGives = 0.156f, kDroneGivesNear = 0.3f;

// Ranger (ranger_net_update).
enum { kStandMoves = 0, kFireMoves = 4, kBetweenMoves = 5, kWalkMoves = 9, kWalkFireMoves = 10 };
constexpr float kRangerSees = 30.0f, kRangerKeeps = 37.0f, kRangerDamage = 2.0f, kPatrol = 0.042f, kFights = 0.08f, kRuns = 0.2f;
constexpr float kWalkFaster = 0.0025f, kLeash = 24.0f, kFarShot = 16.0f, kNearEnough = 9.0f;
constexpr float kAimTurn = 0.007f, kAimMost = 0.14f, kOnTarget = 0.25f;

float flat(const Vec& a, const Vec& b) { return std::hypot(a.x - b.x, a.y - b.y); }
float bearing(const Vec& from, const Vec& to) { return std::atan2(to.y - from.y, to.x - from.x); }
float round(float angle) { return std::remainder(angle, 2 * kPi); }
Vec along(float yaw) { return {std::cos(yaw), std::sin(yaw), 0}; }
Vec place_of(const openrac_pose& pose) { return {pose.position[0], pose.position[1], pose.position[2]}; }

openrac_spawn_from order(int oclass, int level, std::uint32_t flags, const Vec& at, float yaw) {
    openrac_spawn_from made{};
    made.oclass = oclass;
    made.level = level;
    made.flags = flags;
    made.yaw = yaw;
    const float parts[] = {at.x, at.y, at.z};
    std::copy(parts, parts + 3, made.position);
    std::copy(parts, parts + 3, made.centre);
    std::fill(made.extent, made.extent + 3, 60.0f);
    return made;
}

}  // namespace

bool Online::is(int oclass) { return is_online(oclass); }
float Online::size(int oclass) { return oclass == kSquadDrone ? 0.4f : 1.0f; }
float Online::height(int oclass) {
    switch (oclass) {
        case kShockDroid: return kDroidUp;
        case kSquadDrone: return kDroneUp;
        default: return 0.0f;
    }
}
int Online::health(int oclass) {
    switch (oclass) {
        case kRollerBall: return 1;
        case kShockDroid: return 10;
        case kSquadDrone: return 5;
        case kTeamRanger: return 30;
        default: return 75;
    }
}
bool Online::travels(int oclass) { return is(oclass) && oclass != kRollerBallSpawner && oclass != kShockDroidSpawner; }
bool Online::against_all(int look) { return look == kGreyTeam; }

// ---- its moby --------------------------------------------------------------------------------------------------

gaddr Online::moby(int slot) const { return moby_in(mod_, slot); }

Vec Online::where(int slot) const {
    const auto& memory = mod_.memory();
    const gaddr at = moby(slot) + kPosition;
    return {memory.read<float>(at), memory.read<float>(at + 4), memory.read<float>(at + 8)};
}

Online::One* Online::find(int slot) {
    const auto at = std::find_if(all_.begin(), all_.end(), [slot](const One& one) { return one.slot == slot; });
    return at == all_.end() ? nullptr : &*at;
}

bool Online::gone(const One& one) const {
    const gaddr at = moby(one.slot);
    return mod_.memory().read<std::uint8_t>(at + kState) >= 0x80 || mod_.memory().read<std::uint16_t>(at + kClass) != one.oclass;
}

void Online::state(One& one, int to) {
    one.state = to;
    one.ticks = 0;
    one.fired = false;
}

// The game itself goes on with a sequence, of any moby.
void Online::play(int slot, int moves, int ticks, bool again) const {
    if (slot < 0 || (!again && playing(slot) == moves)) return;
    if (const auto blend = shared<void (*)(gaddr, int, int, int)>(mod_, Shared::Blend)) blend(moby(slot), moves, 0, ticks);
    pace(slot, 1.0f);
}

int Online::playing(int slot) const { return mod_.memory().read<std::uint8_t>(moby(slot) + kMoves); }

float Online::key(int slot) const {
    const auto& memory = mod_.memory();
    const gaddr at = moby(slot);
    // Still on the way from the last sequence.
    if (memory.read<std::uint8_t>(at + kFrom) != memory.read<std::uint8_t>(at + kMoves)) return 0;
    return static_cast<float>(memory.read<std::uint8_t>(at + kKey)) + memory.read<float>(at + kPart);
}

bool Online::played(int slot) const { return mod_.memory().read<std::uint8_t>(moby(slot) + kPlayed) & kRanOut; }
void Online::pace(int slot, float times) const { mod_.memory().write<float>(moby(slot) + kPace, times); }

void Online::sound(const One& one, int which) const {
    if (const auto play = shared<int (*)(int, int, gaddr, int)>(mod_, Shared::ClassSound)) play(which, 0, moby(one.slot), one.oclass);
}

Vec Online::point(int slot, int which) const {
    const auto& memory = mod_.memory();
    const auto find = shared<void (*)(gaddr, int, gaddr)>(mod_, Shared::Point);
    const gaddr to = mod_.guest_block("point", 16);
    if (!find || !to) return where(slot) + Vec{0, 0, 1.0f};
    find(moby(slot), which, to);
    return {memory.read<float>(to), memory.read<float>(to + 4), memory.read<float>(to + 8)};
}

bool Online::line(const One& one, const Vec& from, const Vec& to, int flags, Vec* hit) const {
    float at[3] = {};
    const bool met = first_hit(mod_, {from.x, from.y, from.z}, {to.x, to.y, to.z}, flags, moby(one.slot), at);
    if (met && hit) *hit = {at[0], at[1], at[2]};
    return met;
}

bool Online::ground(const One& one, const Vec& at, float up, float down, float& z) const {
    Vec hit;
    if (!line(one, at + Vec{0, 0, up}, at - Vec{0, 0, down}, kSolid, &hit)) return false;
    z = hit.z;
    return true;
}

// Out of what the ball round it, so high over its place, is in.
void Online::push_out(One& one, float up, float radius) {
    const auto& memory = mod_.memory();
    const auto push = shared<int (*)(gaddr, int, gaddr, float)>(mod_, Shared::SpherePush);
    const gaddr middle = mod_.guest_block("point", 16);
    if (!push || !middle) return;
    const float from[] = {one.at.x, one.at.y, one.at.z + up, 1.0f};
    for (gaddr i = 0; i < 4; ++i) memory.write<float>(middle + i * 4, from[i]);
    if (!push(middle, 0, moby(one.slot), radius)) return;
    const gaddr to = mod_.relocate_level(1, kPushedOut);
    const Vec by{memory.read<float>(to) - from[0], memory.read<float>(to + 4) - from[1], memory.read<float>(to + 8) - from[2]};
    if (!(length(by) < 2 * radius)) return;
    one.at = one.at + Vec{by.x, by.y, std::clamp(by.z, -0.06f, 0.06f)};
}

// Where it is now, and a Ranger's upper half on it, which looks somewhere else.
void Online::put(One& one, float yaw_of_torso) {
    const auto& memory = mod_.memory();
    const auto bounds = shared<void (*)(gaddr)>(mod_, Shared::UpdateBounds);
    const auto place = [&](int slot, const Vec& at, float yaw) {
        const float parts[] = {at.x, at.y, at.z};
        for (gaddr i = 0; i < 3; ++i) memory.write<float>(moby(slot) + kPosition + i * 4, parts[i]);
        memory.write<float>(moby(slot) + kYaw, yaw);
        if (bounds) bounds(moby(slot));
    };
    place(one.slot, one.at, one.yaw);
    if (one.torso >= 0) place(one.torso, point(one.slot, 0), yaw_of_torso);
    one.before = one.at;
}

// Faster and faster at first, and slower in time to stop where it is to look.
void Online::turn(float& yaw, float& turning, float to, float faster, float most) const {
    const float off = round(to - yaw);
    const float want = std::copysign(std::min(most, std::sqrt(2 * faster * std::fabs(off))), off);
    turning = std::fabs(off) < faster ? off : turning + std::clamp(want - turning, -2 * faster, 2 * faster);
    yaw = round(yaw + turning);
}

float Online::random(float from, float to) { return std::uniform_real_distribution<float>(from, to)(random_); }

// ---- whom it fights ----------------------------------------------------------------------------------------------

void Online::look(One& one, float reach, int every) {
    if ((one.age + one.slot) % every == 0) {
        one.target = one.setup.calm && !fight_all_ ? Target{} : world_.look(one.slot, one.at, reach);
        // What it meets may be the one it looks for.
        Vec hit = one.target.at;
        line(one, one.at + Vec{0, 0, 1.0f}, one.target.at, kLevelOnly, &hit);
        one.sees = one.target && length(hit - one.target.at) < one.target.room + kInTheWay;
    } else if (one.target) {
        // Where it is by now.
        const Vec now = where(one.target.slot);
        one.target.at.x = now.x;
        one.target.at.y = now.y;
        if (mod_.memory().read<std::uint8_t>(moby(one.target.slot) + kState) >= 0x80) one.target = {};
    }
}

// Whoever hit it last does nothing for some ticks after each hit (moby_hit_damage). The game takes a hit off a moby when
// its update has run, which these have none of: it would be there until the ring comes round.
float Online::hit_on(One& one, int slot) const {
    const auto get = shared<gaddr (*)(gaddr, int, int)>(mod_, Shared::QueueGet);
    const gaddr hit = get && slot >= 0 ? get(moby(slot), static_cast<int>(kFriendly), 0) : 0;
    if (!hit) return 0.0f;
    const auto& memory = mod_.memory();
    memory.write<std::uint8_t>(moby(slot) + kPending, 0xFF);
    const gaddr by = memory.read<gaddr>(hit + kHitAttacker);
    const bool again = by != 0 && by == one.hitter && one.since_hit < kHitAgain;
    one.hitter = by;
    one.since_hit = 0;
    return again ? 0.0f : std::max(0.0f, memory.read<float>(hit + kHitDamage));
}

void Online::hits(One& one) {
    const auto& memory = mod_.memory();
    ++one.since_hit;
    if (one.hitter && memory.read<std::uint8_t>(one.hitter + kState) >= kGone) one.hitter = 0;
    const float damage = hit_on(one, one.slot) + hit_on(one, one.torso);
    if (damage > 0) {
        one.health -= damage;
        one.flash = kFlashTicks;
        if (one.oclass == kSquadDrone && one.state != kFalls && one.health > 0) {
            state(one, kReels);
            play(one.slot, 8, 3, true);
        }
        if (one.oclass == kRollerBallSpawner && one.state == 0) play(one.slot, 3, 3, true);
    }
    const gaddr vars = memory.read<gaddr>(moby(one.slot) + kVars), record = vars ? memory.read<gaddr>(vars) : 0;
    if (record) memory.write<float>(record, std::max(0.0f, one.health));
    if (one.flash == 0) return;
    const std::uint32_t colour = --one.flash > 0 ? kWhite : one.colour;
    memory.write<std::uint32_t>(moby(one.slot) + kColour, colour);
    if (one.torso >= 0) memory.write<std::uint32_t>(moby(one.torso) + kColour, colour);
}

// As a roller ball's (ball_bot_net_messages), with or without what it does to who is near.
void Online::explode(const One& one, const Vec& at, float size, float damage, float radius) const {
    using Explosion = int (*)(gaddr, int, int, int, int, int, int, int, float, float, float, float, int, int, int, int, int, int, int, int, int, int, int, int,
                              int, int, int, int, int, int);
    const auto& memory = mod_.memory();
    const auto spawn = shared<Explosion>(mod_, Shared::Explosion);
    const gaddr place = mod_.guest_block("point", 16);
    if (!spawn || !place) return;
    const float parts[] = {at.x, at.y, at.z, 1.0f};
    for (gaddr i = 0; i < 4; ++i) memory.write<float>(place + i * 4, parts[i]);
    const auto made = static_cast<gaddr>(spawn(place, 0, 10, 4, 5, 5, 10, 0, size, 3.0f, damage, radius, 0, 1, 0, 0, 1, 0, damage > 0 ? 1 : 0x1010000, 0,
                                               0x388EF7, 0x63F7, 0x407FFF, 0x20FF, 0x8FFF, 0x3064FF, 0x7F60A0FF, 0x280000FF, 0x3064FF, 0));
    if (made) memory.write<gaddr>(made + kOwner, moby(one.slot));
}

void Online::die(One& one) {
    const auto& memory = mod_.memory();
    const gaddr at = moby(one.slot);
    one.over = true;
    one.ticks = 0;
    const bool ball = one.oclass == kRollerBall, machine = one.oclass == kRollerBallSpawner || one.oclass == kShockDroidSpawner;
    const float size = std::max(1.0f, one.setup.size);
    explode(one, one.at + Vec{0, 0, ball ? kBallMiddle : 0.8f}, (machine ? 1.4f : 0.8f) * size, ball ? kBallDamage : 0.0f, kBallReach * size);
    sound(one, ball ? 4 : one.oclass == kSquadDrone ? 11 : one.oclass == kShockDroid ? 1 : one.oclass == kTeamRanger ? 3 : 2);
    if (one.torso >= 0) mod_.moby_kill(one.torso);
    one.torso = -1;
    memory.write<std::uint16_t>(at + kMode, static_cast<std::uint16_t>(memory.read<std::uint16_t>(at + kMode) | kUnseen));
    memory.write<gaddr>(at + kHits, 0);
}

void Online::shoot(const One& one, const Vec& from, const Vec& to, float damage, const std::uint32_t (&colours)[4]) {
    const auto& memory = mod_.memory();
    const int slot = mod_.moby_spawn_from(order(kShot, kShotLevel, one.setup.flags, from, bearing(from, to)));
    const gaddr shot = slot < 0 ? 0 : moby(slot), vars = shot ? memory.read<gaddr>(shot + kVars) : 0;
    if (!vars) return;
    memory.write<gaddr>(shot + kOwner, moby(one.slot));
    const float start[] = {from.x, from.y, from.z}, end[] = {to.x, to.y, to.z};
    for (gaddr i = 0; i < 3; ++i) {
        memory.write<float>(vars + kShotFrom + i * 4, start[i]);
        memory.write<float>(vars + kShotAlong + i * 4, end[i] - start[i]);
    }
    memory.write<float>(vars + kShotLength, 0.0f);
    memory.write<float>(vars + kShotAge, 0.0f);
    memory.write<float>(vars + kShotDamage, damage);
    memory.write<float>(vars + kShotWidth, 0.65f);
    for (gaddr i = 0; i < 4; ++i) memory.write<std::uint32_t>(vars + kShotColours + i * 4, colours[i]);
}

// It hits what is on its line by itself, for as much as the record of who made it says.
void Online::zap(const One& one, const Vec& to, float damage) {
    const auto& memory = mod_.memory();
    const gaddr own = memory.read<gaddr>(moby(one.slot) + kVars), record = own ? memory.read<gaddr>(own) : 0;
    if (!record) return;
    const Vec from = point(one.slot, kDroidJoint);
    const int slot = mod_.moby_spawn_from(order(kZap, kZapLevel, one.setup.flags, from, 0));
    const gaddr bolt = slot < 0 ? 0 : moby(slot), vars = bolt ? memory.read<gaddr>(bolt + kVars) : 0;
    if (!vars) return;
    memory.write<std::uint8_t>(record + kTouch, static_cast<std::uint8_t>(std::lround(damage)));
    memory.write<std::uint8_t>(bolt + kState, 0);
    memory.write<std::uint8_t>(bolt + kWhole, 0xFF);
    memory.write<std::uint16_t>(bolt + kFar, 0xFF);
    memory.write<gaddr>(bolt + kOwner, moby(one.slot));
    memory.write<std::int32_t>(vars + kZapSlot, zaps_ = (zaps_ + 1) % kZapSlots);
    memory.write<std::int32_t>(vars + kZapJoint, kDroidJoint);
    memory.write<std::int32_t>(vars + kZapLeft, kZapTicks);
    memory.write<float>(vars + kZapPart, 1.0f / kZapTicks);
    // A little past the middle of whom it is for.
    const Vec end = to + (to - from) * 0.15f;
    const float parts[] = {end.x, end.y, end.z, 1.0f};
    for (gaddr i = 0; i < 4; ++i) memory.write<float>(vars + kZapTo + i * 4, parts[i]);
    for (gaddr i = 0; i < 3; ++i) {
        memory.write<float>(vars + kZapTurns + i * 4, random(-kPi, kPi));
        memory.write<float>(bolt + kRotation + i * 4, random(-kPi, kPi));
    }
}

// At home the shots are of the hero's side: what an enemy's has hit of the hero becomes a hit of an enemy (as in
// turncoats.cpp). And what one of them hits of its own side comes to nothing, as in the multiplayer.
void Online::see_to_shots() {
    const auto& memory = mod_.memory();
    const gaddr hero = memory.read<gaddr>(kHeroMoby), ring = here(mod_, kRing);
    for (gaddr at = ring; at < ring + kHitCount * kHitSize; at += kHitSize) {
        const auto flags = memory.read<std::uint32_t>(at + kHitFlags);
        const gaddr by = memory.read<gaddr>(at + kHitAttacker);
        const gaddr victim = memory.read<gaddr>(at + kHitVictim);
        if (victim == 0 || (flags & kFriendly) == 0 || by == 0) continue;
        const int what = memory.read<std::uint16_t>(by + kClass);
        if (what != kShot && what != kZap) continue;
        const gaddr owner = memory.read<gaddr>(by + kOwner);
        const auto from = std::find_if(all_.begin(), all_.end(), [&](const One& one) { return moby(one.slot) == owner; });
        if (from == all_.end()) continue;
        if (victim != hero) {
            const auto whole = std::find_if(all_.begin(), all_.end(), [&](const One& one) { return one.torso >= 0 && moby(one.torso) == victim; });
            const int other = whole != all_.end() ? whole->slot : static_cast<int>((victim - moby(0)) / kMobySize);
            if (!world_.spares(from->slot, other)) continue;
            memory.write<gaddr>(at + kHitVictim, 0);
            if (memory.read<std::uint8_t>(victim + kPending) == (at - ring) / kHitSize) memory.write<std::uint8_t>(victim + kPending, 0xFF);
            continue;
        }
        // In a fight of all against all it is of both kinds once the hero has had it.
        if (what != kShot || (fight_all_ ? (flags & kHostile) != 0 : (from->setup.flags & OPENRAC_SPAWN_FROM_FRIENDLY) != 0)) continue;
        memory.write<std::uint32_t>(at + kHitFlags, (flags & ~kFriendly) | kHostile);
        if (memory.read<std::uint8_t>(hero + kPending) == 0xFF)
            memory.write<std::uint8_t>(hero + kPending, static_cast<std::uint8_t>((at - ring) / kHitSize));
    }
}

// ---- making, following, ending -----------------------------------------------------------------------------------

void Online::add(int slot, int oclass, const Setup& setup) {
    remove(slot);
    const auto& memory = mod_.memory();
    const gaddr at = moby(slot);
    One one;
    one.slot = slot;
    one.oclass = oclass;
    one.setup = setup;
    one.health = static_cast<float>(setup.health ? setup.health : health(oclass));
    one.at = one.before = one.home = where(slot);
    one.floor = one.home.z = one.home.z - height(oclass);
    one.goal = one.home + Vec{0, 0, height(oclass)};
    one.yaw = one.aim = memory.read<float>(at + kYaw);
    one.scale = memory.read<float>(at + kScale);
    one.colour = memory.read<std::uint32_t>(at + kColour);
    one.phase = random(-kPi, kPi);
    one.age = static_cast<int>(random_() % 64);
    one.pause = static_cast<int>(random(60, 200));
    const gaddr vars = memory.read<gaddr>(at + kVars), record = vars ? memory.read<gaddr>(vars) : 0;
    if (record) {
        memory.write<float>(record, one.health);
        memory.write<std::int16_t>(record + kMost, static_cast<std::int16_t>(one.health));
    }
    memory.write<std::uint8_t>(at + kWhole, 0xFF);
    memory.write<std::uint16_t>(at + kFar, 0xFF);
    if (oclass == kTeamRanger) {
        openrac_spawn_from half = order(kTeamRangerTorso, kOnlineLevel, setup.flags, point(slot, 0), one.yaw);
        half.scale = setup.size == 1.0f ? 0.0f : setup.size;
        one.torso = mod_.moby_spawn_from(half);
        const int team = 0x80 | std::clamp(setup.look - kBlueTeam, 0, 2) << 4;
        for (const int part : {slot, one.torso})
            if (part >= 0)
                memory.write<std::uint8_t>(moby(part) + kTeam, static_cast<std::uint8_t>((memory.read<std::uint8_t>(moby(part) + kTeam) & 0x0F) | team));
        if (one.torso >= 0) {
            memory.write<gaddr>(moby(one.torso) + kOwner, at);
            memory.write<std::uint8_t>(moby(one.torso) + kWhole, 0xFF);
            memory.write<std::uint16_t>(moby(one.torso) + kFar, 0xFF);
        }
    }
    all_.push_back(one);
}

void Online::start(int slot) {
    One* one = find(slot);
    if (!one) return;
    one->started = true;
    // It grows as it comes up.
    if (one->oclass == kRollerBall) mod_.memory().write<float>(moby(slot) + kScale, one->scale / kRiseTicks);
}

void Online::remove(int slot) {
    all_.remove_if([slot](const One& one) { return one.slot == slot; });
}

void Online::lead(int slot, const openrac_pose* hero, int place) {
    One* one = find(slot);
    if (!one) return;
    // Where he leaves it, it stays.
    if (one->leads && !hero) one->home = {one->at.x, one->at.y, one->floor};
    one->leads = hero != nullptr;
    if (hero) one->hero = *hero;
    one->place = place;
}

void Online::greet(int slot) {
    if (const One* one = find(slot)) sound(*one, 10);
}

// Its place in the fan behind the hero, or as near to it as there is room (squad_controller_update).
Vec Online::beside(const One& one, float up) const {
    constexpr float aside[] = {0.70f, 0.26f, -0.35f, -0.87f}, out[] = {2.5f, 2.0f, 2.0f, 2.5f};
    const int row = one.place / 4, i = one.place % 4;
    const Vec chest = place_of(one.hero) + Vec{0, 0, up};
    const float far = out[i] + static_cast<float>(row) * 1.7f + (one.oclass == kSquadDrone ? 0.0f : 1.2f);
    const Vec to = chest + along(one.hero.rotation[2] + kPi + aside[i]) * far;
    Vec hit;
    return line(one, chest, to, kSolid, &hit) ? chest + (hit - chest) * 0.65f : to;
}

void Online::tick() {
    for (auto it = all_.begin(); it != all_.end();) {
        if (!gone(*it)) {
            ++it;
            continue;
        }
        if (it->torso >= 0 && mod_.memory().read<std::uint16_t>(moby(it->torso) + kClass) == kTeamRangerTorso) mod_.moby_kill(it->torso);
        it = all_.erase(it);
    }
    if (all_.empty()) return;
    see_to_shots();
    const auto& memory = mod_.memory();
    // Those sent out meanwhile are at the end of the list, and begin the next tick.
    auto it = all_.begin();
    for (std::size_t left = all_.size(); left > 0; --left, ++it) {
        One& one = *it;
        ++one.age;
        ++one.ticks;
        if (one.over) {
            if (one.ticks == kLastTicks) mod_.moby_kill(one.slot);
            continue;
        }
        const Vec now = where(one.slot);
        if (length(now - one.before) > kMoved) {
            // Somebody has moved it: its place is there now.
            one.home = one.goal = now;
            ground(one, now, 1.0f, 12.0f, one.home.z);
            one.floor = one.home.z;
            one.speed = {};
            one.yaw = one.aim = memory.read<float>(moby(one.slot) + kYaw);
        }
        one.at = one.before = now;
        if (!one.started || !world_.runs(one.slot)) {
            one.yaw = one.aim = memory.read<float>(moby(one.slot) + kYaw);
            --one.ticks;
            if (one.torso >= 0) put(one, one.aim);
            continue;
        }
        hits(one);
        if (one.health <= 0 && one.oclass != kSquadDrone) {
            die(one);
            continue;
        }
        switch (one.oclass) {
            case kRollerBall: ball(one); break;
            case kRollerBallSpawner: ball_maker(one); break;
            case kShockDroid: droid(one); break;
            case kShockDroidSpawner: droid_maker(one); break;
            case kSquadDrone: drone(one); break;
            default: ranger(one);
        }
        if (!one.over) put(one, one.aim);
    }
}

// ---- roller balls ------------------------------------------------------------------------------------------------

// The first way that is clear: straight at whom it is after, and then more and more aside.
void Online::find_way(One& one) {
    const Vec from = one.at + Vec{0, 0, kBallMiddle};
    const float straight = bearing(one.at, one.target.at), far = flat(one.at, one.target.at);
    float most = 0;
    for (int i = 0; i <= 20; ++i) {
        const float aside = static_cast<float>((i + 1) / 2) * 0.17453f * (i % 2 ? 1.0f : -1.0f);
        const Vec way = along(straight + aside);
        const float reach = i == 0 ? std::max(far - 1.0f, 0.5f) : std::clamp(far, 6.0f, 15.0f);
        Vec hit = from + way * reach;
        if (!line(one, from, hit, kSolid, &hit)) {
            one.goal = one.at + way * (i == 0 ? far : reach);
            return;
        }
        if (const float free = flat(from, hit); free > most) {
            most = free;
            one.goal = one.at + way * free;
        }
    }
}

void Online::ball(One& one) {
    if (one.state == kRises) {
        const int part = std::min(one.ticks, kRiseTicks);
        mod_.memory().write<float>(moby(one.slot) + kScale, one.scale * static_cast<float>(part) / kRiseTicks);
        one.at.z += kRise;
        if (part < kRiseTicks) return;
        one.home = one.at;
        return state(one, kHovers);
    }
    if (one.state == kHovers) {
        play(one.slot, 0, 6);
        look(one, kBallSees, 8);
        if (one.target) {
            one.turning = 0;
            one.speed = {};
            sound(one, 3);
            find_way(one);
            return state(one, kRolls);
        }
        if (one.leads) {
            one.home = one.at;
            return steer(one, beside(one, 1.0f));
        }
        one.phase += 0.05f;
        one.at = one.at + (one.home + Vec{0, 0, std::sin(one.phase) * 0.2f} - one.at) * 0.1f;
        return;
    }
    // After whom it has seen, until it is there or its time is over.
    play(one.slot, 1, 4);
    look(one, kBallSees * 2, 8);
    if (one.target && (one.age % 12 == 0 || one.stuck > 4)) {
        find_way(one);
        one.stuck = 0;
    }
    turn(one.yaw, one.turning, bearing(one.at, one.goal), kBallTurn, kBallTurnMost);
    const float off = std::fabs(round(bearing(one.at, one.goal) - one.yaw));
    float fast = std::hypot(one.speed.x, one.speed.y);
    fast = off < kQuarter ? std::min(fast + kRollFaster, kRollMost) : std::max(fast - kRollFaster, 0.05f);
    const Vec from = one.at, way = along(one.yaw);
    one.speed.x = way.x * fast;
    one.speed.y = way.y * fast;
    one.at = one.at + Vec{one.speed.x, one.speed.y, 0};
    push_out(one, kBallMiddle + 0.15f, kBallWide * one.setup.size);
    if (flat(one.at, from) < fast * 0.4f) ++one.stuck;
    float floor = 0;
    one.speed.z = std::max(one.speed.z - kFall, -kFallMost);
    const bool there = ground(one, one.at, kStep, 30.0f, floor);
    one.at.z += one.speed.z;
    if (there && one.at.z < floor) {
        one.at.z = std::min(floor, one.at.z + 0.3f);
        one.speed.z = 0;
    }
    const bool near = one.target && flat(one.at, one.target.at) < kBallNear * std::max(1.0f, one.setup.size) && std::fabs(one.target.at.z - one.at.z) < 3.0f;
    if (near || one.ticks > kRollTicks) die(one);
}

void Online::ball_maker(One& one) {
    if (playing(one.slot) != 0 && played(one.slot)) play(one.slot, 0, 6);
    if (one.state == 1) {
        if (one.ticks == kBallOut) world_.send(one.slot, kRollerBall, point(one.slot, 0), one.yaw);
        if (one.ticks > kRiseTicks) state(one, 0);
        return;
    }
    // One at a time.
    if (one.age % 8 == 0 && world_.alive(one.slot) > 0) one.rest = kNextBall;
    if (one.rest > 0) {
        --one.rest;
        return;
    }
    look(one, kMakerSees, 8);
    if (!one.target) return;
    play(one.slot, 2, 3, true);
    one.rest = kNextBall;
    state(one, 1);
}

// ---- shock droids ------------------------------------------------------------------------------------------------

void Online::droid(One& one) {
    const auto go = [&](const Vec& to, float faster) {
        const float way = bearing(one.at, to);
        turn(one.yaw, one.turning, way, kDroidTurn, kDroidTurnMost);
        if (std::fabs(round(way - one.yaw)) < kQuarter / 2) one.speed = one.speed + along(one.yaw) * faster;
        return flat(one.at, to);
    };
    if (one.leads) {
        const Vec to = beside(one, 1.0f);
        one.home.x = to.x;
        one.home.y = to.y;
        if (flat(one.at, one.home) > 6.0f && (one.state == kWaits || one.state == kWanders)) state(one, kReturns);
    }
    if (one.rest > 0) --one.rest;
    switch (one.state) {
        case kWaits:
        case kWanders:
            look(one, kDroidSees, 8);
            if (one.target && one.sees && one.rest == 0) {
                state(one, kChases);
                break;
            }
            play(one.slot, one.state == kWanders ? 2 : 0, 6);
            if (one.state == kWaits && one.ticks > kDroidRests) {
                one.goal = one.home + along(random(-kPi, kPi)) * random(1.0f, 3.0f);
                state(one, kWanders);
            } else if (one.state == kWanders && (go(one.goal, kDroidGently) < 0.5f || one.ticks > 240)) {
                state(one, kWaits);
            }
            break;
        case kChases:
            look(one, kDroidLeash, 8);
            play(one.slot, 2, 6);
            if (!one.target || flat(one.target.at, one.home) > kDroidLeash || one.ticks > 900) {
                state(one, kReturns);
            } else if (go(one.target.at, kDroidFast) < kDroidNear + one.setup.size - 1 && std::fabs(one.target.at.z - one.at.z) < 5.0f) {
                state(one, kStrikes);
                play(one.slot, 3, 4, true);
            }
            break;
        case kStrikes: {
            look(one, kDroidLeash, 8);
            if (one.target) turn(one.yaw, one.turning, bearing(one.at, one.target.at), kDroidTurn, kDroidTurnMost);
            const float at = key(one.slot);
            if (at >= 9 && !one.fired && one.target) {
                one.fired = true;
                zap(one, one.target.at, kDroidDamage);
            }
            pace(one.slot, at >= 9 && at <= 14 ? 0.6f : 1.0f);
            if (at < 14 && one.ticks < 180) break;
            one.rest = kDroidRests;
            state(one, kReturns);
            break;
        }
        default:
            play(one.slot, 2, 6);
            if (go(one.home, kDroidFast) < 1.0f || one.ticks > 900) state(one, kWaits);
    }
    // It stops to strike: its bolt is made for some way.
    const float slower = one.state == kStrikes ? kDroidStops : kDroidSlower;
    if (const float fast = std::hypot(one.speed.x, one.speed.y); fast > 0) one.speed = one.speed * (std::clamp(fast - slower, 0.0f, kDroidMost) / fast);
    one.at = one.at + Vec{one.speed.x, one.speed.y, 0};
    if (one.age % 4 == 0) {
        float floor = 0;
        one.floor = ground(one, one.at, 1.5f, 10.0f, floor) ? floor : one.leads ? one.hero.position[2] : one.home.z;
    }
    one.phase = round(one.phase + kDroidBobs);
    one.at.z += std::clamp(one.floor + kDroidUp + kDroidBob * std::sin(one.phase) - one.at.z, -kDroidClimb, kDroidClimb);
    push_out(one, 0.8f, 0.8f * one.setup.size);
}

void Online::droid_maker(One& one) {
    if (one.rest > 0) --one.rest;
    if (one.state == 1) {
        if (one.ticks < kDroidOut) return;
        world_.send(one.slot, kShockDroid, one.goal, bearing(one.at, one.goal));
        one.rest = kNextDroid;
        one.pause = 60;
        return state(one, 0);
    }
    look(one, kMakerSees, 8);
    if (one.target && one.rest == 0 && world_.alive(one.slot) < kDroidsMost) {
        // Before it, with nothing in between.
        const Vec from = one.at + Vec{0, 0, 1.0f}, to = from + along(one.yaw + random(-0.52f, 0.52f)) * random(3.5f, 5.0f);
        float floor = 0;
        if (!line(one, from, to, kSolid) && ground(one, to, 0.5f, 5.0f, floor)) {
            one.goal = {to.x, to.y, floor};
            one.speed = {};
            play(one.slot, 2, 3, true);
            return state(one, 1);
        }
    }
    // Round its place, a little way at a time.
    if (one.pause > 0) {
        if (playing(one.slot) != 2 || played(one.slot)) play(one.slot, 0, 8);
        if (--one.pause == 0) {
            one.goal = one.home + along(random(-kPi, kPi)) * random(2.0f, 7.0f);
            one.ticks = 0;
        }
        return;
    }
    play(one.slot, 1, 8);
    if (walk(one, one.goal, 0.05f, 0.6f) || one.ticks > 1200) one.pause = static_cast<int>(random(40, 160));
}

// ---- battledrones ------------------------------------------------------------------------------------------------

void Online::steer(One& one, const Vec& to) {
    const Vec hero = place_of(one.hero);
    const bool close = one.leads && flat(hero, one.at) < 1.3f;
    one.speed = one.speed + ((to - one.at) * kDronePull - one.speed) * (close ? kDroneGivesNear : kDroneGives);
    if (const float fast = length(one.speed); fast > 0.6f) one.speed = one.speed * (0.6f / fast);
    one.at = one.at + Vec{one.speed.x, one.speed.y, one.speed.z * 0.88f};
    if (one.leads && flat(hero, one.at) < 1.1f) one.at = one.at + along(bearing(hero, one.at)) * 0.12f;
    push_out(one, 0.0f, 0.7f);
}

void Online::drone(One& one) {
    if (one.health <= 0) {
        // Down to the floor, and there it goes.
        if (one.state != kFalls) {
            state(one, kFalls);
            play(one.slot, 9, 3, true);
            one.floor = one.at.z - 2.0f;
            ground(one, one.at, 0.0f, 30.0f, one.floor);
            one.speed = {};
        }
        one.speed.z = std::max(one.speed.z - 0.006f, -0.25f);
        one.at.z += one.speed.z;
        if (one.at.z <= one.floor + 0.3f || one.ticks > 120) die(one);
        return;
    }
    look(one, kDroneSees, 10);
    if (one.leads) {
        // While the hero stands they keep where they are.
        const Vec hero = place_of(one.hero);
        const bool moved = length(hero - one.home) > 0.03f;
        one.home = hero;
        if (moved || flat(one.goal, hero) > 4.5f || std::fabs(one.goal.z - hero.z - kDroneUp) > 1.0f) one.goal = beside(one, kDroneUp);
    } else if (--one.pause <= 0 || (!one.target && flat(one.goal, one.home) > 3.0f)) {
        one.pause = static_cast<int>(random(90, 200));
        Vec to = one.home + along(random(-kPi, kPi)) * random(0.0f, 1.5f);
        if (one.target) {
            // By itself it keeps some way from whom it shoots at, now on this side and now on that.
            to = one.target.at + along(bearing(one.target.at, one.at) + random(-0.8f, 0.8f)) * random(6.0f, 11.0f);
            if (flat(to, one.home) > kLeash) to = one.home + along(bearing(one.home, to)) * kLeash;
        }
        float floor = one.home.z;
        ground(one, to, 4.0f, 15.0f, floor);
        to.z = floor + kDroneUp + random(0.0f, 0.5f);
        if (!line(one, one.at, to, kSolid) || !one.target) one.goal = to;
    }
    one.phase = round(one.phase + 0.04f);
    steer(one, one.goal + Vec{0, 0, std::sin(one.phase) * 0.15f});
    turn(one.yaw, one.turning, one.target ? bearing(one.at, one.target.at) : one.leads ? one.hero.rotation[2] : one.yaw, 0.007f, 0.18f);

    switch (one.state) {
        case kFires:
            if (!one.fired && key(one.slot) >= 1) {
                one.fired = true;
                if (one.target)
                    shoot(one, point(one.slot, 0), one.target.at + Vec{random(-0.3f, 0.3f), random(-0.3f, 0.3f), random(-0.3f, 0.3f)}, kDroneDamage,
                          (one.setup.flags & OPENRAC_SPAWN_FROM_FRIENDLY) ? kBlueShot : kRedShot);
            }
            if (!(one.ticks > 4 && played(one.slot)) && one.ticks < 60) break;
            state(one, kRecovers);
            play(one.slot, 7, 3, true);
            break;
        case kRecovers:
        case kReels:
            if (!(one.ticks > 4 && played(one.slot)) && one.ticks < 90) break;
            state(one, kAims);
            one.rest = static_cast<int>(random(20, 60));
            break;
        default:
            play(one.slot, one.target ? 5 : 0, 6);
            if (one.rest > 0) {
                --one.rest;
            } else if (one.target && one.sees && std::fabs(round(bearing(one.at, one.target.at) - one.yaw)) < kOnTarget) {
                state(one, kFires);
                play(one.slot, 6, 3, true);
            }
    }
}

// ---- Rangers -----------------------------------------------------------------------------------------------------

// A step on its feet. True once it is so near, or cannot go on.
bool Online::walk(One& one, const Vec& to, float most, float near) {
    const float way = bearing(one.at, to), far = flat(one.at, to);
    float fast = std::hypot(one.speed.x, one.speed.y);
    turn(one.yaw, one.turning, way, 0.006f, 0.12f);
    const bool ahead = far > near && std::fabs(round(way - one.yaw)) < kQuarter / 2;
    fast = ahead ? std::min(fast + kWalkFaster * (most > 0.1f ? 2.0f : 1.0f), most) : std::max(fast - 2 * kWalkFaster, 0.0f);
    const Vec from = one.at, step = along(one.yaw);
    float floor = 0;
    // Not over an edge.
    if (fast > 0 && !ground(one, one.at + step * 0.9f, kStep, 1.8f, floor)) {
        one.speed = {};
        return true;
    }
    one.speed = step * fast;
    one.at = one.at + one.speed;
    push_out(one, 1.0f, 0.6f);
    if (ground(one, one.at, kStep, 4.0f, floor)) one.floor = floor;
    one.at.z += std::clamp(one.floor - one.at.z, -0.3f, 0.2f);
    one.stuck = fast > 0.02f && flat(from, one.at) < fast * 0.3f ? one.stuck + 1 : 0;
    if (one.stuck > 30) {
        one.stuck = 0;
        one.speed = {};
        return true;
    }
    return far <= near;
}

void Online::ranger(One& one) {
    look(one, one.target ? kRangerKeeps : kRangerSees, 12);
    const Vec hero = place_of(one.hero);
    bool walks = false;
    if (one.leads && flat(hero, one.at) > (one.target ? 12.0f : one.rest ? 3.5f : 5.5f)) {
        one.rest = 1;       // on the way after him
        walks = !walk(one, beside(one, 0.5f), std::clamp(flat(hero, one.at) * 0.015f, kPatrol, kRuns), 0.8f);
        one.pause = 60;
    } else if (one.target) {
        const bool tied = !one.leads && flat(one.at, one.home) > kLeash && flat(one.target.at, one.home) > kLeash;
        if ((!one.sees || flat(one.at, one.target.at) > kFarShot) && !tied) {
            walks = !walk(one, one.target.at, kFights, kNearEnough);
        } else if (one.pause > 0) {
            // It stands and shoots, and after a while walks some steps to a side.
            if (--one.pause == 0)
                one.goal = one.at + along(bearing(one.at, one.target.at) + (random_() % 2 ? 1.0f : -1.0f) * random(0.9f, 1.9f)) * random(2.5f, 5.0f);
        } else if (walk(one, one.goal, kFights, 0.6f)) {
            one.pause = static_cast<int>(random(120, 300));
        } else {
            walks = true;
        }
    } else if (one.leads) {
        one.rest = 0;
    } else if (one.pause > 0) {
        if (--one.pause == 0) one.goal = one.home + along(random(-kPi, kPi)) * random(1.0f, 5.0f);
    } else if (walk(one, one.goal, kPatrol, 0.6f)) {
        one.pause = static_cast<int>(random(120, 400));
    } else {
        walks = true;
    }
    if (!walks) {
        one.speed = {};
        float floor = 0;
        if (one.age % 6 == 0 && ground(one, one.at, kStep, 4.0f, floor)) one.floor = floor;
        one.at.z += std::clamp(one.floor - one.at.z, -0.3f, 0.2f);
    }

    // The upper half looks where it shoots, whatever the legs do.
    const float to = one.target ? bearing(one.at, one.target.at) : one.yaw;
    turn(one.aim, one.aiming, to, kAimTurn, kAimMost);
    if (!walks && one.target && std::fabs(round(one.aim - one.yaw)) > 0.7f) turn(one.yaw, one.turning, one.aim, 0.004f, 0.06f);
    const bool fights = one.target && one.sees;
    if (walks) {
        play(one.slot, fights ? kWalkFireMoves : kWalkMoves, 8);
        pace(one.slot, std::clamp(std::hypot(one.speed.x, one.speed.y) / 0.045f, 0.5f, 2.6f));
    } else {
        play(one.slot, fights ? kFireMoves : kStandMoves, 8);
    }
    if (one.torso < 0) return;
    if (!fights) {
        play(one.torso, kStandMoves, 8);
        one.state = 0;
        return;
    }
    if (one.state != kFireMoves && one.state != kBetweenMoves) {
        state(one, kFireMoves);
        play(one.torso, kFireMoves, 6, true);
    }
    if (one.state == kFireMoves && !one.fired && key(one.torso) >= 1.1f && std::fabs(round(to - one.aim)) < kOnTarget) {
        one.fired = true;
        shoot(one, point(one.torso, 1), one.target.at + Vec{random(-0.4f, 0.4f), random(-0.4f, 0.4f), random(-0.3f, 0.3f)}, kRangerDamage,
              one.setup.look == kGreyTeam ? kGreyShot : one.setup.look == kRedTeam ? kRedShot : kBlueShot);
    }
    if ((one.ticks > 6 && played(one.torso)) || one.ticks > 75) {
        const int next = one.state == kFireMoves ? kBetweenMoves : kFireMoves;
        state(one, next);
        play(one.torso, next, 6, true);
    }
}

}  // namespace annihilation
