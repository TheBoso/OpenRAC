// The hero's own side, as enemies: the turret the Galactic Rangers' nodes raise (auto_turret, 1B29) and
// a Ranger that fights on his own (galactic_ranger_solo, 1A92). Both are made with
// OPENRAC_SPAWN_FROM_HOSTILE, which has them look for the hero. The rest is here: they are red, their
// shots hurt the hero, the hero's hurt them, and the Ranger, who at home shoots everything but the hero
// and stands where he was put, shoots at the hero and walks round them, shooting as he goes. As the
// hero's allies they are themselves: only the ground they watch is given them. The turret, on either
// side, fires as often as the multiplayer's nodes' do.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <openrac/mod.hpp>
#include <random>
#include <vector>

namespace annihilation {

class Turncoats {
public:
    explicit Turncoats(openrac::Mod& mod) : mod_(mod), random_(std::random_device{}()) {}

    // Whom a hostile one in a slot is after, for its own part of the fight: the hero unless this says.
    using Prey = std::function<bool(int slot, openrac_pose& pose)>;
    void look_for(Prey prey) { prey_ = std::move(prey); }

    static bool is(int oclass);
    // A Ranger's upper half, 0 before it is there.
    openrac::gaddr upper_half(int slot) const;
    // Whether it stands still by itself before start(), so that its update may run: a Ranger's makes
    // its upper half.
    static bool waits(int oclass);
    // `slot`'s was just made: set up, and waiting.
    void add(int slot, bool friendly, int health);
    // It is on the floor: to the fight.
    void start(int slot);
    // Each tick. `centre` and `reach`: the floor they may run about on; `extent`: how far the arena goes.
    void tick(const float (&centre)[3], const float (&extent)[3], float reach);
    // The shot a Ranger's gun makes, to be read in with him, and its level.
    static constexpr int kShot = 0x19C5, kShotLevel = 4;
    // The arena has removed them: what is left of them goes too.
    void remove();
    // The level they were in is gone.
    void clear() { all_.clear(); }

private:
    struct Turncoat {
        int slot;
        bool ranger;
        bool friendly;            // the hero's ally
        float health;
        int most;                 // what it began with
        bool started = false;
        int flash = 0;            // ticks it still shows a hit
        int dying = 0;            // ticks since its last
        int since_shot = 1000;    // ticks since a turret's
        openrac::gaddr torso = 0; // a Ranger's upper half
        int was = -1;             // his state the tick before
        float hit = 0, next_hit = 0;    // an ally's: the hardest of the last two ticks, and of the last
        int running = 0;          // ticks he walks on
        int next_shot = 0;        // and until he fires on the way
        float twist = 0;          // how far his upper half is turned from his legs
        float to[2] = {};         // and where
    };

    openrac::gaddr moby(int slot) const;
    Turncoat* find(openrac::gaddr moby);  // but not an ally
    bool gone(const Turncoat& each) const;
    void set_state(openrac::gaddr moby, int state, int substate) const;
    void hits();
    void hits_on_allies();
    void forget_hits(openrac::gaddr moby) const;
    void pace(Turncoat& each) const;
    void turret(Turncoat& each);
    void ranger(Turncoat& each, const float (&centre)[3], const float (&extent)[3], float reach);
    bool plan_walk(Turncoat& each, const openrac_pose& hero, const float (&centre)[3], float reach);
    void walk(Turncoat& each, const openrac_pose& hero, bool seen, const float (&centre)[3], const float (&extent)[3]);
    void twist(Turncoat& each, float angle);
    void shoot(const Turncoat& each, float yaw, const float (&centre)[3], const float (&extent)[3]);
    void see_to_shots();
    void drop_torso(const Turncoat& each) const;
    float random(float from, float to);

    openrac::Mod& mod_;
    Prey prey_;
    std::mt19937 random_;
    std::vector<Turncoat> all_;
    using Hit = std::array<std::uint32_t, 16>;
    std::array<Hit, 64> seen_{};          // the ring of hits as it was
};

}  // namespace annihilation
