// The spawn menu: pages of tiles to put in with a click or by dragging them there, a tree of kinds and planets, a
// search over all of it, and to the right how new ones are to be and what the world does. What the player asks of it
// comes out as orders. No game in here: it is made anew each tick, on a slate.
#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "letters.hpp"
#include "rogue.hpp"
#include "shelf.hpp"
#include "slate.hpp"
#include "war.hpp"

namespace sandbox {

// What the player's hands do this tick, whether at the mouse and keyboard or at the pad.
struct Hands {
    float width = 1280;                 // of the picture, beside a height of 720
    float x = 640, y = 360;             // the pointer
    bool left = false, right = false;   // held
    bool left_down = false, right_down = false;
    float wheel = 0;
    std::string typed;                  // '\b' for the last letter
    bool enter = false, escape = false;
    bool shift = false, ctrl = false;
    int step_x = 0, step_y = 0;         // to the next thing that way
    int page = 0;                       // to the next tab
};

struct Order {
    enum class Do { Put, Give, Raise, Travel, Undo, RemoveLives, RemovePieces, RemoveAll, Heal, Bolts, Arms, Save, Load, Erase, Copy, Paste, Favourites, Hero, Respawn, Unspawn, War, Rogue, RogueSeed, Run };
    Do what;
    Item item;
    How how;
    std::optional<Spawning> spawns;     // of Put: a spawner of it. Of Respawn: how it is from now on
    bool pointed = false;               // put where the pointer is, not where the player looks
    int number = 0;                     // of Respawn and Unspawn: which
};

enum class Noise { None, Move, Choose, Back };

struct WorldWishes {
    bool unhurt = false, ammo = false;
    bool still = false;                 // nobody thinks
    bool chaos = false;                 // everybody fights everybody
    int slow = 0;                       // 0 as it is, then half as fast, a quarter, an eighth
};

// What the menu has to know of the game.
struct Facts {
    int level = 0;
    std::size_t things = 0;
    int hero = 0;                         // who the player is
    std::function<int(const Arm&)> has;   // a weapon's level, 0 for one the hero does not have
    int fighters = 0;                     // of Warfare: how many are there
    bool cramped = false;                 // and that nobody finds a place so far from the hero
};

// Lines at the pointer, for what can be done with one thing. The menu's, and the hand's (hand.cpp).
class Lines {
public:
    struct Line {
        std::string text;
        std::function<void()> take;
        bool stays = false;             // the lines, once it is chosen
    };
    void open(float x, float y, std::string title, std::vector<Line> lines) {
        x_ = x;
        y_ = y;
        title_ = std::move(title);
        lines_ = std::move(lines);
        fresh_ = true;
    }
    void close() { lines_.clear(); }
    bool on() const { return !lines_.empty(); }
    // Whether one was chosen or they were left. The places that can be pointed at are added to `zones`.
    struct Zone {
        float x, y, w, h;
    };
    Noise tick(const Hands& hands, const Letters& letters, Slate& slate, std::vector<Zone>& zones);

private:
    float x_ = 0, y_ = 0;
    std::string title_;
    std::vector<Line> lines_;
    bool fresh_ = false;
};

// A panel as the game's own are: clear orange, with a corner off, in a line of light.
void draw_panel(Slate& slate, float x, float y, float w, float h, float strong = 1.0f);

class SpawnMenu {
public:
    SpawnMenu(Shelf& shelf, const Letters& letters) : shelf_(shelf), letters_(letters) {}

    void open(bool search);
    void close();
    bool is_open() const { return open_; }
    bool typing() const { return open_ && typing_; }
    const Item* dragging() const { return open_ && dragging_ ? &held_ : nullptr; }

    // The settings of a spawner that is there, to change it by.
    void edit(int number, const Stood& spawner);
    std::optional<int> editing() const { return edit_ ? std::optional<int>(edit_number_) : std::nullopt; }

    void tick(const Hands& hands, const Facts& facts, Slate& slate);
    std::vector<Order> take_orders() { return std::exchange(orders_, {}); }
    Noise take_noise() { return std::exchange(noise_, Noise::None); }
    // Where the pointer goes for the pad's next step that way, from the last tick's places.
    std::pair<float, float> next(float x, float y, int step_x, int step_y);

