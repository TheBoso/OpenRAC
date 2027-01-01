// What can be put into a level, how it is to be, and a set of it with its places, which is a file. No game in here
// (toybox.cpp puts them there).
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "geometry.hpp"

namespace sandbox {

inline constexpr float kScaleLeast = 0.1f, kScaleMost = 10.0f;
inline constexpr int kHealthMost = 9999, kCountMost = 20;
inline constexpr std::size_t kThingsMost = 300;
// Of a spawner: seconds, how many are there at a time, and how far round it.
inline constexpr float kEveryLeast = 0.25f, kEveryMost = 300.0f, kRoundMost = 40.0f, kNearMost = 200.0f;
inline constexpr int kAliveMost = 50, kInAllMost = 999;

// Somebody who lives, of any level, or an object of one, or a part of its scenery.
struct Toy {
    enum class Form { Living, Object, Scenery };
    Form form = Form::Living;
    int oclass = 0, level = 0;                    // of scenery: its number
    ScenerySort sort = ScenerySort::Structure;    // of scenery

    bool lives() const { return form == Form::Living; }
    bool scenery() const { return form == Form::Scenery; }
    // Whether it is the same thing, wherever it stands and however big it is.
    bool operator==(const Toy& o) const { return form == o.form && oclass == o.oclass && level == o.level && (form != Form::Scenery || sort == o.sort); }
};
// Somebody or an object, by what the catalogue has the class as.
Toy toy_of_class(int oclass, int level);
Toy scenery_toy(ScenerySort sort, int number, int level);
std::string name_of(const Toy& toy);
// Who fights beside the hero unless told otherwise.
bool usual_ally(const Toy& toy);
// Whether it comes with a glow, as the game's own enemies do: all but objects and scenery.
bool glows(const Toy& toy);
// Something the hero can get on and drive: it is always at work (catalogue.hpp's how_to_drive).
bool rides(const Toy& toy);
// "one8496:4", "obj500:1", "scn12:4:0": for favourites and files. None for a code of nothing there is.
std::string code_of(const Toy& toy);
std::optional<Toy> toy_of(const std::string& code);

enum class Side { Enemy, Friend, Calm };  // of who lives: calm ones leave the hero alone

struct How {
    Side side = Side::Enemy;
    float scale = 1;
    int health = 0;        // 0: as the game has it
    float damage = 1;      // times its own
    int count = 1;
    bool still = false;    // somebody who only stands there
    bool follow = false;   // a friend who comes along with the hero
    bool runs = false;     // an object does what it does at home
    bool solid = true;     // scenery can be stood on

    bool operator==(const How& o) const {
        return side == o.side && scale == o.scale && health == o.health && damage == o.damage && count == o.count && still == o.still && follow == o.follow && runs == o.runs && solid == o.solid;
    }
};

// A place that goes on making the same thing: how often, and how many.
struct Spawning {
    float every = 5;       // seconds from one to the next
    int alive = 5;         // no more than so many at a time
    int at_once = 1;
    int in_all = 0;        // 0: without an end
    float round = 3;       // units from its middle where they may appear
    float near = 0;        // it works while the hero is within so many units, 0: always
    bool on = true;
    bool seen = true;      // whether there is a pad to see

    bool operator==(const Spawning& o) const {
        return every == o.every && alive == o.alive && at_once == o.at_once && in_all == o.in_all && round == o.round && near == o.near && on == o.on && seen == o.seen;
    }
};

// One thing where it stands: in the level's own measure, and facing so many radians. Or a spawner of it.
struct Stood {
    Toy toy;
    How how;
    Vec at;
    float yaw = 0;
    std::optional<Spawning> spawns;

    bool lives() const { return toy.lives() && !spawns; }
};
std::string name_of(const Stood& stood);

struct Scene {
    std::string name;
    int level = 0;
    std::vector<Stood> things;
};
std::string scene_text(const Scene& scene);
// Throws std::runtime_error with what is wrong with it.
Scene read_scene(const std::string& text);

}  // namespace sandbox
