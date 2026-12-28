// The in-game editor: its pages, what the buttons do on them and what they show. It knows nothing of
// the game or of drawing (mod.cpp and screen.cpp do), so its tests press its buttons (tests/editor_test.cpp).
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "builder.hpp"
#include "challenge.hpp"
#include "finder.hpp"
#include "library.hpp"
#include "missions.hpp"
#include "scenery.hpp"

namespace annihilation {

enum class Key { Up, Down, Left, Right, Less, More, Choose, Add, Remove, Back };
// The pad: the arrows, L1 and R1 (ten at a time), Cross, Square, Circle and Triangle.

// What the editor asks of the game.
struct EditorHost {
    // Starts the challenge; why not, or "" when it does (the editor then closes).
    std::function<std::string(const Challenge&)> play;
    std::function<bool(const std::string&)> copy;   // to the system's clipboard
    std::function<std::string()> paste;             // from it, "" for none
    // Starts building the challenge's course in the canyon; why not, or "" when it does.
    std::function<std::string(const Challenge&)> build;
    std::function<void(bool)> test;                 // and lets the player try it: from the cursor, or from the start
    std::function<void()> leave;                    // the canyon
    // The names of the arena's own courses, none where they cannot be read; and one of them, to build on.
    std::function<std::vector<std::string>()> originals;
    std::function<Challenge(int)> original;
    // The levels' buildings and the like: null where the levels cannot be read.
    Scenery* scenery = nullptr;
    // The Rangers' missions of a planet: none where the disc cannot be read.
    std::function<const std::vector<Mission>&(int)> missions;
};

struct Line {
    std::string label;
    std::string value;
    bool enabled = true;
    bool friendly = false;              // of the hero's side: in another colour
};

// What is on the screen.
struct View {
    std::string title;
    std::vector<Line> lines;
    int cursor = 0;                     // the line under the cursor
    std::string place;                  // "8 of 94", on a list that is long
    std::string question;               // over the lines, which answer it
    std::string note;                   // under the list: a description, a problem
    std::string left, middle, right;    // what the main buttons do, as at the foot of the game's menus
    std::string hint;                   // what the others do
    // The page of letters: what is written, the letters of the first lines and the column of the cursor.
    std::string written;
    std::vector<std::string> letters;
    int column = 0;
};

// What a press did, for its sound.
enum class Sound { None, Move, Choose, Refuse };

class Editor {
public:
    Editor(Library& library, EditorHost host);

    bool is_open() const { return open_; }
    void open();
    // Open on a challenge of the library, or on a new one.
    void open_on(const Entry& entry);
    void open_new();
    void close();
    void press(Key key);
    // The mouse: the cursor to a line, and to a letter of it; and a click there, which chooses it or steps its
    // value on, or `back`.
    void point(int line, int column);
    void click(bool back);
    // A character typed on the keyboard ('\b' takes one back): only while `typing`.
    void type(char c);
    // Whether letters go into a text: on the page of letters, and on a list that can be searched.
    bool typing() const { return writing() || is_on(Page::Pick); }
    bool writing() const { return is_on(Page::Text); }
    // Whether the player is at the keyboard: the hints name its keys.
    void at_keyboard(bool yes) { keyboard_ = yes; }
    View view();

    // Of the presses since the last call.
    Sound take_sound();

    // While a course is built the editor is its menu, and closed most of the time.
    bool building() const { return building_; }
    Builder& builder() { return builder_; }
    const Challenge& challenge() const { return challenge_; }
    // A line of a page: what it says and what the buttons do on it.
    struct Row {
        std::string label;
        std::string value;
        bool enabled = true;
        std::string note;
        std::function<void()> choose;
        std::function<void(int)> step;
        std::function<void()> remove;
        std::function<void(int)> move;   // moves the row up or down its list
        bool friendly = false;           // of the hero's side
        // For the keyboard, beside the course (studio.hpp): a number that can be typed and what it is now, or
        // words; and whether choosing it is choosing a moby or scenery.
        std::function<void(float)> write = {};
        std::string number = {};
        std::string* text = nullptr;
        int most = 0;
        bool picks = false;              // from the list of them
        bool crew = false;               // one that comes with a dropship
        // Or what there is to choose from, and which it is now.
        std::vector<std::string> options = {};
        int option = 0;
        std::function<void(int)> pick = {};
        bool adds = false;               // the last of them is one more, which is chosen from the list of them
    };
    // The lines about one thing of the course, about what is in hand for none, or about the course itself.
    // They hold until the next call; after what one of them does, did().
    std::vector<Row> about(const Which& which);
    std::vector<Row> about_course();
    // Where the player looks at, for what about_course() brings from near there; the cursor without one.
    void looks_at(const std::optional<Vec>& place) { looks_at_ = place; }
    void did();
    // One that was found: in hand, or in the place of what about() was asked for.
    void take(Search::For what, const Found& found);
    void replace(const Found& found, bool crew = false);
    void take(const SceneryKey& key);
    void replace(const SceneryKey& key);
    Scenery* scenery() const { return host_.scenery; }
    bool save_now() { return !unsaved() || save(); }
    // The canyon is left, however that came: the course is saved, and the page is the challenge's again.
    void stop_building();
    // Another place for the course.
    void set_place(int planet);