    // As the next one of it is to be.
    How how(const Item& item) const;
    WorldWishes& world() { return world_; }
    // The record of Roguelike Mode, with how the next run is to be: Order::Do::Rogue says that this has changed.
    const rogue::Profile& rogue() const { return rogue_; }
    void set_rogue(rogue::Profile profile) { rogue_ = std::move(profile); }
    // Order::Do::War says that it has changed.
    const Warfare& war() const { return war_; }
    void set_war(Warfare war) { war_ = std::move(war); }
    void stop_war() { war_.on = false; }
    Tab tab() const { return tab_; }
    void set_tab(Tab tab);
    void set_category(std::size_t category);
    std::size_t category_now() const { return category(); }
    void show_hints(bool pad, std::string menu_key, std::string undo_key) {
        pad_ = pad;
        menu_key_ = std::move(menu_key);
        undo_key_ = std::move(undo_key);
    }

private:
    using Zone = Lines::Zone;
    std::size_t category() const;
    bool over(float x, float y, float w, float h) const;
    bool hot(float x, float y, float w, float h);   // can be pointed at, and is
    void order(Order::Do what, Item item = {}, int number = 0);
    void order_edit();
    void text_box(float x, float y, float w);
    void draw_tabs();
    void draw_side(float x, float y, float w, float h);
    void draw_grid(float x, float y, float w, float h);
    void draw_tile(const Item& item, float x, float y, float w, float h);
    void draw_settings(float x, float y, float w, float h);
    void draw_sliders(float x, float& y, float w, How& how, bool& usual, const Item& item, bool spawner);
    void draw_world(float x, float& y, float w);
    void draw_spawner(float x, float& y, float w, Spawning& spawns);
    void draw_war(float x, float& y, float w);
    void draw_fighters(float x, float y, float w, float h);
    void draw_switch(float x, float y, float w, Tool which);
    void draw_stocks(float x, float y, float w);
    // Roguelike Mode's page (roguepage.cpp).
    void draw_rogue(float x, float y, float w, float h);
    void draw_new_run(float x, float y, float w, float h);
    void draw_challenges(float x, float y, float w, float h);
    void draw_logbook(float x, float y, float w, float h);
    void draw_record(float x, float y, float w, float h);
    void line_of(float x, float y, float w, float size, std::uint32_t colour, const std::string& text);   // smaller where it does not fit
    void draw_factions(float x, float& y, float w, How& how, bool& usual, const Toy& toy);
    // Whether it was pressed a second time, for what cannot be undone.
    bool sure_button(const char* id, float x, float y, float w, const std::string& text);
    std::optional<Tool> tool() const { return shelf_.tool(tab_, category()); }
    bool spawner_page() const { return tool() == Tool::Spawner; }
    bool war_page() const { return tool() == Tool::Warfare; }
    Shelf::For finds_for() const { return spawner_page() ? Shelf::For::Spawner : war_page() ? Shelf::For::Warfare : Shelf::For::Player; }
    // What is on the page to choose from, none for Warfare's own list.
    std::optional<Stock> stock() const;
    void enlist(const Toy& toy, std::optional<Side> side = std::nullopt);
    void toggle_fighter(const Item& item);
    void draw_tip(const Item& item);
    void take_item(const Item& item, bool pointed);
    void ask_item(const Item& item);
    float scroll_bar(const char* id, float x, float y, float h, float whole, float& to, float& at);
    void heading(float x, float& y, float w, const char* text);
    bool button(float x, float y, float w, const std::string& text, bool on = false);
    bool tick_box(float x, float& y, float w, const char* text, bool& value);
    bool slider(const char* id, float x, float& y, float w, const char* text, const std::string& shown, float& part);

    Shelf& shelf_;
    const Letters& letters_;
    bool open_ = false, typing_ = false, pad_ = false;
    std::string menu_key_ = "Q", undo_key_ = "Z";
    Tab tab_ = Tab::Creatures;
    std::map<Tab, std::size_t> category_;
    std::string wanted_, searched_;
    Shelf::For searched_for_ = Shelf::For::Player;
    std::vector<Item> found_;
    struct Roll {
        float to = 0, at = 0;
    };
    std::map<std::string, Roll> rolls_;
    How how_;
    bool usual_ = true;              // whose side they are on is as the game has it
    Spawning spawns_;
    std::optional<Stood> edit_;      // the spawner that is being changed
    int edit_number_ = 0;
    WorldWishes world_;
    Warfare war_;
    rogue::Profile rogue_;
    int rogue_page_ = 0;
    std::map<Tool, int> stock_;      // -1: Warfare's own list
    std::vector<Order> orders_;
    Noise noise_ = Noise::None;
    Lines lines_;
    Item held_;                      // pressed on, or in hand
    bool pressed_ = false, dragging_ = false;
    float pressed_x_ = 0, pressed_y_ = 0;
    std::string grip_;               // the slider or bar that is held
    float grip_from_ = 0;
    std::string pointed_;            // the tile, and for how long
    int pointed_ticks_ = 0;
    std::string sure_of_;            // what waits for a second press, and for how many ticks
    int sure_ = 0;
    int blink_ = 0;
    std::vector<Zone> zones_;
    Zone grid_{};
    float row_ = 1;
    // Of this tick.
    const Hands* hands_ = nullptr;
    const Facts* facts_ = nullptr;
    Slate* slate_ = nullptr;
};

}  // namespace sandbox
