#include "catalogue.hpp"

#include <algorithm>
#include <iterator>

namespace sandbox {
namespace {

constexpr Class kClasses[] = {
#include "classes.inc"
};

struct Level {
    int number;
    const char* name;
};
// As sdk/catalogue/rac4/levels.tsv has them; "(MP)" is what tells a map from the planet it is of.
constexpr Level kLevels[] = {
    {1, "DreadZone Station"},       {2, "Catacrom Graveyard"},      {4, "Sarathos Swamp"},          {5, "Dark Cathedral"},
    {6, "Temple of Shaar"},         {7, "Valix Lighthouse"},        {8, "Mining Facility"},         {10, "Torval Ruins"},
    {11, "Tempus Station"},         {13, "Maraxus Prison"},         {14, "Ghost Station"},          {15, "Control Level"},
    {41, "Battledome Tower"},       {42, "Catacrom Graveyard (MP)"}, {44, "Sarathos Swamp (MP)"},   {45, "Dark Cathedral (MP)"},
    {46, "Temple of Shaar (MP)"},   {47, "Valix Lighthouse (MP)"},  {48, "Mining Facility (MP)"},   {50, "Torval Ruins (MP)"},
    {51, "Tempus Station (MP)"},    {53, "Maraxus Prison (MP)"},    {54, "Ghost Station (MP)"},
};

struct Drive {
    int number;
    const char* how;
    std::uint64_t levels;     // the story levels whose own code drives it, by number
    bool maps = true;         // whether the multiplayer maps' code drives it
};
constexpr std::uint64_t on(std::initializer_list<int> levels) {
    std::uint64_t all = 0;
    for (const int level : levels) all |= std::uint64_t{1} << level;
    return all;
}
constexpr Drive kDrives[] = {
    {8292, "Triangle to enter and exit. R1: guns, L1: turret", on({4, 13})},
    {8276, "Triangle to enter and exit. R1: guns, L1 or Cross: jump, L2 and R2: strafe", on({2, 4, 10})},
    {8248, "Triangle to enter and exit. R1: guns, hold L1: mortars, Cross: jump, L2 and R2: sidestep", on({1, 2, 4, 5, 6, 8, 10, 11, 13, 14, 15})},
    {8366, "Triangle to enter and exit. R1: guns, hold L1: lock on, let go: missiles, R2 and L2: up and down", on({5, 7, 11, 14})},
    {9790, "Triangle to enter and exit. R1: guns", on({5, 7, 10, 13, 14, 15}), false},
    {4290, "Triangle to enter and exit. R1: guns", on({})},
};

constexpr WeaponMod kMods[] = {
    {WeaponMod::Sort::Alpha, 1, "Speed Mod", "Faster shots"},
    {WeaponMod::Sort::Alpha, 2, "Ammo Mod", "More ammo"},
    {WeaponMod::Sort::Alpha, 3, "Aiming Mod", "Better aim"},
    {WeaponMod::Sort::Alpha, 4, "Impact Mod", "More damage"},
    {WeaponMod::Sort::Alpha, 5, "Area Mod", "Larger blasts"},
    {WeaponMod::Sort::Alpha, 6, "XP Mod", "More experience"},
    {WeaponMod::Sort::Alpha, 7, "Jackpot Mod", "More bolts"},
    {WeaponMod::Sort::Alpha, 8, "Healing Mod", "Heals you when you hit"},
    {WeaponMod::Sort::Omega, 1, "Napalm Mod", "Leaves burning lava"},
    {WeaponMod::Sort::Omega, 2, "Time Bomb Mod", "Enemies explode later"},
    {WeaponMod::Sort::Omega, 3, "Freeze Mod", "Freezes enemies"},
    {WeaponMod::Sort::Omega, 4, "Mini-bomb Mod", "Shots split into bombs"},
    {WeaponMod::Sort::Omega, 5, "Morphing Mod", "Turns enemies into animals"},
    {WeaponMod::Sort::Omega, 6, "Brainwash Mod", "Makes enemies fight for you"},
    {WeaponMod::Sort::Omega, 7, "Acid Mod", "Acid that hurts over time"},
    {WeaponMod::Sort::Omega, 8, "Shock Mod", "Lightning that jumps to others"},
};

constexpr int kFirstMap = kArenaMap;

}  // namespace

const std::vector<Class>& classes() {
    static const std::vector<Class> all(std::begin(kClasses), std::end(kClasses));
    return all;
}

const Class* find_class(int number) {
    const auto at = std::find_if(std::begin(kClasses), std::end(kClasses), [number](const Class& each) { return each.number == number; });
    return at == std::end(kClasses) ? nullptr : at;
}

std::string class_name(int number) {
    const Class* const known = find_class(number);
    return known ? known->name : "";
}

std::uint32_t kit_of(int number) {
    constexpr int with[] = {8496, 9935, 9937, 9940, 9943, 9325, 8353, 8388, 9427};
    constexpr std::uint32_t none = 15;  // a level's usual one may have some
    if (std::find(std::begin(with), std::end(with), moby_class(number)) == std::end(with)) return 0;
    const std::uint32_t kit = static_cast<std::uint32_t>(number / kOtherForm);
    return (kit ? kit : none) * kOtherForm;
}

const char* kind_name(Kind kind) {
    constexpr const char* names[] = {"Enemy", "Ghost", "Boss", "Turret", "Vehicle", "Ally", "Character", "Animal", "Crate", "Pickup", "Pad", "Ship", "Prop"};
    return names[static_cast<std::size_t>(kind)];
}

bool has_class(int number, int level) {
    const Class* const known = find_class(number);
    return known && level > 0 && level < 64 && (known->levels >> level & 1u);
}

std::vector<int> levels_with(int number) {
    std::vector<int> list;
    for (const int level : source_levels())
        if (has_class(number, level)) list.push_back(level);
    return list;
}

std::string level_name(int level) {
    const auto at = std::find_if(std::begin(kLevels), std::end(kLevels), [level](const Level& each) { return each.number == level; });
    return at == std::end(kLevels) ? "" : at->name;
}

const std::vector<int>& story_levels() {
    static const std::vector<int> all = [] {
        std::vector<int> list;
        for (const Level& each : kLevels)
            if (each.number < kFirstMap) list.push_back(each.number);
        return list;
    }();
    return all;
}

const std::vector<int>& maps() {
    static const std::vector<int> all = [] {
        std::vector<int> list;
        for (const Level& each : kLevels)
            if (each.number >= kFirstMap) list.push_back(each.number);
        return list;
    }();
    return all;
}

const std::vector<int>& source_levels() {
    static const std::vector<int> all = [] {
        std::vector<int> list = story_levels();
        list.push_back(kArenaMap);
        return list;
    }();
    return all;
}

bool has_mind(const Class& known) {
    switch (known.kind) {
        case Kind::Enemy: case Kind::Ghost: case Kind::Boss: case Kind::Turret: case Kind::Ally: return true;
        case Kind::Ship: return known.number == kDropship;
        default: return false;
    }
}

const char* how_to_drive(int number) {
    const auto at = std::find_if(std::begin(kDrives), std::end(kDrives), [number](const Drive& each) { return each.number == number; });
    return at == std::end(kDrives) ? nullptr : at->how;
}

bool drives_on(int number, int level) {
    const auto at = std::find_if(std::begin(kDrives), std::end(kDrives), [number](const Drive& each) { return each.number == number; });
    return at != std::end(kDrives) && level > 0 && (level >= kFirstMap ? at->maps : (at->levels >> level & 1u) != 0);
}

const std::vector<WeaponMod>& weapon_mods() {
    static const std::vector<WeaponMod> all(std::begin(kMods), std::end(kMods));
    return all;
}

}  // namespace sandbox
