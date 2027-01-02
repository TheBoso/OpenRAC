#include "flat.hpp"

#include <cstring>

#include "catalogue.hpp"
#include "field.hpp"
#include "rac4.hpp"
#include "stage.hpp"

namespace sandbox {
namespace {

using openrac::gaddr;

// What the line tests keep: its first word is where the level's collision is. Before that is its head: its own place
// from there, and those of two lists of what stops only the hero and what stops only the camera.
constexpr gaddr kHead = 0x40, kHeroStops = 4, kCameraStops = 8;
constexpr gaddr kRam = 0x02000000;
constexpr std::uint32_t kPutAway = OPENRAC_LEVEL_TERRAIN | OPENRAC_LEVEL_TIES | OPENRAC_LEVEL_SHRUBS;
constexpr const char* kFile = "flat/field.glb";

}  // namespace

std::string Flat::enter(const Vec& middle) {
    if (on_) return "";
    const auto& memory = mod_.memory();
    const std::vector<std::uint8_t> tree = field_ground(middle);
    // After the shapes of the scenery: a mod has one block.
    const gaddr all = tree.empty() ? 0 : mod_.level_block(static_cast<std::uint32_t>(kStageMemory + kHead + tree.size()));
    if (!all) return "The flat map is only for the planets.";
    if (!write_mesh(own_ / kFile, field_mesh())) return "The flat map could not be written to the mod's folder.";
    prop_ = mod_.prop_create(std::string("data:") + kFile);
    if (prop_ < 0) return "No room for the flat map in this level.";
    const gaddr head = all + kStageMemory;
    std::memset(memory.pointer(head), 0, kHead);
    memory.write<std::uint32_t>(head, kHead);
    std::memcpy(memory.pointer(head + kHead), tree.data(), tree.size());
    ground_ = head + kHead;
    on_ = true;
    const float matrix[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, middle.x, middle.y, middle.z, 1};
    mod_.prop_pose_baked(prop_, matrix);
    mod_.level_hide(kPutAway);
    for (int slot = 0, n = rac4::mobys(mod_); slot < n; ++slot) put_away(slot);
    tick();
    return "";
}

// It is not seen and nothing meets it. Who could fight does nothing either; the rest goes on, for the level counts on it.
void Flat::put_away(int slot) {
    if (!theirs_(slot)) return;
    const auto& memory = mod_.memory();
    const gaddr at = rac4::moby_in(mod_, slot);
    const int oclass = memory.read<std::uint16_t>(at + rac4::kClass);
    if (!away_.count(slot)) {
        const Class* const who = find_class(oclass);
        away_[slot] = {oclass, memory.read<std::uint16_t>(at + rac4::kMode), memory.read<gaddr>(at + rac4::kHits), memory.read<gaddr>(at + rac4::kUpdate), who && has_mind(*who)};
    }
    const Away& each = away_[slot];
    memory.write<std::uint16_t>(at + rac4::kMode, memory.read<std::uint16_t>(at + rac4::kMode) | rac4::kUnseen);
    memory.write<gaddr>(at + rac4::kHits, 0);
    if (each.stopped) memory.write<gaddr>(at + rac4::kUpdate, 0);
}

// The game reads the field's ground for the level's.
void Flat::seat() {
    const auto& memory = mod_.memory();
    const gaddr where = mod_.relocate(rac4::kHitRecord), own = memory.read<gaddr>(where);
    if (own == ground_ || own < kHead || own >= kRam) return;
    const auto change = [&](gaddr at, std::uint32_t to) {
        changed_.emplace_back(at, memory.read<std::uint32_t>(at));
        memory.write<std::uint32_t>(at, to);
    };
    const gaddr head = own - kHead;
    if (memory.read<std::uint32_t>(head) == kHead)
        for (const gaddr list : {kHeroStops, kCameraStops})
            if (const auto at = memory.read<std::uint32_t>(head + list); at && at < kRam - head) change(head + at, 0);
    change(where, ground_);
}

void Flat::tick() {
    if (!on_) return;
    seat();
    // Those the level makes meanwhile are put away when they could fight.
    const auto& memory = mod_.memory();
    for (int slot = 0, n = rac4::mobys(mod_); slot < n; ++slot) {
        const gaddr at = rac4::moby_in(mod_, slot);
        const int oclass = memory.read<std::uint16_t>(at + rac4::kClass);
        const auto known = away_.find(slot);
        // Another has the slot since.
        if (known != away_.end() && (known->second.oclass != oclass || memory.read<std::uint8_t>(at + rac4::kState) >= rac4::kDead)) away_.erase(known);
        const Class* const who = away_.count(slot) ? nullptr : find_class(oclass);
        if (away_.count(slot) || (who && has_mind(*who))) put_away(slot);
    }
}

void Flat::leave() {
    if (!on_) return;
    const auto& memory = mod_.memory();
    for (const auto& [slot, each] : away_) {
        const gaddr at = rac4::moby_in(mod_, slot);
        if (memory.read<std::uint8_t>(at + rac4::kState) >= rac4::kDead || memory.read<std::uint16_t>(at + rac4::kClass) != each.oclass) continue;
        memory.write<std::uint16_t>(at + rac4::kMode, each.mode);
        memory.write<gaddr>(at + rac4::kHits, each.hits);
        if (each.stopped) memory.write<gaddr>(at + rac4::kUpdate, each.update);
    }
    for (auto each = changed_.rbegin(); each != changed_.rend(); ++each) memory.write<std::uint32_t>(each->first, each->second);
    mod_.prop_remove(prop_);
    mod_.level_hide(0);
    forget();
}

void Flat::forget() {
    on_ = false;
    prop_ = -1;
    ground_ = 0;
    changed_.clear();
    away_.clear();
}

}  // namespace sandbox
