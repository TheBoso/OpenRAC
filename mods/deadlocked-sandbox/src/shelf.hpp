// What the menu has on its pages: everybody and everything of the game by kind and by planet, the hero's weapons and
// their mods, the planets themselves and the scenes that were saved. No game in here.
#pragma once

#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "armoury_list.hpp"
#include "scenery.hpp"
#include "toy.hpp"

namespace sandbox {

enum class Tab { Creatures, Objects, Scenery, Weapons, Planets, Saves, Utility, Count };
const char* tab_name(Tab tab);
// The Utilities' tools, by a category's `which`.
enum class Tool { Spawner, Warfare, Chaos, StopAi, Vehicles };
// What a tool can be given to work with. Warfare takes those who live, the first kNpcKinds.
enum class Stock { Enemies, Ghosts, Bosses, Turrets, Allies, Objects, Crates };
inline constexpr int kStocks = 7, kNpcKinds = 5;
const char* stock_name(Stock stock);

struct Item {
    enum class What { Toy, Arm, Arms, Mod, Planet, Scene, Save, Paste };
    What what = What::Toy;
    std::string name, note;
    std::string code;          // of a favourite, and of its picture
    Toy toy;
    int number = 0;            // of the weapon's or the mod's in the list of them, the planet's or the scene's
};

// Whether a spawner can make it.
bool can_spawn(const Item& item);

struct Category {
    enum class Sort { All, Favourites, Kind, Game, Planet, Heading };
    std::string name;
    Sort sort = Sort::All;
    int which = 0;             // the kind, the planet, or the level of a mounted game (0: Deadlocked itself)
};

// A scene in the player's folder.
struct Saved {
    std::string name, file;
    int level = 0;
    std::size_t things = 0;
};

class Shelf {
public:
    explicit Shelf(Scenery* scenery) : scenery_(scenery) {}

    const std::vector<Category>& categories(Tab tab);
    const std::vector<Item>& items(Tab tab, std::size_t category);
    // All that is called so, but for scenery, which has no names. For a tool: only what it can work with.
    enum class For { Player, Spawner, Warfare };
    std::vector<Item> find(const std::string& text, For whom = For::Player);
    // The tool of a page, none for one of another tab's.
    std::optional<Tool> tool(Tab tab, std::size_t category);
    const std::vector<Item>& stock(Stock stock);

    void set_arms(std::vector<Arm> arms);
    const std::vector<Arm>& arms() const { return arms_; }
    void set_scenes(std::vector<Saved> scenes);
    const std::vector<Saved>& scenes() const { return scenes_; }
    void set_level(int level);

    const std::set<std::string>& favourites() const { return favourites_; }
    void set_favourites(std::set<std::string> codes);
    bool favourite(const Item& item) const { return favourites_.count(item.code) != 0; }
    void toggle(const Item& item);

private:
    std::vector<Item> fill(Tab tab, const Category& category);
    const std::vector<Item>& everything(Tab tab);

    Scenery* scenery_;
    std::map<Tab, std::vector<Category>> categories_;
    std::map<std::pair<Tab, std::size_t>, std::vector<Item>> items_;
    std::map<Tab, std::vector<Item>> everything_;
    std::map<Stock, std::vector<Item>> stocks_;
    std::vector<Arm> arms_;
    std::vector<Saved> scenes_;
    std::set<std::string> favourites_;
    int level_ = 0;
};

}  // namespace sandbox
