#include "world.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <utility>

#include "arena_memory.hpp"
#include "catalogue.hpp"
#include "grid.hpp"
#include "track.hpp"

namespace annihilation {
namespace {

using namespace level7;

// coll_line_result: the first word of it is where the level's collision is. Before that are its own place,
// and those of two lists of what stops only the hero and what may stop only the camera.
constexpr gaddr kGround = 0x001E8C00;
constexpr std::uint32_t kGroundHead = 0x40;
constexpr gaddr kHeroStops = 4, kCameraStops = 8;
constexpr gaddr kRam = 0x02000000;

// A moby's record in the level, below 0 for one that was made since; and that it is not to be seen.
constexpr gaddr kPlacedAs = 0xB2;
constexpr std::uint16_t kUnseen = 0x41;
constexpr gaddr kLitBy = 0x38, kLitRound = 0x3C; // which of the lights, and the colour all round it
constexpr int kHero = 0;                         // its class
constexpr float kWellUnder = 12.0f;              // units under all of the ground
constexpr float kWorldEnds = 3.0f;               // just over where the game has no world any more, and starts its level again
constexpr float kCanyonLow = 420.5f;             // the lava
constexpr std::uint32_t kLightSize = 0x40;
// The arena's level is in two parts, of which one is loaded, and its crates and most effects are nothing to the
// game where the other would be (level_chunk_is_current_at): half of a planet, unless there is only one.
constexpr gaddr kParts = 0x001F2140 + 0x0C;
constexpr gaddr light_at(std::size_t set) { return kLights + static_cast<gaddr>(set) * kLightSize; }
constexpr std::uint32_t kEverything = OPENRAC_LEVEL_SKY | OPENRAC_LEVEL_TERRAIN | OPENRAC_LEVEL_TIES | OPENRAC_LEVEL_SHRUBS;

}  // namespace

float World::lowest() const { return there_ ? low_ : kCanyonLow; }

int World::ready() const { return blocks_.empty() ? 0 : static_cast<int>(next_ * 100 / blocks_.size()); }

bool World::prepare(int planet) {
    if (planet == planet_ && !level_) return true;
    if (planet != planet_) {
        if (there_) leave();
        planet_ = planet;
        level_.reset();
        blocks_.clear();
        files_.clear();
        next_ = 0;
        read_ = false;
        problem_.clear();
        ground_ = {};
        tree_.clear();
        if (planet == 0) return true;
        level_ = works() ? scenery_.whole(planet) : nullptr;
        if (!level_) {
            problem_ = works() ? std::string(level_name(planet)) + " is not among this player's levels." : "This OpenRAC cannot show another planet: it needs an update.";
            return true;
        }
        arrival_ = level_->arrival();
        air_ = level_->air();
        blocks_ = level_->blocks();
        return false;
    }
    if (!read_) {
        read_ground();
        read_ = true;
        return false;
    }
    if (next_ < blocks_.size()) {
        // As many as there is time for in a frame.
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(12);
        do {
            if (std::string file = scenery_.block(planet_, blocks_[next_]); !file.empty()) files_.push_back(std::move(file));
        } while (++next_ < blocks_.size() && std::chrono::steady_clock::now() < until);
        return false;
    }
    level_.reset();
    return true;
}

void World::read_ground() {
    Grid grid;
    float low = 1e9f;
    level_->faces([&](const Vec& a, const Vec& b, const Vec& c, std::uint8_t surface) {
        grid.add(a, b, c, surface);
        low = std::min({low, a.z, b.z, c.z});
        const auto first = static_cast<std::uint32_t>(ground_.corners.size());
        for (const Vec& each : {a, b, c}) ground_.corners.push_back(each - arrival_);
        ground_.faces.push_back({{first, first + 1, first + 2}, false, surface});
    });
    ground_.bundle();
    tree_ = grid.bytes();
    if (tree_.empty()) problem_ = std::string(level_name(planet_)) + " has no ground that can come here.";
    // Its own settings may say a fall ends sooner.
    low_ = std::max({low - kWellUnder, air_ && air_->low < arrival_.z ? air_->low : -1e9f, kWorldEnds});
    if (grid.left_out() > 0) mod_.info("planet: " + std::to_string(grid.left_out()) + " faces of its ground had no room");
}

void World::change(gaddr at, std::uint32_t to) {
    changed_.push_back({at, mod_.memory().read<std::uint32_t>(at)});
    mod_.memory().write<std::uint32_t>(at, to);
}

// The game reads the planet's ground for the canyon's from here on.
bool World::lay_ground() {
    const auto& memory = mod_.memory();
    // A head, a list of nothing, and the ground.
    constexpr std::uint32_t kNothing = 0x20;
    const gaddr block = mod_.level_block(static_cast<std::uint32_t>(kGroundHead + tree_.size() + kNothing));
    if (!block) return false;
    const auto none = static_cast<std::uint32_t>(kGroundHead + tree_.size());
    std::memset(memory.pointer(block), 0, kGroundHead);
    std::memset(memory.pointer(block + none), 0, kNothing);
    memory.write<std::uint32_t>(block, kGroundHead);
    memory.write<std::uint32_t>(block + kHeroStops, none);
    memory.write<std::uint32_t>(block + kCameraStops, none);
    std::memcpy(memory.pointer(block + kGroundHead), tree_.data(), tree_.size());
    ground_at_ = block + kGroundHead;
    seat_ground();
    return true;
}

// The game loads the arena's own ground again as a round of it begins, with all that belongs to it.
void World::seat_ground() {
    const auto& memory = mod_.memory();
    const gaddr own = memory.read<gaddr>(kGround);
    if (own == ground_at_ || own < kGroundHead || own >= kRam) return;
    changed_.clear();
    // Nothing of the canyon's own stops anybody either.
    const gaddr head = own - kGroundHead;
    for (const gaddr list : {kHeroStops, kCameraStops})
        if (const auto at = memory.read<std::uint32_t>(head + list); at && at < kRam - head) change(head + at, 0);
    change(kGround, ground_at_);
}

// The arena's own mobys: all that were there before the course.
void World::hide_canyon() {
    const auto& memory = mod_.memory();
    for (gaddr at = memory.read<gaddr>(kMobys), end = memory.read<gaddr>(kMobysEnd); at < end; at += 0x100) {
        if (memory.read<std::uint8_t>(at + kState) >= 0x80 || memory.read<std::uint16_t>(at + kClass) == kHero || memory.read<std::int16_t>(at + kPlacedAs) < 0) continue;
        hidden_.push_back({at, memory.read<std::uint16_t>(at + kMode), memory.read<gaddr>(at + kHits), memory.read<std::uint32_t>(at + kLitBy), memory.read<std::uint32_t>(at + kLitRound)});
    }
}

bool World::enter() {
    if (there_) return true;
    if (planet_ == 0) return true;
    if (!problem_.empty()) return false;
    if (!lay_ground()) {
        problem_ = "The level has no room for the ground of " + std::string(level_name(planet_)) + ".";
        return false;
    }
    there_ = true;
    Track::set_origin(&arrival_);
    char sky[40];
    std::snprintf(sky, sizeof sky, "levels:level_%02d/sky.glb", planet_);
    mod_.level_hide(kEverything);
    mod_.level_sky(sky);
    if (air_) {
        openrac_air air{};
        air.size = sizeof air;
        air.flags = OPENRAC_AIR_FOG | OPENRAC_AIR_BACKGROUND;
        std::copy(air_->fog, air_->fog + 3, air.fog_colour);
        std::copy(air_->background, air_->background + 3, air.background);
        air.fog_near = air_->near;
        air.fog_far = air_->far;
        air.fog_thickness = air_->thick;
        air.weight = 1;
        mod_.scene_air(&air);
    }
    constexpr float kAsItIs[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    for (const std::string& file : files_) {
        const int prop = mod_.prop_create(file);
        if (prop < 0) continue;
        props_.push_back(prop);
        mod_.prop_pose_baked(prop, kAsItIs);
    }
    hide_canyon();
    for (std::size_t i = 0; air_ && i < air_->lights.size(); ++i) std::memcpy(lights_.emplace_back().data(), mod_.memory().pointer(light_at(i)), kLightSize);
    tick();
    mod_.info(std::string("on ") + level_name(planet_) + ": " + std::to_string(props_.size()) + " blocks of " + std::to_string(files_.size()) + ", " +
              std::to_string(tree_.size() / 1024) + " KB of ground, " + std::to_string(hidden_.size()) + " mobys put away");
    return true;
}

// Whoever is there is lit as on the planet. The game has the canyon's lights again when it loads them again,
// and changes some of them itself, which it may.
void World::light() {
    const auto& memory = mod_.memory();
    for (std::size_t i = 0; i < lights_.size(); ++i)
        if (void* at = memory.pointer(light_at(i)); std::memcmp(at, lights_[i].data(), kLightSize) == 0) std::memcpy(at, air_->lights[i].data(), kLightSize);
}

// The game's own code may show one of them again.
void World::tick() {
    if (!there_) return;
    seat_ground();
    light();
    if (const auto parts = mod_.memory().read<std::uint32_t>(kParts)) {
        parts_ = parts;
        mod_.memory().write<std::uint32_t>(kParts, 0);
    }
    const auto& memory = mod_.memory();
    for (const Hidden& each : hidden_) {
        memory.write<std::uint16_t>(each.at + kMode, memory.read<std::uint16_t>(each.at + kMode) | kUnseen);
        memory.write<gaddr>(each.at + kHits, 0);
        // OpenRAC lights whoever comes from another level as it finds one of the arena's own.
        if (!air_ || !air_->colour) continue;
        memory.write<std::uint32_t>(each.at + kLitBy, 0);
        memory.write<std::uint32_t>(each.at + kLitRound, air_->colour);
    }
}

void World::leave() {
    if (!there_) return;
    const auto& memory = mod_.memory();
    for (const Hidden& each : hidden_) {
        if (memory.read<std::uint8_t>(each.at + kState) >= 0x80) continue;
        memory.write<std::uint16_t>(each.at + kMode, each.mode);
        memory.write<gaddr>(each.at + kHits, each.hits);
        memory.write<std::uint32_t>(each.at + kLitBy, each.light);
        memory.write<std::uint32_t>(each.at + kLitRound, each.colour);
    }
    for (std::size_t i = 0; i < lights_.size(); ++i) std::memcpy(memory.pointer(light_at(i)), lights_[i].data(), kLightSize);
    if (parts_) memory.write<std::uint32_t>(kParts, std::exchange(parts_, 0));
    for (auto each = changed_.rbegin(); each != changed_.rend(); ++each) memory.write<std::uint32_t>(each->at, each->was);
    for (const int prop : props_) mod_.prop_remove(prop);
    mod_.level_sky("");
    mod_.level_hide(0);
    mod_.scene_air(nullptr);
    forget();
}

void World::forget() {
    there_ = false;
    props_.clear();
    changed_.clear();
    hidden_.clear();
    lights_.clear();
    parts_ = 0;
    Track::set_origin(nullptr);
}

}  // namespace annihilation
