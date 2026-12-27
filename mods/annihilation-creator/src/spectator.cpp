#include "spectator.hpp"

#include <algorithm>
#include <cmath>

namespace annihilation {
namespace {

constexpr float kTurnRate = 0.045f, kDriftRate = 0.0025f;  // radians a tick
constexpr float kFlyRate = 0.45f, kRiseRate = 0.3f;        // units a tick
constexpr float kZoomRate = 0.02f, kZoomLeast = 0.35f, kZoomMost = 1.8f;
constexpr float kLowest = -1.45f, kHighest = 0.6f;         // of its pitch, down below 0
constexpr float kStart = -0.55f;
constexpr float kNear = 10.0f, kFar = 22.0f;               // from the fight
constexpr float kEase = 0.04f, kFollowEase = 0.12f;
constexpr float kFloorOver = 0.6f, kCeiling = 45.0f, kAcross = 48.0f;  // of where it may be, from the arena's middle
constexpr int kDriftAfter = 5 * 60, kHintTicks = 14 * 60;
constexpr float kEar = 8.0f;                               // from what it looks at to where it is heard, at most
constexpr float kDead = 0.25f;
constexpr float kMouse = 0.0025f;                          // radians a pixel

float stick(std::uint8_t byte) {
    const float v = (static_cast<float>(byte) - 127.5f) / 127.5f, size = std::fabs(v);
    return size < kDead ? 0.0f : std::copysign((size - kDead) / (1.0f - kDead), v);
}

}  // namespace

void Spectator::begin(const float (&centre)[3]) {
    if (on_) return;
    on_ = true;
    view_ = View::Fight;
    std::copy(centre, centre + 3, centre_);
    std::copy(centre, centre + 3, target_);
    target_[2] += 1.5f;
    yaw_ = 0.6f;
    pitch_ = kStart;
    away_ = kFar;
    zoom_ = 1.0f;
    held_ = pressed_ = ~0u;
    pressed_ = 0;
    held_circle_ = 0;
    idle_ = kDriftAfter;
    shown_ = 0;
    followed_ = -1;
    name_.clear();
}

void Spectator::end() {
    if (on_) mod_.camera_release();
    on_ = false;
    held_circle_ = 0;
}

void Spectator::pad(std::uint8_t* report, int size) {
    if (size < 6) return;
    const std::uint32_t down = static_cast<std::uint16_t>(~(report[0] | report[1] << 8));
    pressed_ |= down & ~held_;
    held_ = down;
    for (int i = 0; i < 2; ++i) {
        right_[i] = stick(report[2 + i]);
        left_[i] = stick(report[4 + i]);
    }
    const auto kept = static_cast<std::uint8_t>(~OPENRAC_PAD_START & 0xFF);
    report[0] |= kept;
    report[1] = 0xFF;
    for (int i = 2; i < size; ++i) report[i] = i < 6 ? 0x80 : 0;
}

bool Spectator::tick(const std::vector<Seen>& fighters) {
    if (!on_) return false;
    ++shown_;
    held_circle_ = (held_ & OPENRAC_PAD_CIRCLE) ? held_circle_ + 1 : 0;
    float turn = right_[0] * kTurnRate, tilt = -right_[1] * kTurnRate;
    if (mod_.has_input()) {
        const auto input = mod_.input();
        if (input.focused() && input.captured() && !input.overlay()) {
            turn += input.mouse_dx() * kMouse;
            tilt -= input.mouse_dy() * kMouse;
        }
    }
    const bool moved = turn != 0.0f || tilt != 0.0f || left_[0] != 0.0f || left_[1] != 0.0f;
    idle_ = moved ? 0 : idle_ + 1;
    if (pressed_ & OPENRAC_PAD_TRIANGLE) {
        view_ = view_ == View::Free ? View::Fight : View::Free;
        zoom_ = 1.0f;
        shown_ = 0;
    }
    if (view_ != View::Free && (pressed_ & (OPENRAC_PAD_L1 | OPENRAC_PAD_R1)) && !fighters.empty()) {
        // From one to the next, by their places in the list; past either end it is the whole fight again.
        const int count = static_cast<int>(fighters.size());
        int at = -1;
        for (int i = 0; i < count; ++i)
            if (view_ == View::Fighter && fighters[static_cast<std::size_t>(i)].slot == followed_) at = i;
        at += (pressed_ & OPENRAC_PAD_R1) ? 1 : -1;
        if (at == -2) at = count - 1;
        view_ = at < 0 || at >= count ? View::Fight : View::Fighter;
        followed_ = view_ == View::Fighter ? fighters[static_cast<std::size_t>(at)].slot : -1;
        zoom_ = 1.0f;
        shown_ = 0;
    }
    pressed_ = 0;
    yaw_ = std::remainder(yaw_ - turn, 6.2831853f);
    pitch_ = std::clamp(pitch_ + tilt, kLowest, kHighest);
    if (view_ == View::Free) fly();
    else look(fighters);
    return put();
}

// Round what there is to see, turning by itself while nobody does.
void Spectator::look(const std::vector<Seen>& fighters) {
    const Seen* one = nullptr;
    for (const Seen& each : fighters)
        if (view_ == View::Fighter && each.slot == followed_) one = &each;
    if (!one) view_ = View::Fight;
    name_ = one ? one->name : "";
    float middle[3] = {centre_[0], centre_[1], centre_[2] + 1.5f}, reach = kNear;
    if (one) {
        for (int i = 0; i < 3; ++i) middle[i] = one->at[i] + (i == 2 ? one->size * 0.5f : 0.0f);
        reach = std::clamp(5.0f + one->size * 2.0f, 6.0f, 18.0f);
    } else if (!fighters.empty()) {
        for (float& each : middle) each = 0;
        for (const Seen& each : fighters)
            for (int i = 0; i < 3; ++i) middle[i] += each.at[i] / static_cast<float>(fighters.size());
        middle[2] += 1.0f;
        float widest = 0;
        for (const Seen& each : fighters) widest = std::max(widest, std::hypot(each.at[0] - middle[0], each.at[1] - middle[1]));
        reach = std::clamp(5.0f + widest * 1.1f, kNear, kFar);
    }
    zoom_ = std::clamp(zoom_ + left_[1] * kZoomRate, kZoomLeast, kZoomMost);
    yaw_ -= left_[0] * kTurnRate;
    if (idle_ > kDriftAfter) yaw_ += kDriftRate;
    const float ease = one ? kFollowEase : kEase;
    for (int i = 0; i < 3; ++i) target_[i] += (middle[i] - target_[i]) * ease;
    away_ += (reach * zoom_ - away_) * kEase;
    const float flat = std::cos(pitch_) * away_;
    eye_[0] = target_[0] - std::cos(yaw_) * flat;
    eye_[1] = target_[1] - std::sin(yaw_) * flat;
    eye_[2] = target_[2] - std::sin(pitch_) * away_;
}

void Spectator::fly() {
    name_.clear();
    const float c = std::cos(yaw_), s = std::sin(yaw_), flat = std::cos(pitch_);
    const float ahead = -left_[1] * kFlyRate, aside = left_[0] * kFlyRate;
    eye_[0] += c * flat * ahead + s * aside;
    eye_[1] += s * flat * ahead - c * aside;
    eye_[2] += std::sin(pitch_) * ahead;
    if (held_ & OPENRAC_PAD_R1) eye_[2] += kRiseRate;
    if (held_ & OPENRAC_PAD_L1) eye_[2] -= kRiseRate;
    // Where it would look at the fight from, once it does again.
    std::copy(eye_, eye_ + 3, target_);
    away_ = 1.0f;
}

bool Spectator::put() {
    const float x = eye_[0] - centre_[0], y = eye_[1] - centre_[1];
    const float out = std::max(1.0f, std::hypot(x, y) / kAcross);
    eye_[0] = centre_[0] + x / out;
    eye_[1] = centre_[1] + y / out;
    eye_[2] = std::clamp(eye_[2], centre_[2] + kFloorOver, centre_[2] + kCeiling);
    openrac_camera camera{};
    const float c = std::cos(yaw_), s = std::sin(yaw_), cp = std::cos(pitch_), sp = std::sin(pitch_);
    std::copy(eye_, eye_ + 3, camera.eye);
    const float forward[3] = {c * cp, s * cp, sp}, left[3] = {-s, c, 0}, up[3] = {-c * sp, -s * sp, cp};
    std::copy(forward, forward + 3, camera.forward);
    std::copy(left, left + 3, camera.left);
    std::copy(up, up + 3, camera.up);
    if (!mod_.camera_set(camera)) return false;
    // As near as the game's camera is to its hero: from back here the fight would hardly be heard.
    float ear[3];
    const float part = std::min(1.0f, kEar / std::max(away_, 1.0f));
    for (int i = 0; i < 3; ++i) ear[i] = target_[i] + (eye_[i] - target_[i]) * part;
    mod_.camera_ear(view_ == View::Free ? nullptr : ear);
    return true;
}

std::string Spectator::hint() const {
    if (!on_) return "";
    if (held_circle_ > 10) return "Keep holding to stop the fight";
    if (view_ == View::Fighter && shown_ < kHintTicks) return name_;
    if (shown_ > kHintTicks) return "";
    if (view_ == View::Free) return "Left stick: fly   L1, R1: down, up   Triangle: back to the fight";
    return "Right stick: turn   Left stick: nearer, farther   L1, R1: follow one   Triangle: fly   Hold Circle: stop";
}

}  // namespace annihilation
