// A mounted turret with a Galactic Ranger at it, as in Hit n' Run on Marcadia. The turret's own code
// (mounted_turret_update) has a gunner work it when it is given one, and asks him only where he stands and whom he
// is after. So a gunner is made up for it, and the Ranger that is seen is put where the turret has him.
#pragma once

#include <functional>
#include <list>
#include <openrac/mod.hpp>
#include <random>
#include <string>
#include <vector>

#include "geometry.hpp"
#include "online.hpp"
#include "toy.hpp"

namespace sandbox {

class Gunners {
public:
    // What only the toybox knows: the nearest enemy of the one in `slot` in reach, and whether that one is not held or
    // frozen.
    struct World {
        std::function<annihilation::Online::Target(int slot, const Vec& from, float reach)> look;
        std::function<bool(int slot)> runs;
    };
    Gunners(openrac::Mod& mod, World world) : mod_(mod), world_(std::move(world)) {}

    // The turret in `slot` was just made, and has not run yet: gives it its gunner. False when there is no room for him.
    bool add(int slot, const How& how, const openrac_spawn_from& turret);
    // Before each of the game's frames.
    void tick();
    // The two halves of the Ranger at it.
    std::vector<int> crew(int slot) const;
    // It was shot down, and is there as a wreck for a while.
    bool wrecked(int slot) const;
    // The Ranger goes; the turret is the caller's to take.
    void remove(int slot);
    void clear() { all_.clear(); }
    bool any() const { return !all_.empty(); }
    // None of them has a side for as long as this is on.
    void fight_all(bool on) { fight_all_ = on; }

private:
    struct Gunner {
        int slot = -1, place = 0;   // the turret's slot, and which of the made up gunners is its
        int legs = -1, body = -1;
        Side side = Side::Friend;
        float scale = 1;
        annihilation::Online::Target target;
        bool seen = false;
        int age = 0, wreck = 0;     // ticks, those as a wreck
    };

    openrac::gaddr moby(int slot) const;
    openrac::gaddr stand_in(int place) const;
    const Gunner* find(int slot) const;
    bool gone(int slot, int oclass) const;
    int half(const openrac_spawn_from& turret, int oclass, float scale) const;
    void seat(const Gunner& each) const;
    bool sees(const Gunner& each, const Vec& from) const;
    void aim(Gunner& each);
    void hits(const Gunner& each) const;
    void take(const Gunner& each) const;
    void see_to_bolts();
    void send(openrac::gaddr bolt, openrac::gaddr vars, const Vec& to);

    openrac::Mod& mod_;
    World world_;
    std::list<Gunner> all_;
    bool fight_all_ = false;
    std::minstd_rand dice_;
};

}  // namespace sandbox
