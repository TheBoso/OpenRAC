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
   "move": {"speed": 4, "circles": {"near": 5, "far": 12, "waits": [0, 20]}}, "dies": "explodes", "parts": [0, 3, 40], "flies": {"height": 2.5, "over": 0}, "attacks": [{"kind": "melee", "action": 5, "start": 2, "ends": 9, "walks": true, "at_health": [0.66, 0.33], "often": 4, "dash": {"speed": 9, "from": 1, "to": 4}, "leap_after": {"speed": -4, "aside": 2, "near": 1.5, "rise": 1, "from": 2, "highest": 12, "lands": 18}, "taunt": 6, "angle": 90, "damage": 5, "rest": [20, 30], "zap": {"length": 2, "bolt": 1}},
   {"kind": "song", "action": 6}, {"kind": "shot", "above": {"plays": 4}, "health": [0.25, 0.5], "turn": 1, "sweeps": [40, -40]}, {"kind": "shot", "before": 7, "step": {"speed": -5, "from": 3, "to": 12}, "action": 8, "follows": true, "held": [true, 1], "shots": [1, 5.5],
    "speed": 22, "strays": 2, "bolt": 0, "missile": 5228, "colour": [1, 0], "light": "4090ff"}], "palette": [1, 0], "holds": {"number": 5228, "joint": 1, "parts": [1], "plays": [2, -1], "also": [{"number": 5228, "joint": 2, "above": true, "turned": "yz", "scale": 0.75, "spins": [180, 360], "at": [0, 0, 1.5], "sequence": 4, "trails": 2.5, "until": 0.5}]},
   "sheds": {"3": 0.5}, "notices": {"action": 4, "often": 0.25}, "jumps": 3,
   "tints": 2, "blades": [{"bolt": 1, "from": 2, "to": 3, "length": -2.5}]}},
  {"class": 500, "number": 5228, "level": 2, "at": 0, "size": 96, "kind": "crate", "name": "Crate",
   "missile": {"size": 0.5, "blast": 4, "trail": "smoke", "drops": {"from": 24}, "homes": {"turn": 180, "dives": {"within": 5}}}}])";

// What is drawn of what they fire.
constexpr const char* kBolts = R"([
  {"speeds": [{"until": 0.3, "head": 35, "tail": 0}, {"head": 105, "tail": 70}], "life": 0.76, "tail": "joint",
   "layers": [{"shape": "strip", "picture": 62, "colour": ["30101030", "1010ff60"], "width": [0.5, 0.25], "scroll": -5, "per": 0.6},
    {"shape": "strip", "picture": 63, "from": -4, "between": true, "colour": "606080ff", "colour_behind": "40608000", "blend": "full"},
    {"shape": "ball", "picture": 19, "colour": "80808080", "size": 0.8, "turns": "any"},
    {"shape": "ball", "picture": 49, "at": "tail", "size": 0.4, "turns": 180}],
   "leaves": [{"picture": [44, 0], "rate": 50, "colour": "1010ff60", "size": 1.25, "life": 0.06, "ray": 1.5, "ray_behind": 3, "gathers": [3, 5], "after": 0.5}],
   "impact": [{"picture": [97, 5], "count": [3, 5], "size": [0.6, 1], "size_end": 0.01, "on": "wall", "within": 90}],
   "flash": {"bolt": 1, "size": 0.65}, "dome": {"size": 0.875, "colour": "0000ff28"}},
  {"layers": []}])";

