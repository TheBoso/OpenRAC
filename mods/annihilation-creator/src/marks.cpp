#include "marks.hpp"

#include "course.hpp"
#include "disc.hpp"
#include "leveldata.hpp"

namespace annihilation {
namespace {

// From a mark's variables to an enemy's own.
struct Copy {
    std::size_t from;
    std::uint32_t to;
    enum As { Word, Above, Byte, Half } as = Word;   // Above: only what is over 0
};

struct Rule {
    int oclass;
    std::vector<Copy> copies;
    std::vector<Order> also;      // that the game sets with them
};

// How far each sees and in which part of the level, before it has seen anybody and after.
constexpr std::size_t kLooksIn = 0x00, kSees = 0x04, kKeepsTo = 0x08, kSeesAfter = 0x0C;

// By the names of the game's copy_settings of each class.
const std::vector<Rule> kRules = {
    {kSaucer,
     {{kLooksIn, 0x2D0}, {kSees, 0x2D4, Copy::Above}, {kKeepsTo, 0x2D8}, {kSeesAfter, 0x2DC, Copy::Above}, {0x10, 0x2FC}, {0x14, 0x300}, {0x18, 0x304}, {0x1C, 0x310}, {0x20, 0x314},
      {kWaitsUnder, 0x344}, {0x34, 0x348}, {0x38, 0x34C}, {0x40, 0x350}, {0x44, 0x354}, {0x48, 0x35C}, {0x68, 0x3A0}, {0x88, 0x3C0}},
     // Nobody aboard, and the height that it comes at.
     {{0x318, 4, -1}, {0x360, 4, -1}, {0x364, 4, -1}, {0x368, 4, -1}, {0x36C, 4, -1}, {0x370, 4, -1}, {0x374, 4, -1}, {0x378, 4, -1}, {0x37C, 4, -1}, {0x380, 4, -1}, {0x384, 4, -1},
      {0x398, 4, static_cast<std::int32_t>(0xBF800000)}}},
    {kDropped,
     {{kLooksIn, 0x2D0}, {kSees, 0x2D4, Copy::Above}, {kKeepsTo, 0x2D8}, {kSeesAfter, 0x2DC, Copy::Above}, {0x10, 0x338}, {0x18, 0x33C}, {0x1C, 0x340}, {0x88, 0x5E4}},
     {{0x344, 2, 0}, {0x346, 2, 0}}},
    {0x16E4, {{kLooksIn, 0x2E0}, {kSees, 0x2E4, Copy::Above}, {kKeepsTo, 0x2E8}, {kSeesAfter, 0x2EC, Copy::Above}, {0x10, 0x348}, {0x18, 0x34C}}, {{0x344, 4, -1}, {0x350, 4, 0}}},
    {0x16E5,
     {{0x80, 0x25D, Copy::Byte}, {kLooksIn, 0x2E0}, {kSees, 0x2E4, Copy::Above}, {kKeepsTo, 0x2E8}, {kSeesAfter, 0x2EC, Copy::Above}, {0x14, 0x300}, {0x20, 0x304}, {0x68, 0x38C},
      {0x24, 0x308}, {0x10, 0x30C}, {0x1C, 0x318}, {0x18, 0x31C}, {0x74, 0x4D0}, {0x78, 0x4D4}, {0x88, 0x500}},
     // No other moby, and no group of them, that it waits for.
     {{0x310, 4, -1}, {0x314, 4, -1}, {0x374, 4, 0}}},
    {0x18A2,
     {{kLooksIn, 0x2D0}, {kSees, 0x2D4, Copy::Above}, {kKeepsTo, 0x2D8}, {kSeesAfter, 0x2DC, Copy::Above}, {0x10, 0x2EC}, {0x14, 0x2F8}, {0x18, 0x2FC}, {0x1C, 0x3A8}, {0x20, 0x3B0},
      {0x5C, 0x3C0}, {0x68, 0x3D0}, {0x74, 0x410}, {0x78, 0x414}, {0x88, 0x424}},
     {{0x3C8, 4, -1}, {0x3CC, 4, -1}, {0x3B4, 4, 0}, {0x41C, 4, 0}, {0x3AC, 4, -1}}},
    {0x1B39,
     {{0x80, 0x26D, Copy::Byte}, {kLooksIn, 0x370}, {kSees, 0x374, Copy::Above}, {kKeepsTo, 0x378}, {kSeesAfter, 0x37C, Copy::Above}, {0x10, 0x380}, {0x14, 0x384}, {0x38, 0x388},
      {0x68, 0x394}, {0x78, 0x390}, {kWaitsUnder, 0x3AB, Copy::Byte}, {0x84, 0x3C4}, {0x88, 0x3D0}, {0x8C, 0x3A8, Copy::Half}},
     {{0x398, 4, -1}, {0x39C, 4, -1}}},
};

const Rule* rule_of(int oclass) {
    for (const Rule& each : kRules)
        if (each.oclass == oclass) return &each;
    return nullptr;
}

}  // namespace

bool has_marks(int oclass) { return rule_of(oclass) != nullptr; }

bool by_marks(const Placed& placed, int planet) {
    return !placed.freely && !placed.marks.empty() && !placed.ally && (brings_crew(placed.group.oclass) || (placed.group.level == planet && has_marks(placed.group.oclass)));
}

Order waits_aboard() { return {0x346, 2, 1}; }

Marked read_mark(const std::vector<std::uint8_t>& data, int mark, int oclass) {
    Marked made;
    const Rule* rule = rule_of(oclass);
    if (!rule || data.empty()) return made;
    try {
        const Data level(data);
        if (level.oclass(mark) != kMarkClass) return made;
        made.at = level.at(mark);
        made.rises = oclass == kSaucer && level.var(mark, kWaitsUnder) > 0;
        for (const Copy& each : rule->copies) {
            const std::int32_t value = level.var(mark, each.from / 4 * 4);
            if (each.as == Copy::Above) {
                if (level.share(mark, each.from) > 0) made.orders.push_back({each.to, 4, value});
            } else {
                made.orders.push_back({each.to, each.as == Copy::Byte ? 1 : each.as == Copy::Half ? 2 : 4, value});
            }
        }
        made.orders.insert(made.orders.end(), rule->also.begin(), rule->also.end());
    } catch (const Broken&) {
        return {};
    }
    return made;
}

const Marked& Marks::of(int planet, int mark, int oclass) {
    if (planet != planet_) {
        planet_ = planet;
        data_ = level_data(disc_, planet);
        read_.clear();
    }
    const auto [there, fresh] = read_.try_emplace({mark, oclass});
    if (fresh) there->second = read_mark(data_, mark, oclass);
    return there->second;
}

}  // namespace annihilation
