// The editor, by its buttons: a challenge made, changed, exported, imported, played and deleted, and
// random presses, which must never leave it without a page or make something it cannot read back.
#include "editor.hpp"

#include <algorithm>
#include <fstream>
#include <random>

#include "catalogue.hpp"
#include "check.hpp"

using namespace annihilation;
namespace fs = std::filesystem;

namespace {

struct Desk {
    fs::path folder;
    Library library;
    std::string clipboard;
    std::string refusal;
    std::vector<Challenge> played;
    Editor editor;

    explicit Desk(const char* name)
        : folder(fs::temp_directory_path() / "annihilation-creator-test" / name),
          library((fs::remove_all(folder), folder)),
          editor(library, EditorHost{
                              [this](const Challenge& challenge) {
                                  if (refusal.empty()) played.push_back(challenge);
                                  return refusal;
                              },
                              [this](const std::string& text) {
                                  clipboard = text;
                                  return true;
                              },
                              [this] { return clipboard; },
                          }) {
        editor.open();
    }

    // The line under the cursor.
    Line line() {
        const View view = editor.view();
        return view.lines.empty() ? Line{} : view.lines[static_cast<std::size_t>(view.cursor)];
    }

    // Puts the cursor on the line with this label; false when the page has none.
    bool find(const std::string& label) {
        const std::size_t count = editor.view().lines.size();
        for (std::size_t i = 0; i < count; ++i) {
            if (line().label == label) return true;
            editor.press(Key::Down);
        }
        return line().label == label;
    }

