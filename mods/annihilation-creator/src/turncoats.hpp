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
    // The floor one may run about on, `reach` from its middle, and how far the place around it goes.
    struct Ground {
        float centre[3], extent[3];
        float reach;
    };
    // `slot`'s was just made: set up, and waiting.
    void add(int slot, bool friendly, int health, const Ground& ground);
    // It is on the floor: to the fight.
    void start(int slot);
    // An ally of the Rangers runs there, told so each tick; null when he is to fight again. False for one that
    // cannot now, or never.
    bool come(int slot, const openrac_pose* to);
    // Each tick.
    void tick();
    // The shot a Ranger's gun makes, to be read in with him, and its level.
    static constexpr int kShot = 0x19C5, kShotLevel = 4;
    // None of them has a side for as long as this is on, the allies neither: `look_for` says whom each is after.
    void fight_all(bool on);
    // The arena has removed them: what is left of them goes too.
    void remove();
    // The level they were in is gone.
    void clear() { all_.clear(); }

private:
    struct Turncoat {
        int slot;
        bool ranger;
        bool friendly;            // the hero's ally
        bool ally;                // whether he is when all is as it was
        std::uint32_t colour = 0; // and an ally's own
        float health;
        int most;                 // what it began with
        bool started = false;
        int flash = 0;            // ticks it still shows a hit
        int dying = 0;            // ticks since its last
        int since_shot = 1000;    // ticks since a turret's
        openrac::gaddr torso = 0; // a Ranger's upper half
        int was = -1;             // his state the tick before
        float hit = 0, next_hit = 0;    // an ally's: the hardest of the last two ticks, and of the last
        bool comes = false;       // an ally: he runs where he was told
        int running = 0;          // ticks he walks on
        int next_shot = 0;        // and until he fires on the way
        float twist = 0;          // how far his upper half is turned from his legs
        float to[2] = {};         // and where
        Ground ground{};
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
    void ranger(Turncoat& each);
    bool plan_walk(Turncoat& each, const openrac_pose& hero);
    void walk(Turncoat& each, const openrac_pose& hero, bool seen);
    void twist(Turncoat& each, float angle);
    void shoot(const Turncoat& each, float yaw);
    void see_to_shots();
    void drop_torso(const Turncoat& each) const;
    float random(float from, float to);

    openrac::Mod& mod_;
    Prey prey_;
    std::mt19937 random_;
    std::vector<Turncoat> all_;
    using Hit = std::array<std::uint32_t, 16>;
    std::array<Hit, 64> seen_{};          // the ring of hits as it was
    std::array<Hit, 64> counted_{};       // those taken account of while all fight all
    bool fight_all_ = false;
};

}  // namespace annihilation
