// A planet without a mission. Deadlocked's planets ask which mission it is for before the hero can move; travelled to
// from the menu, one is entered with none, to walk about in.
#pragma once

#include <openrac/mod.hpp>

namespace sandbox {

class Roam {
public:
    explicit Roam(openrac::Mod& mod) : mod_(mod) {}

    // The player travels to a level: `missions` when it is to ask all the same.
    void go(int level, bool missions) {
        level_ = missions ? -1 : level;
        asked_ = false;
    }
    // Each tick of play in `level`, and also while it asks.
    void tick(int level);

private:
    int controller() const;

    openrac::Mod& mod_;
    int level_ = -1;            // the one to be free in
    bool asked_ = false;        // it was about to ask, and is told that it has its answer
    bool turns_ = false;        // the camera goes over to the hero
};

}  // namespace sandbox
