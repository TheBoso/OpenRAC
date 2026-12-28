#include "brush.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace sandbox {
namespace {

using annihilation::kOverlayHigh;
using annihilation::kOverlayWide;
using annihilation::kScreenHigh;
using annihilation::Vec;

constexpr std::size_t kRam = std::size_t{32} << 20;     // the console's memory
constexpr std::uint32_t kShadow = 0x00000000;
constexpr float kShadowOff = 1.6f;                      // as the game's own letters have it
constexpr int kBands = 12;                              // of a fill that fades from one colour to another
constexpr int kRingParts = 40;

std::uint32_t mix(std::uint32_t a, std::uint32_t b, float part) {
    std::uint32_t out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        const float from = static_cast<float>(a >> shift & 0xFF), to = static_cast<float>(b >> shift & 0xFF);
        out |= static_cast<std::uint32_t>(std::lround(from + (to - from) * part)) << shift;
    }
    return out;
}

}  // namespace

Brush::Brush(openrac::Mod& mod) : mod_(mod) {
    if (!mod.has_overlay() || !mod.has_overlay_images()) return;
    const std::vector<std::uint8_t> white(2 * 2 * 4, 0xFF);
    white_ = mod.overlay_image_create(2, 2, white.data(), false);
    // A line's edges are soft: seen across, it is clear, full, full and clear.
    std::vector<std::uint8_t> soft(4 * 4 * 4, 0xFF);
    for (std::size_t i = 0; i < 4; ++i) soft[i * 4 + 3] = soft[(12 + i) * 4 + 3] = 0;
    soft_ = mod.overlay_image_create(4, 4, soft.data());
}

void Brush::learn() {
    if (letters_.any() || !works() || !letters_.read(mod_.memory().base(), kRam)) return;
    const annihilation::Picture& sheet = letters_.picture();
    sheet_ = mod_.overlay_image_create(sheet.width, sheet.height, sheet.rgba.data());
}

void Brush::look(const openrac_overlay* overlay, const annihilation::Eye& eye) {
    if (overlay->aspect > 0) width_ = kScreenHigh * overlay->aspect;
    // Far off, so that the eye having moved since makes no difference: a tenth of the way to the side and up.
    constexpr float away = 1000.0f, part = 0.1f;
    const auto place = [&](const Vec& way, float& x, float& y) {
        const Vec at = eye.at + way * away;
        const float world[3] = {at.x, at.y, at.z};
        return overlay->project(overlay->context, world, &x, &y) != 0;
    };
    float x0, y0, x1, y1, x2, y2;
    if (!place(eye.ahead(), x0, y0) || !place(eye.ahead() + eye.right() * part, x1, y1) || !place(eye.ahead() + eye.up() * part, x2, y2)) return;
    if (x1 - x0 < 1.0f || y0 - y2 < 1.0f) return;
    wide_ = part * (kOverlayWide / 2) / (x1 - x0);
    high_ = part * (kOverlayHigh / 2) / (y0 - y2);
}

void Brush::quad(const openrac_overlay* overlay, int image, const float (&xy)[8], const float (&uv)[8], std::uint32_t colour) const {
    float at[8];
    for (int i = 0; i < 8; i += 2) {
        at[i] = xy[i] / width_ * kOverlayWide;
        at[i + 1] = xy[i + 1] / kScreenHigh * kOverlayHigh;
    }
    overlay->image_quad(overlay->context, image, at, uv, colour);
}

// Upright, and only as much of it as is within the mark's limits.
void Brush::block(const openrac_overlay* overlay, int image, const Slate::Mark& mark, float x, float y, float w, float h, float u0, float v0, float u1, float v1, std::uint32_t colour) const {
    if (h <= 0 || w <= 0 || y + h <= mark.top || y >= mark.foot) return;
    const float a = std::max(0.0f, (mark.top - y) / h), b = std::min(1.0f, (mark.foot - y) / h);
    const float top = y + h * a, foot = y + h * b, from = v0 + (v1 - v0) * a, to = v0 + (v1 - v0) * b;
    quad(overlay, image, {x, top, x + w, top, x, foot, x + w, foot}, {u0, from, u1, from, u0, to, u1, to}, colour);
}

