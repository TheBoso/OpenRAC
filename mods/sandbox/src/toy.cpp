#include "toy.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <stdexcept>

#include "catalogue.hpp"
#include "json.hpp"

namespace sandbox {
namespace {

namespace json = annihilation::json;

constexpr int kFormat = 2, kPlainFormat = 1;   // the first had no spawners, and what has none is still of it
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

struct Ride {
    int oclass;
    const char* how;
};
constexpr Ride kRides[] = {
    {0x107E, "Triangle to enter and exit. Cross: up, Square: down, R1 or Circle: fire"},
    {0x1A17, "Triangle to enter and exit. Cross: accelerate, Square: brake, L1: hop, R1 or Circle: fire"},
    {0x107C, "Triangle to enter and exit. Cross: accelerate, Square: brake, L1: hop, R1 or Circle: fire"},
    {kMannedTurret, "Step on it to enter, Triangle to exit. Look to aim, Circle: fire"},
};

// They wait out of sight for what sends them out at home, or are one of the parts of something bigger.
constexpr int kFigures[] = {
    2375,  // Water Ambusher Fish
    5016,  // Blue Mine Crawler
    5625,  // Blue Turret Boss
    5626,  // Yellow Leaper Boss
    5662,  // Flame Hovertank
    5734,  // Dropship Shooter
    5799,  // Giant Mosquito
    5923,  // Claw Spawner
    6403,  // Flying Knife
    6470,  // Robo-Crab
    6554, 6555, 6556,  // the Biobliterator
    6594,  // Armoured Aquatos Mutant
    6618,  // Beam Turret Tower
    6641,  // Tyhrranoid Gun Pod
    7018,  // Attack Helicopter
    7187,  // Hooded Blade Assassin, whom its launcher fires
    7192,  // Courtney's Backup Dancer
    7718,  // Hover Camera Drone
};

}  // namespace

bool is_manned(const Toy& toy) { return toy.lives && toy.oclass == kMannedTurret; }

bool usual_ally(const Toy& toy) {
    if (!toy.lives) return false;
    if (is_manned(toy)) return true;
    const annihilation::Ally* const ally = annihilation::find_ally(toy.oclass);
    return (ally && ally->fights) || toy.oclass == annihilation::kSquadDrone || (toy.oclass == annihilation::kTeamRanger && toy.look == annihilation::kBlueTeam);
}

bool only_stands(const Toy& toy) { return toy.lives && std::find(std::begin(kFigures), std::end(kFigures), toy.oclass) != std::end(kFigures); }

const char* how_to_ride(int oclass) {
    const auto at = std::find_if(std::begin(kRides), std::end(kRides), [oclass](const Ride& ride) { return ride.oclass == oclass; });
    return at == std::end(kRides) ? nullptr : at->how;
}

bool rides(const Toy& toy) { return !toy.lives && toy.piece.kind == PieceKind::Object && how_to_ride(toy.piece.oclass); }

const std::vector<int>& vehicles() {
    static const std::vector<int> all = [] {
        std::vector<int> list;
        for (const Ride& ride : kRides) list.push_back(ride.oclass);
        return list;
    }();
    return all;
}

Toy somebody(int oclass, int level) {
    Toy toy;
    toy.lives = true;
    toy.oclass = oclass;
    toy.level = level;
    return toy;
}

Toy object(int oclass, int level) {
    Toy toy;
    toy.piece.kind = PieceKind::Object;
    toy.piece.oclass = toy.oclass = oclass;
    toy.piece.level = toy.level = level;
    return toy;
}

Toy block(PieceKind kind) {
    Toy toy;
    toy.piece.kind = kind;
    return toy;
}

Toy scenery(ScenerySort sort, int number, int level) {
    Toy toy;
    toy.piece.kind = PieceKind::Scenery;
    toy.piece.sort = sort;
    toy.piece.oclass = number;
    toy.piece.level = toy.level = level;
    return toy;
}

std::string name_of(const Toy& toy) {
    if (is_manned(toy)) return "Ranger Turret";
    return toy.lives ? annihilation::class_name(toy.oclass) : annihilation::piece_name(toy.piece);
}
std::string name_of(const Stood& stood) { return stood.spawns ? "Spawner: " + name_of(stood.toy) : name_of(stood.toy); }

std::string code_of(const Toy& toy) {
    char text[64];
    if (toy.lives && toy.look) std::snprintf(text, sizeof text, "one%d:%d:%d", toy.oclass, toy.level, toy.look);
    else if (toy.lives) std::snprintf(text, sizeof text, "one%d:%d", toy.oclass, toy.level);
    else if (toy.piece.kind == PieceKind::Object) std::snprintf(text, sizeof text, "obj%d:%d", toy.piece.oclass, toy.piece.level);
    else if (toy.piece.kind == PieceKind::Scenery) std::snprintf(text, sizeof text, "scn%d:%d:%d", toy.piece.oclass, toy.piece.level, static_cast<int>(toy.piece.sort));
    else std::snprintf(text, sizeof text, "blk%d", static_cast<int>(toy.piece.kind));
    return text;
}

namespace {

bool of_comic(const Toy& toy) { return (toy.lives || toy.piece.kind == PieceKind::Object) && annihilation::is_comic(toy.level); }

std::optional<Toy> read_code(const std::string& code) {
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
    const auto& levels = annihilation::campaign_levels();
    const bool level = std::find(levels.begin(), levels.end(), b) != levels.end();
    std::optional<Toy> toy;
    if (sort == "one" && found >= 2 && annihilation::has_class(a, b) && (c == 0 || annihilation::find_look(a, c))) {
        toy = somebody(a, b);
        toy->look = c;
    } else if (sort == "obj" && found == 2 && annihilation::has_class(a, b)) {
        toy = object(a, b);
    } else if (sort == "scn" && found == 3 && level && a >= 0 && c >= 0 && c <= static_cast<int>(ScenerySort::Area)) {
        toy = scenery(static_cast<ScenerySort>(c), a, b);
    } else if (sort == "blk" && a >= 0 && a < static_cast<int>(PieceKind::Count) && a != static_cast<int>(PieceKind::Object) && a != static_cast<int>(PieceKind::Scenery)) {
        toy = block(static_cast<PieceKind>(a));
    }
    // Written as it is written here, with nothing after it.
    return toy && code_of(*toy) == code ? toy : std::nullopt;
}

}  // namespace

std::optional<Toy> toy_of(const std::string& code) {
    const auto toy = read_code(code);
    return toy && !of_comic(*toy) ? toy : std::nullopt;
}

std::string scene_text(const Scene& scene) {
    json::Value out = json::Value::object();
    const bool plain = std::none_of(scene.things.begin(), scene.things.end(), [](const Stood& each) { return each.spawns.has_value(); });
    out.set("sandbox", plain ? kPlainFormat : kFormat);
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
        if (each.toy.lives) one.set("side", kSides[static_cast<int>(each.how.side)]);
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
    if (!all.is_object() || !all.contains("sandbox")) wrong("this is not a Sandbox scene");
    if (number(all, "sandbox", 0, 0, 1.0e6) > kFormat) wrong("this scene was made with a newer version of Sandbox");
    Scene scene;
    const json::Value *name = all.find("name"), *things = all.find("things");
    scene.name = name && name->is_string() ? name->text() : "";
    scene.level = static_cast<int>(number(all, "level", 0, 0, 64));
    const auto& levels = annihilation::campaign_levels();
    if (std::find(levels.begin(), levels.end(), scene.level) == levels.end()) wrong("the scene has an unknown level");
    if (!things || !things->is_array()) wrong("the scene is empty");
    if (things->size() > kThingsMost) wrong("the scene has too many objects: " + std::to_string(things->size()));
    for (const json::Value& one : things->elements()) {
        const json::Value *what = one.is_object() ? one.find("what") : nullptr, *at = one.is_object() ? one.find("at") : nullptr;
        const auto toy = what && what->is_string() ? read_code(what->text()) : std::nullopt;
        if (!toy) wrong("the scene has an object that this version of Sandbox does not know");
        // Scenes of before may have some.
        if (of_comic(*toy)) continue;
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
        stood.how.still = flag(one, "still", false);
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
