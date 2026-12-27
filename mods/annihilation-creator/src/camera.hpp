// The game's camera where the mod wants it.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <openrac/mod.hpp>

namespace annihilation {

// Puts it at `eye`, looking along `yaw` and `pitch`, in radians. False when this OpenRAC cannot.
inline bool set_camera(openrac::Mod& mod, const float (&eye)[3], float yaw, float pitch) {
    openrac_camera camera{};
    const float c = std::cos(yaw), s = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
    const float forward[3] = {c * cp, s * cp, sp}, left[3] = {-s, c, 0}, up[3] = {-c * sp, -s * sp, cp};
    std::copy(eye, eye + 3, camera.eye);
    std::copy(forward, forward + 3, camera.forward);
    std::copy(left, left + 3, camera.left);
    std::copy(up, up + 3, camera.up);
    return mod.camera_set(camera);
}

// A stick's byte as -1 to 1, 0 about its middle.
inline float stick_value(std::uint8_t byte) {
    constexpr float dead = 0.25f;
    const float v = (static_cast<float>(byte) - 127.5f) / 127.5f, size = std::fabs(v);
    return size < dead ? 0.0f : std::copysign((size - dead) / (1.0f - dead), v);
}

}  // namespace annihilation
