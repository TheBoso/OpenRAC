// Building a course with the mouse and the keyboard: a list of what is on it, all there is to put down, the
// ways of what is chosen, and handles to move it by, as the editors of game engines have them. It knows
// nothing of the game (mod.cpp gives it the mouse and the eye, painter.cpp paints it), so its tests click
// on it (tests/studio_test.cpp).
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "canvas.hpp"
#include "editor.hpp"
#include "geometry.hpp"

namespace annihilation {

// The mouse and the keyboard for a tick.
struct Hands {
    float width = 1280;                          // of the picture, which is kScreenHigh high
    float x = -1, y = -1;                        // the pointer on it
    bool left = false, middle = false, right = false;
    bool left_down = false, middle_down = false, right_down = false;  // since the last tick
    float dx = 0, dy = 0, wheel = 0;
    const std::uint8_t* keys = nullptr;          // openrac_input's
    std::string typed;                           // letters, and '\b'
};

// Something of the course, and the room it takes; nothing of it for the ground of a planet, all in one.
struct Solid {
    Which which;
    Box box;
    const Shape* shape = nullptr;                // of scenery: it is hit where it is, not where its block is
    Vec at;                                      // the middle of its foot
    float scale = 1;
};
Solid solid_of(const Which& which, const Piece& piece, const Shape& shape);

// Where the eye is to go.
struct Steer {
    float turn = 0, tilt = 0;                    // radians
    Vec move;
    std::optional<Vec> go_to;                    // by itself, until it is moved
    bool holds_mouse = false;                    // it turns the eye: the pointer stays where it is
};

struct StudioHost {
    Measure measure;
    std::function<void(bool)> test;              // Editor's
    std::function<void()> leave;
};

class Studio {
public:
    Studio(Editor& editor, StudioHost host) : editor_(editor), host_(std::move(host)) {}

    void begin();
    // Each tick, with what is on the course as it stands there.
    void tick(const Hands& hands, const Eye& eye, const std::vector<Solid>& solids);
    // The same to look at while the pad has the course.
    void show(float width, const Eye& eye, const std::vector<Solid>& solids);
    // What was said of the last thing done.
    void say(const std::string& note);

    const Canvas& canvas() const { return canvas_; }
    const Steer& steer() const { return steer_; }
    // Whether what is in hand is to be seen where the pointer is.
    bool placing() const { return placing_ && in_view_; }
    // Whether Escape had nothing to put an end to here, once.
    bool take_escape() { return std::exchange(escaped_, false); }
    bool typing() const { return field_.on != Field::On::Nothing; }
    // Where the player begins when they try it from here.
    Spot here() const;
    // The room for the course between the panels: left, top, width, height.
    void view_area(float (&area)[4]) const;

private:
    enum class Doing { Nothing, Press, Move, Axis, Ring, Area, Paint, Look, Pan, Scrub, Tile, ListBar, WaysBar, TilesBar };
    enum class Tab { Pieces, Areas, Scenery, Enemies, Allies, Objects };
    // A text that is being typed.
    struct Field {
        enum class On { Nothing, Row, Search };
        On on = On::Nothing;
        std::string label;       // of the row
        std::string text;
        int most = 0;
        bool number = false;
        bool whole = false;      // all of it is chosen: the first letter takes its place
    };
    struct Popup {
        bool open = false;
        float x = 0, y = 0, w = 0;
        std::vector<std::string> lines;
        int now = 0, first = 0;
        std::function<void(int)> choose;
    };
    struct Start {
        Which which;
        Spot spot;
    };
    using Row = Editor::Row;

    Builder& builder() const { return editor_.builder(); }
    void take_hands(const Hands& hands, const Eye& eye, const std::vector<Solid>& solids);
    bool held(int key) const { return hands_.keys && (hands_.keys[key] & 1) != 0; }
    bool pressed(int key) const { return hands_.keys && (hands_.keys[key] & 2) != 0; }
    bool ctrl() const;
    bool shift() const;
    bool alt() const;
    bool over(float x, float y, float w, float h) const;
    bool click(float x, float y, float w, float h);

    // ---- the course (studio.cpp)
    void keys();
    void type();
    void shortcuts();
    void fly();
    bool escape();
    void in_view();
    void place_hand();
    void press_view();
    void drag();
    void drag_one(const Ray& ray);
    void drop();
    void begin_move();
    void move_by(const Vec& by);
    void nudge(int side, int ahead, int up);
    void put_in_hand();
    // From far enough to see all of what is in hand; never nearer.
    void step_back();
    void stop_placing();
    void look_at_chosen();
    // What is chosen, all of it as it stands together, to where the camera is.
    void bring_to_eye();
    void duplicate();
    void copy();
    void paste();
    void choose(const Which& which, bool also);
    // All of these, the last of them the one the rest goes by; `also` with those that are chosen.
    void choose_all(const std::vector<Which>& list, bool also);
    std::optional<Which> thing_at(const Ray& ray) const;
    // Of what was there as the tick began: whether it still is, and is a floor.
    bool carries(const Solid& solid) const { return !solid.which || (builder().has(solid.which) && (solid.shape || builder().at(solid.which).floor())); }
    Box room_of(const Which& which) const;
    // The place on the course at the pointer, for something to stand there or for a floor.
    std::optional<Vec> spot_at(const Ray& ray, bool floor, bool but_chosen) const;
    float snapped(float value, float step) const;
    // Kept to where a course may be.
    float limited(float value, int axis) const;
    Spot moved(const Thing& thing, Spot spot, const Vec& by) const;
    float handle_length(const Vec& at) const;
    int handle_at(const Vec& at) const;
    // Where a thing's handles are: at its place, but over the lava of a tower that rises out of it.
    Vec handles_of(const Which& which) const;
    // Whether the mouse moves it at its own height, and not from floor to floor.
    bool slides(const Which& which) const;
    void draw_stops(const Placed& ship);
    void draw_course();
    void draw_box(const Box& box, float thick, std::uint32_t colour);
    void draw_circle(const Vec& middle, float radius, float thick, std::uint32_t colour);
    void draw_grid(const Vec& middle);
    void draw_handles();

