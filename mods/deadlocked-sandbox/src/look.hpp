// The look of Deadlocked's own pages, out of plain shapes: a window of steel with red round it, bars of red, panels of
// dark glass, and the white frame with two corners filled that is on whatever is pointed at.
#pragma once

#include <cstdint>
#include <string>

#include "slate.hpp"

namespace sandbox::look {

inline constexpr std::uint32_t kText = 0xA8A8A8FF, kDim = 0x767676FF, kBright = 0xF0F0F0FF;
inline constexpr std::uint32_t kSteel = 0x8A8A8AFF, kSteelDark = 0x2C2C2CFF, kLine = 0x565656FF, kShade = 0x0A0A0AFF;
inline constexpr std::uint32_t kGlass = 0x2A2A2AEC, kGlassLow = 0x1A1A1AEC, kCell = 0x303030E8, kCellLow = 0x1E1E1EE8;
inline constexpr std::uint32_t kTrace = 0x5C100CFF, kSpark = 0xB01010FF, kBar = 0x6A1214F4, kBarLow = 0x420708F4, kRed = 0x4A1012F8, kRedLow = 0x8C1C20F8;
inline constexpr std::uint32_t kCalm = 0xF2B03CFF;       // what is his, or where he is: the orange of its visors and medals

inline constexpr float kSteelWide = 9.0f;                // of a window's frame

// A window, with what is in it from kSteelWide on. `small`: one that lies over another.
void window(Slate& slate, float x, float y, float w, float h, bool small = false);
void bar(Slate& slate, float x, float y, float w, float h);                                  // over and under a page
void cell(Slate& slate, float x, float y, float w, float h);                                 // a field with nothing chosen
void current(Slate& slate, float x, float y, float w, float h);                              // the one that is shown
void cursor(Slate& slate, float x, float y, float w, float h);                               // the one that is pointed at
void gauge(Slate& slate, float x, float y, float w, float h, float part, bool here);         // as its volumes are
std::string capitals(std::string text);

}  // namespace sandbox::look
