// The Rangers' missions of the game, read from the player's disc and made into courses on their own planet:
// who came when and where, what had to be done, and with whom. Each is a chain of rounds in its level's data,
// run by the same few classes on every planet (the decomp's challenge_terminal, challenge_round and
// enemy_spawner). No game in here.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "challenge.hpp"
#include "area.hpp"
#include "geometry.hpp"

namespace annihilation {

struct Mission {
    std::string name;     // as the game has it, "" for one that has none
    std::string about;    // what its briefing says
    Course course;        // from `arrival`
    int enemies = 0;      // that have to be defeated
    bool flown = false;   // the game gives the hero a ship for it
    bool landed = false;  // it starts before the ramp of the Rangers' ship
};

// Those of a level that somebody comes in, from its data (disc.hpp), in the order they are played.
std::vector<Mission> missions_in(const std::vector<std::uint8_t>& data, int planet, const Vec& arrival);

// Those of the player's disc, by planet, each read once.
class Missions {
public:
    explicit Missions(std::filesystem::path disc) : disc_(std::move(disc)) {}

    // The planets that have some.
    static const std::vector<int>& planets();
    // From where the hero comes in on it; what is to be reached stands on its ground.
    const std::vector<Mission>& of(int planet, Scenery& scenery);

private:
    std::filesystem::path disc_;
    std::map<int, std::vector<Mission>> read_;
};

// The start and the places to reach are on the nearest ground under them.
void set_down(Course& course, const Vec& arrival, const std::function<std::vector<float>(float, float)>& floors);

// The crates and the other things its planet has where it is played.
void furnish(Course& course, const std::vector<Resident>& residents);

// The challenge that a mission is.
Challenge challenge_of(const Mission& mission, int planet);

}  // namespace annihilation
