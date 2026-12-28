#include "painter.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace annihilation {
namespace {

constexpr int kCell = 56, kAcross = 16, kDown = 12;  // of the picture of letters, a cell for each
constexpr int kLetterSize = 40, kLeft = 6;           // the size they are drawn at there, and from where in their cell
constexpr float kLongest = 3.0f;                     // units, of a line on the course that is drawn as one
constexpr int kPortraitWide = 168, kPortraitHigh = 108, kPortraitsEach = 2;
constexpr std::size_t kPortraitsMost = 200;
constexpr float kPlainStep = 0.62f;                  // of OpenRAC's own letters

}  // namespace

Painter::Painter(openrac::Mod& mod, Scenery& scenery) : mod_(mod), scenery_(scenery) {
    if (!mod.has_overlay() || !mod.has_overlay_images()) return;
    const std::vector<std::uint8_t> white(2 * 2 * 4, 0xFF);
    white_ = mod.overlay_image_create(2, 2, white.data(), false);
    // A line's edges are soft: seen across, it is clear, full, full and clear.
    std::vector<std::uint8_t> soft(4 * 4 * 4, 0xFF);
    for (int i = 0; i < 4; ++i) soft[static_cast<std::size_t>(i * 4 + 3)] = soft[static_cast<std::size_t>((12 + i) * 4 + 3)] = 0;
    line_ = mod.overlay_image_create(4, 4, soft.data());
    make_letters();
}

void Painter::prepare(const Canvas& canvas) {
    if (!works()) return;
    ++ticks_;
    int made = 0;
    for (const Canvas::Mark& mark : canvas.marks()) {
        if (mark.what != Canvas::What::Picture) continue;
        const auto known = portraits_.find(mark.of);
        if (known != portraits_.end()) {
            known->second.used = ticks_;
            continue;
        }
        if (made++ >= kPortraitsEach) continue;
        // OpenRAC keeps so many pictures of a mod: the one that was not seen for longest goes.
        if (portraits_.size() >= kPortraitsMost) {
            const auto oldest = std::min_element(portraits_.begin(), portraits_.end(), [](const auto& a, const auto& b) { return a.second.used < b.second.used; });
            if (oldest->second.image) mod_.overlay_image_destroy(oldest->second.image);
            portraits_.erase(oldest);
        }
        const Picture picture = scenery_.portrait(mark.of, kPortraitWide, kPortraitHigh);
        const int image = picture ? mod_.overlay_image_create(picture.width, picture.height, picture.rgba.data()) : 0;
        portraits_[mark.of] = {std::max(0, image), ticks_};
    }
}

void Painter::make_letters() {
#ifdef _WIN32
    constexpr int wide = kCell * kAcross, high = kCell * kDown;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = wide;
    info.bmiHeader.biHeight = -high;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    const HDC dc = CreateCompatibleDC(nullptr);
    const HBITMAP bitmap = dc ? CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    if (!bitmap || !bits) {
        if (dc) DeleteDC(dc);
        return;
    }
    const HGDIOBJ before = SelectObject(dc, bitmap);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    for (int bold = 0; bold < 2; ++bold) {
        const HFONT font = CreateFontW(-kLetterSize, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                                       ANTIALIASED_QUALITY, VARIABLE_PITCH | FF_SWISS, L"Bahnschrift");
        const HGDIOBJ old = SelectObject(dc, font);
        for (int i = 0; i < kLetters; ++i) {
            const wchar_t letter = static_cast<wchar_t>(kFirst + i);
            const int cell = bold * kAcross * kDown / 2 + i;
            TextOutW(dc, cell % kAcross * kCell + kLeft, cell / kAcross * kCell, &letter, 1);
            SIZE size{};
            GetTextExtentPoint32W(dc, &letter, 1, &size);
            steps_[bold][static_cast<std::size_t>(i)] = static_cast<float>(size.cx) / kLetterSize;
        }
        SelectObject(dc, old);
        DeleteObject(font);
    }
    GdiFlush();
    // White letters on black: how white it is, is how much of the letter is there.
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(wide) * high * 4, 0xFF);
    const auto* from = static_cast<const std::uint8_t*>(bits);
    for (std::size_t i = 0; i < pixels.size(); i += 4) pixels[i + 3] = from[i + 1];
    letters_ = mod_.overlay_image_create(wide, high, pixels.data());
    SelectObject(dc, before);
    DeleteObject(bitmap);
    DeleteDC(dc);
#endif
}

float Painter::measure(const std::string& text, float size, bool bold) const {
    if (!letters_) return static_cast<float>(text.size()) * size * kPlainStep;
    float wide = 0;
    for (const char c : text) {
        const int letter = static_cast<unsigned char>(c) - kFirst;
        wide += steps_[bold][static_cast<std::size_t>(letter >= 0 && letter < kLetters ? letter : '?' - kFirst)];
    }
    return wide * size;
}

void Painter::look(const openrac_overlay* overlay, const Eye& eye, const float (&origin)[3]) {
    if (overlay->aspect > 0) width_ = kScreenHigh * overlay->aspect;
    // Far off, so that the eye having moved since makes no difference: a tenth of the way to the side and up.
    constexpr float away = 1000.0f, part = 0.1f;
    const auto place = [&](const Vec& way, float& x, float& y) {
        const Vec at = eye.at + way * away;
        const float world[3] = {at.x + origin[0], at.y + origin[1], at.z + origin[2]};
        return overlay->project(overlay->context, world, &x, &y) != 0;
    };
    float x0, y0, x1, y1, x2, y2;
    if (!place(eye.ahead(), x0, y0) || !place(eye.ahead() + eye.right() * part, x1, y1) || !place(eye.ahead() + eye.up() * part, x2, y2)) return;
    if (x1 - x0 < 1.0f || y0 - y2 < 1.0f) return;
    wide_ = part * (kOverlayWide / 2) / (x1 - x0);
    high_ = part * (kOverlayHigh / 2) / (y0 - y2);
}

