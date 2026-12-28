#include "shared.hpp"

namespace annihilation {
namespace {

using openrac::gaddr;

constexpr gaddr kMobys = 0x001DF41C;       // annihilation_moby_base
constexpr gaddr kMobysEnd = 0x001DF420;    // annihilation_moby_end
constexpr gaddr kEveryMobysEnd = 0x001DF424;

struct Places {
    int level;
    gaddr at[static_cast<int>(Shared::Count)];
};
constexpr Places kPlaces[] = {
#include "shared_data.inc"
};

}  // namespace

void* shared_function(const openrac::Mod& mod, Shared which) {
    const int level = mod.loaded_level();
    for (const Places& each : kPlaces)
        if (each.level == level) {
            const gaddr at = each.at[static_cast<int>(which)];
            return at ? mod.function_at<void*>(at) : nullptr;
        }
    return nullptr;
}

gaddr moby_in(const openrac::Mod& mod, int slot) { return mod.memory().read<gaddr>(here(mod, kMobys)) + static_cast<gaddr>(slot) * kMobySize; }

gaddr mobys_end(const openrac::Mod& mod) { return mod.memory().read<gaddr>(here(mod, kMobysEnd)); }

gaddr every_mobys_end(const openrac::Mod& mod) { return mod.memory().read<gaddr>(here(mod, kEveryMobysEnd)); }

}  // namespace annihilation
