// Building a course in the canyon: the pad moves the cursor and the camera round it, and tells the builder
// what to do there. arena_build.cpp shows what comes of it.
#pragma once

#include <cstdint>
#include <openrac/mod.hpp>
#include <string>
#include <utility>

#include "builder.hpp"
#include "geometry.hpp"
#include "studio.hpp"

namespace annihilation {

class Workshop {
public:
    explicit Workshop(openrac::Mod& mod) : mod_(mod) {}

    // `again`: from where the player looked before.
    void begin(const Builder& builder, bool again = false, const Shape* ground = nullptr);
    void end();
    bool on() const { return on_; }
    // The pad's report, before the game sees it. Everything on it but Start is taken off.
    // Another has the pad, with these buttons down: they count here once they were let go.
    void hold(std::uint32_t down) {
        held_ = down;
        pressed_ = 0;
        mine_ = false;
    }
    void pad(std::uint8_t* report, int size);
    // Whether the mouse and the keyboard have the course (studio.hpp): they move the camera then, and the pad
    // and its cursor wait.
    void at_desk(bool yes);
    bool desk() const { return desk_; }
    void steer(const Steer& steer, bool shows_hand);
    bool shows_hand(const Builder& builder) const { return desk_ ? shows_hand_ : !builder.lifts(); }
    // Where the camera is, on the course.
    Eye eye() const;
    // The course is somewhere else now.
    void start_over(const Builder& builder, const Shape* ground);
    // Each tick. False when this OpenRAC cannot put the camera anywhere.
    bool tick(Builder& builder);
    // Whether the menu was asked for, once.
    bool take_menu() { return std::exchange(menu_, false); }
    // The line at the foot.
    std::string hint(const Builder& builder) const;

private:
    enum Key { Right, Left, Ahead, Back, Up, Down, TurnLeft, TurnRight, Next, Before, Keys };

    bool fires(Key key, bool down, int each);
    void press(Builder& builder);
    bool look(const Builder& builder);
    void bound(const Builder& builder);
    void look_from_behind(const Spot& spot, const Shape* ground);
    float clear(const float (&from)[3], const float (&eye)[3]) const;

    openrac::Mod& mod_;
    bool on_ = false;
    float yaw_ = 0, pitch_ = 0, away_ = 0;
    float target_[3] = {};
    float eye_[3] = {};                   // the camera, in the level
    bool desk_ = false, shows_hand_ = false;
    Bounds bounds_ = bounds_of(0);        // how far it goes, and how low
    float least_up_ = 0;
    std::optional<Vec> going_;            // where it is on its way to
    float left_[2] = {}, right_[2] = {};  // the sticks, -1 to 1
    std::uint32_t held_ = 0, pressed_ = 0;
    int down_for_[Keys] = {};
    bool menu_ = false;
    std::string note_;
    int note_ticks_ = 0;
    bool mine_ = false;                   // the pad
    float clear_ = 1.0f;                  // how much of the way to the camera no wall is in
    int shown_ = 0;                       // ticks since it began
};

}  // namespace annihilation
