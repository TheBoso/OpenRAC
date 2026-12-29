#include "catalogue.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace annihilation {
namespace {

struct Moby {
    int oclass;
    std::uint64_t levels;
    char kind;
    const char* name;
};

const Moby kMobys[] = {
#include "mobys_data.inc"
};

// Creatures of the multiplayer's maps, which no level of the campaign has. In order.
constexpr std::uint64_t kHoven = 1ULL << kOnlineLevel;
constexpr Moby kOnline[] = {
    {kRollerBall, kHoven, 'E', "Roller Ball"},
    {kSquadDrone, kHoven, 'E', "Squad Battledrone"},
    {kTeamRanger, kHoven, 'E', "Ranger"},
    {kRollerBallSpawner, kHoven, 'E', "Roller Ball Spawner"},
    {kShockDroid, kHoven, 'E', "Shock Droid (Multiplayer)"},
    {kShockDroidSpawner, kHoven, 'E', "Shock Droid Spawner"},
};

struct Health {
    int oclass, level, health;
};

const Health kHealths[] = {
#include "health_data.inc"
    // Those that no level gives one, as they start with.
    {0x1663, 24, 1}, {0x18AD, 1, 4}, {0x1BC7, 23, 75}, {0x1BF5, 12, 30},
};

// What the kinds are called, in the order they are listed.
constexpr struct {
    char kind;
    const char* name;
} kKinds[] = {
    {'E', "Enemy"},   {'B', "Boss"},    {'C', "Character"}, {'V', "Vehicle"}, {'M', "Machine"}, {'W', "Gear"},
    {'I', "Pickup"},  {'P', "Shot"},    {'S', "Scenery"},   {'L', "Look"},    {'H', "Unseen"},
};

// The arena's pools: how many of each it keeps (its gameplay data's groups), 195E's three weapons
// sharing one pool of eight.
const Native kNative[] = {
    {0x19BE, 0, -1, 4}, {0x19BD, 1, -1, 10}, {0x1769, 2, -1, 9}, {0x195E, 3, -1, 8},
    {0x19D2, 6, -1, 20}, {0x1A18, -1, 0, 1}, {0x1A1C, -1, 1, 1},
};

const std::vector<Enemy> kEnemies = {
    {0x19BE, 7},
    {0x19BD, 7},
    {0x1769, 7},
    {0x195E, 7},
    {0x19D2, 7},
    {0x1A18, 7, true},
    {0x1A1C, 7, true},
    {0x16BD, 4},
    {0x16E4, 1},
    {0x16E5, 4},
    {0x1B39, 13},
    {0x18A2, 4},
    {0x18AD, 4},
    {0x1619, 10},
    {0x1625, 5},
    {0x162B, 5},
    {0x1699, 14},
    {0x16CA, 14},
    {0x1BDC, 5},
    {0x1C08, 5},
    {0x1B6C, 11},
    {0x1BF6, 11},
    {0x1C13, 19},
    {0x1AB8, 19},
    {0x16AD, 2},
    {0x16FA, 2},
    {0x1967, 8},
    {0x1968, 8},
    {0x1969, 8},
    {0x199F, 8},
    {0x19C6, 8},
    {0x1B5D, 28},
    {0x1DFF, 20},
    {0x1E02, 20},
    {0x1BC7, 23},
    {0x1663, 24},
    {0x1BF5, 12},
    {0x1C4B, 12},
    {0x197A, 3},
    {0x197B, 3},
    {0x197C, 3},
    {0x1A92, 4},
    {0x1B29, 4},
    {0x1A90, 4},
    {0x19B1, 1},
    {0x1A13, 5, true},
    {0x1A0A, 16, true},
    {0x1BC5, 21, true},
    {0x1AFD, 20, true},
};

const std::vector<Ally> kAllies = {
    {0x1A92, 4, true},
    {0x1B29, 4, true},
    // They stand by and are looked at.
    {0x1D75, 26, false},
    {0x0057, 19, false},
    {0x1BD3, 10, false},
    {0x1AA0, 23, false},
    {0x0964, 19, false},
    {0x16D9, 2, false},
    {0x1BBF, 23, false},
};

// The looks the game itself has for its enemies. A Tyhrranoid changes with the planet and the story, the
// arena's fighters with the challenge.
const std::vector<Look> kLooks = {
    {kTeamRanger, kBlueTeam, "Blue"}, {kTeamRanger, kRedTeam, "Red"}, {kTeamRanger, kGreyTeam, "Neutral"},
    {0x16BD, 0x16BD, "Organic"}, {0x16BD, 0x1ED8, "Tiger"}, {0x16BD, 0x1BA0, "Robot"},
    {0x16E5, 0x16E5, "Organic"}, {0x16E5, 0x1F04, "Tiger"}, {0x16E5, 0x1BA2, "Robot"}, {0x16E5, 0x1F05, "Dark robot"},
    {0x1B39, 0x1B39, "Organic"}, {0x1B39, 0x1BA3, "Robot"}, {0x1B39, 0x1F07, "Dark robot"},
    {0x18A2, 0x18A2, "Organic"}, {0x18A2, 0x1F02, "Green"}, {0x18A2, 0x1ED9, "Tiger"}, {0x18A2, 0x1F03, "Robot"},
    {0x18AD, 0x18AD, "Organic"}, {0x18AD, 0x1EDA, "Tiger"}, {0x18AD, 0x1F08, "Robot"},
    {0x19BE, 0x19BE, "Blue"}, {0x19BE, 0x1D89, "Dark"},
    {0x19BD, 0x19BD, "Red"}, {0x19BD, 0x1D8A, "Purple"},
    {0x1769, 0x1769, "Grey"}, {0x1769, 0x1D8B, "Black"},
    {0x195E, 0x195E, "Blue"}, {0x195E, 0x1D8C, "Green"},
    {0x19D2, 0x19D2, "Green"}, {0x19D2, 0x1D88, "Blue"},
};

// Those that must not come: their own level's story runs in them. Jungle Qwark opens with his scene,
// hands out an item and saves; Momma Tyhrranoid needs the mobys of her fight.
constexpr int kStory[] = {0x16CB, 0x19DF};

const std::vector<int> kLevels = {
    1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 16, 17, 18,
    19, 20, 21, 22, 23, 24, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36,
};

const char* const kLevelNames[] = {
    "", "Veldin", "Florana", "Starship Phoenix", "Marcadia", "Daxx", "Phoenix Assault",
    "Annihilation Nation", "Aquatos", "Tyhrranosis", "Zeldrin Starport", "Obani Moons", "Rilgar",
    "Holostar (Ratchet)", "Koros", "", "Kerwan", "Crash Site", "Aridia", "Thran Asteroid Belt",
    "Final Boss", "Obani Draco", "Mylon", "Holostar (Clank)", "Insomniac Museum", "", "Kerwan Rangers",
    "Aquatos Base", "Aquatos Sewers", "Tyhrranosis Rangers", "Vid-Comic (unused)",
    "Vid-Comic 1", "Vid-Comic 4", "Vid-Comic 2", "Vid-Comic 3", "Vid-Comic 5", "Vid-Comic 1 Special",
};

const std::vector<Weapon> kWeapons = {
    {-1, "Any"},
    {9, "Wrench"},
    {39, "Shock Blaster"},
    {47, "N60 Storm"},
    {55, "Infector"},
    {63, "Annihilator"},
    {71, "Spitting Hydra"},
    {79, "Disc Blade Gun"},
    {87, "Agents of Doom"},
    {95, "Rift Inducer"},
    {111, "Flux Rifle"},
    {119, "Nitro Launcher"},
    {127, "Plasma Whip"},
    {135, "Suck Cannon"},
    {143, "Qwack-O-Ray"},
    {151, "RY3NO"},
    {16, "Plasma Coil"},
    {17, "Lava Gun"},
    {19, "Bouncer"},
    {21, "Miniturret Glove"},
};

// What the game makes in two halves, each with its own class.
constexpr struct {
    int legs, upper;
} kHalves[] = {{0x1A92, 0x19C1}, {0x1AE6, 0x19C1}, {0x1B75, 0x1911}, {0x1625, 0x1610}, {0x1E02, 0x1610}, {0x1699, 0x169B}, {0x1DFF, 0x1E00}, {kTeamRanger, kTeamRangerTorso}};

std::size_t kind_of(char kind) {
    std::size_t at = 0;
    while (at + 1 < std::size(kKinds) && kKinds[at].kind != kind) ++at;
    return at;
}

const Moby* find_moby(int oclass) {
    const auto before = [](const Moby& moby, int wanted) { return moby.oclass < wanted; };
    const auto end = std::end(kMobys), at = std::lower_bound(std::begin(kMobys), end, oclass, before);
    if (at != end && at->oclass == oclass) return is_story(oclass) ? nullptr : at;
    const auto online = std::find_if(std::begin(kOnline), std::end(kOnline), [oclass](const Moby& moby) { return moby.oclass == oclass; });
    return online == std::end(kOnline) ? nullptr : online;
}

}  // namespace

