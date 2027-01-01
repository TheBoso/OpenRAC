#include "roam.hpp"

#include <algorithm>

#include "rac4.hpp"

namespace sandbox {
namespace {

constexpr int kController = 0x20A3;              // mission_controller
constexpr int kPlays = 2, kAsks = 3;             // its states: the level is played, and the planet's menu
constexpr int kNoMission = -1;
constexpr float kTurnEach = 0.05f;               // of the camera's way, a tick

}  // namespace

// The level's own moby that has the planet's menu, below 0 for none.
int Roam::controller() const {
    const auto& memory = mod_.memory();
    for (int slot = 0, n = rac4::mobys(mod_); slot < n; ++slot) {
        const openrac::gaddr at = rac4::moby_in(mod_, slot);
        if (memory.read<std::uint16_t>(at + rac4::kClass) == kController && memory.read<std::uint8_t>(at + rac4::kState) < rac4::kDead) return slot;
    }
    return -1;
}

void Roam::tick(int level) {
    if (level != level_) return;
    const auto& memory = mod_.memory();
    const int slot = controller();
    if (slot < 0) return;
    const openrac::gaddr state = rac4::moby_in(mod_, slot) + rac4::kState;
    const int now = memory.read<std::uint8_t>(state);
    if (now == kAsks && memory.read<std::int32_t>(mod_.relocate(rac4::kCurrentMission)) == kNoMission) {
        memory.write<std::uint8_t>(state, kPlays);
        asked_ = true;
        return;
    }
    if (now != kPlays) return;
    if (asked_) {
        asked_ = false;
        turns_ = true;
        if (const auto mode = rac4::game<void (*)(int, int)>(mod_, rac4::kSetPlayerMode)) mode(0, 1);
    }
    if (!turns_) return;
    const openrac::gaddr blend = mod_.relocate(rac4::kCameraBlend);
    const float left = std::max(0.0f, memory.read<float>(blend) - kTurnEach);
    memory.write<float>(blend, left);
    turns_ = left > 0;
}

}  // namespace sandbox