void Painter::quad(const openrac_overlay* overlay, int image, const float (&xy)[8], const float (&uv)[8], std::uint32_t colour) const {
    float at[8];
    for (int i = 0; i < 8; i += 2) {
        at[i] = xy[i] / width_ * kOverlayWide;
        at[i + 1] = xy[i + 1] / kScreenHigh * kOverlayHigh;
    }
    overlay->image_quad(overlay->context, image, at, uv, colour);
}

void Painter::line(const openrac_overlay* overlay, float x0, float y0, float x1, float y1, float thick, std::uint32_t colour) const {
    const float dx = x1 - x0, dy = y1 - y0, whole = std::sqrt(dx * dx + dy * dy);
    if (whole < 0.01f) return;
    // Half of the picture is the line, the rest its soft edges.
    const float nx = -dy / whole * thick, ny = dx / whole * thick;
    quad(overlay, line_, {x0 - nx, y0 - ny, x1 - nx, y1 - ny, x0 + nx, y0 + ny, x1 + nx, y1 + ny}, {0.5f, 0, 0.5f, 0, 0.5f, 1, 0.5f, 1}, colour);
}

void Painter::world(const openrac_overlay* overlay, const Canvas::Mark& mark, const float (&origin)[3]) const {
    struct Place {
        bool shown;
        float x, y;
    };
    const auto place = [&](float part) {
        const Vec at = mark.from + (mark.to - mark.from) * part;
        const float level[3] = {at.x + origin[0], at.y + origin[1], at.z + origin[2]};
        Place found{};
        found.shown = overlay->project(overlay->context, level, &found.x, &found.y) != 0;
        found.x *= width_ / kOverlayWide;
        found.y *= kScreenHigh / kOverlayHigh;
        return found;
    };
    const int count = std::clamp(static_cast<int>(std::ceil(length(mark.to - mark.from) / kLongest)), 1, 24);
    float from = 0;
    Place before = place(0);
    for (int i = 1; i <= count; ++i) {
        const float to = static_cast<float>(i) / static_cast<float>(count);
        const Place now = place(to);
        Place a = before, b = now;
        if (a.shown != b.shown) {
            // To the edge of the picture.
            float in = a.shown ? from : to, out = a.shown ? to : from;
            for (int step = 0; step < 6; ++step) {
                const float middle = (in + out) / 2;
                (place(middle).shown ? in : out) = middle;
            }
            (a.shown ? b : a) = place(in);
        }
        if (a.shown && b.shown) line(overlay, a.x, a.y, b.x, b.y, mark.size, mark.colour);
        before = now;
        from = to;
    }
}

void Painter::text(const openrac_overlay* overlay, const Canvas::Mark& mark) const {
    if (!letters_) {
        overlay->text(overlay->context, mark.xy[0] / width_ * kOverlayWide, mark.xy[1] / kScreenHigh * kOverlayHigh, mark.size * 0.8f / kScreenHigh * kOverlayHigh, mark.colour,
                      mark.text.c_str());
        return;
    }
    const float scale = mark.size / kLetterSize, side = kCell * scale;
    float x = mark.xy[0] - kLeft * scale;
    const float y = mark.xy[1];
    for (const char c : mark.text) {
        int letter = static_cast<unsigned char>(c) - kFirst;
        if (letter < 0 || letter >= kLetters) letter = '?' - kFirst;
        if (letter > 0) {
            const int cell = mark.bold * kAcross * kDown / 2 + letter;
            const float u = static_cast<float>(cell % kAcross) / kAcross, v = static_cast<float>(cell / kAcross) / kDown, u1 = u + 1.0f / kAcross, v1 = v + 1.0f / kDown;
            quad(overlay, letters_, {x, y, x + side, y, x, y + side, x + side, y + side}, {u, v, u1, v, u, v1, u1, v1}, mark.colour);
        }
        x += steps_[mark.bold][static_cast<std::size_t>(letter)] * mark.size;
    }
}

void Painter::paint(const openrac_overlay* overlay, const Canvas& canvas, const float (&origin)[3]) {
    if (!works() || !openrac::overlay_has_images(overlay)) return;
    if (overlay->aspect > 0) width_ = kScreenHigh * overlay->aspect;
    for (const Canvas::Mark& mark : canvas.marks()) {
        const float(&at)[8] = mark.xy;
        switch (mark.what) {
            case Canvas::What::Fill:
                overlay->rect(overlay->context, at[0] / width_ * kOverlayWide, at[1] / kScreenHigh * kOverlayHigh, at[2] / width_ * kOverlayWide, at[3] / kScreenHigh * kOverlayHigh,
                              mark.colour);
                break;
            case Canvas::What::Quad: quad(overlay, white_, {at[0], at[1], at[2], at[3], at[6], at[7], at[4], at[5]}, {0, 0, 1, 0, 0, 1, 1, 1}, mark.colour); break;
            case Canvas::What::Line: line(overlay, at[0], at[1], at[2], at[3], mark.size, mark.colour); break;
            case Canvas::What::Text: text(overlay, mark); break;
            case Canvas::What::World: world(overlay, mark, origin); break;
            case Canvas::What::Picture:
                if (const auto known = portraits_.find(mark.of); known != portraits_.end() && known->second.image)
                    quad(overlay, known->second.image, {at[0], at[1], at[0] + at[2], at[1], at[0], at[1] + at[3], at[0] + at[2], at[1] + at[3]}, {0, 0, 1, 0, 0, 1, 1, 1}, mark.colour);
                break;
        }
    }
}

}  // namespace annihilation
