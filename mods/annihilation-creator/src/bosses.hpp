// Bosses and big machines of other levels fighting in the arena. At home the level around them does part
// of the fight: marks to fly between, a script that says which attack comes next, and what their end sets
// off in the story. This stands in for that level, and takes them away before their end touches the save.
#pragma once

#include <functional>
#include <openrac/mod.hpp>
#include <random>
#include <vector>

#include "geometry.hpp"

namespace annihilation {

class Bosses {
public:
    explicit Bosses(openrac::Mod& mod) : mod_(mod), random_(std::random_device{}()) {}

    // Whom one in a slot is after, as Turncoats has it; and whether there is no hero for them at all.
    using Prey = std::function<bool(int slot, openrac_pose& pose)>;
    void look_for(Prey prey) { prey_ = std::move(prey); }
    void leave_hero(bool left) { no_hero_ = left; }

    static bool is(int oclass);
    // How far from the arena's middle it comes down, and how high over the floor it stays: 0 for one that
    // stands on it.
    static float ring(int oclass, float usual);
    static float height(int oclass);
    static bool flies(int oclass);
    // It goes from place to place as its fight has it, over whatever lies between: nothing holds it back.
    static bool roams(int oclass);
    // How big it is here, of its size at home.
    static float size(int oclass);
    // The Tyhrranoids' dropship: it flies in, lets a crew down and fights. Its pilot is a moby of its own.
    static bool lands_crew(int oclass);
    // How high over the ground one of that size hangs when it does.
    static float hangs(float size);
    static constexpr int kPilot = 0x194C, kPilotLevel = 1;
    // Where it is first, `angle` round the arena.
    static void comes_from(float angle, const float (&centre)[3], float (&place)[3]);
    // The level one is taken from whatever the round says: the dropship's numbers are Veldin's.
    static int home(int oclass, int level) { return lands_crew(oclass) ? kPilotLevel : level; }

    // One was just made in `slot`, and does not run yet.
    // `roams`: how far from the centre it may go, of one that goes from place to place.
    void add(int slot, int oclass, bool ally, const float (&centre)[3], const float (&reach)[3], float roams);
    // It has arrived, and runs from the next tick.
    void start(int slot);
    void tick();
    // Of a dropship away from the arena: the places on the ground where it lets some down, one after another, which
    // way it faces there, and its size. Without any it does near the middle.
    struct Stop {
        Vec at;
        float yaw;
    };
    void send(int slot, std::vector<Stop> stops, float size);
    // Whether the dropship in `slot` hangs still with its hatch open. It does until it is told what is next, and
    // comes back for more when it is told to.
    bool unloading(int slot) const;
    enum class Next { Stop, Fight, Leave };
    void unloaded(int slot, Next next);
    void unload_again(int slot);
    // The arena has removed them: what was made for them goes too.
    void remove();
    // The level they were in is gone.
    void clear();

private:
    struct Boss {
        int slot;
        int oclass;
        float centre[3] = {};      // of where it fights
        float roams = 0;
        float was[2] = {};         // where it was, of one that may get stuck, and for how long it has been
        int stuck = 0;
        bool started = false;
        int ticks = 0;             // since it started
        int wait = 0;              // until its next attack
        int last = -1;             // and the last one
        int dying = 0;             // ticks since its last hit
        float angle = 0;           // round the arena, of one that flies about
        std::vector<int> marks;    // the unseen mobys it flies between
        int pilot = -1;            // the moby that flies the dropship,
        enum { Boarding, Coming, Unloading, Fighting, Leaving } flight = Boarding;
        float at[3] = {}, yaw = 0, to[3] = {};  // where that has it, and where it goes
        float speed = 0;
        std::vector<Stop> stops;   // the places it was given,
        std::size_t stop = 0;      // and which is next
        float big = 1;             // against its size in the arena
    };

    openrac::gaddr moby(int slot) const;
    bool gone(const Boss& boss) const;
    int mark(const float (&at)[3], const float (&centre)[3], const float (&reach)[3]);
    void drop_marks(const Boss& boss) const;
    void set_state(openrac::gaddr moby, int state, int substate) const;
    bool sees_end(Boss& boss, int ticks);
    void finish(const Boss& boss, bool blast);
    void gunship(Boss& boss, const float (&centre)[3]);
    bool dropship(Boss& boss, const float (&centre)[3]);
    void take_off(Boss& boss, const float (&centre)[3]);
    void choose_landing(Boss& boss, const float (&centre)[3]) const;
    void daxx_ship(const Boss& boss, const float (&centre)[3]);
    void klunk(Boss& boss);
    bool courtney(Boss& boss);
    bool nefarious(Boss& boss);
    float health(const Boss& boss) const;

    openrac::Mod& mod_;
    Prey prey_;
    bool no_hero_ = false;
    std::mt19937 random_;
    std::vector<Boss> all_;
    int story_ = -1;               // the save's byte Courtney counts her fights in, as it was
};

}  // namespace annihilation
