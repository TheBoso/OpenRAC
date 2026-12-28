#include "part.hpp"

#include <algorithm>

#include "catalogue.hpp"
#include "shared.hpp"

namespace annihilation {
namespace {

using openrac::gaddr;

constexpr Part kParts[] = {{0x16E4, 0x1AA2, 1, 1, {0x360, 0x240}}};

// A moby's fields.
constexpr gaddr kPosition = 0x10, kState = 0x20, kUpdateFrom = 0x30, kDrawn = 0x31, kDrawFrom = 0x32, kVars = 0x68, kClass = 0xAA, kParent = 0xB8, kYaw = 0xF8;

}  // namespace

const Part* part_of(int oclass) {
    for (const Part& each : kParts)
        if (each.oclass == oclass) return &each;
    return nullptr;
}

int give_part(openrac::Mod& mod, int slot, int oclass, float scale, const float (&centre)[3], const float (&extent)[3]) {
    const Part* part = part_of(oclass);
    const auto& memory = mod.memory();
    const gaddr at = moby_in(mod, slot), vars = memory.read<gaddr>(at + kVars);
    if (!part || vars == 0) return -1;
    openrac_spawn_from from{};
    from.oclass = part->part;
    from.level = part->level;
    for (gaddr i = 0; i < 3; ++i) from.position[i] = memory.read<float>(at + kPosition + i * 4);
    from.yaw = memory.read<float>(at + kYaw);
    from.scale = scale;
    std::copy(centre, centre + 3, from.centre);
    std::copy(extent, extent + 3, from.extent);
    const int made = mod.moby_spawn_from(from);
    if (made < 0) {
        mod.warn("could not make the " + class_name(part->part) + " of a " + class_name(oclass));
        return -1;
    }
    // moby_follow_parent.
    const gaddr held = moby_in(mod, made);
    memory.write<std::uint8_t>(held + kUpdateFrom, 255);
    memory.write<std::uint8_t>(held + kDrawn, 1);
    memory.write<std::uint16_t>(held + kDrawFrom, 255);
    memory.write<gaddr>(held + kParent, at);
    for (const gaddr where : part->at) memory.write<gaddr>(vars + where, held);
    return made;
}

void take_part(openrac::Mod& mod, int slot, int oclass, int part) {
    const Part* what = part_of(oclass);
    if (part < 0 || !what) return;
    const auto& memory = mod.memory();
    const gaddr held = moby_in(mod, part);
    if (memory.read<std::uint8_t>(held + kState) < 0x80 && memory.read<std::uint16_t>(held + kClass) == what->part && memory.read<gaddr>(held + kParent) == moby_in(mod, slot))
        mod.moby_kill(part);
}

}  // namespace annihilation
