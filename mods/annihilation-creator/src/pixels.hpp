// Pictures: a PNG read, as the levels' textures are, and nothing of the game or of OpenRAC in here.
#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace annihilation {

struct Picture {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;  // the top row first
    explicit operator bool() const { return width > 0; }
};

// None for a file that is no PNG, or is of a sort the levels do not have: other than eight bits, or laced.
Picture read_png(const std::filesystem::path& file);

}  // namespace annihilation
