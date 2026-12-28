#include "grid.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace annihilation {
namespace {

constexpr int kUnit = 64, kFine = 4;                  // a corner's own measure, and how much of it is a 16th
constexpr int kSide = 4 * kUnit;                      // of a cell
constexpr float kLongest = 20.0f;                     // a corner is no further than 32 units from its cell's middle
constexpr std::size_t kCornersMost = 255, kLeafMost = 255 * 16;
constexpr std::size_t kSlabsMost = 65535u * 4, kLeavesMost = 1u << 24;

int below(int value) { return value >= 0 ? value / kSide : -((-value + kSide - 1) / kSide); }

std::size_t leaf_size(std::size_t corners, std::size_t faces) { return 4 + 4 * corners + 4 * faces; }

// Whether a face comes into the block of a cell, by the axes that could part them.
bool touches(const std::array<std::array<int, 3>, 3>& face, const std::array<int, 3>& middle) {
    float v[3][3];
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 3; ++k) v[i][k] = static_cast<float>(face[static_cast<std::size_t>(i)][static_cast<std::size_t>(k)] - middle[static_cast<std::size_t>(k)]);
    constexpr float half = kSide / 2.0f + 1.0f;
    const auto apart = [&](float x, float y, float z) {
        const float a = v[0][0] * x + v[0][1] * y + v[0][2] * z, b = v[1][0] * x + v[1][1] * y + v[1][2] * z, c = v[2][0] * x + v[2][1] * y + v[2][2] * z;
        const float reach = half * (std::fabs(x) + std::fabs(y) + std::fabs(z));
        return std::min({a, b, c}) > reach || std::max({a, b, c}) < -reach;
    };
    if (apart(1, 0, 0) || apart(0, 1, 0) || apart(0, 0, 1)) return false;
    float edge[3][3];
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 3; ++k) edge[i][k] = v[(i + 1) % 3][k] - v[i][k];
    const auto &e = edge[0], &f = edge[1];
    if (apart(e[1] * f[2] - e[2] * f[1], e[2] * f[0] - e[0] * f[2], e[0] * f[1] - e[1] * f[0])) return false;
    for (const auto& each : edge)
        if (apart(0, -each[2], each[1]) || apart(each[2], 0, -each[0]) || apart(-each[1], each[0], 0)) return false;
    return true;
}

}  // namespace

void Grid::add(const Vec& a, const Vec& b, const Vec& c, std::uint8_t surface) {
    // One too long for a cell to name its corners is two.
    const float ab = length(b - a), bc = length(c - b), ca = length(a - c), most = std::max({ab, bc, ca});
    if (!(most < 1.0e5f)) return;
    if (most > kLongest) {
        const Vec &from = most == ab ? a : most == bc ? b : c, &to = most == ab ? b : most == bc ? c : a, &other = most == ab ? c : most == bc ? a : b;
        const Vec middle = (from + to) * 0.5f;
        add(from, middle, other, surface);
        add(middle, to, other, surface);
        return;
    }
    const auto corner = [](const Vec& at) {
        const auto near = [](float value, int step) { return static_cast<int>(std::lround(value * static_cast<float>(kUnit / step))) * step; };
        return Corner{near(at.x, kFine), near(at.y, kFine), near(at.z, 1)};
    };
    const std::array<Corner, 3> face{corner(a), corner(b), corner(c)};
    if (face[0] == face[1] || face[1] == face[2] || face[2] == face[0]) return;
    put(face, surface);
}

void Grid::put(const std::array<Corner, 3>& face, std::uint8_t surface) {
    int least[3], most[3];
    for (std::size_t k = 0; k < 3; ++k) {
        least[k] = below(std::min({face[0][k], face[1][k], face[2][k]}) - 1);
        most[k] = below(std::max({face[0][k], face[1][k], face[2][k]}) + 1);
    }
    for (int z = least[2]; z <= most[2]; ++z)
        for (int y = least[1]; y <= most[1]; ++y)
            for (int x = least[0]; x <= most[0]; ++x) {
                if (!touches(face, {x * kSide + kSide / 2, y * kSide + kSide / 2, z * kSide + kSide / 2})) continue;
                Cell& cell = cells_[{z, y, x}];
                const std::size_t before = cell.corners.size();
                std::array<std::uint8_t, 4> made{0, 0, 0, surface};
                bool full = false;
                for (std::size_t i = 0; i < 3; ++i) {
                    auto at = std::find(cell.corners.begin(), cell.corners.end(), face[i]);
                    if (at == cell.corners.end()) {
                        full = full || cell.corners.size() >= kCornersMost;
                        if (!full) cell.corners.push_back(face[i]);
                        at = std::prev(cell.corners.end());
                    }
                    // Its way out, for the game, is the other way round.
                    made[i == 0 ? 0 : 3 - i] = static_cast<std::uint8_t>(at - cell.corners.begin());
                }
                if (full || leaf_size(cell.corners.size(), cell.faces.size() + 1) > kLeafMost) {
                    cell.corners.resize(before);
                    ++left_out_;
                    continue;
                }
                cell.faces.push_back(made);
            }
}