constexpr const char* kMaps = R"([
  {"level": 40, "name": "Isles", "host": 4, "settings": "0a0b", "lights": "ff", "start": [1, 2, 3, 0.5], "at": 4, "parts": [4, 2, 1, 1], "plan": [5, 6, 7],
   "match": {"host": 42, "nodes": 1, "mobys": [[8309, 1, 2, 3, 0, 0, 0.5, 1, 7, 10, 20, 30]], "words": [[0, 8, -1], [1, 0, 5], [0, 3, 5]]},
   "siege": {"nodes": [[1, 2, 3, 4, 2]], "units": [[1, 7255, 0, -1, 1, 2, 3, 0.5, 1, 150, 0, 0, 0, -1, -1],
                                                   [9, 4255, 3, 0, 4, 5, 6, 0, 1, 22.5, 3, 15, 0, 20, 0]]}},
  {"level": 7, "name": "Nowhere", "host": 5, "siege": {"nodes": [[1, 2, 3, 4, 2]], "units": [[1, 7255, 0, 1, 1, 2, 3, 0, 1, 1, 0, 0, 0, -1, -1]]}, "settings": "0", "lights": "xx", "start": [], "at": 0, "parts": [4]}])";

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
        << (data / "levels").generic_string() << R"(", "keeps": [7, 9], "maps": )" << kMaps << R"(, "bolts": )" << kBolts << R"(, "classes": )" << classes
        << "}";
    std::ofstream(folder / "classes.bin", std::ios::binary)
        << std::string(96, 'a') << std::string(80, 'b');
    std::ofstream(folder / "maps.bin", std::ios::binary) << std::string(4, 'c') << std::string(4, 'd') << "eefg";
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
    CHECK(crate != nullptr && crate->missile->drops_from == 24.0f && crate->missile->drops_after == 2.0f);
    CHECK(noid != nullptr && !noid->missile && noid->creature && noid->creature->attacks[2].missile == 5228);
    CHECK(noid != nullptr && noid->creature && noid->creature->health == 30.0f);
    CHECK(noid != nullptr && noid->creature->fidget_count == 2 && noid->creature->fidgets[1] == 4);
    // An attack of a kind this version does not know is left out.
    CHECK(noid != nullptr && noid->creature->attack_count == 3);
    // One of its upper half alone has no action, and one that is an action no such sequence.
    CHECK(noid != nullptr && noid->creature->attacks[1].above == 4);
    CHECK(noid != nullptr && noid->creature->attacks[1].above_then == -1);
    CHECK(noid != nullptr && noid->creature->attacks[1].health_least == 0.25f && noid->creature->attacks[1].health_most == 0.5f);
    CHECK(noid != nullptr && noid->creature->attacks[1].turn == 1 && noid->creature->attacks[1].mark_count == 0);
    CHECK(noid != nullptr && noid->creature->attacks[1].sweeps[0] > 0.69f && noid->creature->attacks[1].sweeps[1] < -0.69f);
    CHECK(noid != nullptr && noid->creature->attacks[0].mark_count == 2 && noid->creature->attacks[0].marks[1] == 0.33f);
    CHECK(noid != nullptr && noid->creature->attacks[0].turn == -1 && noid->creature->attacks[0].health_most == 1.0f);
    CHECK(noid != nullptr && noid->creature->attacks[0].above == -1);
    CHECK(noid != nullptr && noid->creature->circles_near == 5.0f && noid->creature->circles_far == 12.0f);
    CHECK(noid != nullptr && noid->creature->waits_most == 40);
    CHECK(noid != nullptr && noid->creature->dies == OPENRAC_DIES_EXPLODES);
    CHECK(noid != nullptr && noid->creature->attacks[0].rest_least == 40);
    CHECK(noid != nullptr && noid->creature->attacks[0].rest_most == 60);
    CHECK(noid != nullptr && noid->creature->attacks[0].taunt == 6);
    CHECK(noid != nullptr && noid->creature->roams == 2.0f);
    CHECK(noid != nullptr && noid->creature->parts == 9 && noid->creature->held[0].parts == 2);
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
    CHECK(noid != nullptr && noid->creature->held_count == 2
          && noid->creature->held[0].number == 5228 && noid->creature->held[0].joint == 1);
    CHECK(noid != nullptr && noid->creature->held[0].scale == 1.0f && noid->creature->held[1].scale == 0.75f);
    CHECK(noid != nullptr && noid->creature->held[1].spins[1] > 6.28f && noid->creature->held[1].spins[1] < 6.29f);
    CHECK(noid != nullptr && noid->creature->held[1].trails == 2.5f && noid->creature->held[1].until == 0.5f);
    CHECK(noid != nullptr && noid->creature->held[1].sequence == 4 && noid->creature->held[1].at[2] == 1.5f);
    CHECK(noid != nullptr && noid->creature->held[0].sequence == -1 && noid->creature->held[0].trails == 0.0f);
    CHECK(noid != nullptr && noid->creature->held[1].above == 1 && noid->creature->held[1].turned == 6);
    CHECK(noid != nullptr && noid->creature->held[0].above == 0 && noid->creature->attacks[0].ends == 9.0f);
    CHECK(noid != nullptr && noid->creature->sheds[3] == 0.5f && noid->creature->sheds[0] == 0.0f);
    CHECK(noid != nullptr && noid->creature->notices == 4 && noid->creature->notices_often == 0.25f);
    CHECK(noid != nullptr && noid->creature->jumps == 3 && noid->creature->attacks[0].start == 2.0f);
    CHECK(noid != nullptr && noid->creature->attacks[0].walks == 1 && noid->creature->attacks[2].walks == 0);
    CHECK(noid != nullptr && noid->creature->upper == 1 && noid->creature->upper_plays[0] == 2);
    CHECK(noid != nullptr && noid->creature->upper_plays[1] == -1 && noid->creature->upper_plays[2] == -1);

    if (noid != nullptr) {
        const openrac_creature_attack& shot = noid->creature->attacks[2];

        CHECK(shot.kind == OPENRAC_ATTACK_SHOT && shot.before == 7 && shot.action == 8);
        CHECK(shot.held[0] == 1 && shot.held[1] == 2 && noid->creature->attacks[0].held[0] == 0);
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

void test_maps() {
    const Folder folder;
    openrac_mounted_map map{};

    write_mount(folder.path, "rac3", kClasses);
    mounts::mount_all(folder.path, {});
    CHECK(mounts::find_map(20340) != nullptr && mounts::find_map(20341) == nullptr);
    CHECK(mounts::find_map(40) == nullptr);
    CHECK(openrac_game_mounted_map(20340, &map) == 1 && map.number == 20340 && map.host == 4);
    CHECK(std::string(map.name) == "Isles" && std::string(map.scenery).ends_with("level_40"));
    CHECK(map.ground_size == 4 && map.ground[0] == 'd' && map.ground[3] == 'd');
    CHECK(map.sky_size == 2 && map.sky[1] == 'e');
    CHECK(map.cuboids_size == 1 && map.cuboids[0] == 'f' && map.paths_size == 1 && map.paths[0] == 'g');
    CHECK(map.plan == nullptr && map.plan_square[2] == 7.0f);
    CHECK(map.match_host == 42 && map.nodes == 1 && map.moby_count == 1 && map.mobys[0].oclass == 8309);
    CHECK(map.mobys[0].position[2] == 3.0f && map.mobys[0].rotation[2] == 0.5f && map.mobys[0].colour[2] == 30);
    // A word of no moby and one that is no whole word's are left out.
    CHECK(openrac_game_match_map(0) == 20340 && openrac_game_match_map(1) == 0);
    CHECK(map.word_count == 1 && map.words[0].offset == 8 && map.words[0].value == -1);
    CHECK(map.settings_size == 2 && map.settings[1] == 0x0B && map.lights_size == 1);
    CHECK(map.start[2] == 3.0f && map.start[3] == 0.5f);
    CHECK(map.keep_count == 2 && map.keeps[1] == 9);
    // One after the other, and what is no byte is none.
    CHECK(openrac_game_mounted_map(20307, &map) == 1 && map.ground_size == 4 && map.ground[0] == 'c' && map.sky_size == 0 && map.match_host == 0);
    CHECK(map.settings_size == 0 && map.lights_size == 0 && map.start[0] == 0.0f);
    CHECK(openrac_game_mounted_map(20308, &map) == 0);
}

void test_a_siege() {
    const Folder folder;

    write_mount(folder.path, "rac3", kClasses);
    mounts::mount_all(folder.path, {});

    const openrac_siege* siege = openrac_game_mounted_siege(20340);

    CHECK(siege != nullptr && siege->node_count == 1 && siege->unit_count == 2);
    CHECK(siege->nodes[0].position[2] == 3.0f && siege->nodes[0].turns == 4.0f && siege->nodes[0].guards == 2);
    CHECK(siege->units[0].kind == OPENRAC_SIEGE_CORE && siege->units[0].health == 150.0f && siege->units[0].node == -1);
    CHECK(siege->units[1].team == OPENRAC_SIEGE_WAITS && siege->units[1].damage == 3.0f && siege->units[1].range == 15.0f);
    CHECK(siege->units[1].path == 20 && siege->units[1].other == 0);
    // One of a node that is not there spoils it, and a map that is not there has none.
    CHECK(openrac_game_mounted_siege(20307) == nullptr && openrac_game_mounted_siege(20341) == nullptr);
}

void test_bolts() {
    const Folder folder;

    write_mount(folder.path, "rac3", kClasses);
    mounts::mount_all(folder.path, {});
    const openrac_bolt* bolt = openrac_game_bolt(203, 0);
    const openrac_bolt* spark = openrac_game_bolt(203, 1);

    CHECK(openrac_game_bolt(203, 2) == nullptr && openrac_game_bolt(203, -1) == nullptr);
    CHECK(openrac_game_bolt(202, 0) == nullptr);
    CHECK(bolt != nullptr && spark != nullptr);

    if (bolt == nullptr || spark == nullptr) {
        return;
    }

    CHECK(bolt->speed_count == 2 && bolt->speeds[1].until == 0.0f && bolt->speeds[1].tail == 70.0f);
    CHECK(bolt->at_joint == 1 && bolt->life == 0.76f && bolt->layer_count == 4);
    // A strip goes from its tail when it does not say from where, and a ball is at its head.
    CHECK(bolt->layers[0].whole == 1 && bolt->layers[1].whole == 0 && bolt->layers[1].from == -4.0f);
    CHECK(bolt->layers[2].whole == 0 && bolt->layers[3].whole == 1);
    CHECK(bolt->layers[0].width[0] == 0.5f && bolt->layers[0].width[1] == 0.25f);
    // The colours in the game's order, each side's own or the one of both.
    CHECK(bolt->layers[0].colour[OPENRAC_SIDE_FOE][0] == 0x30101030u);
    CHECK(bolt->layers[0].colour[OPENRAC_SIDE_FRIEND][1] == 0x60FF1010u);
    CHECK(bolt->layers[1].colour[OPENRAC_SIDE_FRIEND][0] == 0xFF806060u);
    CHECK(bolt->layers[1].colour[OPENRAC_SIDE_FOE][1] == 0x00806040u);
    CHECK(bolt->layers[1].blend == OPENRAC_MIX_FULL && bolt->layers[0].blend == OPENRAC_MIX_ADD);
    CHECK(bolt->layers[2].turns_any == 1 && bolt->layers[2].width[1] == 0.8f);
    CHECK(bolt->layers[3].turns_any == 0 && bolt->layers[3].turns > 3.14f);
    // A particle fades away unless it says what it ends in.
    CHECK(bolt->leaves.count == 1 && bolt->leaves.puffs[0].colour[0][1] == 0x00FF1010u);
    CHECK(bolt->layers[0].per == 0.6f && bolt->layers[1].per == 0.0f && bolt->layers[1].between == 1);
    CHECK(bolt->leaves.puffs[0].ray == 1.5f && bolt->leaves.puffs[0].ray_behind == 3.0f);
    CHECK(bolt->leaves.puffs[0].gathers[1] == 5.0f && bolt->leaves.puffs[0].after[0] == 0.5f);
    CHECK(bolt->impact.puffs[0].ray == 0.0f && bolt->impact.puffs[0].bursts[1] == 0.0f);
    CHECK(bolt->leaves.puffs[0].list == 0x2C && bolt->leaves.puffs[0].size_end[0] == 1.25f);
    CHECK(bolt->impact.puffs[0].count[0] == 3 && bolt->impact.puffs[0].count[1] == 5);
    CHECK(bolt->impact.puffs[0].on == OPENRAC_PUFF_ON_WALL && bolt->impact.puffs[0].size_end[1] == 0.01f);
    CHECK(bolt->flash == 1 && bolt->flash_size == 0.65f && bolt->dome_colour[1] == 0x28FF0000u);
    CHECK(spark->flash == -1 && spark->dome == 0.0f && spark->layer_count == 0);

    openrac_mounted_class of{};

    CHECK(openrac_game_mounted_class(5481, 203, &of) == 1);
    CHECK(of.creature->attacks[0].bolt == 1 && of.creature->attacks[1].bolt == -1);
    CHECK(of.creature->attacks[2].bolt == 0);
    CHECK(of.creature->blade_count == 1 && of.creature->blades[0].to == 3 && of.creature->blades[0].length == -2.5f);
    CHECK(of.creature->tints == 2);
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
    test_maps();
    test_a_siege();
    test_bolts();
    test_what_does_not_fit_is_left_out();
    return test::result();
}
