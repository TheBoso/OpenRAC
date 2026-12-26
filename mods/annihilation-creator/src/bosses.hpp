// Bosses and big machines of other levels fighting in the arena. At home the level around them does part
// of the fight: marks to fly between, a script that says which attack comes next, and what their end sets
// off in the story. This stands in for that level, and takes them away before their end touches the save.
#pragma once

#include <openrac/mod.hpp>
#include <random>
#include <vector>

namespace annihilation {

class Bosses {
public:
    explicit Bosses(openrac::Mod& mod) : mod_(mod), random_(std::random_device{}()) {}

    static bool is(int oclass);
    // How far from the arena's middle it comes down, and how high over the floor it stays: 0 for one that
    // stands on it.
    static float ring(int oclass, float usual);
    static float height(int oclass);
    static bool flies(int oclass);

    // One was just made in `slot`, and does not run yet.
    void add(int slot, int oclass, const float (&centre)[3], const float (&reach)[3]);
    // It has arrived, and runs from the next tick.
    void start(int slot);
    void tick(const float (&centre)[3]);
    // The arena has removed them: what was made for them goes too.
    void remove();
    // The level they were in is gone.
    void clear();

private:
    struct Boss {
        int slot;
        int oclass;
        bool started = false;
        int ticks = 0;             // since it started
        int wait = 0;              // until its next attack
        int last = -1;             // and the last one
        int dying = 0;             // ticks since its last hit
        float angle = 0;           // round the arena, of one that flies about
        std::vector<int> marks;    // the unseen mobys it flies between
    };

    openrac::gaddr moby(int slot) const;
    bool gone(const Boss& boss) const;
    int mark(const float (&at)[3], const float (&centre)[3], const float (&reach)[3]);
    void drop_marks(const Boss& boss) const;
    void set_state(openrac::gaddr moby, int state, int substate) const;
    bool sees_end(Boss& boss, int ticks);
    void finish(const Boss& boss, bool blast);
    void dropship(Boss& boss, const float (&centre)[3]);
    void daxx_ship(const Boss& boss, const float (&centre)[3]);
    void klunk(Boss& boss);
    bool courtney(Boss& boss);
    bool nefarious(Boss& boss);
    float health(const Boss& boss) const;

    openrac::Mod& mod_;
    std::mt19937 random_;
    std::vector<Boss> all_;
    int story_ = -1;               // the save's byte Courtney counts her fights in, as it was
};

}  // namespace annihilation
