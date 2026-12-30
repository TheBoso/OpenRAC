// What a scene's file holds, the codes of the things in it, and the folder they are in.
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

#include "catalogue.hpp"
#include "check.hpp"
#include "figure.hpp"
#include "folder.hpp"
#include "toy.hpp"
#include "walk.hpp"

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

namespace {

template <class Fn>
bool throws(Fn&& run) {
    try {
        run();
    } catch (const std::runtime_error&) {
        return true;
    }
    return false;
}

void wars() {
    const Warfare usual = usual_war();
    CHECK(usual.who.size() == 4 && !usual.on);
    Warfare war = read_warfare(warfare_text(usual));
    CHECK(war == usual);
    war.on = true;
    war.least = 40;
    war.most = 60;
    war.alive = 50;
    war.every = 0.25f;
    war.who[0].side = Side::Calm;
    war.who[1].weight = 0;
    // A game never begins with one.
    Warfare read = read_warfare(warfare_text(war));
    CHECK(!read.on);
    read.on = true;
    CHECK(read == war);
    // By their weights, and never one of none.
    std::vector<int> times(war.who.size());
    for (int i = 0; i < 1000; ++i) ++times[static_cast<std::size_t>(war.draw(static_cast<float>(i) / 1000.0f) - war.who.data())];
    CHECK(times[1] == 0 && times[0] > 590 && times[0] < 610 && times[2] > 190 && times[2] < 210 && war.share(60) == 60);
    CHECK(war.draw(1.0f) && !Warfare{}.draw(0.5f));
    for (Fighter& each : war.who) each.weight = 0;
    CHECK(!war.draw(0.0f) && war.share(0) == 0);
    // What somebody else has written.
    CHECK(throws([] { read_warfare("nothing"); }) && throws([] { read_warfare("[]"); }) && throws([] { read_warfare("{\"sandbox\": 1}"); }));
    read = read_warfare("{\"warfare\": 1, \"max_alive\": 9999, \"interval\": -5, \"min_radius\": 70, \"max_radius\": 5, \"npcs\": [{\"what\": \"one99999:1\"}, 5, {\"what\": \"blk0\"}, {\"what\": \"one5821:1\", \"weight\": 5000, \"faction\": 3}, {\"what\": \"one5821:1\"}]}");
    CHECK(read.alive == kAliveMost && read.every == kWarEveryLeast && read.least == 70 && read.most == 70);
    CHECK(read.who.size() == 1 && read.who[0].weight == kWeightMost && read.who[0].side == Side::Enemy);
}

// A floor with lava on one side, a gap with an island behind it, a wall with a way round it, a pit and a tower.
void walks() {
    const auto floor = [](const Vec& at, float up, float down) -> std::optional<Vec> {
        if (at.y > 9 || std::fabs(at.x) > 30 || at.y < -30 || (at.x > 11 && at.x < 15)) return std::nullopt;
        float z = 0;
        if (at.x < -9 && at.x > -15) z = -20;
        if (std::fabs(at.x) < 3 && at.y < -20) z = 12;
        if (z > at.z + up || z < at.z - down) return std::nullopt;
        return Vec{at.x, at.y, z};
    };
    const auto clear = [](const Vec& from, const Vec& to) { return !((from.y > -6) != (to.y > -6) && std::fabs(from.x) < 5); };
    Walk walk;
    CHECK(!walk.whole() && walk.places().empty());
    int ticks = 0;
    while (!walk.whole() && ++ticks < 500) walk.tick({0, 0, 0}, 6, 25, floor, clear);
    CHECK(walk.whole() && ticks > 1);
    bool behind_wall = false;
    for (const Vec& at : walk.places()) {
        CHECK(at.y <= 9 && at.x <= 11 && at.x >= -9 && at.z == 0 && length(at) <= 25.1f);
        behind_wall |= at.y < -8 && std::fabs(at.x) < 3;
    }
    CHECK(behind_wall && walk.places().size() > 60);

    // The hero in the air over the island: only that, until he is back.
    for (int i = 0; i < 500; ++i) walk.tick({22, 0, 10}, 4, 25, floor, clear);
    CHECK(!walk.places().empty());
    for (const Vec& at : walk.places()) CHECK(at.x >= 15);
    // Over nothing at all it keeps what it had.
    const std::size_t before = walk.places().size();
    for (int i = 0; i < 50; ++i) walk.tick({22, 40, 0}, 4, 25, floor, clear);
    CHECK(walk.places().size() == before);

    // On a small tower no walk leads on, and a drop does.
    const auto steps = [](const Vec& at, float up, float down) -> std::optional<Vec> {
        const float z = std::fabs(at.x) < 3 && std::fabs(at.y) < 3 ? 6.0f : 0.0f;
        if (z > at.z + up || z < at.z - down) return std::nullopt;
        return Vec{at.x, at.y, z};
    };
    Walk down;
    for (int i = 0; i < 500; ++i) down.tick({0, 0, 6}, 10, 20, steps, [](const Vec&, const Vec&) { return true; });
    CHECK(down.places().size() > 60);
}

// Whoever stands as somebody else does in the pictures has one to take it from, who stands by themself.
void rests() {
    for (const int oclass : annihilation::classes()) {
        const Stance stance = rest_of(oclass);
        CHECK(stance.sequence >= 0 && stance.key >= 0);
        if (stance.lender) CHECK(stance.lender != oclass && !rest_of(stance.lender).lender && !annihilation::levels_with(stance.lender).empty());
    }
    CHECK(rest_of(7072).lender == 5821 && rest_of(5821).sequence == 0);
}

// The same turret is a vehicle for the hero or a Ranger's post: only the second is somebody, and the Ranger's side is the hero's.
void manned() {
    const auto post = toy_of("one6869:4"), ride = toy_of("obj6869:4");
    CHECK(post && is_manned(*post) && name_of(*post) == "Ranger Turret" && usual_ally(*post));
    CHECK(ride && !is_manned(*ride) && name_of(*ride) != "Ranger Turret");
    CHECK(post && toy_of(code_of(*post)) && *toy_of(code_of(*post)) == *post);
}

}  // namespace

int main() {
    manned();
    rests();
    walks();
    wars();
    codes();
    teams();
    scenes();
    files();
    return result("toy_test");
}
