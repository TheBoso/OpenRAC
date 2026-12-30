// Roguelike Mode's rules: the curve everything gets harder on, what is found and what it does, who comes, the kits to
// begin with, the challenges that unlock more, and the player's record, which is a file. A run comes out of its seed:
// the same one has the same planets, loot and enemies. No game in here (roguerun.cpp plays it).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "toy.hpp"

namespace sandbox::rogue {

// ---- chance ------------------------------------------------------------------------------------------------

// Numbers from a seed, and a row of their own for each purpose: what is found does not hang on who was fought.
class Dice {
public:
    explicit Dice(std::uint64_t seed = 1, std::uint64_t row = 0) : at_(seed * 0x9E3779B97F4A7C15ull ^ (row + 1) * 0xD1B54A32D192ED03ull) { next(); }
    std::uint64_t next();
    float part();                          // from 0 to below 1
    int below(int count);
    float between(float least, float most) { return least + (most - least) * part(); }
    bool chance(float of) { return part() < of; }

private:
    std::uint64_t at_;
};
// "7KQ2-M9FX", to tell a friend, and back. None for a text that is no seed.
std::string seed_text(std::uint64_t seed);
std::optional<std::uint64_t> read_seed(const std::string& text);
inline constexpr std::uint64_t kSeeds = 1ull << 40;

// ---- how hard ----------------------------------------------------------------------------------------------

enum class Difficulty { Easy, Normal, Hard };
inline constexpr int kDifficulties = 3, kOverchargeMost = 8, kPlanetsToWin = 5;
const char* difficulty_name(Difficulty difficulty);
const char* overcharge_text(int level);    // from 1 on
// The bar at the edge: how bad it is by now, by name.
const char* threat_name(double coeff);
float threat_part(double coeff);           // how far it is to the next
std::uint32_t threat_colour(double coeff);

// ---- what is found -----------------------------------------------------------------------------------------

enum class Tier { Common, Uncommon, Legendary, Boss, Cursed };
inline constexpr int kTiers = 5;
const char* tier_name(Tier tier);
std::uint32_t tier_colour(Tier tier);

enum class Gear {
    Rounds, Scope, Siphon, Boots, Plating, Deflector, Booster, Medkit, Magnet, Recycler, PointBlank, Adrenaline, Spikes, Breach, Loader,
    Chain, Rocket, Blast, Swarm, AutoLoad, Frenzy, Harvest, Infusion, Shield, Tuner, Titan, Emergency, Salvage,
    Lucky, Backup, Ryno, Thermobaric, Infinity, Overdrive, Uplink, Orbital,
    Stinger, Heart, Eye, Amplifier,
    Glass, Greed, Beacon, Overclock,
    Count
};
inline constexpr int kGears = static_cast<int>(Gear::Count);
struct GearInfo {
    const char* id;
    const char* name;
    Tier tier;
    const char* icon;                      // a toy's code, for its picture
    const char* text;                      // what one of it does
    const char* more;                      // and each further one, "" where it adds the same again
};
const GearInfo& info(Gear gear);

// What the player does with a key, and then waits for.
enum class Gadget { None, Flask, Rangers, Dilator, AirStrike, ForceField, Fabricator, Count };
struct GadgetInfo {
    const char* id;
    const char* name;
    const char* icon;
    const char* text;
    float every;                           // seconds
};
const GadgetInfo& info(Gadget gadget);

// ---- the weapons -------------------------------------------------------------------------------------------

struct WeaponInfo {
    int item;
    const char* name;
    float damage;                          // of a hit at level 1, beside a small enemy's 6 health
    Tier tier;
    int levels = 1;                        // the game has of it: from there on only what it does grows
};
const std::vector<WeaponInfo>& weapons();
const WeaponInfo* find_weapon(int item);
inline constexpr int kWeaponLevels = 8;
inline constexpr int kWrench = 9;
inline constexpr float kWrenchDamage = 4.0f;
// Times what it does at level 1. The game's own steps are far apart from the fifth on.
float weapon_growth(int level);

// ---- who comes ---------------------------------------------------------------------------------------------

enum class Family { Tyhrranoids, Robots, Arena, Beasts, Mercenaries, Count };
const char* family_name(Family family);
enum class Rank { Small, Medium, Large, Boss };
struct Foe {
    int oclass, level;
    const char* name;
    Rank rank;
    Family family;
    float cost, health, damage;
    int from = 1;                          // the planet of a run it comes on first
    float scale = 1;
    int look = 0;
};
const std::vector<Foe>& foes();
const std::vector<Foe>& bosses();

enum class Elite { None, Blazing, Frozen, Charged, Vampiric, Omega };
struct EliteInfo {
    const char* name;
    std::uint32_t colour;                  // 0xRRGGBB
    float cost, health, damage;            // times
};
const EliteInfo& info(Elite elite);

// ---- the planets ------------------------------------------------------------------------------------------

struct Planet {
    int level;
    const char* name;
};
const std::vector<Planet>& planets();

enum class Twist { None, Horde, Elites, Bounty, Stronghold, Volatile, TwinBosses, Treasure, HighStakes, Count };
struct TwistInfo {
    const char* name;
    const char* text;
};
const TwistInfo& info(Twist twist);

// What stands about on a planet.
enum class Site { Chest, LargeChest, LegendaryChest, WeaponCrate, GadgetCrate, CursedChest, Ally, Chance, Blood, Combat, Mountain, Teleporter, Count };
struct SiteInfo {
    const char* name;
    const char* use;                       // "Open", with what it costs behind it
    const char* code;                      // the toy that stands there
    float price;                           // bolts at the very beginning, 0 for none
    float scale;
    std::uint32_t colour;
};
const SiteInfo& info(Site site);

// ---- the kits to begin with --------------------------------------------------------------------------------

enum class Kit { Cadet, Ranger, Sniper, Demolition, Brawler, Gambler, Commander, Count };
inline constexpr int kKits = static_cast<int>(Kit::Count);
struct KitInfo {
    const char* id;
    const char* name;
    const char* icon;
    const char* text;
};
const KitInfo& info(Kit kit);

// ---- challenges -------------------------------------------------------------------------------------------

struct Unlock {
    const char* id;
    const char* name;
    const char* text;                      // what is to be done
    Gear gear = Gear::Count;               // and what it gives: one of the three
    Gadget gadget = Gadget::None;
    Kit kit = Kit::Count;
};
const std::vector<Unlock>& unlocks();
std::string reward_name(const Unlock& unlock);

// ---- the player's record ---------------------------------------------------------------------------------

struct Setup {
    Difficulty difficulty = Difficulty::Normal;
    int overcharge = 0;
    Kit kit = Kit::Cadet;
    enum class Seed { Random, Daily, Fixed };
    Seed seeded = Seed::Random;
    std::uint64_t seed = 0;                // of a fixed one
};

struct Past {                              // a run that is over
    std::string when;
    Difficulty difficulty = Difficulty::Normal;
    int overcharge = 0;
    Kit kit = Kit::Cadet;
    std::uint64_t seed = 0;
    int planets = 0, kills = 0, items = 0;
    float seconds = 0;
    bool won = false;
    std::string ended;                     // by whom
};

struct Profile {
    int runs = 0, kills = 0, planets = 0;
    std::array<int, kDifficulties> wins{};
    int best_planets = 0;
    float best_seconds = 0;                // of the quickest win, 0 for none
    int overcharge = 0;                    // the highest that can be chosen
    std::set<std::string> done;            // challenges, by id
    std::set<std::string> found;           // gear and gadgets, by id
    std::vector<Past> last;                // newest first
    Setup setup;

