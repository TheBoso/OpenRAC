// The floor of a course in the running game: the arena's own tiles, blocks and crates, made where the
// course has them and run by their own code; what goes to and fro, the mod moves. The addresses' names are
// the decomp's.
#pragma once

#include <cstdint>
#include <openrac/mod.hpp>
#include <vector>

#include "course.hpp"

namespace annihilation {

class Track {
public:
    explicit Track(openrac::Mod& mod) : mod_(mod) {}

    // Where a spot is in the level, and the way it faces there, in radians.
    static void place(const Spot& spot, float (&position)[3]);
    static float yaw(const Spot& spot);

    // Makes all of it. False when the level has no room for the rest: what is made stays until remove().
    bool build(const Course& course);
    // While the course is built: all of `pieces` stand in the level and nothing else of ours, each new or
    // changed one made again. They stay where they are, but for what is of the arena's own.
    void show(const std::vector<Piece>& pieces);
    // What is in hand, wherever the cursor is; null for nothing.
    void show_hand(const Piece* piece);
    // One of those shown stands out, and goes its way if it has one: -1 for none.
    void point_at(int index);
    // The ball one of those shown is in, as the game has it. False when it has none.
    bool ball(int index, float (&middle)[3], float& radius) const;
    // The hero has been at this checkpoint: its mark goes.
    void reached(int checkpoint);
    // Before each of the game's frames in play.
    void tick();
    // The floors that fell are back.
    void put_back();
    void remove();
    // The level it was in is gone.
    void clear() {
        made_.clear();
        hand_.clear();
        shown_.clear();
        pointed_ = -1;
    }

private:
    struct Made {
        int slot;
        Piece piece;
        std::size_t room = 0;         // which of the blocks of variables is its own
        openrac::gaddr vars = 0;      // its own block, in the mod's memory
        float home[3] = {};
        int checkpoint = -1;          // whose mark it is
        std::uint8_t opacity = 0x80;  // its own
        int upper = -1;               // the other half of one that is made of two, while it only stands there
    };

    openrac::gaddr moby(int slot) const;
    bool gone(const Made& made) const;
    const Made* made_of(int index) const;
    // Makes one, at the end of those made. `still`: while the course is built.
    bool make(const Piece& piece, bool still = false);
    // A round floor has nothing to stand on in its middle: a tile nobody sees fills it.
    bool fill(const Piece& round);
    // Rangers are legs that bring their upper half with them once they are awake.
    void complete(Made& made) const;
    bool has_upper(const Made& made) const;
    void join(const Made& made) const;
    void fade(const Made& made, std::uint8_t opacity) const;
    std::size_t free_room() const;
    void kill(const Made& made) const;
    void put_at(const Made& made, const float (&position)[3]) const;
    // Gives it variables of its own, in the mod's memory: 0 for no room.
    openrac::gaddr own_vars(openrac::gaddr moby, std::size_t index, bool kept) const;
    void set_going(const Made& made) const;
    void quench(const Made& made) const;
    void carry(const Made& made, int ticks) const;

    openrac::Mod& mod_;
    std::vector<Made> made_;
    int ticks_ = 0;
    std::vector<Made> hand_;          // one at most
    int pointed_ = -1;
    int pointed_ticks_ = 0;
    std::vector<Piece> shown_;        // in the order they were given
};

}  // namespace annihilation
