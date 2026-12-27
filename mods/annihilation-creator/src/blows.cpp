#include "blows.hpp"

#include <cstdint>
#include <openrac/games/rac3.hpp>

namespace annihilation {
namespace {

using openrac::gaddr;

constexpr gaddr kMobys = 0x001DF41C, kMobySize = 0x100, kClass = 0xAA;

}  // namespace

Blows::Blows(openrac::Mod& mod) : mod_(mod) {
    mod.hook<openrac::rac3::Hero_TakeDamage>([this](auto original, std::int32_t damage) {
        if (!spared_) original(damage);
    });
}

void Blows::set(int slot, int oclass, float times) {
    // A slot that comes round again may have the last one's.
    mod_.moby_damage_set(slot, 1.0f);
    if (times == 1.0f) {
        fighters_.erase(slot);
        return;
    }
    fighters_[slot] = {oclass, times};
    if (!mod_.has_moby_damage() && !told_) {
        told_ = true;
        mod_.warn("this OpenRAC cannot change what a hit does: all keep their own damage");
    }
}

void Blows::clear() {
    for (const auto& [slot, fighter] : fighters_) mod_.moby_damage_set(slot, 1.0f);
    fighters_.clear();
}

// A fighter's class is its own only once its code has run, and its slot is another's once it is gone.
void Blows::tick() {
    const auto& memory = mod_.memory();
    for (const auto& [slot, fighter] : fighters_) {
        const gaddr moby = memory.read<gaddr>(kMobys) + static_cast<gaddr>(slot) * kMobySize;
        if (memory.read<std::uint16_t>(moby + kClass) == fighter.oclass) mod_.moby_damage_set(slot, fighter.times);
    }
}

}  // namespace annihilation
