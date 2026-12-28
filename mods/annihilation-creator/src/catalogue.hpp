// What a challenge can send in: every moby class of the campaign with the levels that have it, the
// enemies among them by name, and the arena's own fighters, weapons and levels.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace annihilation {

inline constexpr int kArenaLevel = 7;

// How the arena itself fields one of its own fighters: a type of its wave record (0 to 6) or a boss,
// and the most it has room for at once.
struct Native {
    int oclass;
    int type;   // the wave record's count (2 + type), or -1
    int boss;   // 0 Scorpio, 1 the Twins, or -1
    int most;
};

struct Enemy {
    int oclass;
    int level;         // the level it is taken from by default
    bool boss = false;
};

// Someone on the hero's side.
struct Ally {
    int oclass;
    int level;
    bool fights;       // false: good company
};

// Another look of an enemy: a class of the game's made for it, which it wears.
struct Look {
    int base;          // the enemy's class
    int oclass;        // the look's; the enemy's own class for the look it has at first
    const char* name;  // "Tiger"
};

struct Weapon {
    int item;          // -1: any
    const char* name;
};

// The enemies known to fight in the arena, its own first.
const std::vector<Enemy>& enemies();
const Enemy* find_enemy(int oclass);

// Those who are on the hero's side at home. Enemies can be too.
const std::vector<Ally>& allies();
const Ally* find_ally(int oclass);
// Whether one of these fights the enemies on the hero's side: every enemy does but the bosses, whose fights
// are made for the hero alone.
bool fights_beside(int oclass);
// Whether one of these on the hero's side can be beaten: nobody goes for a node turret there.
bool can_fall(int oclass);
// Whether it can only be an enemy.
bool sides_with_nobody(int oclass);

// The class of the other half of one that the game makes in two, 0 for all others.
int upper_of(int oclass);

// The arena's own fighters, or nullptr for a class it does not field.
const Native* find_native(int oclass, int level);

// Whether the class runs its own level's story, and so cannot be brought in. The lists below leave it out.
bool is_story(int oclass);

// The levels (campaign numbers) that have a model for the class, in order; empty for a class that does
// not exist.
// Of the Vid-Comics only for one that no other level has.
std::vector<int> levels_with(int oclass);
bool has_class(int oclass, int level);
// The multiplayer's creatures (online.hpp), of the map that has them all: of no level of the campaign, and in none of the
// lists below.
inline constexpr int kOnlineLevel = 41;
inline constexpr int kRollerBall = 0x109A, kSquadDrone = 0x109D, kTeamRanger = 0x109F, kTeamRangerTorso = 0x109E, kRollerBallSpawner = 0x19F6,
                     kShockDroid = 0x1A1B, kShockDroidSpawner = 0x1A91;
// The Rangers' teams, each a look of theirs.
inline constexpr int kBlueTeam = 1, kRedTeam = 2, kGreyTeam = 3;
bool is_online(int oclass);
const std::vector<int>& online_classes();
// Every class but the looks of others, and those of the Vid-Comics alone, which need their own hero and camera: the
// enemies first, each kind by name.
const std::vector<int>& classes();

// The looks an enemy can be given, its first one first; empty for one that has only that.
std::vector<Look> looks_of(int oclass);
// The look of class `look` of an enemy, or nullptr.
const Look* find_look(int oclass, int look);
// The level a look is read from, for an enemy of `level`.
int look_level(int look, int level);

// The health the game gives one of `level`'s, 0 for a class that has none or, on the hero's side, does not
// lose any.
int default_health(int oclass, int level, bool ally = false);
// What the mod gives the hero's own side, whose health at home is made for its battles there.
inline constexpr int kRangerHealth = 40, kNodeTurretHealth = 60;

// A class's name (tools/names.txt), and what sort of thing it is: "Enemy", "Scenery" ...
std::string class_name(int oclass);
const char* class_kind(int oclass);
// The kinds `classes` has, in its order.
const std::vector<std::string>& class_kinds();
// "16BD"
std::string class_number(int oclass);

const std::vector<int>& campaign_levels();
bool is_comic(int level);
// Those that something can be taken from: all but the Vid-Comics.
const std::vector<int>& source_levels();
const char* level_name(int level);

const std::vector<Weapon>& weapons();
const char* weapon_name(int item);

}  // namespace annihilation
