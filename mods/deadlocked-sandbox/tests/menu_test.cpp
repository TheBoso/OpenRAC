// The spawn menu by its mouse, keys and pad: what is clicked, dragged, searched for and set, and what comes of it.
// Random input must never leave it with something that is not there.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <initializer_list>
#include <random>
#include <string>

#include "catalogue.hpp"
#include "check.hpp"
#include "spawnmenu.hpp"

using namespace sandbox;

namespace {

using Do = Order::Do;

Toy striker() { return toy_of_class(8496, 2); }

// The menu writes in capitals.
std::string large(std::string text) {
    for (char& letter : text) letter = static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
    return text;
}

struct Desk {
    Shelf shelf{nullptr};
    Letters letters;
    SpawnMenu menu{shelf, letters};
    Slate slate;
    Hands hands;
    Facts facts;

    Desk() {
        facts.level = 4;
        facts.has = [](const Arm& arm) { return arm.item == 1 ? 3 : 0; };
        shelf.set_level(4);
        shelf.set_arms({{1, 0x100, true, 8, "Dual Vipers", "They shoot"}, {2, 0x101, false, 1, "Magma Cannon", ""}});
        shelf.set_scenes({{"Kronos 1", "a.json", 4, 3}, {"Sarathos 1", "b.json", 2, 9}});
        menu.open(false);
        tick();
    }
    std::vector<Order> tick() {
        slate.clear();
        menu.tick(hands, facts, slate);
        hands.left_down = hands.right_down = hands.enter = hands.escape = false;
        hands.wheel = 0;
        hands.typed.clear();
        hands.step_x = hands.step_y = hands.page = 0;
        return menu.take_orders();
    }
    // Where a line of text is, or nowhere.
    bool find(const std::string& text, float& x, float& y) const {
        for (const Slate::Mark& mark : slate.marks())
            if (mark.what == Slate::What::Text && large(mark.text).rfind(large(text), 0) == 0 && mark.xy[1] > mark.top - 1 && mark.xy[1] < mark.foot) {
                x = mark.xy[0] + 3;
                y = mark.xy[1] + 6;
                return true;
            }
        return false;
    }
    bool has(const std::string& text) const {
        float x, y;
        return find(text, x, y);
    }
    std::vector<Order> press(bool right = false) {
        (right ? hands.right_down : hands.left_down) = true;
        hands.left = !right;
        std::vector<Order> all = tick();
        hands.left = false;
        for (Order& order : tick()) all.push_back(std::move(order));
        return all;
    }
    std::vector<Order> click(const std::string& text, bool right = false) {
        tick();
        const bool there = find(text, hands.x, hands.y);
        if (!there) std::cerr << "no \"" << text << "\"\n";
        CHECK(there);
        return there ? press(right) : std::vector<Order>{};
    }
    // One of the kinds over the tiles: other things are called so too.
    void click_stock(Stock stock) {
        tick();
        bool there = false;
        for (const Slate::Mark& mark : slate.marks())
            if (mark.what == Slate::What::Text && large(mark.text) == large(stock_name(stock)) && mark.xy[0] > 230 && mark.xy[1] > 70 && mark.xy[1] < 110) {
                hands.x = mark.xy[0] + 3;
                hands.y = mark.xy[1] + 6;
                there = true;
            }
        CHECK(there);
        press();
        tick();
    }
    // A setting as far to the right as it goes, and beyond.
    void pull(const std::string& text) {
        tick();
        CHECK(find(text, hands.x, hands.y));
        hands.left = hands.left_down = true;
        tick();
        hands.x = 1279;
        tick();
        hands.left = false;
        tick();
    }
    // The first tile.
    void to_tile() {
        hands.x = 300;
        hands.y = 150;
    }
    // On a page that has the kinds over them.
    void to_tool_tile() {
        hands.x = 300;
        hands.y = 190;
    }
};

void putting() {
    Desk desk;
    desk.to_tile();
    auto orders = desk.press();
    CHECK(orders.size() == 1 && orders[0].what == Do::Put && !orders[0].pointed && orders[0].item.toy.lives());
    // Pulled out of the menu it goes where the pointer is, and the menu is not in the way.
    desk.hands.left = desk.hands.left_down = true;
    desk.tick();
    desk.hands.x += 200;
    desk.tick();
    CHECK(desk.menu.dragging() && !desk.has("Objects"));
    desk.hands.left = false;
    orders = desk.tick();
    CHECK(orders.size() == 1 && orders[0].pointed);
    CHECK(!desk.menu.dragging());
    CHECK(desk.menu.is_open());
}

void pages() {
    Desk desk;
    for (int i = 0; i < static_cast<int>(Tab::Count); ++i) {
        desk.click(tab_name(static_cast<Tab>(i)));
        CHECK(static_cast<int>(desk.menu.tab()) == i);
        for (std::size_t j = 0; j < desk.shelf.categories(desk.menu.tab()).size(); ++j) {
            if (desk.shelf.categories(desk.menu.tab())[j].sort == Category::Sort::Heading) continue;
            desk.menu.set_category(j);
            desk.tick();
        }
    }
    CHECK(desk.shelf.items(Tab::Creatures, 0).size() > 40);
    CHECK(desk.shelf.items(Tab::Objects, 0).size() > 100);
    CHECK(desk.shelf.items(Tab::Planets, 0).size() == story_levels().size() + 1);
    // To another planet in two clicks.
    desk.click("Planets");
    desk.menu.set_category(0);
    auto orders = desk.click("Sarathos");
    CHECK(orders.size() == 1 && orders[0].what == Do::Travel && orders[0].number == 4 && !orders[0].missions);
    desk.click("Sarathos", true);
    orders = desk.click("Travel and choose a mission");
    CHECK(orders.size() == 1 && orders[0].what == Do::Travel && orders[0].number == 4 && orders[0].missions);
    orders = desk.click("Flat map");
    CHECK(orders.size() == 1 && orders[0].what == Do::Travel && orders[0].number == 0);
}

void searching() {
    Desk desk;
    desk.menu.open(true);
    desk.hands.typed = "sarathox";
    desk.tick();
    desk.hands.typed = "\bs";
    desk.hands.typed = "\b";
    desk.tick();
    desk.hands.typed = "s";
    desk.tick();
    CHECK(desk.menu.typing());
    CHECK(desk.has("Sarathos"));
    const auto found = desk.shelf.find("sarathos");
    CHECK(!found.empty() && found[0].name.rfind("Sarathos", 0) == 0 && found[0].what == Item::What::Planet);
    desk.hands.enter = true;
    const auto orders = desk.tick();
    CHECK(orders.size() == 1 && orders[0].what == Do::Travel && orders[0].number == found[0].number);
    const auto striker = desk.shelf.find("dz striker");
    CHECK(!striker.empty() && striker[0].name == "DZ Striker" && striker[0].toy.lives());
    CHECK(desk.shelf.find("no such thing").empty() && desk.shelf.find("  ").empty());
    // Escape leaves the search first and then the menu.
    desk.hands.escape = true;
    desk.tick();
    CHECK(desk.menu.is_open() && !desk.menu.typing());
    desk.hands.escape = true;
    desk.tick();
    CHECK(!desk.menu.is_open());
}

void more() {
    Desk desk;
    desk.to_tile();
    desk.press(true);
    auto orders = desk.click("Spawn as ally");
    CHECK(orders.size() == 1 && orders[0].what == Do::Put && orders[0].how.side == Side::Friend);
    CHECK(desk.menu.how({}).side == Side::Enemy);
    desk.to_tile();
    desk.press(true);
    orders = desk.click("Add to fav");
    CHECK(orders.size() == 1 && orders[0].what == Do::Favourites && desk.shelf.favourites().size() == 1);
    CHECK(desk.shelf.items(Tab::Creatures, 1).size() == 1);
    // A click beside the lines only closes them.
    desk.to_tile();
    desk.press(true);
    desk.hands.x = 700;
    desk.hands.y = 500;
    CHECK(desk.press().empty());
    CHECK(!desk.has("Spawn as ally"));
    desk.click("Weapons");
    orders = desk.click("Dual Vipers", true);
    orders = desk.click("Level 5");
    CHECK(orders.size() == 1 && orders[0].what == Do::Raise && orders[0].number == 5);
    desk.click("Saves");
    orders = desk.click("Save scene");
    CHECK(orders.size() == 1 && orders[0].what == Do::Save);
    desk.click("Kronos 1", true);
    orders = desk.click("Delete");
    CHECK(orders.size() == 1 && orders[0].what == Do::Erase && orders[0].number == 0);
}

void settings() {
    Desk desk;
    // Nobody asked: the game's own friends are friends.
    const Item enemy = desk.shelf.stock(Stock::Enemies)[0], ally = desk.shelf.stock(Stock::Allies)[0];
    CHECK(desk.menu.how(enemy).side == Side::Enemy && desk.menu.how(ally).side == Side::Friend);
    desk.click("Enemy");
    CHECK(desk.menu.how(ally).side == Side::Enemy);
    desk.click("Ally");
    CHECK(desk.menu.how({}).side == Side::Friend);
    desk.click("God mode");
    CHECK(desk.menu.world().unhurt);
    desk.click("1/4");
    CHECK(desk.menu.world().slow == 2);
    for (const char* what : {"Size", "Health", "Damage", "Amount"}) desk.pull(what);
    const How how = desk.menu.how({});
    CHECK(how.scale == kScaleMost && how.health == kHealthMost && how.damage == 100 && how.count == kCountMost);
    // Everything at once goes only when it is pressed twice.
    CHECK(desk.click("Remove all").empty());
    const auto orders = desk.click("Confirm?");
    CHECK(orders.size() == 1 && orders[0].what == Do::RemoveAll);
}

void by_pad() {
    Desk desk;
    desk.to_tile();
    // Down through all of a list, and it rolls along; up again to the tabs.
    std::string first;
    for (int i = 0; i < 60; ++i) {
        std::tie(desk.hands.x, desk.hands.y) = desk.menu.next(desk.hands.x, desk.hands.y, 0, 1);
        for (int j = 0; j < 8; ++j) desk.tick();
    }
    const auto low = desk.press();
    CHECK(low.size() == 1 && low[0].item.code != desk.shelf.items(Tab::Creatures, 0)[0].code);
    for (int i = 0; i < 200; ++i) {
        std::tie(desk.hands.x, desk.hands.y) = desk.menu.next(desk.hands.x, desk.hands.y, 0, -1);
        for (int j = 0; j < 8; ++j) desk.tick();
    }
    CHECK(desk.hands.y < 66);
    desk.hands.page = -1;
    desk.tick();
    CHECK(desk.menu.tab() == Tab::Utility);
}

void spawners() {
    Desk desk;
    // The first of the tools.
    desk.click("Utilities");
    CHECK(desk.has("Faction") && desk.has("Spawner: Enemies"));
    CHECK(desk.has("Spawner settings") && desk.has("Spawn settings") && !desk.has("World"));
    desk.to_tool_tile();
    auto orders = desk.press();
    CHECK(orders.size() == 1 && orders[0].what == Do::Put && orders[0].spawns && *orders[0].spawns == Spawning{} && orders[0].how.side == Side::Enemy);
    // Whose side they are on.
    desk.click("Ally");
    desk.to_tool_tile();
    orders = desk.press();
    CHECK(orders.size() == 1 && orders[0].how.side == Side::Friend && orders[0].spawns);
    desk.click("Default");
    // How the next ones are.
    desk.pull("Max alive");
    desk.click("Enabled");
    desk.to_tool_tile();
    orders = desk.press();
    CHECK(orders.size() == 1 && orders[0].spawns && orders[0].spawns->alive == kAliveMost && !orders[0].spawns->on);
    // Only what can be made is found there.
    using For = Shelf::For;
    for (const Item& item : desk.shelf.find("a", For::Spawner)) CHECK(can_spawn(item));
    for (const Item& item : desk.shelf.find("a", For::Warfare)) CHECK(can_spawn(item) && item.toy.lives());
    CHECK(desk.shelf.find("a", For::Warfare).size() > 10 && desk.shelf.find("crate", For::Warfare).size() < desk.shelf.find("crate", For::Spawner).size());
    CHECK(desk.shelf.find("kronos", For::Spawner).size() < desk.shelf.find("kronos").size());
    for (int i = 0; i < kStocks; ++i) {
        const Stock stock = static_cast<Stock>(i);
        CHECK(!desk.shelf.stock(stock).empty());
        for (const Item& item : desk.shelf.stock(stock)) CHECK(can_spawn(item) && (item.toy.lives() == (i < kNpcKinds) || find_class(item.toy.oclass)->kind == Kind::Ship));
        desk.click_stock(stock);
        CHECK(desk.has(std::string("Spawner: ") + stock_name(stock)));
    }
    CHECK(!desk.shelf.tool(Tab::Creatures, 3) && !desk.shelf.tool(Tab::Utility, 0) && desk.shelf.tool(Tab::Utility, 1) == Tool::Spawner);
    // One that is there.
    Stood one{striker(), {}, {1, 2, 3}, 0, Spawning{}};
    one.spawns->every = 30;
    desk.menu.close();
    desk.menu.open(false);
    desk.menu.edit(12, one);
    CHECK(desk.tick().empty() && desk.has("Edit spawner") && desk.has("30 s") && desk.menu.editing() == 12);
    orders = desk.click("Ally");
    CHECK(orders.size() == 1 && orders[0].what == Do::Respawn && orders[0].number == 12 && orders[0].how.side == Side::Friend && orders[0].spawns->every == 30 && orders[0].item.toy == one.toy);
    desk.click_stock(Stock::Bosses);
    desk.to_tool_tile();
    orders = desk.press();
    CHECK(orders.size() == 1 && orders[0].what == Do::Respawn && !(orders[0].item.toy == one.toy) && orders[0].how.side == Side::Friend);
    orders = desk.click("Delete");
    CHECK(orders.size() == 1 && orders[0].what == Do::Unspawn && orders[0].number == 12 && !desk.menu.editing());
    desk.menu.edit(12, one);
    desk.click("Creatures");
    CHECK(!desk.menu.editing());
    // From anywhere else.
    desk.to_tile();
    desk.press(true);
    orders = desk.click("Create spawner");
    CHECK(orders.size() == 1 && orders[0].what == Do::Put && orders[0].spawns);
    desk.click("Utilities");
    desk.click("Vehicles");
    CHECK(desk.shelf.items(Tab::Utility, desk.menu.category_now()).size() == 6);
}

void warfare() {
    Desk desk;
    desk.click("Utilities");
    desk.click("Warfare");
    CHECK(desk.has("NPC list (0)") && desk.has("Warfare settings") && desk.has("World") && desk.has("The NPC list is empty"));
    // Who is clicked takes part, and no longer when clicked again.
    desk.click_stock(Stock::Enemies);
    desk.to_tool_tile();
    auto orders = desk.press();
    CHECK(orders.size() == 1 && orders[0].what == Do::War && desk.menu.war().who.size() == 1 && desk.menu.war().who[0].side == Side::Enemy);
    desk.tick();
    CHECK(desk.has("Added") && desk.has("NPC list (1)"));
    orders = desk.press();
    CHECK(orders.size() == 1 && orders[0].what == Do::War && desk.menu.war().who.empty());
    desk.press();
    // It cannot be pulled out.
    desk.hands.left = desk.hands.left_down = true;
    desk.tick();
    desk.hands.x += 200;
    desk.tick();
    CHECK(!desk.menu.dragging());
    desk.hands.left = false;
    desk.tick();
    desk.menu.set_war({});
    desk.click_stock(Stock::Allies);
    desk.to_tool_tile();
    desk.press();
    CHECK(desk.menu.war().who.size() == 1 && desk.menu.war().who[0].side == Side::Friend);
    desk.press(true);
    orders = desk.click("Add to Warfare as neutral");
    CHECK(orders.size() == 1 && desk.menu.war().who.size() == 1 && desk.menu.war().who[0].side == Side::Calm);
    // The list: another side, another weight, and gone.
    desk.click("NPC list");
    orders = desk.click("Enemy");
    CHECK(orders.size() == 1 && orders[0].what == Do::War && desk.menu.war().who[0].side == Side::Enemy);
    desk.pull("Weight");
    CHECK(desk.menu.war().who[0].weight == kWeightMost && desk.has("100  (100%)"));
    orders = desk.click("Delete");
    CHECK(orders.size() == 1 && desk.menu.war().who.empty());
    // On and off, and a radius that is never the wrong way round.
    orders = desk.click("Enabled");
    CHECK(orders.size() == 1 && orders[0].what == Do::War && desk.menu.war().on);
    desk.click("Enabled");
    CHECK(!desk.menu.war().on);
    desk.pull("Min radius");
    CHECK(desk.menu.war().least == kWarNearMost && desk.menu.war().most == kWarNearMost);
    // From anywhere, and all at once away.
    desk.click("Creatures");
    desk.to_tile();
    desk.press(true);
    CHECK(desk.click("Add to Warfare").size() == 1 && desk.menu.war().who.size() == 1);
    desk.click("Utilities");
    desk.click("Clear list");
    CHECK(desk.menu.war().who.size() == 1);
    CHECK(desk.click("Confirm?").size() == 1 && desk.menu.war().who.empty());
}

void switches() {
    Desk desk;
    desk.click("Utilities");
    desk.click("Chaos");
    CHECK(desk.has("Factions are ignored"));
    desk.click("Enabled");
    CHECK(desk.menu.world().chaos && !desk.menu.world().still);
    desk.click("Disable AI");
    desk.click("Enabled");
    CHECK(desk.menu.world().still);
    // The same from any page.
    desk.click("Creatures");
    desk.click("Disable all AI");
    CHECK(!desk.menu.world().still && desk.menu.world().chaos);
}

void anything() {
    Desk desk;
    std::mt19937 random(7);
    const auto up_to = [&random](int most) { return static_cast<int>(random() % static_cast<unsigned>(most)); };
    for (int i = 0; i < 60000; ++i) {
        if (!desk.menu.is_open()) {
            desk.menu.open(up_to(2) == 0);
            if (up_to(3) == 0) desk.menu.edit(5, Stood{striker(), {}, {}, 0, Spawning{}});
        }
        desk.hands.width = i % 5000 < 2500 ? 1280.0f : 960.0f;
        if (up_to(3) == 0) {
            desk.hands.x = static_cast<float>(up_to(1400) - 50);
            desk.hands.y = static_cast<float>(up_to(800) - 40);
        }
        if (up_to(4) == 0) desk.hands.left = desk.hands.left_down = true;
        else if (up_to(2) == 0) desk.hands.left = false;
        desk.hands.right_down = up_to(9) == 0;
        desk.hands.wheel = static_cast<float>(up_to(9) == 0 ? up_to(9) - 4 : 0);
        desk.hands.escape = up_to(60) == 0;
        desk.hands.enter = up_to(60) == 0;
        desk.hands.page = up_to(80) == 0 ? up_to(3) - 1 : 0;
        if (up_to(6) == 0) desk.hands.typed = std::string(1, "ab \be"[up_to(5)]);
        for (const Order& order : desk.tick()) {
            const How& how = order.how;
            CHECK(how.scale >= kScaleLeast && how.scale <= kScaleMost && how.count >= 1 && how.count <= kCountMost && how.health >= 0 && how.health <= kHealthMost);
            if (order.what == Do::Put) CHECK(toy_of(order.item.code) && *toy_of(order.item.code) == order.item.toy);
            if (order.what == Do::Give || order.what == Do::Raise) CHECK(static_cast<std::size_t>(order.item.number) < desk.shelf.arms().size());
            if (order.spawns) CHECK(order.spawns->every >= kEveryLeast && order.spawns->every <= kEveryMost && order.spawns->alive >= 1 && order.spawns->alive <= kAliveMost && order.spawns->in_all <= kInAllMost && order.spawns->round <= kRoundMost && order.spawns->near <= kNearMost && order.spawns->at_once <= kCountMost);
            const Warfare& war = desk.menu.war();
            CHECK(war.least >= kWarNearLeast && war.least <= war.most && war.most <= kWarNearMost && war.alive >= 1 && war.alive <= kAliveMost && war.every >= kWarEveryLeast && war.every <= kWarEveryMost && war.who.size() <= kFightersMost);
            for (const Fighter& each : war.who) CHECK(each.toy.lives() && each.weight >= 0 && each.weight <= kWeightMost);
            if (order.what == Do::Load || order.what == Do::Erase || order.what == Do::Copy) CHECK(static_cast<std::size_t>(order.item.number) < desk.shelf.scenes().size());
        }
    }
}

// The player's other games, once the port has mounted one: a category each, and theirs by name.
void games() {
    const auto names = [](const std::vector<Item>& items) {
        std::vector<std::string> all;
        for (const Item& item : items) all.push_back(item.name);
        return all;
    };
    const auto category = [](Desk& desk, Tab tab, const std::string& name) {
        const std::vector<Category>& all = desk.shelf.categories(tab);
        std::size_t at = 0;
        while (at < all.size() && all[at].name != name) ++at;
        return at;
    };
    {
        Desk desk;
        CHECK(category(desk, Tab::Creatures, "By game") == desk.shelf.categories(Tab::Creatures).size());
    }
    const std::size_t own = classes().size();
    set_mounts({{203, "Up Your Arsenal", "D:/rac3", {
        {5002, 500, 1, "crate", "Mounted Crate", false}, {5001, 5821, 2, "enemy", "Mounted Fighter", true},
        {5003, 77, 1, "boss", "Mounted Statue", false}, {5004, 78, 1, "prop", "Mounted Lamp", false},
        {5005, 79, 1, "effect", "Mounted Flash", false}, {5006, 80, 1, "", "", false}}}});
    CHECK(classes().size() == own + 4 && find_class(8496) && find_class(5001) && !find_class(5005) && !find_class(5006));
    CHECK(has_class(5001, 203) && !has_class(5001, 2) && levels_with(5001) == std::vector<int>{203} && source_name(203) == "Up Your Arsenal" && level_name(203).empty());
    const Mount* game = nullptr;
    const Mounted* const known = find_mounted(5001, game);
    CHECK(known && known->own == 5821 && known->own_level == 2 && game->level == 203 && !find_mounted(8496, game));
    const Toy fighter = toy_of_class(5001, 203);
    CHECK(fighter.lives() && !toy_of_class(5003, 203).lives() && toy_of("one5001:203") && !toy_of("one5001:2") && !toy_of("obj5001:203") && !toy_of("scn1:203:0"));

    Desk desk;
    CHECK(names(desk.shelf.items(Tab::Creatures, category(desk, Tab::Creatures, "Up Your Arsenal"))) == (std::vector<std::string>{"Mounted Fighter", "Mounted Statue"}));
    CHECK(names(desk.shelf.items(Tab::Objects, category(desk, Tab::Objects, "Up Your Arsenal"))) == (std::vector<std::string>{"Mounted Crate", "Mounted Lamp"}));
    for (const Tab tab : {Tab::Creatures, Tab::Objects}) {
        const std::vector<Item>& all = desk.shelf.items(tab, category(desk, tab, "Deadlocked"));
        CHECK(all.size() + 2 == desk.shelf.items(tab, 0).size());
        for (const Item& item : all) CHECK(!find_class(item.toy.oclass)->mount);
    }
    const auto in = [&](Tab tab, const char* page, const char* name) {
        const std::vector<std::string> all = names(desk.shelf.items(tab, category(desk, tab, page)));
        return std::find(all.begin(), all.end(), name) != all.end();
    };
    // Among the others of their kind is only who is one like them.
    CHECK(in(Tab::Creatures, "Enemies", "Mounted Fighter") && !in(Tab::Creatures, "Bosses", "Mounted Statue"));
    CHECK(in(Tab::Objects, "Props", "Mounted Lamp") && !in(Tab::Objects, "Crates", "Mounted Crate"));
    const auto found = desk.shelf.find("mounted statue");
    CHECK(found.size() == 1 && found[0].note == "Boss. Up Your Arsenal. Only stands here");
    desk.click("Creatures");
    desk.menu.set_category(category(desk, Tab::Creatures, "Up Your Arsenal"));
    desk.to_tile();
    desk.tick();
    const auto orders = desk.press();
    CHECK(orders.size() == 1 && orders[0].what == Do::Put && orders[0].item.toy == fighter);
    pages();
    anything();
    set_mounts({});
    CHECK(classes().size() == own);
}

}  // namespace

int main() {
    putting();
    pages();
    searching();
    more();
    settings();
    by_pad();
    spawners();
    warfare();
    switches();
    anything();
    games();
    return result("menu_test");
}
