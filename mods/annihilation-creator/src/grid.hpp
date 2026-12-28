// The ground of a level as the game's collision reads it: a tree of cells of four units, up, ahead and to the
// right, and in each the faces that touch it. The layout is the one OpenRAC's extractor describes
// (extractor/collision.py). No game in here (world.cpp puts it into the level).
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <vector>

#include "geometry.hpp"

namespace annihilation {

class Grid {
public:
    // One more face, seen from where its corners go round to the left; `surface` is what it is made of.
    void add(const Vec& a, const Vec& b, const Vec& c, std::uint8_t surface);
    // All of it, or nothing when it is more than the tree has room to name.
    std::vector<std::uint8_t> bytes() const;

    bool empty() const { return cells_.empty(); }
    int left_out() const { return left_out_; }  // faces of a cell that was full

private:
    using Corner = std::array<int, 3>;          // 64ths of a unit; 16ths for the first two
    using Place = std::array<int, 3>;           // up, ahead, right: in the tree's order
    struct Cell {
        std::vector<Corner> corners;
        std::vector<std::array<std::uint8_t, 4>> faces;
    };

    void put(const std::array<Corner, 3>& face, std::uint8_t surface);

    std::map<Place, Cell> cells_;
    int left_out_ = 0;
};

// How many bytes the tree at `at` takes, of `size` there: 0 for what is not one.
std::size_t tree_size(const std::uint8_t* at, std::size_t size);

}  // namespace annihilation
