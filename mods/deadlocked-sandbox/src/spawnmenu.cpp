#include "spawnmenu.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "catalogue.hpp"
#include "field.hpp"
#include "look.hpp"

namespace sandbox {
namespace {

using look::kBright, look::kCalm, look::kDim, look::kText;

// The window, its bars and the page between them.
constexpr float kOutX = 22.0f, kOutTop = 18.0f, kOutFoot = 702.0f, kBarHigh = 30.0f, kFootHigh = 24.0f;
constexpr float kEdgeX = kOutX + look::kSteelWide, kBarTop = kOutTop + look::kSteelWide, kTop = kBarTop + kBarHigh + 2, kFootTop = kOutFoot - look::kSteelWide - kFootHigh, kFoot = kFootTop - 2, kGap = 12.0f;
constexpr float kSettingsWide = 292.0f, kSideWide = 196.0f, kPad = 12.0f;
constexpr float kNarrow = 1100.0f, kSettingsNarrow = 244.0f, kSideNarrow = 166.0f;   // on a picture no wider than that
constexpr float kTileWide = 98.0f, kTileHigh = 118.0f, kTileGap = 8.0f, kPictureHigh = 84.0f;
constexpr float kLineHigh = 24.0f;
constexpr float kPlain = 0.72f, kSmall = 0.62f, kTitle = 0.62f, kLeast = 0.44f;     // sizes of letters
constexpr float kDragsFrom = 9.0f;
constexpr int kTipAfter = 14, kSureFor = 180;
constexpr float kBarWide = 8.0f;

constexpr float kHealths[] = {0, 1, 5, 10, 25, 50, 100, 200, 400, 800, 1500, 3000, 9999};
constexpr float kDamages[] = {0, 0.25f, 0.5f, 1, 2, 3, 5, 10, 25, 100};
// Of a spawner.
constexpr float kEverys[] = {0.25f, 0.5f, 1, 2, 3, 5, 8, 10, 15, 20, 30, 45, 60, 90, 120, 180, 300};
constexpr float kAlives[] = {1, 2, 3, 4, 5, 6, 8, 10, 12, 15, 20, 25, 30, 40, 50};
constexpr float kInAlls[] = {0, 1, 2, 3, 5, 10, 15, 20, 30, 50, 100, 200, 500, 999};
constexpr float kRounds[] = {0, 1, 2, 3, 4, 5, 6, 8, 10, 12, 15, 20, 30, 40};
constexpr float kNears[] = {0, 5, 10, 15, 20, 30, 40, 60, 80, 100, 150, 200};
constexpr int kAtOnceMost = 10;
// Of Warfare.
constexpr float kWarEverys[] = {0.25f, 0.5f, 1, 1.5f, 2, 3, 4, 5, 8, 10, 15, 20, 30};
constexpr float kWarNears[] = {3, 5, 8, 10, 12, 15, 20, 25, 30, 40, 50, 60, 80};

std::string number_text(double value) {
    char text[32];
    std::snprintf(text, sizeof text, value < 9.95 ? "%.2f" : "%.0f", value);
    std::string out = text;
    while (out.find('.') != std::string::npos && (out.back() == '0' || out.back() == '.')) {
        const bool dot = out.back() == '.';
        out.pop_back();
        if (dot) break;
    }
    return out;
}

template <std::size_t N>
std::size_t nearest(const float (&list)[N], float value) {
    std::size_t best = 0;
    for (std::size_t i = 1; i < N; ++i)
        if (std::fabs(list[i] - value) < std::fabs(list[best] - value)) best = i;
    return best;
}

// How far along a list a value is, and the value there.
template <std::size_t N>
float part_of(const float (&list)[N], float value) {
    return static_cast<float>(nearest(list, value)) / static_cast<float>(N - 1);
}
template <std::size_t N>
float at_part(const float (&list)[N], float part) {
    return list[static_cast<std::size_t>(std::lround(std::clamp(part, 0.0f, 1.0f) * static_cast<float>(N - 1)))];
}

Side usual_side(const Toy& toy) { return usual_ally(toy) ? Side::Friend : Side::Enemy; }

bool inside(const Hands& hands, float x, float y, float w, float h) { return hands.x >= x && hands.x < x + w && hands.y >= y && hands.y < y + h; }

}  // namespace

// ---- lines at the pointer ----------------------------------------------------------------------------------

Noise Lines::tick(const Hands& hands, const Letters& letters, Slate& slate, std::vector<Zone>& zones) {
    if (lines_.empty()) return Noise::None;
    float wide = letters.measure(title_, kSmall, Face::Wide);
    for (const Line& line : lines_) wide = std::max(wide, letters.measure(line.text, kPlain, Face::Narrow));
    const float w = std::clamp(wide + 44.0f, 180.0f, 430.0f), h = 46.0f + kLineHigh * static_cast<float>(lines_.size());
    const float x = std::clamp(x_, 14.0f, std::max(14.0f, hands.width - w - 14.0f)), y = std::clamp(y_, 14.0f, std::max(14.0f, kScreenHigh - h - 14.0f));
    look::window(slate, x, y, w, h, true);
    look::bar(slate, x + look::kSteelWide, y + look::kSteelWide, w - 2 * look::kSteelWide, 24);
    slate.text(x + 18, y + 13, kSmall, Face::Wide, kBright, letters.fit(title_, w - 36, kSmall, Face::Wide));
    const bool fresh = std::exchange(fresh_, false);
    int chosen = -1;
    for (std::size_t i = 0; i < lines_.size(); ++i) {
        const float at = y + 35 + kLineHigh * static_cast<float>(i);
        zones.push_back({x + 11, at, w - 22, kLineHigh});
        const bool here = inside(hands, x + 11, at, w - 22, kLineHigh);
        if (here) look::cursor(slate, x + 10, at, w - 20, kLineHigh);
        slate.text(x + 20, at + 5, kPlain, Face::Narrow, here ? kBright : kText, lines_[i].text);
        if (here && hands.left_down && !fresh) chosen = static_cast<int>(i);
    }
    if (chosen >= 0) {
        const Line line = lines_[static_cast<std::size_t>(chosen)];
        if (!line.stays) close();
        line.take();
        return Noise::Choose;
    }
    if (hands.escape || ((hands.left_down || hands.right_down) && !fresh && !inside(hands, x, y, w, h))) {
        close();
        return Noise::Back;
    }
    return Noise::None;
}

// ---- the menu ----------------------------------------------------------------------------------------------

void SpawnMenu::open(bool search) {
    if (!open_) noise_ = Noise::Choose;
    open_ = true;
    typing_ = search;
    if (search) wanted_.clear();
}

void SpawnMenu::close() {
    if (open_) noise_ = Noise::Back;
    open_ = typing_ = pressed_ = dragging_ = false;
    edit_.reset();
    grip_.clear();
    lines_.close();
}

void SpawnMenu::edit(int number, const Stood& spawner) {
    if (!spawner.spawns) return;
    set_tab(Tab::Utility);
    const std::vector<Category>& all = shelf_.categories(tab_);
    const auto page = [&](int which) {
        for (std::size_t i = 0; i < all.size(); ++i)
            if (all[i].sort == Category::Sort::Kind && all[i].which == which) set_category(i);
    };
    if (!spawner_page()) page(static_cast<int>(Tool::Spawner));
    edit_ = spawner;
    edit_number_ = number;
}

void SpawnMenu::order_edit() {
    Item item;
    item.toy = edit_->toy;
    order(Order::Do::Respawn, std::move(item), edit_number_);
    orders_.back().how = edit_->how;
    orders_.back().spawns = edit_->spawns;
}

void SpawnMenu::set_tab(Tab tab) {
    if (tab != tab_) edit_.reset();
    tab_ = tab;
    wanted_.clear();
    typing_ = false;
}

// Until one is chosen, all of them, and the first tool; scenery is by planet only, and the one the player is on comes
// first.
std::size_t SpawnMenu::category() const {
    if (const auto known = category_.find(tab_); known != category_.end()) return known->second;
    if (tab_ == Tab::Utility) return 1;
    if (tab_ != Tab::Scenery) return 0;
    const std::vector<Category>& all = shelf_.categories(tab_);
    for (std::size_t i = 0; i < all.size(); ++i)
        if (all[i].sort == Category::Sort::Planet && all[i].which == facts_->level) return i;
    return 0;
}

void SpawnMenu::set_category(std::size_t category) {
    category_[tab_] = category;
    if (!spawner_page()) edit_.reset();
    rolls_["grid"] = {};
    wanted_.clear();
    typing_ = false;
}

bool SpawnMenu::over(float x, float y, float w, float h) const { return !lines_.on() && !dragging_ && inside(*hands_, x, y, w, h); }

bool SpawnMenu::hot(float x, float y, float w, float h) {
    if (!lines_.on()) zones_.push_back({x, y, w, h});
    return over(x, y, w, h) && grip_.empty();
}

std::optional<Stock> SpawnMenu::stock() const {
    const auto which = tool();
    if (!which) return std::nullopt;
    const auto known = stock_.find(*which);
    const int number = known != stock_.end() ? known->second : *which == Tool::Warfare ? -1 : 0;
    return number < 0 ? std::nullopt : std::optional<Stock>(static_cast<Stock>(number));
}

// It takes part from now on, or for another side.
void SpawnMenu::enlist(const Toy& toy, std::optional<Side> side) {
    if (const auto known = war_.find(toy); known != war_.who.end()) {
        if (side) known->side = *side;
    } else if (war_.who.size() < kFightersMost) {
        war_.who.push_back({toy, side ? *side : usual_side(toy), 50});
    }
    order(Order::Do::War);
}

void SpawnMenu::toggle_fighter(const Item& item) {
    const auto known = war_.find(item.toy);
    if (known == war_.who.end()) return enlist(item.toy);
    war_.who.erase(known);
    order(Order::Do::War);
}

How SpawnMenu::how(const Item& item) const {
    How how = how_;
    if (usual_) how.side = usual_side(item.toy);
    return how;
}

void SpawnMenu::order(Order::Do what, Item item, int number) {
    Order out;
    out.what = what;
    out.how = how(item);
    out.item = std::move(item);
    out.number = number;
    orders_.push_back(std::move(out));
}

void SpawnMenu::take_item(const Item& item, bool pointed) {
    noise_ = Noise::Choose;
    switch (item.what) {
        case Item::What::Toy:
            if (war_page()) {
                toggle_fighter(item);
                break;
            }
            if (edit_ && !pointed) {
                edit_->toy = item.toy;
                order_edit();
                break;
            }
            order(Order::Do::Put, item);
            orders_.back().pointed = pointed;
            if (spawner_page()) orders_.back().spawns = spawns_;
            break;
        case Item::What::Arm: order(Order::Do::Give, item, item.number); break;
        case Item::What::Arms: order(Order::Do::Arms); break;
        case Item::What::Mod: order(Order::Do::Mod, item, item.number); break;
        case Item::What::Planet: order(Order::Do::Travel, item, item.number); break;
        case Item::What::Scene: order(Order::Do::Load, item, item.number); break;
        case Item::What::Save: order(Order::Do::Save); break;
        case Item::What::Paste: order(Order::Do::Paste); break;
    }
}

// What else can be done with one: right click.
void SpawnMenu::ask_item(const Item& item) {
    std::vector<Lines::Line> lines;
    const auto put = [this, item](const How& how) {
        order(Order::Do::Put, item);
        orders_.back().how = how;
    };
    const auto with = [&](std::string text, const std::function<void(How&)>& change) {
        How how = this->how(item);
        change(how);
        lines.push_back({std::move(text), [put, how] { put(how); }});
    };
    const Lines::Line spawner{"Create spawner", [this, item] {
                                  order(Order::Do::Put, item);
                                  orders_.back().spawns = spawns_;
                              }};
    const auto side = [&](const char* text, Side of) { lines.push_back({text, [this, item, of] { enlist(item.toy, of); }}); };
    if (item.what == Item::What::Toy && war_page()) {
        side("Add to Warfare as enemy", Side::Enemy);
        side("Add to Warfare as ally", Side::Friend);
        side("Add to Warfare as neutral", Side::Calm);
        if (war_.find(item.toy) != war_.who.end()) lines.push_back({"Remove from Warfare", [this, item] { toggle_fighter(item); }});
        with("Spawn one", [](How& how) { how.count = 1; });
    } else if (item.what == Item::What::Toy && spawner_page()) {
        lines.push_back({"Create spawner", [this, item] {
                             order(Order::Do::Put, item);
                             orders_.back().spawns = spawns_;
                         }});
        with("Spawn one", [](How& how) { how.count = 1; });
    } else if (item.what == Item::What::Toy && item.toy.lives()) {
        with("Spawn as enemy", [](How& how) { how.side = Side::Enemy; how.still = false; });
        with("Spawn as ally", [](How& how) { how.side = Side::Friend; how.still = how.follow = false; });
        with("Spawn as follower", [](How& how) { how.side = Side::Friend; how.still = false; how.follow = true; });
        with("Spawn as neutral", [](How& how) { how.side = Side::Calm; how.still = false; });
        with("Spawn with AI disabled", [](How& how) { how.still = true; });
        with("Spawn 10", [](How& how) { how.count = 10; });
        lines.push_back(spawner);
        lines.push_back({"Add to Warfare", [this, item] { enlist(item.toy); }});
    } else if (item.what == Item::What::Toy) {
        if (rides(item.toy)) {
            with("Spawn", [](How&) {});
        } else if (!item.toy.scenery()) {
            with("Spawn inactive", [](How& how) { how.runs = false; });
            with("Spawn active", [](How& how) { how.runs = true; });
        } else {
            with("Spawn", [](How&) {});
        }
        if (item.toy.scenery()) with("Spawn without collision", [](How& how) { how.solid = false; });
        with("Spawn at double size", [](How& how) { how.scale = std::min(kScaleMost, how.scale * 2); });
        with("Spawn at half size", [](How& how) { how.scale = std::max(kScaleLeast, how.scale / 2); });
        if (can_spawn(item)) lines.push_back(spawner);
    } else if (item.what == Item::What::Arm) {
        const Arm& arm = shelf_.arms()[static_cast<std::size_t>(item.number)];
        lines.push_back({"Give", [this, item] { order(Order::Do::Give, item, item.number); }});
        for (int level = 1; arm.levels > 1 && level <= arm.levels; ++level)
            lines.push_back({"Level " + std::to_string(level), [this, item, level] { order(Order::Do::Raise, item, level); }});
    } else if (item.what == Item::What::Mod) {
        lines.push_back({"Fit to current weapon", [this, item] { order(Order::Do::Mod, item, item.number); }});
    } else if (item.what == Item::What::Planet && item.number != kFlatMap) {
        lines.push_back({"Travel", [this, item] { order(Order::Do::Travel, item, item.number); }});
        if (item.number < kFirstMounted) lines.push_back({"Travel and choose a mission", [this, item] {
                             order(Order::Do::Travel, item, item.number);
                             orders_.back().missions = true;
                         }});
    } else if (item.what == Item::What::Scene) {
        lines.push_back({"Load", [this, item] { order(Order::Do::Load, item, item.number); }});
        lines.push_back({"Copy to clipboard", [this, item] { order(Order::Do::Copy, item, item.number); }});
        lines.push_back({"Delete", [this, item] { order(Order::Do::Erase, item, item.number); }});
    } else {
        return take_item(item, false);
    }
    if (item.what != Item::What::Scene) lines.push_back({shelf_.favourite(item) ? "Remove from favourites" : "Add to favourites", [this, item] {
                                                             shelf_.toggle(item);
                                                             order(Order::Do::Favourites);
                                                         }});
    noise_ = Noise::Move;
    lines_.open(hands_->x, hands_->y, item.name, std::move(lines));
}

void SpawnMenu::text_box(float x, float y, float w) {
    const bool here = hot(x, y, w, 28);
    look::cell(*slate_, x, y, w, 28);
    if (typing_ || here) {
        for (const float line : {y, y + 26}) slate_->fill(x, line, w, 2, kBright);
        for (const float line : {x, x + w - 2}) slate_->fill(line, y, 2, 28, kBright);
    }
    if (here && hands_->left_down) {
        typing_ = true;
        noise_ = Noise::Move;
    } else if (hands_->left_down && !here) {
        typing_ = false;
    }
    const bool clear = !wanted_.empty();
    if (wanted_.empty() && !typing_) slate_->text(x + 9, y + 6, kPlain, Face::Narrow, kDim, letters_.measure("Search everything", kPlain, Face::Narrow) > w - 18 ? "Search all" : "Search everything");
    else {
        std::string shown = wanted_;
        while (letters_.measure(shown, kPlain, Face::Narrow) > w - 40) shown.erase(shown.begin());
        slate_->text(x + 9, y + 6, kPlain, Face::Narrow, kBright, shown);
        if (typing_ && ++blink_ / 24 % 2 == 0) slate_->fill(x + 11 + letters_.measure(shown, kPlain, Face::Narrow), y + 5, 2, 18, kBright);
    }
    if (!clear) return;
    const bool off = hot(x + w - 26, y, 26, 28);
    slate_->text(x + w - 18, y + 6, kPlain, Face::Narrow, off ? kBright : kDim, "x");
    if (off && hands_->left_down) {
        wanted_.clear();
        noise_ = Noise::Back;
    }
}

void SpawnMenu::draw_tabs() {
    const float whole = hands_->width - 2 * kEdgeX;
    look::bar(*slate_, kEdgeX, kBarTop, whole, kBarHigh);
    // As wide as their names, and what is left over goes to all of them.
    constexpr int count = static_cast<int>(Tab::Count);
    float names = 0;
    for (int i = 0; i < count; ++i) names += letters_.measure(look::capitals(tab_name(static_cast<Tab>(i))), kTitle, Face::Wide);
    const float gap = std::clamp((whole - 8 - names) / count, 8.0f, 44.0f);
    float x = kEdgeX + 4;
    for (int i = 0; i < count; ++i) {
        const Tab tab = static_cast<Tab>(i);
        const std::string name = look::capitals(tab_name(tab));
        const float w = letters_.measure(name, kTitle, Face::Wide) + gap, y = kBarTop + 2, h = kBarHigh - 4;
        const bool on = tab == tab_ && wanted_.empty(), here = hot(x, y, w - 3, h);
        if (here) look::cursor(*slate_, x, y, w - 3, h);
        else if (on) look::current(*slate_, x, y, w - 3, h);
        else look::cell(*slate_, x, y, w - 3, h);
        slate_->text(x + (gap - 3) / 2, y + 7, kTitle, Face::Wide, on || here ? kBright : kText, name);
        if (here && hands_->left_down) {
            set_tab(tab);
            noise_ = Noise::Move;
        }
        x += w;
    }
}

// What the page is, and what the buttons do on it, as at the foot of the game's own.
void SpawnMenu::draw_foot(const std::string& hints) {
    const float whole = hands_->width - 2 * kEdgeX, y = kFootTop + 6;
    look::bar(*slate_, kEdgeX, kFootTop, whole, kFootHigh);
    slate_->text(kEdgeX + 10, y, kSmall, Face::Wide, kText, "SANDBOX");
    float x = hands_->width - kEdgeX - 10;
    for (std::size_t end = hints.size(); end > 0;) {
        // From the last to the first: "button: what it does", with four blanks between them.
        const std::size_t cut = hints.rfind("    ", end - 1), from = cut == std::string::npos ? 0 : cut + 4, colon = hints.find(": ", from);
        const std::string button = look::capitals(hints.substr(from, colon - from)), does = look::capitals(hints.substr(colon + 2, end - colon - 2));
        x -= letters_.measure(does, kSmall, Face::Wide);
        slate_->text(x, y, kSmall, Face::Wide, kText, does);
        x -= letters_.measure(button, kSmall, Face::Wide) + 7;
        slate_->text(x, y, kSmall, Face::Wide, kBright, button);
        x -= 18;
        end = cut == std::string::npos ? 0 : cut;
    }
}

// How far a list is rolled, and its bar: `to` is where it goes, `at` where it is by now.
float SpawnMenu::scroll_bar(const char* id, float x, float y, float h, float whole, float& to, float& at) {
    const float most = std::max(0.0f, whole - h);
    if (most > 0) {
        const float size = std::max(28.0f, h * h / whole), way = h - size;
        const float bar = y + way * std::clamp(at / most, 0.0f, 1.0f);
        const bool here = over(x - 4, y, kBarWide + 8, h) && grip_.empty();
        if (here && hands_->left_down) {
            grip_ = id;
            grip_from_ = hands_->y >= bar && hands_->y < bar + size ? hands_->y - bar : size / 2;
        }
        if (grip_ == id) at = to = std::clamp((hands_->y - grip_from_ - y) / way, 0.0f, 1.0f) * most;
        slate_->fill(x, y, kBarWide, h, 0x101010FF);
        slate_->fill(x + 1, y + way * std::clamp(at / most, 0.0f, 1.0f), kBarWide - 2, size, grip_ == id || here ? kBright : 0x6A6A6AFF);
    }
    to = std::clamp(to, 0.0f, most);
    at += (to - at) * 0.35f;
    if (std::fabs(to - at) < 0.5f) at = to;
    return at;
}

void SpawnMenu::draw_side(float x, float y, float w, float h) {
    text_box(x, y, w);
    y += 38;
    h -= 38;
    const std::vector<Category>& all = shelf_.categories(tab_);
    Roll& roll = rolls_[std::string("side") + tab_name(tab_)];
    if (over(x, y, w, h)) roll.to -= hands_->wheel * kLineHigh * 3;
    const float at = scroll_bar("side", x + w - kBarWide, y, h, kLineHigh * static_cast<float>(all.size()), roll.to, roll.at);
    slate_->within(y, y + h);
    const std::size_t chosen = category();
    for (std::size_t i = 0; i < all.size(); ++i) {
        const float line = y - at + kLineHigh * static_cast<float>(i);
        if (line + kLineHigh <= y || line >= y + h) continue;
        const float wide = w - kBarWide - 6;
        if (all[i].sort == Category::Sort::Heading) {
            slate_->text(x + 4, line + 7, kSmall * 0.9f, Face::Wide, kDim, look::capitals(all[i].name) + ":");
            slate_->fill(x, line + kLineHigh - 3, wide, 1, look::kLine);
            continue;
        }
        const bool whole = line >= y - 1 && line + kLineHigh <= y + h + 1;
        const bool here = whole && hot(x, line, wide, kLineHigh - 1), on = i == chosen && wanted_.empty();
        if (here) look::cursor(*slate_, x, line, wide, kLineHigh - 1);
        else if (on) look::current(*slate_, x, line, wide, kLineHigh - 1);
        slate_->text(x + (all[i].sort == Category::Sort::Planet && tab_ != Tab::Saves ? 14.0f : 6.0f), line + 4, kPlain, Face::Narrow, on || here ? kBright : all[i].which == facts_->level && all[i].sort == Category::Sort::Planet ? kCalm : kText,
                     letters_.fit(all[i].name, wide - 16, kPlain, Face::Narrow));
        if (here && hands_->left_down) {
            set_category(i);
            noise_ = Noise::Move;
        }
    }
    slate_->anywhere();
}

void SpawnMenu::draw_tile(const Item& item, float x, float y, float w, float h) {
    const bool whole = y >= grid_.y - 1 && y + h <= grid_.y + grid_.h + 1;
    const bool seen = y + h > grid_.y && y < grid_.y + grid_.h;
    if (!seen) return;
    if (whole && !lines_.on()) zones_.push_back({x, y, w, h});
    const bool here = over(x, y, w, h) && over(grid_.x, grid_.y, grid_.w, grid_.h) && grip_.empty();
    if (here) look::cursor(*slate_, x, y, w, h);
    else look::cell(*slate_, x, y, w, h);
    if (item.what == Item::What::Save || item.what == Item::What::Paste || item.what == Item::What::Arms) {
        // A cross, and a sheet.
        const float mx = x + w / 2, my = y + kPictureHigh / 2 + 4;
        if (item.what != Item::What::Paste) {
            slate_->fill(mx - 20, my - 4, 40, 8, kText);
            slate_->fill(mx - 4, my - 20, 8, 40, kText);
        } else {
            slate_->fill(mx - 16, my - 21, 32, 42, kText);
            for (int i = 0; i < 4; ++i) slate_->fill(mx - 11, my - 13 + static_cast<float>(i) * 8, i == 3 ? 12.0f : 22.0f, 3, look::kSteelDark);
        }
    } else if (item.what == Item::What::Mod) {
        // A plate of its own, for it has no model: with the first letter of the sort it is of.
        const float mx = x + w / 2, my = y + kPictureHigh / 2 + 4;
        for (const bool in : {false, true}) {
            const float a = in ? 21.0f : 24.0f, b = a * 0.55f;
            const std::uint32_t colour = in ? 0x6A1214FF : look::kSteel;
            slate_->quad(mx - b, my - a, mx + b, my - a, mx - a, my - b, mx + a, my - b, colour);
            slate_->fill(mx - a, my - b, 2 * a, 2 * b, colour);
            slate_->quad(mx - a, my + b, mx + a, my + b, mx - b, my + a, mx + b, my + a, colour);
        }
        const std::string letter = item.name.substr(0, 1);
        slate_->text(mx - letters_.measure(letter, 1.4f, Face::Wide) / 2, my - 12, 1.4f, Face::Wide, kBright, letter);
    } else {
        slate_->icon(x + 4, y + 3, w - 8, kPictureHigh, item.code);
    }
    // Its name, on two lines where it takes them.
    std::string first = item.name, second;
    if (letters_.measure(first, kSmall, Face::Narrow) > w - 8)
        for (std::size_t cut = first.size(); cut-- > 1;)
            if (first[cut] == ' ' && letters_.measure(first.substr(0, cut), kSmall, Face::Narrow) <= w - 8) {
                second = first.substr(cut + 1);
                first.resize(cut);
                break;
            }
    const float line = y + kPictureHigh + (second.empty() ? 11.0f : 3.0f);
    int row = 0;
    for (std::string* each : {&first, &second}) {
        *each = letters_.fit(*each, w - 6, kSmall, Face::Narrow);
        slate_->text(x + (w - letters_.measure(*each, kSmall, Face::Narrow)) / 2, line + 14.0f * static_cast<float>(row++), kSmall, Face::Narrow, here ? kBright : kText, *each);
    }
    if (shelf_.favourite(item)) {
        const float mx = x + w - 11, my = y + 11;
        slate_->quad(mx, my - 6, mx + 6, my, mx - 6, my, mx, my + 6, kText);
    }
    std::string mark;
    if (item.what == Item::What::Arm)
        if (const int level = facts_->has ? facts_->has(shelf_.arms()[static_cast<std::size_t>(item.number)]) : 0) mark = shelf_.arms()[static_cast<std::size_t>(item.number)].levels > 1 ? "V" + std::to_string(level) : "Owned";
    if (item.what == Item::What::Planet && item.number == facts_->level) mark = "Current";
    if (item.what == Item::What::Toy && rides(item.toy) && !drives_on(item.toy.oclass, facts_->level)) mark = "Not here";
    if (item.what == Item::What::Toy && war_page() && war_.find(item.toy) != war_.who.end()) mark = "Added";
    if (!mark.empty()) slate_->text(x + 6, y + 5, kSmall, Face::Narrow, kCalm, mark);
    if (!here) return;
    if (pointed_ != item.code + item.name) {
        pointed_ = item.code + item.name;
        pointed_ticks_ = 0;
    }
    ++pointed_ticks_;
    if (hands_->left_down) {
        held_ = item;
        pressed_ = true;
        pressed_x_ = hands_->x;
        pressed_y_ = hands_->y;
    } else if (hands_->right_down) {
        ask_item(item);
    }
}

void SpawnMenu::draw_grid(float x, float y, float w, float h) {
    if (wanted_ != searched_ || finds_for() != searched_for_) {
        searched_ = wanted_;
        searched_for_ = finds_for();
        found_ = shelf_.find(wanted_, searched_for_);
        rolls_["grid"] = {};
    }
    const bool search = !wanted_.empty();
    const auto which = tool();
    if (which && !search && (*which == Tool::Chaos || *which == Tool::StopAi)) return draw_switch(x, y, w, *which);
    if (which && (*which == Tool::Spawner || *which == Tool::Warfare)) {
        draw_stocks(x, y, w);
        y += 34;
        h -= 34;
        if (!search && !stock()) return draw_fighters(x, y, w, h);
    }
    const auto from = which && (*which == Tool::Spawner || *which == Tool::Warfare) ? stock() : std::nullopt;
    const std::vector<Item>& all = search ? found_ : from ? shelf_.stock(*from) : shelf_.items(tab_, category());
    const std::string count = std::to_string(all.size());
    const std::string title = search ? count + (all.size() == 1 ? " result for \"" : " results for \"") + wanted_ + "\""
                              : from ? (edit_ ? "Change to: " : *which == Tool::Spawner ? "Spawner: " : "Add to Warfare: ") + std::string(stock_name(*from))
                                     : shelf_.categories(tab_)[category()].name;
    look::bar(*slate_, x, y, w, 24);
    slate_->text(x + 8, y + 6, kTitle, Face::Wide, kBright, letters_.fit(search ? title : look::capitals(title), w - 80, kTitle, Face::Wide));
    if (!search) slate_->text(x + w - letters_.measure(count, kTitle, Face::Wide) - 8, y + 6, kTitle, Face::Wide, kText, count);
    y += 30;
    h -= 30;
    const int across = std::max(1, static_cast<int>((w - kBarWide - 4 + kTileGap) / (kTileWide + kTileGap)));
    // What is left over goes to all of them.
    const float tile = (w - kBarWide - 6 - kTileGap * static_cast<float>(across - 1)) / static_cast<float>(across);
    const int rows = (static_cast<int>(all.size()) + across - 1) / across;
    grid_ = {x, y, w, h};
    row_ = kTileHigh + kTileGap;
    Roll& roll = rolls_["grid"];
    if (over(x, y, w, h)) roll.to -= hands_->wheel * row_;
    const float at = scroll_bar("grid", x + w - kBarWide, y, h, row_ * static_cast<float>(rows) - kTileGap, roll.to, roll.at);
    if (all.empty()) {
        const char* why = search ? "No results." : shelf_.categories(tab_)[category()].sort == Category::Sort::Favourites ? "No favourites yet. Right click an item to add it." : "Nothing here yet.";
        slate_->text(x + 6, y + 14, kPlain, Face::Narrow, kDim, why);
        return;
    }
    slate_->within(y, y + h);
    const Item* tip = nullptr;
    const std::string before = pointed_;
    const int ticks = pointed_ticks_;
    const int first = std::max(0, static_cast<int>(at / row_));
    for (int i = first * across; i < static_cast<int>(all.size()) && i < (first + static_cast<int>(h / row_) + 2) * across; ++i) {
        const Item& item = all[static_cast<std::size_t>(i)];
        draw_tile(item, x + static_cast<float>(i % across) * (tile + kTileGap), y - at + static_cast<float>(i / across) * row_, tile, kTileHigh);
        if (pointed_ == item.code + item.name && pointed_ticks_ > kTipAfter) tip = &item;
    }
    slate_->anywhere();
    if (before == pointed_ && ticks == pointed_ticks_) pointed_.clear();
    else if (tip && !pressed_ && !lines_.on()) draw_tip(*tip);
}

void SpawnMenu::draw_tip(const Item& item) {
    if (item.note.empty()) return;
    // Lines of so much.
    constexpr float most = 320.0f;
    std::vector<std::string> lines(1);
    std::string word;
    for (const char c : item.note + " ") {
        if (c != ' ') {
            word += c;
            continue;
        }
        if (!lines.back().empty() && letters_.measure(lines.back() + " " + word, kSmall, Face::Narrow) > most) lines.emplace_back();
        lines.back() += (lines.back().empty() ? "" : " ") + word;
        word.clear();
    }
    if (lines.size() > 7) lines.resize(7);
    float wide = letters_.measure(item.name, kPlain, Face::Narrow);
    for (const std::string& line : lines) wide = std::max(wide, letters_.measure(line, kSmall, Face::Narrow));
    const float w = wide + 24, h = 34.0f + 16.0f * static_cast<float>(lines.size());
    const float x = std::min(hands_->x + 18, hands_->width - w - 6), y = hands_->y + 24 + h > kScreenHigh ? hands_->y - h - 10 : hands_->y + 24;
    slate_->fill(x - 2, y - 2, w + 4, h + 4, look::kSteel);
    slate_->fade(x, y, w, h, 0x454545FF, 0x262626FF);
    slate_->text(x + 12, y + 7, kPlain, Face::Narrow, kBright, item.name);
    for (std::size_t i = 0; i < lines.size(); ++i) slate_->text(x + 12, y + 27 + 16.0f * static_cast<float>(i), kSmall, Face::Narrow, kText, lines[i]);
}

// ---- to the right ------------------------------------------------------------------------------------------

void SpawnMenu::heading(float x, float& y, float w, const char* text) {
    look::bar(*slate_, x, y - 3, w, 22);
    slate_->text(x + 8, y + 2, kTitle, Face::Wide, kBright, letters_.fit(look::capitals(text), w - 16, kTitle, Face::Wide));
    y += 26;
}

bool SpawnMenu::button(float x, float y, float w, const std::string& name, bool on) {
    const bool here = hot(x, y, w, 26);
    const std::string text = look::capitals(name);
    if (here) look::cursor(*slate_, x, y, w, 26);
    else if (on) look::current(*slate_, x, y, w, 26);
    else look::cell(*slate_, x, y, w, 26);
    // Smaller where it would not fit.
    const float size = std::clamp(kPlain * (w - 8) / std::max(1.0f, letters_.measure(text, kPlain, Face::Narrow)), kLeast, kPlain);
    const std::string shown = letters_.fit(text, w - 4, size, Face::Narrow);
    slate_->text(x + (w - letters_.measure(shown, size, Face::Narrow)) / 2, y + 6 + (kPlain - size) * 10, size, Face::Narrow, on || here ? kBright : kText, shown);
    if (!here || !hands_->left_down) return false;
    noise_ = Noise::Choose;
    return true;
}

bool SpawnMenu::tick_box(float x, float& y, float w, const char* name, bool& value) {
    const std::string text = look::capitals(name);
    const bool here = hot(x, y, w, 23);
    if (here) look::cursor(*slate_, x, y, w, 23);
    slate_->fill(x + 5, y + 4, 15, 15, here || value ? kBright : look::kSteel);
    slate_->fill(x + 6.5f, y + 5.5f, 12, 12, 0x1E1E1EFF);
    if (value) slate_->fade(x + 8, y + 7, 9, 9, 0xC8282CFF, 0x8C1A1EFF);
    const float size = std::clamp(kPlain * (w - 32) / std::max(1.0f, letters_.measure(text, kPlain, Face::Narrow)), kLeast, kPlain);
    slate_->text(x + 26, y + 5 + (kPlain - size) * 10, size, Face::Narrow, here || value ? kBright : kText, letters_.fit(text, w - 30, size, Face::Narrow));
    y += 24;
    if (!here || !hands_->left_down) return false;
    value = !value;
    noise_ = Noise::Move;
    return true;
}

bool SpawnMenu::slider(const char* id, float x, float& y, float w, const char* text, const std::string& shown, float& part) {
    const bool here = hot(x, y, w, 36) || grip_ == id;
    if (here) look::cursor(*slate_, x, y - 2, w, 39);
    const std::string name = look::capitals(text) + ":";
    const float value = letters_.measure(shown, kPlain, Face::Narrow), size = std::clamp(kPlain * (w - 24 - value) / std::max(1.0f, letters_.measure(name, kPlain, Face::Narrow)), kLeast, kPlain);
    slate_->text(x + 6, y + 4 + (kPlain - size) * 10, size, Face::Narrow, here ? kBright : kText, name);
    slate_->text(x + w - 6 - value, y + 4, kPlain, Face::Narrow, here ? kBright : kText, shown);
    look::gauge(*slate_, x + 6, y + 22, w - 12, 10, part, here);
    y += 39;
    if (here && hands_->left_down) grip_ = id;
    if (grip_ == id) {
        const float to = std::clamp((hands_->x - x - 8) / (w - 16), 0.0f, 1.0f);
        const bool moved = std::fabs(to - part) > 0.0001f;
        part = to;
        return moved;
    }
    return false;
}

// `usual`: the side is as the game has it.
void SpawnMenu::draw_factions(float x, float& y, float w, How& how, bool& usual, const Toy& toy) {
    constexpr const char* sides[] = {"Default", "Enemy", "Ally", "Neutral"};
    const float quarter = (w - 12) / 4;
    slate_->text(x + 6, y, kPlain, Face::Narrow, kText, "FACTION:");
    y += 17;
    for (int i = 0; i < 4; ++i)
        if (button(x + static_cast<float>(i) * (quarter + 4), y, quarter, sides[i], i == 0 ? usual : !usual && static_cast<int>(how.side) == i - 1)) {
            usual = i == 0;
            how.side = i ? static_cast<Side>(i - 1) : usual_side(toy);
        }
    y += 32;
}

// Whose side they are on, how big, how strong, and what they do. A spawner's page has the side at its top.
void SpawnMenu::draw_sliders(float x, float& y, float w, How& how, bool& usual, const Item& item, bool spawner) {
    // Of one spawner only what does something for what it makes.
    const bool any = !edit_, lives = any || item.toy.lives(), object = any || !item.toy.lives();
    if (lives && !spawner) draw_factions(x, y, w, how, usual, item.toy);
    // Twice as much for each step to the right, and a little hold in the middle.
    const float least = std::log(kScaleLeast), most = std::log(kScaleMost);
    float part = (std::log(how.scale) - least) / (most - least);
    if (slider("size", x, y, w, "Size", number_text(how.scale) + " x", part)) {
        how.scale = std::fabs(part - 0.5f) < 0.02f ? 1.0f : std::exp(least + (most - least) * part);
        how.scale = std::round(how.scale * 20) / 20;
        how.scale = std::clamp(how.scale, kScaleLeast, kScaleMost);
    }
    if (lives) part = part_of(kHealths, static_cast<float>(how.health));
    if (lives && slider("health", x, y, w, "Health", how.health ? std::to_string(how.health) : "Default", part)) how.health = static_cast<int>(at_part(kHealths, part));
    if (lives) part = part_of(kDamages, how.damage);
    if (lives && slider("damage", x, y, w, "Damage", how.damage == 0 ? "None" : number_text(how.damage) + " x", part)) how.damage = at_part(kDamages, part);
    if (!spawner) {
        part = static_cast<float>(how.count - 1) / static_cast<float>(kCountMost - 1);
        if (slider("count", x, y, w, "Amount", std::to_string(how.count), part)) how.count = 1 + static_cast<int>(std::lround(part * static_cast<float>(kCountMost - 1)));
    }
    if (lives) tick_box(x, y, w, "Disable AI", how.still);
    if (lives && (any || how.side == Side::Friend)) tick_box(x, y, w, "Allies follow me", how.follow);
    if (object) tick_box(x, y, w, "Objects active", how.runs);
    if (!spawner) tick_box(x, y, w, "Scenery collision", how.solid);
    y += 8;
}

void SpawnMenu::draw_spawner(float x, float& y, float w, Spawning& spawns) {
    float part = part_of(kEverys, spawns.every);
    if (slider("every", x, y, w, "Spawn interval", number_text(spawns.every) + " s", part)) spawns.every = at_part(kEverys, part);
    part = part_of(kAlives, static_cast<float>(spawns.alive));
    if (slider("alive", x, y, w, "Max alive", std::to_string(spawns.alive), part)) spawns.alive = static_cast<int>(at_part(kAlives, part));
    part = static_cast<float>(spawns.at_once - 1) / static_cast<float>(kAtOnceMost - 1);
    if (slider("once", x, y, w, "Per spawn", std::to_string(spawns.at_once), part)) spawns.at_once = 1 + static_cast<int>(std::lround(part * static_cast<float>(kAtOnceMost - 1)));
    part = part_of(kInAlls, static_cast<float>(spawns.in_all));
    if (slider("all", x, y, w, "Total limit", spawns.in_all ? std::to_string(spawns.in_all) : "Unlimited", part)) spawns.in_all = static_cast<int>(at_part(kInAlls, part));
    part = part_of(kRounds, spawns.round);
    if (slider("round", x, y, w, "Spawn radius", spawns.round > 0 ? number_text(spawns.round) + " m" : "0 m", part)) spawns.round = at_part(kRounds, part);
    part = part_of(kNears, spawns.near);
    if (slider("near", x, y, w, "Activation range", spawns.near > 0 ? number_text(spawns.near) + " m" : "Always", part)) spawns.near = at_part(kNears, part);
    float beside = y;
    tick_box(x, beside, w / 2, "Enabled", spawns.on);
    tick_box(x + w / 2, y, w / 2, "Show pad", spawns.seen);
    y += 8;
}

void SpawnMenu::draw_world(float x, float& y, float w) {
    const float quarter = (w - 12) / 4;
    heading(x, y, w, "World");
    const float half = (w - 4) / 2;
    float beside = y;
    tick_box(x, beside, half, "God mode", world_.unhurt);
    tick_box(x + half + 4, y, half, "Infinite ammo", world_.ammo);
    beside = y;
    tick_box(x, beside, half, "Disable all AI", world_.still);
    tick_box(x + half + 4, y, half, "Chaos", world_.chaos);
    constexpr const char* speeds[] = {"1", "1/2", "1/4", "1/8"};
    slate_->text(x + 6, y + 4, kPlain, Face::Narrow, kText, "GAME SPEED:");
    y += 22;
    for (int i = 0; i < 4; ++i)
        if (button(x + static_cast<float>(i) * (quarter + 4), y, quarter, speeds[i], world_.slow == i)) world_.slow = i;
    y += 30;
    if (button(x, y, half, "Restore health")) order(Order::Do::Heal);
    if (button(x + half + 4, y, half, "Add bolts")) order(Order::Do::Bolts);
    y += 34;
    char text[48];
    std::snprintf(text, sizeof text, "Spawned: %zu", facts_->things);
    heading(x, y, w, text);
    if (button(x, y, half, pad_ || undo_key_.empty() ? "Undo" : "Undo (" + undo_key_ + ")")) order(Order::Do::Undo);
    if (sure_button("all", x + half + 4, y, half, "Remove all")) order(Order::Do::RemoveAll);
    y += 30;
    if (button(x, y, half, "Remove creatures")) order(Order::Do::RemoveLives);
    if (button(x + half + 4, y, half, "Remove objects")) order(Order::Do::RemovePieces);
}

bool SpawnMenu::sure_button(const char* id, float x, float y, float w, const std::string& text) {
    const bool asked = sure_ > 0 && sure_of_ == id;
    if (!button(x, y, w, asked ? "Confirm?" : text, asked)) return false;
    sure_of_ = id;
    sure_ = asked ? 0 : kSureFor;
    return asked;
}

// ---- the tools ---------------------------------------------------------------------------------------------

// What a spawner is to make, or who is to be in a war: by kind.
void SpawnMenu::draw_stocks(float x, float y, float w) {
    const bool war = war_page();
    const int first = war ? -1 : 0, end = war ? kNpcKinds : kStocks;
    const auto now = stock();
    const float each = (w - 4 * static_cast<float>(end - first - 1)) / static_cast<float>(end - first);
    for (int i = first; i < end; ++i) {
        const std::string name = i < 0 ? "NPC list (" + std::to_string(war_.who.size()) + ")" : stock_name(static_cast<Stock>(i));
        const bool on = wanted_.empty() && (now ? static_cast<int>(*now) == i : i < 0);
        if (!button(x + static_cast<float>(i - first) * (each + 4), y, each, name, on)) continue;
        stock_[*tool()] = i;
        rolls_["grid"] = {};
        wanted_.clear();
        typing_ = false;
        noise_ = Noise::Move;
    }
}

// A tool that is only on or off.
void SpawnMenu::draw_switch(float x, float y, float w, Tool which) {
    const bool chaos = which == Tool::Chaos;
    bool& on = chaos ? world_.chaos : world_.still;
    const std::string name = chaos ? "Chaos" : "Disable AI";
    constexpr const char* about[2][3] = {
        {"All creatures stop thinking: they stand still and do not attack.", "This includes creatures you spawned and this planet's own.", "They can still be damaged."},
        {"Factions are ignored: every creature attacks every other creature, and you.", "This includes creatures you spawned and this planet's own.", "Factions are restored when you disable it."}};
    grid_ = {};
    look::bar(*slate_, x, y, w, 24);
    slate_->text(x + 8, y + 6, kTitle, Face::Wide, kBright, look::capitals(name));
    y += 38;
    for (const char* line : about[chaos]) {
        const float size = std::clamp(kPlain * (w - 6) / std::max(1.0f, letters_.measure(line, kPlain, Face::Narrow)), kLeast, kPlain);
        slate_->text(x + 3, y, size, Face::Narrow, kText, line);
        y += 22;
    }
    y += 12;
    tick_box(x, y, 160, "Enabled", on);
}

void SpawnMenu::draw_fighters(float x, float y, float w, float h) {
    constexpr float high = 74.0f, picture = 66.0f;
    grid_ = {x, y, w, h};
    row_ = high + 6;
    if (war_.who.empty()) {
        grid_ = {};
        for (const char* line : {"The NPC list is empty.", "Open one of the kinds above and click the ones to add."}) {
            const float size = std::clamp(kPlain * (w - 6) / std::max(1.0f, letters_.measure(line, kPlain, Face::Narrow)), kLeast, kPlain);
            slate_->text(x + 3, y + 10, size, Face::Narrow, kText, line);
            y += 22;
        }
        return;
    }
    const Warfare before = war_;
    Roll& roll = rolls_["grid"];
    if (over(x, y, w, h)) roll.to -= hands_->wheel * row_;
    const float at = scroll_bar("grid", x + w - kBarWide, y, h, row_ * static_cast<float>(war_.who.size()) - 6, roll.to, roll.at);
    const float wide = w - kBarWide - 6;
    slate_->within(y, y + h);
    int gone = -1;
    for (std::size_t i = 0; i < war_.who.size(); ++i) {
        const float top = y - at + row_ * static_cast<float>(i);
        // One that is not all to be seen cannot be used.
        if (top + high <= y || top >= y + h) continue;
        const bool whole = top >= y - 1 && top + high <= y + h + 1;
        Fighter& each = war_.who[i];
        look::cell(*slate_, x, top, wide, high);
        slate_->icon(x + 4, top + 4, picture, picture, code_of(each.toy));
        const float left = x + picture + 14, room = wide - picture - 22;
        const std::string name = name_of(each.toy);
        slate_->text(left, top + 9, kPlain, Face::Narrow, kBright, letters_.fit(name, room - 74, kPlain, Face::Narrow));
        if (!whole) continue;
        if (button(left + room - 64, top + 5, 64, "Delete")) gone = static_cast<int>(i);
        constexpr const char* sides[] = {"Enemy", "Ally", "Neutral"};
        const float side = std::min(66.0f, room * 0.16f);
        for (int k = 0; k < 3; ++k)
            if (button(left + static_cast<float>(k) * (side + 3), top + 38, side, sides[k], static_cast<int>(each.side) == k)) each.side = static_cast<Side>(k);
        float line = top + 34, part = static_cast<float>(each.weight) / kWeightMost;
        const float from = left + 3 * (side + 3) + 10;
        const std::string id = "weight" + std::to_string(i);
        if (slider(id.c_str(), from, line, left + room - from, "Weight", std::to_string(each.weight) + "  (" + std::to_string(war_.share(each.weight)) + "%)", part)) each.weight = static_cast<int>(std::lround(part * 20)) * (kWeightMost / 20);
    }
    slate_->anywhere();
    if (gone >= 0) war_.who.erase(war_.who.begin() + gone);
    if (!(war_ == before)) order(Order::Do::War);
}

void SpawnMenu::draw_war(float x, float& y, float w) {
    const Warfare before = war_;
    heading(x, y, w, "Warfare settings");
    tick_box(x, y, w, "Enabled", war_.on);
    float part = part_of(kAlives, static_cast<float>(war_.alive));
    if (slider("war alive", x, y, w, "Max alive", std::to_string(war_.alive), part)) war_.alive = static_cast<int>(at_part(kAlives, part));
    part = part_of(kWarEverys, war_.every);
    if (slider("war every", x, y, w, "Spawn interval", number_text(war_.every) + " s", part)) war_.every = at_part(kWarEverys, part);
    part = static_cast<float>(war_.at_once - 1) / static_cast<float>(kAtOnceMost - 1);
    if (slider("war once", x, y, w, "Per spawn", std::to_string(war_.at_once), part)) war_.at_once = 1 + static_cast<int>(std::lround(part * static_cast<float>(kAtOnceMost - 1)));
    part = part_of(kWarNears, war_.least);
    if (slider("war least", x, y, w, "Min radius", number_text(war_.least) + " m", part)) {
        war_.least = at_part(kWarNears, part);
        war_.most = std::max(war_.most, war_.least);
    }
    part = part_of(kWarNears, war_.most);
    if (slider("war most", x, y, w, "Max radius", number_text(war_.most) + " m", part)) {
        war_.most = at_part(kWarNears, part);
        war_.least = std::min(war_.least, war_.most);
    }
    const bool nobody = std::none_of(war_.who.begin(), war_.who.end(), [](const Fighter& each) { return each.weight > 0; });
    const std::string now = nobody ? "The NPC list is empty" : !war_.on ? "Disabled" : facts_->cramped ? "No room within this radius" : "Alive: " + std::to_string(facts_->fighters);
    slate_->text(x + 3, y + 5, kPlain, Face::Narrow, war_.on && !nobody && !facts_->cramped ? kCalm : kDim, letters_.fit(now, w - 104, kPlain, Face::Narrow));
    if (sure_button("war", x + w - 96, y, 96, "Clear list")) war_.who.clear();
    y += 34;
    if (!(war_ == before)) order(Order::Do::War);
}

void SpawnMenu::draw_settings(float x, float y, float w, float h) {
    x += kPad;
    y += 14;
    w -= 2 * kPad;
    if (war_page()) {
        draw_war(x, y, w);
        return draw_world(x, y, w);
    }
    // What only changes the world, or the hero, has nothing to do with what is spawned.
    if (const auto which = tool(); which && wanted_.empty() && (*which == Tool::Chaos || *which == Tool::StopAi)) return draw_world(x, y, w);
    if (!spawner_page()) {
        heading(x, y, w, "Spawn settings");
        draw_sliders(x, y, w, how_, usual_, {}, false);
        return draw_world(x, y, w);
    }
    if (!edit_) {
        heading(x, y, w, "Spawner settings");
        draw_factions(x, y, w, how_, usual_, {});
        draw_spawner(x, y, w, spawns_);
        heading(x, y, w, "Spawn settings");
        return draw_sliders(x, y, w, how_, usual_, {}, true);
    }
    const Stood before = *edit_;
    Item item;
    item.toy = edit_->toy;
    heading(x, y, w, "Edit spawner");
    bool usual = false;
    if (edit_->toy.lives()) draw_factions(x, y, w, edit_->how, usual, edit_->toy);
    draw_spawner(x, y, w, *edit_->spawns);
    heading(x, y, w, letters_.fit(name_of(edit_->toy), w, kTitle, Face::Wide).c_str());
    draw_sliders(x, y, w, edit_->how, usual, item, true);
    if (!(edit_->how == before.how) || !(*edit_->spawns == *before.spawns)) order_edit();
    const float half = (w - 4) / 2, foot = kTop + h - 38;
    if (button(x, foot, half, "Done")) edit_.reset();
    else if (button(x + half + 4, foot, half, "Delete")) {
        order(Order::Do::Unspawn, {}, edit_number_);
        edit_.reset();
    }
}

void SpawnMenu::tick(const Hands& hands, const Facts& facts, Slate& slate) {
    zones_.clear();
    if (!open_) return;
    hands_ = &hands;
    facts_ = &facts;
    slate_ = &slate;
    if (sure_ > 0) --sure_;
    if (!hands.left) grip_.clear();
    if (typing_) {
        for (const char c : hands.typed) {
            if (c == '\b') {
                if (!wanted_.empty()) wanted_.pop_back();
            } else if (wanted_.size() < 40) {
                wanted_ += c;
            }
        }
        if (hands.enter) {
            typing_ = false;
            if (!wanted_.empty())
                if (const std::vector<Item> found = shelf_.find(wanted_, finds_for()); !found.empty()) take_item(found.front(), false);
        }
    }
    if (hands.escape && !lines_.on()) {
        if (typing_ || !wanted_.empty()) {
            typing_ = false;
            wanted_.clear();
            noise_ = Noise::Back;
        } else {
            return close();
        }
    }
    if (hands.page) {
        const int count = static_cast<int>(Tab::Count);
        set_tab(static_cast<Tab>((static_cast<int>(tab_) + hands.page + count) % count));
        lines_.close();
        noise_ = Noise::Move;
    }
    // A tile that is pulled goes along, and the menu makes way for the world.
    if (pressed_ && !dragging_ && held_.what == Item::What::Toy && !war_page() && std::hypot(hands.x - pressed_x_, hands.y - pressed_y_) > kDragsFrom) dragging_ = true;
    if (pressed_ && !hands.left) {
        take_item(held_, dragging_);
        pressed_ = dragging_ = false;
    }
    if (dragging_) {
        slate.icon(hands.x - 52, hands.y - 100, 104, kPictureHigh, held_.code, 0xFFFFFFC0);
        const std::string text = (spawner_page() ? "Spawner: " : "") + held_.name + " (release to place)";
        slate.text((hands.width - letters_.measure(text, kPlain, Face::Narrow)) / 2, kScreenHigh - 52, kPlain, Face::Narrow, kBright, text);
        return;
    }
    const bool narrow = hands.width < kNarrow;
    const float settings = narrow ? kSettingsNarrow : kSettingsWide, side = narrow ? kSideNarrow : kSideWide;
    const float right = hands.width - kEdgeX, middle = right - settings - kGap;
    slate.fill(0, 0, hands.width, kScreenHigh, 0x00000080);
    look::window(slate, kOutX, kOutTop, hands.width - 2 * kOutX, kOutFoot - kOutTop);
    draw_tabs();
    // Steel between the pages.
    for (const float line : {kBarTop + kBarHigh, kFoot}) slate.fill(kEdgeX, line, hands.width - 2 * kEdgeX, 2, look::kLine);
    slate.fill(middle + kGap / 2 - 2, kTop, 2, kFoot - kTop, look::kLine);
    slate.fill(middle + kGap / 2, kTop, 2, kFoot - kTop, look::kShade);
    draw_side(kEdgeX + kPad - 2, kTop + 10, side, kFoot - kTop - 20);
    draw_settings(middle + kGap / 2, kTop, settings + kGap / 2, kFoot - kTop);
    const float grid = kEdgeX + kPad + side + kGap;
    draw_grid(grid, kTop + 10, middle - kPad / 2 - grid, kFoot - kTop - 20);
    const auto which = tool();
    const bool set = wanted_.empty() && (which == Tool::Chaos || which == Tool::StopAi || (which == Tool::Warfare && !stock()));
    const std::string hint = set ? pad_ ? "X: select    L1 R1: tabs    L2 R2: scroll    Circle: grab mode    Triangle: close" : "Click: select    Scroll: list" + (menu_key_.empty() ? "" : "    " + menu_key_ + ": close")
                             : which == Tool::Warfare ? pad_ ? "X: add or remove    Square: options    L1 R1: tabs    L2 R2: scroll    Triangle: close" : "Click: add or remove    Right click: options" + (menu_key_.empty() ? "" : "    " + menu_key_ + ": close")
                             : edit_ ? std::string(pad_ ? "X" : "Click") + ": change what it spawns    " + (pad_ ? "Triangle" : menu_key_) + ": close"
                             : tab_ == Tab::Weapons || tab_ == Tab::Planets || tab_ == Tab::Saves ? pad_ ? "X: select    Square: options    L1 R1: tabs    L2 R2: scroll    Circle: grab mode    Triangle: close" : "Click: select    Right click: options" + (menu_key_.empty() ? "" : "    " + menu_key_ + ": close")
                             : pad_ ? "X: spawn    Square: options    L1 R1: tabs    L2 R2: scroll    Circle: grab mode    Triangle: close"
                                    : "Click: spawn    Drag: place    Right click: options" + (menu_key_.empty() ? "" : "    " + menu_key_ + ": close");
    draw_foot(hint);
    if (const Noise noise = lines_.tick(hands, letters_, slate, zones_); noise != Noise::None) noise_ = noise;
}

// The nearest one that way, and what is straight ahead before what is aside.
std::pair<float, float> SpawnMenu::next(float x, float y, int step_x, int step_y) {
    const Zone* best = nullptr;
    float least = 1.0e9f;
    const auto in_grid = [this](float at_x, float at_y) { return at_x >= grid_.x && at_x < grid_.x + grid_.w && at_y >= grid_.y && at_y < grid_.y + grid_.h; };
    // Down and up go through the tiles and not off to what is beside them.
    const bool tiles = in_grid(x, y) && step_y && !lines_.on();
    for (const Zone& zone : zones_) {
        if (tiles && zone.y + zone.h > grid_.y && !in_grid(zone.x + 1, zone.y + 2)) continue;
        const float dx = zone.x + zone.w / 2 - x, dy = zone.y + zone.h / 2 - y;
        const float ahead = dx * static_cast<float>(step_x) + dy * static_cast<float>(step_y), aside = std::fabs(step_x ? dy : dx);
        if (ahead < 6 || (x >= zone.x && x < zone.x + zone.w && y >= zone.y && y < zone.y + zone.h)) continue;
        // A wide one is ahead wherever it is met.
        const float off = std::max(0.0f, aside - (step_x ? zone.h : zone.w) / 2);
        const float far = ahead + off * 3 + aside * 0.2f;
        if (far < least) {
            least = far;
            best = &zone;
        }
    }
    if (tiles && (!best || best->y < grid_.y - 1)) {
        // More of them that way: the list rolls instead.
        Roll& roll = rolls_["grid"];
        const float before = roll.to;
        roll.to += static_cast<float>(step_y) * row_;
        if (step_y > 0 || before > 0) return {x, y};
    }
    if (!best) return {x, y};
    return {best->x + std::min(best->w / 2, 60.0f), best->y + best->h / 2};
}

}  // namespace sandbox
