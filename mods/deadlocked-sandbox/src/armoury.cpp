#include "armoury.hpp"

#include <algorithm>
#include <iterator>

#include "rac4.hpp"

namespace sandbox {
namespace {

using openrac::gaddr;

// The game's functions, by the decomp's names.
constexpr gaddr kWeaponDef = 0x00548D28;         // weapon_def_get(item, level)
constexpr gaddr kWeaponGive = 0x00548DF8;        // weapon_give(inventory, item, level, force, skip existing)
constexpr gaddr kSetLevel = 0x00547C90;          // weapon_set_level(inventory, item, level from 0)
constexpr gaddr kMaxAmmo = 0x00547E30;           // weapon_get_max_ammo(inventory, item)
constexpr gaddr kSetAmmo = 0x00547DC8;           // weapon_set_ammo(inventory, item, ammo)
constexpr gaddr kCurrent = 0x004A7DB0;           // weapon_get_current(player)
constexpr gaddr kSetCurrent = 0x004A7DD0;        // weapon_set_current(player, item, not in the hand)
constexpr gaddr kAlphaAllows = 0x0054A0C0;       // alpha_mod_allows_weapon(item, mod)
constexpr gaddr kAlphaAdd = 0x00549D20;          // alpha_mod_add(inventory, mod, popup or -1, item to fit it to)
constexpr gaddr kOmegaAllows = 0x0054A190;       // omega_mod_allows_weapon(item, mod)
constexpr gaddr kOmegaUnlock = 0x00549DC0;       // omega_mod_unlock(inventory, mod, popup or -1, item to fit it to)

// Of an inventory: an entry for each item, and what is in one.
constexpr gaddr kItems = 0xA30, kItemSize = 0x44, kAmmo = 0x2, kAlphas = 0x14;
constexpr int kAlphaPlaces = 10, kLevels = 10;
constexpr gaddr kDefClass = 0x20;                // of weapon_def_get's

struct Known {
    int item;
    bool weapon;
    const char* name;
    const char* note;
};
constexpr Known kArms[] = {
    {2, true, "Dual Vipers", "Twin pistols with a high rate of fire"},
    {3, true, "Magma Cannon", "Short range blast of magma"},
    {4, true, "The Arbiter", "Rocket launcher"},
    {5, true, "Fusion Rifle", "Long range rifle with a scope"},
    {6, true, "Hunter Mine Launcher", "Mines that go after enemies"},
    {7, true, "B6-Obliterator", "Lobs bombs in an arc"},
    {8, true, "Holoshield Launcher", "Shields to stand behind"},
    {9, true, "Mini Turret Launcher", "Turrets that fight for you"},
    {10, true, "The Harbinger", "Calls down a strike from above"},
    {15, true, "Scorpion Flail", "Close range flail with shock waves"},
    {1, false, "OmniWrench", "Ratchet's wrench"},
    {11, false, "Cable Launcher", "Used by the combat bots"},
    {12, false, "EMP", "Used by the combat bots"},
    {13, false, "Hacker Ray", "Opens hacker locks"},
    {14, false, "Swingshot", "Swings from and pulls to targets"},
    {16, false, "Shield Link", "Used by the combat bots"},
    {17, false, "Charge Boots", "Charges along the ground"},
    {18, false, "Gravity Boots", "Walks on magnetic surfaces"},
};

}  // namespace

gaddr Armoury::inventory() const {
    const gaddr hero = rac4::hero(mod_);
    return hero ? rac4::word(mod_, hero + rac4::kHeroInventory) : 0;
}

gaddr Armoury::entry(int item) const {
    const gaddr all = inventory();
    return all ? all + kItems + static_cast<gaddr>(item) * kItemSize : 0;
}

const std::vector<Arm>& Armoury::all() {
    if (!all_.empty() || !inventory()) return all_;
    const auto def = rac4::game<gaddr (*)(int, int)>(mod_, kWeaponDef);
    if (!def) return all_;
    for (const Known& each : kArms) {
        const gaddr at = def(each.item, 0);
        if (at) all_.push_back({each.item, mod_.memory().read<std::int16_t>(at + kDefClass), each.weapon, each.weapon ? kLevels : 1, each.name, each.note});
    }
    return all_;
}

bool Armoury::has(const Arm& arm) const {
    const gaddr at = entry(arm.item);
    return at && mod_.memory().read<std::int16_t>(at) >= 0;
}

int Armoury::level(const Arm& arm) const {
    const gaddr at = entry(arm.item);
    return at ? std::max(0, static_cast<int>(mod_.memory().read<std::int16_t>(at))) + 1 : 1;
}

void Armoury::fill(const Arm& arm) const {
    const auto most = rac4::game<int (*)(gaddr, int)>(mod_, kMaxAmmo);
    const auto set = rac4::game<void (*)(gaddr, int, int)>(mod_, kSetAmmo);
    const gaddr at = entry(arm.item);
    if (!arm.weapon || !most || !set || !at) return;
    const int full = static_cast<std::int16_t>(most(inventory(), arm.item));
    if (mod_.memory().read<std::int16_t>(at + kAmmo) < full) set(inventory(), arm.item, full);
}

void Armoury::give(const Arm& arm) const {
    const auto give = rac4::game<void (*)(gaddr, int, int, int, int)>(mod_, kWeaponGive);
    if (!inventory() || !give) return;
    if (!has(arm)) give(inventory(), arm.item, 0, 1, 0);
    fill(arm);
    if (!arm.weapon) return;
    if (const auto hold = rac4::game<int (*)(int, int, int)>(mod_, kSetCurrent)) hold(0, arm.item, 0);
}

void Armoury::raise(const Arm& arm, int to) const {
    give(arm);
    if (const auto set = rac4::game<void (*)(gaddr, int, int)>(mod_, kSetLevel); set && inventory()) set(inventory(), arm.item, std::clamp(to, 1, arm.levels) - 1);
    fill(arm);
}

void Armoury::fill() const {
    for (const Arm& arm : all_)
        if (arm.weapon && has(arm)) fill(arm);
}

std::string Armoury::fit(const WeaponMod& mod) const {
    const auto current = rac4::game<int (*)(int)>(mod_, kCurrent);
    const bool alpha = mod.sort == WeaponMod::Sort::Alpha;
    const auto allows = rac4::game<int (*)(int, int)>(mod_, alpha ? kAlphaAllows : kOmegaAllows);
    const auto add = rac4::game<void (*)(gaddr, int, int, int)>(mod_, alpha ? kAlphaAdd : kOmegaUnlock);
    if (!current || !allows || !add || !inventory()) return "Cannot fit mods right now.";
    const int item = current(0);
    const auto arm = std::find_if(all_.begin(), all_.end(), [item](const Arm& each) { return each.item == item; });
    if (arm == all_.end() || !arm->weapon) return "Hold a weapon first.";
    if (!allows(item, mod.number)) return arm->name + " does not take the " + mod.name + ".";
    if (alpha) {
        int free = 0;
        const int places = mod_.memory().read<std::int32_t>(mod_.relocate(rac4::kIsMultiplayer)) ? kAlphaPlaces : std::min(level(*arm), kAlphaPlaces);
        for (gaddr i = 0; i < static_cast<gaddr>(places); ++i) free += mod_.memory().read<std::uint8_t>(entry(item) + kAlphas + i * 4) == 0;
        if (free == 0) return "No free mod slot: raise the level of the " + arm->name + " first.";
    }
    add(inventory(), mod.number, -1, item);
    fill(*arm);
    return std::string(mod.name) + " fitted to the " + arm->name;
}

void Armoury::heal() const {
    const auto& memory = mod_.memory();
    for (const gaddr hero : rac4::heroes(mod_)) memory.write<float>(hero + rac4::kHeroHealth, memory.read<float>(hero + rac4::kHeroMaxHealth));
}

void Armoury::tick(bool endless) {
    if (endless && ++ticks_ % 30 == 0 && !all().empty()) fill();
}

}  // namespace sandbox
