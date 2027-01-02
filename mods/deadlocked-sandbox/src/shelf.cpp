#include "shelf.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <iterator>

#include "catalogue.hpp"
#include "field.hpp"

namespace sandbox {
namespace {

using Sort = Category::Sort;

// The kinds of a page, by what the catalogue calls them.
struct Page {
    const char* name;
    Kind kind;
};
constexpr Page kCreatures[] = {{"Enemies", Kind::Enemy}, {"Ghosts", Kind::Ghost}, {"Bosses", Kind::Boss}, {"Turrets", Kind::Turret}, {"Allies", Kind::Ally}, {"Characters", Kind::Character}, {"Animals", Kind::Animal}};
constexpr Page kObjects[] = {{"Crates", Kind::Crate}, {"Vehicles", Kind::Vehicle}, {"Ships", Kind::Ship}, {"Pads", Kind::Pad}, {"Pickups", Kind::Pickup}, {"Props", Kind::Prop}};
constexpr const char* kArms[] = {"Weapons", "Gadgets", "Alpha mods", "Omega mods"};
constexpr std::size_t kNamed = 3;     // planets in a note, before it says how many more

bool creature(Kind kind) {
    return std::any_of(std::begin(kCreatures), std::end(kCreatures), [kind](const Page& each) { return each.kind == kind; });
}

std::string where(const std::vector<int>& levels) {
    std::string text;
    for (std::size_t i = 0; i < std::min(levels.size(), kNamed); ++i) text += (i ? ", " : "") + source_name(levels[i]);
    if (levels.size() > kNamed) text += " and " + std::to_string(levels.size() - kNamed) + " more";
    return text;
}

// Where a vehicle can be driven.
std::string roads(int number) {
    std::vector<int> levels;
    for (const int level : story_levels())
        if (drives_on(number, level)) levels.push_back(level);
    return where(levels) + (drives_on(number, kArenaMap) ? ", and every multiplayer map" : "");
}

// Whether somebody or something of a mounted game does all that one of its kind is looked for to do. The others are
// with their game, and found by name.
bool whole(const Class& known) { return !known.mount || known.lives || known.kind == Kind::Prop || known.kind == Kind::Character; }

Item item_of(const Toy& toy, std::string note) {
    Item item;
    item.toy = toy;
    item.name = name_of(toy);
    item.note = std::move(note);
    item.code = code_of(toy);
    return item;
}

// `level` 0: the one it is usually taken from.
void add_class(std::vector<Item>& to, const Class& known, int level) {
    const std::vector<int> levels = levels_with(known.number);
    if (levels.empty() || (level && !has_class(known.number, level))) return;
    const char* const how = how_to_drive(known.number);
    to.push_back(item_of(toy_of_class(known.number, level ? level : levels.front()), how ? std::string(how) + ". Drives on " + roads(known.number) : std::string(kind_name(known.kind)) + ". " + where(levels) + (whole(known) ? "" : ". Only stands here")));
}

std::string small(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string size_note(const SceneryItem& item) {
    char text[64];
    std::snprintf(text, sizeof text, "%.0f by %.0f, %.0f high", static_cast<double>(item.size[0]), static_cast<double>(item.size[1]), static_cast<double>(item.size[2]));
    return text;
}

}  // namespace

bool can_spawn(const Item& item) { return item.what == Item::What::Toy && !item.toy.scenery(); }

const char* tab_name(Tab tab) {
    constexpr const char* names[] = {"Creatures", "Objects", "Scenery", "Weapons", "Planets", "Saves", "Utilities"};
    return names[static_cast<std::size_t>(tab)];
}

const char* stock_name(Stock stock) {
    constexpr const char* names[kStocks] = {"Enemies", "Ghosts", "Bosses", "Turrets", "Allies", "Objects", "Crates"};
    return names[static_cast<std::size_t>(stock)];
}

const std::vector<Category>& Shelf::categories(Tab tab) {
    std::vector<Category>& list = categories_[tab];
    if (!list.empty()) return list;
    if (tab == Tab::Utility) {
        constexpr const char* names[] = {"Spawner", "Warfare", "Chaos", "Disable AI", "Vehicles"};
        list.push_back({"Tools", Sort::Heading, 0});
        for (int i = 0; i < static_cast<int>(std::size(names)); ++i) list.push_back({names[i], Sort::Kind, i});
        return list;
    }
    if (tab != Tab::Scenery) list.push_back({"All", Sort::All, 0});
    if (tab != Tab::Saves) list.push_back({"Favourites", Sort::Favourites, 0});
    const auto kinds = [&list](const Page* from, std::size_t count) {
        for (std::size_t i = 0; i < count; ++i) list.push_back({from[i].name, Sort::Kind, static_cast<int>(i)});
    };
    switch (tab) {
        case Tab::Creatures: kinds(kCreatures, std::size(kCreatures)); break;
        case Tab::Objects: kinds(kObjects, std::size(kObjects)); break;
        case Tab::Weapons:
            for (int i = 0; i < static_cast<int>(std::size(kArms)); ++i) list.push_back({kArms[i], Sort::Kind, i});
            break;
        case Tab::Saves: list.push_back({"This planet", Sort::Planet, 0}); break;
        case Tab::Planets:
            if (mounts().empty()) break;
            list.push_back({"By game", Sort::Heading, 0});
            list.push_back({"Deadlocked", Sort::Game, 0});
            for (const Mount& each : mounts())
                if (!each.maps.empty()) list.push_back({each.title, Sort::Game, each.level});
            break;
        default: break;
    }
    if (tab == Tab::Creatures || tab == Tab::Objects || tab == Tab::Scenery) {
        if (tab != Tab::Scenery && !mounts().empty()) {
            list.push_back({"By game", Sort::Heading, 0});
            list.push_back({"Deadlocked", Sort::Game, 0});
            for (const Mount& each : mounts()) list.push_back({each.title, Sort::Game, each.level});
        }
        list.push_back({"By planet", Sort::Heading, 0});
        for (const int level : tab == Tab::Scenery ? story_levels() : source_levels()) list.push_back({level_name(level), Sort::Planet, level});
        if (tab == Tab::Scenery)
            for (const int level : maps()) list.push_back({level_name(level), Sort::Planet, level});
    }
    return list;
}

const std::vector<Item>& Shelf::everything(Tab tab) {
    std::vector<Item>& all = everything_[tab];
    if (!all.empty()) return all;
    if (tab == Tab::Creatures || tab == Tab::Objects) {
        const auto add = [&](const auto& pages) {
            for (const Page& page : pages)
                for (const Class& each : classes())
                    if (each.kind == page.kind) add_class(all, each, 0);
        };
        if (tab == Tab::Creatures) add(kCreatures);
        else add(kObjects);
    } else if (tab == Tab::Weapons && !arms_.empty()) {
        Item whole;
        whole.what = Item::What::Arms;
        whole.name = "All weapons and gadgets";
        whole.note = "Unlocks every weapon and gadget";
        whole.code = "arms";
        all.push_back(std::move(whole));
        for (std::size_t i = 0; i < arms_.size(); ++i) {
            Item item;
            item.what = Item::What::Arm;
            item.name = arms_[i].name;
            item.note = arms_[i].note;
            item.code = "arm" + std::to_string(arms_[i].oclass);
            item.number = static_cast<int>(i);
            all.push_back(std::move(item));
        }
        for (std::size_t i = 0; i < weapon_mods().size(); ++i) {
            const WeaponMod& mod = weapon_mods()[i];
            Item item;
            item.what = Item::What::Mod;
            item.name = mod.name;
            item.note = std::string(mod.note) + ". Fitted to the weapon in your hand";
            item.code = "mod" + std::to_string(i);
            item.number = static_cast<int>(i);
            all.push_back(std::move(item));
        }
    } else if (tab == Tab::Planets) {
        Item field;
        field.what = Item::What::Planet;
        field.name = "Flat map";
        field.note = "An empty field on this planet. Once more to leave it";
        field.code = "lvl" + std::to_string(kFlatMap);
        field.number = kFlatMap;
        all.push_back(std::move(field));
        for (const int level : story_levels()) {
            Item item;
            item.what = Item::What::Planet;
            item.name = level_name(level);
            item.note = level == level_ ? "Current planet: travel here to reload it" : "Travel here";
            item.code = "lvl" + std::to_string(level);
            item.number = level;
            all.push_back(std::move(item));
        }
        for (const Mount& game : mounts())
            for (const Map& map : game.maps) {
                Item item;
                item.what = Item::What::Planet;
                item.name = map.name;
                item.note = game.title + (map.number == level_ ? ". You are here: travel here to reload it" : ". Travel here");
                item.code = "lvl" + std::to_string(map.number);
                item.number = map.number;
                all.push_back(std::move(item));
            }
    } else if (tab == Tab::Saves) {
        for (std::size_t i = 0; i < scenes_.size(); ++i) {
            Item item;
            item.what = Item::What::Scene;
            item.name = scenes_[i].name;
            item.note = std::string(level_name(scenes_[i].level)) + ", " + std::to_string(scenes_[i].things) + (scenes_[i].things == 1 ? " object" : " objects");
            item.code = "lvl" + std::to_string(scenes_[i].level);
            item.number = static_cast<int>(i);
            all.push_back(std::move(item));
        }
    }
    return all;
}

std::vector<Item> Shelf::fill(Tab tab, const Category& category) {
    std::vector<Item> list;
    if (tab == Tab::Saves) {
        Item save;
        save.what = Item::What::Save;
        save.name = "Save scene";
        save.note = "Saves everything you spawned on this planet";
        save.code = "save";
        list.push_back(save);
        save.what = Item::What::Paste;
        save.name = "Import scene";
        save.note = "Imports a shared scene from the clipboard";
        save.code = "paste";
        list.push_back(save);
        for (const Item& item : everything(tab))
            if (category.sort == Sort::All || scenes_[static_cast<std::size_t>(item.number)].level == level_) list.push_back(item);
        return list;
    }
    if (tab == Tab::Utility) {
        if (static_cast<Tool>(category.which) == Tool::Vehicles)
            for (const Class& each : classes())
                if (each.kind == Kind::Vehicle && whole(each)) add_class(list, each, 0);
        return list;
    }
    if (category.sort == Sort::All) return everything(tab);
    if (category.sort == Sort::Favourites) {
        if (tab == Tab::Scenery) {
            for (const std::string& code : favourites_)
                if (const auto toy = code.rfind("scn", 0) == 0 ? toy_of(code) : std::nullopt) list.push_back(item_of(*toy, level_name(toy->level)));
            return list;
        }
        for (const Item& item : everything(tab))
            if (favourite(item)) list.push_back(item);
        // One from another planet than the usual.
        for (const std::string& code : favourites_) {
            const auto toy = code.rfind("one", 0) == 0 || code.rfind("obj", 0) == 0 ? toy_of(code) : std::nullopt;
            if (!toy || (tab != Tab::Creatures && tab != Tab::Objects)) continue;
            const Kind kind = find_class(toy->oclass)->kind;
            if (creature(kind) != (tab == Tab::Creatures)) continue;
            if (std::none_of(list.begin(), list.end(), [&code](const Item& item) { return item.code == code; })) list.push_back(item_of(*toy, std::string(kind_name(kind)) + ". " + source_name(toy->level)));
        }
        return list;
    }
    if (tab == Tab::Weapons) {
        for (const Item& item : everything(tab)) {
            if (item.what == Item::What::Arms) continue;
            const auto at = static_cast<std::size_t>(item.number);
            const int kind = item.what == Item::What::Mod ? (weapon_mods()[at].sort == WeaponMod::Sort::Alpha ? 2 : 3) : arms_[at].weapon ? 0 : 1;
            if (kind == category.which) list.push_back(item);
        }
        return list;
    }
    if (tab == Tab::Scenery) {
        if (!scenery_ || category.sort != Sort::Planet) return list;
        for (const auto* from : {&scenery_->of(category.which), &scenery_->areas(category.which)})
            for (const SceneryItem& one : *from) list.push_back(item_of(scenery_toy(one.key.sort, one.key.number, one.key.level), size_note(one)));
        return list;
    }
    if (category.sort == Sort::Game) {
        for (const Item& item : everything(tab)) {
            const Mount* game = nullptr;
            const int from = tab != Tab::Planets ? find_class(item.toy.oclass)->mount : find_map(item.number, game) ? game->level : 0;
            if (from == category.which) list.push_back(item);
        }
        return list;
    }
    if (category.sort == Sort::Planet) {
        for (const Class& each : classes())
            if (creature(each.kind) == (tab == Tab::Creatures)) add_class(list, each, category.which);
        return list;
    }
    const Kind kind = tab == Tab::Creatures ? kCreatures[category.which].kind : kObjects[category.which].kind;
    for (const Class& each : classes())
        if (each.kind == kind && whole(each)) add_class(list, each, 0);
    return list;
}

const std::vector<Item>& Shelf::items(Tab tab, std::size_t category) {
    const auto known = items_.find({tab, category});
    if (known != items_.end()) return known->second;
    const std::vector<Category>& all = categories(tab);
    return items_[{tab, category}] = category < all.size() ? fill(tab, all[category]) : std::vector<Item>{};
}

std::optional<Tool> Shelf::tool(Tab tab, std::size_t category) {
    if (tab != Tab::Utility) return std::nullopt;
    const std::vector<Category>& all = categories(tab);
    if (category >= all.size() || all[category].sort != Sort::Kind) return std::nullopt;
    return static_cast<Tool>(all[category].which);
}

const std::vector<Item>& Shelf::stock(Stock stock) {
    std::vector<Item>& all = stocks_[stock];
    if (!all.empty()) return all;
    const auto add = [&](Kind kind) {
        for (const Class& each : classes())
            if (each.kind == kind && whole(each)) add_class(all, each, 0);
    };
    switch (stock) {
        case Stock::Enemies: add(Kind::Enemy); break;
        case Stock::Ghosts: add(Kind::Ghost); break;
        case Stock::Bosses: add(Kind::Boss); break;
        case Stock::Turrets: add(Kind::Turret); break;
        case Stock::Allies: add(Kind::Ally); break;
        case Stock::Crates: add(Kind::Crate); break;
        case Stock::Objects:
            for (const Kind kind : {Kind::Vehicle, Kind::Ship, Kind::Pad, Kind::Pickup, Kind::Animal, Kind::Character, Kind::Prop}) add(kind);
            break;
    }
    return all;
}

std::vector<Item> Shelf::find(const std::string& text, For whom) {
    std::vector<std::string> words(1);
    for (const char c : small(text)) {
        if (c != ' ') words.back() += c;
        else if (!words.back().empty()) words.emplace_back();
    }
    if (words.back().empty()) words.pop_back();
    std::vector<std::pair<int, Item>> found;
    if (words.empty()) return {};
    for (const Tab tab : {Tab::Creatures, Tab::Objects, Tab::Weapons, Tab::Planets, Tab::Saves, Tab::Utility})
        for (const Item& item : everything(tab)) {
            if (whom != For::Player && (!can_spawn(item) || (whom == For::Warfare && !item.toy.lives()))) continue;
            const std::string name = small(item.name), all = name + " " + (item.what == Item::What::Arm ? "" : small(item.note));
            if (!std::all_of(words.begin(), words.end(), [&all](const std::string& word) { return all.find(word) != std::string::npos; })) continue;
            // The one of that very name is first, then those that begin so, and those that only are of such a place or kind last.
            const std::size_t at = name.find(words[0]);
            found.emplace_back(name == small(text) ? -1 : at == 0 ? 0 : at != std::string::npos && name[at - 1] == ' ' ? 1 : at != std::string::npos ? 2 : 3, item);
        }
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<Item> list;
    for (auto& each : found) list.push_back(std::move(each.second));
    return list;
}

void Shelf::set_arms(std::vector<Arm> arms) {
    arms_ = std::move(arms);
    everything_.erase(Tab::Weapons);
    for (std::size_t i = 0; i < categories(Tab::Weapons).size(); ++i) items_.erase({Tab::Weapons, i});
}

void Shelf::set_scenes(std::vector<Saved> scenes) {
    scenes_ = std::move(scenes);
    everything_.erase(Tab::Saves);
    for (std::size_t i = 0; i < categories(Tab::Saves).size(); ++i) items_.erase({Tab::Saves, i});
}

void Shelf::set_level(int level) {
    if (level == level_) return;
    level_ = level;
    everything_.erase(Tab::Planets);
    for (const Tab tab : {Tab::Planets, Tab::Saves})
        for (std::size_t i = 0; i < categories(tab).size(); ++i) items_.erase({tab, i});
}

void Shelf::set_favourites(std::set<std::string> codes) {
    favourites_ = std::move(codes);
    for (auto it = items_.begin(); it != items_.end();) it = categories(it->first.first)[it->first.second].sort == Sort::Favourites ? items_.erase(it) : std::next(it);
}

void Shelf::toggle(const Item& item) {
    std::set<std::string> codes = favourites_;
    if (!codes.insert(item.code).second) codes.erase(item.code);
    set_favourites(std::move(codes));
}

}  // namespace sandbox