    bool has(Kit kit) const;
    bool has(Gear gear) const;
    bool has(Gadget gadget) const;
};
std::string profile_text(const Profile& profile);
// Throws std::runtime_error with what is wrong with it.
Profile read_profile(const std::string& text);

// ---- a run -----------------------------------------------------------------------------------------------

struct Stats {
    float damage = 1, crit = 0.02f, crit_times = 2;
    float close = 0, breach = 0, titan = 0;    // more, near, above nine tenths of its health, against the big ones
    float speed = 1, armour = 1, block = 0;    // armour: times what a hit takes
    int health = 100;
    float regen = 0, leech = 0, heals = 1;     // a second, a hit, times
    float shield = 0;                          // health it holds
    float bolts = 1, weapon_xp = 1, spare = 0; // spare: the part of shots that take no ammo
    float cooldown = 1;                        // times a gadget's
};

// What a hit of the player's becomes.
struct Strike {
    float damage = 0;
    bool crit = false;
    float heal = 0;
    int chain = 0;                             // to so many more
    bool rocket = false, poison = false;
    float splash = 0;                          // its part, on those round it
};
struct Target {
    float health = 1, most = 1, away = 0;
    bool big = false;                          // a boss or an elite
};

class Run {
public:
    Run(const Setup& setup, std::uint64_t seed, const Profile& profile);

    // Of its beginning.
    Setup setup;
    std::uint64_t seed;

    // Where it is.
    int stage = 0;                             // planets so far, this one too
    int level = 0;                             // the planet
    std::vector<int> been;
    std::vector<Twist> twists;
    std::vector<Foe> deck;                     // who comes here
    double seconds = 0;
    double price_coeff = 1;                    // as it was when the planet began