    // The music that was chosen last on the page that is open, to be heard.
    const Music* hears() const { return hears_ && is_on(Page::Rules) ? &challenge_.rules.music : nullptr; }

    // Shown under the list until the next press: how the last challenge ended.
    void announce(std::string message) { message_ = std::move(message); }

private:
    enum class Page { Library, Challenge, Rules, Rounds, Round, Group, Pick, Text, Confirm, Build, Things, Thing, Missions };

    struct Place {
        Page page;
        int cursor = 0;
    };

    bool is_on(Page page) const { return open_ && !stack_.empty() && stack_.back().page == page; }

    std::vector<Row> rows();
    std::vector<Row> library_rows();
    std::vector<Row> challenge_rows();
    std::vector<Row> rules_rows();
    std::vector<Row> rounds_rows();
    std::vector<Row> round_rows();
    std::vector<Row> group_rows();
    void add_ship(std::vector<Row>& list);
    void add_crew();
    void take_crew(int index);
    std::vector<Row> pick_rows();
    std::vector<Row> text_rows();
    std::vector<Row> confirm_rows();
    std::vector<Row> build_rows();
    std::vector<Row> things_rows();
    std::vector<Row> thing_rows();
    std::vector<Row> missions_rows();
    std::vector<Row> objective_rows();
    void add_coming(std::vector<Row>& list);
    std::vector<Row> course_rules_rows();
    void next_place(int by);
    Row music_row();
    std::string title();

    void go(Page page, int cursor = 0) { stack_.push_back({page, cursor}); }
    void back();
    bool save();
    void edit(const Challenge& challenge, const std::filesystem::path& path);
    void write_text(std::string* text, int most, std::string name);
    void ask(std::string question, std::function<void()> yes);
    void pick(int oclass, int level, int look = 0);
    void open_list();
    const std::vector<Found>& found();
    void add();
    void add_group(bool ally);
    void add_groups(std::vector<Row>& list, bool ally);
    Round& round() { return challenge_.rounds[static_cast<std::size_t>(round_)]; }
    // ---- a course (editor_course.cpp)
    void show_thing(const Which& which);
    void put_in(Thing thing);
    void begin_thing(const Which& which, Thing thing);
    static Thing somebody(bool ally);
    void commit_thing();
    void picked();
    void next_scenery(int by);
    void add_residents(std::vector<Row>& list);
    void next_planet(int by);
    bool unsaved() const { return changed_ || (challenge_.course && builder_.changes() != saved_); }
    // Of the side the page is about.
    std::vector<Group>& side() { return ally_ ? round().allies : round().groups; }
    Group& ship() { return !on_thing_ ? side()[static_cast<std::size_t>(group_)] : thing_.what == Thing::What::Placed ? thing_.placed.group : object_; }
    Group& group() { return in_crew_ && crew_ < static_cast<int>(ship().crew.size()) ? ship().crew[static_cast<std::size_t>(crew_)] : ship(); }
    int most(const Group& group);

    Library& library_;
    EditorHost host_;
    bool open_ = false;
    bool keyboard_ = false;
    std::vector<Place> stack_;
    std::string message_;
    Sound sound_ = Sound::None;

    Challenge challenge_;
    std::filesystem::path path_;
    bool changed_ = false;
    int round_ = 0;
    int group_ = 0;
    bool ally_ = false;         // whether group_ is one of the round's allies
    bool in_crew_ = false;      // the lines are about one kind of a dropship's crew,
    int crew_ = 0;              // which is this one
    Search search_;             // the list to choose from,
    std::optional<Search> searched_;    // and what found_ answers
    std::vector<Found> found_;
    // A course: what builds on it, how often it was changed when it was saved last, and the thing the page
    // is about, which is in hand when it is none of the course's.
    Builder builder_;
    unsigned saved_ = 0;
    bool building_ = false;
    std::optional<Vec> looks_at_;
    bool on_thing_ = false;
    bool beside_ = false;       // its lines are for about(), not for a page
    bool new_thing_ = false;    // it goes to the cursor once it is chosen
    Which which_;
    Thing thing_;
    Group object_;              // an object, as it is chosen from the list
    bool hears_ = false;
    int original_ = 0;      // of the arena's own courses, the one to copy
    int missions_of_ = 0;   // which of the planets that have some
    std::string* text_ = nullptr;
    int text_most_ = 0;
    std::string text_name_;
    int column_ = 0;            // the letter chosen on a row of them
    std::string question_;
    std::function<void()> yes_;
};

}  // namespace annihilation
