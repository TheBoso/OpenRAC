// Chaos: nobody has a side. Everybody who can fight goes for whoever is nearest, the hero or another: those that were
// put in, and the level's own. Part of the toybox.
#include <algorithm>
#include <cstring>

#include "catalogue.hpp"
#include "shared.hpp"
#include "toybox.hpp"

namespace sandbox {
namespace {

using openrac::gaddr;
using annihilation::shared;
using annihilation::Shared;

constexpr gaddr kHeroMoby = 0x001A71A0;
constexpr int kListed = 3;              // of who can be looked for: as the enemies are
constexpr float kSees = 60.0f;

}  // namespace

// Of the level's own: whether it fights somebody at home.
bool Toybox::fights_at_home(int slot) const {
    const char* const kind = annihilation::class_kind(class_in(slot));
    return std::strcmp(kind, "Enemy") == 0 || (world_.chaos && (std::strcmp(kind, "Boss") == 0 || annihilation::fights_beside(class_in(slot))));
}

void Toybox::run_chaos() {
    if (!world_.chaos) {
        if (!in_chaos_) return;
        in_chaos_ = false;
        for (const int slot : loose_) mod_.moby_fight_all(slot, false);
        loose_.clear();
        turncoats_.fight_all(false);
        online_.fight_all(false);
        gunners_.fight_all(false);
        foes_.clear();
        return;
    }
    if (!in_chaos_) {
        in_chaos_ = true;
        turncoats_.fight_all(true);
        online_.fight_all(true);
        gunners_.fight_all(true);
        look_for_foes();
    }
    // The level's program takes so many, and those nearest to being of use come first.
    const auto add = shared<void (*)(gaddr, int)>(mod_, Shared::RosterAdd);
    const auto take_part = [&](int slot) {
        if (!mod_.moby_fight_all(slot, true)) return;
        loose_.insert(slot);
        if (add) add(moby(slot), kListed);
    };
    for (const Thing& thing : things_)
        if (thing.stood.lives() && thing.fights && !gone(thing) && thing.wake_in == 0 && !thing.arrives) take_part(thing.slot);
    for (const Foe& foe : foes_)
        if (foe.wild && !dead(foe.slot)) take_part(foe.slot);
}

// Whom one is after, for those whose fight is partly the mod's own work: the hero, or for a friend and in the chaos
// whoever is nearest.
bool Toybox::prey(int slot, openrac_pose& pose) const {
    const Thing* const thing = in_slot(slot);
    if (!world_.chaos && !(thing && is_friend(*thing))) return mod_.hero_pose(pose);
    const annihilation::Online::Target target = nearest(slot, place({-1, slot}), kSees);
    if (!target) return false;
    if (moby(target.slot) == mod_.memory().read<gaddr>(kHeroMoby)) return mod_.hero_pose(pose);
    const Vec at = place({-1, target.slot});
    pose.position[0] = at.x;
    pose.position[1] = at.y;
    pose.position[2] = at.z;
    return true;
}

}  // namespace sandbox
