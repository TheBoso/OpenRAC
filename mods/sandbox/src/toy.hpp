// What can be put into a level, how it is to be, and a set of it with its places, which is a file. No game in here
// (toybox.cpp puts them there).
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "course.hpp"
#include "geometry.hpp"

namespace sandbox {

using annihilation::Piece;
using annihilation::PieceKind;
using annihilation::ScenerySort;
using annihilation::Vec;

inline constexpr float kScaleLeast = 0.1f, kScaleMost = 10.0f;
inline constexpr int kHealthMost = 9999, kCountMost = 20;
inline constexpr std::size_t kThingsMost = 300;
// Of a spawner: seconds, how many are there at a time, and how far round it.
inline constexpr float kEveryLeast = 0.25f, kEveryMost = 300.0f, kRoundMost = 40.0f, kNearMost = 200.0f;
inline constexpr int kAliveMost = 50, kInAllMost = 999;

// Somebody who lives, of any level, or else a piece: an object, a building block or scenery.
struct Toy {
    bool lives = false;
    int oclass = 0, level = 0;
    int look = 0;
    Piece piece;

    // Whether it is the same thing, wherever it stands and however big it is.
    bool operator==(const Toy& o) const {
        return lives == o.lives && (lives ? oclass == o.oclass && level == o.level && look == o.look
                                          : piece.kind == o.piece.kind && piece.oclass == o.piece.oclass && piece.level == o.piece.level &&
                                                (piece.kind != PieceKind::Scenery || piece.sort == o.piece.sort));
    }
};
Toy somebody(int oclass, int level);
Toy object(int oclass, int level);
Toy block(PieceKind kind);
Toy scenery(ScenerySort sort, int number, int level);
std::string name_of(const Toy& toy);
// Who fights beside the hero unless told otherwise.
bool usual_ally(const Toy& toy);
// The turret of the vehicles with a Galactic Ranger at it, who lives (gunners.hpp).
inline constexpr int kMannedTurret = 0x1AD5;
bool is_manned(const Toy& toy);
// Something the hero can get on and drive or fire: it is always at work, and `how_to_ride` says how.
bool rides(const Toy& toy);
const char* how_to_ride(int oclass);
const std::vector<int>& vehicles();
// Somebody who does nothing away from what leads it at home, or cannot: it is a figure to put up.
bool only_stands(const Toy& toy);
// "one5821:4", "obj71:1", "blk0", "scn12:4:0": for favourites and files. None for a code of nothing there is,
// or of somebody or something of the Vid-Comics, which do not work anywhere else.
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

    bool lives() const { return toy.lives && !spawns; }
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
