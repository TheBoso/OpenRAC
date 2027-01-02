// What a scene's file holds, the codes of the things in it, and the folder they are in.
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

#include "catalogue.hpp"
#include "check.hpp"
#include "field.hpp"
#include "figure.hpp"
#include "folder.hpp"
#include "toy.hpp"
#include "walk.hpp"
#include "war.hpp"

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

// The DZ Striker of Sarathos.
Toy striker() { return toy_of_class(8496, 2); }

void codes() {
    for (const Toy& toy : {striker(), toy_of_class(500, 4), toy_of_class(8273, 4), scenery_toy(ScenerySort::Structure, 12, 4), scenery_toy(ScenerySort::Area, 0, 2)}) {
        const auto again = toy_of(code_of(toy));
        CHECK(again && *again == toy);
        CHECK(!name_of(toy).empty());
    }
    for (const char* code : {"", "one", "one:", "one8496", "one8496:99", "one99999:1", "obj8496:2", "blk0", "scn1:1:9", "scn1:60:0", "obj-1:1", "what1:2", "one8496:2x"}) CHECK(!toy_of(code));
    CHECK(striker().lives() && !usual_ally(striker()) && !rides(striker()));
    // The Dropship fights; an older scene has it as an object, which stands still.
    CHECK(toy_of_class(8284, 4).lives() && !toy_of_class(8346, 10).lives() && !toy_of_class(8330, 4).lives());
    CHECK(toy_of("one8284:4") && toy_of("obj8284:4") && *toy_of("obj8284:4") == *toy_of("one8284:4") && !toy_of("obj8284:4x"));
    const Scene older = read_scene("{\"deadlocked_sandbox\": 1, \"level\": 4, \"things\": [{\"what\": \"obj8284:4\", \"at\": [1, 2, 3]}, {\"what\": \"one8284:4\", \"at\": [1, 2, 3]}]}");
    CHECK(older.things.size() == 2 && older.things[0].how.still && !older.things[1].how.still);
}

void scenes() {
    Scene scene;
    scene.name = "Two \"friends\"";
    scene.level = 4;
    Stood one;
    one.toy = striker();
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
    one.toy = scenery_toy(ScenerySort::Structure, 12, 4);
    one.how.solid = false;
    one.at = {1, 2, 3};
    scene.things.push_back(one);
    CHECK(scene_text(scene).find("\"deadlocked_sandbox\": 1") != std::string::npos);
    one = {};
    one.toy = striker();
    one.at = {4, 5, 6};
    one.spawns = Spawning{0.5f, 12, 3, 40, 7.5f, 60, false, false};
    scene.things.push_back(one);
    const Scene again = read_scene(scene_text(scene));
    CHECK(again.name == scene.name && again.level == 4 && again.things.size() == 3);
    for (std::size_t i = 0; i < 3; ++i) {
        const Stood &a = scene.things[i], &b = again.things[i];
        CHECK(a.toy == b.toy && a.how == b.how && a.spawns == b.spawns && length(a.at - b.at) < 0.01f && std::fabs(a.yaw - b.yaw) < 0.01f);
    }
    CHECK(!wrong_with("").empty());
    CHECK(!wrong_with("[]").empty());
    CHECK(!wrong_with("{\"format\":99}").empty());
    // A scene of the sandbox of Up Your Arsenal has other classes under the same numbers.
    CHECK(!wrong_with("{\"sandbox\": 1, \"level\": 4, \"things\": []}").empty());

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
    scene.things.push_back({striker(), {}, {1, 2, 3}, 0});
    for (int i = 1; i <= 2; ++i) {
        scene.name = folder.new_name("Sarathos");
        CHECK(scene.name == "Sarathos " + std::to_string(i));
        folder.save(scene);
    }
    folder.save(scene);  // one that was pasted may be called the same
    std::ofstream(place / "scenes" / "other.json") << "{}";
    CHECK(folder.scenes().size() == 3);
    CHECK(folder.scenes()[0].level == 1 && folder.scenes()[0].things == 1);
    CHECK(folder.read(folder.scenes()[1]).name == "Sarathos 2");
    CHECK(folder.erase(folder.scenes()[0]) && folder.scenes().size() == 2);
    folder.set_favourites({"one8496:2", "arm12"});
    CHECK(folder.favourites().size() == 2 && folder.favourites().count("arm12"));
    std::filesystem::remove_all(place, error);
}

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
    CHECK(times[1] == 0 && times[0] > 323 && times[0] < 343 && times[2] > 390 && times[2] < 410 && war.share(60) == 40);
    CHECK(war.draw(1.0f) && !Warfare{}.draw(0.5f));
    for (Fighter& each : war.who) each.weight = 0;
    CHECK(!war.draw(0.0f) && war.share(0) == 0);
    // What somebody else has written.
    CHECK(throws([] { read_warfare("nothing"); }) && throws([] { read_warfare("[]"); }) && throws([] { read_warfare("{\"deadlocked_sandbox\": 1}"); }));
    read = read_warfare("{\"warfare\": 1, \"max_alive\": 9999, \"interval\": -5, \"min_radius\": 70, \"max_radius\": 5, \"npcs\": [{\"what\": \"one99999:1\"}, 5, {\"what\": \"blk0\"}, {\"what\": \"one8496:2\", \"weight\": 5000, \"faction\": 3}, {\"what\": \"one8496:2\"}]}");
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

// How somebody stands in their picture.
void rests() {
    for (const Class& each : classes()) CHECK(rest_of(each.number).sequence >= 0 && rest_of(each.number).key >= 0);
}

// What can be driven says how, and only where its planet has the means for it.
void vehicles() {
    int found = 0;
    for (const Class& each : classes()) {
        if (!how_to_drive(each.number)) continue;
        ++found;
        CHECK(each.kind == Kind::Vehicle && rides(toy_of_class(each.number, 0)) && !toy_of_class(each.number, 0).lives());
        int levels = 0;
        for (const int level : story_levels()) levels += drives_on(each.number, level);
        CHECK((levels > 0) == (each.number != 4290) && levels < static_cast<int>(story_levels().size()));   // the Manned Turret is only the maps'
        for (const int map : maps()) CHECK(drives_on(each.number, map) == (each.number != 9790));   // no map has the Hover Turret's code
    }
    CHECK(found == 6 && story_levels().size() == 12);
}

// The flat map: its ground is up and its walls are seen from within; and the game's collision of it.
void flat() {
    const Mesh mesh = field_mesh();
    CHECK(mesh.parts.size() == 1 && mesh.parts[0].count == mesh.indices.size() && mesh.corners.size() == mesh.ways.size() && mesh.corners.size() == mesh.lights.size());
    for (std::size_t i = 0; i < mesh.corners.size(); ++i) {
        const Vec &at = mesh.corners[i], &way = mesh.ways[i];
        CHECK(way.z > 0.99f || (way.z == 0 && dot(at, way) < 0));
    }
    const auto ground = field_ground({400, 250, 31.5f}), other = field_ground({-400, 250, 31.5f});
    CHECK(ground.size() > 1000 && ground.size() < 0x80000 && !other.empty());
    // The first cell up is the one its ground is in, or the one under that.
    const int first = static_cast<std::int16_t>(ground[0] | ground[1] << 8), count = ground[2] | ground[3] << 8;
    CHECK(first == 7 && count == 4);
}

}  // namespace

int main() {
    flat();
    vehicles();
    rests();
    walks();
    wars();
    codes();
    scenes();
    files();
    return result("toy_test");
}
