// The creatures of the multiplayer's maps: roller balls and shock droids with the machines that make them, the
// battledrones that join a player, and the Rangers of the three teams. What runs them there is made of messages
// between consoles and of the maps' own paths, none of which a level of the campaign has. So only what they look
// and sound like is the game's here (they come with no update of their own), and what they do is written anew, with
// the numbers of the multiplayer's code for 60 ticks a second. The functions named are the decomp's.
#pragma once

#include <cstdint>
#include <functional>
#include <list>
#include <openrac/mod.hpp>
#include <random>

#include "geometry.hpp"

namespace annihilation {

// An explosion there, with or without what it does to who is near, by the moby `whose`.
void explode(openrac::Mod& mod, const Vec& at, float size, float damage = 0, float radius = 0, openrac::gaddr whose = 0);

class Online {
public:
    // Whom one goes for, its middle, and how far it reaches from that.
    struct Target {
        int slot = -1;
        Vec at;
        float room = 1;
        explicit operator bool() const { return slot >= 0; }
    };
    // What only the mod knows: the nearest of its enemies in reach; one more put in, by the one in `slot`, and its
    // slot or -1; how many of those are there; and whether one is not held or frozen.
    struct World {
        std::function<Target(int slot, const Vec& from, float reach)> look;
        std::function<int(int slot, int oclass, const Vec& at, float yaw)> send;
        std::function<int(int slot)> alive;
        std::function<bool(int slot)> runs;
        // Whether what one of them shoots does nothing to the other, who is on its side.
        std::function<bool(int slot, int other)> spares;
    };
    Online(openrac::Mod& mod, World world) : mod_(mod), world_(std::move(world)), random_(std::random_device{}()) {}

    static bool is(int oclass);
    // How big it is there, times its own size, and how high over the ground it begins.
    static float size(int oclass);
    static float height(int oclass);
    static int health(int oclass);
    // Whether it gets anywhere by itself, which the machines do not.
    static bool travels(int oclass);
    // The Rangers' teams, which are looks of one class (catalogue.hpp): one of neither goes for everybody.
    static bool against_all(int look);

    struct Setup {
        std::uint32_t flags = 0;    // OPENRAC_SPAWN_FROM_*: its side, for its shots too
        int look = 0;
        int health = 0;             // 0: as at home
        float size = 1;             // times that of home
        bool calm = false;          // it goes for nobody
    };
    // `slot`'s was just made there.
    void add(int slot, int oclass, const Setup& setup);
    void start(int slot);
    // The hero it goes along with, as his number `place` from 0, told so each tick; null when it does not.
    void lead(int slot, const openrac_pose* hero, int place);
    // What it says as it joins him.
    void greet(int slot);
    // Each tick.
    void tick();
    // It is taken away: a Ranger's upper half is the caller's to take (catalogue.hpp's upper_of).
    void remove(int slot);
    void clear() { all_.clear(); }
    // None of them has a side for as long as this is on: `look` says whom each goes for.
    void fight_all(bool on) { fight_all_ = on; }
    bool any() const { return !all_.empty(); }

private:
    struct One {
        int slot, oclass;
        Setup setup;
        bool started = false;
        float health = 0;
        Vec at, before;                 // where it is, and where it was left the tick before
        Vec speed, home, goal;
        float yaw = 0, turning = 0, floor = 0;
        int state = 0, ticks = 0;       // ticks in the state
        int age = 0, rest = 0, stuck = 0;
        bool fired = false;
        Target target;
        bool sees = false;
        float phase = 0, scale = 1;
        std::uint32_t colour = 0;       // its own, and for how long it still shows a hit
        int flash = 0;
        openrac::gaddr hitter = 0;      // who hit it last, and how many ticks ago
        int since_hit = 0;
        int torso = -1;                 // a Ranger's upper half, and where that looks
        float aim = 0, aiming = 0;
        int pause = 0;
        bool leads = false;             // it goes along with him
        openrac_pose hero{};
        int place = 0;
        bool over = false;              // it is gone but for its last effects
    };

    openrac::gaddr moby(int slot) const;
    Vec where(int slot) const;
    One* find(int slot);
    bool gone(const One& one) const;
    void state(One& one, int to);
    void play(int slot, int moves, int ticks, bool again = false) const;
    int playing(int slot) const;
    float key(int slot) const;
    bool played(int slot) const;
    void pace(int slot, float times) const;
    void sound(const One& one, int which) const;
    Vec point(int slot, int which) const;
    bool line(const One& one, const Vec& from, const Vec& to, int flags, Vec* hit = nullptr) const;
    bool ground(const One& one, const Vec& at, float up, float down, float& z) const;
    void push_out(One& one, float up, float radius);
    void put(One& one, float yaw_of_torso);
    void turn(float& yaw, float& turning, float to, float faster, float most) const;
    void look(One& one, float reach, int every);
    void hits(One& one);
    float hit_on(One& one, int slot) const;
    void die(One& one);
    void shoot(const One& one, const Vec& from, const Vec& to, float damage, const std::uint32_t (&colours)[4]);
    void zap(const One& one, const Vec& to, float damage);
    void see_to_shots();
    Vec beside(const One& one, float up) const;
    void steer(One& one, const Vec& to);
    float random(float from, float to);

    void ball(One& one);
    void find_way(One& one);
    void ball_maker(One& one);
    void droid(One& one);
    void droid_maker(One& one);
    void drone(One& one);
    void ranger(One& one);
    bool walk(One& one, const Vec& to, float most, float near);

    openrac::Mod& mod_;
    World world_;
    std::mt19937 random_;
    std::list<One> all_;
    int zaps_ = 0;
    bool fight_all_ = false;
};

}  // namespace annihilation