    bool choose(const std::string& label) {
        if (!find(label)) return false;
        editor.press(Key::Choose);
        return true;
    }
};

void a_challenge_from_nothing() {
    Desk desk("new");
    Editor& editor = desk.editor;
    CHECK(editor.view().title == "Annihilation Creator");
    editor.press(Key::Add);
    CHECK(editor.view().title == "New challenge");

    // Its name, typed.
    CHECK(desk.choose("Name"));
    CHECK(editor.typing());
    for (int i = 0; i < 40; ++i) editor.type('\b');
    for (char c : std::string("Big One")) editor.type(c);
    editor.type('\n');
    editor.press(Key::Back);
    CHECK(!editor.typing() && editor.view().title == "Big One");

    // Its second round, a copy of the first, with four more of something else.
    CHECK(desk.choose("Rounds"));
    editor.press(Key::Add);
    CHECK(editor.view().lines.size() == 2 && editor.view().cursor == 1);
    editor.press(Key::Choose);
    CHECK(editor.view().title == "Round 2");
    CHECK(desk.choose("Add an enemy"));
    CHECK(editor.view().title == "Choose an enemy" && editor.view().place == "8 of " + std::to_string(enemies().size()));  // on the one that is there
    CHECK(desk.choose("Mecha-Tyhrranoid"));
    CHECK(editor.view().title == "Round 2: enemy");
    // A look goes with its enemy: round the list and back to the game's own, and gone with another enemy.
    CHECK(desk.find("Look") && desk.line().value == "As the game has it");
    editor.press(Key::Left);
    CHECK(desk.line().value == "Robot");
    editor.press(Key::Right);
    CHECK(desk.line().value == "As the game has it");
    editor.press(Key::Right);
    editor.press(Key::Right);
    CHECK(desk.line().value == "Green");
    editor.press(Key::Back);
    CHECK(desk.find("Green Mecha-Tyhrranoid"));
    editor.press(Key::Choose);
    CHECK(desk.choose("Enemy"));
    CHECK(desk.choose("Ninjabot"));
    CHECK(editor.view().title == "Round 2: enemy" && !desk.find("Look"));
    CHECK(desk.find("How many"));
    for (int i = 0; i < 3; ++i) editor.press(Key::Right);
    CHECK(desk.line().value == "4");
    editor.press(Key::More);
    editor.press(Key::More);
    editor.press(Key::More);
    editor.press(Key::More);
    CHECK(desk.line().value == std::to_string(kCountMax));
    // The Ninjabot's own health is there to begin with: from it by steps, back to it by choosing.
    CHECK(desk.find("Health") && desk.line().value == "20");
    editor.press(Key::Right);
    CHECK(desk.line().value == "25");
    editor.press(Key::More);
    CHECK(desk.line().value == "75");
    editor.press(Key::Choose);
    CHECK(desk.line().value == "20");
    editor.press(Key::Less);
    editor.press(Key::Less);
    CHECK(desk.line().value == "1");
    CHECK(desk.find("Damage") && desk.line().value == "x1.00");
    editor.press(Key::Right);
    CHECK(desk.line().value == "x1.25");
    editor.press(Key::Less);
    CHECK(desk.line().value == "None");
    editor.press(Key::Right);
    CHECK(desk.line().value == "x0.25");
    editor.press(Key::More);
    CHECK(desk.line().value == "x3.50");
    editor.press(Key::Left);
    CHECK(desk.line().value == "x3.00");
    for (int i = 0; i < 4; ++i) editor.press(Key::More);
    CHECK(desk.line().value == "x20.00");
    editor.press(Key::Choose);
    CHECK(desk.line().value == "x1.00");
    CHECK(desk.find("Size"));
    editor.press(Key::Right);
    CHECK(desk.line().value == "x1.05");
    editor.press(Key::Back);
    CHECK(desk.find("Middle"));
    editor.press(Key::Left);
    CHECK(desk.line().value == "Gun turret");
    editor.press(Key::Back);
    editor.press(Key::Less);  // round 2 comes first
    CHECK(editor.view().cursor == 0 && editor.view().lines[0].value == "44 enemies");
    editor.press(Key::Back);

    CHECK(desk.choose("Rules"));
    CHECK(desk.find("Time limit"));
    editor.press(Key::More);
    editor.press(Key::Right);
    CHECK(desk.line().value == "1:10");
    CHECK(desk.find("Weapon"));
    editor.press(Key::Right);
    CHECK(desk.line().value == "Wrench");
    CHECK(desk.choose("Weapon roulette"));
    CHECK(desk.find("Weapon") && !desk.line().enabled);
    CHECK(desk.find("Hero") && desk.line().value == "Ratchet");
    editor.press(Key::Right);
    CHECK(desk.line().value == "Clank");
    CHECK(desk.find("Machine gun turret") && !desk.line().enabled && desk.line().value == "Ratchet only");
    CHECK(desk.find("Hero"));
    editor.press(Key::Left);
    editor.press(Key::Left);
    CHECK(desk.line().value == "None (watch)");
    CHECK(desk.find("No damage") && !desk.line().enabled && desk.line().value == "No hero");
    CHECK(desk.find("Hero"));
    editor.press(Key::Right);
    CHECK(desk.line().value == "Ratchet");
    editor.press(Key::Back);

    // Out of the page saves it; it is there when the list is read again.
    editor.press(Key::Back);
    CHECK(fs::exists(desk.folder / "ann-big-one.json"));
    CHECK(desk.choose("Big One"));
    CHECK(desk.choose("Export"));
    const Challenge shared = parse_challenge(desk.clipboard);
    CHECK(shared.name == "Big One" && shared.rounds.size() == 2 && shared.rules.time_limit == 70);
    CHECK(shared.rounds[0].groups.size() == 2 && shared.rounds[0].groups[1].oclass == 0x1619 && shared.rounds[0].groups[1].look == 0);

    CHECK(desk.choose("Play"));
    CHECK(!editor.is_open() && desk.played.size() == 1 && desk.played[0].name == "Big One");
    // It opens where it was.
    editor.open();
    editor.announce("You won.");
    CHECK(editor.view().title == "Big One" && editor.view().note == "You won.");
    desk.refusal = "Not now.";
    CHECK(desk.choose("Play"));
    CHECK(editor.is_open() && editor.view().note == "Not now.");
}

void what_the_arena_has_room_for() {
    Desk desk("native");
    Editor& editor = desk.editor;
    editor.press(Key::Add);
    CHECK(desk.choose("Rounds") && desk.choose("Round 1") && desk.choose("One-Eyed Tyhrranoid"));
    CHECK(desk.choose("Enemy") && desk.choose("Bashbot"));
    CHECK(desk.find("How many"));
    editor.press(Key::More);
    CHECK(desk.line().value == "4");
    CHECK(desk.find("Health") && desk.line().enabled && desk.line().value == "8");
    CHECK(desk.find("Size") && !desk.line().enabled);
    editor.press(Key::Right);
    CHECK(desk.line().value == "x1.00");
    // Any level's, scenery and all.
    CHECK(desk.choose("Enemy") && !desk.find("Wooden Crate"));
    CHECK(desk.find("Show"));
    editor.press(Key::Right);
    CHECK(desk.line().value == "Everything" && desk.find("Wooden Crate"));
    CHECK(desk.find("Planet"));
    for (int i = 0; i < 3; ++i) editor.press(Key::Right);
    CHECK(desk.line().value == "Starship Phoenix" && !desk.find("Ninjabot"));
    CHECK(desk.choose("Wooden Crate"));
    CHECK(desk.find("Must be defeated") && desk.line().value == "No");
    CHECK(desk.find("From") && desk.line().value == "Starship Phoenix");
    editor.press(Key::Right);
    CHECK(desk.line().value == "Marcadia");
    while (editor.view().title != "New challenge") editor.press(Key::Back);
    CHECK(desk.find("Play") && !desk.line().enabled);
    CHECK(editor.view().note == "Round 1 has nothing to defeat.");
    editor.press(Key::Choose);
    CHECK(desk.played.empty());
}

void allies_beside_the_hero() {
    Desk desk("allies");
    Editor& editor = desk.editor;
    editor.press(Key::Add);
    CHECK(desk.choose("Rounds") && desk.choose("Round 1") && desk.choose("Add an ally"));
    // Those who are at home, and every enemy but the bosses.
    const auto fighters = std::count_if(enemies().begin(), enemies().end(), [](const Enemy& each) { return !each.boss; });
    CHECK(editor.view().title == "Choose an ally" && editor.view().place == "1 of " + std::to_string(static_cast<int>(allies().size()) + fighters));
    CHECK(!desk.find("Scorpio"));
    CHECK(desk.choose("Three-Eyed Tyhrranoid"));
    CHECK(editor.view().title == "Round 1: ally" && !desk.find("Must be defeated"));
    CHECK(desk.choose("Ally"));
    CHECK(desk.choose("Ranger Node Turret"));
    CHECK(editor.view().title == "Round 1: ally" && !desk.find("Must be defeated"));
    CHECK(desk.find("How many"));
    editor.press(Key::More);
    editor.press(Key::More);
    CHECK(desk.line().value == std::to_string(kAllyCountMax));
    editor.press(Key::Back);
    // The enemies are another list.
    CHECK(desk.choose("One-Eyed Tyhrranoid"));
    CHECK(editor.view().title == "Round 1: enemy" && desk.find("Must be defeated"));
    editor.press(Key::Back);
    CHECK(desk.find("Ranger Node Turret"));
    CHECK(editor.view().note == "On your side. From Marcadia.");
    // Theirs are the lines in the other colour.
    CHECK(desk.line().friendly && desk.find("Add an ally") && desk.line().friendly);
    CHECK(desk.find("One-Eyed Tyhrranoid") && !desk.line().friendly && desk.find("Add an enemy") && !desk.line().friendly);
    CHECK(desk.find("Ranger Node Turret"));
    editor.press(Key::Remove);
    CHECK(!desk.find("Ranger Node Turret") && desk.find("One-Eyed Tyhrranoid"));
}

void looked_for() {
    Desk desk("search");
    Editor& editor = desk.editor;
    editor.press(Key::Add);
    CHECK(desk.choose("Rounds") && desk.choose("Round 1") && desk.choose("One-Eyed Tyhrranoid") && desk.choose("Enemy"));
    // Typed straight onto the list, as most would spell it: its looks are found too.
    CHECK(editor.typing() && !editor.writing());
    for (char c : std::string("tiger ONE eyed tyranoid")) {
        editor.type(c);
        CHECK(editor.view().cursor == 3);
    }
    CHECK(editor.view().lines.size() == 4 && desk.line().label == "Tiger One-Eyed Tyhrranoid");
    editor.press(Key::Choose);
    CHECK(editor.view().title == "Round 1: enemy" && desk.find("Look") && desk.line().value == "Tiger");
    // Everything is searched, the enemies that fight here first; a class by its number.
    CHECK(desk.choose("Enemy") && editor.view().lines[0].value == "Type a name");
    for (char c : std::string("crate")) editor.type(c);
    CHECK(desk.find("Wooden Crate") && desk.line().value == "Pickup");
    CHECK(editor.view().note.rfind("Not tried here", 0) == 0);
    for (int i = 0; i < 5; ++i) editor.press(Key::Remove);
    for (char c : std::string("1619")) editor.type(c);
    CHECK(editor.view().lines.size() == 4 && desk.line().label == "Ninjabot");
    editor.type('z');
    CHECK(editor.view().lines.size() == 4 && editor.view().cursor == 0 && !editor.view().lines[3].enabled);
    // The page of letters, for the pad: what it finds shows under them.
    editor.press(Key::Add);
    CHECK(editor.writing() && editor.view().title == "Search" && editor.view().written == "1619z" && editor.view().note == "Nothing found.");
    editor.at_keyboard(true);
    CHECK(editor.view().hint == "Backspace: delete" && editor.view().right == "Enter: Done");
    editor.at_keyboard(false);
    CHECK(editor.view().right == "\x12 " "Done");
    editor.press(Key::Remove);
    CHECK(editor.view().note == "1 found: Ninjabot");
    editor.press(Key::Back);
    CHECK(desk.line().label == "Ninjabot");
    editor.press(Key::Choose);
    CHECK(desk.find("Enemy") && desk.line().value == "Ninjabot" && !desk.find("Look"));
}

void sharing() {
    Desk desk("share");
    Editor& editor = desk.editor;
    // An example is not changed: what is made of it is the player's own.
    CHECK(desk.choose("Tyhrranoid Invasion"));
    CHECK(desk.choose("Export"));
    CHECK(fs::exists(desk.folder / "ann-tyhrranoid-invasion.json"));
    editor.press(Key::Back);
    CHECK(desk.choose("Import from the clipboard"));
    CHECK(editor.view().title == "Tyhrranoid Invasion");
    CHECK(fs::exists(desk.folder / "ann-tyhrranoid-invasion-2.json"));
    editor.press(Key::Back);
    desk.clipboard = "hello";
    CHECK(desk.choose("Import from the clipboard"));
    CHECK(editor.view().title == "Annihilation Creator" && editor.view().note.find("line 1") != std::string::npos);

    // A broken file is listed with what is wrong, and does not open.
    std::ofstream(desk.folder / "broken.json") << "{";
    editor.close();
    editor.open();
    CHECK(desk.find("broken.json"));
    CHECK(!desk.line().enabled && !editor.view().note.empty());
    editor.press(Key::Choose);
    CHECK(editor.view().title == "Annihilation Creator");
    editor.press(Key::Remove);
    CHECK(editor.view().question == "Delete broken.json?" && desk.line().label == "No");
    editor.press(Key::Choose);
    CHECK(fs::exists(desk.folder / "broken.json"));
    CHECK(desk.find("broken.json"));
    editor.press(Key::Remove);
    CHECK(desk.choose("Yes"));
    CHECK(!fs::exists(desk.folder / "broken.json"));
    editor.press(Key::Back);
    CHECK(!editor.is_open());
}

// Names of other letters are cut whole, and a challenge without one gets one, however its page is left.
void names_left_alone() {
    Desk desk("names");
    Editor& editor = desk.editor;
    Challenge named = examples()[0];
    named.name = "Jos\xC3\xA9";
    desk.clipboard = format_challenge(named);
    CHECK(desk.choose("Import from the clipboard") && desk.choose("Name"));
    editor.type('\b');
    CHECK(editor.view().written == "Jos");
    for (int i = 0; i < 5; ++i) editor.type('\b');
    editor.close();
    desk.library.refresh();
    for (const Entry& entry : desk.library.entries()) CHECK(entry.error.empty() && !entry.challenge.name.empty());
    editor.open();
    editor.press(Key::Back);
    editor.press(Key::Back);

    // The copy's name is cut in the middle of a letter.
    named.name = std::string(26, 'a') + "\xC3\xA9";
    desk.clipboard = format_challenge(named);
    CHECK(desk.choose("Import from the clipboard") && desk.choose("Make a copy"));
    CHECK(editor.view().title == std::string(26, 'a') + " copy");
}

void names_of_files() {
    CHECK(file_stem("Robots' Reunion!") == "robots-reunion");
    CHECK(file_stem("../..\\evil") == "evil");
    CHECK(file_stem("\xE2\x98\x83") == "challenge");
    CHECK(file_stem("") == "challenge");
}

void any_buttons() {
    Desk desk("random");
    std::mt19937 random(7);
    for (int i = 0; i < 30000; ++i) {
        if (!desk.editor.is_open()) desk.editor.open();
        // Less of Triangle, or it never gets deep.
        const int key = static_cast<int>(random() % 28);
        desk.editor.press(key < 10 ? static_cast<Key>(key) : static_cast<Key>(key % 7));
        if (random() % 4 == 0) desk.editor.type("aeortn \b\b"[random() % 9]);
        const View view = desk.editor.view();
        if (!desk.editor.is_open()) continue;
        CHECK(!view.lines.empty() || !view.title.empty());
        CHECK(view.cursor >= 0 && view.cursor <= static_cast<int>(view.lines.size()));
        if (failures) return;
        // The folder stays small, so the run stays quick.
        if (i % 2000 == 0) {
            for (const Entry& entry : desk.library.entries()) desk.library.remove(entry.path);
        }
    }
    desk.library.refresh();
    for (const Entry& entry : desk.library.entries()) {
        CHECK(entry.error.empty());
        if (!entry.error.empty()) std::cerr << "  " << entry.error << "\n";
    }
    for (const Challenge& challenge : desk.played) CHECK(problem(challenge).empty());
}

// The pages of a course, with the canyon's side of building it played by the test.
void a_course_from_nothing() {
    Desk desk("course");
    Editor& editor = desk.editor;
    CHECK(desk.choose("New course"));
    CHECK(editor.challenge().course.has_value());
    const std::size_t pieces = editor.challenge().course->pieces.size();
    CHECK(pieces > 0);
    CHECK(!desk.find("Rounds"));
    CHECK(desk.choose("Rules"));
    CHECK(desk.find("Lives"));
    editor.press(Key::Right);
    CHECK(editor.challenge().course->lives == 1);
    CHECK(desk.find("After a death") && !editor.challenge().course->starts_over());
    editor.press(Key::Right);
    CHECK(editor.challenge().course->starts_over());
    // Heard as it is chosen, and only here.
    CHECK(!editor.hears());
    CHECK(desk.find("Music"));
    editor.press(Key::Right);
    CHECK(editor.challenge().rules.music == music_at(1));
    CHECK(editor.hears() && *editor.hears() == music_at(1));
    editor.press(Key::Left);
    CHECK(editor.challenge().rules.music == Music{});
    editor.press(Key::Back);
    CHECK(!editor.hears());

    // Building closes the pages; the menu button brings its own menu.
    CHECK(desk.choose("Build"));
    CHECK(editor.building());
    CHECK(!editor.is_open());
    Builder& builder = editor.builder();
    builder.go({{8, 8, 0}, 0});
    editor.open();
    CHECK(desk.choose("Put in an enemy"));
    CHECK(desk.find("Two-Eyed Tyhrranoid"));
    editor.press(Key::Choose);
    CHECK(!editor.is_open());
    CHECK(builder.hand().what == Thing::What::Placed);
    CHECK(builder.act());
    CHECK(editor.challenge().course->placed.size() == 1);

    // Its own page changes the one that stands there, and undo takes all of a page's changes back.
    editor.open();
    CHECK(desk.choose("Change what is here"));
    CHECK(desk.find("Notices"));
    const int notices = editor.challenge().course->placed[0].notices;
    editor.press(Key::Right);
    editor.press(Key::Right);
    CHECK(editor.challenge().course->placed[0].notices == notices + 2);
    CHECK(desk.find("Right"));
    editor.press(Key::Right);
    CHECK(editor.challenge().course->placed[0].spot.at[0] == 8.5f);
    CHECK(builder.cursor().at[0] == 8.5f);
    CHECK(builder.undo());
    CHECK(editor.challenge().course->placed[0].notices == notices);
    CHECK(editor.challenge().course->placed[0].spot.at[0] == 8.0f);
    while (editor.is_open()) editor.press(Key::Back);
    CHECK(editor.building());

    // What is in hand as the player leaves goes back to where it was, and the file has it.
    builder.go({{8, 8, 0}, 0});
    CHECK(builder.act());
    CHECK(builder.carrying());
    editor.open();
    CHECK(desk.choose("Save and leave"));
    editor.stop_building();
    CHECK(!editor.building());
    desk.library.refresh();
    bool saved = false;
    for (const Entry& entry : desk.library.entries())
        if (entry.challenge.course && entry.challenge.course->placed.size() == 1 && entry.challenge.course->pieces.size() == pieces) saved = true;
    CHECK(saved);
}

// What is to be done on a course, and who comes with it.
void the_objectives() {
    Desk desk("objectives");
    Editor& editor = desk.editor;
    CHECK(desk.choose("New course") && desk.choose("Build"));
    Builder& builder = editor.builder();
    const Course& course = *editor.challenge().course;
    builder.go({{0, 8, 0}, 0});
    editor.open();
    CHECK(desk.choose("An objective here"));
    CHECK(editor.view().title == "1. Go there" && course.objectives.size() == 1);
    CHECK(desk.find("Within"));
    editor.press(Key::Right);
    CHECK(course.objectives[0].within == 6);
    CHECK(desk.find("To do"));
    editor.press(Key::Right);
    editor.press(Key::Right);
    CHECK(course.objectives[0].goal == Objective::Goal::Hold && desk.find("For"));
    editor.press(Key::Right);
    CHECK(course.objectives[0].seconds == 35);
    CHECK(desk.choose("Says") && editor.typing());
    for (char c : std::string("Stay")) editor.type(c);
    editor.press(Key::Back);
    CHECK(course.objectives[0].order == "Stay");
    while (editor.is_open()) editor.press(Key::Back);

    builder.go({{0, 14, 0}, 0});
    editor.open();
    CHECK(!desk.find("The finish here"));
    CHECK(desk.choose("An objective here") && desk.find("Its turn"));
    editor.press(Key::Left);
    CHECK(course.objectives[1].order == "Stay" && editor.view().title == "1. Go there");
    while (editor.is_open()) editor.press(Key::Back);

    builder.go({{8, 8, 0}, 0});
    Placed placed;
    placed.spot = {{8, 8, 0}, 0};
    builder.change().placed.push_back(placed);
    editor.open();
    CHECK(desk.choose("Change what is here") && desk.find("Comes with"));
    CHECK(desk.line().value == "The start");
    editor.press(Key::Left);
    CHECK(desk.line().value == "2. Stay" && course.placed[0].objective == 2);
    CHECK(!desk.find("Teleports in") && desk.find("Comes"));
    editor.press(Key::Left);
    CHECK(course.placed[0].times == 0 && desk.line().value == "As long as that lasts");
    CHECK(desk.find("Comes after") && desk.line().value == "At once");
    editor.press(Key::Right);
    CHECK(course.placed[0].group.delay == 1 && desk.line().value == "1 second");
}

// A dropship's own page: whom it brings, and where to.
void a_dropship() {
    Desk desk("dropship");
    Editor& editor = desk.editor;
    CHECK(desk.choose("New course") && desk.choose("Build"));
    Builder& builder = editor.builder();
    const Course& course = *editor.challenge().course;
    builder.go({{0, 8, 0}, 0});
    editor.open();
    CHECK(desk.choose("Put in an enemy") && desk.choose(class_name(0x1A90)));
    CHECK(!editor.is_open() && builder.act() && course.placed.size() == 1);
    CHECK(course.placed[0].group.loads == 1 && course.placed[0].group.leaves);
    editor.open();
    CHECK(desk.choose("Change what is here") && !desk.find("Teleports in") && desk.find("Then leaves"));
    editor.press(Key::Right);
    CHECK(!course.placed[0].group.leaves);
    CHECK(desk.find("- One-Eyed Tyhrranoid") && desk.line().value == "x4");
    editor.press(Key::More);
    CHECK(course.placed[0].group.crew[1].count == 14);
    editor.press(Key::More);
    CHECK(course.placed[0].group.crew[1].count == kCrewMax - 1);
    // It is full then.
    CHECK(desk.choose("Another for its crew") && editor.view().title != "The dropship's crew" && course.placed[0].group.crew.size() == 2);
    CHECK(desk.find("- One-Eyed Tyhrranoid"));
    editor.press(Key::Less);
    CHECK(desk.choose("Another for its crew") && desk.choose("Three-Eyed Tyhrranoid"));
    CHECK(editor.view().title == "The dropship's crew" && !desk.find("Must be defeated") && !desk.find("Comes after") && desk.find("Health"));
    editor.press(Key::Right);
    CHECK(course.placed[0].group.crew.size() == 3 && course.placed[0].group.crew[2].health != 0 && course.placed[0].group.health == 0);
    // A boss does not fit in.
    CHECK(desk.choose("Enemy") && desk.choose("Scorpio") && !editor.view().note.empty() && course.placed[0].group.crew[2].oclass != 0x1A0A);
    editor.press(Key::Back);
    editor.press(Key::Back);
    CHECK(desk.find("- Two-Eyed Tyhrranoid"));
    editor.press(Key::Remove);
    CHECK(course.placed[0].group.crew.size() == 2);
    // One more place, in hand at once.
    CHECK(desk.choose("Drop-off points") && !editor.is_open() && builder.carrying() && builder.hand().what == Thing::What::Stop);
    builder.go({{20, 20, 0}, 0});
    CHECK(builder.act() && course.placed[0].stops.size() == 1 && course.placed[0].stops[0].at[0] == 20);
    editor.open();
    CHECK(desk.choose("Change what is here") && editor.view().title == "Drop-off point 2");
    while (editor.is_open()) editor.press(Key::Back);

    // Beside the course: one kind of the crew at a time, by the names of its lines.
    const Which ship{Thing::What::Placed, 0};
    const auto use = [&](const std::string& label, const std::function<void(const Editor::Row&)>& does) {
        for (const Editor::Row& row : editor.about(ship))
            if (row.label == label) {
                does(row);
                editor.did();
                return true;
            }
        return false;
    };
    CHECK(use("Crew", [](const Editor::Row& row) { CHECK(row.options.size() == 3); row.pick(1); }));
    CHECK(use("Crew damage", [](const Editor::Row& row) { row.write(3); }));
    CHECK(course.placed[0].group.crew[1].damage == 3 && course.placed[0].group.damage == 1 && course.placed[0].group.crew[0].damage == 1);
    CHECK(use("Crew", [](const Editor::Row& row) { row.pick(2); }) && course.placed[0].group.crew.size() == 3);
    Found found;
    found.oclass = 0x1A92;
    found.level = 4;
    editor.about(ship);
    editor.replace(found, true);
    CHECK(course.placed[0].group.oclass == 0x1A90 && course.placed[0].group.crew[2].oclass == 0x1A92);
    CHECK(use("This kind", [](const Editor::Row& row) { row.choose(); }) && course.placed[0].group.crew.size() == 2);
    CHECK(use("Drop-off points", [](const Editor::Row& row) { row.choose(); }) && course.placed[0].stops.size() == 2);
    CHECK(use("Brings some", [](const Editor::Row& row) { row.write(0); }) && !use("Crew", [](const Editor::Row&) {}));
    // Another in its place has none of it.
    found.oclass = 0x16BD;
    editor.about(ship);
    editor.replace(found);
    CHECK(course.placed[0].stops.empty() && course.placed[0].group.crew.empty() && problem(editor.challenge()).empty());
}

// Those of the game, one planet after another.
void the_missions() {
    Library library(fs::temp_directory_path() / "annihilation-creator-test" / "missions");
    std::vector<Mission> some(1);
    some[0].name = "The Bridge";
    some[0].flown = true;
    some[0].course.objectives.resize(2);
    some[0].course.planet = 4;
    some[0].course.placed.resize(1);
    some[0].course.placed[0].group.oclass = 0x16E5;
    some[0].course.placed[0].group.level = 4;
    some[0].course.placed[0].marks = {3};
    some[0].course.placed[0].spot.at[1] = 20;
    const std::vector<Mission> none;
    EditorHost host;
    host.missions = [&](int planet) -> const std::vector<Mission>& { return planet == Missions::planets()[1] ? some : none; };
    Editor editor(library, host);
    editor.open();
    const auto find = [&editor](const std::string& label) {
        for (std::size_t i = 0; i < editor.view().lines.size(); ++i) {
            const View view = editor.view();
            if (view.lines[static_cast<std::size_t>(view.cursor)].label == label) return true;
            editor.press(Key::Down);
        }
        return false;
    };
    CHECK(find("Ranger missions"));
    editor.press(Key::Choose);
    CHECK(find("None can be read") && find("From"));
    editor.press(Key::Right);
    CHECK(find("The Bridge"));
    CHECK(editor.view().note.find("ship") != std::string::npos);
    editor.press(Key::Choose);
    CHECK(editor.view().title == "The Bridge" && editor.challenge().course && editor.challenge().course->objectives.size() == 2);

    // It goes about as it does there, or freely; another in its place does as it likes.
    CHECK(find("Build"));
    editor.press(Key::Choose);
    CHECK(editor.building());
    editor.builder().go({{0, 20, 0}, 0});
    editor.open();
    CHECK(find("Change what is here"));
    editor.press(Key::Choose);
    const auto placed = [&]() -> const Placed& { return editor.challenge().course->placed[0]; };
    CHECK(!find("Notices") && !find("Goes how far") && find("Goes about"));
    editor.press(Key::Choose);
    CHECK(placed().freely && find("Notices") && find("Goes about"));
    editor.press(Key::Right);
    CHECK(!placed().freely && placed().marks == std::vector<int>{3});
}

}  // namespace

int main() {
    a_dropship();
    the_objectives();
    the_missions();
    a_challenge_from_nothing();
    a_course_from_nothing();
    what_the_arena_has_room_for();
    allies_beside_the_hero();
    looked_for();
    sharing();
    names_left_alone();
    names_of_files();
    any_buttons();
    return result("editor_test");
}
