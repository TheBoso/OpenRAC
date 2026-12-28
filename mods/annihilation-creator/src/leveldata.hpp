// What the makers of a level wrote down for it (its gameplay file, disc.hpp): its mobys with their own variables,
// their groups, and its places and texts. No game in here.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "model.hpp"

namespace annihilation {

// That somebody of the game's missions comes at, and what it says of how they go about (marks.hpp).
inline constexpr int kMarkClass = 0x19E6;

// Throws Broken where a number in it leads nowhere.
class Data {
public:
    // Of all of the file, which stays where it is for as long.
    explicit Data(const std::vector<std::uint8_t>& bytes) : bytes_(bytes) {}

    std::int32_t number(std::size_t at) const {
        if (at + 4 > bytes_.size()) throw Broken{};
        std::int32_t value;
        std::memcpy(&value, &bytes_[at], 4);
        return value;
    }
    std::size_t place(std::size_t at) const {
        const std::int32_t value = number(at);
        if (value < 0) throw Broken{};
        return static_cast<std::size_t>(value);
    }
    float real(std::size_t at) const {
        const std::int32_t value = number(at);
        float made;
        std::memcpy(&made, &value, 4);
        if (!std::isfinite(made)) throw Broken{};
        return made;
    }
    Vec vec(std::size_t at) const { return {real(at), real(at + 4), real(at + 8)}; }

    int mobys() const { return number(place(kMobys)); }
    // Where it stands, and which way it faces, in the game's radians.
    Vec at(int index) const { return vec(moby(index) + kMobyAt); }
    float turn(int index) const { return real(moby(index) + kMobyTurn); }
    std::size_t moby(int index) const {
        if (index < 0 || index >= mobys()) throw Broken{};
        return place(kMobys) + kHead + static_cast<std::size_t>(index) * kMobySize;
    }
    int oclass(int index) const { return number(moby(index) + kMobyClass); }
    // One of a moby's own variables; kNone past their end.
    std::int32_t var(int index, std::size_t at) const {
        const std::int32_t which = number(moby(index) + kMobyVars);
        if (which < 0) return kNone;
        const std::size_t row = place(kVarsTable) + static_cast<std::size_t>(which) * 8;
        return at + 4 <= place(row + 4) ? number(place(kVars) + place(row) + at) : kNone;
    }
    float share(int index, std::size_t at) const {
        const std::int32_t value = var(index, at);
        float made;
        std::memcpy(&made, &value, 4);
        return made;
    }
    // The mobys of a group: the last has the highest bit of its number.
    std::vector<int> group(int index) const {
        const std::size_t table = place(kGroups), count = place(table);
        if (index < 0 || static_cast<std::size_t>(index) >= count) return {};
        const std::int32_t from = number(table + kHead + static_cast<std::size_t>(index) * 4);
        std::vector<int> list;
        if (from < 0) return list;
        for (std::size_t at = table + kHead + (count * 4 + 15) / 16 * 16 + static_cast<std::size_t>(from);; at += 2) {
            if (at + 2 > bytes_.size()) throw Broken{};
            const int each = bytes_[at] | bytes_[at + 1] << 8;
            list.push_back(each & 0x7FFF);
            if (each & 0x8000) return list;
        }
    }
    // The middle of an area, and how far it goes to its sides: of the ball that all of it is in, or of the
    // first of its blocks. The others are there for whoever goes round that.
    std::pair<Vec, float> area(int index) const {
        const std::size_t table = place(kAreas) + 4;
        if (index < 0 || index >= number(table)) throw Broken{};
        const std::size_t at = table + 0x20 + static_cast<std::size_t>(index) * kAreaSize;
        if (number(at + 0x10) >> 16 <= 0) return {vec(at), real(at + 12)};
        const std::size_t block = cuboid(number(table + place(table + 8) + place(at + 0x20)));
        const Vec one = vec(block), other = vec(block + 0x10);
        return {vec(block + 0x30), std::max(std::hypot(one.x, one.y), std::hypot(other.x, other.y))};
    }
    std::size_t cuboid(int index) const {
        const std::size_t table = place(kCuboids);
        if (index < 0 || index >= number(table)) throw Broken{};
        return table + kHead + static_cast<std::size_t>(index) * kCuboidSize;
    }
    // A text of the level's by its number: without its buttons and colours, and with no two spaces together.
    std::string text(int number_of) const {
        const std::size_t table = place(kTexts), count = place(table);
        for (std::size_t i = 0; number_of > 0 && i < count; ++i) {
            const std::size_t row = table + 8 + i * 16;
            if (number(row + 4) != number_of) continue;
            std::string made;
            for (std::size_t at = table + 8 + place(row); at < bytes_.size() && bytes_[at] != 0; ++at) {
                const char c = static_cast<char>(bytes_[at] < 32 || bytes_[at] > 126 ? ' ' : bytes_[at]);
                if (c != ' ' || (!made.empty() && made.back() != ' ')) made += c;
            }
            while (!made.empty() && made.back() == ' ') made.pop_back();
            return made;
        }
        return "";
    }

private:
    // Where a level's data has what (its gameplay file; the extractor's games.py and Wrench name the same).
    static constexpr std::size_t kTexts = 0x10, kMobys = 0x4C, kGroups = 0x50, kVarsTable = 0x5C, kVars = 0x60, kCuboids = 0x68, kAreas = 0x98;
    static constexpr std::size_t kMobySize = 0x88, kMobyClass = 0x28, kMobyAt = 0x40, kMobyTurn = 0x54, kMobyVars = 0x68;
    static constexpr std::size_t kHead = 0x10, kCuboidSize = 0x80, kAreaSize = 0x30;

    static constexpr int kNone = -1;
    const std::vector<std::uint8_t>& bytes_;
};

}  // namespace annihilation
