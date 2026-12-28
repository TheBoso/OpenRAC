#include "guide.hpp"

#include <algorithm>
#include <cmath>

namespace annihilation {
namespace {

constexpr float kSize = 11.0f, kRim = 3.0f;      // of the mark, and the dark round it
constexpr float kFromEdge = 46.0f;               // where it stays when what it shows is not on the picture
constexpr float kLift = 26.0f;                   // over what it shows
constexpr std::uint32_t kDark = 0x0B0F14C0;

void diamond(Canvas& canvas, float x, float y, float size, std::uint32_t colour) { canvas.quad(x, y - size, x + size, y, x, y + size, x - size, y, colour); }

}  // namespace

void draw_guide(Canvas& canvas, const openrac_overlay* overlay, const openrac_camera& camera, const Vec& at, float width, std::uint32_t colour) {
    const float world[3] = {at.x, at.y, at.z};
    float x = 0, y = 0;
    if (overlay->project(overlay->context, world, &x, &y)) {
        x *= width / kOverlayWide;
        y = y * kScreenHigh / kOverlayHigh - kLift;
        if (x > kFromEdge && x < width - kFromEdge && y > kFromEdge && y < kScreenHigh - kFromEdge) {
            diamond(canvas, x, y, kSize + kRim, kDark);
            diamond(canvas, x, y, kSize, colour);
            return;
        }
    }
    // Which way it is from the middle: behind the camera is down.
    const float d[3] = {at.x - camera.eye[0], at.y - camera.eye[1], at.z - camera.eye[2]};
    const auto along = [&d](const float (&way)[3]) { return d[0] * way[0] + d[1] * way[1] + d[2] * way[2]; };
    const float ahead = along(camera.forward);
    float right = -along(camera.left), down = -along(camera.up);
    if (ahead < 0) down = std::fabs(down) - ahead;
    const float whole = std::hypot(right, down);
    if (whole < 0.001f) return;
    right /= whole;
    down /= whole;
    const float half = width / 2 - kFromEdge, high = kScreenHigh / 2 - kFromEdge;
    const float out = std::min(half / std::max(std::fabs(right), 0.001f), high / std::max(std::fabs(down), 0.001f));
    x = width / 2 + right * out;
    y = kScreenHigh / 2 + down * out;
    // An arrow that way.
    const auto arrow = [&](float size, std::uint32_t with) {
        const float tip = size * 1.3f, back = size * 0.8f;
        canvas.quad(x + right * tip, y + down * tip, x - right * back - down * size, y - down * back + right * size, x - right * back * 0.4f, y - down * back * 0.4f,
                    x - right * back + down * size, y - down * back - right * size, with);
    };
    arrow(kSize + kRim, kDark);
    arrow(kSize, colour);
}

}  // namespace annihilation
