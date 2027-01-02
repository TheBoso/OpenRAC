// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The mounts of other games (game/common/mounts.h; docs/port/DMOD.md): what is read of one, and what
// keeps one out.

#include "mounts.h"

#include <filesystem>
#include <fstream>
#include <string>

#include "check.h"

namespace fs = std::filesystem;
using namespace openrac;

namespace {

constexpr const char* kClasses = R"([
  {"class": 5821, "number": 5481, "level": 1, "at": 96, "size": 80, "kind": "enemy", "name": "Noid",
   "joints": 2, "sequences": 3, "mind": {"scale": [1.25, 1.5], "health": 30, "fidgets": [3, 4],
   "move": {"speed": 4, "circles": {"near": 5, "far": 12, "waits": [0, 20]}}, "dies": "explodes", "parts": [0, 3, 40], "flies": {"height": 2.5, "over": 0}, "attacks": [{"kind": "melee", "action": 5, "often": 4, "dash": {"speed": 9, "from": 1, "to": 4}, "leap_after": {"speed": -4, "aside": 2, "near": 1.5, "rise": 1, "from": 2, "highest": 12, "lands": 18}, "taunt": 6, "angle": 90, "damage": 5, "rest": [20, 30]},
   {"kind": "song", "action": 6}, {"kind": "shot", "above": {"plays": 4}}, {"kind": "shot", "before": 7, "step": {"speed": -5, "from": 3, "to": 12}, "action": 8, "follows": true, "held": true, "shots": [1, 5.5],
    "speed": 22, "strays": 2, "missile": 5228, "colour": [1, 0], "light": "4090ff"}], "palette": [1, 0], "holds": {"number": 5228, "joint": 1, "parts": [1], "plays": [2, -1]}}},
  {"class": 500, "number": 5228, "level": 2, "at": 0, "size": 96, "kind": "crate", "name": "Crate",
   "missile": {"size": 0.5, "blast": 4, "trail": "smoke", "homes": {"turn": 180, "dives": {"within": 5}}}}])";

// A folder of the test's own, gone at the end.
struct Folder {
    fs::path path = fs::temp_directory_path() / "openrac_mounts_test";

    Folder() { fs::remove_all(path); }

    ~Folder() {
        std::error_code none;
        fs::remove_all(path, none);
    }
};

// Writes a mount of `game` into <data>/mounts and makes the folder of its levels.
void write_mount(const fs::path& data, const std::string& game, const std::string& classes) {
    const fs::path folder = data / "mounts" / game;

    fs::create_directories(folder);
    fs::create_directories(data / "levels");
    std::ofstream(folder / "mount.json", std::ios::binary)
        << R"({"format": 1, "game": ")" << game << R"(", "version": "pal", "title": "Third", "levels": ")"
        << (data / "levels").generic_string() << R"(", "classes": )" << classes << "}";
    std::ofstream(folder / "classes.bin", std::ios::binary)
        << std::string(96, 'a') << std::string(80, 'b');
}

