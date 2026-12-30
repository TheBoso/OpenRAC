// What a run of Roguelike Mode looks like: its clock and threat, what the player has, the bars and numbers over those who
// fight, the prices of what stands about, and the pages that are put to the player. No game in here: roguerun.cpp says
// what there is, and it is made anew each tick, on a slate.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "geometry.hpp"
#include "letters.hpp"
#include "rogue.hpp"
#include "slate.hpp"
#include "spawnmenu.hpp"

namespace sandbox::rogue {

// One of a few to choose from.
struct Card {
    std::string icon, name, kind, text;
    std::uint32_t colour = 0xFFFFFFFF;
};

struct RunView {
    const Run* run = nullptr;
    std::string planet;
    // The planet's title, over all of the picture until it is ready, and how much of it is still there.
    float title = 0;
    bool waits = false;                    // it is not ready yet
    std::string objective, detail;
    float charge = -1;                     // from 0 to 1, below 0 for none
    bool outside = false;                  // of the teleporter's circle

    struct Boss {
        std::string name;
        float part = 1;
        std::uint32_t colour = 0;          // of an elite's
    };
    std::vector<Boss> bosses;

    float hurt = 0;                        // how much of the picture's red is there
    std::string gadget_key;                // what the gadget is used with

    // In the level.
    struct Bar {
        annihilation::Vec at;
        float part = 1;
        std::string name;
        std::uint32_t colour = 0;
    };
    struct Number {
        annihilation::Vec at;
        std::string text;
        std::uint32_t colour = 0xFFFFFFFF;
        float age = 0;                     // from 0 to 1
        float size = 1;
    };
    struct Label {
        annihilation::Vec at;
        std::string name, price;
        std::uint32_t colour = 0xFFFFFFFF;
        float away = 0;
        bool always = false;               // at the picture's side when it is behind
        bool can = true;                   // be paid for
    };
    std::vector<Bar> bars;
    std::vector<Number> numbers;
    std::vector<Label> labels;
    // Something is about to come down there: the ground it will hit, and how near that is, from 0 to 1.
    struct Mark {
        annihilation::Vec at, from;
        float round = 1, part = 0;
    };
    std::vector<Mark> marks;
    annihilation::Vec circle;              // the ground the teleporter charges from
    float circle_round = 0;                // 0 for none

    struct Toast {
        std::string icon, name, text;
        std::uint32_t colour = 0xFFFFFFFF;
        float age = 0, left = 1;           // seconds
    };
    std::vector<Toast> toasts;

    std::string prompt;                    // what the button does now
    bool prompt_can = true;

    std::string choice;                    // the title of what is to be chosen, "" for nothing
    std::vector<Card> cards;
    bool can_skip = false;

    bool over = false;                     // the summary
    bool won = false;
    std::string ended;
    std::vector<std::string> unlocked;     // in this run
    float over_for = 0;                    // seconds
};

class RunScreen {
public:
    explicit RunScreen(const Letters& letters) : letters_(letters) {}

    struct Answer {
        int card = -1;
        bool skip = false, abandon = false, leave = false, close = false;
    };
    // `sheet`: the page of all that the player has.
    Answer tick(const Hands& hands, bool pad, const annihilation::Eye& eye, const RunView& view, bool sheet, Slate& slate);
    // Where the button is drawn, before the prompt's words, none while there is no prompt.
    struct Button {
        float x = 0, y = 0, high = 0;
    };
    const Button& button() const { return button_; }
    // Where the pointer goes for the pad's next step that way.
    std::pair<float, float> next(float x, float y, int step_x, int step_y) const;
    Noise take_noise() { return std::exchange(noise_, Noise::None); }

private:
    bool hot(float x, float y, float w, float h);
    bool button(float x, float y, float w, const std::string& text, bool on = false);
    void centred(float middle, float y, float size, Face face, std::uint32_t colour, const std::string& text);
    void right(float edge, float y, float size, Face face, std::uint32_t colour, const std::string& text);
    float words(float x, float y, float w, float size, std::uint32_t colour, const std::string& text, int most);   // on lines: where the next begins
    void world(const annihilation::Eye& eye, const RunView& view);
    void marks(const annihilation::Eye& eye, const RunView& view);
    void corner(const RunView& view);
    void foot(const RunView& view, bool pad);
    void bosses(const RunView& view);
    void toasts(const RunView& view);
    void title(const RunView& view);
    void choice(const RunView& view, Answer& answer);
    void sheet(const RunView& view, Answer& answer);
    void over(const RunView& view, Answer& answer);
    void items(const Run& run, float x, float y, float w, float size, int rows, bool tips);

    const Letters& letters_;
    Noise noise_ = Noise::None;
    Button button_;
    int sure_ = 0;
    std::vector<Lines::Zone> zones_;
    const Hands* hands_ = nullptr;
    Slate* slate_ = nullptr;
};

}  // namespace sandbox::rogue
