#include "loadout.hpp"

#include <algorithm>
#include <cstring>

#include "shared.hpp"

namespace sandbox {
namespace {

using openrac::gaddr;

// save_global_section_table and save_level_section_table of the PAL disc's boot program, but for the level being played,
// the clock and the options: those stay as they are. Of the second, one for each of so many levels.
struct Part {
    gaddr at;
    std::uint32_t size;
};
constexpr Part kGlobal[] = {
    {0x142660, 0x80},  {0x1D5528, 0x4},    {0x1D4C38, 0x4},  {0x1426E0, 0x110}, {0x1D5468, 0x13},  {0x1D54B0, 0x20}, {0x1427F0, 0x270}, {0x142CA0, 0x9C},
    {0x142D40, 0x9C},  {0x142DE0, 0x270},  {0x1D54D8, 0x40}, {0x1D4C60, 0x20},  {0x1D5530, 0x3C},  {0x143050, 0xF0}, {0x143230, 0x720}, {0x1A7E18, 0x10B0},
    {0x1A7C10, 0x204}, {0x1A74C0, 0x750},  {0x1425C0, 0xA0}, {0x1D4C40, 0x1C},  {0x1D5498, 0x13},  {0x1A2018, 0x10C}, {0x142A60, 0x9C}, {0x142B00, 0x9C},
    {0x142BA0, 0x100}, {0x1D54D0, 0x4},    {0x1D4BE8, 0x28}, {0x1A1F18, 0x100}, {0x1D4CA0, 0x4},   {0x1A8EC8, 0x320}, {0x1D5598, 0x4},  {0x1D4C80, 0x20},
    {0x1D55A0, 0xC},   {0x1D55B0, 0x6},    {0x143B30, 0xC0}, {0x143BF0, 0xC0},  {0x143CB0, 0xC0}, {0x143954, 0x2},
};
constexpr int kLevels = 37;
constexpr Part kEachLevel[] = {{0x1D5570, 0x1}, {0x1A9318, 0x800}, {0x1BBB18, 0x8}, {0x1BBC40, 0x10}, {0x1BBE90, 0x400}, {0x143D70, 0x4}, {0x1C5290, 0x40}, {0x1A91E8, 0x4}, {0x1A9280, 0x4}};

constexpr gaddr kBolts = 0x142660, kMostHealth = 0x142668, kRecent = 0x142670, kXp = 0x142694, kArmourWorn = 0x1426A0, kArmourKept = 0x1426D8, kBonusHealth = 0x1426B0;
constexpr gaddr kRows = 0x1425C0, kFlags = 0x142A60, kOwned = 0x142CA0, kNew = 0x142D40, kItemXp = 0x142DE0, kAmmo = 0x1427F0, kEquipped = 0x1D4C40, kBoots = 0x1D4C44, kRing = 0x1D4C60, kSecondRing = 0x1D4C80;
// By these two, story_flags 83 and D7, the arena's bosses are as strong as the hero was as he came, once those are known. By more
// health than the game ever gives him theirs would be below 0, and they die at once.
constexpr gaddr kArenaHealth = 0x1426E0 + 0x83, kArenaArmour = 0x1426E0 + 0xD7;
constexpr gaddr kHelp = 0x143954;            // the options for its text and its voice
constexpr gaddr kShipPrompt = 0x1D5533;       // ship_board_prompt_enabled
constexpr gaddr kVisited = 0x1D5570, kSeen = 0x142BA0;
constexpr std::uint32_t kSeenSize = 0x100;
constexpr int kItems = 156, kWrench = 9;
// The packs, the suit and what the game counts as an item without its being one: the cameras' options.
constexpr int kStays[] = {2, 3, 6, kWrench, 23, 36, 37, 38};

bool stays(int item) { return std::find(std::begin(kStays), std::end(kStays), item) != std::end(kStays); }

}  // namespace

void Loadout::keep() {
    kept_.clear();
    const auto take = [this](gaddr at, std::size_t size) {
        std::vector<std::uint8_t> part(size);
        std::memcpy(part.data(), mod_.memory().pointer(at), size);
        kept_.push_back(std::move(part));
    };
    for (const Part& each : kGlobal) take(each.at, each.size);
    for (const Part& each : kEachLevel) take(each.at, static_cast<std::size_t>(each.size) * kLevels);
}

void Loadout::give_back(int there) {
    if (!kept()) return;
    const auto put = [this](gaddr at, const std::uint8_t* from, std::size_t size) { std::memcpy(mod_.memory().pointer(at), from, size); };
    std::size_t i = 0;
    for (const Part& each : kGlobal) {
        const auto& part = kept_[i++];
        put(each.at, part.data(), part.size());
    }
    for (const Part& each : kEachLevel) {
        const auto& part = kept_[i++];
        for (int level = 0; level < kLevels; ++level)
            if (level != there) put(each.at + static_cast<gaddr>(level) * each.size, part.data() + static_cast<std::size_t>(level) * each.size, each.size);
    }
}

void Loadout::take_gadgets(const std::vector<int>& but) const {
    const auto& memory = mod_.memory();
    for (int item = 0; item < kItems; ++item)
        if (!stays(item) && std::find(but.begin(), but.end(), item) == but.end()) memory.write<std::uint8_t>(kOwned + static_cast<gaddr>(item), 0);
    // Nor does he hold one of those still.
    if (const int held = memory.read<std::int32_t>(kEquipped); held >= 0 && held < kItems && !memory.read<std::uint8_t>(kOwned + static_cast<gaddr>(held)))
        if (const auto request = annihilation::shared<void (*)(int)>(mod_, annihilation::Shared::ItemRequest)) request(kWrench);
    // The next levels of a weapon are items of their own, which the row of the first names.
    for (gaddr slot = 0; slot < 8; ++slot)
        for (const gaddr ring : {kRing, kSecondRing}) {
            const int item = memory.read<std::int32_t>(ring + slot * 4);
            if (item > 0 && item < kItems && !memory.read<std::uint8_t>(kOwned + static_cast<gaddr>(item))) memory.write<std::int32_t>(ring + slot * 4, 0);
        }
}

void Loadout::strip() {
    const auto& memory = mod_.memory();
    take_gadgets({});
    for (gaddr item = 0; item < kItems; ++item) {
        memory.write<std::uint8_t>(kRows + item, static_cast<std::uint8_t>(item));
        memory.write<std::uint8_t>(kNew + item, 0);
        memory.write<std::uint8_t>(kFlags + item, 0);
        memory.write<std::uint32_t>(kItemXp + item * 4, 0);
        memory.write<std::uint32_t>(kAmmo + item * 4, 0);
    }
    for (gaddr slot = 0; slot < 8; ++slot)
        for (const gaddr list : {kRing, kSecondRing, kRecent}) memory.write<std::int32_t>(list + slot * 4, 0);
    memory.write<std::int32_t>(kEquipped, kWrench);
    if (!stays(memory.read<std::int32_t>(kBoots))) memory.write<std::int32_t>(kBoots, 0);
    memory.write<std::uint16_t>(kArmourWorn, 0);
    memory.write<std::uint16_t>(kArmourKept, 0);
    memory.write<std::uint32_t>(kXp, 0);
    for (gaddr i = 0; i < 10; ++i) memory.write<std::uint8_t>(kBonusHealth + i, 0);
    memory.write<std::int32_t>(kMostHealth, 100);
    set_bolts(0);
    memory.write<std::uint8_t>(kArenaHealth, 50);
    memory.write<std::uint8_t>(kArenaArmour, 0);
    // What it teaches is of the story, and its box would cover the run's own.
    memory.write<std::uint16_t>(kHelp, 0);
    if (const auto request = annihilation::shared<void (*)(int)>(mod_, annihilation::Shared::ItemRequest)) request(kWrench);
}

void Loadout::set_bolts(int bolts) const { mod_.memory().write<std::int32_t>(kBolts, bolts); }
int Loadout::bolts() const { return mod_.memory().read<std::int32_t>(kBolts); }

void Loadout::skip_scenes() const {
    for (gaddr level = 0; level < kLevels; ++level) mod_.memory().write<std::uint8_t>(kVisited + level, 1);
    // And the messages and the films between two planets, one of which cannot be skipped.
    std::memset(mod_.memory().pointer(kSeen), 0xFF, kSeenSize);
}

void Loadout::close_ship() const { mod_.memory().write<std::uint8_t>(kShipPrompt, 0); }

}  // namespace sandbox
