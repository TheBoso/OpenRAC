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
    // The hero has been at this checkpoint: its mark goes.
    void reached(int checkpoint);
    // Before each of the game's frames in play.
    void tick();
    // The floors that fell are back.
    void put_back();
    void remove();
    // The level it was in is gone.
    void clear() { made_.clear(); }

private:
    struct Made {
        int slot;
        Piece piece;
        openrac::gaddr vars = 0;      // its own block, in the mod's memory
        float home[3] = {};
        int checkpoint = -1;          // whose mark it is
    };

    openrac::gaddr moby(int slot) const;
    bool gone(const Made& made) const;
    bool make(const Piece& piece, std::size_t index);
    // Gives it variables of its own, in the mod's memory: 0 for no room.
    openrac::gaddr own_vars(openrac::gaddr moby, std::size_t index, bool kept) const;
    void set_going(const Made& made) const;
    void quench(const Made& made) const;
    void carry(const Made& made) const;

    openrac::Mod& mod_;
    std::vector<Made> made_;
    int ticks_ = 0;
};

}  // namespace annihilation
