// The colours of the panels, 0xRRGGBBAA: the amber of the game's own menus on near black. And the keys, by
// their HID usage (openrac/keys.h).
#pragma once

#include <cstdint>

namespace annihilation::look {

inline constexpr std::uint32_t kPanel = 0x0D1016EB, kHead = 0x1B212BF5, kField = 0x05070BFF, kFieldOver = 0x141A24FF, kEdge = 0x3B4452FF,
                               kButton = 0x232B37FF, kButtonOver = 0x344052FF, kStrong = 0xDE9922FF, kStrongOver = 0xFFB53AFF, kOnStrong = 0x140E02FF;
inline constexpr std::uint32_t kText = 0xEDE3D0FF, kDim = 0x98A0ACFF, kOff = 0x5B6370FF, kAmber = 0xFFCC66FF, kFriend = 0x6FC3FFFF, kEnemy = 0xFF8A70FF,
                               kLine = 0xDE992240, kLineOver = 0xFFFFFF14;
inline constexpr std::uint32_t kGrid = 0x9FD0FF00, kHover = 0xFFFFFFB0, kChosen = 0xFFB53AFF, kAlso = 0xDE9922B0, kWay = 0x4FE0D0C0, kNotices = 0xFFCC6690,
                               kRoams = 0x7CE38BB0, kAreaFill = 0xFFB53A22, kRing = 0xFFD54AFF, kBright = 0xFFFFFFFF;
inline constexpr std::uint32_t kAxes[3] = {0xF2555AFF, 0x6CD35CFF, 0x4C9BFFFF};

}  // namespace annihilation::look

namespace annihilation::key {

inline constexpr int kA = 0x04, kB = 0x05, kC = 0x06, kD = 0x07, kE = 0x08, kF = 0x09, kG = 0x0A, kH = 0x0B, kQ = 0x14, kR = 0x15, kS = 0x16, kV = 0x19, kW = 0x1A,
                     kX = 0x1B, kY = 0x1C, kZ = 0x1D, kOne = 0x1E, kEnter = 0x28, kEscape = 0x29, kBackspace = 0x2A, kTab = 0x2B, kPageUp = 0x4B,
                     kDelete = 0x4C, kPageDown = 0x4E, kRight = 0x4F, kLeft = 0x50, kDown = 0x51, kUp = 0x52, kCtrl = 0xE0, kShift = 0xE1, kAlt = 0xE2,
                     kRightCtrl = 0xE4, kRightShift = 0xE5, kRightAlt = 0xE6;

}  // namespace annihilation::key
