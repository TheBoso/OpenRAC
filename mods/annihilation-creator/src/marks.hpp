// How the enemies of the game's own missions go about. Each comes at a mark of its level, which says what it does:
// the paths it takes, the places it fights from, the part of the level it keeps to and how far it sees. The game
// copies all of that to the enemy as it makes it, and so is it here. No game in here.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <utility>
#include <vector>

#include "model.hpp"

namespace annihilation {

// One of an enemy's own variables: where, how many bytes, and what it is.
struct Order {
    std::uint32_t at;
    int size;
    std::int32_t value;
};

struct Marked {
    std::vector<Order> orders;
    Vec at;               // where the level has the mark
    bool rises = false;   // it waits out of sight, so far under where it comes up to
};
inline constexpr float kRisesBy = 10.0f;
inline constexpr std::size_t kWaitsUnder = 0x30;   // of a saucer's mark: whether it does

// Those it is known of.
bool has_marks(int oclass);
struct Placed;
// Whether one goes about as its marks say, on a course on `planet`.
bool by_marks(const Placed& placed, int planet);

// What `mark` says to one of class `oclass`, from its level's data. None without orders.
Marked read_mark(const std::vector<std::uint8_t>& data, int mark, int oclass);

// Of the one whom a saucer lets down: it waits, out of sight, until then.
inline constexpr int kSaucer = 0x18AD, kDropped = 0x16BD;
inline constexpr int kDropsMost = 10;
inline constexpr std::uint32_t kDropsAt = 0x360;   // of the saucer: their mobys, -1 for none
Order waits_aboard();

class Marks {
public:
    explicit Marks(std::filesystem::path disc) : disc_(std::move(disc)) {}

    const Marked& of(int planet, int mark, int oclass);

private:
    std::filesystem::path disc_;
    int planet_ = 0;
    std::vector<std::uint8_t> data_;           // of that one
    std::map<std::pair<int, int>, Marked> read_;
};

}  // namespace annihilation
