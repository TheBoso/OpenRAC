#include "field.hpp"

#include "grid.hpp"

namespace sandbox {
namespace {

constexpr float kTile = 8.0f;                     // units: one is a good step for a big creature
constexpr int kTiles = static_cast<int>(kFieldHalf / kTile);
constexpr int kBold = 5;                          // every so many tiles a line, to see how far things are
constexpr float kLine = 0.25f, kLineUp = 0.02f;
constexpr std::uint8_t kPlain = 0x0F;             // what most of Deadlocked's ground is: 0x10 on it is for some of the tests only
using Colour = std::array<float, 3>;
constexpr Colour kLight{0.46f, 0.50f, 0.54f}, kDark{0.38f, 0.42f, 0.46f}, kLines{0.85f, 0.55f, 0.20f}, kWalls{0.30f, 0.34f, 0.40f};

void quad(Mesh& mesh, const Vec& a, const Vec& b, const Vec& c, const Vec& d, const Colour& colour) {
    const auto first = static_cast<std::uint32_t>(mesh.corners.size());
    const Vec out = cross(b - a, d - a), way = out * (1.0f / length(out));
    for (const Vec& each : {a, b, c, d}) {
        mesh.corners.push_back(each);
        mesh.ways.push_back(way);
        mesh.places.push_back({0, 0});
        mesh.lights.push_back(colour);
    }
    for (const std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) mesh.indices.push_back(first + i);
}

// The four walls, each from where it is seen.
template <class Fn>
void walls(Fn&& take) {
    constexpr float h = kFieldHalf, up = kFieldWall;
    take(Vec{-h, h, 0}, Vec{h, h, 0}, Vec{h, h, up}, Vec{-h, h, up});
    take(Vec{h, -h, 0}, Vec{-h, -h, 0}, Vec{-h, -h, up}, Vec{h, -h, up});
    take(Vec{h, h, 0}, Vec{h, -h, 0}, Vec{h, -h, up}, Vec{h, h, up});
    take(Vec{-h, -h, 0}, Vec{-h, h, 0}, Vec{-h, h, up}, Vec{-h, -h, up});
}

}  // namespace

Mesh field_mesh() {
    Mesh mesh;
    for (int y = -kTiles; y < kTiles; ++y)
        for (int x = -kTiles; x < kTiles; ++x) {
            const float l = static_cast<float>(x) * kTile, n = static_cast<float>(y) * kTile;
            quad(mesh, {l, n, 0}, {l + kTile, n, 0}, {l + kTile, n + kTile, 0}, {l, n + kTile, 0}, (x + y) % 2 ? kDark : kLight);
        }
    // A tile long each: what is very long and thin is not coloured evenly.
    for (int i = -kTiles; i <= kTiles; i += kBold)
        for (int k = -kTiles; k < kTiles; ++k) {
            const float at = static_cast<float>(i) * kTile, from = static_cast<float>(k) * kTile, to = from + kTile, w = kLine / 2;
            quad(mesh, {at - w, from, kLineUp}, {at + w, from, kLineUp}, {at + w, to, kLineUp}, {at - w, to, kLineUp}, kLines);
            quad(mesh, {from, at - w, kLineUp}, {to, at - w, kLineUp}, {to, at + w, kLineUp}, {from, at + w, kLineUp}, kLines);
        }
    walls([&mesh](const Vec& a, const Vec& b, const Vec& c, const Vec& d) { quad(mesh, a, b, c, d, kWalls); });
    Mesh::Part part;
    part.count = mesh.indices.size();
    part.opaque = true;
    mesh.parts.push_back(part);
    return mesh;
}

std::vector<std::uint8_t> field_ground(const Vec& middle) {
    Grid grid;
    const auto add = [&](const Vec& a, const Vec& b, const Vec& c, const Vec& d) {
        grid.add(middle + a, middle + b, middle + c, kPlain);
        grid.add(middle + a, middle + c, middle + d, kPlain);
    };
    constexpr float h = kFieldHalf;
    // In squares, so that the faces are alike everywhere.
    for (float y = -h; y < h; y += kTile)
        for (float x = -h; x < h; x += kTile) add({x, y, 0}, {x + kTile, y, 0}, {x + kTile, y + kTile, 0}, {x, y + kTile, 0});
    walls(add);
    return grid.bytes();
}

}  // namespace sandbox
