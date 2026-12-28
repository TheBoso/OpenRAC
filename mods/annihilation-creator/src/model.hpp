// The levels' models: a glTF binary file read, as OpenRAC makes them of the player's disc, and one written.
// Nothing of the game or of OpenRAC in here.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

#include "geometry.hpp"
#include "json.hpp"

namespace annihilation {

struct Glb {
    json::Value head;
    std::vector<std::uint8_t> data;
};

struct Mesh {
    struct Part {
        std::size_t first = 0, count = 0;   // of its indices
        std::filesystem::path picture;
        bool holes = false;                 // where its picture is clear, there is nothing
        bool opaque = false;                // whatever its picture says of it
        bool clamps[2] = {};                // the picture ends at its edge, and is not there again beside it
        bool alike(const Part& o) const { return picture == o.picture && holes == o.holes && opaque == o.opaque && clamps[0] == o.clamps[0] && clamps[1] == o.clamps[1]; }
    };
    std::vector<Vec> corners, ways;
    std::vector<std::array<float, 2>> places;  // on its picture
    // The light its level's makers put on each corner, 1 for the picture as it is; none when the file has
    // none. `slots`: which of the colours of the one that stands there a corner has, -1 for none.
    std::vector<std::array<float, 3>> lights;
    std::vector<int> slots;
    std::vector<std::uint32_t> indices;
    std::vector<Part> parts;
};

// What these throw for a file that is not what it should be, besides json::Error.
struct Broken {};

const json::Value& in(const json::Value& value, const char* key);
const json::Value& in(const json::Value& list, std::size_t i);
std::size_t count_of(const json::Value& value);
std::uint32_t word(const std::uint8_t* at);

// None for a file that is not one; `all`: with its numbers, not only what it says of them.
std::optional<Glb> open_glb(const std::filesystem::path& file, bool all);
// The numbers of one of the file's lists, `each` of them at a time: every one is four bytes.
const std::uint8_t* list_of(const Glb& glb, const json::Value& which, std::size_t each, std::int64_t type, std::size_t& count);
// Between what mesh `which` of the file is; false when it has nothing.
bool bounds_of(const Glb& glb, std::size_t which, Vec& least, Vec& most);
// Mesh `which` of the file, whose pictures are named from `folder`. Whatever is wrong with it, it is none.
std::optional<Mesh> mesh_of(const Glb& glb, std::size_t which, const std::filesystem::path& folder);
// False when it cannot be written.
bool write_mesh(const std::filesystem::path& file, const Mesh& mesh);

}  // namespace annihilation
