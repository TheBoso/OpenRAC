// Who the player is: Ratchet, Clank or giant Clank, on any planet and for as long as the player wants it.
#pragma once

#include <openrac/mod.hpp>
#include <string>

namespace sandbox {

class Guise {
public:
    explicit Guise(openrac::Mod& mod) : mod_(mod) {}

    // From now on; what there is to say about it.
    std::string wear(int body);
    // Whose body the hero has, whoever gave it to him (OPENRAC_HERO_BODY_*).
    int now() const;
    // After each tick of play: a level that begins, and a death, make him Ratchet again.
    void tick();
    void leave();

private:
    bool ready() const;

    openrac::Mod& mod_;
    int wished_ = OPENRAC_HERO_BODY_OWN, on_ = OPENRAC_HERO_BODY_OWN;   // what the player wants, and what this gave him
    int calm_ = 0;                                                      // ticks as Ratchet
};

}  // namespace sandbox