std::vector<std::uint8_t> Grid::bytes() const {
    // Each table: its first number, how many, and where each of those is.
    std::map<int, std::map<int, std::map<int, const Cell*>>> tree;
    for (const auto& [at, cell] : cells_)
        if (!cell.faces.empty()) tree[at[0]][at[1]][at[2]] = &cell;
    if (tree.empty()) return {};
    const auto wide = [](const auto& table) { return static_cast<std::size_t>(table.rbegin()->first - table.begin()->first + 1); };
    std::size_t next = (4 + 2 * wide(tree) + 3) / 4 * 4;
    std::map<int, std::size_t> slabs;
    std::map<std::pair<int, int>, std::size_t> rows;
    for (const auto& [z, slab] : tree) {
        slabs[z] = next;
        next += 4 + 4 * wide(slab);
    }
    if (next > kSlabsMost) return {};
    for (const auto& [z, slab] : tree)
        for (const auto& [y, row] : slab) {
            rows[{z, y}] = next;
            next += 4 + 4 * wide(row);
        }
    std::vector<std::uint8_t> out((next + 15) / 16 * 16);
    const auto put = [&out](std::size_t at, std::size_t value, std::size_t size) {
        for (std::size_t i = 0; i < size; ++i) out[at + i] = static_cast<std::uint8_t>(value >> (8 * i));
    };
    const auto head = [&](std::size_t at, const auto& table) {
        put(at, static_cast<std::uint16_t>(static_cast<std::int16_t>(table.begin()->first)), 2);
        put(at + 2, wide(table), 2);
    };
    head(0, tree);
    for (const auto& [z, slab] : tree) {
        put(4 + 2 * static_cast<std::size_t>(z - tree.begin()->first), slabs[z] / 4, 2);
        head(slabs[z], slab);
        for (const auto& [y, row] : slab) {
            const std::size_t at = rows[{z, y}];
            put(slabs[z] + 4 + 4 * static_cast<std::size_t>(y - slab.begin()->first), at, 4);
            head(at, row);
            for (const auto& [x, cell] : row) {
                const std::size_t leaf = out.size(), size = (leaf_size(cell->corners.size(), cell->faces.size()) + 15) / 16 * 16;
                if (leaf + size > kLeavesMost) return {};
                out.resize(leaf + size);
                put(at + 4 + 4 * static_cast<std::size_t>(x - row.begin()->first), leaf << 8 | size / 16, 4);
                put(leaf, cell->faces.size(), 2);
                put(leaf + 2, cell->corners.size(), 1);
                std::size_t to = leaf + 4;
                const int middle[3] = {x * kSide + kSide / 2, y * kSide + kSide / 2, z * kSide + kSide / 2};
                for (const Corner& corner : cell->corners) {
                    const auto from = [&](std::size_t k, int step, unsigned mask) { return static_cast<unsigned>((corner[k] - middle[k]) / step) & mask; };
                    put(to, from(0, kFine, 0x3FF) | from(1, kFine, 0x3FF) << 10 | from(2, 1, 0xFFF) << 20, 4);
                    to += 4;
                }
                for (const auto& face : cell->faces)
                    for (const std::uint8_t each : face) out[to++] = each;
            }
        }
    }
    return out;
}

std::size_t tree_size(const std::uint8_t* at, std::size_t size) {
    const auto word = [&](std::size_t from, std::size_t bytes) -> std::size_t {
        if (from + bytes > size) return 0;
        std::size_t value = 0;
        for (std::size_t i = 0; i < bytes; ++i) value |= static_cast<std::size_t>(at[from + i]) << (8 * i);
        return value;
    };
    std::size_t most = 0;
    for (std::size_t z = 0; z < word(2, 2); ++z) {
        const std::size_t slab = word(4 + 2 * z, 2) * 4;
        if (!slab) continue;
        for (std::size_t y = 0; y < word(slab + 2, 2); ++y) {
            const std::size_t row = word(slab + 4 + 4 * y, 4);
            if (!row) continue;
            for (std::size_t x = 0; x < word(row + 2, 2); ++x) {
                const std::size_t leaf = word(row + 4 + 4 * x, 4), end = (leaf >> 8) + (leaf & 0xFF) * 16;
                if (end > size) return 0;
                most = std::max(most, end);
            }
        }
    }
    return most;
}

}  // namespace annihilation
