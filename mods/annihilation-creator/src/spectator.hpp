// The camera of a challenge with no hero: round the whole fight, round one of the fighters, or wherever
// the player flies it. The pad is the camera's for as long as it lasts.
#pragma once

#include <cstdint>
#include <openrac/mod.hpp>
#include <string>
#include <vector>

namespace annihilation {

class Spectator {
public:
    explicit Spectator(openrac::Mod& mod) : mod_(mod) {}

    // One in the fight: where, how big, and on whose side.
    struct Seen {
        int slot;
        float at[3];
        float size;
        std::string name;
        bool ally;
    };

    void begin(const float (&centre)[3]);
    void end();
    bool on() const { return on_; }
    // The pad's report, before the game sees it. Everything on it but Start is taken off.
    void pad(std::uint8_t* report, int size);
    // Each tick in play. False when this OpenRAC cannot put the camera anywhere.
    bool tick(const std::vector<Seen>& fighters);
    // Whether the player has asked for the end: Circle, held.
    bool leaving() const { return held_circle_ >= kHoldTicks; }
    // What the buttons do, for the line at the foot, or "" once it has been up for a while.
    std::string hint() const;

private:
    enum class View { Fight, Fighter, Free };
    static constexpr int kHoldTicks = 60;

    void look(const std::vector<Seen>& fighters);
    void fly();
    bool put();

    openrac::Mod& mod_;
    bool on_ = false;
    View view_ = View::Fight;
    float centre_[3] = {};
    float eye_[3] = {}, target_[3] = {};
    float yaw_ = 0, pitch_ = 0;      // where it looks
    float away_ = 0, zoom_ = 1;      // from what it looks at, of what shows all of it
    float left_[2] = {}, right_[2] = {};  // the sticks, -1 to 1
    std::uint32_t held_ = 0, pressed_ = 0;
    int held_circle_ = 0;
    int idle_ = 0;                   // ticks since the sticks were moved
    int shown_ = 0;                  // ticks the hint has been up
    int followed_ = -1;              // the slot of the one it follows
    std::string name_;
};

}  // namespace annihilation
