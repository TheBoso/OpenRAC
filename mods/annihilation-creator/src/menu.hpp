// The custom challenges in Annihilation Nation's own Challenges menu (Up Your Arsenal PAL, level 7).
//
// The arena's terminal draws a list of the game's 31 challenges, five lines at a time, and counts the
// lines the cursor may reach (arena_menu_input). This raises that count and writes the lines past the
// game's own: "Create a challenge", then the player's, then the examples. The addresses' names are the
// decomp's.
#pragma once

#include <cstdint>
#include <functional>
#include <openrac/mod.hpp>
#include <optional>
#include <string>
#include <vector>

#include "library.hpp"

namespace annihilation {

class Menu {
public:
    struct Ask {
        enum Kind { Create, Play } kind = Create;
        Entry entry;    // of Play
    };

    // `wins` tells how many times a challenge has been won.
    Menu(openrac::Mod& mod, Library& library, std::function<int(const Challenge&)> wins)
        : mod_(mod), library_(library), wins_(std::move(wins)) {}

    // Whether the arena's Challenges menu is up.
    bool open() const;
    // After each frame.
    void tick();
    // The folder has changed: the lines are read again.
    void reload() { loaded_ = false; }
    // The buttons just pressed, while the menu is up and has the pad; gives those that are ours.
    std::uint32_t press(std::uint32_t pressed);
    // What the player chose of ours, once.
    std::optional<Ask> take_ask();
    // The challenge of ours under the cursor, for the editor; null when it is on another line.
    const Entry* challenge() const;
    // A message in the description's place, "" for none.
    void say(std::string message) { message_ = std::move(message); }
    // What the description says of the editor's button, "R3 or F6"; empty for none.
    void set_edit_button(std::string name) { edit_button_ = std::move(name); }

private:
    int selected() const;   // the line of ours under the cursor, 0 the first, -1 none
    int games_own() const;  // how many lines the game has
    void load();
    bool write_lines();     // whether there was anything new to write
    void move_to(int line);
    void set_text(std::uint32_t element, int place, const std::string& text);

    openrac::Mod& mod_;
    Library& library_;
    std::function<int(const Challenge&)> wins_;
    bool loaded_ = false;
    std::vector<Entry> entries_;        // the lines after the first
    std::string edit_button_;
    std::string message_, said_;
    int drawn_cursor_ = -1, drawn_scroll_ = -1;
    std::optional<Ask> ask_;
};

}  // namespace annihilation
