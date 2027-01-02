#include "roam.hpp"

#include <algorithm>
#include <utility>

#include "rac4.hpp"

namespace sandbox {
namespace {

constexpr int kController = 0x20A3;              // mission_controller
constexpr int kPlays = 2, kAsks = 3;             // its states: the level is played, and the planet's menu
constexpr int kNoMission = -1;
constexpr float kTurnEach = 0.05f;               // of the camera's way, a tick
constexpr int kLesson = 0x2120, kLearned = 20;   // the DreadZone Station's first lesson, and its last state
constexpr int kStation = 1;
constexpr int kPlayers = 0x3;                    // a bit each

}  // namespace

// The level's own moby of a class, below 0 for none.
int Roam::of_class(int oclass) const {
    const auto& memory = mod_.memory();
    for (int slot = 0, n = rac4::mobys(mod_); slot < n; ++slot) {
        const openrac::gaddr at = rac4::moby_in(mod_, slot);
        if (memory.read<std::uint16_t>(at + rac4::kClass) == oclass && memory.read<std::uint8_t>(at + rac4::kState) < rac4::kDead) return slot;
    }
    return -1;
}

// The station begins with a lesson that holds the hero on a pad, behind a wall that stops every shot, and keeps the
// fire button until it has been through its steps. Who comes to walk about is let past it. What the save says about
// the lesson is put back as soon as it has been asked.
void Roam::learned(bool free) {
    const auto& memory = mod_.memory();
    const openrac::gaddr at = mod_.relocate(rac4::kLessonsDone);
    if (free && lessons_ < 0) {
        lessons_ = memory.read<std::uint8_t>(at);
        memory.write<std::uint8_t>(at, static_cast<std::uint8_t>(lessons_ | kPlayers));
    } else if (!free && lessons_ >= 0) {
        memory.write<std::uint8_t>(at, static_cast<std::uint8_t>(std::exchange(lessons_, -1)));
    }
}

void Roam::go(int level, bool missions) {
    level_ = missions ? -1 : level;
    asked_ = false;
    learned(level_ == kStation);
}

void Roam::tick(int level) {
    if (level != level_) return;
    const auto& memory = mod_.memory();
    if (lessons_ >= 0) {
        const int lesson = of_class(kLesson);
        if (lesson >= 0 && memory.read<std::uint8_t>(rac4::moby_in(mod_, lesson) + rac4::kState) == kLearned) learned(false);
    }
    const int slot = of_class(kController);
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
