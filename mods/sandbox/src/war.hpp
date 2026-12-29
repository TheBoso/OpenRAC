// Warfare: who takes part, how often each comes and for whom, how many there are at a time and how near the hero they
// come. The player's own is a file beside the scenes. No game in here (warfare.cpp has it).
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "toy.hpp"

namespace sandbox {

inline constexpr std::size_t kFightersMost = 40;
inline constexpr int kWeightMost = 100;
inline constexpr float kWarEveryLeast = 0.25f, kWarEveryMost = 30.0f, kWarNearLeast = 3.0f, kWarNearMost = 80.0f;

struct Fighter {
    Toy toy;
    Side side = Side::Enemy;
    int weight = 50;           // against the others': 0 is never

    bool operator==(const Fighter& o) const { return toy == o.toy && side == o.side && weight == o.weight; }
};

struct Warfare {
    bool on = false;
    std::vector<Fighter> who;
    int alive = 12;            // no more than so many at a time
    float every = 2;           // seconds from one to the next
    int at_once = 1;
    float least = 10, most = 25;   // units from the hero

    bool operator==(const Warfare& o) const { return on == o.on && who == o.who && alive == o.alive && every == o.every && at_once == o.at_once && least == o.least && most == o.most; }
    // One of them for a number from 0 to 1, by their weights. None when nobody may come.
    const Fighter* draw(float part) const;
    // How many of a hundred one of such a weight is.
    int share(int weight) const;
    std::vector<Fighter>::iterator find(const Toy& toy);
};

// Something to begin with: the Rangers against the Tyhrranoids.
Warfare usual_war();
// It is never on in a file: a game does not begin with a war.
std::string warfare_text(const Warfare& war);
// Throws std::runtime_error with what is wrong with it. Whom this version does not know is left out.
Warfare read_warfare(const std::string& text);

}  // namespace sandbox
