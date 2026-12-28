#include "workshop.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "arena_memory.hpp"
#include "camera.hpp"
#include "exact.hpp"
#include "track.hpp"

namespace annihilation {
namespace {

constexpr float kTurnRate = 0.045f, kZoomRate = 0.35f;     // radians and units a tick
constexpr float kMouse = 0.0025f;                          // radians a pixel
constexpr float kLowest = -1.5f, kHighest = 0.5f, kStart = -0.62f;
constexpr float kNear = 5.0f, kFar = 70.0f, kUsual = 20.0f;
constexpr float kEase = 0.25f;
constexpr int kMostPast = 8;                               // things on the course
constexpr float kOverCursor = 1.0f, kOffWall = 0.6f, kClearRate = 0.02f;
constexpr float kLeastUp = 421.5f;                         // of the camera: the lava is under it
constexpr float kTilted = 0.45f;                           // a stick that far over is a step
constexpr int kAgainAfter = 16;
constexpr float kBeside = 25.0f;                           // units it goes from the canyon's own
constexpr float kGoing = 0.18f, kThere = 0.2f;
constexpr int kNoteTicks = 2 * 60, kHelpTicks = 20 * 60;

}  // namespace

void Workshop::begin(const Builder& builder, bool again, const Shape* ground) {
    on_ = true;
    going_.reset();
    clear_ = 1.0f;
    held_ = ~0u;
    pressed_ = 0;
    std::fill(std::begin(down_for_), std::end(down_for_), 0);
    menu_ = false;
    note_.clear();
    note_ticks_ = 0;
    bound(builder);
    if (again && desk_) return;
    Track::place(builder.cursor(), target_);
    if (again) return;
    look_from_behind(builder.cursor(), ground);
}

void Workshop::bound(const Builder& builder) {
    bounds_ = builder.bounds();
    least_up_ = builder.course().planet == 0 ? kLeastUp : -1e9f;
}

void Workshop::start_over(const Builder& builder, const Shape* ground) {
    going_.reset();
    bound(builder);
    Track::place(builder.cursor(), target_);
    look_from_behind(builder.cursor(), ground);
}

// On another planet there may be a roof over the place: from under that.
void Workshop::look_from_behind(const Spot& spot, const Shape* ground) {
    yaw_ = 1.5707964f;
    pitch_ = kStart;
    away_ = kUsual;
    if (ground) {
        const Ray back{{spot.at[0], spot.at[1], spot.at[2] + kOverCursor}, {-std::cos(yaw_) * std::cos(pitch_), -std::sin(yaw_) * std::cos(pitch_), -std::sin(pitch_)}};
        if (const auto far = ground->meets(back, {}, 0, 1)) away_ = std::clamp(*far - kOffWall, kOverCursor, kUsual);
    }
    const float flat = std::cos(pitch_) * away_;
    eye_[0] = target_[0] - std::cos(yaw_) * flat;
    eye_[1] = target_[1] - std::sin(yaw_) * flat;
    eye_[2] = target_[2] - std::sin(pitch_) * away_;
}

void Workshop::end() {
    if (on_) mod_.camera_release();
    on_ = false;
}

void Workshop::at_desk(bool yes) {
    if (yes == desk_) return;
    desk_ = yes;
    going_.reset();
    if (yes) return;
    // The pad's camera goes round its cursor: from what this one looks at.
    const float flat = std::cos(pitch_) * away_;
    target_[0] = eye_[0] + std::cos(yaw_) * flat;
    target_[1] = eye_[1] + std::sin(yaw_) * flat;
    target_[2] = eye_[2] + std::sin(pitch_) * away_;
    clear_ = 1.0f;
}

Eye Workshop::eye() const {
    float origin[3];
    Track::place({}, origin);
    Eye eye;
    eye.at = {eye_[0] - origin[0], eye_[1] - origin[1], eye_[2] - origin[2]};
    eye.yaw = yaw_;
    eye.pitch = pitch_;
    return eye;
}

void Workshop::steer(const Steer& steer, bool shows_hand) {
    shows_hand_ = shows_hand;
    yaw_ = std::remainder(yaw_ + steer.turn, 6.2831853f);
    pitch_ = std::clamp(pitch_ + steer.tilt, kLowest, kHighest);
    if (steer.go_to) going_ = *steer.go_to;
    else if (steer.turn != 0 || steer.tilt != 0 || dot(steer.move, steer.move) > 0) going_.reset();
    Vec to = steer.move;
    if (going_) {
        const Vec left = *going_ - eye().at;
        to = left * kGoing;
        if (length(left) < kThere) going_.reset();
    }
    float least[3], most[3];
    Track::place({{bounds_.least[0], bounds_.least[1], bounds_.least[2]}, 0}, least);
    Track::place({{bounds_.most[0], bounds_.most[1], bounds_.most[2]}, 0}, most);
    const float by[3] = {to.x, to.y, to.z};
    for (int i = 0; i < 3; ++i) eye_[i] = std::clamp(eye_[i] + by[i], least[i] - kBeside, most[i] + kBeside);
    eye_[2] = std::max(eye_[2], least_up_);
}

void Workshop::pad(std::uint8_t* report, int size) {
    if (size < 6) return;
    const std::uint32_t down = static_cast<std::uint16_t>(~(report[0] | report[1] << 8));
    pressed_ |= down & ~held_;
    mine_ = true;
    held_ = down;
    for (int i = 0; i < 2; ++i) {
        right_[i] = stick_value(report[2 + i]);
        left_[i] = stick_value(report[4 + i]);
    }
    report[0] |= static_cast<std::uint8_t>(~OPENRAC_PAD_START & 0xFF);
    report[1] = 0xFF;
    for (int i = 2; i < size; ++i) report[i] = i < 6 ? 0x80 : 0;
}

// Whether a key that is held counts this tick: at once, and again after a while.
bool Workshop::fires(Key key, bool down, int each) {
    int& ticks = down_for_[key];
    ticks = down ? ticks + 1 : 0;
    return ticks == 1 || (ticks > kAgainAfter && (ticks - kAgainAfter) % each == 0);
}

void Workshop::press(Builder& builder) {
    const auto is = [this](std::uint32_t button) { return ((held_ | pressed_) & button) != 0; };
    const float across = std::fabs(left_[0]), along = std::fabs(left_[1]), most = std::max(across, along);
    const int each = most > 0.9f ? 4 : 8;
    int side = 0, ahead = 0;
    if (fires(Right, across == most && left_[0] > kTilted, each)) ++side;
    if (fires(Left, across == most && left_[0] < -kTilted, each)) --side;
    if (fires(Ahead, along == most && left_[1] < -kTilted, each)) ++ahead;
    if (fires(Back, along == most && left_[1] > kTilted, each)) --ahead;
    // The way of the grid that is nearest to where the camera looks is ahead: 1 is along the course.
    const int quarter = static_cast<int>(std::lround(yaw_ / 1.5707964f)) & 3;
    const int x[] = {1, 0, -1, 0}, y[] = {0, 1, 0, -1};
    int up = 0, turn = 0;
    if (fires(Up, is(OPENRAC_PAD_UP), 5)) ++up;
    if (fires(Down, is(OPENRAC_PAD_DOWN), 5)) --up;
    if (fires(TurnLeft, is(OPENRAC_PAD_LEFT), 6)) ++turn;
    if (fires(TurnRight, is(OPENRAC_PAD_RIGHT), 6)) --turn;
    if (side || ahead || up) builder.move(x[quarter] * ahead + y[quarter] * side, y[quarter] * ahead - x[quarter] * side, up);
    if (turn) builder.turn(turn);
    if (fires(Next, is(OPENRAC_PAD_R1), 10)) builder.next(1);
    if (fires(Before, is(OPENRAC_PAD_L1), 10)) builder.next(-1);
    if (pressed_ & OPENRAC_PAD_CROSS) builder.act();
    if (pressed_ & OPENRAC_PAD_SQUARE) builder.copy();
    if (pressed_ & OPENRAC_PAD_CIRCLE) builder.remove();
    if (pressed_ & OPENRAC_PAD_L3) builder.undo();
    if (pressed_ & OPENRAC_PAD_TRIANGLE) menu_ = true;
    if (held_ & OPENRAC_PAD_L2) away_ += kZoomRate;
    if (held_ & OPENRAC_PAD_R2) away_ -= kZoomRate;
    pressed_ = 0;
}

bool Workshop::tick(Builder& builder) {
    if (!on_) return false;
    ++shown_;
    if (desk_) return set_camera(mod_, eye_, yaw_, pitch_);
    if (mine_) press(builder);
    if (std::string note = builder.take_note(); !note.empty()) {
        note_ = std::move(note);
        note_ticks_ = kNoteTicks;
    } else if (note_ticks_ > 0) {
        --note_ticks_;
    }
    return look(builder);
}

bool Workshop::look(const Builder& builder) {
    float turn = mine_ ? right_[0] * kTurnRate : 0, tilt = mine_ ? -right_[1] * kTurnRate : 0;
    if (mod_.has_input()) {
        const auto input = mod_.input();
        if (input.focused() && input.captured() && !input.overlay()) {
            turn += input.mouse_dx() * kMouse;
            tilt -= input.mouse_dy() * kMouse;
        }
    }
    yaw_ = std::remainder(yaw_ - turn, 6.2831853f);
    pitch_ = std::clamp(pitch_ + tilt, kLowest, kHighest);
    away_ = std::clamp(away_, kNear, kFar);
    float cursor[3];
    Track::place(builder.cursor(), cursor);
    for (int i = 0; i < 3; ++i) target_[i] += (cursor[i] - target_[i]) * kEase;
    // From over the cursor, or it would look out of the floor there. Nearer when the canyon's wall is in
    // between, as it is in the tunnels: at once, and slowly back.
    const float from[3] = {target_[0], target_[1], target_[2] + kOverCursor}, flat = std::cos(pitch_) * away_;
    float eye[3] = {from[0] - std::cos(yaw_) * flat, from[1] - std::sin(yaw_) * flat, std::max(least_up_, target_[2] - std::sin(pitch_) * away_)};
    clear_ = std::min(clear(from, eye), clear_ + kClearRate);
    for (int i = 0; i < 3; ++i) eye[i] = from[i] + (eye[i] - from[i]) * clear_;
    std::copy(eye, eye + 3, eye_);
    return set_camera(mod_, eye, yaw_, pitch_);
}

// How much of the way from the cursor to the camera none of the canyon is in. What is on the course does
// not count: the cursor is in the middle of it.
float Workshop::clear(const float (&from)[3], const float (&eye)[3]) const {
    float whole = 0, start[3] = {from[0], from[1], from[2]};
    for (int i = 0; i < 3; ++i) whole += (eye[i] - from[i]) * (eye[i] - from[i]);
    whole = std::sqrt(whole);
    for (int past = 0; past < kMostPast; ++past) {
        float hit[3], far = 0;
        if (!level7::first_hit(mod_, start, eye, level7::kSolid, 0, hit)) break;
        for (int i = 0; i < 3; ++i) far += (hit[i] - from[i]) * (hit[i] - from[i]);
        far = std::sqrt(far);
        if (mod_.memory().read<level7::gaddr>(here(mod_, level7::kCollMoby)) == 0) return std::clamp((far - kOffWall) / whole, 0.1f, 1.0f);
        const float on = (far + kOffWall) / whole;
        if (on >= 1.0f) break;
        for (int i = 0; i < 3; ++i) start[i] = from[i] + (eye[i] - from[i]) * on;
    }
    return 1.0f;
}

std::string Workshop::hint(const Builder& builder) const {
    if (note_ticks_ > 0) return note_;
    const Exact exact;
    const Spot& cursor = builder.cursor();
    char at[48];
    std::snprintf(at, sizeof at, " at %g, %g, %g", static_cast<double>(cursor.at[0]), static_cast<double>(cursor.at[1]), static_cast<double>(cursor.at[2]));
    const bool lifts = builder.lifts();
    std::string text = lifts ? thing_name(builder.at(builder.under())) + "   \x10 pick up   \x13 copy   \x11 remove"
                                       : thing_name(builder.hand()) + at + "   \x10 " + (builder.carrying() ? "put down" : "place");
    text += "   \x12 menu";
    if (shown_ < kHelpTicks && !lifts) text += "   D-pad: height and turn";
    return text;
}

}  // namespace annihilation
