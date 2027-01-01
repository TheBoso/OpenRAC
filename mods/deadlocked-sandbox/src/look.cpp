#include "look.hpp"

#include <algorithm>

namespace sandbox::look {
namespace {

// Three corners.
void corner(Slate& slate, float x0, float y0, float x1, float y1, float x2, float y2, std::uint32_t colour) { slate.quad(x0, y0, x1, y1, x2, y2, x2, y2, colour); }

// The red in the upper left corner, and the same turned about in the lower right one: `way` is 1 or -1.
void bracket(Slate& slate, float x, float y, float w, float h, float way, float size) {
    const auto quad = [&](float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, std::uint32_t colour) {
        slate.quad(x + x0 * size * way, y + y0 * size * way, x + x1 * size * way, y + y1 * size * way, x + x2 * size * way, y + y2 * size * way, x + x3 * size * way, y + y3 * size * way, colour);
    };
    const float across = std::min(118.0f, w * 0.3f / size), down = std::min(118.0f, h * 0.35f / size), far = w * 0.84f / size, low = h * 0.62f / size;
    // Along the top: the thick part, where it gets thin, and the line on from there.
    quad(-13, -17, 32, -17, -18, -12, 38, -12, kTrace);
    quad(-18, -12, 78, -12, -18, -7, 83, -7, kTrace);
    quad(83, -13, across, -13, 84, -12, across, -12, kSpark);
    quad(across, -13, across + 9, -6, across - 1, -12, across + 8, -5, kSpark);
    quad(across + 8, -6, far, -6, across + 8, -5, far, -5, kSpark);
    // Down the side.
    quad(-18, -12, -7, -12, -18, 32, -7, 38, kTrace);
    quad(-18, 32, -7, 32, -13, 38, -7, 38, kTrace);
    quad(-13, 38, -7, 38, -13, 78, -7, 84, kTrace);
    quad(-14, down, -13, down, -14, down + 24, -13, down + 24, kSpark);
    quad(-14, down + 24, -13, down + 24, -9, down + 33, -8, down + 32, kSpark);
    quad(-9, down + 32, -8, down + 32, -9, low, -8, low, kSpark);
    // The two bolts of steel in it, on black.
    quad(-10, -9, 3, -9, -10, 4, 3, 4, kShade);
    quad(-8.5f, -2, -8.5f, -2, -8.5f, 3, -1, 3, kSteel);
    quad(-4, -7.5f, 2, -7.5f, 2, -0.5f, 2, -0.5f, kSteel);
}

}  // namespace

void window(Slate& slate, float x, float y, float w, float h, bool small) {
    const float size = small ? 0.62f : 1.0f, r = x + w, b = y + h, c = 12.0f * size;
    bracket(slate, x, y, w, h, 1, size);
    bracket(slate, r, b, w, h, -1, size);
    // The black that the steel lies on, its corners off at the two brackets.
    slate.quad(x + c, y, r, y, x, y + c, r, y + c, kSteelDark);
    slate.fill(x, y + c, w, h - 2 * c, kSteelDark);
    slate.quad(x, b - c, r, b - c, x, b, r - c, b, kSteelDark);
    const float wide = small ? 2.5f : 4.0f, in = kSteelWide - 2;
    slate.fill(x + c, y, w - c - 4, wide, kSteel);
    slate.fill(x, y + c, wide, h - c - 4, kSteel);
    slate.fill(x + 4, b - wide, w - c - 4, wide, kSteel);
    slate.fill(r - wide, y + 4, wide, h - c - 4, kSteel);
    slate.quad(x + c, y, x + c + wide, y + wide, x, y + c, x + wide, y + c + wide, kLine);
    slate.quad(r - wide, b - c - wide, r, b - c, r - c - wide, b - wide, r - c, b, kLine);
    for (const float line : {y + in, b - in - 2}) slate.fill(x + in, line, w - 2 * in, 2, kLine);
    for (const float line : {x + in, r - in - 2}) slate.fill(line, y + in, 2, h - 2 * in, kLine);
    slate.fade(x + kSteelWide, y + kSteelWide, w - 2 * kSteelWide, h - 2 * kSteelWide, small ? 0x454545FF : 0x1C1C1CF4, small ? 0x262626FF : 0x121212F4);
}

void bar(Slate& slate, float x, float y, float w, float h) {
    slate.fade(x, y, w, h, kBar, kBarLow);
    slate.fill(x, y, w, 1, 0x8A2022FF);
    slate.fill(x, y + h - 1, w, 1, kShade);
}

void cell(Slate& slate, float x, float y, float w, float h) {
    slate.fade(x, y, w, h, kCell, kCellLow);
    slate.fill(x, y, w, 1, kLine);
    slate.fill(x, y, 1, h, 0x484848FF);
    slate.fill(x, y + h - 1, w, 1, kShade);
    slate.fill(x + w - 1, y, 1, h, kShade);
}

void current(Slate& slate, float x, float y, float w, float h) {
    slate.fade(x, y, w, h, 0x7A1719F8, 0x561012F8);
    slate.fill(x, y, w, 1, 0xA83034FF);
    slate.fill(x, y + h - 1, w, 1, kShade);
}

void cursor(Slate& slate, float x, float y, float w, float h) {
    constexpr float line = 2.0f;
    const float tick = std::min(7.0f, h * 0.3f);
    slate.fade(x, y, w, h, kRed, kRedLow);
    slate.fill(x, y, w, line, kBright);
    slate.fill(x, y + h - line, w, line, kBright);
    slate.fill(x, y + line, line, h - 2 * line, kBright);
    slate.fill(x + w - line, y + line, line, h - 2 * line, kBright);
    const float l = x + line + 1, t = y + line + 1, r = x + w - line - 1, b = y + h - line - 1;
    corner(slate, l, t, l + tick, t, l, t + tick, 0xD8D8D8FF);
    corner(slate, r, b - tick, r, b, r - tick, b, 0xD8D8D8FF);
}

void gauge(Slate& slate, float x, float y, float w, float h, float part, bool here) {
    constexpr int bands = 14;
    const std::uint32_t edge = here ? kBright : kSteel;
    const float wide = (w - 4) * std::clamp(part, 0.0f, 1.0f);
    slate.fill(x, y, w, h, edge);
    slate.fill(x + 1.5f, y + 1.5f, w - 3, h - 3, 0x1E1E1EFF);
    for (int i = 0; i < bands; ++i) {
        // Redder to the right, as far as there is any.
        const float from = (w - 4) * static_cast<float>(i) / bands, to = std::min(wide, (w - 4) * static_cast<float>(i + 1) / bands);
        if (to <= from) break;
        const auto red = static_cast<std::uint32_t>(0x3A + (0xA0 - 0x3A) * i / (bands - 1)), rest = static_cast<std::uint32_t>(0x06 + 0x16 * i / (bands - 1));
        slate.fill(x + 2 + from, y + 2, to - from, h - 4, red << 24 | rest << 16 | rest << 8 | 0xFF);
    }
    // Where it is at: nothing is seen of it otherwise when there is nothing in it.
    slate.fill(x + 2 + std::max(0.0f, wide - 2), y + 2, 2, h - 4, edge);
}

std::string capitals(std::string text) {
    for (char& c : text)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    return text;
}

}  // namespace sandbox::look