void Brush::ring(const openrac_overlay* overlay, const Slate::Mark& mark) const {
    // Round what is in the ball, upright to the eye: from its middle and how big it is there.
    float x0, y0, x1, y1;
    const float at[3] = {mark.at.x, mark.at.y, mark.at.z}, up[3] = {mark.at.x, mark.at.y, mark.at.z + mark.size};
    if (!overlay->project(overlay->context, at, &x0, &y0) || !overlay->project(overlay->context, up, &x1, &y1)) return;
    x0 *= width_ / kOverlayWide;
    x1 *= width_ / kOverlayWide;
    y0 *= kScreenHigh / kOverlayHigh;
    y1 *= kScreenHigh / kOverlayHigh;
    const float size = std::clamp(std::hypot(x1 - x0, y1 - y0) * 1.05f, 10.0f, 600.0f), thick = 3.0f;
    for (int i = 0; i < kRingParts; ++i) {
        // Four corners of it, with gaps between.
        if (i % 10 >= 6) continue;
        const float a = (static_cast<float>(i) + 2.0f) * 6.2831853f / kRingParts, b = (static_cast<float>(i) + 3.05f) * 6.2831853f / kRingParts, in = size - thick, out = size + thick;
        quad(overlay, soft_, {x0 + std::cos(a) * in, y0 + std::sin(a) * in, x0 + std::cos(b) * in, y0 + std::sin(b) * in, x0 + std::cos(a) * out, y0 + std::sin(a) * out, x0 + std::cos(b) * out, y0 + std::sin(b) * out},
             {0.5f, 0, 0.5f, 0, 0.5f, 1, 0.5f, 1}, mark.colour);
    }
}

void Brush::paint(const openrac_overlay* overlay, const Slate& slate, const Portraits& portraits) {
    if (!works() || !openrac::overlay_has_images(overlay)) return;
    if (overlay->aspect > 0) width_ = kScreenHigh * overlay->aspect;
    for (const Slate::Mark& mark : slate.marks()) {
        const float(&at)[8] = mark.xy;
        switch (mark.what) {
            case Slate::What::Fill:
                if (mark.colour == mark.under) {
                    block(overlay, white_, mark, at[0], at[1], at[2], at[3], 0, 0, 1, 1, mark.colour);
                    break;
                }
                for (int i = 0; i < kBands; ++i) {
                    const float part = static_cast<float>(i) / kBands;
                    block(overlay, white_, mark, at[0], at[1] + at[3] * part, at[2], at[3] / kBands, 0, 0, 1, 1, mix(mark.colour, mark.under, part + 0.5f / kBands));
                }
                break;
            case Slate::What::Quad: quad(overlay, white_, at, {0, 0, 1, 0, 0, 1, 1, 1}, mark.colour); break;
            case Slate::What::Icon:
                if (const int image = portraits.image(mark.text)) block(overlay, image, mark, at[0], at[1], at[2], at[3], 0, 0, 1, 1, mark.colour);
                break;
            case Slate::What::Ring: ring(overlay, mark); break;
            case Slate::What::Text:
                if (!sheet_) {
                    if (at[1] >= mark.top && at[1] + letters_.height(mark.size, mark.face) <= mark.foot)
                        overlay->text(overlay->context, at[0] / width_ * kOverlayWide, at[1] / kScreenHigh * kOverlayHigh, 16.0f * mark.size / kScreenHigh * kOverlayHigh, mark.colour, mark.text.c_str());
                    break;
                }
                for (const bool shadow : {true, false}) {
                    const float off = shadow ? kShadowOff : 0.0f;
                    const std::uint32_t colour = shadow ? kShadow | (mark.colour & 0xFF) * 3 / 4 : mark.colour;
                    letters_.set(mark.text, mark.size, mark.face, [&](const Letters::Letter& letter, float x) {
                        block(overlay, sheet_, mark, at[0] + x + off, at[1] + letter.down * mark.size + off, letter.wide * mark.size, letter.high * mark.size, letter.u0, letter.v0, letter.u1, letter.v1, colour);
                    });
                }
                break;
        }
    }
}

}  // namespace sandbox
