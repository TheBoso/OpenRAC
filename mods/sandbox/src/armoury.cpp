#include "armoury.hpp"

#include <algorithm>
#include <cstdint>

#include "shared.hpp"

namespace sandbox {
namespace {

using annihilation::Shared;
using annihilation::shared;
using openrac::gaddr;

constexpr gaddr kTable = 0x002C5600;     // weapon_table, where Veldin has it: a row for each item, and for each level of a weapon
constexpr int kTableLevel = 1, kItems = 156;
constexpr gaddr kRowSize = 0xF0, kName = 0x04, kClass = 0x10, kNote = 0x3E, kMostAmmo = 0x8A;
constexpr gaddr kRows = 0x001425C0;      // item_weapon_rows: which row a weapon is at now
constexpr gaddr kAmmo = 0x001427F0;      // item_ammo
constexpr gaddr kOwned = 0x00142CA0;     // item_owned
constexpr gaddr kXp = 0x00142DE0;        // item_xp, in parts of 32
constexpr gaddr kXpUntil = 0x68;         // of a row: all the experience to leave that level
constexpr gaddr kHeld = 0x001A5E08;      // the item in the hero's hand
constexpr int kWrench = 9, kLevelsMost = 8, kClassMost = 0x3000;
constexpr int kTidy = 600;               // letters of a description, at most

// The game's texts have bytes of their own, for colours and buttons.
std::string plain(const openrac::Memory& memory, gaddr at) {
    std::string text;
    if (at < 0x1000 || at >= 0x02000000) return text;
    for (gaddr i = 0; i < kTidy; ++i) {
        const auto c = memory.read<std::uint8_t>(at + i);
        if (c == 0) break;
        if (c >= 0x20 && c < 0x7F) text += static_cast<char>(c);
        else if (c == '\n' || c == 1) text += ' ';
    }
    while (!text.empty() && text.back() == ' ') text.pop_back();
    return text;
}

}  // namespace

gaddr Armoury::row(int item) const { return mod_.relocate_level(kTableLevel, kTable) + static_cast<gaddr>(item) * kRowSize; }

const std::vector<Arm>& Armoury::all() {
    if (!all_.empty()) return all_;
    const auto text = shared<gaddr (*)(int)>(mod_, Shared::TextGet);
    const auto& memory = mod_.memory();
    // Where the table is not what is known of it, nothing is.
    if (!text || row(0) == 0 || memory.read<std::uint32_t>(row(39)) == 0 || memory.read<std::uint8_t>(row(40) + 1) != 1 || memory.read<std::uint8_t>(row(46) + 1) != 7) return all_;
    for (int item = 0; item < kItems; ++item) {
        const gaddr at = row(item);
        const int name = memory.read<std::int32_t>(at + kName), oclass = memory.read<std::int32_t>(at + kClass);
        if (name <= 0 || oclass <= 0 || oclass > kClassMost || memory.read<std::uint8_t>(at + 1) != 0) continue;
        Arm arm;
        arm.item = item;
        arm.oclass = oclass;
        arm.weapon = memory.read<std::uint8_t>(at) == 1;
        arm.name = plain(memory, text(name));
        if (const int note = memory.read<std::uint16_t>(at + kNote); note > 0 && note != 0xFFFF) arm.note = plain(memory, text(note));
        while (arm.weapon && arm.levels < kLevelsMost && item + arm.levels < kItems && memory.read<std::uint8_t>(row(item + arm.levels) + 1) == arm.levels) ++arm.levels;
        if (!arm.name.empty()) all_.push_back(std::move(arm));
    }
    // The weapons first.
    std::stable_sort(all_.begin(), all_.end(), [](const Arm& a, const Arm& b) { return a.weapon && !b.weapon; });
    return all_;
}

bool Armoury::has(const Arm& arm) const { return arm.item == kWrench || mod_.memory().read<std::uint8_t>(kOwned + static_cast<gaddr>(arm.item)) != 0; }

int Armoury::level(const Arm& arm) const {
    const int at = mod_.memory().read<std::uint8_t>(kRows + static_cast<gaddr>(arm.item)) - arm.item;
    return at >= 0 && at < arm.levels ? at + 1 : 1;
}

void Armoury::give(const Arm& arm) const {
    if (!has(arm))
        if (const auto give = shared<void (*)(int)>(mod_, Shared::ItemGive)) give(arm.item);
    if (const auto most = mod_.memory().read<std::uint16_t>(row(arm.item) + kMostAmmo); arm.weapon && most && most != 0xFFFF)
        mod_.memory().write<std::int32_t>(kAmmo + static_cast<gaddr>(arm.item) * 4, mod_.memory().read<std::uint16_t>(row(arm.item + level(arm) - 1) + kMostAmmo));
    if (!arm.weapon) return;
    if (const auto request = shared<void (*)(int)>(mod_, Shared::ItemRequest)) request(arm.item);
}

void Armoury::raise(const Arm& arm, int to) const {
    if (arm.levels < 2) return;
    mod_.memory().write<std::uint8_t>(kRows + static_cast<gaddr>(arm.item), static_cast<std::uint8_t>(arm.item + std::clamp(to, 1, arm.levels) - 1));
    give(arm);
}

void Armoury::set_level(const Arm& arm, int to) const {
    if (arm.levels > 1) mod_.memory().write<std::uint8_t>(kRows + static_cast<gaddr>(arm.item), static_cast<std::uint8_t>(arm.item + std::clamp(to, 1, arm.levels) - 1));
}

void Armoury::show_progress(const Arm& arm, float part) const {
    const auto& memory = mod_.memory();
    const int at = level(arm);
    const auto until = [&](int one) { return memory.read<std::int32_t>(row(arm.item + one - 1) + kXpUntil); };
    const int from = at > 1 ? until(at - 1) : 0, to = until(at);
    if (to > from) memory.write<std::int32_t>(kXp + static_cast<gaddr>(arm.item) * 4, static_cast<std::int32_t>((static_cast<float>(from) + static_cast<float>(to - from) * std::clamp(part, 0.0f, 1.0f)) * 32.0f));
}

const Arm* Armoury::find(int item) const {
    const auto at = std::find_if(all_.begin(), all_.end(), [item](const Arm& each) { return each.item == item; });
    return at == all_.end() ? nullptr : &*at;
}

int Armoury::held() const { return mod_.memory().read<std::int32_t>(kHeld); }
int Armoury::ammo(const Arm& arm) const { return mod_.memory().read<std::int32_t>(kAmmo + static_cast<gaddr>(arm.item) * 4); }
void Armoury::set_ammo(const Arm& arm, int to) const { mod_.memory().write<std::int32_t>(kAmmo + static_cast<gaddr>(arm.item) * 4, to); }

int Armoury::most_ammo(const Arm& arm) const {
    const int most = mod_.memory().read<std::uint16_t>(row(arm.item + level(arm) - 1) + kMostAmmo);
    return most == 0xFFFF ? 0 : most;
}

void Armoury::fill() const {
    const auto& memory = mod_.memory();
    for (const Arm& arm : all_) {
        if (!arm.weapon || !has(arm)) continue;
        const auto most = memory.read<std::uint16_t>(row(arm.item + level(arm) - 1) + kMostAmmo);
        const gaddr at = kAmmo + static_cast<gaddr>(arm.item) * 4;
        if (most && most != 0xFFFF && memory.read<std::int32_t>(at) < most) memory.write<std::int32_t>(at, most);
    }
}

void Armoury::tick(bool endless) {
    if (endless && ++ticks_ % 4 == 0 && !all().empty()) fill();
}

}  // namespace sandbox
