// The floor of a course in the running game: the arena's own tiles, blocks and crates, made where the
// course has them and run by their own code; what goes to and fro, the mod moves. The addresses' names are
// the decomp's.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <openrac/mod.hpp>
#include <utility>
#include <vector>

#include "course.hpp"
#include "scenery.hpp"

namespace annihilation {

class Track {
public:
    // Where in the game's memory it keeps what the pieces need: a class for each solid part of the scenery near by,
    // and variables for so many pieces. Asked for each time.
    struct Store {
        std::function<openrac::gaddr()> scenery, pieces;
        std::uint32_t scenery_size;
        std::size_t rooms;
    };
    Track(openrac::Mod& mod, Scenery& scenery) : Track(mod, scenery, own_store(mod)) {}
    Track(openrac::Mod& mod, Scenery& scenery, Store store) : mod_(mod), scenery_(scenery), store_(std::move(store)) {}
    // What `rooms` of them take there.
    static std::uint32_t rooms_size(std::size_t rooms);

    // Where a spot is in the level, and the way it faces there, in radians.
    static void place(const Spot& spot, float (&position)[3]);
    static Spot spot_at(const float (&position)[3]);
    // Where that is, of a planet that is there instead of the canyon; the canyon's own again without one.
    static void set_origin(const Vec* origin);
    static float yaw(const Spot& spot);

    // Makes all of it. False when the level has no room for the rest: what is made stays until remove().
    bool build(const Course& course);
    // While the course is built: all of `pieces` stand in the level and nothing else of ours, each new or
    // changed one made again. They stay where they are, but for what is of the arena's own. False when there was
    // no room for some.
    bool show(const std::vector<Piece>& pieces);
    // What is in hand, wherever the cursor is; null for nothing.
    void show_hand(const Piece* piece);
    // One of those shown stands out, and goes its way if it has one: -1 for none.
    void point_at(int index);
    // The ball one of those shown is in, as the game has it. False when it has none.
    bool ball(int index, float (&middle)[3], float& radius) const;
    // Apart from any course, one after another: a number for the piece, -1 when there is no room for it. An object
    // that does not run has no update.
    int add(const Piece& piece);
    bool has(int id) const { return own(id) != nullptr; }
    // The moby it is, or the first of them.
    int slot(int id) const;
    // All the mobys it is.
    std::vector<int> slots(int id) const;
    // To another place, and to face another way; false once it is gone. A fire and a falling floor know where they were.
    bool shift(int id, const Spot& spot);
    void drop(int id);
    // The hero has been at this checkpoint: its mark goes.
    void reached(int checkpoint);
    // Before each of the game's frames in play.
    void tick();
    // Scenery is solid only round `about`, the hero first: a planet's worth of it is more than the game has
    // room for.
    void tend(const std::vector<Vec>& about);
    // The floors that fell are back.
    void put_back();
    void remove();
    // The level it was in is gone.
    void clear() {
        made_.clear();
        hand_.clear();
        shown_.clear();
        pointed_ = -1;
        blocks_.clear();
    }

private:
    // One shell of a piece of scenery, while it is solid: the moby that has it, and its block of memory.
    struct Hull {
        int slot = -1;
        openrac::gaddr block = 0;     // 0 while it is not
    };
    // A class of our own and the shape after it, for all pieces that are alike.
    struct Block {
        openrac::gaddr at;
        std::uint32_t size;
        SceneryKey key;
        std::size_t shell;
        int uses;
    };
    struct Made {
        int slot;
        Piece piece;
        std::size_t room = 0;         // which of the blocks of variables is its own
        openrac::gaddr vars = 0;      // its own block, in the mod's memory
        float home[3] = {};
        int checkpoint = -1;          // whose mark it is
        std::uint8_t opacity = 0x80;  // its own
        int upper = -1;               // the other half of one that is made of two, while it only stands there
        // Of scenery: what is seen of it, and what is to be stood on. The first hull is its own moby.
        int prop = -1;
        std::vector<Hull> hulls;
        openrac::gaddr base = 0;      // its moby's own class
        int id = -1;                  // of one that was made by itself, and of what fills it
    };

    static Store own_store(openrac::Mod& mod);
    openrac::gaddr moby(int slot) const;
    const Made* own(int id) const;
    bool gone(const Made& made) const;
    const Made* made_of(int index) const;
    // Makes one, at the end of those made. `still`: while the course is built.
    bool make(const Piece& piece, bool still = false);
    // A round floor has nothing to stand on in its middle: a tile nobody sees fills it.
    bool fill(const Piece& round);
    // Rangers are legs that bring their upper half with them once they are awake.
    void complete(Made& made) const;
    void lay(const Made& made) const;
    bool has_upper(const Made& made) const;
    void join(const Made& made) const;
    void fade(const Made& made, std::uint8_t opacity) const;
    std::size_t free_room() const;
    void kill(Made& made);
    void put_at(const Made& made, const float (&position)[3]) const;
    // Gives it variables of its own, in the mod's memory: 0 for no room.
    openrac::gaddr own_vars(openrac::gaddr moby, std::size_t index, bool kept) const;
    openrac::gaddr move_vars(openrac::gaddr at, std::size_t index, bool kept) const;
    void set_going(const Made& made) const;
    void quench(const Made& made) const;
    void carry(const Made& made, int ticks) const;
    // Scenery: OpenRAC draws it, and the game's collision has its shape.
    void dress(Made& made, bool solid);
    bool harden(Made& made, std::size_t shell);
    void soften(Made& made, std::size_t shell);
    // How far the nearest of `about` is from one of its shells, less what each is worth.
    float away(const Made& made, const Shell& shell, const std::vector<Vec>& about) const;
    openrac::gaddr take_block(const SceneryKey& key, std::size_t shell, openrac::gaddr base);
    void show_prop(const Made& made, const float (&position)[3], float bright) const;
    void each_moby(const Made& made, const float (&position)[3]) const;

    openrac::Mod& mod_;
    Scenery& scenery_;
    Store store_;
    int last_id_ = -1;
    std::vector<Block> blocks_;       // in the mod's memory, from its start on
    std::vector<Made> made_;
    int ticks_ = 0;
    std::vector<Made> hand_;          // one at most
    int pointed_ = -1;
    int pointed_ticks_ = 0;
    std::vector<Piece> shown_;        // in the order they were given
};

}  // namespace annihilation
