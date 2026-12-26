#include "bosses.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "catalogue.hpp"

namespace annihilation {
namespace {

using openrac::gaddr;

constexpr int kDropship = 0x19B1, kDaxxShip = 0x1A13, kKlunk = 0x1A0A, kCourtney = 0x1BC5, kNefarious = 0x1AFD;

constexpr gaddr kMobys = 0x001DF41C, kMobySize = 0x100;
constexpr gaddr kExplosion = 0x0032D2A8;    // explosion_spawn
constexpr gaddr kBlend = 0x00445280;        // moby_anim_blend(moby, sequence, keyframe, ticks)
constexpr gaddr kState = 0x20, kOclass = 0xAA, kPosition = 0x10, kVars = 0x68, kMode = 0x34, kUpdate = 0x64, kHits = 0x98,
                kPrevious = 0x94, kSubstate = 0x95, kTimer = 0x96, kEntered = 0xBE;
constexpr std::uint16_t kHidden = 0x41;     // not drawn, not hit

// carrier_update's variables: the paths it slides along, whether it waits for a talk, and who flies it.
constexpr gaddr kShipPaths[] = {0x340, 0x344, 0x348}, kShipTrigger = 0x2F0, kShipTalk = 0x354, kShipPilot = 0x2E0, kShipCrew = 0x2E4;
constexpr float kShipOut = 14.0f, kShipUp = 4.5f, kShipBob = 0.4f, kShipRate = 0.0032f;
constexpr int kShipTurns = 9 * 60;          // before it may fly the other way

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
constexpr float kCarsApart = 11.0f;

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
    return oclass == kDropship || oclass == kDaxxShip || oclass == kKlunk || oclass == kCourtney || oclass == kNefarious;
}

// Courtney keeps within nine of the middle, and does not move when she begins outside.
float Bosses::ring(int oclass, float usual) { return oclass == kCourtney ? 6.0f : usual; }

bool Bosses::flies(int oclass) { return oclass == kDropship || oclass == kDaxxShip; }

float Bosses::height(int oclass) { return oclass == kDropship ? kShipUp : 0.0f; }

gaddr Bosses::moby(int slot) const { return mod_.memory().read<gaddr>(kMobys) + static_cast<gaddr>(slot) * kMobySize; }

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
}

void Bosses::add(int slot, int oclass, const float (&centre)[3], const float (&reach)[3]) {
    if (!is(oclass)) return;
    const auto& memory = mod_.memory();
    const gaddr at = moby(slot), vars = memory.read<gaddr>(at + kVars);
    if (vars == 0) return;
    Boss boss{slot, oclass};
    if (oclass == kDropship) {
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
            const float place[3] = {centre[0], centre[1] + (static_cast<float>(i) - 1.0f) * kCarsApart, centre[2]};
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
    const auto explode = mod_.function_at<Explosion>(kExplosion);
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
void Bosses::dropship(Boss& boss, const float (&centre)[3]) {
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

// Its missiles come down on the arena's floor.
void Bosses::daxx_ship(const Boss& boss, const float (&centre)[3]) {
    const auto& memory = mod_.memory();
    // The array ends with one in state 255.
    for (gaddr at = memory.read<gaddr>(kMobys); memory.read<std::uint8_t>(at + kState) != 0xFF; at += kMobySize) {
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
    if (boss.marks.size() < 3 || !mod_.hero_pose(hero)) return;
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
        if (const auto blend = mod_.function_at<void (*)(gaddr, int, int, int)>(kBlend)) blend(at, kStalkMoves, 0, 8);
        set_state(at, kStalking, kFights);
    }
    return true;
}

void Bosses::tick(const float (&centre)[3]) {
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
            } else if (boss.oclass == kDropship) {
                dropship(boss, centre);
            } else if (boss.oclass == kDaxxShip) {
                daxx_ship(boss, centre);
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
