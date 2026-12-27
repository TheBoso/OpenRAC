// The editor's page and the mod's messages, made of the game's own menu elements: the frame of its menus,
// its fonts, boxes, bars and button pictures (gui_frame_build and what is around it in the decomp). The
// game draws them, as it draws its own.
#pragma once

#include <cstdint>
#include <openrac/mod.hpp>
#include <optional>
#include <string>
#include <vector>

#include "editor.hpp"

namespace annihilation {

class Screen {
public:
    explicit Screen(openrac::Mod& mod) : mod_(mod) {}

    // Whether the level has the game's menu functions where they are known.
    bool available() const;
    // After each frame: the page on the screen, or null for none, and a message under it or alone.
    void show(const View* view, const std::string& message);
    // What of the page is at a place of the 4:3 picture, 0 to 1 across and down: a line of the view, with the
    // letter in it, or a button at the foot.
    struct Under {
        int line = -1, column = -1;
        std::optional<Key> button;
    };
    Under under(const View& view, float x, float y) const;
    void play(Sound sound);
    // The hero's health, weapon and bolts, each frame: away while `hidden`.
    void hide_hud(bool hidden);

private:
    struct Functions;

    const Functions* functions() const;
    void build_page(const Functions& gui);
    void build_message(const Functions& gui);
    void write(const Functions& gui, const View& view);
    void write_message(const Functions& gui, const std::string& message);
    void hide_terminal(const Functions& gui, bool hidden);
    // `text` in the element, from its place in the game's memory; nothing when it is there already.
    void set_text(const Functions& gui, std::uint32_t element, int place, const std::string& text);
    void show_element(const Functions& gui, std::uint32_t element, bool shown);
    int width(const Functions& gui, int font, float scale, const std::string& text);
    std::string fit(const Functions& gui, int font, float scale, std::string text, int most);

    openrac::Mod& mod_;
    std::uint32_t loads_ = 0;               // of the level the elements are in
    bool page_ = false, message_ = false;   // whether they are made
    bool hidden_ = false;                   // whether the HUD is
    int first_ = 0;                         // the line at the top of the list
    std::vector<std::string> written_;      // by place
    float pulse_ = 0.0f;
};

}  // namespace annihilation
