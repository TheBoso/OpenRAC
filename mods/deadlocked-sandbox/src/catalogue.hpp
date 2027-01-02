// Deadlocked's levels, and everybody and everything in them by name, kind and level. No game in here.
#pragma once

#include <filesystem>
#include <cstdint>
#include <string>
#include <vector>

namespace sandbox {

enum class Kind { Enemy, Ghost, Boss, Turret, Vehicle, Ally, Character, Animal, Crate, Pickup, Pad, Ship, Prop };

struct Class {
    int number = 0;
    Kind kind = Kind::Prop;
    const char* name = "";
    unsigned long long levels = 0;   // a bit for each that has it
    int mount = 0;                   // of a mounted game: its Mount's level
    bool lives = false;              // and whether it has a mind there
};

// Another of the player's games that Deadlocked has mounted (docs/port/DMOD.md), and who and what is in it. Theirs are
// among classes() then, with its level for the one they are from.
struct Mounted {
    int number = 0;                  // here
    int own = 0, own_level = 0;      // in its game, where its model is
    std::string kind, name;          // as the port calls them
    bool lives = false;
};
// A level of its that can be travelled to.
struct Map {
    int number = 0;                  // here, as a level's
    int own_level = 0;               // in its game, where its models are
    std::string name;
};
struct Mount {
    int level = 0;
    std::string title;
    std::filesystem::path folder;    // of its levels
    std::vector<Mounted> classes;
    std::vector<Map> maps;
};
// Once, before anything else is asked for.
void set_mounts(std::vector<Mount> mounts);
const std::vector<Mount>& mounts();
// Who `number` is in its own game; nullptr for one of Deadlocked's.
const Mounted* find_mounted(int number, const Mount*& game);
// The same for one of its maps by its number here.
const Map* find_map(int number, const Mount*& game);

// A level's number from here on is a mounted game's map.
inline constexpr int kFirstMounted = 1000;

// The first of the multiplayer's maps: whose program all of them run, and what only they have is taken from.
inline constexpr int kArenaMap = 41;

// A class that comes in two forms has a second number, so much higher (tools/names.txt).
inline constexpr int kOtherForm = 0x10000;
constexpr int moby_class(int number) { return number % kOtherForm; }
// Of an enemy that the game's encounters give abilities the second number is those, four bits each (a jetpack, a
// rifle, armour): what the port is asked for (OPENRAC_SPAWN_FROM_KIT). 0 for one that has none to be given.
std::uint32_t kit_of(int number);

const std::vector<Class>& classes();
const Class* find_class(int number);
std::string class_name(int number);      // "" for one that the mod does not know
const char* kind_name(Kind kind);
bool has_class(int number, int level);
// The ones it can be taken from, the story's first.
std::vector<int> levels_with(int number);

// The story's levels, the multiplayer's maps in the game's order, and the mounted games' maps; "" for none of them.
std::string level_name(int level);
// The same, and the title of a mounted game for its level.
std::string source_name(int level);
const std::vector<int>& story_levels();
const std::vector<int>& maps();
// Those that have a class of their own to take: the story's, and the first map.
const std::vector<int>& source_levels();

// Somebody with a mind of its own, who can be on a side: the Dropship too, which the port gives a pilot.
bool has_mind(const Class& known);
inline constexpr int kDropship = 8284;
// What the hero can drive, and how: nullptr for what he cannot.
const char* how_to_drive(int number);
// Whether a level has the code of its seat, camera and gauges: no other level's can stand in for it.
bool drives_on(int number, int level);

// The mods of the weapons. Of an alpha mod a weapon takes several, of an omega mod one.
struct WeaponMod {
    enum class Sort { Alpha, Omega };
    Sort sort;
    int number;
    const char* name;
    const char* note;
};
const std::vector<WeaponMod>& weapon_mods();

}  // namespace sandbox
