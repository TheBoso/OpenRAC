// What a scene's file holds, the codes of the things in it, and the folder they are in.
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

#include "catalogue.hpp"
#include "check.hpp"
#include "folder.hpp"
#include "toy.hpp"

using namespace sandbox;

namespace {

std::string wrong_with(const std::string& text) {
    try {
        read_scene(text);
    } catch (const std::runtime_error& error) {
        return error.what();
    }
    return "";
}

void codes() {
    for (const Toy& toy : {somebody(0x16BD, 1), object(0x1A53, 1), block(PieceKind::Floor), scenery(ScenerySort::Structure, 12, 4)}) {
        const auto again = toy_of(code_of(toy));
        CHECK(again && *again == toy);
        CHECK(!name_of(toy).empty());
    }
    for (const char* code : {"", "one", "one:", "one5821", "one5821:99", "one99999:1", "blk99", "scn1:1:9", "obj-1:1", "what1:2", "one5821:4x"}) CHECK(!toy_of(code));
}

void scenes() {
    Scene scene;
    scene.name = "Two \"friends\"";
    scene.level = 4;
    Stood one;
    one.toy = somebody(0x16BD, 1);
    one.how.side = Side::Friend;
    one.how.scale = 2.5f;
    one.how.health = 400;
    one.how.damage = 0;
    one.how.still = true;
    one.how.follow = true;
    one.at = {101.25f, -20.5f, 33};
    one.yaw = 1.5f;
    scene.things.push_back(one);
    one = {};
    one.toy = scenery(ScenerySort::Structure, 12, 4);
    one.how.solid = false;
    one.at = {1, 2, 3};
    scene.things.push_back(one);
    CHECK(scene_text(scene).find("\"sandbox\": 1") != std::string::npos);
    one = {};
    one.toy = somebody(0x16BD, 1);
    one.at = {4, 5, 6};
    one.spawns = Spawning{0.5f, 12, 3, 40, 7.5f, 60, false, false};
    scene.things.push_back(one);
    CHECK(scene_text(scene).find("\"sandbox\": 2") != std::string::npos);
    const Scene again = read_scene(scene_text(scene));
    CHECK(again.name == scene.name && again.level == 4 && again.things.size() == 3);
    for (std::size_t i = 0; i < 3; ++i) {
        const Stood &a = scene.things[i], &b = again.things[i];
        CHECK(a.toy == b.toy && a.how == b.how && a.spawns == b.spawns && length(a.at - b.at) < 0.01f && std::fabs(a.yaw - b.yaw) < 0.01f);
    }
    CHECK(!wrong_with("").empty());
    CHECK(!wrong_with("[]").empty());
    CHECK(!wrong_with("{\"format\":99}").empty());
    // What is of the Vid-Comics is left out, also where another level has it, and the rest of the scene is there.
    CHECK(!toy_of("one5700:31") && !toy_of(code_of(object(0x1BFD, 33))));
    Scene comic = scene;
    comic.things.push_back(scene.things[0]);
    comic.things.back().toy = somebody(0x1644, 31);
    CHECK(read_scene(scene_text(comic)).things.size() == scene.things.size());

    std::string text = scene_text(scene);
    text.replace(text.find("2.5"), 3, "1e9");
    CHECK(!wrong_with(text).empty());
    text = scene_text(scene);
    text.replace(text.find("\"every\": 0.5"), 12, "\"every\": 0.0");
    CHECK(!wrong_with(text).empty());
    // More than there may be.
    scene.things.assign(kThingsMost + 1, one);
    CHECK(!wrong_with(scene_text(scene)).empty());
}

void files() {
    const auto place = std::filesystem::temp_directory_path() / "sandbox_toy_test";
    std::error_code error;
    std::filesystem::remove_all(place, error);
    const Folder folder(place);
    CHECK(folder.scenes().empty() && folder.favourites().empty());
    Scene scene;
    scene.level = 1;
    scene.things.push_back({somebody(0x16BD, 1), {}, {1, 2, 3}, 0});
    for (int i = 1; i <= 2; ++i) {
        scene.name = folder.new_name("Veldin");
        CHECK(scene.name == "Veldin " + std::to_string(i));
        folder.save(scene);
    }
    folder.save(scene);  // one that was pasted may be called the same
    std::ofstream(place / "scenes" / "other.json") << "{}";
    CHECK(folder.scenes().size() == 3);
    CHECK(folder.scenes()[0].level == 1 && folder.scenes()[0].things == 1);
    CHECK(folder.read(folder.scenes()[1]).name == "Veldin 2");
    CHECK(folder.erase(folder.scenes()[0]) && folder.scenes().size() == 2);
    folder.set_favourites({"one5821:1", "arm12"});
    CHECK(folder.favourites().size() == 2 && folder.favourites().count("arm12"));
    std::filesystem::remove_all(place, error);
}

// The multiplayer's creatures: whose side each is on, and that a team is kept with one.
void teams() {
    using namespace annihilation;
    const auto one = [](int oclass, int look = 0) {
        Toy toy = somebody(oclass, kOnlineLevel);
        toy.look = look;
        return toy;
    };
    CHECK(usual_ally(one(kSquadDrone)) && usual_ally(one(kTeamRanger, kBlueTeam)));
    CHECK(!usual_ally(one(kTeamRanger, kRedTeam)) && !usual_ally(one(kTeamRanger, kGreyTeam)) && !usual_ally(one(kRollerBall)) && !usual_ally(one(kShockDroid)));
    CHECK(is_online(kRollerBallSpawner) && is_online(kShockDroidSpawner) && !is_online(0x16BD));
    CHECK(upper_of(kTeamRanger) == kTeamRangerTorso);
    for (const int team : {kBlueTeam, kRedTeam, kGreyTeam}) {
        const auto same = toy_of(code_of(one(kTeamRanger, team)));
        CHECK(same && same->oclass == kTeamRanger && same->look == team && same->lives);
    }
}

}  // namespace

int main() {
    codes();
    teams();
    scenes();
    files();
    return result("toy_test");
}
