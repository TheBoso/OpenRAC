// Chaos: nobody has a side. Everybody who can fight goes for whoever is nearest, the hero or another: those that were
// put in, and the level's own. Part of the toybox.
#include <iterator>

#include "catalogue.hpp"
#include "rac4.hpp"
#include "toybox.hpp"

namespace sandbox {
namespace {

constexpr unsigned kLooks = 15;     // ticks: for the level's own, who come and go

}  // namespace

void Toybox::run_chaos() {
    for (auto each = loose_.begin(); each != loose_.end();) {
        const bool stays = !dead(each->first) && class_in(each->first) == each->second;
        if (stays && !world_.chaos) mod_.moby_fight_all(each->first, false);
        each = stays && world_.chaos ? std::next(each) : loose_.erase(each);
    }
    if (!world_.chaos) return;
    const auto take_part = [&](int slot) {
        if (!loose_.count(slot) && mod_.moby_fight_all(slot, true)) loose_[slot] = class_in(slot);
    };
    for (const Thing& thing : things_)
        if (thing.stood.lives() && !gone(thing) && thing.wake_in == 0 && !thing.arrives) take_part(thing.slot);
    if (ticks_ % kLooks != 0) return;
    for (int slot = 0, n = rac4::mobys(mod_); slot < n; ++slot) {
        if (loose_.count(slot) || dead(slot)) continue;
        const Class* const known = find_class(class_in(slot));
        if (known && has_mind(known->kind)) take_part(slot);
    }
}

}  // namespace sandbox
