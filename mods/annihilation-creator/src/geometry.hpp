// Where things are and what a line of sight meets, in the course's own measure (course.hpp's Spot).
#pragma once

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

#include "builder.hpp"

namespace annihilation {

inline constexpr float kPi = 3.14159265f;

struct Vec {
    float x = 0, y = 0, z = 0;
    Vec operator+(const Vec& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec operator-(const Vec& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec operator*(float by) const { return {x * by, y * by, z * by}; }
};
inline float dot(const Vec& a, const Vec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec cross(const Vec& a, const Vec& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(const Vec& a) { return std::sqrt(dot(a, a)); }
inline Vec at_spot(const Spot& spot) { return {spot.at[0], spot.at[1], spot.at[2]}; }

struct Ray {
    Vec from, along;  // `along` is one long
    Vec at(float far) const { return from + along * far; }
};

// Where the player looks from, and what of the world is on the picture of `width` by kScreenHigh.
inline constexpr float kScreenHigh = 720.0f;
inline constexpr float kOverlayWide = 512.0f, kOverlayHigh = 448.0f;  // OpenRAC's own measure of it
struct Eye {
    Vec at;
    float yaw = 0, pitch = 0;        // radians
    float wide = 0.7f, high = 0.5f;  // how far to the side and up is still seen, one ahead

    Vec ahead() const { return {std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), std::sin(pitch)}; }
    Vec right() const { return {std::sin(yaw), -std::cos(yaw), 0}; }
    Vec up() const { return {-std::cos(yaw) * std::sin(pitch), -std::sin(yaw) * std::sin(pitch), std::cos(pitch)}; }

    Ray through(float x, float y, float width) const {
        const Vec way = ahead() + right() * ((x / width * 2 - 1) * wide) + up() * ((1 - y / kScreenHigh * 2) * high);
        return {at, way * (1.0f / length(way))};
    }
    float depth(const Vec& point) const { return dot(point - at, ahead()); }
    // False for what is behind; it may be off the picture.
    bool shows(const Vec& point, float width, float& x, float& y) const {
        const float far = depth(point);
        if (far < 0.1f) return false;
        x = (dot(point - at, right()) / far / wide + 1) * width / 2;
        y = (1 - dot(point - at, up()) / far / high) * kScreenHigh / 2;
        return true;
    }
};

// A block that is turned about the way up.
struct Box {
    Vec middle;
    Vec half;
    float turn = 0;  // radians

    Vec corner(int i) const {
        const float c = std::cos(turn), s = std::sin(turn), x = i & 1 ? half.x : -half.x, y = i & 2 ? half.y : -half.y;
        return middle + Vec{x * c - y * s, x * s + y * c, i & 4 ? half.z : -half.z};
    }
    float top() const { return middle.z + half.z; }
    float size() const { return half.x * half.y * half.z; }
    // Well within it, not at its side.
    bool holds(const Vec& at) const {
        const float c = std::cos(turn), s = std::sin(turn);
        const Vec d = at - middle;
        return std::fabs(d.x * c + d.y * s) < half.x - 0.05f && std::fabs(d.y * c - d.x * s) < half.y - 0.05f && std::fabs(d.z) < half.z - 0.05f;
    }
};

// The room one of the course's things takes, from what is known of its kind.
Box box_of(const Thing& thing);

// How far along the ray it meets the box; `on_top` when that is its upper side.
inline std::optional<float> meets(const Ray& ray, const Box& box, bool* on_top = nullptr) {
    const float c = std::cos(box.turn), s = std::sin(box.turn);
    const Vec d = ray.from - box.middle;
    const float from[3] = {d.x * c + d.y * s, d.y * c - d.x * s, d.z};
    const float along[3] = {ray.along.x * c + ray.along.y * s, ray.along.y * c - ray.along.x * s, ray.along.z};
    const float half[3] = {box.half.x, box.half.y, box.half.z};
    float in = 0, out = 1.0e9f;
    int side = -1;
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(along[i]) < 1.0e-6f) {
            if (std::fabs(from[i]) > half[i]) return std::nullopt;
            continue;
        }
        float a = (-half[i] - from[i]) / along[i], b = (half[i] - from[i]) / along[i];
        if (a > b) std::swap(a, b);
        if (a > in) {
            in = a;
            side = i;
        }
        out = std::min(out, b);
        if (in > out) return std::nullopt;
    }
    if (side < 0) return std::nullopt;  // from inside it
    if (on_top) *on_top = side == 2 && along[2] < 0;
    return in;
}

// Where it comes through the level at height `z`, if that is before `most`.
inline std::optional<Vec> meets_level(const Ray& ray, float z, float most) {
    if (std::fabs(ray.along.z) < 1.0e-4f) return std::nullopt;
    const float far = (z - ray.from.z) / ray.along.z;
    if (far <= 0 || far > most) return std::nullopt;
    return ray.at(far);
}

// How far along a line, from `on` and one `along` it, is nearest to the ray.
inline float nearest_along(const Ray& ray, const Vec& on, const Vec& along) {
    const Vec between = ray.from - on;
    const float b = dot(ray.along, along), rest = 1 - b * b;
    return rest < 1.0e-4f ? 0.0f : (dot(along, between) - b * dot(ray.along, between)) / rest;
}

}  // namespace annihilation
