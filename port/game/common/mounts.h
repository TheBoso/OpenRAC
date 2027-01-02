// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The other games the running one has mounted (docs/port/DMOD.md): their classes by number, read from
// <data>/mounts/<game>, which extractor/mount.py makes from the player's own disc. A game that is not
// there, or whose mount does not fit, is only left out.

#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "openrac/mounts.h"

namespace openrac::mounts {

// A moby class of a mounted game.
struct Class {
    int oclass = 0;         // its number in its own game
    int number = 0;         // and the one it goes by here
    int level = 0;          // the level of its game that its model is in
    std::uint32_t at = 0;   // where its data is in classes.bin
    std::uint32_t size = 0;
    int joints = 0;
    int sequences = 0;
    std::string kind;  // "enemy", "crate"...; empty when nobody named it
    std::string name;
    std::optional<openrac_creature> creature;  // how it behaves, when it does
    std::optional<openrac_missile> missile;    // how it flies, when a creature fires it
};

// A level of a mounted game that the running one can be played on.
struct Map {
    int level = 0;   // its number in its own game
    int number = 0;  // and the one it goes by here (OPENRAC_MAP_NUMBERS)
    int host = 0;    // the running game's level it is loaded in
    std::string name;
    std::string scenery;    // the folder of its extracted level
    std::uint32_t at = 0;   // where its ground is in maps.bin
    std::array<std::uint32_t, 5> parts{};  // the sizes of its ground, its sky, its cuboids, its paths and its plan
    std::vector<std::uint8_t> settings;  // as openrac_mounted_map has them
    std::vector<std::uint8_t> lights;
    std::array<float, 4> start{};
    std::array<float, 3> plan{};
    int match_host = 0;  // what a match on it needs, as openrac_mounted_map has it
    int nodes = 0;
    std::vector<openrac_map_moby> mobys;
    std::vector<openrac_map_word> words;
    std::vector<openrac_siege_node> stations;  // of its siege
    std::vector<openrac_siege_unit> units;
};

// A mounted game.
struct Mount {
    std::string game;     // "rac3"
    std::string title;    // "Up Your Arsenal"
    std::string version;  // the disc's: "pal"
    int level = 0;        // what its classes have for a level (OPENRAC_MOUNT_LEVEL)
    std::filesystem::path folder;  // its own, with classes.bin
    std::filesystem::path levels;  // its game's extracted levels, with the models
    std::vector<Class> classes;    // by number
    std::vector<openrac_bolt> bolts;  // how what its creatures fire looks, as they name them
    std::vector<Map> maps;
    std::vector<std::int32_t> keeps;  // what stays of the running game's level on each of them
};

// Reads the mount in `folder`, whose game's levels are in `games_root` when it names no folder of its
// own for them. False when it does not fit: `error` then says why.
bool read(
    const std::filesystem::path& folder,
    const std::filesystem::path& games_root,
    Mount& out,
    std::string& error
);

// Mounts every game there is in <data>/mounts, in the games' order. `games_root` is the folder of the
// installed games, empty for none.
void mount_all(const std::filesystem::path& data, const std::filesystem::path& games_root);

// Returns the games mounted.
const std::vector<Mount>& all();

// Returns the mount whose classes have `level` for a level; null for none.
const Mount* of_level(int level);

// Returns the class of `mount` that goes by `number`; null for none.
const Class* find_class(const Mount& mount, int number);

// Returns the map that goes by `number`, of any game mounted; null for none.
const Map* find_map(int number);

}  // namespace openrac::mounts
