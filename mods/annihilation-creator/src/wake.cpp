#include "wake.hpp"

#include <cstdint>
#include <vector>

namespace annihilation {
namespace {

using openrac::gaddr;

constexpr gaddr kState = 0x20, kClass = 0x24, kFlags = 0x34, kVars = 0x68, kPrevious = 0x94, kSubstate = 0x95,
                kTimer = 0x96, kHits = 0x98, kEntered = 0xBE;
constexpr gaddr kClassHits = 0x10;              // a class's shape for hits
constexpr std::uint16_t kHidden = 0x47;         // not drawn, not updated from afar

struct Setting {
    gaddr at;
    std::int32_t value;
};

struct Wake {
    int oclass;
    int state, substate;
    std::vector<Setting> settings;
};

const std::vector<Wake> kWakes = {
    // mecha_tyhrranoid_update: no trigger, path, watched moby or group, and it is out in the open.
    {0x18A2, 2, 0, {{0x3B4, 0}, {0x41C, 0}, {0x3AC, -1}, {0x2F8, -1}, {0x2EC, -1}, {0x3B0, -1}, {0x3D0, -1}, {0x3C8, -1}, {0x3CC, 0xFF}}},
};

// As the game's moby_set_state does, so that the enemy takes it for a state it has just entered.
void set_state(const openrac::Memory& memory, gaddr moby, int state, int substate) {
    memory.write<std::uint8_t>(moby + kPrevious, memory.read<std::uint8_t>(moby + kState));
    memory.write<std::uint8_t>(moby + kState, static_cast<std::uint8_t>(state));
    memory.write<std::int16_t>(moby + kTimer, 0);
    memory.write<std::uint8_t>(moby + kSubstate, static_cast<std::uint8_t>(substate));
    // The bits that say a state and a substate have been entered.
    memory.write<std::uint8_t>(moby + kEntered, static_cast<std::uint8_t>(memory.read<std::uint8_t>(moby + kEntered) & ~3u));
}

// What one is set up with, in place of what its own level's first of the class was.
struct Setup {
    int oclass;
    std::vector<Setting> settings;
};

// At home the saucers keep the height their level gave each: about this, where they wait over ground.
constexpr int kSaucer = 0x18AD;
constexpr float kSaucerUp = 2.4f;
constexpr gaddr kSaucerHover = 0x398;  // its height over the ground, below 0 for the one it has

const std::vector<Setup> kSetups = {
    // tyhrranoid_two_eyed_init: not let down by a dropship, not hidden, not tied to another moby.
    {0x16E4, {{0x250, 0}, {0x350, 0}, {0x344, -1}}},
    // tyhrranoid_saucer_init: no mission runs it, and it is gone when it dies, not kept to come back.
    {0x18AD, {{0x240, 0}, {0x3A8, 0}, {0x344, 0}, {0x39C, -1}, {0x3A4, 0xFF}}},
    // Rilgar's turrets (one update): on the ground, not on the ship that carries them at home.
    {0x1BF5, {{0x150, 0}}},
    {0x1C4B, {{0x150, 0}}},
    // ranger_update_l26: the Rangers' walker, not started by its battle's record, which is not here.
    {0x1D75, {{0x130, 0}}},
};

}  // namespace

void prepare(const openrac::Memory& memory, gaddr moby, int oclass) {
    const gaddr vars = memory.read<gaddr>(moby + kVars);
    if (vars == 0) return;
    for (const Setup& each : kSetups)
        if (each.oclass == oclass)
            for (const Setting& setting : each.settings) memory.write<std::int32_t>(vars + setting.at, setting.value);
    if (oclass == kSaucer) memory.write<float>(vars + kSaucerHover, kSaucerUp);
}

float hovers(int oclass) { return oclass == kSaucer ? kSaucerUp : 0.0f; }

void wake(const openrac::Memory& memory, gaddr moby, int oclass) {
    for (const Wake& each : kWakes) {
        if (each.oclass != oclass) continue;
        const gaddr vars = memory.read<gaddr>(moby + kVars);
        if (vars == 0) return;
        for (const Setting& setting : each.settings) memory.write<std::int32_t>(vars + setting.at, setting.value);
        // Out of hiding: drawn, and hit by its class's shape.
        memory.write<std::uint16_t>(moby + kFlags, static_cast<std::uint16_t>(memory.read<std::uint16_t>(moby + kFlags) & ~kHidden));
        memory.write<gaddr>(moby + kHits, memory.read<gaddr>(memory.read<gaddr>(moby + kClass) + kClassHits));
        set_state(memory, moby, each.state, each.substate);
        return;
    }
}

}  // namespace annihilation
