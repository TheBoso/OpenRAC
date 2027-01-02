// Where Deadlocked keeps what the mod looks at and calls: the names are the decomp's. Each program of the game has most
// of it at places of its own, so data is asked for through OpenRAC, as the functions are.
#pragma once

#include <openrac/mod.hpp>
#include <vector>

#include "geometry.hpp"

namespace sandbox::rac4 {

using openrac::gaddr;

// A moby's fields.
inline constexpr gaddr kBall = 0x00, kPosition = 0x10, kState = 0x20, kOpacity = 0x23, kClassData = 0x24, kWaitingHit = 0x2C, kInView = 0x31, kDrawFrom = 0x32,
                       kMode = 0x34, kBoundsSeq = 0x56, kScale = 0x70, kClassBall = 0x80, kHits = 0x98, kUpdate = 0xA8, kVars = 0xAC, kParent = 0xB8, kClass = 0xBC,
                       kRotation = 0xF0, kYaw = 0xF8;
inline constexpr float kBallUnit = 1024;                 // kBall is in parts of a unit
inline constexpr std::uint16_t kUnseen = 0x01, kHasRecords = 0x20;
inline constexpr std::uint8_t kDead = 0x80, kNoHit = 0xFF, kSolidOpacity = 0x80;
inline constexpr std::uint32_t kMobySize = 0x100;
// A class's: the shape it is hit by, and the ball round it. And its size.
inline constexpr gaddr kClassHits = 0x10, kClassRound = 0x30;
inline constexpr std::uint32_t kClassHeader = 0x100;

// The records a moby's variables begin with, and what of them is used: what is left of its health and all of it.
inline constexpr gaddr kDamageRecord = 0x0, kTargetRecord = 0xC;
inline constexpr gaddr kHealthLeft = 0x0, kHealthFull = 0x4, kTarget = 0x10;

// The moby table, the heroes and the level.
inline constexpr gaddr kMobys = 0x002213F4, kMobysEnd = 0x00221410;
inline constexpr gaddr kHeroes = 0x003367B8;             // player_heroes
inline constexpr int kHeroesMost = 10;
inline constexpr gaddr kIsMultiplayer = 0x0021EDD4;
inline constexpr gaddr kCurrentMission = 0x0021F198;     // current_mission
inline constexpr gaddr kDeathHeight = 0x0022135C;        // level_death_height
inline constexpr gaddr kHudPages = 0x002F32B8;           // ui_player_records: what of the HUD each player has starts his
inline constexpr int kHudNone = 0, kHudPlay = 1;
inline constexpr gaddr kLessonsDone = 0x0021DE1F;        // turret_lesson_done_players
inline constexpr gaddr kCameraBlend = 0x002211D0;        // the camera's weight of what it came from

// A hero's.
inline constexpr gaddr kHeroState = 0x25CC, kHeroLocal = 0x266D, kHeroInventory = 0x26E4, kHeroHealth = 0x2E20, kHeroMoby = 0x2EF0, kHeroVehicle = 0x2EF4,
                       kHeroMaxHealth = 0x2F24;
// What he has in each place of his (a weapon, his boots), its moby first.
inline constexpr gaddr kHeroWrench = 0x634, kHeroHeld = 0x22F0, kHeldSize = 0x50, kHeldPlaces = 6;
inline constexpr gaddr kVehicleMoby = 0x2B0, kVehicleDriver = 0x2B8;
// The list of them: the game has room for so many, those of the level among them.
inline constexpr gaddr kVehicles = 0x00345CC0, kVehicleCount = 0x00220DA0, kVehicleSize = 0x340;
inline constexpr int kVehiclesMost = 20;
// The rules of a match, 0 in the campaign; the first bytes are whether each vehicle is in it.
inline constexpr gaddr kMatchRules = 0x0021DFF0;
// The level's areas (level_areas): each record lists the volumes of one, how many at +0x12.
inline constexpr gaddr kAreas = 0x00221378, kAreaFirst = 0x20, kAreaSize = 0x30;
// A Hovership's own settings: how high and how low it goes, and the area whose volumes turn it back.
inline constexpr gaddr kShipCeiling = 0x180, kShipFloor = 0x184, kShipArea = 0x1D0;
inline constexpr int kShip = 8366;

// A hero's own functions: the one that gives them another state, hero_set_action(hero, state, plays its animation, force, ?).
inline constexpr gaddr kHeroMethods = 0x14, kSetAction = 0x3C;
inline constexpr int kStands = 0, kRidesBike = 0x31;

// What a line met: whose it is, what that is made of, where, and the way it faces.
inline constexpr gaddr kHitRecord = 0x00239740, kHitMoby = 0x18, kHitSurface = 0x1C, kHitPoint = 0x20, kHitNormal = 0x40;
inline constexpr int kSolid = 0x02, kLevelOnly = 0x01;   // coll_test_line's flags

// Functions.
inline constexpr gaddr kLineTest = 0x00441088;           // coll_test_line(from, to, flags, but this moby, ?)
inline constexpr gaddr kUpdateBounds = 0x004706F0;       // moby_update_bounds(moby)
inline constexpr gaddr kExitDriver = 0x0053D450;         // vehicle_exit_driver(vehicle, hero, ?, stays the one to come)
inline constexpr gaddr kExitPassenger = 0x0053CF60;      // vehicle_exit_passenger, of the same
inline constexpr gaddr kHeroTeleport = 0x0051FDC0;       // hero_teleport(hero, position, rotation, five flags)
inline constexpr gaddr kSoundPlay = 0x004E21D8;          // sound_play_by_index(sound, ?, ?)
inline constexpr gaddr kTextGet = 0x0045E038;            // text_get(number): the game's own words
inline constexpr gaddr kSetPlayerMode = 0x00497EB8;      // ui_player_set_mode(player, mode)

// The function of the executable at `address`, as Fn. A level's program may have another of its own at the same
// address, which Mod::function_at would answer: so by its name.
void* executable(const openrac::Mod& mod, gaddr address);
template <class Fn>
Fn game(const openrac::Mod& mod, gaddr address) { return reinterpret_cast<Fn>(executable(mod, address)); }

inline gaddr word(const openrac::Mod& mod, gaddr at) { return at ? mod.memory().read<gaddr>(at) : 0; }
inline gaddr moby_in(const openrac::Mod& mod, int slot) { return word(mod, mod.relocate(kMobys)) + static_cast<gaddr>(slot) * kMobySize; }

// How many there are, with those that are dead: 0 while no level has its own.
inline int mobys(const openrac::Mod& mod) {
    const gaddr first = word(mod, mod.relocate(kMobys)), end = word(mod, mod.relocate(kMobysEnd));
    return first && end > first && end - first < 0x200000 ? static_cast<int>((end - first) / kMobySize) : 0;
}

// The first hero, whom the pad and the camera are for.
inline gaddr hero(const openrac::Mod& mod) { return word(mod, mod.relocate(kHeroes)); }
inline std::vector<gaddr> heroes(const openrac::Mod& mod) {
    std::vector<gaddr> list;
    for (gaddr i = 0; i < static_cast<gaddr>(kHeroesMost); ++i)
        if (const gaddr each = word(mod, mod.relocate(kHeroes) + i * 4)) list.push_back(each);
    return list;
}

// One of the records its variables begin with: 0 for none.
inline gaddr record(const openrac::Mod& mod, gaddr moby, gaddr which) {
    const auto& memory = mod.memory();
    const gaddr vars = memory.read<gaddr>(moby + kVars);
    return vars && (memory.read<std::uint16_t>(moby + kMode) & kHasRecords) ? memory.read<gaddr>(vars + which) : 0;
}

inline Vec vec(const openrac::Mod& mod, gaddr at) { return {mod.memory().read<float>(at), mod.memory().read<float>(at + 4), mod.memory().read<float>(at + 8)}; }
inline void put_vec(const openrac::Mod& mod, gaddr at, const Vec& to) {
    mod.memory().write<float>(at, to.x);
    mod.memory().write<float>(at + 4, to.y);
    mod.memory().write<float>(at + 8, to.z);
}

inline void update_bounds(const openrac::Mod& mod, gaddr moby) {
    if (const auto update = game<void (*)(gaddr)>(mod, kUpdateBounds)) update(moby);
}

// What the last line met.
struct Met {
    Vec at, normal;
    gaddr moby = 0;       // 0 for the level itself
    int surface = 0;      // CollType: what it is made of
};
bool line_test(openrac::Mod& mod, const Vec& from, const Vec& to, int flags, Met& met);

}  // namespace sandbox::rac4