bool is_story(int oclass) { return std::find(std::begin(kStory), std::end(kStory), oclass) != std::end(kStory); }

const std::vector<Enemy>& enemies() { return kEnemies; }

const Enemy* find_enemy(int oclass) {
    for (const Enemy& enemy : kEnemies)
        if (enemy.oclass == oclass) return &enemy;
    return nullptr;
}

const std::vector<Ally>& allies() { return kAllies; }

const Ally* find_ally(int oclass) {
    for (const Ally& ally : kAllies)
        if (ally.oclass == oclass) return &ally;
    return nullptr;
}

bool sides_with_nobody(int oclass) {
    const Enemy* enemy = find_enemy(oclass);
    const Moby* moby = find_moby(oclass);
    return (enemy && enemy->boss) || (moby && moby->kind == 'B');
}

bool fights_beside(int oclass) {
    if (const Ally* ally = find_ally(oclass)) return ally->fights;
    const Moby* moby = find_moby(oclass);
    return (find_enemy(oclass) || (moby && moby->kind == 'E')) && !sides_with_nobody(oclass);
}

bool can_fall(int oclass) { return fights_beside(oclass) && oclass != 0x1B29; }

int upper_of(int oclass) {
    for (const auto& each : kHalves)
        if (each.legs == oclass) return each.upper;
    return 0;
}

