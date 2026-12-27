// A custom challenge: what it is made of, its JSON file and the checks on it. No game in here, so it is
// tested on its own (tests/challenge_test.cpp).
#pragma once

#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace annihilation {

inline constexpr int kFormatVersion = 1;
inline constexpr const char* kFormatName = "openrac-annihilation-challenge";

inline constexpr int kRoundsMax = 100;      // as many as the game's own longest challenge
inline constexpr int kGroupsMax = 10;       // kinds of enemy in a round
inline constexpr int kCountMax = 40;        // of one kind in a round
inline constexpr int kAllyKindsMax = 4;     // on the hero's side in a round
inline constexpr int kAllyCountMax = 20;    // of one kind
inline constexpr int kAlliesAlive = 10;     // with those left of earlier rounds
inline constexpr int kAliveMax = 24;        // other levels' enemies in the arena at once
inline constexpr int kTimeMax = 540;        // seconds: the arena counts them in 60ths, in 16 bits
inline constexpr int kDelayMax = 60;        // seconds
inline constexpr float kDamageMax = 20.0f;
inline constexpr int kHealthMax = 30000;    // the game's own most powerful has 8500
inline constexpr int kNameMax = 32;
inline constexpr int kTextMax = 200;
// More than any challenge within the limits takes as text: anything longer is not one.
inline constexpr std::size_t kChallengeBytes = 512u << 10;

// The arena's obstacles: the flower in the middle, shut, open as a pedestal or raising the machine gun
// turret; and two rings of eight hazards, up or down.
inline constexpr int kCentreTurret = 2;
struct Obstacles {
    int centre = 0;      // 0 shut, 1 the pedestal, 2 the turret
    bool inner = false;  // the inner ring, spinning traps
    bool outer = false;  // the outer ring, shock traps
    bool operator==(const Obstacles& o) const {
        return centre == o.centre && inner == o.inner && outer == o.outer;
    }
};

// Some of one class, taken from a level.
struct Group {
    int oclass = 0x16BD;
    int level = 4;
    int count = 1;
    int delay = 0;          // seconds after the round starts
    float scale = 1.0f;     // times its own size
    int health = 0;         // 0: its own (catalogue.hpp, default_health)
    float damage = 1.0f;    // times what its attacks do
    int look = 0;           // the class whose look it has (catalogue.hpp, Look), 0 as the game has it
    bool required = true;   // the round waits for them to die
};

enum class Items { None, Crates, Special };  // as the game's own rounds: none, ammo and health, and a treat

struct Round {
    Obstacles obstacles;
    Items items = Items::None;
    std::vector<Group> groups;
    std::vector<Group> allies;  // who come in beside the hero, and stay until they fall
};

enum class ObstacleMode {
    Rounds,   // each round has its own
    Fixed,    // the first round's, all through
    Shuffle,  // new ones every round, at random
    Off,
};

enum class TurretMode {
    Rounds,  // in the rounds whose obstacles have it
    Always,
    Never,
};

// Who the player is. The bodies are Holostar Studios' own: Clank has his hands and four health, giant
// Clank his fists and missiles. Neither carries Ratchet's weapons nor takes the turret's seat.
// With none the player only watches: the round is its allies' to win or lose.
enum class Hero {
    Ratchet,
    Clank,
    GiantClank,
    None,
};

struct Rules {
    Hero hero = Hero::Ratchet;
    int time_limit = 0;             // seconds for the whole challenge, 0 none
    bool no_damage = false;         // one hit and it is over
    bool health_drain = false;
    bool weapon_roulette = false;
    int weapon = -1;                // the only weapon allowed, -1 any
    TurretMode turret = TurretMode::Rounds;  // the machine gun turret in the middle
    ObstacleMode obstacles = ObstacleMode::Rounds;
    int max_alive = 12;             // of other levels' enemies at once; the rest wait
};

struct Challenge {
    std::string name = "New challenge";
    std::string author;
    std::string description;
    Rules rules;
    std::vector<Round> rounds;
};

// What is wrong with a file, for the player: "rounds[2].enemies[0].class: ..."
class ChallengeError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// The challenge in a JSON text; throws ChallengeError. Everything is checked against the catalogue and
// the limits above, and members this version does not know are refused, so a typing mistake is heard.
Challenge parse_challenge(std::string_view text);
// The JSON text of a challenge, two spaces a level. parse_challenge reads it back the same.
std::string format_challenge(const Challenge& challenge);

// The rules that hold for the hero they name: those about weapons and the turret are Ratchet's, and those
// about health need a hero.
Rules rules_in_force(const Rules& rules);

// Why a challenge cannot be played as it is, or "" when it can.
std::string problem(const Challenge& challenge);

// How many the arena can field of `group`, one of the round's, beside the round's others: its own fighters
// come from pools, and it releases at most 20 on the ground in a round. kCountMax for any other class.
int native_room(const Round& round, const Group& group);

// The obstacles of round `index` as the rules have them; `random` gives a number below its argument.
Obstacles obstacles_for(const Challenge& challenge, int index, const std::function<int(int)>& random);

// "Tiger One-Eyed Tyhrranoid"
std::string group_name(const Group& group);

// How many enemies the round has.
int enemy_count(const Round& round);

Challenge new_challenge();
// The challenges the mod comes with.
const std::vector<Challenge>& examples();

}  // namespace annihilation
