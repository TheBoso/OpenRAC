#include "bosses.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "catalogue.hpp"
#include "shared.hpp"

namespace annihilation {
namespace {

using openrac::gaddr;

constexpr int kGunship = 0x19B1, kDropship = 0x1A90, kDaxxShip = 0x1A13, kKlunk = 0x1A0A, kCourtney = 0x1BC5, kNefarious = 0x1AFD;

constexpr gaddr kState = 0x20, kOclass = 0xAA, kPosition = 0x10, kUpdateFrom = 0x30, kVars = 0x68, kMode = 0x34, kUpdate = 0x64, kHits = 0x98,
                kPrevious = 0x94, kSubstate = 0x95, kTimer = 0x96, kEntered = 0xBE;
constexpr std::uint16_t kHidden = 0x41;     // not drawn, not hit

// carrier_update's variables: the paths it slides along, whether it waits for a talk, and who flies it.
constexpr gaddr kShipPaths[] = {0x340, 0x344, 0x348}, kShipTrigger = 0x2F0, kShipTalk = 0x354, kShipPilot = 0x2E0, kShipCrew = 0x2E4;
constexpr float kShipOut = 14.0f, kShipUp = 4.5f, kShipBob = 0.4f, kShipRate = 0.0032f;
constexpr int kShipTurns = 9 * 60;          // before it may fly the other way

// The dropship is two mobys: a hull, and the pilot (rider_carrier_update) that flies it, aims its cannons
// and works its hatch. The pilot's variables: what brings it in at home, the paths it flies (four, with
// their crews and stops) and the fight it belongs to, none of which it has here.
constexpr gaddr kNoFight = 0x50, kNoPilotPaths[] = {0xC50, 0xC20, 0xC24, 0xC28, 0xC2C, 0xD28}, kStops = 0xC70, kStopsEnd = 0xCA0;
// The hull it flies, that hull's numbers and functions (rider_carrier_attach); where it is, which way it
// faces; and the middle of its cannons, from its own.
constexpr gaddr kHull = 0x64, kHullConfig = 0x68, kHullClass = 0xC48, kPilotAt = 0x80, kPilotYaw = 0x98, kCannons = 0xD90;
constexpr gaddr kVeldinConfig = 0x002BB070, kVeldinClass = 0x001DE970;
constexpr int kCannonJoints[] = {0, 2};
// Its target: who, whether it can fire at it and where; how far it looks, its shots in a burst, the ticks between two
// and how far they stray.
constexpr gaddr kAfter = 0x40, kHasTarget = 0x44, kTarget = 0x70, kSight = 0xC34, kBurst = 0xCE0, kRestLeast = 0xCE4, kRestMost = 0xCE8, kStray = 0xCF0;
constexpr float kSees = 50.0f;
constexpr int kBurstShots = 12, kRest[] = {90, 150};
// How long it waits where it is, which here is for good; and the hatch.
constexpr gaddr kStay = 0xCF4, kHatch = 0xC40;
constexpr int kForGood = 1000;              // if it is said again every tick
enum { kHatchShut = 0, kHatchOpens = 1, kHatchOpen = 2, kHatchShuts = 3 };
enum { kUnmanned = 1, kManned = 2, kHovers = 4 };       // states of the hull, and of the pilot
constexpr float kHullHealth = 100.0f;
constexpr float kComesFrom = 34.0f, kComesUp = 16.0f;   // out of the middle and over the floor, to begin with
constexpr float kUnloadOut = 9.0f, kUnloadUp = 3.6f, kFightOut = 13.0f, kFightUp = 4.6f;
constexpr float kHullSize = 0.5f;           // at home it is as big as a third of the arena
constexpr float kHangs = 9.0f;               // over the ground where it lets them down, away from the arena
constexpr float kCruises = 10.0f, kLandsFrom = 14.0f;    // higher than where it lets them down, until it is so near
constexpr float kLeavesOut = 80.0f, kLeavesUp = 34.0f;
constexpr int kLeavesTicks = 9 * 60;
constexpr float kApart = 8.0f, kGivesWay = 0.05f;   // two of them, and how fast one makes room for another
constexpr float kFastest = 0.30f, kGathers = 0.006f, kTurns = 0.03f;
constexpr float kFastestSent = 0.45f, kGathersSent = 0.012f, kSlows = 0.025f, kSlowsSent = 0.04f;  // of one that comes from further away

// orbit_boss_update's: three mobys of its fight, and the state after its last explosion, which marks the
// level as done and saves.
constexpr gaddr kDaxxMarks = 0x2A0;
constexpr int kDaxxOver = 21;
// And of the missiles it lobs (lobbed_shot_spawn): who fired it, and the four points of its curve that it
// was given. It aims at a tile of its own platform, and where there is none at that platform's height.
constexpr int kMissile = 0x169C;
constexpr gaddr kFiredBy = 0x00, kLands = 0x10, kLeaves = 0x20, kBend = 0x30;
constexpr gaddr kDaxxAim = 0x140;           // where it saw the hero last
constexpr float kOverFloor = 0.2f, kMissilesReach = 20.0f;

// kerwan_boss_update's: the train cars it stands on, of two trains, as moby numbers; and which car it is
// over, the hero is on and it flies to, {train, car} of sixteen bits.
constexpr gaddr kCars = 0x1F0, kCarNow = 0x210, kCarHero = 0x214, kCarNext = 0x218;
constexpr int kKlunkOver = 12;
constexpr float kCarsApart = 11.0f, kCarsIn = 0.7f;
constexpr gaddr kBeside = 0x250, kLandsAt = 0x260;  // how far beside a car it lands, and where that is
constexpr int kComesDown = 4, kOnItsWay = 5, kStuckTicks = 90;

// obani_boss_update's: her modes, which the talk of her fight sets at home. Two shots, a wave and a charge.
constexpr gaddr kFightCount = 0x001426E0 + 0xD5;    // story_flags: how many times she was fought
enum { kIdle = 1, kSaunter = 4, kStretch = 5, kFallen = 25 };
constexpr int kCourtneyMoves[] = {2, 3, 4, 5};

// final_boss_update's: the health at which his first part ends with a scene, whether the camera is his, and
// the place where his fight is over at once. The last must be one the hero is never in.
constexpr gaddr kPartOne = 0x620, kCameraTaken = 0x648, kWayOut = 0x654;
constexpr int kNoPlace = 512;
enum { kFirstMeeting = 4, kStalking = 7, kFights = 2, kFalling = 3, kOver = 6 };
constexpr int kStalkMoves = 9;

constexpr int kMarkClass = 0x0165;          // small, and in every level

}  // namespace

bool Bosses::is(int oclass) {
    return oclass == kGunship || oclass == kDropship || oclass == kDaxxShip || oclass == kKlunk || oclass == kCourtney || oclass == kNefarious;
}

// Courtney keeps within nine of the middle, and does not move when she begins outside.
float Bosses::ring(int oclass, float usual) { return oclass == kCourtney ? 6.0f : usual; }

bool Bosses::roams(int oclass) { return flies(oclass) || oclass == kKlunk; }

bool Bosses::flies(int oclass) { return oclass == kGunship || oclass == kDropship || oclass == kDaxxShip; }

float Bosses::size(int oclass) { return oclass == kDropship ? kHullSize : 1.0f; }

bool Bosses::lands_crew(int oclass) { return oclass == kDropship; }

float Bosses::hangs(float size) { return kHangs * size; }

void Bosses::comes_from(float angle, const float (&centre)[3], float (&place)[3]) {
    place[0] = centre[0] + std::cos(angle) * kComesFrom;
    place[1] = centre[1] + std::sin(angle) * kComesFrom;
    place[2] = centre[2] + kComesUp;
}

float Bosses::height(int oclass) { return oclass == kGunship ? kShipUp : 0.0f; }

gaddr Bosses::moby(int slot) const { return moby_in(mod_, slot); }

bool Bosses::gone(const Boss& boss) const {
    const gaddr at = moby(boss.slot);
    return mod_.memory().read<std::uint8_t>(at + kState) >= 0x80 || mod_.memory().read<std::uint16_t>(at + kOclass) != boss.oclass;
}

float Bosses::health(const Boss& boss) const {
    const auto& memory = mod_.memory();
    return memory.read<float>(memory.read<gaddr>(memory.read<gaddr>(moby(boss.slot) + kVars)));
}

// As the game's moby_set_state: a state it has not been in yet.
void Bosses::set_state(gaddr at, int state, int substate) const {
    const auto& memory = mod_.memory();
    memory.write<std::uint8_t>(at + kPrevious, memory.read<std::uint8_t>(at + kState));
    memory.write<std::uint8_t>(at + kState, static_cast<std::uint8_t>(state));
    memory.write<std::uint8_t>(at + kSubstate, static_cast<std::uint8_t>(substate));
    memory.write<std::int16_t>(at + kTimer, 0);
    memory.write<std::uint8_t>(at + kEntered, static_cast<std::uint8_t>(memory.read<std::uint8_t>(at + kEntered) & ~3u));
}

// A moby that is only a place: nobody sees it, hits it or runs it.
int Bosses::mark(const float (&at)[3], const float (&centre)[3], const float (&reach)[3]) {
    openrac_spawn_from from{};
    from.oclass = kMarkClass;
    from.level = kArenaLevel;
    std::copy(at, at + 3, from.position);
    std::copy(centre, centre + 3, from.centre);
    std::copy(reach, reach + 3, from.extent);
    const int slot = mod_.moby_spawn_from(from);
    if (slot < 0) return -1;
    const auto& memory = mod_.memory();
    const gaddr made = moby(slot);
    memory.write<gaddr>(made + kUpdate, 0);
    memory.write<gaddr>(made + kHits, 0);
    memory.write<std::uint8_t>(made + kState, 1);
    memory.write<std::uint16_t>(made + kMode, static_cast<std::uint16_t>(memory.read<std::uint16_t>(made + kMode) | kHidden));
    return slot;
}

void Bosses::drop_marks(const Boss& boss) const {
    for (int slot : boss.marks)
        if (mod_.memory().read<std::uint16_t>(moby(slot) + kOclass) == kMarkClass) mod_.moby_kill(slot);
    if (boss.pilot >= 0 && mod_.memory().read<std::uint16_t>(moby(boss.pilot) + kOclass) == kPilot) mod_.moby_kill(boss.pilot);
}

void Bosses::add(int slot, int oclass, bool ally, const float (&centre)[3], const float (&reach)[3], float roams) {
    if (!is(oclass)) return;
    const auto& memory = mod_.memory();
    const gaddr at = moby(slot), vars = memory.read<gaddr>(at + kVars);
    if (vars == 0) return;
    Boss boss{slot, oclass};
    std::copy(centre, centre + 3, boss.centre);
    boss.roams = roams;
    if (oclass == kDropship) {
        openrac_spawn_from from{};
        from.oclass = kPilot;
        from.level = kPilotLevel;
        from.flags = ally ? OPENRAC_SPAWN_FROM_FRIENDLY : no_hero_ ? OPENRAC_SPAWN_FROM_NO_HERO : 0u;
        for (gaddr i = 0; i < 3; ++i) boss.at[i] = from.position[i] = memory.read<float>(at + kPosition + i * 4);
        boss.yaw = from.yaw = std::atan2(centre[1] - boss.at[1], centre[0] - boss.at[0]);
        std::copy(centre, centre + 3, from.centre);
        std::copy(reach, reach + 3, from.extent);
        boss.pilot = mod_.moby_spawn_from(from);
        // The hull goes with its pilot, and an unmanned one goes at once.
        const gaddr flight = boss.pilot < 0 ? 0 : memory.read<gaddr>(moby(boss.pilot) + kVars);
        if (flight == 0) {
            mod_.warn("the dropship has no pilot");
        } else {
            // Both run however far from the hero they start.
            for (const gaddr each : {at, moby(boss.pilot)}) memory.write<std::uint8_t>(each + kUpdateFrom, 255);
            for (gaddr stop = kStops; stop < kStopsEnd; stop += 4) memory.write<std::int32_t>(flight + stop, -1);
            for (const gaddr none : kNoPilotPaths) memory.write<std::int32_t>(flight + none, -1);
            // Below 0 it measures no path as it is set up. With 0 it goes with its hull, and tells nobody.
            memory.write<std::int32_t>(flight + kNoFight, -1);
            memory.write<float>(flight + kSight, kSees);
            memory.write<std::int32_t>(flight + kBurst, kBurstShots);
            memory.write<std::int32_t>(flight + kRestLeast, kRest[0]);
            memory.write<std::int32_t>(flight + kRestMost, kRest[1]);
            memory.write<float>(flight + kStray, 1.0f);
        }
    } else if (oclass == kGunship) {
        for (const gaddr path : kShipPaths) memory.write<std::int32_t>(vars + path, -1);
        for (const gaddr none : {kShipTrigger, kShipTalk, kShipPilot, kShipCrew}) memory.write<std::int32_t>(vars + none, -1);
    } else if (oclass == kDaxxShip) {
        for (gaddr i = 0; i < 3; ++i) {
            boss.marks.push_back(mark(centre, centre, reach));
            memory.write<std::int32_t>(vars + kDaxxMarks + i * 4, boss.marks.back());
        }
    } else if (oclass == kKlunk) {
        // One train, across the arena.
        for (gaddr i = 0; i < 3; ++i) {
            const float place[3] = {centre[0], centre[1] + (static_cast<float>(i) - 1.0f) * std::min(kCarsApart, roams * kCarsIn), centre[2]};
            boss.marks.push_back(mark(place, centre, reach));
            for (const gaddr train : {kCars, kCars + 12}) memory.write<std::int32_t>(vars + train + i * 4, boss.marks.back());
        }
    } else if (oclass == kNefarious) {
        memory.write<std::int32_t>(vars + kCameraTaken, 1);
        memory.write<std::int32_t>(vars + kWayOut, kNoPlace);
    }
    all_.push_back(boss);
}

void Bosses::start(int slot) {
    for (Boss& boss : all_) {
        if (boss.slot != slot) continue;
        boss.started = true;
        if (boss.oclass != kCourtney) continue;
        const auto& memory = mod_.memory();
        if (story_ < 0) story_ = memory.read<std::uint8_t>(kFightCount);
        memory.write<std::uint8_t>(kFightCount, 0);
    }
}

// Whether its last hit was `ticks` ago.
bool Bosses::sees_end(Boss& boss, int ticks) {
    if (health(boss) > 0.0f) return false;
    return ++boss.dying >= ticks;
}

void Bosses::finish(const Boss& boss, bool blast) {
    using Explosion = int (*)(gaddr, int, int, int, int, int, int, int, float, float, float, float, int, int, int, int, int, int, int,
                              int, int, int, int, int, int, int, int, int, int, int);
    const auto& memory = mod_.memory();
    const auto explode = shared<Explosion>(mod_, Shared::Explosion);
    const gaddr place = mod_.guest_block("blast", 16);
    if (blast && explode && place) {
        for (gaddr i = 0; i < 3; ++i)
            memory.write<float>(place + i * 4, memory.read<float>(moby(boss.slot) + kPosition + i * 4) + (i == 2 ? 1.5f : 0.0f));
        memory.write<float>(place + 12, 1.0f);
        explode(place, 0, 25, 20, 40, 25, 35, 1, 2.0f, 0.0f, 0.0f, 2.0f, 0, 1, 1, 0, 0, 1, 0x1010000, 0, 0x388EF7, 0x63F7, 0x407FFF,
                0x20FF, 0x8FFF, 0x3064FF, 0x7F60A0FF, 0x280000FF, 0x3064FF, 0);
    }
    mod_.moby_kill(boss.slot);
}

// It has no path here: it goes round the arena, now one way and now the other, and its own update turns it
// to the hero, sweeps the gun and fires.
void Bosses::gunship(Boss& boss, const float (&centre)[3]) {
    const auto& memory = mod_.memory();
    const gaddr at = moby(boss.slot);
    if (health(boss) <= 0.0f) return;
    const float x = memory.read<float>(at + kPosition) - centre[0], y = memory.read<float>(at + kPosition + 4) - centre[1];
    if (boss.ticks == 1) boss.angle = kShipRate;
    if (boss.ticks % kShipTurns == 0 && random_() % 2) boss.last = -boss.last;
    // It slows down to turn back.
    boss.angle += (static_cast<float>(boss.last) * kShipRate - boss.angle) * 0.02f;
    const float bearing = std::atan2(y, x) + boss.angle, away = std::hypot(x, y);
    const float out = away + (kShipOut - away) * 0.02f;
    memory.write<float>(at + kPosition, centre[0] + std::cos(bearing) * out);
    memory.write<float>(at + kPosition + 4, centre[1] + std::sin(bearing) * out);
    memory.write<float>(at + kPosition + 8, centre[2] + kShipUp + std::sin(static_cast<float>(boss.ticks) * 0.03f) * kShipBob);
}

// What rider_carrier_attach does for the hull it finds in its group of the level: the pilot has none here.
void Bosses::take_off(Boss& boss, const float (&centre)[3]) {
    const auto& memory = mod_.memory();
    const gaddr hull = moby(boss.slot), pilot = moby(boss.pilot);
    const gaddr vars = memory.read<gaddr>(hull + kVars), flight = memory.read<gaddr>(pilot + kVars);
    const gaddr shape = memory.read<gaddr>(hull + 0x24), record = memory.read<gaddr>(vars);
    memory.write<gaddr>(flight + kHull, hull);
    // A level with dropships of its own runs its own code for this one, and has these two elsewhere.
    const bool native = has_class(kDropship, mod_.loaded_level());
    memory.write<gaddr>(flight + kHullConfig, native ? mod_.relocate_level(kPilotLevel, kVeldinConfig) : kVeldinConfig);
    memory.write<gaddr>(flight + kHullClass, native ? mod_.relocate_level(kPilotLevel, kVeldinClass) : kVeldinClass);
    memory.write<std::int32_t>(flight + kNoFight, 0);
    memory.write<std::uint16_t>(hull + kMode, static_cast<std::uint16_t>((memory.read<std::uint16_t>(hull + kMode) & 0xFF3C) |
                                                                          (memory.read<std::uint16_t>(shape + 0x44) & 0x1000)));
    memory.write<gaddr>(hull + kHits, memory.read<gaddr>(shape + 0x10));
    memory.write<std::uint8_t>(shape + 0x46, 5);
    memory.write<std::uint8_t>(hull + kUpdateFrom, 255);
    memory.write<std::uint8_t>(hull + 0x31, 1);
    memory.write<std::uint16_t>(hull + 0x32, memory.read<std::uint16_t>(pilot + 0x32));
    set_state(hull, kManned, 255);
    if (record) {
        memory.write<float>(record, kHullHealth);
        memory.write<std::int16_t>(record + 4, static_cast<std::int16_t>(kHullHealth));
        // The rest of its record: whole, not frozen, not burning, nobody's.
        constexpr struct {
            gaddr at;
            std::uint8_t is;
        } kWhole[] = {{0x3E, 1}, {0xE6, 1}, {0xE7, 1}, {0x39, 0}, {0x64, 0}, {0x3F, 0}, {0x8A, 0}, {0xA8, 0}, {0xA9, 0},
                      {0x80, 255}, {0xB8, 255}, {0x81, 255}, {0x38, 2}, {0x58, 30}, {0x5A, 120}};
        for (const auto& each : kWhole) memory.write<std::uint8_t>(vars + each.at, each.is);
        memory.write<float>(vars + 0x40, -0.1f);
    }
    // The middle of the cannons, turned back to where it faces along x.
    float middle[3] = {}, joint[3];
    for (const int each : kCannonJoints)
        if (mod_.moby_joint_position(boss.slot, each, joint))
            for (gaddr i = 0; i < 3; ++i) middle[i] += (joint[i] - memory.read<float>(hull + kPosition + i * 4)) / 2.0f;
    const float turn = memory.read<float>(hull + 0xF8), c = std::cos(turn), s = std::sin(turn);
    memory.write<float>(flight + kCannons, middle[0] * c + middle[1] * s);
    memory.write<float>(flight + kCannons + 4, middle[1] * c - middle[0] * s);
    memory.write<float>(flight + kCannons + 8, middle[2]);
    memory.write<std::int32_t>(flight + kStay, kForGood);
    set_state(pilot, kHovers, 1);
    boss.flight = Boss::Coming;
    choose_landing(boss, centre);
}

// It lets its crew down on its own side of the middle.
void Bosses::choose_landing(Boss& boss, const float (&centre)[3]) const {
    float bearing = std::atan2(boss.at[1] - centre[1], boss.at[0] - centre[0]);
    // And beside those that are at it already.
    const auto taken = [&](const Boss& other) {
        return &other != &boss && other.oclass == kDropship && (other.flight == Boss::Coming || other.flight == Boss::Unloading) &&
               std::hypot(other.to[0] - boss.to[0], other.to[1] - boss.to[1]) < kApart;
    };
    boss.to[2] = centre[2] + kUnloadUp;
    if (!boss.stops.empty()) {
        const Vec& stop = boss.stops[boss.stop].at;
        boss.to[0] = stop.x;
        boss.to[1] = stop.y;
        boss.to[2] = stop.z + hangs(boss.big * kHullSize);
        return;
    }
    for (int turn = 0; turn < 7; ++turn, bearing += 0.9f) {
        boss.to[0] = centre[0] + std::cos(bearing) * kUnloadOut;
        boss.to[1] = centre[1] + std::sin(bearing) * kUnloadOut;
        if (std::none_of(all_.begin(), all_.end(), taken)) return;
    }
}

// The pilot is told where to be, and does the rest: its own update carries the hull there, leans it, turns
// the cannons and fires. False once it is shot down, which the game shows by itself.
bool Bosses::dropship(Boss& boss, const float (&centre)[3]) {
    const auto& memory = mod_.memory();
    if (boss.pilot < 0) return false;
    const gaddr pilot = moby(boss.pilot), flight = memory.read<gaddr>(pilot + kVars);
    if (memory.read<std::uint8_t>(pilot + kState) >= 0x80 || memory.read<std::uint16_t>(pilot + kOclass) != kPilot || flight == 0) {
        boss.pilot = -1;
        return false;
    }
    if (boss.flight == Boss::Boarding) {
        // Both set themselves up in their first tick.
        if (memory.read<std::uint8_t>(moby(boss.slot) + kState) == kUnmanned && memory.read<std::uint8_t>(pilot + kState) == kUnmanned)
            take_off(boss, centre);
        return true;
    }
    memory.write<std::int32_t>(flight + kStay, kForGood);

    // Where to.
    float to[3] = {boss.to[0], boss.to[1], boss.to[2]};
    const float across = std::hypot(to[0] - boss.at[0], to[1] - boss.at[1]);
    if (boss.flight == Boss::Coming && !boss.stops.empty()) to[2] += kCruises * std::clamp((across - kLandsFrom) / kLandsFrom, 0.0f, 1.0f);
    if (boss.flight == Boss::Leaving && ++boss.wait > kLeavesTicks) return false;
    if (boss.flight == Boss::Fighting) {
        const float x = boss.at[0] - centre[0], y = boss.at[1] - centre[1];
        if (++boss.wait % kShipTurns == 0 && random_() % 2) boss.last = -boss.last;
        const float ahead = std::atan2(y, x) + static_cast<float>(boss.last) * 0.35f;
        to[0] = centre[0] + std::cos(ahead) * kFightOut;
        to[1] = centre[1] + std::sin(ahead) * kFightOut;
        to[2] = centre[2] + kFightUp * boss.big;
    }
    const float way[3] = {to[0] - boss.at[0], to[1] - boss.at[1], to[2] - boss.at[2]};
    const float far = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
    // It gathers speed, and loses it before it is there. In the fight it only drifts.
    const float most = boss.flight == Boss::Fighting ? kFightOut * kShipRate * 1.6f : std::min(boss.stops.empty() ? kFastest : kFastestSent, far * (boss.stops.empty() ? kSlows : kSlowsSent));
    boss.speed = std::min(boss.speed + (boss.stops.empty() ? kGathers : kGathersSent), most);
    if (far > 0.01f)
        for (int i = 0; i < 3; ++i) boss.at[i] += way[i] / far * std::min(boss.speed, far);
    for (const Boss& other : all_) {
        const float x = boss.at[0] - other.at[0], y = boss.at[1] - other.at[1], between = std::hypot(x, y);
        if (boss.flight != Boss::Fighting || &other == &boss || other.oclass != kDropship || between > kApart || between < 0.01f) continue;
        boss.at[0] += x / between * kGivesWay;
        boss.at[1] += y / between * kGivesWay;
    }
    if (boss.flight == Boss::Leaving && far < 2.0f) return false;
    if (boss.flight == Boss::Coming && far < 0.4f) {
        boss.flight = Boss::Unloading;
        memory.write<std::int32_t>(flight + kHatch, kHatchOpens);
    }

    // It faces who it fires at, turns to who it is after when it cannot fire, and to the middle when that
    // is nobody. One that has a way to go faces that, and where it lets them down it faces as it was told.
    float look[2] = {centre[0], centre[1]};
    const gaddr after = memory.read<gaddr>(flight + kAfter);
    if (boss.flight == Boss::Leaving || (boss.flight == Boss::Coming && !boss.stops.empty() && across > kLandsFrom)) {
        look[0] = to[0];
        look[1] = to[1];
    } else if (boss.flight != Boss::Fighting && !boss.stops.empty()) {
        look[0] = boss.at[0] + std::cos(boss.stops[boss.stop].yaw) * kLandsFrom;
        look[1] = boss.at[1] + std::sin(boss.stops[boss.stop].yaw) * kLandsFrom;
    } else if (memory.read<std::int16_t>(flight + kHasTarget) == 1) {
        for (gaddr i = 0; i < 2; ++i) look[i] = memory.read<float>(flight + kTarget + i * 4);
    } else if (after >= moby(0) && memory.read<std::uint8_t>(after + kState) < 0x80) {
        for (gaddr i = 0; i < 2; ++i) look[i] = memory.read<float>(after + kPosition + i * 4);
    }
    const float x = look[0] - boss.at[0], y = look[1] - boss.at[1];
    if (std::hypot(x, y) > 1.5f) {
        const float off = std::remainder(std::atan2(y, x) - boss.yaw, 6.2831853f);
        boss.yaw = std::remainder(boss.yaw + std::clamp(off * 0.05f, -kTurns, kTurns), 6.2831853f);
    }
    for (gaddr i = 0; i < 3; ++i) memory.write<float>(flight + kPilotAt + i * 4, boss.at[i]);
    memory.write<float>(flight + kPilotYaw, boss.yaw);
    return true;
}

bool Bosses::unloading(int slot) const {
    return std::any_of(all_.begin(), all_.end(), [&](const Boss& boss) {
        return boss.slot == slot && boss.flight == Boss::Unloading && boss.pilot >= 0 &&
               mod_.memory().read<std::int32_t>(mod_.memory().read<gaddr>(moby(boss.pilot) + kVars) + kHatch) == kHatchOpen;
    });
}

void Bosses::send(int slot, std::vector<Stop> stops, float size) {
    for (Boss& boss : all_) {
        if (boss.slot != slot) continue;
        boss.stops = std::move(stops);
        boss.big = size / kHullSize;
    }
}

void Bosses::unloaded(int slot, Next next) {
    for (Boss& boss : all_) {
        if (boss.slot != slot || boss.flight != Boss::Unloading) continue;
        boss.speed = 0;
        if (next == Next::Stop && boss.stop + 1 < boss.stops.size()) {
            ++boss.stop;
            boss.flight = Boss::Coming;
            choose_landing(boss, boss.centre);
        } else if (next == Next::Leave) {
            // On the way it faces, over whatever is there.
            boss.flight = Boss::Leaving;
            boss.wait = 0;
            boss.to[0] = boss.at[0] + std::cos(boss.yaw) * kLeavesOut;
            boss.to[1] = boss.at[1] + std::sin(boss.yaw) * kLeavesOut;
            boss.to[2] = boss.at[2] + kLeavesUp;
        } else {
            boss.flight = Boss::Fighting;
        }
        mod_.memory().write<std::int32_t>(mod_.memory().read<gaddr>(moby(boss.pilot) + kVars) + kHatch, kHatchShuts);
    }
}

void Bosses::unload_again(int slot) {
    for (Boss& boss : all_) {
        if (boss.slot != slot || boss.flight != Boss::Fighting) continue;
        boss.flight = Boss::Coming;
        boss.stop = 0;
        choose_landing(boss, boss.centre);
    }
}

// Its missiles come down on the arena's floor.
void Bosses::daxx_ship(const Boss& boss, const float (&centre)[3]) {
    const auto& memory = mod_.memory();
    // The array ends with one in state 255.
    for (gaddr at = moby_in(mod_, 0); memory.read<std::uint8_t>(at + kState) != 0xFF; at += kMobySize) {
        if (memory.read<std::uint16_t>(at + kOclass) != kMissile || memory.read<std::uint8_t>(at + kState) >= 0x80) continue;
        const gaddr vars = memory.read<gaddr>(at + kVars);
        const float floor = centre[2] + kOverFloor;
        if (vars == 0 || memory.read<gaddr>(vars + kFiredBy) != moby(boss.slot) || memory.read<float>(vars + kLands + 8) == floor) continue;
        memory.write<float>(vars + kLands + 8, floor);
        // It keeps to the platform it was made for, which is half as wide: the hero's place counts here.
        const gaddr aim = memory.read<gaddr>(moby(boss.slot) + kVars) + kDaxxAim;
        const float x = memory.read<float>(aim) - centre[0], y = memory.read<float>(aim + 4) - centre[1];
        const float in = std::min(1.0f, kMissilesReach / std::max(1.0f, std::hypot(x, y)));
        const float to[2] = {centre[0] + x * in, centre[1] + y * in};
        for (gaddr i = 0; i < 2; ++i) {
            const float moved = to[i] - memory.read<float>(vars + kLands + i * 4);
            memory.write<float>(vars + kLands + i * 4, to[i]);
            memory.write<float>(vars + kBend + i * 4, memory.read<float>(vars + kBend + i * 4) + moved);
        }
        // The curve steepens towards its end by as much as it falls.
        memory.write<float>(vars + kBend + 8, floor + floor - memory.read<float>(vars + kLeaves + 8));
    }
}

void Bosses::klunk(Boss& boss) {
    const auto& memory = mod_.memory();
    const gaddr at = moby(boss.slot), vars = memory.read<gaddr>(at + kVars);
    openrac_pose hero{};
    hero.size = sizeof hero;
    if (boss.marks.size() < 3 || !prey_(boss.slot, hero)) return;
    // The cars nearest to each: it knows them by what it and the hero stand on.
    const auto nearest = [&](float x, float y) {
        int best = 0;
        float least = 1.0e9f;
        for (int i = 0; i < 3; ++i) {
            const gaddr car = moby(boss.marks[static_cast<std::size_t>(i)]);
            const float away = std::hypot(memory.read<float>(car + kPosition) - x, memory.read<float>(car + kPosition + 4) - y);
            if (away < least) least = away, best = i;
        }
        return best;
    };
    const int now = nearest(memory.read<float>(at + kPosition), memory.read<float>(at + kPosition + 4));
    const auto put = [&](gaddr where, int car) {
        memory.write<std::int16_t>(vars + where, 0);
        memory.write<std::int16_t>(vars + where + 2, static_cast<std::int16_t>(car));
    };
    put(kCarNow, now);
    put(kCarHero, nearest(hero.position[0], hero.position[1]));
    if (memory.read<std::int16_t>(vars + kCarNext) < 0) put(kCarNext, now);
    const float most = boss.roams * kCarsIn, beside = memory.read<float>(vars + kBeside);
    if (std::fabs(beside) > most) memory.write<float>(vars + kBeside, std::copysign(most, beside));
    // Where a rock is in its way it lands before that.
    const float x = memory.read<float>(at + kPosition), y = memory.read<float>(at + kPosition + 4);
    const int state = memory.read<std::uint8_t>(at + kState);
    if ((state != kOnItsWay && state != kComesDown) || std::hypot(x - boss.was[0], y - boss.was[1]) > 0.5f) {
        boss.was[0] = x;
        boss.was[1] = y;
        boss.stuck = 0;
    } else if (++boss.stuck > kStuckTicks) {
        const gaddr car = moby(boss.marks[static_cast<std::size_t>(std::clamp<int>(memory.read<std::int16_t>(vars + kCarNext + 2), 0, 2))]);
        memory.write<float>(vars + kBeside, x - memory.read<float>(car + kPosition));
        memory.write<float>(vars + kBeside + 4, y - memory.read<float>(car + kPosition + 4));
        memory.write<float>(vars + kLandsAt, x);
        memory.write<float>(vars + kLandsAt + 4, y);
    }
}

// Her attacks one after another, with a rest between. False once she is done.
bool Bosses::courtney(Boss& boss) {
    const auto& memory = mod_.memory();
    const gaddr at = moby(boss.slot);
    if (story_ >= 0 && boss.ticks > 1) memory.write<std::uint8_t>(kFightCount, static_cast<std::uint8_t>(story_));
    const int state = memory.read<std::uint8_t>(at + kState), mode = memory.read<std::uint8_t>(at + kSubstate);
    if (state == kFallen || health(boss) <= 0.0f) return !sees_end(boss, 150);
    if (mode > 1 || (state != kIdle && state != kSaunter && state != kStretch)) return true;
    if (boss.wait-- > 0) return true;
    int move = boss.last;
    while (move == boss.last) move = kCourtneyMoves[random_() % 4];
    boss.last = move;
    boss.wait = 40 + static_cast<int>(random_() % 50);
    set_state(at, kIdle, move);
    return true;
}

// Who has not met him gets the scene of it at first, and his second part begins with another and a flight
// to another place: he fights his first here, faster as his health drops, to the end. False once he is done.
bool Bosses::nefarious(Boss& boss) {
    const auto& memory = mod_.memory();
    const gaddr at = moby(boss.slot), vars = memory.read<gaddr>(at + kVars);
    memory.write<std::int32_t>(vars + kPartOne, -1);
    const int state = memory.read<std::uint8_t>(at + kState), mode = memory.read<std::uint8_t>(at + kSubstate);
    // His own end is the game's.
    if (health(boss) <= 0.0f) return !(sees_end(boss, 90) || mode == kOver || mode == 5 || mode == 7);
    if (mode == 0 || mode == 5 || mode == 7 || (mode == 1 && state == 2) || state == kFirstMeeting) {
        if (const auto blend = shared<void (*)(gaddr, int, int, int)>(mod_, Shared::Blend)) blend(at, kStalkMoves, 0, 8);
        set_state(at, kStalking, kFights);
    }
    return true;
}

void Bosses::tick() {
    const auto& memory = mod_.memory();
    for (std::size_t i = 0; i < all_.size();) {
        Boss& boss = all_[i];
        bool lives = !gone(boss);
        if (lives && boss.started) {
            ++boss.ticks;
            const gaddr at = moby(boss.slot);
            const int state = memory.read<std::uint8_t>(at + kState);
            bool done = false, blast = true;
            // The first tick of its own sets it up.
            if (state == 0) {
            } else if (boss.oclass == kGunship) {
                gunship(boss, boss.centre);
            } else if (boss.oclass == kDropship) {
                done = !dropship(boss, boss.centre);
                blast = false;
            } else if (boss.oclass == kDaxxShip) {
                daxx_ship(boss, boss.centre);
                done = state >= kDaxxOver;
                blast = false;
            } else if (boss.oclass == kKlunk) {
                klunk(boss);
                done = state == kKlunkOver && sees_end(boss, 150);
            } else if (boss.oclass == kCourtney) {
                done = !courtney(boss);
            } else {
                done = !nefarious(boss);
            }
            if (done) {
                finish(boss, blast);
                lives = false;
            }
        }
        if (lives) {
            ++i;
            continue;
        }
        drop_marks(boss);
        all_.erase(all_.begin() + static_cast<std::ptrdiff_t>(i));
    }
    const bool her = std::any_of(all_.begin(), all_.end(), [](const Boss& boss) { return boss.oclass == kCourtney; });
    if (story_ >= 0 && !her) {
        memory.write<std::uint8_t>(kFightCount, static_cast<std::uint8_t>(story_));
        story_ = -1;
    }
}

void Bosses::remove() {
    for (const Boss& boss : all_) drop_marks(boss);
    if (story_ >= 0) mod_.memory().write<std::uint8_t>(kFightCount, static_cast<std::uint8_t>(story_));
    clear();
}

void Bosses::clear() {
    all_.clear();
    story_ = -1;
}

}  // namespace annihilation
