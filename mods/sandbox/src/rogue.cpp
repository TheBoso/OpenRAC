#include "rogue.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <stdexcept>
#include <utility>

#include "json.hpp"

namespace sandbox::rogue {
namespace {

namespace json = annihilation::json;

constexpr double kEachMinute = 0.0506, kEachPlanet = 1.15, kEachLevel = 0.33;
constexpr int kEnemyLevelMost = 99;
constexpr float kHealthEach = 0.30f, kDamageEach = 0.20f;   // of an enemy's own, with each level
constexpr float kHerosDamageEach = 0.10f;
constexpr int kHerosHealth = 100, kHerosHealthEach = 12;
constexpr float kRests = 6.0f;                 // seconds without a hit, until what heals by itself does
constexpr float kMostHealth = 32000.0f;        // the game keeps it in 16 bits
constexpr double kBoltsEach = 8.0, kXpEach = 0.3, kFirstLevel = 20.0, kXpGrows = 1.55;
constexpr std::size_t kPastMost = 12;
constexpr int kInfusionEach = 30;

// Above 1 something is certain, and every further one adds less.
float fades(float each, int count) { return count <= 0 ? 0.0f : 1.0f - 1.0f / (1.0f + each * static_cast<float>(count)); }

template <class T>
const T& pick(const std::vector<T>& all, Dice& dice) {
    return all[static_cast<std::size_t>(dice.below(static_cast<int>(all.size())))];
}

}  // namespace

// ---- chance ------------------------------------------------------------------------------------------------

std::uint64_t Dice::next() {
    std::uint64_t z = at_ += 0x9E3779B97F4A7C15ull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

float Dice::part() { return static_cast<float>(next() >> 40) / static_cast<float>(1u << 24); }
int Dice::below(int count) { return count <= 1 ? 0 : static_cast<int>(next() % static_cast<std::uint64_t>(count)); }

namespace {
// None that look alike.
constexpr char kLetters[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
}

std::string seed_text(std::uint64_t seed) {
    std::string text;
    for (int i = 7; i >= 0; --i) {
        text += kLetters[(seed >> (i * 5)) & 31];
        if (i == 4) text += '-';
    }
    return text;
}

std::optional<std::uint64_t> read_seed(const std::string& text) {
    std::uint64_t seed = 0;
    int count = 0;
    for (char c : text) {
        if (c == '-' || c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        const char* const at = std::find(kLetters, kLetters + 32, c);
        if (at == kLetters + 32 || ++count > 8) return std::nullopt;
        seed = seed << 5 | static_cast<std::uint64_t>(at - kLetters);
    }
    return count == 8 ? std::optional<std::uint64_t>(seed) : std::nullopt;
}

// ---- how hard ----------------------------------------------------------------------------------------------

const char* difficulty_name(Difficulty difficulty) {
    constexpr const char* names[] = {"Easy", "Normal", "Hard"};
    return names[static_cast<int>(difficulty)];
}

const char* overcharge_text(int level) {
    constexpr const char* texts[kOverchargeMost] = {
        "Enemies deal 15% more damage", "Teleporter radius is 30% smaller", "Healing is 25% weaker", "25% more enemies",
        "Prices are 25% higher",        "Elites are twice as common",             "Bosses have 40% more health", "Difficulty rises 30% faster"};
    return level >= 1 && level <= kOverchargeMost ? texts[level - 1] : "";
}

namespace {
constexpr const char* kThreats[] = {"Easy", "Medium", "Hard", "Very hard", "Insane", "Impossible", "Nefarious", "Galactic menace", "RYNO required"};
constexpr std::uint32_t kThreatColours[] = {0x6FD36FFF, 0xB8D04CFF, 0xFFC840FF, 0xFF9A30FF, 0xFF6A2CFF, 0xF03C2CFF, 0xD0204CFF, 0xB030A0FF, 0x8038D8FF};
constexpr double kThreatEach = 1.0;         // of the coefficient
int threat_at(double coeff) { return std::clamp(static_cast<int>((coeff - 1.0) / kThreatEach), 0, static_cast<int>(std::size(kThreats)) - 1); }
}  // namespace

const char* threat_name(double coeff) { return kThreats[threat_at(coeff)]; }
std::uint32_t threat_colour(double coeff) { return kThreatColours[threat_at(coeff)]; }
float threat_part(double coeff) {
    const double at = (coeff - 1.0) / kThreatEach;
    return threat_at(coeff) + 1 == static_cast<int>(std::size(kThreats)) ? 1.0f : static_cast<float>(at - std::floor(at));
}

// ---- what is found -----------------------------------------------------------------------------------------

const char* tier_name(Tier tier) {
    constexpr const char* names[kTiers] = {"Common", "Uncommon", "Legendary", "Boss", "Cursed"};
    return names[static_cast<int>(tier)];
}

std::uint32_t tier_colour(Tier tier) {
    constexpr std::uint32_t colours[kTiers] = {0xE8E8E8FF, 0x74E04CFF, 0xFF4C3CFF, 0xFFE040FF, 0xC060FFFF};
    return colours[static_cast<int>(tier)];
}

const GearInfo& info(Gear gear) {
    using T = Tier;
    static constexpr GearInfo all[kGears] = {
        {"rounds", "Raritanium Rounds", T::Common, "obj6273:1", "Deal 10% more damage.", "+10%"},
        {"scope", "Targeting Scope", T::Common, "obj5833:1", "10% chance of a critical hit, which deals double damage.", "+10%"},
        {"siphon", "Nanotech Siphon", T::Common, "obj6282:1", "Hits restore 1 health.", "+1"},
        {"boots", "Charge Boots", T::Common, "obj173:1", "Move 8% faster.", "+8%"},
        {"plating", "Armour Plating", T::Common, "obj4308:1", "Take 8% less damage.", "less with each"},
        {"deflector", "Deflector", T::Common, "obj2652:1", "10% chance to block a hit.", "less with each"},
        {"booster", "Nanotech Booster", T::Common, "obj501:1", "+20 max health.", "+20"},
        {"medkit", "Field Medkit", T::Common, "obj8058:17", "2 seconds after a hit, restore 12 health.", "+12"},
        {"magnet", "Bolt Magnet", T::Common, "obj1134:2", "Enemies drop 15% more bolts.", "+15%"},
        {"recycler", "Ammo Recycler", T::Common, "obj511:1", "A kill restores 6% of the held weapon's ammo.", "+6%"},
        {"pointblank", "Point-Blank Module", T::Common, "obj6398:3", "Deal 20% more damage to enemies within 10 m.", "+20%"},
        {"adrenaline", "Adrenaline Cell", T::Common, "obj7460:16", "After a kill, deal 15% more damage and move 10% faster for 5 seconds.", "+15%, +5%"},
        {"spikes", "Shock Plating", T::Common, "obj6295:1", "Being hit damages all enemies within 10 m.", "+100% damage"},
        {"breach", "Breach Rounds", T::Common, "obj5595:24", "Deal 50% more damage to enemies above 90% health.", "+50%"},
        {"loader", "Efficient Chamber", T::Common, "obj2784:1", "12% chance that a shot uses no ammo.", "less with each"},
        {"chain", "Chain Lightning", T::Uncommon, "obj7364:7", "20% chance on hit to strike 2 more enemies for 60% of the damage.", "+1 enemy"},
        {"rocket", "Mini Rocket", T::Uncommon, "obj934:1", "10% chance on hit to fire a rocket for 250% of the damage.", "+250%"},
        {"blast", "Blast Core", T::Uncommon, "obj6227:1", "Enemies you kill explode.", "+80% damage, +1 m"},
        {"swarm", "Nano-Swarm", T::Uncommon, "obj6234:1", "Restore 3 health a second when not hit for 6 seconds.", "+3"},
        {"autoload", "Auto-Loader", T::Uncommon, "obj3684:1", "All your weapons regain 2% of their ammo every 4 seconds.", "+2%"},
        {"frenzy", "Frenzy Chip", T::Uncommon, "obj7643:1", "3 kills within 5 seconds: deal 50% more damage for 6 seconds.", "+3 seconds"},
        {"harvest", "Critical Harvest", T::Uncommon, "obj6247:1", "+5% critical chance. Critical hits restore 4 health.", "+4 health"},
        {"infusion", "Nanotech Infusion", T::Uncommon, "obj6804:24", "Each kill adds 1 max health, up to 30.", "up to 30 more"},
        {"shield", "Force Shield", T::Uncommon, "obj7160:11", "A shield of 15% of your max health. Recharges after 6 seconds without a hit.", "+15%"},
        {"tuner", "Weapon Tuner", T::Uncommon, "obj16:1", "Weapons gain 50% more experience.", "+50%"},
        {"titan", "Titan Breaker", T::Uncommon, "obj4318:1", "Deal 25% more damage to bosses and elites.", "+25%"},
        {"emergency", "Emergency Nanotech", T::Uncommon, "obj4661:1", "Below 25% health, restore 60% of it. Used up.", "one more use"},
        {"salvage", "Salvage Drone", T::Uncommon, "obj7077:1", "8% chance on kill to find a large pile of bolts.", "+8%"},
        {"lucky", "Lucky Bolt", T::Legendary, "obj17:1", "Every chance of yours is rolled once more.", "once more"},
        {"backup", "Backup Nanotech", T::Legendary, "obj601:1", "Death restores you to full health instead. Used up.", "one more use"},
        {"ryno", "RYNO Core", T::Legendary, "obj7738:1", "Deal 60% more damage.", "+60%"},
        {"thermobaric", "Thermobaric Rounds", T::Legendary, "obj121:1", "Hits also deal 50% of their damage within 5 m.", "+2 m"},
        {"infinity", "Infinity Magazine", T::Legendary, "obj7280:10", "After killing an elite or a boss, 10 seconds of free ammo and 50% more damage.", "+6 seconds"},
        {"overdrive", "Nanotech Overdrive", T::Legendary, "obj7295:10", "All healing is doubled.", "+100%"},
        {"uplink", "Drone Uplink", T::Legendary, "obj7547:3", "An ally joins you on each planet.", "one more ally"},
        {"orbital", "Orbital Strike", T::Legendary, "obj7010:1", "Every 10 seconds, strike the strongest enemy near you.", "+100% damage"},
        {"stinger", "Scorpio's Stinger", T::Boss, "obj4325:1", "20% chance on hit to poison: 200% of the damage over 4 seconds.", "+200%"},
        {"heart", "Titan Heart", T::Boss, "obj7565:20", "+60 max health, and restore 2 health a second.", "+60, +2"},
        {"eye", "Klunk's Targeting Eye", T::Boss, "obj4312:1", "Critical hits deal 3 times the damage. +10% critical chance.", "once more, +10%"},
        {"amplifier", "Courtney's Amplifier", T::Boss, "obj7220:7", "Gadgets recharge 35% faster.", "less with each"},
        {"glass", "Glass Cannon", T::Cursed, "obj6393:3", "Deal double damage. Your max health is halved.", "both again"},
        {"greed", "Greedy Magnet", T::Cursed, "obj19:1", "Enemies drop twice the bolts. A hit costs you 10% of yours.", "both again"},
        {"beacon", "Distress Beacon", T::Cursed, "obj6797:27", "30% more enemies. Bosses leave one more item.", "both again"},
        {"overclock", "Overclocked Suit", T::Cursed, "obj4309:1", "Move 25% faster and deal 25% more damage. Healing is halved.", "both again"},
    };
    return all[static_cast<std::size_t>(gear)];
}

const GadgetInfo& info(Gadget gadget) {
    static constexpr GadgetInfo all[] = {
        {"", "None", "", "", 1},
        {"flask", "Nanotech Flask", "obj6804:24", "Restore half of your max health.", 45},
        {"rangers", "Ranger Beacon", "obj7547:3", "Two Galactic Rangers fight beside you for 30 seconds.", 80},
        {"dilator", "Time Dilator", "obj5833:1", "Every enemy stands still for 6 seconds.", 50},
        {"airstrike", "Air Strike", "obj7010:1", "Bombard every enemy within 25 m.", 40},
        {"forcefield", "Force Field", "obj7160:11", "Nothing can hurt you for 6 seconds.", 50},
        {"fabricator", "Ammo Fabricator", "obj511:1", "Fill the ammo of all your weapons.", 45},
    };
    return all[static_cast<std::size_t>(gadget)];
}

// ---- the weapons -------------------------------------------------------------------------------------------

const std::vector<WeaponInfo>& weapons() {
    static const std::vector<WeaponInfo> all = {
        {39, "Shock Blaster", 2.6f, Tier::Common, 8},    {47, "N60 Storm", 1.5f, Tier::Common, 8},         {127, "Plasma Whip", 3.0f, Tier::Common, 8},
        {119, "Nitro Launcher", 8.0f, Tier::Common, 8},  {55, "Infector", 6.0f, Tier::Common, 8},          {71, "Spitting Hydra", 7.0f, Tier::Common, 8},
        {87, "Agents of Doom", 5.0f, Tier::Common, 8},   {19, "Bouncer", 3.5f, Tier::Common, 1},           {21, "Miniturret Glove", 2.5f, Tier::Common, 1},
        {17, "Lava Gun", 1.2f, Tier::Common, 1},         {111, "Flux Rifle", 12.0f, Tier::Uncommon, 8},    {79, "Disc Blade Gun", 8.0f, Tier::Uncommon, 8},
        {63, "Annihilator", 9.0f, Tier::Uncommon, 8},    {16, "Plasma Coil", 10.0f, Tier::Uncommon, 1},    {95, "Rift Inducer", 14.0f, Tier::Uncommon, 8},
        {151, "RY3NO", 30.0f, Tier::Legendary, 5},
    };
    return all;
}

const WeaponInfo* find_weapon(int item) {
    const auto at = std::find_if(weapons().begin(), weapons().end(), [item](const WeaponInfo& each) { return each.item == item; });
    return at == weapons().end() ? nullptr : &*at;
}

float weapon_growth(int level) {
    constexpr float all[] = {1.0f, 1.35f, 1.8f, 2.4f, 3.2f, 4.4f, 5.8f, 7.5f};
    return all[std::clamp(level, 1, static_cast<int>(std::size(all))) - 1];
}

// ---- who comes ---------------------------------------------------------------------------------------------

const char* family_name(Family family) {
    constexpr const char* names[] = {"Tyhrranoids", "Nefarious robots", "Arena fighters", "Wildlife", "Mercenaries"};
    return names[static_cast<int>(family)];
}

const std::vector<Foe>& foes() {
    using R = Rank;
    using F = Family;
    static const std::vector<Foe> all = {
        {0x16BD, 4, "One-Eyed Tyhrranoid", R::Small, F::Tyhrranoids, 8, 6, 6},
        {0x16E4, 1, "Two-Eyed Tyhrranoid", R::Small, F::Tyhrranoids, 14, 10, 8},
        {0x16E5, 4, "Three-Eyed Tyhrranoid", R::Medium, F::Tyhrranoids, 28, 21, 11},
        {0x18AD, 4, "Tyhrranoid Saucer", R::Medium, F::Tyhrranoids, 26, 16, 9},
        {0x18A2, 4, "Mecha-Tyhrranoid", R::Large, F::Tyhrranoids, 65, 48, 16, 2},
        {0x1B39, 13, "Four-Eyed Tyhrranoid", R::Large, F::Tyhrranoids, 95, 80, 20, 3},
        {0x1625, 5, "Soldier Bot", R::Medium, F::Robots, 24, 17, 9},
        {0x162B, 5, "Sharpshooter", R::Medium, F::Robots, 32, 15, 14, 2},
        {0x1619, 10, "Ninjabot", R::Medium, F::Robots, 32, 22, 12, 2},
        {0x1625, 5, "Heavy Soldier Bot", R::Large, F::Robots, 85, 65, 17, 2, 1.6f},
        {0x1E02, 20, "Nefarious Soldier Bot", R::Medium, F::Robots, 44, 30, 14, 4},
        {0x1769, 7, "Arena Ninjabot", R::Small, F::Robots, 12, 9, 8},
        {0x19D2, 7, "Hover Drone", R::Small, F::Arena, 9, 5, 6},
        {0x19BD, 7, "Laserbot", R::Medium, F::Arena, 24, 18, 10},
        {0x19BE, 7, "Bashbot", R::Medium, F::Arena, 24, 22, 12},
        {0x195E, 7, "Gladiator", R::Medium, F::Arena, 30, 24, 13},
        {0x195E, 7, "Heavy Gladiator", R::Large, F::Arena, 95, 75, 19, 2, 1.5f},
        {0x16CA, 14, "Battledrone", R::Medium, F::Arena, 28, 20, 10, 2},
        {0x16AD, 2, "Florana Native", R::Small, F::Beasts, 10, 8, 7},
        {0x1B5D, 28, "Sewer Amoeboid", R::Small, F::Beasts, 7, 5, 6},
        {0x1968, 8, "Amoeboid", R::Small, F::Beasts, 10, 9, 7},
        {0x1967, 8, "Large Amoeboid", R::Medium, F::Beasts, 30, 26, 11},
        {0x16FA, 2, "Swamp Monster", R::Medium, F::Beasts, 32, 26, 13},
        {0x199F, 8, "Aquatos Mutant", R::Large, F::Beasts, 70, 58, 17, 2},
        {0x1B6C, 11, "Shock Droid", R::Small, F::Mercenaries, 9, 6, 7},
        {0x1C13, 19, "Hooded Blade Assassin", R::Small, F::Mercenaries, 14, 10, 9},
        {0x1BF6, 11, "Obani Trooper", R::Medium, F::Mercenaries, 28, 19, 10},
        {0x1BF6, 11, "Obani Captain", R::Large, F::Mercenaries, 80, 60, 17, 2, 1.5f},
    };
    return all;
}

const std::vector<Foe>& bosses() {
    using R = Rank;
    using F = Family;
    static const std::vector<Foe> all = {
        {0x1A18, 7, "Scorpio", R::Boss, F::Arena, 600, 420, 22},
        {0x1A1C, 7, "The Twins", R::Boss, F::Arena, 600, 380, 20},
        {0x1BC5, 21, "Courtney Gears", R::Boss, F::Robots, 600, 420, 20, 2},
        {0x1699, 14, "Giant Megabot", R::Boss, F::Robots, 600, 440, 24, 1, 1.7f},
        {0x18A2, 4, "Giant Mecha-Tyhrranoid", R::Boss, F::Tyhrranoids, 600, 400, 22, 1, 2.2f},
        {0x1B39, 13, "Tyhrranoid Tyrant", R::Boss, F::Tyhrranoids, 600, 440, 24, 1, 1.8f},
        {0x199F, 8, "Giant Mutant", R::Boss, F::Beasts, 600, 420, 22, 1, 2.0f},
        {0x16FA, 2, "Swamp King", R::Boss, F::Beasts, 600, 400, 22, 1, 2.6f},
        {0x1AB8, 19, "Captain of the Guard", R::Boss, F::Mercenaries, 600, 400, 22, 1, 2.0f},
        {0x195E, 7, "Champion Gladiator", R::Boss, F::Arena, 600, 400, 22, 1, 2.4f},
        {0x1AFD, 20, "Doctor Nefarious", R::Boss, F::Robots, 900, 700, 26, kPlanetsToWin},
    };
    return all;
}

const EliteInfo& info(Elite elite) {
    static constexpr EliteInfo all[] = {
        {"", 0xFFFFFF, 1, 1, 1},
        {"Blazing", 0xFF5A1E, 6, 4, 2},
        {"Frozen", 0x5AD8FF, 6, 4, 1.6f},
        {"Charged", 0x3C6CFF, 6, 4, 2},
        {"Vampiric", 0x50E65A, 6, 4, 1.8f},
        {"Omega", 0xC050FF, 30, 14, 4},
    };
    return all[static_cast<std::size_t>(elite)];
}

// ---- the planets ------------------------------------------------------------------------------------------

const std::vector<Planet>& planets() {
    static const std::vector<Planet> all = {
        {1, "Veldin"},  {2, "Florana"},        {4, "Marcadia"},    {5, "Daxx"},    {8, "Aquatos"},          {9, "Tyhrranosis"},
        {10, "Zeldrin Starport"}, {11, "Obani Moons"}, {12, "Rilgar"}, {13, "Holostar"}, {14, "Koros"}, {16, "Kerwan"},
        {17, "Crash Site"}, {18, "Aridia"}, {19, "Thran Asteroid Belt"}, {22, "Mylon"},
    };
    return all;
}

const TwistInfo& info(Twist twist) {
    static constexpr TwistInfo all[] = {
        {"", ""},
        {"Horde", "Many more enemies, with less health"},
        {"Elite patrol", "Elites are much more common"},
        {"Bounty", "Enemies drop 75% more bolts, prices are 25% higher"},
        {"Stronghold", "One kind of enemy holds this planet, and one more large chest"},
        {"Volatile", "Everything explodes when it dies"},
        {"Double trouble", "Two bosses, and twice the reward"},
        {"Treasure planet", "More chests, and more enemies"},
        {"High stakes", "You and your enemies deal 60% more damage"},
    };
    return all[static_cast<std::size_t>(twist)];
}

const SiteInfo& info(Site site) {
    static constexpr SiteInfo all[] = {
        {"Chest", "Open", "obj7295:10", 500, 1, 0xE8E8E8FF},
        {"Large chest", "Open", "obj7295:10", 1000, 1.7f, 0x74E04CFF},
        {"Legendary chest", "Open", "obj506:6", 8000, 1.5f, 0xFF4C3CFF},
        {"Weapon crate", "Choose a weapon", "obj11:1", 600, 1, 0xFFB040FF},
        {"Gadget crate", "Open", "obj8012:4", 700, 1.4f, 0x60C0FFFF},
        {"Cursed chest", "Open", "obj504:2", 0, 1.2f, 0xC060FFFF},
        {"Ally beacon", "Call an ally", "obj7547:3", 800, 1, 0x4CB0FFFF},
        {"Slot machine", "Take a chance", "obj7797:13", 340, 1, 0xFFE040FF},
        {"Blood bank", "Give 40% of your health for bolts", "obj4661:1", 0, 1, 0xFF6060FF},
        {"Combat challenge", "Fight a wave for an item", "obj6716:22", 0, 1.5f, 0xFF9030FF},
        {"Trophy of the mountain", "One more boss, one more item", "obj7515:3", 0, 1, 0xFFE040FF},
        {"Teleporter", "Start the teleporter", "obj7776:19", 0, 2, 0xFF5030FF},
    };
    return all[static_cast<std::size_t>(site)];
}

const KitInfo& info(Kit kit) {
    static constexpr KitInfo all[kKits] = {
        {"cadet", "Cadet", "obj71:1", "Only the OmniWrench. The first weapon crate is free."},
        {"ranger", "Ranger", "obj8011:4", "Starts with the N60 Storm and the Ranger Beacon."},
        {"sniper", "Sniper", "obj4314:1", "Starts with the Flux Rifle. +20% critical chance, 25% less health."},
        {"demolition", "Demolitionist", "obj6227:1", "Starts with the Nitro Launcher and a Blast Core."},
        {"brawler", "Brawler", "obj7042:1", "No guns, ever. The wrench deals 3 times the damage and restores health. +60 health."},
        {"gambler", "Gambler", "obj7797:13", "Starts with 3 random items and a random weapon, which changes on each planet."},
        {"commander", "Commander", "obj4967:1", "Two allies on every planet. 25% less damage of your own."},
    };
    return all[static_cast<std::size_t>(kit)];
}

// ---- challenges -------------------------------------------------------------------------------------------

const std::vector<Unlock>& unlocks() {
    const auto gear = [](const char* id, const char* name, const char* text, Gear one) {
        Unlock out{id, name, text};
        out.gear = one;
        return out;
    };
    const auto gadget = [](const char* id, const char* name, const char* text, Gadget one) {
        Unlock out{id, name, text};
        out.gadget = one;
        return out;
    };
    const auto kit = [](const char* id, const char* name, const char* text, Kit one) {
        Unlock out{id, name, text};
        out.kit = one;
        return out;
    };
    static const std::vector<Unlock> all = {
        kit("first", "First contact", "Clear a planet", Kit::Ranger),
        kit("sharp", "Sharpshooter", "Land 60 critical hits in one run", Kit::Sniper),
        kit("exterminator", "Exterminator", "Defeat 150 enemies in one run", Kit::Demolition),
        kit("oldschool", "Old school", "Clear a planet with nothing but the wrench", Kit::Brawler),
        kit("highroller", "High roller", "Win at slot machines 3 times in one run", Kit::Gambler),
        kit("leader", "Squad leader", "Have 3 allies at once", Kit::Commander),
        gear("quick", "In a hurry", "Clear a planet within 4 minutes", Gear::Frenzy),
        gear("untouched", "Untouchable", "Beat a boss without being hit while it lives", Gear::Shield),
        gear("hoarder", "Hoarder", "Carry 5 of the same item", Gear::Greed),
        gear("eliter", "Elite hunter", "Defeat 15 elites in one run", Gear::Infinity),
        gear("deep", "Deep space", "Reach the fourth planet", Gear::Orbital),
        gear("beyond", "Beyond", "Reach the seventh planet", Gear::Uplink),
        gear("victory", "Doctor, Doctor", "Win a run", Gear::Ryno),
        gear("donor", "Blood donor", "Use 3 blood banks in one run", Gear::Glass),
        gear("close", "Close call", "Clear a planet with less than 15% health", Gear::Backup),
        gear("topped", "Fully upgraded", "Upgrade a weapon to level 5", Gear::Thermobaric),
        gadget("spender", "Big spender", "Open 7 chests on one planet", Gadget::AirStrike),
        gadget("arsenal", "Arsenal", "Carry 5 weapons at once", Gadget::Fabricator),
    };
    return all;
}

std::string reward_name(const Unlock& unlock) {
    if (unlock.kit != Kit::Count) return std::string("Kit: ") + info(unlock.kit).name;
    if (unlock.gadget != Gadget::None) return std::string("Gadget: ") + info(unlock.gadget).name;
    return std::string("Item: ") + info(unlock.gear).name;
}

namespace {
template <class Same>
bool open_to(const Profile& profile, Same&& same) {
    const auto lock = std::find_if(unlocks().begin(), unlocks().end(), same);
    return lock == unlocks().end() || profile.done.count(lock->id) != 0;
}
}  // namespace

bool Profile::has(Kit kit) const {
    return open_to(*this, [kit](const Unlock& each) { return each.kit == kit; });
}
bool Profile::has(Gear gear) const {
    return open_to(*this, [gear](const Unlock& each) { return each.gear == gear; });
}
bool Profile::has(Gadget gadget) const {
    return open_to(*this, [gadget](const Unlock& each) { return gadget != Gadget::None && each.gadget == gadget; });
}

// ---- the file --------------------------------------------------------------------------------------------

namespace {

constexpr const char* kSeeded[] = {"random", "daily", "fixed"};

json::Value list_of(const std::set<std::string>& all) {
    json::Value out = json::Value::array();
    for (const std::string& each : all) out.push_back(each);
    return out;
}

std::set<std::string> read_list(const json::Value& from, const char* key) {
    std::set<std::string> out;
    const json::Value* const list = from.find(key);
    if (list && list->is_array())
        for (const json::Value& each : list->elements())
            if (each.is_string() && out.size() < 500) out.insert(each.text());
    return out;
}

double number(const json::Value& from, const char* key, double least, double most) {
    const json::Value* const one = from.find(key);
    return one && one->is_number() ? std::clamp(one->as_double(), least, most) : std::clamp(0.0, least, most);
}

std::string words(const json::Value& from, const char* key) {
    const json::Value* const one = from.find(key);
    return one && one->is_string() ? one->text().substr(0, 80) : std::string();
}

Kit kit_of(const std::string& id) {
    for (int i = 0; i < kKits; ++i)
        if (id == info(static_cast<Kit>(i)).id) return static_cast<Kit>(i);
    return Kit::Cadet;
}

}  // namespace

std::string profile_text(const Profile& profile) {
    json::Value out = json::Value::object();
    out.set("roguelike", 1);
    out.set("runs", profile.runs);
    out.set("kills", profile.kills);
    out.set("planets", profile.planets);
    json::Value wins = json::Value::array();
    for (const int each : profile.wins) wins.push_back(each);
    out.set("wins", std::move(wins));
    out.set("best_planets", profile.best_planets);
    out.set("best_seconds", static_cast<double>(profile.best_seconds));
    out.set("overcharge", profile.overcharge);
    out.set("challenges", list_of(profile.done));
    out.set("found", list_of(profile.found));
    json::Value setup = json::Value::object();
    setup.set("difficulty", static_cast<int>(profile.setup.difficulty));
    setup.set("overcharge", profile.setup.overcharge);
    setup.set("kit", info(profile.setup.kit).id);
    setup.set("seeded", kSeeded[static_cast<int>(profile.setup.seeded)]);
    setup.set("seed", seed_text(profile.setup.seed));
    out.set("setup", std::move(setup));
    json::Value last = json::Value::array();
    for (const Past& each : profile.last) {
        json::Value one = json::Value::object();
        one.set("when", each.when);
        one.set("difficulty", static_cast<int>(each.difficulty));
        one.set("overcharge", each.overcharge);
        one.set("kit", info(each.kit).id);
        one.set("seed", seed_text(each.seed));
        one.set("planets", each.planets);
        one.set("kills", each.kills);
        one.set("items", each.items);
        one.set("seconds", static_cast<double>(each.seconds));
        one.set("won", each.won);
        one.set("ended", each.ended);
        last.push_back(std::move(one));
    }
    out.set("last", std::move(last));
    return json::dump(out, 1) + "\n";
}

Profile read_profile(const std::string& text) {
    json::Value all;
    try {
        all = json::parse(text);
    } catch (const json::Error& error) {
        throw std::runtime_error(error.what());
    }
    if (!all.is_object() || !all.contains("roguelike")) throw std::runtime_error("this is not a Roguelike record");
    constexpr double many = 1.0e9;
    Profile out;
    out.runs = static_cast<int>(number(all, "runs", 0, many));
    out.kills = static_cast<int>(number(all, "kills", 0, many));
    out.planets = static_cast<int>(number(all, "planets", 0, many));
    if (const json::Value* const wins = all.find("wins"); wins && wins->is_array())
        for (std::size_t i = 0; i < out.wins.size() && i < wins->size(); ++i)
            if ((*wins)[i].is_number()) out.wins[i] = static_cast<int>(std::clamp((*wins)[i].as_double(), 0.0, many));
    out.best_planets = static_cast<int>(number(all, "best_planets", 0, many));
    out.best_seconds = static_cast<float>(number(all, "best_seconds", 0, many));
    out.overcharge = static_cast<int>(number(all, "overcharge", 0, kOverchargeMost));
    out.done = read_list(all, "challenges");
    out.found = read_list(all, "found");
    if (const json::Value* const setup = all.find("setup"); setup && setup->is_object()) {
        out.setup.difficulty = static_cast<Difficulty>(static_cast<int>(number(*setup, "difficulty", 0, kDifficulties - 1)));
        out.setup.overcharge = static_cast<int>(number(*setup, "overcharge", 0, out.overcharge));
        out.setup.kit = kit_of(words(*setup, "kit"));
        if (!out.has(out.setup.kit)) out.setup.kit = Kit::Cadet;
        const std::string seeded = words(*setup, "seeded");
        for (int i = 0; i < 3; ++i)
            if (seeded == kSeeded[i]) out.setup.seeded = static_cast<Setup::Seed>(i);
        out.setup.seed = read_seed(words(*setup, "seed")).value_or(0);
    }
    if (const json::Value* const last = all.find("last"); last && last->is_array())
        for (const json::Value& one : last->elements()) {
            if (!one.is_object() || out.last.size() >= kPastMost) continue;
            Past past;
            past.when = words(one, "when");
            past.difficulty = static_cast<Difficulty>(static_cast<int>(number(one, "difficulty", 0, kDifficulties - 1)));
            past.overcharge = static_cast<int>(number(one, "overcharge", 0, kOverchargeMost));
            past.kit = kit_of(words(one, "kit"));
            past.seed = read_seed(words(one, "seed")).value_or(0);
            past.planets = static_cast<int>(number(one, "planets", 0, many));
            past.kills = static_cast<int>(number(one, "kills", 0, many));
            past.items = static_cast<int>(number(one, "items", 0, many));
            past.seconds = static_cast<float>(number(one, "seconds", 0, many));
            if (const json::Value* const won = one.find("won"); won && won->is_bool()) past.won = won->as_bool();
            past.ended = words(one, "ended");
            out.last.push_back(std::move(past));
        }
    return out;
}

// ---- a run -----------------------------------------------------------------------------------------------

Run::Run(const Setup& setup, std::uint64_t seed, const Profile& profile) : setup(setup), seed(seed) {
    if (setup.difficulty != Difficulty::Hard) this->setup.overcharge = 0;
    // A daily run is the same for everybody.
    if (setup.seeded != Setup::Seed::Daily)
        for (const Unlock& each : unlocks())
            if (each.kit == Kit::Count && !profile.done.count(each.id)) locked_.insert(each.gadget != Gadget::None ? info(each.gadget).id : info(each.gear).id);
    Dice own(seed, 7);
    switch (setup.kit) {
        case Kit::Ranger: gadget = Gadget::Rangers; break;
        case Kit::Demolition: add(Gear::Blast); break;
        case Kit::Gambler:
            for (const Tier tier : {Tier::Common, Tier::Common, Tier::Uncommon}) add(roll(tier, *this, own));
            break;
        default: break;
    }
}

bool Run::has(Twist twist) const { return std::find(twists.begin(), twists.end(), twist) != twists.end(); }

void Run::next_planet(const std::vector<int>& known) {
    ++stage;
    Dice own = dice(0);
    std::vector<int> free;
    // The last round's do not count, and never the same twice in a row.
    const std::size_t round = known.empty() ? 0 : been.size() / known.size() * known.size();
    for (const int each : known)
        if (std::find(been.begin() + static_cast<std::ptrdiff_t>(round), been.end(), each) == been.end() && (been.empty() || been.back() != each)) free.push_back(each);
    if (!free.empty()) level = pick(free, own);
    been.push_back(level);
    twists.clear();
    const auto twist = [&] {
        for (int i = 0; i < 20; ++i) {
            const auto one = static_cast<Twist>(1 + own.below(static_cast<int>(Twist::Count) - 1));
            if (!has(one)) return twists.push_back(one);
        }
    };
    if (stage > 1 && own.chance(0.6f)) twist();
    if (stage > kPlanetsToWin) twist();
    price_coeff = coeff();
    chests_here = 0;
    only_wrench = true;
    stage_began = seconds;
    Dice cards = dice(1);
    deck = roll_deck(*this, cards);
}

void Run::tick(float passed) {
    seconds += passed;
    since_hurt += passed;
    for (float* const each : {&adrenaline, &frenzy, &infinity, &gadget_wait}) *each = std::max(0.0f, *each - passed);
    for (float& each : recent) each += passed;
    recent.erase(std::remove_if(recent.begin(), recent.end(), [](float each) { return each > 5.0f; }), recent.end());
    const float most = stats().shield;
    if (since_hurt > kRests) shield = std::min(most, shield + most * passed / 2.0f);
    shield = std::min(shield, most);
}

double Run::coeff() const {
    const double rate = static_cast<double>(static_cast<int>(setup.difficulty) + 1) * (setup.overcharge >= 8 ? 1.3 : 1.0);
    return (1.0 + seconds / 60.0 * kEachMinute * rate) * std::pow(kEachPlanet, std::max(0, stage - 1));
}

int Run::enemy_level() const { return std::min(kEnemyLevelMost, 1 + static_cast<int>((coeff() - 1.0) / kEachLevel)); }

float Run::health_of(const Foe& foe, Elite elite) const {
    float health = foe.health * (1.0f + kHealthEach * static_cast<float>(enemy_level() - 1)) * info(elite).health;
    if (foe.rank == Rank::Boss) health *= (1.0f + static_cast<float>(coeff()) / 2.5f) / 1.4f * (setup.overcharge >= 7 ? 1.4f : 1.0f);
    else if (has(Twist::Horde)) health *= 0.65f;
    return std::clamp(health, 1.0f, kMostHealth);
}

float Run::damage_of(const Foe& foe, Elite elite) const {
    float damage = foe.damage * (1.0f + kDamageEach * static_cast<float>(enemy_level() - 1)) * info(elite).damage;
    if (foe.rank == Rank::Boss) damage *= 1.0f + static_cast<float>(coeff()) / 30.0f;
    if (has(Twist::HighStakes)) damage *= 1.6f;
    if (setup.overcharge >= 1) damage *= 1.15f;
    if (setup.difficulty == Difficulty::Easy) damage *= 0.75f;
    return damage;
}

int Run::price(Site site) const {
    double price = info(site).price * std::pow(price_coeff, 1.25);
    if (has(Twist::Bounty)) price *= 1.25;
    if (setup.overcharge >= 5) price *= 1.25;
    // To be read at a glance.
    return static_cast<int>(std::lround(price / 10.0)) * 10;
}

int Run::items() const {
    int all = 0;
    for (const int each : gear) all += each;
    return all;
}

void Run::add(Gear one, int more) {
    int& count = gear[static_cast<std::size_t>(one)];
    count = std::max(0, count + more);
}

Stats Run::stats() const {
    const auto n = [this](Gear one) { return static_cast<float>(count(one)); };
    Stats out;
    out.damage = (1.0f + kHerosDamageEach * static_cast<float>(hero_level - 1)) * (1.0f + 0.10f * n(Gear::Rounds) + 0.60f * n(Gear::Ryno) + 0.25f * n(Gear::Overclock)) * std::pow(2.0f, n(Gear::Glass));
    if (adrenaline > 0) out.damage *= 1.0f + 0.15f * n(Gear::Adrenaline);
    if (frenzy > 0) out.damage *= 1.5f;
    if (infinity > 0) out.damage *= 1.5f;
    if (has(Twist::HighStakes)) out.damage *= 1.6f;
    if (setup.kit == Kit::Commander) out.damage *= 0.75f;
    out.crit = 0.02f + 0.10f * (n(Gear::Scope) + n(Gear::Eye)) + (count(Gear::Harvest) ? 0.05f : 0.0f) + (setup.kit == Kit::Sniper ? 0.20f : 0.0f);
    out.crit_times = 2.0f + n(Gear::Eye);
    out.close = 0.20f * n(Gear::PointBlank);
    out.breach = 0.50f * n(Gear::Breach);
    out.titan = 0.25f * n(Gear::Titan);
    out.speed = 1.0f + 0.08f * n(Gear::Boots) + 0.25f * n(Gear::Overclock) + (adrenaline > 0 ? 0.05f + 0.05f * n(Gear::Adrenaline) : 0.0f);
    out.armour = 1.0f - fades(0.09f, count(Gear::Plating));
    out.block = fades(0.11f, count(Gear::Deflector));
    float health = static_cast<float>(kHerosHealth + kHerosHealthEach * (hero_level - 1)) + 20.0f * n(Gear::Booster) + 60.0f * n(Gear::Heart) + static_cast<float>(infused);
    if (setup.kit == Kit::Brawler) health += 60.0f;
    if (setup.kit == Kit::Sniper) health *= 0.75f;
    out.health = std::max(1, static_cast<int>(std::lround(health / std::pow(2.0f, n(Gear::Glass)))));
    out.heals = (1.0f + n(Gear::Overdrive)) * std::pow(0.5f, n(Gear::Overclock)) * (setup.overcharge >= 3 ? 0.75f : 1.0f);
    // A little by itself all the time, as nobody drops nanotech here.
    out.regen = (setup.difficulty == Difficulty::Easy ? 1.5f : 1.0f) * (1.0f + 0.15f * static_cast<float>(hero_level - 1)) * (setup.difficulty == Difficulty::Hard ? 0.6f : 1.0f) + 2.0f * n(Gear::Heart) +
                (since_hurt > kRests ? 3.0f * n(Gear::Swarm) : 0.0f);
    out.leech = n(Gear::Siphon) + (setup.kit == Kit::Brawler ? 2.0f : 0.0f);
    out.shield = static_cast<float>(out.health) * 0.15f * n(Gear::Shield);
    out.bolts = (1.0f + 0.15f * n(Gear::Magnet)) * std::pow(2.0f, n(Gear::Greed)) * (has(Twist::Bounty) ? 1.75f : 1.0f);
    out.weapon_xp = 1.0f + 0.5f * n(Gear::Tuner);
    out.spare = infinity > 0 ? 1.0f : fades(0.136f, count(Gear::Loader));
    out.cooldown = 1.0f - fades(0.54f, count(Gear::Amplifier));
    return out;
}

bool Run::lucky(float chance, Dice& dice) const {
    for (int i = 0; i <= count(Gear::Lucky); ++i)
        if (dice.chance(chance)) return true;
    return false;
}

Strike Run::strike(float weapon, const Target& target, Dice& dice) {
    const Stats now = stats();
    Strike out;
    float more = 1.0f;
    if (target.away <= 10.0f) more += now.close;
    if (target.health >= target.most * 0.9f) more += now.breach;
    if (target.big) more += now.titan;
    out.damage = weapon * now.damage * more;
    // Over a hundred it is certain, and what is over goes on.
    if (lucky(now.crit, dice)) {
        out.crit = true;
        out.damage *= now.crit_times;
        ++crits;
        out.heal += 4.0f * static_cast<float>(count(Gear::Harvest));
    }
    out.heal = (out.heal + now.leech) * now.heals;
    if (count(Gear::Chain) && lucky(0.20f, dice)) out.chain = 1 + count(Gear::Chain);
    out.rocket = count(Gear::Rocket) && lucky(0.10f, dice);
    out.poison = count(Gear::Stinger) && lucky(0.20f, dice);
    out.splash = count(Gear::Thermobaric) ? 0.5f : 0.0f;
    best_hit = std::max(best_hit, out.damage);
    return out;
}

float Run::hurt(float amount, Dice& dice) {
    const Stats now = stats();
    if (now.block > 0 && lucky(now.block, dice)) return 0;
    amount *= now.armour;
    since_hurt = 0;
    taken += amount;
    const float held = std::min(shield, amount);
    shield -= held;
    return amount - held;
}

int Run::first_weapon(Dice& dice) const {
    switch (setup.kit) {
        case Kit::Ranger: return 47;
        case Kit::Sniper: return 111;
        case Kit::Demolition: return 119;
        case Kit::Gambler: {
            const std::vector<Offer> one = roll_weapons({}, 1, *this, dice);
            return one.empty() ? 39 : one[0].item;
        }
        default: return 0;
    }
}

int Run::arm_level(int item) const {
    for (const Arm& each : arms)
        if (each.item == item) return each.level;
    return 0;
}

void Run::arm(int item, int level) {
    for (Arm& each : arms)
        if (each.item == item) {
            each.level = std::clamp(level, each.level, kWeaponLevels);
            each.xp = 0;
            return;
        }
    arms.push_back({item, std::clamp(level, 1, kWeaponLevels), 0});
}

double Run::arm_wants(int level) { return 55.0 * std::pow(2.1, level - 1); }

int Run::train(int item, const Foe& foe, Elite elite) {
    int levels = 0;
    for (Arm& each : arms) {
        if (each.item != item || each.level >= kWeaponLevels) continue;
        each.xp += foe.cost * (elite == Elite::None ? 1.0 : 2.5) * std::pow(coeff(), 0.6) * stats().weapon_xp;
        while (each.level < kWeaponLevels && each.xp >= arm_wants(each.level)) {
            each.xp -= arm_wants(each.level);
            ++each.level;
            ++levels;
        }
    }
    return levels;
}

double Run::xp_wanted() const { return kFirstLevel * std::pow(kXpGrows, hero_level - 1); }

float Run::base_damage() const { return 6.0f * stats().damage; }

Run::Reward Run::killed(const Foe& foe, Elite elite, Dice& dice) {
    Reward out;
    const Stats now = stats();
    const double worth = foe.cost * (elite == Elite::None ? 1.0 : elite == Elite::Omega ? 8.0 : 2.5), at = coeff();
    ++kills;
    if (elite != Elite::None) ++elites;
    if (foe.rank == Rank::Boss) ++bosses;
    // Less than what it is worth grows by, for more of them come as well.
    double bolts = worth * std::pow(at, 0.55) * kBoltsEach * now.bolts * dice.between(0.85f, 1.15f);
    if (foe.rank == Rank::Boss) bolts *= 0.5;
    if (count(Gear::Salvage) && lucky(0.08f * static_cast<float>(count(Gear::Salvage)), dice)) bolts += 250.0 * std::pow(price_coeff, 1.25);
    out.bolts = std::max(1, static_cast<int>(std::lround(bolts)));
    earned += out.bolts;
    hero_xp += worth * at * kXpEach;
    while (hero_xp >= xp_wanted()) {
        hero_xp -= xp_wanted();
        ++hero_level;
        ++out.levels;
    }
    if (count(Gear::Adrenaline)) adrenaline = 5.0f;
    recent.push_back(0);
    if (count(Gear::Frenzy) && recent.size() >= 3) frenzy = 3.0f + 3.0f * static_cast<float>(count(Gear::Frenzy));
    if (count(Gear::Infinity) && (elite != Elite::None || foe.rank == Rank::Boss)) infinity = 4.0f + 6.0f * static_cast<float>(count(Gear::Infinity));
    infused = std::min(infused + (count(Gear::Infusion) ? 1 : 0), kInfusionEach * count(Gear::Infusion));
    return out;
}

double Run::credits(bool charging) const {
    double all = 1.5 * (1.0 + 0.4 * coeff());
    if (charging) all *= 1.5;
    if (has(Twist::Horde)) all *= 1.6;
    if (has(Twist::Treasure)) all *= 1.25;
    if (setup.overcharge >= 4) all *= 1.25;
    if (setup.difficulty == Difficulty::Easy) all *= 0.8;
    return all * (1.0 + 0.3 * count(Gear::Beacon));
}

int Run::alive_most() const { return std::min(20, (has(Twist::Horde) ? 14 : 9) + static_cast<int>(coeff())); }

float Run::charge_radius() const { return setup.overcharge >= 2 ? 21.0f : 30.0f; }

std::vector<Site> Run::sites() const {
    Dice own = dice(2);
    std::vector<Site> out;
    const auto add = [&](Site one, int count) { out.insert(out.end(), static_cast<std::size_t>(std::max(0, count)), one); };
    const auto maybe = [&](Site one, float chance) { add(one, own.chance(chance)); };
    const bool guns = setup.kit != Kit::Brawler;
    // The weapons first: on the first planet that one stands nearest.
    if (guns) add(Site::WeaponCrate, 1 + own.chance(0.45f));
    add(Site::Chest, 5 + own.below(2) + (has(Twist::Treasure) ? 3 : 0) + (guns ? 0 : 1));
    add(Site::LargeChest, 1 + own.chance(0.4f) + has(Twist::Stronghold) + has(Twist::Treasure));
    if (stage == 4 || (stage > 2 && own.chance(0.25f))) add(Site::LegendaryChest, 1);
    maybe(Site::GadgetCrate, gadget == Gadget::None ? 0.6f : 0.3f);
    maybe(Site::CursedChest, 0.3f);
    maybe(Site::Ally, 0.5f);
    maybe(Site::Chance, 0.6f);
    maybe(Site::Blood, 0.4f);
    maybe(Site::Combat, 0.5f);
    maybe(Site::Mountain, 0.4f);
    return out;
}

// ---- loot ------------------------------------------------------------------------------------------------

Gear roll(Tier tier, const Run& run, Dice& dice) {
    std::vector<Gear> all;
    for (int i = 0; i < kGears; ++i)
        if (const auto one = static_cast<Gear>(i); info(one).tier == tier && run.available(one)) {
            // Without a gun what is for its ammo is worth nothing.
            const bool ammo = one == Gear::Recycler || one == Gear::Loader || one == Gear::AutoLoad || one == Gear::Tuner;
            if (!ammo || run.setup.kit != Kit::Brawler) all.push_back(one);
        }
    return all.empty() ? Gear::Rounds : pick(all, dice);
}

Tier roll_tier(Site site, const Run& run, Dice& dice) {
    const float at = dice.part();
    // Luck looks for better here too.
    const float luck = run.count(Gear::Lucky) ? 1.5f : 1.0f;
    switch (site) {
        case Site::LargeChest: return at < 0.2f * luck ? Tier::Legendary : Tier::Uncommon;
        case Site::LegendaryChest: return Tier::Legendary;
        case Site::CursedChest: return Tier::Cursed;
        case Site::Combat:
        case Site::Teleporter: return at < 0.12f * luck ? Tier::Legendary : Tier::Uncommon;
        default: return at < 0.02f * luck ? Tier::Legendary : at < 0.24f * luck ? Tier::Uncommon : Tier::Common;
    }
}

Gadget roll_gadget(const Run& run, Dice& dice) {
    std::vector<Gadget> all;
    for (int i = 1; i < static_cast<int>(Gadget::Count); ++i)
        if (const auto one = static_cast<Gadget>(i); one != run.gadget && run.available(one) && (one != Gadget::Fabricator || run.setup.kit != Kit::Brawler)) all.push_back(one);
    return pick(all, dice);
}

std::vector<Offer> roll_weapons(const std::vector<std::pair<int, int>>& owned, int count, const Run& run, Dice& dice) {
    std::vector<Offer> all, out;
    const int least = std::clamp(1 + (run.stage - 1) / 2, 1, 4);      // so that a new one is of some use late
    for (const WeaponInfo& each : weapons()) {
        const auto have = std::find_if(owned.begin(), owned.end(), [&each](const std::pair<int, int>& one) { return one.first == each.item; });
        const int weight = each.tier == Tier::Common ? 10 : each.tier == Tier::Uncommon ? (run.stage > 1 ? 7 : 3) : (run.stage > 2 ? 1 : 0);
        if (have != owned.end()) {
            // One the player has comes more often: it is how it grows.
            if (have->second < kWeaponLevels) all.insert(all.end(), static_cast<std::size_t>(std::max(6, weight)), {each.item, have->second + 1, false});
        } else {
            all.insert(all.end(), static_cast<std::size_t>(weight), {each.item, each.tier == Tier::Legendary ? 1 : least, true});
        }
    }
    while (static_cast<int>(out.size()) < count && !all.empty()) {
        const Offer one = pick(all, dice);
        out.push_back(one);
        all.erase(std::remove_if(all.begin(), all.end(), [&one](const Offer& each) { return each.item == one.item; }), all.end());
    }
    return out;
}

// ---- the director ----------------------------------------------------------------------------------------

std::vector<Foe> roll_deck(const Run& run, Dice& dice) {
    const bool one_kind = run.has(Twist::Stronghold);
    std::vector<int> families;
    for (int i = 0; i < static_cast<int>(Family::Count); ++i) families.push_back(i);
    while (families.size() > (one_kind ? 1u : 2u)) families.erase(families.begin() + dice.below(static_cast<int>(families.size())));
    std::vector<Foe> out;
    for (const Rank rank : {Rank::Small, Rank::Medium, Rank::Large}) {
        std::vector<Foe> all;
        for (const Foe& each : foes())
            if (each.rank == rank && each.from <= run.stage && std::find(families.begin(), families.end(), static_cast<int>(each.family)) != families.end()) all.push_back(each);
        for (int i = 0; i < (rank == Rank::Large ? 1 : 2) && !all.empty(); ++i) {
            const int which = dice.below(static_cast<int>(all.size()));
            out.push_back(all[static_cast<std::size_t>(which)]);
            all.erase(all.begin() + which);
        }
    }
    return out;
}

std::vector<Foe> roll_bosses(const Run& run, int count, Dice& dice) {
    std::vector<Foe> out, all;
    if (run.stage % kPlanetsToWin == 0) {
        out.push_back(bosses().back());
        --count;
    }
    for (const Foe& each : bosses())
        if (each.from <= run.stage && each.oclass != bosses().back().oclass) all.push_back(each);
    for (; count > 0 && !all.empty(); --count) {
        const int which = dice.below(static_cast<int>(all.size()));
        out.push_back(all[static_cast<std::size_t>(which)]);
        all.erase(all.begin() + which);
    }
    return out;
}

Elite roll_elite(const Run& run, Dice& dice) {
    if (run.stage > kPlanetsToWin && dice.chance(0.25f)) return Elite::Omega;
    return static_cast<Elite>(1 + dice.below(4));
}

void Director::begin(const Run& run) {
    credits_ = 24.0 + 10.0 * run.coeff();
    wait_ = 6.0f;
}

std::optional<Director::Send> Director::tick(const Run& run, float seconds, int alive, bool charging, Dice& dice) {
    credits_ += run.credits(charging) * seconds;
    wait_ -= seconds;
    if (wait_ > 0 || run.deck.empty()) return std::nullopt;
    const int room = run.alive_most() - alive;
    if (room <= 0) {
        // What nobody can be sent for makes the next ones stronger, but not without an end.
        credits_ = std::min(credits_, 500.0 * run.coeff());
        wait_ = 2.0f;
        return std::nullopt;
    }
    const auto drop = [this] { return credits_; };
    std::vector<const Foe*> all;
    for (const Foe& each : run.deck)
        if (each.cost <= drop()) {
            // Those that are far too cheap by now come seldom.
            const int weight = each.rank == Rank::Small ? 6 : each.rank == Rank::Medium ? 4 : 2;
            all.insert(all.end(), static_cast<std::size_t>(each.cost * 12.0f < credits_ ? std::max(1, weight / 3) : weight), &each);
        }
    if (all.empty()) {
        wait_ = 1.5f;
        return std::nullopt;
    }
    Send out;
    out.foe = *pick(all, dice);
    const float cheaper = (run.has(Twist::Elites) ? 0.35f : 1.0f) * (run.setup.overcharge >= 6 ? 0.5f : 1.0f);
    // An elite where there is enough for one, and mostly not on the first planet.
    const Elite elite = roll_elite(run, dice);
    const float times = info(elite).cost * cheaper;
    if (out.foe.cost * times <= credits_ && dice.chance(run.has(Twist::Elites) ? 0.6f : 0.35f)) out.elite = elite;
    const double each = out.foe.cost * (out.elite == Elite::None ? 1.0f : times);
    const int most = out.elite != Elite::None ? 1 : out.foe.rank == Rank::Small ? 4 : out.foe.rank == Rank::Medium ? 3 : 1;
    out.count = std::clamp(static_cast<int>(credits_ / each), 1, std::min(room, most));
    credits_ -= each * out.count;
    wait_ = dice.between(2.5f, 7.0f);
    return out;
}

// ---- when it is over -------------------------------------------------------------------------------------

std::vector<const Unlock*> check(const Run& run, const Moment& moment, Profile& profile) {
    std::vector<const Unlock*> out;
    const auto done = [&](const char* id, bool is) {
        if (!is || !profile.done.insert(id).second) return;
        for (const Unlock& each : unlocks())
            if (std::string(each.id) == id) out.push_back(&each);
    };
    done("first", moment.cleared);
    done("sharp", run.crits >= 60);
    done("exterminator", run.kills >= 150);
    done("oldschool", moment.cleared && run.only_wrench);
    done("highroller", run.chances >= 3);
    done("leader", moment.allies >= 3);
    done("quick", moment.cleared && run.seconds - run.stage_began < 240);
    done("untouched", moment.boss_untouched);
    done("hoarder", std::any_of(run.gear.begin(), run.gear.end(), [](int each) { return each >= 5; }));
    done("eliter", run.elites >= 15);
    done("deep", run.stage >= 4);
    done("beyond", run.stage >= 7);
    done("victory", run.won);
    done("donor", run.bloods >= 3);
    done("close", moment.close_call);
    done("topped", moment.topped);
    done("spender", run.chests_here >= 7);
    done("arsenal", moment.weapons >= 5);
    return out;
}

void finish(const Run& run, const std::string& when, const std::string& ended, Profile& profile) {
    ++profile.runs;
    profile.kills += run.kills;
    profile.planets += std::max(0, run.stage - 1);
    profile.best_planets = std::max(profile.best_planets, run.stage);
    if (run.won) {
        ++profile.wins[static_cast<std::size_t>(run.setup.difficulty)];
        if (profile.best_seconds == 0 || run.seconds < profile.best_seconds) profile.best_seconds = static_cast<float>(run.seconds);
        if (run.setup.difficulty == Difficulty::Hard && run.setup.overcharge == profile.overcharge) profile.overcharge = std::min(kOverchargeMost, profile.overcharge + 1);
    }
    Past past;
    past.when = when;
    past.difficulty = run.setup.difficulty;
    past.overcharge = run.setup.overcharge;
    past.kit = run.setup.kit;
    past.seed = run.seed;
    past.planets = run.stage;
    past.kills = run.kills;
    past.items = run.items();
    past.seconds = static_cast<float>(run.seconds);
    past.won = run.won;
    past.ended = ended;
    profile.last.insert(profile.last.begin(), std::move(past));
    if (profile.last.size() > kPastMost) profile.last.resize(kPastMost);
}

std::string clock_text(double seconds) {
    const int all = std::max(0, static_cast<int>(seconds));
    char text[32];
    if (all >= 3600) std::snprintf(text, sizeof text, "%d:%02d:%02d", all / 3600, all / 60 % 60, all % 60);
    else std::snprintf(text, sizeof text, "%02d:%02d", all / 60, all % 60);
    return text;
}

}  // namespace sandbox::rogue
