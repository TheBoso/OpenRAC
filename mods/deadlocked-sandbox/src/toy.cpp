#include "toy.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#include "catalogue.hpp"
#include "json.hpp"

namespace sandbox {
namespace {


constexpr int kFormat = 1;
constexpr float kFarthest = 20000.0f;  // units: no level goes further
constexpr const char* kSides[] = {"enemy", "friend", "calm"};

[[noreturn]] void wrong(const std::string& what) { throw std::runtime_error(what); }

double number(const json::Value& from, const char* key, double usual, double least, double most) {
    const json::Value* value = from.find(key);
    if (!value) return usual;
    if (!value->is_number() || !(value->as_double() >= least && value->as_double() <= most)) wrong(std::string("\"") + key + "\" is no number that can be used");
    return value->as_double();
}

bool flag(const json::Value& from, const char* key, bool usual) {
    const json::Value* value = from.find(key);
    if (!value) return usual;
    if (!value->is_bool()) wrong(std::string("\"") + key + "\" is neither true nor false");
    return value->as_bool();
}

double tidy(float value) { return std::round(static_cast<double>(value) * 1000.0) / 1000.0; }

}  // namespace

bool usual_ally(const Toy& toy) {
    const Class* const known = toy.lives() ? find_class(toy.oclass) : nullptr;
    return known && known->kind == Kind::Ally;
}

bool rides(const Toy& toy) { return toy.form == Toy::Form::Object && how_to_drive(toy.oclass); }

Toy toy_of_class(int oclass, int level) {
    const Class* const known = find_class(oclass);
    Toy toy;
    toy.form = known && has_mind(*known) ? Toy::Form::Living : Toy::Form::Object;
    toy.oclass = oclass;
    toy.level = level;
    return toy;
}

bool glows(const Toy& toy) {
    const Class* const known = toy.scenery() ? nullptr : find_class(toy.oclass);
    return known && (toy.lives() || known->kind == Kind::Character || known->kind == Kind::Animal);
}

Toy scenery_toy(ScenerySort sort, int number, int level) {
    Toy toy;
    toy.form = Toy::Form::Scenery;
    toy.sort = sort;
    toy.oclass = number;
    toy.level = level;
    return toy;
}

std::string name_of(const Toy& toy) {
    if (!toy.scenery()) return class_name(toy.oclass);
    constexpr const char* sorts[] = {"Structure", "Detail", "Area"};
    return std::string(sorts[static_cast<std::size_t>(toy.sort)]) + " " + std::to_string(toy.oclass);
}
std::string name_of(const Stood& stood) { return stood.spawns ? "Spawner: " + name_of(stood.toy) : name_of(stood.toy); }

std::string code_of(const Toy& toy) {
    char text[64];
    if (toy.scenery()) std::snprintf(text, sizeof text, "scn%d:%d:%d", toy.oclass, toy.level, static_cast<int>(toy.sort));
    else std::snprintf(text, sizeof text, "%s%d:%d", toy.lives() ? "one" : "obj", toy.oclass, toy.level);
    return text;
}

std::optional<Toy> toy_of(const std::string& code) {
    if (code.size() < 4 || code.size() > 40) return std::nullopt;
    const std::string sort = code.substr(0, 3);
    int part[3] = {}, found = 0;
    for (const char* at = code.c_str() + 3; found < 3; ++at) {
        char* end = nullptr;
        part[found++] = static_cast<int>(std::strtol(at, &end, 10));
        at = end;
        if (*at != ':') break;
    }
    const int a = part[0], b = part[1], c = part[2];
    std::optional<Toy> toy;
    if ((sort == "one" || sort == "obj") && found == 2 && has_class(a, b)) toy = toy_of_class(a, b);
    else if (sort == "scn" && found == 3 && !level_name(b).empty() && a >= 0 && c >= 0 && c <= static_cast<int>(ScenerySort::Area)) toy = scenery_toy(static_cast<ScenerySort>(c), a, b);
    // Written as it is written here, with nothing after it. A ship that fights was an object before it did.
    const bool was = toy && sort == "obj" && toy->lives() && find_class(a)->kind == Kind::Ship;
    return toy && code_of(*toy) == (was ? "one" + code.substr(3) : code) ? toy : std::nullopt;
}

std::string scene_text(const Scene& scene) {
    json::Value out = json::Value::object();
    out.set("deadlocked_sandbox", kFormat);
    out.set("name", scene.name);
    out.set("level", scene.level);
    json::Value list = json::Value::array();
    const How usual;
    for (const Stood& each : scene.things) {
        json::Value one = json::Value::object();
        one.set("what", code_of(each.toy));
        one.set("called", name_of(each.toy));  // for whoever reads the file
        json::Value at = json::Value::array();
        for (const float part : {each.at.x, each.at.y, each.at.z}) at.push_back(tidy(part));
        one.set("at", std::move(at));
        one.set("yaw", tidy(each.yaw));
        if (each.toy.lives()) one.set("side", kSides[static_cast<int>(each.how.side)]);
        if (each.how.scale != usual.scale) one.set("scale", tidy(each.how.scale));
        if (each.how.health != usual.health) one.set("health", each.how.health);
        if (each.how.damage != usual.damage) one.set("damage", tidy(each.how.damage));
        if (each.how.still) one.set("still", true);
        if (each.how.follow) one.set("follow", true);
        if (each.how.runs) one.set("runs", true);
        if (!each.how.solid) one.set("solid", false);
        if (each.spawns) {
            json::Value spawner = json::Value::object();
            spawner.set("every", tidy(each.spawns->every));
            spawner.set("alive", each.spawns->alive);
            spawner.set("at_once", each.spawns->at_once);
            spawner.set("in_all", each.spawns->in_all);
            spawner.set("round", tidy(each.spawns->round));
            spawner.set("near", tidy(each.spawns->near));
            spawner.set("on", each.spawns->on);
            spawner.set("seen", each.spawns->seen);
            one.set("spawner", std::move(spawner));
        }
        list.push_back(std::move(one));
    }
    out.set("things", std::move(list));
    return json::dump(out, 1) + "\n";
}

Scene read_scene(const std::string& text) {
    json::Value all;
    try {
        all = json::parse(text);
    } catch (const json::Error& error) {
        wrong(error.what());
    }
    if (!all.is_object() || !all.contains("deadlocked_sandbox")) wrong("this is not a scene of Deadlocked's Sandbox");
    if (number(all, "deadlocked_sandbox", 0, 0, 1.0e6) > kFormat) wrong("this scene was made with a newer version of Sandbox");
    Scene scene;
    const json::Value *name = all.find("name"), *things = all.find("things");
    scene.name = name && name->is_string() ? name->text() : "";
    scene.level = static_cast<int>(number(all, "level", 0, 0, 100000));
    if (level_name(scene.level).empty()) wrong("the scene has an unknown level");
    if (!things || !things->is_array()) wrong("the scene is empty");
    if (things->size() > kThingsMost) wrong("the scene has too many objects: " + std::to_string(things->size()));
    for (const json::Value& one : things->elements()) {
        const json::Value *what = one.is_object() ? one.find("what") : nullptr, *at = one.is_object() ? one.find("at") : nullptr;
        const auto toy = what && what->is_string() ? toy_of(what->text()) : std::nullopt;
        if (!toy) wrong("the scene has an object that this version of Sandbox does not know");
        if (!at || !at->is_array() || at->size() != 3) wrong(name_of(*toy) + " is nowhere");
        Stood stood;
        stood.toy = *toy;
        float* const to[] = {&stood.at.x, &stood.at.y, &stood.at.z};
        for (std::size_t i = 0; i < 3; ++i) {
            if (!(*at)[i].is_number() || !(std::fabs((*at)[i].as_double()) < kFarthest)) wrong(name_of(*toy) + " is nowhere");
            *to[i] = static_cast<float>((*at)[i].as_double());
        }
        stood.yaw = static_cast<float>(number(one, "yaw", 0, -100, 100));
        if (const json::Value* side = one.find("side"); side && side->is_string())
            for (int i = 0; i < 3; ++i)
                if (side->text() == kSides[i]) stood.how.side = static_cast<Side>(i);
        stood.how.scale = static_cast<float>(number(one, "scale", 1, kScaleLeast * 0.999, kScaleMost));
        stood.how.health = static_cast<int>(number(one, "health", 0, 0, kHealthMost));
        stood.how.damage = static_cast<float>(number(one, "damage", 1, 0, 100));
        // One that was an object only stood there.
        stood.how.still = flag(one, "still", toy->lives() && what->text().rfind("obj", 0) == 0);
        stood.how.follow = flag(one, "follow", false);
        stood.how.runs = flag(one, "runs", false);
        stood.how.solid = flag(one, "solid", true);
        if (const json::Value* spawner = one.find("spawner")) {
            if (!spawner->is_object()) wrong("\"spawner\" is not what it is to be");
            Spawning spawns;
            spawns.every = static_cast<float>(number(*spawner, "every", spawns.every, kEveryLeast, kEveryMost));
            spawns.alive = static_cast<int>(number(*spawner, "alive", spawns.alive, 1, kAliveMost));
            spawns.at_once = static_cast<int>(number(*spawner, "at_once", spawns.at_once, 1, kCountMost));
            spawns.in_all = static_cast<int>(number(*spawner, "in_all", spawns.in_all, 0, kInAllMost));
            spawns.round = static_cast<float>(number(*spawner, "round", spawns.round, 0, kRoundMost));
            spawns.near = static_cast<float>(number(*spawner, "near", spawns.near, 0, kNearMost));
            spawns.on = flag(*spawner, "on", true);
            spawns.seen = flag(*spawner, "seen", true);
            stood.spawns = spawns;
        }
        scene.things.push_back(std::move(stood));
    }
    return scene;
}

}  // namespace sandbox
