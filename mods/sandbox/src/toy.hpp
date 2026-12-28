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
// Somebody who does nothing away from what leads it at home, or cannot: it is a figure to put up.
bool only_stands(const Toy& toy);
// "one5821:4", "obj71:1", "blk0", "scn12:4:0": for favourites and files. None for a code of nothing there is.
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

// One thing where it stands: in the level's own measure, and facing so many radians.
struct Stood {
    Toy toy;
    How how;
    Vec at;
    float yaw = 0;
};

struct Scene {
    std::string name;
    int level = 0;
    std::vector<Stood> things;
};
std::string scene_text(const Scene& scene);
// Throws std::runtime_error with what is wrong with it.
Scene read_scene(const std::string& text);

}  // namespace sandbox