void test_a_mount() {
    const Folder folder;

    write_mount(folder.path, "rac3", kClasses);
    mounts::mount_all(folder.path, {});
    CHECK(mounts::all().size() == 1);
    const mounts::Mount* mount = mounts::of_level(203);

    CHECK(mount != nullptr);

    if (mount == nullptr) {
        return;
    }

    const mounts::Class* crate = mounts::find_class(*mount, 5228);
    const mounts::Class* noid = mounts::find_class(*mount, 5481);

    CHECK(mounts::find_class(*mount, 500) == nullptr);
    CHECK(crate != nullptr && crate->oclass == 500 && crate->level == 2 && !crate->creature);
    CHECK(crate != nullptr && crate->missile && crate->missile->blast == 4.0f);
    CHECK(crate != nullptr && crate->missile->turn > 3.14f && crate->missile->turn < 3.15f);
    CHECK(crate != nullptr && crate->missile->dive_within == 5.0f && crate->missile->rise_within == 0.0f);
    CHECK(crate != nullptr && crate->missile->trail == OPENRAC_TRAIL_SMOKE && crate->missile->gravity == 0.0f);
    CHECK(noid != nullptr && !noid->missile && noid->creature && noid->creature->attacks[2].missile == 5228);
    CHECK(noid != nullptr && noid->creature && noid->creature->health == 30.0f);
    CHECK(noid != nullptr && noid->creature->fidget_count == 2 && noid->creature->fidgets[1] == 4);
    // An attack of a kind this version does not know is left out.
    CHECK(noid != nullptr && noid->creature->attack_count == 3);
    // One of its upper half alone has no action, and one that is an action no such sequence.
    CHECK(noid != nullptr && noid->creature->attacks[1].above == 4);
    CHECK(noid != nullptr && noid->creature->attacks[1].above_then == -1);
    CHECK(noid != nullptr && noid->creature->attacks[0].above == -1);
    CHECK(noid != nullptr && noid->creature->circles_near == 5.0f && noid->creature->circles_far == 12.0f);
    CHECK(noid != nullptr && noid->creature->waits_most == 40);
    CHECK(noid != nullptr && noid->creature->dies == OPENRAC_DIES_EXPLODES);
    CHECK(noid != nullptr && noid->creature->attacks[0].rest_least == 40);
    CHECK(noid != nullptr && noid->creature->attacks[0].rest_most == 60);
    CHECK(noid != nullptr && noid->creature->attacks[0].taunt == 6);
    CHECK(noid != nullptr && noid->creature->roams == 2.0f);
    CHECK(noid != nullptr && noid->creature->parts == 9 && noid->creature->holds_parts == 2);
    CHECK(noid != nullptr && noid->creature->flies == 1 && noid->creature->hover == 2.5f);
    CHECK(noid != nullptr && noid->creature->follows_up == 1 && noid->creature->over == 0.0f);
    CHECK(noid != nullptr && noid->creature->attacks[0].dash == 9.0f);
    CHECK(noid != nullptr && noid->creature->attacks[2].dash == 0.0f);
    CHECK(noid != nullptr && noid->creature->attacks[0].leap_after.speed == -4.0f);
    CHECK(noid != nullptr && noid->creature->attacks[0].leap_after.aside == 2.0f);
    CHECK(noid != nullptr && noid->creature->attacks[0].leap_after.near == 1.5f);
    CHECK(noid != nullptr && noid->creature->attacks[0].leap_after.highest == 12.0f);
    CHECK(noid != nullptr && noid->creature->attacks[0].leap.lands == 0.0f);
    CHECK(noid != nullptr && noid->creature->attacks[2].step.speed == -5.0f);
    CHECK(noid != nullptr && noid->creature->attacks[2].follows == 1);
    CHECK(noid != nullptr && noid->creature->attacks[0].follows == 0);
    CHECK(noid != nullptr && noid->creature->attacks[2].step.to == 12.0f);
    CHECK(noid != nullptr && noid->creature->attacks[2].step_after.speed == 0.0f);
    CHECK(noid != nullptr && noid->creature->attacks[0].then == 0);
    CHECK(noid != nullptr && noid->creature->attacks[0].often == 4 && noid->creature->attacks[2].often == 1);
    CHECK(noid != nullptr && noid->creature->attacks[2].rest_most == 50);
    CHECK(noid != nullptr && noid->creature->holds == 5228 && noid->creature->holds_joint == 1);
    CHECK(noid != nullptr && noid->creature->upper == 1 && noid->creature->upper_plays[0] == 2);
    CHECK(noid != nullptr && noid->creature->upper_plays[1] == -1 && noid->creature->upper_plays[2] == -1);

    if (noid != nullptr) {
        const openrac_creature_attack& shot = noid->creature->attacks[2];

        CHECK(shot.kind == OPENRAC_ATTACK_SHOT && shot.before == 7 && shot.action == 8 && shot.held == 1);
        CHECK(shot.shot_count == 2 && shot.shots[1] == 5.5f && shot.speed == 22.0f);
        // One value is both sides'.
        CHECK(shot.light[0] == 0x84FF9040u && shot.light[1] == 0x84FF9040u);
        CHECK(noid->creature->palette[0] == 1 && noid->creature->palette[1] == 0);
        CHECK(shot.strays == 1.0f && shot.colour[0] == 1 && shot.colour[1] == 0);
    }

    openrac_mounted_class of{};

    CHECK(openrac_game_mounted_class(5481, 203, &of) == 1);
    CHECK(of.data_size == 80 && of.data[0] == 'b' && of.data[79] == 'b' && of.creature != nullptr);
    CHECK(openrac_game_mounted_class(5228, 203, &of) == 1);
    CHECK(of.data_size == 96 && of.data[0] == 'a' && of.creature == nullptr && of.missile != nullptr);
    CHECK(openrac_game_mounted_class(5228, 202, &of) == 0);
    CHECK(openrac_game_mounted_class(500, 203, &of) == 0);
}

void test_what_does_not_fit_is_left_out() {
    const Folder folder;

    // A class past the end of the data.
    write_mount(
        folder.path,
        "rac3",
        R"([{"class": 1, "number": 5000, "level": 1, "at": 96, "size": 96}])"
    );
    mounts::mount_all(folder.path, {});
    CHECK(mounts::all().empty());

    // Two classes of one number.
    write_mount(
        folder.path,
        "rac3",
        R"([{"class": 1, "number": 5000, "level": 1, "at": 0, "size": 80},
            {"class": 2, "number": 5000, "level": 1, "at": 0, "size": 80}])"
    );
    mounts::mount_all(folder.path, {});
    CHECK(mounts::all().empty());

    // One whose levels are gone, as when the other game was removed.
    write_mount(folder.path, "rac3", kClasses);
    fs::remove_all(folder.path / "levels");
    mounts::mount_all(folder.path, {});
    CHECK(mounts::all().empty());

    mounts::mount_all({}, {});
    CHECK(mounts::all().empty());
}

}  // namespace

int main() {
    test_a_mount();
    test_what_does_not_fit_is_left_out();
    return test::result();
}
