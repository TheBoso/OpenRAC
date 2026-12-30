// How hard each fighter hits: OpenRAC makes every hit of one moby's, of claws, shots or a blast, more or
// less (moby_damage_set). So a fighter has one number for all its attacks, whatever variables its own code
// keeps them in.
#pragma once

#include <functional>
#include <map>
#include <openrac/mod.hpp>
#include <utility>

namespace annihilation {

class Blows {
public:
    explicit Blows(openrac::Mod& mod);

    // The moby of `oclass` in `slot`, and what it fires or holds, hits `times` as hard as the game has it.
    void set(int slot, int oclass, float times);
    void clear();
    // Whether the hero is hurt at all.
    void spare_hero(bool spared) { spared_ = spared; }
    // Asked with what the game would take from him: true for one that is seen to already.
    void on_hero_hurt(std::function<bool(int)> fn) { hurts_ = std::move(fn); }
    // Before each of the game's frames, with the arena loaded.
    void tick();

private:
    struct Fighter {
        int oclass;
        float times;
    };
    openrac::Mod& mod_;
    std::map<int, Fighter> fighters_;   // by slot, those that do not hit as they do at home
    std::function<bool(int)> hurts_;
    bool spared_ = false, told_ = false;
};

}  // namespace annihilation
