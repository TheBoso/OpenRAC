#include "wake.hpp"

#include <cmath>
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

// A walker's block (walker_check_ground): its radius first, how high a step it takes and how steep a ground.
constexpr gaddr kWalker = 0x1C, kVarsMost = 0x2000, kStepUp = 0x08, kSlope = 0x10;
constexpr float kUpright = 1.6f;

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

// Most take no ground steeper than 75 degrees, and the discs' rims are. One whose step ends on a rim is put
// back, and tries that same step for ever: the Two-Eyed Tyhrranoid never came near enough to fire.
void let_over_rims(const openrac::Memory& memory, gaddr moby) {
    const gaddr vars = memory.read<gaddr>(moby + kVars);
    if (vars == 0) return;
    // moby_get_walker: a block among its own variables. A class that does not walk has something else there.
    const gaddr walker = memory.read<gaddr>(vars + kWalker);
    if (walker <= vars || walker >= vars + kVarsMost) return;
    const float radius = memory.read<float>(walker), up = memory.read<float>(walker + kStepUp), slope = memory.read<float>(walker + kSlope);
    if (!(radius > 0.05f && radius < 10.0f && up > 0.05f && up < 10.0f && slope > 0.1f && slope < kUpright)) return;
    memory.write<float>(walker + kSlope, kUpright);
}

// sprayer_enemy_update: it stops up to 3.5 units from whom it is after and its flame is 2 long, so it only ever
// reaches who comes to it. At home that is the hero, who is never still. Two of them, or one and somebody who
// stands, would spray at the air for ever. While it has hit nothing it goes on, as its own walking takes it.
void step_in(const openrac::Memory& memory, gaddr moby) {
    constexpr int kSprayer = 0x197A, kSprays = 6;
    constexpr gaddr kOclass = 0xAA, kPosition = 0x10, kAfter = 0x130, kSeesOne = 0x144, kStopsShort = 0x184, kVelocity = 0x1F0, kHasHit = 0x310;
    constexpr float kUsual = 0.5f, kNearer = 1.0f, kFrom = 4.2f, kTo = 2.1f, kSpeed = 0.04f;
    if (memory.read<std::uint16_t>(moby + kOclass) != kSprayer) return;
    const int state = memory.read<std::uint8_t>(moby + kState);
    const gaddr vars = memory.read<gaddr>(moby + kVars);
    if (state < kSprays || state >= 0x80 || vars == 0) return;
    const bool goes_on = state == kSprays && memory.read<std::int16_t>(vars + kSeesOne) == 1 && memory.read<std::uint8_t>(vars + kHasHit) == 0;
    memory.write<float>(vars + kStopsShort, goes_on ? kNearer : kUsual);
    if (!goes_on) return;
    const float x = memory.read<float>(vars + kAfter) - memory.read<float>(moby + kPosition);
    const float y = memory.read<float>(vars + kAfter + 4) - memory.read<float>(moby + kPosition + 4);
    const float away = std::sqrt(x * x + y * y);
    if (!(away > kTo && away < kFrom)) return;
    memory.write<float>(vars + kVelocity, x / away * kSpeed);
    memory.write<float>(vars + kVelocity + 4, y / away * kSpeed);
}

void hover(const openrac::Memory& memory, gaddr moby, float up) {
    if (const gaddr vars = memory.read<gaddr>(moby + kVars)) memory.write<float>(vars + kSaucerHover, up);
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