const Native* find_native(int oclass, int level) {
    if (level != kArenaLevel) return nullptr;
    for (const Native& native : kNative)
        if (native.oclass == oclass) return &native;
    return nullptr;
}

// The levels of the Vid-Comics.
constexpr int kComicFirst = 30, kComicLast = 36;
constexpr std::uint64_t kComics = ((1ULL << (kComicLast + 1)) - 1) & ~((1ULL << kComicFirst) - 1);
static bool only_comic(const Moby& moby) { return (moby.levels & ~kComics) == 0; }

std::vector<int> levels_with(int oclass) {
    std::vector<int> levels;
    if (const Moby* moby = find_moby(oclass))
        for (int level : kLevels)
            if ((moby->levels >> level & 1) && is_comic(level) == only_comic(*moby)) levels.push_back(level);
    if (is_online(oclass)) levels.push_back(kOnlineLevel);
    return levels;
}

bool is_online(int oclass) {
    return std::any_of(std::begin(kOnline), std::end(kOnline), [oclass](const Moby& moby) { return moby.oclass == oclass; });
}

const std::vector<int>& online_classes() {
    static const std::vector<int> all = [] {
        std::vector<int> list;
        for (const Moby& moby : kOnline) list.push_back(moby.oclass);
        return list;
    }();
    return all;
}

bool has_class(int oclass, int level) {
    const Moby* moby = find_moby(oclass);
    return moby && level > 0 && level < 64 && (moby->levels >> level & 1);
}

const std::vector<int>& classes() {
    static const std::vector<int> all = [] {
        std::vector<const Moby*> mobys;
        for (const Moby& moby : kMobys)
            if (moby.kind != 'L' && !is_story(moby.oclass) && !only_comic(moby)) mobys.push_back(&moby);
        std::sort(mobys.begin(), mobys.end(), [](const Moby* a, const Moby* b) {
            const std::size_t first = kind_of(a->kind), second = kind_of(b->kind);
            return first != second ? first < second : std::strcmp(a->name, b->name) < 0;
        });
        std::vector<int> sorted;
        for (const Moby* moby : mobys) sorted.push_back(moby->oclass);
        return sorted;
    }();
    return all;
}

std::string class_number(int oclass) {
    char text[16];
    std::snprintf(text, sizeof text, "%04X", static_cast<unsigned>(oclass) & 0xFFFFu);
    return text;
}

std::string class_name(int oclass) {
    const Moby* moby = find_moby(oclass);
    return moby ? moby->name : "Moby " + class_number(oclass);
}

const char* class_kind(int oclass) {
    const Moby* moby = find_moby(oclass);
    return moby ? kKinds[kind_of(moby->kind)].name : "";
}

const std::vector<std::string>& class_kinds() {
    static const std::vector<std::string> all = [] {
        std::vector<std::string> kinds;
        for (int oclass : classes())
            if (kinds.empty() || kinds.back() != class_kind(oclass)) kinds.emplace_back(class_kind(oclass));
        return kinds;
    }();
    return all;
}

std::vector<Look> looks_of(int oclass) {
    std::vector<Look> looks;
    for (const Look& look : kLooks)
        if (look.base == oclass) looks.push_back(look);
    return looks;
}

const Look* find_look(int oclass, int look) {
    for (const Look& each : kLooks)
        if (each.base == oclass && each.oclass == look) return &each;
    return nullptr;
}

int default_health(int oclass, int level, bool ally) {
    if (oclass == 0x1A92) return kRangerHealth;
    if (oclass == 0x1B29) return ally ? 0 : kNodeTurretHealth;
    if (const Ally* known = find_ally(oclass); ally && known && !known->fights) return 0;
    for (const Health& each : kHealths)
        if (each.oclass == oclass && each.level == level) return each.health;
    return 0;
}

int look_level(int look, int level) {
    if (has_class(look, level)) return level;
    const std::vector<int> levels = levels_with(look);
    return levels.empty() ? level : levels.front();
}

const std::vector<int>& campaign_levels() { return kLevels; }
bool is_comic(int level) { return level >= kComicFirst && level <= kComicLast; }

const std::vector<int>& source_levels() {
    static const std::vector<int> all = [] {
        std::vector<int> made;
        std::copy_if(kLevels.begin(), kLevels.end(), std::back_inserter(made), [](int level) { return !is_comic(level); });
        return made;
    }();
    return all;
}

const char* level_name(int level) {
    if (level == kOnlineLevel) return "Multiplayer";
    return level > 0 && level < static_cast<int>(std::size(kLevelNames)) ? kLevelNames[level] : "";
}

const std::vector<Weapon>& weapons() { return kWeapons; }

const char* weapon_name(int item) {
    for (const Weapon& weapon : kWeapons)
        if (weapon.item == item) return weapon.name;
    return "?";
}

}  // namespace annihilation
