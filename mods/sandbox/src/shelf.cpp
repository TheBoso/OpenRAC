#include "shelf.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#include "catalogue.hpp"

namespace sandbox {
namespace {

using annihilation::campaign_levels;
using annihilation::class_kind;
using annihilation::class_name;
using annihilation::level_name;
using annihilation::levels_with;
using Sort = Category::Sort;

// The kinds of a page, by what the catalogue calls them.
struct Kind {
    const char* name;
    const char* kind;
};
constexpr Kind kCreatures[] = {{"Enemies", "Enemy"}, {"Bosses", "Boss"}, {"Allies", ""}, {"Characters", "Character"}, {"Multiplayer", ""}};
constexpr Kind kObjects[] = {{"Building blocks", ""}, {"Crates", ""}, {"Vehicles", "Vehicle"}, {"Machines", "Machine"}, {"Props", "Scenery"}, {"Pickups", "Pickup"}, {"Gear", "Gear"}, {"Shots", "Shot"}};
constexpr int kAllies = 2, kOnline = 4, kBlocks = 0, kCrates = 1;
constexpr PieceKind kBlockKinds[] = {PieceKind::Floor, PieceKind::Round, PieceKind::Block, PieceKind::Wall, PieceKind::Gate, PieceKind::Barricade, PieceKind::Falling, PieceKind::Fire};
constexpr PieceKind kCrateKinds[] = {PieceKind::WoodenCrate, PieceKind::AmmoCrate, PieceKind::NanotechCrate, PieceKind::MetalCrate, PieceKind::ExplosiveCrate};
constexpr const char* kPlanetKinds[] = {"Planets", "Ranger battles", "Vid-Comics"};
constexpr int kRangers[] = {6, 26, 27, 28, 29};
constexpr int kVidFrom = 30;
constexpr std::size_t kNamed = 3;     // planets in a note, before it says how many more

bool holds(const char* kind, const char* const (&kinds)[3]) {
    return std::any_of(std::begin(kinds), std::end(kinds), [kind](const char* each) { return std::strcmp(kind, each) == 0; });
}

bool creature(int oclass) {
    constexpr const char* kinds[] = {"Enemy", "Boss", "Character"};
    return holds(class_kind(oclass), kinds) || annihilation::find_ally(oclass);
}

// Whether it does something of its own accord that the mod knows how to start.
bool alive(int oclass) { return std::strcmp(class_kind(oclass), "Character") != 0 || annihilation::find_ally(oclass); }

int usual_level(int oclass, const std::vector<int>& levels) {
    if (const auto* enemy = annihilation::find_enemy(oclass)) return enemy->level;
    if (const auto* ally = annihilation::find_ally(oclass)) return ally->level;
    return levels.front();
}

std::string where(const std::vector<int>& levels) {
    std::string text;
    for (std::size_t i = 0; i < std::min(levels.size(), kNamed); ++i) text += (i ? ", " : "") + std::string(level_name(levels[i]));
    if (levels.size() > kNamed) text += " and " + std::to_string(levels.size() - kNamed) + " more";
    return text;
}

Item item_of(const Toy& toy, std::string note) {
    Item item;
    item.toy = toy;
    item.name = name_of(toy);
    item.note = std::move(note);
    item.code = code_of(toy);
    return item;
}

// Itself, and in each of its looks. `level` 0: the one it is usually taken from.
void add_class(std::vector<Item>& to, int oclass, int level) {
    const std::vector<int> levels = levels_with(oclass);
    if (levels.empty() || (level && !annihilation::has_class(oclass, level))) return;
    const int from = level ? level : usual_level(oclass, levels);
    const bool lives = creature(oclass) && alive(oclass);
    const char* const ride = how_to_ride(oclass);
    const auto note_of = [&](const Toy& toy) {
        const char* const kind = lives && only_stands(toy) ? "Has no AI" : usual_ally(toy) ? "Ally" : class_kind(oclass);
        return ride ? std::string(ride) + ". " + where(levels) : std::string(kind) + ". " + where(levels);
    };
    const Toy plain = lives ? somebody(oclass, from) : object(oclass, from);
    const std::vector<annihilation::Look> looks = annihilation::looks_of(oclass);
    // A Ranger of the multiplayer is of one team or another.
    if (looks.empty() || looks.front().oclass == oclass || !lives) to.push_back(item_of(plain, note_of(plain)));
    if (!lives) return;
    for (const annihilation::Look& look : looks) {
        if (look.oclass == oclass) continue;
        Toy toy = somebody(oclass, from);
        toy.look = look.oclass;
        Item item = item_of(toy, note_of(toy));
        item.name += std::string(", ") + look.name;
        to.push_back(std::move(item));
    }
}

// The turret with a Ranger at it is no class of its own. `level` as above.
void add_manned(std::vector<Item>& to, int level) {
    const std::vector<int> levels = levels_with(kMannedTurret);
    if (levels.empty() || (level && !annihilation::has_class(kMannedTurret, level))) return;
    to.push_back(item_of(somebody(kMannedTurret, level ? level : levels.front()), "Ally. A mounted turret with a Galactic Ranger at it. " + where(levels)));
}

void add_blocks(std::vector<Item>& to, const PieceKind* from, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) to.push_back(item_of(block(from[i]), annihilation::piece_info(from[i]).note));
}

std::string small(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string size_note(const annihilation::SceneryItem& item) {
    char text[64];
    std::snprintf(text, sizeof text, "%.0f by %.0f, %.0f high", static_cast<double>(item.size[0]), static_cast<double>(item.size[1]), static_cast<double>(item.size[2]));
    return text;
}

}  // namespace

// Not what only stands there, nor what the ground is made of.
bool can_spawn(const Item& item) {
    if (item.what != Item::What::Toy || only_stands(item.toy)) return false;
    const PieceKind kind = item.toy.piece.kind;
    return item.toy.lives || kind == PieceKind::Object || std::find(std::begin(kCrateKinds), std::end(kCrateKinds), kind) != std::end(kCrateKinds);
}

const char* tab_name(Tab tab) {
    constexpr const char* names[] = {"Creatures", "Objects", "Scenery", "Weapons", "Planets", "Saves", "Utilities"};
    return names[static_cast<std::size_t>(tab)];
}

const char* stock_name(Stock stock) {
    constexpr const char* names[kStocks] = {"Enemies", "Bosses", "Allies", "Multiplayer", "Objects", "Crates"};
    return names[static_cast<std::size_t>(stock)];
}

const char* hero_name(int body) {
    constexpr const char* names[] = {"Ratchet", "Clank", "Giant Clank"};
    return body >= 0 && body < kHeroes ? names[body] : "?";
}

const std::vector<Category>& Shelf::categories(Tab tab) {
    std::vector<Category>& list = categories_[tab];
    if (!list.empty()) return list;
    if (tab == Tab::Utility) {
        constexpr const char* names[] = {"Spawner", "Warfare", "Chaos", "Disable AI", "Vehicles", "Play as"};
        list.push_back({"Tools", Sort::Heading, 0});
        for (int i = 0; i < static_cast<int>(std::size(names)); ++i) list.push_back({names[i], Sort::Kind, i});
        list.push_back({"Modes", Sort::Heading, 0});
        list.push_back({"Roguelike Mode", Sort::Kind, static_cast<int>(Tool::Roguelike)});
        return list;
    }
    if (tab != Tab::Scenery) list.push_back({"All", Sort::All, 0});
    if (tab != Tab::Saves) list.push_back({"Favourites", Sort::Favourites, 0});
    const auto kinds = [&list](const Kind* from, std::size_t count) {
        for (std::size_t i = 0; i < count; ++i) list.push_back({from[i].name, Sort::Kind, static_cast<int>(i)});
    };
    switch (tab) {
        case Tab::Creatures: kinds(kCreatures, std::size(kCreatures)); break;
        case Tab::Objects: kinds(kObjects, std::size(kObjects)); break;
        case Tab::Weapons:
            list.push_back({"Weapons", Sort::Kind, 0});
            list.push_back({"Gadgets", Sort::Kind, 1});
            break;
        case Tab::Planets:
            for (int i = 0; i < 3; ++i) list.push_back({kPlanetKinds[i], Sort::Kind, i});
            break;
        case Tab::Saves: list.push_back({"This planet", Sort::Planet, 0}); break;
        default: break;
    }
    if (tab == Tab::Creatures || tab == Tab::Objects || tab == Tab::Scenery) {
        list.push_back({"By planet", Sort::Heading, 0});
        for (const int level : tab == Tab::Scenery ? campaign_levels() : annihilation::source_levels()) list.push_back({level_name(level), Sort::Planet, level});
    }
    return list;
}

const std::vector<Item>& Shelf::everything(Tab tab) {
    std::vector<Item>& all = everything_[tab];
    if (!all.empty()) return all;
    if (tab == Tab::Creatures) {
        for (const annihilation::Ally& ally : annihilation::allies())
            if (ally.fights) add_class(all, ally.oclass, 0);
        add_manned(all, 0);
        for (const int oclass : annihilation::classes())
            if (const auto* ally = annihilation::find_ally(oclass); creature(oclass) && !(ally && ally->fights)) add_class(all, oclass, 0);
        for (const int oclass : annihilation::online_classes()) add_class(all, oclass, 0);
    } else if (tab == Tab::Objects) {
        add_blocks(all, kBlockKinds, std::size(kBlockKinds));
        add_blocks(all, kCrateKinds, std::size(kCrateKinds));
        for (const Kind& kind : kObjects)
            for (const int oclass : annihilation::classes())
                if (std::strcmp(class_kind(oclass), kind.kind) == 0 && !creature(oclass)) add_class(all, oclass, 0);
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
    } else if (tab == Tab::Planets) {
        for (const int level : campaign_levels()) {
            Item item;
            item.what = Item::What::Planet;
            item.name = level_name(level);
            item.note = level == level_ ? "Current planet: travel here to reload it" : "Travel here";
            item.code = "lvl" + std::to_string(level);
            item.number = level;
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
    } else if (tab == Tab::Utility) {
        constexpr const char* notes[kHeroes] = {"Play as Ratchet, with all your weapons", "Play as Clank: melee only, no weapons, dies after four hits", "Play as Giant Clank: melee, missiles on Circle, charged shot on Triangle, 12x Ratchet's health"};
        for (int body = 0; body < kHeroes; ++body) {
            Item item;
            item.what = Item::What::Hero;
            item.name = hero_name(body);
            item.note = notes[body];
            item.code = "her" + std::to_string(body);
            item.number = body;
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
        const Tool which = static_cast<Tool>(category.which);
        if (which == Tool::PlayAs) return everything(tab);
        if (which == Tool::Vehicles)
            for (const int oclass : vehicles()) add_class(list, oclass, 0);
        return list;
    }
    if (category.sort == Sort::All) return everything(tab);
    if (category.sort == Sort::Favourites) {
        if (tab == Tab::Scenery) {
            for (const std::string& code : favourites_)
                if (const auto toy = code.rfind("scn", 0) == 0 ? toy_of(code) : std::nullopt) list.push_back(item_of(*toy, level_name(toy->piece.level)));
            return list;
        }
        for (const Item& item : everything(tab))
            if (favourite(item)) list.push_back(item);
        // One from another planet than the usual.
        for (const std::string& code : favourites_) {
            const auto toy = code.rfind("one", 0) == 0 || code.rfind("obj", 0) == 0 ? toy_of(code) : std::nullopt;
            if (!toy || (creature(toy->oclass) || is_manned(*toy)) != (tab == Tab::Creatures) || (tab != Tab::Creatures && tab != Tab::Objects)) continue;
            if (std::none_of(list.begin(), list.end(), [&code](const Item& item) { return item.code == code; })) list.push_back(item_of(*toy, std::string(class_kind(toy->oclass)) + ". " + level_name(toy->level)));
        }
        return list;
    }
    if (tab == Tab::Weapons || tab == Tab::Planets) {
        for (const Item& item : everything(tab)) {
            if (item.what == Item::What::Arms) continue;
            const bool ranger = std::find(std::begin(kRangers), std::end(kRangers), item.number) != std::end(kRangers);
            const int kind = tab == Tab::Weapons ? arms_[static_cast<std::size_t>(item.number)].weapon ? 0 : 1 : ranger ? 1 : item.number >= kVidFrom ? 2 : 0;
            if (kind == category.which) list.push_back(item);
        }
        return list;
    }
    if (tab == Tab::Scenery) {
        if (!scenery_ || category.sort != Sort::Planet) return list;
        for (const auto* from : {&scenery_->of(category.which), &scenery_->areas(category.which)})
            for (const annihilation::SceneryItem& one : *from) list.push_back(item_of(scenery(one.key.sort, one.key.number, one.key.level), size_note(one)));
        return list;
    }
    if (category.sort == Sort::Planet) {
        for (const int oclass : annihilation::classes())
            if (std::strcmp(class_kind(oclass), "Unseen") != 0 && creature(oclass) == (tab == Tab::Creatures)) add_class(list, oclass, category.which);
        if (tab == Tab::Creatures) add_manned(list, category.which);
        return list;
    }
    const Kind& kind = tab == Tab::Creatures ? kCreatures[category.which] : kObjects[category.which];
    if (tab == Tab::Objects && category.which == kBlocks) add_blocks(list, kBlockKinds, std::size(kBlockKinds));
    if (tab == Tab::Objects && category.which == kCrates) add_blocks(list, kCrateKinds, std::size(kCrateKinds));
    if (tab == Tab::Creatures && category.which == kAllies) {
        add_manned(list, 0);
        for (const annihilation::Ally& ally : annihilation::allies()) add_class(list, ally.oclass, ally.level);
    }
    if (tab == Tab::Creatures && (category.which == kAllies || category.which == kOnline)) {
        std::vector<Item> online;
        for (const int oclass : annihilation::online_classes()) add_class(online, oclass, 0);
        for (const Item& item : online)
            if (category.which == kOnline || usual_ally(item.toy)) list.push_back(item);
    }
    if (kind.kind[0])
        for (const Item& item : everything(tab)) {
            // A turret that is got on is as good as a vehicle.
            const bool same = std::strcmp(class_kind(item.toy.oclass), kind.kind) == 0 || (std::strcmp(kind.kind, "Vehicle") == 0 && rides(item.toy));
            if (same && !usual_ally(item.toy)) list.push_back(item);
        }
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
    const auto add = [&](Tab from, int kind) {
        for (Item& item : fill(from, {"", Sort::Kind, kind}))
            if (can_spawn(item)) all.push_back(std::move(item));
    };
    switch (stock) {
        case Stock::Enemies: add(Tab::Creatures, 0); break;
        case Stock::Bosses: add(Tab::Creatures, 1); break;
        case Stock::Allies: add(Tab::Creatures, kAllies); break;
        case Stock::Multiplayer: add(Tab::Creatures, kOnline); break;
        case Stock::Crates: add(Tab::Objects, kCrates); break;
        case Stock::Objects:
            for (int kind = kCrates + 1; kind < static_cast<int>(std::size(kObjects)); ++kind) add(Tab::Objects, kind);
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
            if (whom != For::Player && (!can_spawn(item) || (whom == For::Warfare && !item.toy.lives))) continue;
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