    // The player.
    int hero_level = 1;
    double hero_xp = 0;
    std::array<int, kGears> gear{};
    Gadget gadget = Gadget::None;
    float gadget_wait = 0;
    int infused = 0;                           // health the kills have added
    float shield = 0;
    // The weapons he has, first the one he found first.
    struct Arm {
        int item = 0, level = 1;
        double xp = 0;
    };
    std::vector<Arm> arms;
    // How it went.
    int kills = 0, elites = 0, bosses = 0, chests = 0, chests_here = 0, crits = 0, chances = 0, bloods = 0, allies = 0;
    double dealt = 0, taken = 0, earned = 0;
    float best_hit = 0;
    bool only_wrench = true;                   // on this planet
    double stage_began = 0;
    bool won = false;

    // Another planet: one not seen yet, until all have been.
    void next_planet(const std::vector<int>& known);
    bool has(Twist twist) const;
    void tick(float seconds);

    double coeff() const;
    int enemy_level() const;
    // Of somebody of that kind, now.
    float health_of(const Foe& foe, Elite elite) const;
    float damage_of(const Foe& foe, Elite elite) const;
    int price(Site site) const;
    int count(Gear one) const { return gear[static_cast<std::size_t>(one)]; }
    int items() const;
    void add(Gear one, int more = 1);
    Stats stats() const;

    // More than once where the player is lucky.
    bool lucky(float chance, Dice& dice) const;
    Strike strike(float weapon, const Target& target, Dice& dice);
    // What a hit takes from the player, after the shield: 0 when it was blocked.
    float hurt(float amount, Dice& dice);

    struct Reward {
        int bolts = 0;
        int levels = 0;                        // the player went up by
    };
    Reward killed(const Foe& foe, Elite elite, Dice& dice);
    double xp_wanted() const;
    float base_damage() const;                 // of what the gear does by itself

    // The weapon of its kit, 0 for none; the gambler's is another on each planet.
    int first_weapon(Dice& dice) const;
    int arm_level(int item) const;             // 0 for one he has not
    void arm(int item, int level);
    // Somebody it hit is dead: how many levels it went up by.
    int train(int item, const Foe& foe, Elite elite);
    static double arm_wants(int level);        // of experience, to leave that level

    // The part of a second's credits the director gets, and how long a boss is beaten for.
    double credits(bool charging) const;
    int alive_most() const;
    float charge_seconds() const { return 60; }
    float charge_radius() const;

    // What there is on this planet, the free crate of the first too.
    std::vector<Site> sites() const;
    Dice dice(int purpose) const { return Dice(seed, static_cast<std::uint64_t>(stage) * 64 + static_cast<std::uint64_t>(purpose)); }

    // Buffs, by how long they are still on.
    float adrenaline = 0, frenzy = 0, infinity = 0;
    float since_hurt = 100;
    std::vector<float> recent;                 // how long ago the last kills were

private:
    std::set<std::string> locked_;             // as the run began
public:
    bool available(Gear one) const { return locked_.count(info(one).id) == 0; }
    bool available(Gadget one) const { return locked_.count(info(one).id) == 0; }
};

// One of a tier, or of what a chest holds.
Gear roll(Tier tier, const Run& run, Dice& dice);
Tier roll_tier(Site site, const Run& run, Dice& dice);
Gadget roll_gadget(const Run& run, Dice& dice);
// So many to choose from: weapons the player has not, or the next level of one.
struct Offer {
    int item = 0;
    int level = 1;                             // it will be at
    bool fresh = true;
};
std::vector<Offer> roll_weapons(const std::vector<std::pair<int, int>>& owned, int count, const Run& run, Dice& dice);

// Who comes next, bought with what the time brings.
class Director {
public:
    struct Send {
        Foe foe;
        Elite elite = Elite::None;
        int count = 1;
    };
    void begin(const Run& run);
    std::optional<Send> tick(const Run& run, float seconds, int alive, bool charging, Dice& dice);
    void give(double credits) { credits_ += credits; }
    double credits() const { return credits_; }

private:
    double credits_ = 0;
    float wait_ = 0;
};
std::vector<Foe> roll_deck(const Run& run, Dice& dice);
std::vector<Foe> roll_bosses(const Run& run, int count, Dice& dice);
Elite roll_elite(const Run& run, Dice& dice);

// Those done now that were not before: they are put in the profile.
struct Moment {
    bool cleared = false, boss_untouched = false, close_call = false;
    int allies = 0, weapons = 0;
    bool topped = false;                       // a weapon is at its last level
};
std::vector<const Unlock*> check(const Run& run, const Moment& moment, Profile& profile);
// It is over: into the record.
void finish(const Run& run, const std::string& when, const std::string& ended, Profile& profile);
std::string clock_text(double seconds);

}  // namespace sandbox::rogue