    // ---- the panels (studio_panels.cpp)
    float list_wide() const;
    float ways_wide() const;
    float things_high() const;
    void draw_panels();
    void draw_bar();
    void draw_list();
    void draw_ways();
    Thing asked_about();
    void ask_which(bool crew);
    void draw_row(const Row& row, float x, float y, float w);
    void draw_things();
    void draw_foot();
    void draw_popup();
    void draw_help();
    void draw_pointer();
    void draw_icon(const Thing& thing, float x, float y, float size);
    void panel(float x, float y, float w, float h, const std::string& title);
    bool button(const std::string& label, float x, float y, float w, bool enabled, const std::string& tip, bool strong = false);
    int stepper(const std::string& label, const std::string& value, float x, float y, float label_w, float w, const std::string& tip);
    void scroll_bar(float x, float y, float h, int count, int visible, int& first, Doing doing);
    std::string fit(const std::string& text, float size, float most, bool bold = false) const;
    float width_of(const std::string& text, float size, bool bold = false) const { return host_.measure(text, size, bold); }
    void open_popup(float x, float y, float w, std::vector<std::string> lines, int now, std::function<void(int)> choose);
    void use_popup();
    std::vector<Row> rows();
    void use_row(const std::string& label, const std::function<void(const Row&)>& use);
    void begin_field(const Row& row);
    void end_field(bool keep);
    void take_piece(int tile);
    void take_found(const Found& found);
    void take_scenery(const SceneryKey& key);
    void draw_scenery(float x, float y, float w, float h, bool here);
    void draw_around(float x, float y, float w, const Piece& area);
    void add_beside(const Piece& area, int right, int ahead, std::vector<Thing>& to) const;
    bool has_beside(const Piece& area, int right, int ahead) const;
    void draw_search(float x, float y, float w, const char* empty, const char* tip);
    bool draw_filter(float x, float y, float w, const std::string& value, const std::string& tip);
    const std::vector<Found>& found();
    Search::For looked_for() const { return tab_ == Tab::Allies ? Search::For::Allies : tab_ == Tab::Objects ? Search::For::Objects : Search::For::Enemies; }

    Editor& editor_;
    StudioHost host_;
    Canvas canvas_;
    Steer steer_;
    Hands hands_;
    Eye eye_;
    std::vector<Solid> solids_;
    bool by_pad_ = false;

    Doing doing_ = Doing::Nothing;
    bool in_view_ = false;           // the pointer is over the course
    std::optional<Which> hovered_;
    float from_x_ = 0, from_y_ = 0;  // where a button went down,
    float gone_ = 0;                 // and how far it went since
    std::vector<Start> starts_;      // what is being moved, and where it was: the first is the one held
    Vec grip_;                       // from its place to where it is held
    Vec pivot_;                      // where the handle or the hand had it
    float grip_at_ = 0;              // along an axis, or round
    int axis_ = -1;
    bool new_choice_ = false;        // the press chose it: its release does not again
    float level_ = 0;                // how high new floors are
    bool placing_ = false;
    std::vector<Thing> copied_;
    bool escaped_ = false;
    bool fresh_ = false;             // building has just begun

    bool panels_ = true;
    bool things_ = true;             // what there is to put down is open, and not its title alone
    bool help_ = false;
    std::string tip_;                // of what the pointer is on
    std::string note_;
    int note_ticks_ = 0;
    int idle_ = 0;                   // ticks since the mouse moved
    int list_first_ = 0;
    bool shut_[5] = {};              // the parts of the list
    Which list_shows_;               // the choice it has been brought to
    Which anchor_;                   // what was clicked last: Shift chooses from there
    int ways_first_ = 0;
    Tab tab_ = Tab::Pieces;
    Search search_;
    std::optional<Search> searched_;
    std::vector<Found> found_;
    int tiles_first_ = 0;
    int planet_ = 0;                 // whose scenery is shown, 0 before the first time
    int sizes_ = 0;                  // and which of it
    bool replacing_ = false;         // the next one chosen takes the place of what is chosen,
    bool replaces_crew_ = false;     // or of one of its crew
    Field field_;
    std::string scrubbed_;           // the row whose number is dragged
    float scrub_ = 0;
    Popup popup_;
};

}  // namespace annihilation
