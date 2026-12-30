// Roguelike Mode's page in the menu: what the next run is to be like, what there is to unlock, all that can be found,
// and how the last runs went. Part of the menu.
#include <algorithm>
#include <cmath>
#include <iterator>

#include "rogue.hpp"
#include "spawnmenu.hpp"

namespace sandbox {
namespace {

using namespace rogue;

constexpr std::uint32_t kText = 0xFFCC66FF, kDim = 0xC89A52FF, kBright = 0xFFFFFFFF, kThin = 0xDE992260, kEdge = 0xDE9922C0, kOver = 0xDE992270, kOn = 0xDE9922B0, kWell = 0x00000058, kGood = 0x8CE08CFF,
                        kHidden = 0x20100880;
constexpr float kPlain = 0.72f, kSmall = 0.62f, kTitle = 0.62f, kLeast = 0.5f;

const Unlock* lock_of(const Profile& profile, const char* id) {
    for (const Unlock& each : unlocks()) {
        const char* const gives = each.kit != Kit::Count ? info(each.kit).id : each.gadget != Gadget::None ? info(each.gadget).id : info(each.gear).id;
        if (std::string(gives) == id && !profile.done.count(each.id)) return &each;
    }
    return nullptr;
}

}  // namespace

void SpawnMenu::line_of(float x, float y, float w, float size, std::uint32_t colour, const std::string& text) {
    size = std::clamp(size * w / std::max(1.0f, letters_.measure(text, size, Face::Narrow)), kLeast, size);
    slate_->text(x, y, size, Face::Narrow, colour, letters_.fit(text, w, size, Face::Narrow));
}

void SpawnMenu::draw_rogue(float x, float y, float w, float h) {
    constexpr const char* pages[] = {"New run", "Challenges", "Items", "Record"};
    const float each = (w - 12) / 4;
    grid_ = {};
    for (int i = 0; i < 4; ++i)
        if (button(x + static_cast<float>(i) * (each + 4), y, each, pages[i], rogue_page_ == i)) {
            rogue_page_ = i;
            noise_ = Noise::Move;
        }
    y += 40;
    h -= 40;
    switch (rogue_page_) {
        case 1: return draw_challenges(x, y, w, h);
        case 2: return draw_logbook(x, y, w, h);
        case 3: return draw_record(x, y, w, h);
        default: return draw_new_run(x, y, w, h);
    }
}

void SpawnMenu::draw_new_run(float x, float y, float w, float h) {
    Setup& setup = rogue_.setup;
    const float foot = y + h;
    const auto changed = [this] { order(Order::Do::Rogue); };
    heading(x, y, w, "Roguelike Mode");
    line_of(x + 3, y, w - 6, kPlain, kText, "You lose all weapons and gadgets and are sent to a random planet. Loot it, upgrade, start the teleporter and beat its boss.");
    line_of(x + 3, y + 19, w - 6, kPlain, kText, "The longer it takes, the stronger the enemies get. Clear 5 planets to win. If you die, the run is over.");
    line_of(x + 3, y + 38, w - 6, kPlain, kDim, "Your own weapons, bolts and progress are restored afterwards, and your save is not changed.");
    y += 66;

    const float third = (w * 0.5f - 12) / 3, half = x + w * 0.5f + 8, wide = w * 0.5f - 8;
    slate_->text(x + 3, y, kPlain, Face::Narrow, kText, "Difficulty");
    slate_->text(half + 3, y, kPlain, Face::Narrow, kText, "Seed");
    for (int i = 0; i < kDifficulties; ++i)
        if (button(x + static_cast<float>(i) * (third + 4), y + 19, third, difficulty_name(static_cast<Difficulty>(i)), static_cast<int>(setup.difficulty) == i)) {
            setup.difficulty = static_cast<Difficulty>(i);
            changed();
        }
    constexpr const char* seeds[] = {"Random", "Daily", "Custom"};
    for (int i = 0; i < 3; ++i)
        if (button(half + static_cast<float>(i) * (third + 4), y + 19, third, seeds[i], static_cast<int>(setup.seeded) == i)) {
            setup.seeded = static_cast<Setup::Seed>(i);
            changed();
        }
    y += 52;
    if (setup.difficulty == Difficulty::Hard && rogue_.overcharge > 0) {
        float at = y, part = static_cast<float>(setup.overcharge) / static_cast<float>(rogue_.overcharge);
        if (slider("overcharge", x, at, w * 0.5f - 8, "Overcharge", std::to_string(setup.overcharge) + " of " + std::to_string(rogue_.overcharge), part)) {
            setup.overcharge = static_cast<int>(std::lround(part * static_cast<float>(rogue_.overcharge)));
            changed();
        }
        for (int i = 1; i <= setup.overcharge; ++i) line_of(x + 3 + (i > 4 ? w * 0.25f : 0), at + static_cast<float>((i - 1) % 4) * 15, w * 0.25f - 8, kLeast + 0.04f, kDim, overcharge_text(i));
    } else {
        line_of(x + 3, y + 3, w * 0.5f - 14, kSmall, kDim, setup.difficulty == Difficulty::Hard ? "Win on Hard to unlock Overcharge: harder still." : setup.difficulty == Difficulty::Easy ? "Enemies are weaker and get stronger slowly." : "The way it is meant to be played.");
    }
    if (setup.seeded == Setup::Seed::Fixed) {
        slate_->text(half + 3, y + 5, kPlain, Face::Narrow, kBright, seed_text(setup.seed));
        if (button(half + wide - 2 * third * 0.8f - 4, y, third * 0.8f, "Paste")) order(Order::Do::RogueSeed);
        if (button(half + wide - third * 0.8f, y, third * 0.8f, "New")) order(Order::Do::RogueSeed, {}, 1);
    } else {
        line_of(half + 3, y + 3, wide - 6, kSmall, kDim, setup.seeded == Setup::Seed::Daily ? "The same run for everybody today, with everything unlocked." : "A new run each time.");
    }
    y += setup.difficulty == Difficulty::Hard && setup.overcharge > 0 ? 104.0f : 46.0f;

    slate_->text(x + 3, y, kPlain, Face::Narrow, kText, "Kit");
    y += 20;
    const float gap = 6, tile = (w - gap * static_cast<float>(kKits - 1)) / static_cast<float>(kKits), high = 104;
    std::string note = info(setup.kit).text;
    for (int i = 0; i < kKits; ++i) {
        const auto kit = static_cast<Kit>(i);
        const float left = x + static_cast<float>(i) * (tile + gap);
        const bool here = hot(left, y, tile, high), has = rogue_.has(kit), on = setup.kit == kit;
        slate_->fill(left, y, tile, high, on ? 0xB7651490 : here ? 0xB7651450 : kWell);
        for (const float line : {y, y + high - 1}) slate_->fill(left, line, tile, 1, on || here ? kEdge : kThin);
        const float size = std::min(tile - 8, high - 26);
        slate_->icon(left + (tile - size) / 2, y + 3, size, size, info(kit).icon, has ? 0xFFFFFFFF : kHidden);
        const char* const name = has ? info(kit).name : "Locked";
        const float wide_as = letters_.measure(name, kSmall, Face::Narrow);
        line_of(left + std::max(3.0f, (tile - wide_as) / 2), y + high - 20, tile - 6, kSmall, on || here ? kBright : has ? kText : kDim, name);
        if (!here) continue;
        const Unlock* const lock = has ? nullptr : lock_of(rogue_, info(kit).id);
        note = lock ? std::string(info(kit).name) + ". To unlock: " + lock->text : info(kit).text;
        if (hands_->left_down && has) {
            setup.kit = kit;
            noise_ = Noise::Move;
            changed();
        }
    }
    line_of(x + 3, y + high + 8, w - 6, kPlain, kBright, note);

    // Large: it is what the page is for.
    const float bw = 260, bx = x + (w - bw) / 2, by = std::min(y + high + 44, foot - 46);
    const bool here = hot(bx, by, bw, 42);
    slate_->fill(bx, by, bw, 42, here ? 0xDE9922E0 : kOn);
    for (const float line : {by, by + 41}) slate_->fill(bx, line, bw, 1, kEdge);
    const char* const start = "Start run";
    slate_->text(bx + (bw - letters_.measure(start, 0.9f, Face::Wide)) / 2, by + 11, 0.9f, Face::Wide, kBright, start);
    if (here && hands_->left_down) {
        noise_ = Noise::Choose;
        order(Order::Do::Run);
    }
}

void SpawnMenu::draw_challenges(float x, float y, float w, float h) {
    const auto& all = unlocks();
    heading(x, y, w, ("Challenges: " + std::to_string(rogue_.done.size()) + " of " + std::to_string(all.size())).c_str());
    h -= 26;
    const float line = std::min(28.0f, h / static_cast<float>(all.size()));
    for (const Unlock& each : all) {
        const bool done = rogue_.done.count(each.id) != 0;
        slate_->fill(x, y, w, line - 3, done ? 0x3A7A2A50 : kWell);
        slate_->fill(x + 7, y + (line - 3) / 2 - 5, 10, 10, done ? kGood : 0x00000090);
        line_of(x + 26, y + 5, w * 0.24f, kPlain, done ? kBright : kText, each.name);
        line_of(x + 32 + w * 0.24f, y + 5, w * 0.40f, kPlain, kText, each.text);
        line_of(x + 40 + w * 0.65f, y + 5, w * 0.35f - 44, kPlain, done ? kGood : kDim, reward_name(each));
        y += line;
    }
}

void SpawnMenu::draw_logbook(float x, float y, float w, float h) {
    const int all = kGears + static_cast<int>(Gadget::Count) - 1;
    heading(x, y, w, ("Found: " + std::to_string(rogue_.found.size()) + " of " + std::to_string(all)).c_str());
    const float size = 58, gap = 5;
    const int across = std::max(1, static_cast<int>((w + gap) / (size + gap)));
    Item tip;
    const auto one = [&](int at, const char* id, const char* name, const char* icon, const char* text, std::uint32_t colour) {
        const float left = x + static_cast<float>(at % across) * (size + gap), top = y + static_cast<float>(at / across) * (size + gap);
        const bool found = rogue_.found.count(id) != 0;
        const Unlock* const lock = lock_of(rogue_, id);
        const bool here = hot(left, top, size, size);
        slate_->fill(left, top, size, size, here ? 0xB7651490 : kWell);
        slate_->fill(left, top + size - 2, size, 2, colour);
        slate_->icon(left + 2, top + 1, size - 4, size - 4, icon, found ? 0xFFFFFFFF : kHidden);
        if (!found) slate_->text(left + size / 2 - 5, top + size / 2 - 11, 1.0f, Face::Narrow, lock ? 0xFF7050FF : kDim, lock ? "!" : "?");
        if (!here) return;
        tip.name = found || lock ? name : "Not found yet";
        tip.note = found ? text : lock ? std::string("Locked. To unlock: ") + lock->text : "Find it in a run to see what it does.";
    };
    int at = 0;
    for (int tier = 0; tier < kTiers; ++tier) {
        slate_->text(x + 3, y, kSmall, Face::Narrow, tier_colour(static_cast<Tier>(tier)), tier_name(static_cast<Tier>(tier)));
        y += 17;
        at = 0;
        for (int i = 0; i < kGears; ++i)
            if (const GearInfo& each = info(static_cast<Gear>(i)); each.tier == static_cast<Tier>(tier)) one(at++, each.id, each.name, each.icon, each.text, tier_colour(each.tier));
        y += static_cast<float>((at + across - 1) / across) * (size + gap) + 4;
    }
    slate_->text(x + 3, y, kSmall, Face::Narrow, 0x60C0FFFF, "Gadgets");
    y += 17;
    at = 0;
    for (int i = 1; i < static_cast<int>(Gadget::Count); ++i) {
        const GadgetInfo& each = info(static_cast<Gadget>(i));
        one(at++, each.id, each.name, each.icon, each.text, 0x60C0FFFF);
    }
    if (!tip.name.empty()) draw_tip(tip);
    (void)h;
}

void SpawnMenu::draw_record(float x, float y, float w, float h) {
    const float foot = y + h, half = (w - 24) / 2;
    heading(x, y, w, "Record");
    const auto line = [&](float left, float at, const char* name, const std::string& value) {
        slate_->text(left + 3, at, kPlain, Face::Narrow, kDim, name);
        slate_->text(left + half - letters_.measure(value, kPlain, Face::Narrow) - 3, at, kPlain, Face::Narrow, kBright, value);
    };
    line(x, y, "Runs", std::to_string(rogue_.runs));
    line(x, y + 19, "Enemies defeated", std::to_string(rogue_.kills));
    line(x, y + 38, "Most planets reached", std::to_string(rogue_.best_planets));
    line(x + half + 24, y, "Wins (Easy, Normal, Hard)", std::to_string(rogue_.wins[0]) + ", " + std::to_string(rogue_.wins[1]) + ", " + std::to_string(rogue_.wins[2]));
    line(x + half + 24, y + 19, "Fastest win", rogue_.best_seconds > 0 ? clock_text(rogue_.best_seconds) : "-");
    line(x + half + 24, y + 38, "Overcharge unlocked", std::to_string(rogue_.overcharge) + " of " + std::to_string(kOverchargeMost));
    y += 70;
    heading(x, y, w, "Last runs");
    if (rogue_.last.empty()) slate_->text(x + 3, y + 4, kPlain, Face::Narrow, kDim, "No runs yet.");
    for (const Past& each : rogue_.last) {
        if (y + 34 > foot) break;
        slate_->fill(x, y, w, 32, each.won ? 0x3A7A2A50 : kWell);
        line_of(x + 8, y + 8, w * 0.13f, kPlain, each.won ? kGood : 0xFF7050FF, each.won ? "Victory" : "Defeat");
        line_of(x + 12 + w * 0.13f, y + 8, w * 0.16f - 6, kPlain, kText, info(each.kit).name);
        line_of(x + 16 + w * 0.29f, y + 8, w * 0.14f, kPlain, kText, std::string(difficulty_name(each.difficulty)) + (each.overcharge ? " +" + std::to_string(each.overcharge) : ""));
        line_of(x + 20 + w * 0.43f, y + 8, w * 0.34f, kPlain, kText, "Planet " + std::to_string(each.planets) + ", " + clock_text(each.seconds) + ", " + std::to_string(each.kills) + (each.kills == 1 ? " kill" : " kills"));
        if (button(x + w - 128, y + 3, 124, "Use seed")) {
            rogue_.setup.seeded = Setup::Seed::Fixed;
            rogue_.setup.seed = each.seed;
            rogue_page_ = 0;
            order(Order::Do::Rogue);
        }
        y += 36;
    }
}

}  // namespace sandbox
