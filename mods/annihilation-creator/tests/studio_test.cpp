// The studio, by its mouse and keys: things chosen, moved, put down and changed on a course, clicking on
// what is drawn, and random input, which must never leave a course that cannot be read back.
#include "studio.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <random>

#include "check.hpp"
#include "studio_look.hpp"

using namespace annihilation;
namespace fs = std::filesystem;

namespace {

constexpr int kLeftButton = 1, kMiddleButton = 2, kRightButton = 4;

struct Desk {
    fs::path folder;
    Library library;
    Editor editor;
    std::vector<bool> tested;
    bool left = false;
    Studio studio;

    Hands hands;
    std::uint8_t keys[512] = {};
    int buttons = 0;
    Eye eye;

    explicit Desk(const char* name)
        : folder(fs::temp_directory_path() / "annihilation-creator-studio-test" / name),
          library((fs::remove_all(folder), folder)),
          editor(library, EditorHost{[](const Challenge&) { return std::string(); }, [](const std::string&) { return true; }, [] { return std::string(); },
                                     [](const Challenge&) { return std::string(); }, [](bool) {}, [] {}, {}, {}}),
          studio(editor, StudioHost{[](const std::string& text, float size, bool) { return static_cast<float>(text.size()) * size * 0.5f; },
                                    [this](bool here) { tested.push_back(here); }, [this] { left = true; }}) {
        editor.open();
        // A new course, from the library's second line.
        editor.press(Key::Down);
        editor.press(Key::Choose);
        editor.press(Key::Down);
        editor.press(Key::Choose);
        CHECK(editor.building());
        Course& course = editor.builder().change();
        course.pieces.clear();
        for (int i = 0; i < 4; ++i) {
            Piece floor;
            floor.spot = {{0, 8.0f + 4 * static_cast<float>(i), 0}, 0};
            course.pieces.push_back(floor);
        }
        course.finish = {{0, 20, 0}, 0};
        editor.builder().done();
        hands.keys = keys;
        // From above and behind, looking down on it.
        eye.at = {0, -20, 38};
        eye.yaw = 1.5707964f;
        eye.pitch = -0.85f;
        studio.begin();
        tick();
    }

    Builder& builder() { return editor.builder(); }
    const Course& course() { return *editor.challenge().course; }
    std::size_t pieces() { return course().pieces.size(); }

    void tick() {
        std::vector<Solid> solids;
        for (const Which& which : builder().all()) solids.push_back({which, box_of(builder().at(which))});
        studio.tick(hands, eye, solids);
        for (std::uint8_t& key : keys) key &= 1;
        hands.left_down = hands.middle_down = hands.right_down = false;
        hands.dx = hands.dy = hands.wheel = 0;
        hands.typed.clear();
    }
    void press(int button) {
        buttons |= button;
        hands.left = buttons & kLeftButton;
        hands.middle = buttons & kMiddleButton;
        hands.right = buttons & kRightButton;
        hands.left_down = button == kLeftButton;
        hands.middle_down = button == kMiddleButton;
        hands.right_down = button == kRightButton;
        tick();
    }
    void release() {
        buttons = 0;
        hands.left = hands.middle = hands.right = false;
        tick();
    }
    void to(float x, float y) {
        hands.dx = x - hands.x;
        hands.dy = y - hands.y;
        hands.x = x;
        hands.y = y;
        tick();
    }
    void click(float x, float y, int button = kLeftButton) {
        to(x, y);
        press(button);
        release();
    }
    void drag(float x0, float y0, float x1, float y1) {
        to(x0, y0);
        press(kLeftButton);
        for (int i = 1; i <= 8; ++i) to(x0 + (x1 - x0) * static_cast<float>(i) / 8, y0 + (y1 - y0) * static_cast<float>(i) / 8);
        release();
    }
    void key(std::initializer_list<int> held) {
        for (const int each : held) keys[each] = 3;
        tick();
        for (const int each : held) keys[each] = 0;
        tick();
    }
    void type(const std::string& text) {
        for (const char c : text) {
            hands.typed = std::string(1, c);
            tick();
        }
    }
    // Where a place of the course is on the picture.
    std::pair<float, float> see(float x, float y, float z) {
        float px = -1, py = -1;
        CHECK(eye.shows({x, y, z}, hands.width, px, py));
        return {px, py};
    }
    void click_at(float x, float y, float z, int button = kLeftButton) {
        const auto [px, py] = see(x, y, z);
        click(px, py, button);
    }
    void drag_at(Vec from, Vec to) {
        const auto [x0, y0] = see(from.x, from.y, from.z);
        const auto [x1, y1] = see(to.x, to.y, to.z);
        drag(x0, y0, x1, y1);
    }
    // The middle of a text that is drawn, the `number`th of its kind.
    bool find(const std::string& text, float& x, float& y, int number = 0) {
        for (const Canvas::Mark& mark : studio.canvas().marks()) {
            if (mark.what != Canvas::What::Text || mark.text != text || number-- > 0) continue;
            x = mark.xy[0] + static_cast<float>(text.size()) * mark.size * 0.25f;
            y = mark.xy[1] + mark.size / 2;
            return true;
        }
        return false;
    }
    bool click_text(const std::string& text, int number = 0) {
        float x, y;
        if (!find(text, x, y, number)) return false;
        click(x, y);
        return true;
    }
    // The box beside a line of the panel at the right.
    bool to_value(const std::string& label) {
        float x, y;
        if (!find(label, x, y)) return false;
        to(hands.width - 60, y);
        return true;
    }
    Which chosen() { return builder().chosen().empty() ? Which{} : builder().chosen().back(); }
};

bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }

void choosing() {
    Desk desk("choosing");
    Builder& builder = desk.builder();
    desk.click_at(0, 12, 0);
    CHECK(desk.chosen() == (Which{Thing::What::Piece, 1}));
    // The finish stands on the last floor: it is nearer.
    desk.click_at(0, 20, 1);
    CHECK(desk.chosen().what == Thing::What::Finish);
    desk.key({key::kEscape});
    CHECK(builder.chosen().empty());
    CHECK(!desk.studio.take_escape());
    desk.key({key::kEscape});
    CHECK(desk.studio.take_escape());
    // One more with Shift, and all in a frame.
    desk.click_at(0, 8, 0);
    desk.keys[key::kShift] = 1;
    desk.click_at(0, 12, 0);
    desk.keys[key::kShift] = 0;
    CHECK(builder.chosen().size() == 2);
    desk.click_at(16, 12, 0);
    CHECK(builder.chosen().empty());
    const auto [x0, y0] = desk.see(-5, 18, 0);
    const auto [x1, y1] = desk.see(5, 6, 0);
    desk.drag(x0, y0, x1, y1);
    CHECK(builder.chosen().size() == 3);
    // A right click chooses nothing, holding it looks round.
    desk.click_at(16, 12, 0, kRightButton);
    CHECK(builder.chosen().empty());
    desk.press(kRightButton);
    desk.to(desk.hands.x + 100, desk.hands.y);
    CHECK(desk.studio.steer().turn < 0);
    CHECK(desk.studio.steer().holds_mouse);
    desk.release();
    // By its line in the list.
    CHECK(desk.click_text("Floor", 2));
    CHECK(desk.chosen() == (Which{Thing::What::Piece, 2}));
    // A crate in the room of somebody far bigger can still be chosen, and so can they.
    Placed giant;
    giant.group.oclass = 0x1A18;
    giant.group.scale = 4;
    giant.spot = {{0, 12, 0}, 0};
    Piece crate;
    crate.kind = PieceKind::WoodenCrate;
    crate.spot = {{0, 10, 0}, 0};
    Course& course = builder.change();
    course.placed.push_back(giant);
    course.pieces.push_back(crate);
    builder.done();
    desk.tick();
    desk.click_at(0, 10, 0.5f);
    CHECK(desk.chosen() == (Which{Thing::What::Piece, 4}));
    desk.click_at(0, 12, 7);
    CHECK(desk.chosen() == (Which{Thing::What::Placed, 0}));
}

// Many at once by the list, to be taken away.
void choosing_many() {
    Desk desk("many");
    Builder& builder = desk.builder();
    const auto pieces = [&builder] {
        std::vector<int> list;
        for (const Which& each : builder.chosen())
            if (each.what == Thing::What::Piece) list.push_back(each.index);
        std::sort(list.begin(), list.end());
        return list;
    };
    using List = std::vector<int>;
    const auto with = [&desk](std::initializer_list<int> held, int line) {
        for (const int each : held) desk.keys[each] = 1;
        CHECK(desk.click_text("Floor", line));
        for (const int each : held) desk.keys[each] = 0;
    };
    // The first and the last with Shift: all between, and what was clicked last is what the rest goes by.
    with({}, 0);
    with({key::kShift}, 2);
    CHECK(pieces() == List({0, 1, 2}));
    CHECK(desk.chosen() == (Which{Thing::What::Piece, 2}));
    // From the same one again, and the other way.
    with({key::kShift}, 1);
    CHECK(pieces() == List({0, 1}));
    with({}, 3);
    with({key::kShift}, 1);
    CHECK(pieces() == List({1, 2, 3}));
    CHECK(desk.chosen() == (Which{Thing::What::Piece, 1}));
    // One less and one more.
    with({key::kCtrl}, 2);
    CHECK(pieces() == List({1, 3}));
    with({key::kCtrl}, 0);
    CHECK(pieces() == List({0, 1, 3}));
    // From one that was clicked on the course.
    desk.click_at(0, 8, 0);
    with({key::kShift}, 1);
    CHECK(pieces() == List({0, 1}));
    // Over the parts, and all of a part.
    Course& course = builder.change();
    for (int i = 0; i < 3; ++i) {
        Placed enemy;
        enemy.group.oclass = 0x16BD;
        enemy.spot = {{static_cast<float>(i) * 4, 30, 0}, 0};
        course.placed.push_back(enemy);
    }
    builder.done();
    desk.tick();
    CHECK(desk.click_text("One-Eyed Tyhrranoid", 1));
    with({key::kShift}, 1);
    CHECK(pieces() == List({0, 1}));
    CHECK(builder.chosen().size() == 4);
    CHECK(desk.click_text("All", 0));
    CHECK(builder.chosen().size() == 3 && pieces().empty());
    desk.keys[key::kCtrl] = 1;
    CHECK(desk.click_text("All", 1));
    desk.keys[key::kCtrl] = 0;
    CHECK(builder.chosen().size() == 7);
    // A part that is shut stays out of it.
    CHECK(desk.click_text("Enemies and allies  3"));
    CHECK(desk.click_text("Finish"));
    with({key::kShift}, 0);
    CHECK(builder.chosen().size() == 2);
    CHECK(desk.click_text("Enemies and allies  3"));
    // Taken away in one go, and back with one undo.
    CHECK(desk.click_text("One-Eyed Tyhrranoid", 0));
    with({key::kShift}, 2);
    desk.key({key::kDelete});
    CHECK(builder.chosen().empty() && desk.course().placed.empty() && desk.pieces() == 1);
    // With nothing chosen any more it is a click.
    with({key::kShift}, 0);
    CHECK(pieces() == List({0}));
    desk.key({key::kCtrl, key::kZ});
    CHECK(desk.course().placed.size() == 3 && desk.pieces() == 4);
}

void moving() {
    Desk desk("moving");
    Builder& builder = desk.builder();
    const auto spot = [&](int i) -> const Spot& { return desk.course().pieces[static_cast<std::size_t>(i)].spot; };
    // The thing itself, whether it was chosen before or not: to the grid.
    desk.drag_at({1, 12, 0}, {-6.8f, 12.2f, 0});
    CHECK(near(spot(1).at[0], -8) && near(spot(1).at[1], 12) && near(spot(1).at[2], 0));
    CHECK(builder.undo());
    CHECK(near(spot(1).at[0], 0));
    CHECK(builder.redo());
    // By an arrow, one way only. They are as long as they look.
    desk.click_at(0, 8, 0);
    const Vec at{0, 8, 0};
    const float reach = desk.eye.depth(at) * desk.eye.high * 2 * 84 / kScreenHigh * 0.7f;
    desk.drag_at({reach, 8, 0}, {reach + 6, 9, 0});
    CHECK(near(spot(0).at[0], 6) && near(spot(0).at[1], 8));
    desk.drag_at({6, 8, reach}, {6, 8, reach + 3});
    CHECK(near(spot(0).at[0], 6) && near(spot(0).at[1], 8) && spot(0).at[2] > 2);
    CHECK(builder.undo() && builder.undo());
    CHECK(near(spot(0).at[0], 0) && near(spot(0).at[2], 0));
    // The ring turns it, by steps.
    const float ring = desk.eye.depth(at) * desk.eye.high * 2 * 84 / kScreenHigh * 0.72f;
    desk.drag_at({ring * 0.7071f, 8 - ring * 0.7071f, 0}, {ring * 0.7071f, 8 + ring * 0.7071f, 0});
    CHECK(near(spot(0).turn, 90));
    CHECK(near(spot(0).at[0], 0) && near(spot(0).at[1], 8));
    // Escape in the middle of it: as it was.
    const auto [x0, y0] = desk.see(1.2f, 17, 0);
    desk.to(x0, y0);
    desk.press(kLeftButton);
    desk.to(x0 + 200, y0);
    CHECK(!near(spot(2).at[0], 0));
    desk.key({key::kEscape});
    CHECK(near(spot(2).at[0], 0) && near(spot(2).at[1], 16));
    desk.release();
    // Several go together, and the keys move them too.
    desk.key({key::kCtrl, key::kA});
    CHECK(builder.chosen().size() == builder.all().size());
    const Spot finish = desk.course().finish;
    desk.key({key::kUp});
    CHECK(near(desk.course().finish.at[1], finish.at[1] + 2));
    CHECK(near(spot(2).at[1], 18));
    desk.key({key::kPageUp});
    CHECK(near(spot(2).at[2], 0.5f));
    CHECK(builder.undo() && builder.undo());
    CHECK(near(desk.course().finish.at[1], finish.at[1]));
}

void placing() {
    Desk desk("placing");
    Builder& builder = desk.builder();
    // From its tile, then clicks: it stays in hand.
    CHECK(desk.click_text("Wooden crate"));
    const auto [x, y] = desk.see(0, 12, 0);
    desk.to(x, y);
    CHECK(desk.studio.placing());
    desk.click(x, y);
    CHECK(desk.pieces() == 5);
    if (desk.pieces() != 5) return;
    CHECK(desk.course().pieces[4].kind == PieceKind::WoodenCrate);
    CHECK(near(desk.course().pieces[4].spot.at[1], 12) && near(desk.course().pieces[4].spot.at[2], 0));
    CHECK(desk.studio.placing());
    desk.click(x, y, kRightButton);
    CHECK(!desk.studio.placing());
    // It is chosen: it is moved, and stays on the floor it goes to.
    const Which crate = desk.chosen();
    CHECK(crate == (Which{Thing::What::Piece, 4}));
    desk.drag_at({0.4f, 12, 1}, {0.4f, 15.8f, 1});
    CHECK(near(desk.course().pieces[4].spot.at[1], 16) && near(desk.course().pieces[4].spot.at[2], 0));

    // Floors in a row, by a key; higher ones; none twice.
    desk.key({key::kOne});
    const auto [x0, y0] = desk.see(4, 12, 0);
    const auto [x1, y1] = desk.see(16, 12, 0);
    desk.drag(x0, y0, x1, y1);
    CHECK(desk.pieces() == 9);
    if (desk.pieces() != 9) return;
    for (std::size_t i = 5; i < 9; ++i) CHECK(near(desk.course().pieces[i].spot.at[0], 4 * static_cast<float>(i - 4)));
    CHECK(builder.undo());
    CHECK(desk.pieces() == 8);
    desk.click(x0, y0);
    CHECK(desk.pieces() == 8);
    desk.key({key::kPageUp});
    desk.click(x0, y0);
    CHECK(desk.pieces() == 9);
    CHECK(near(desk.course().pieces.back().spot.at[2], 0.5f));
    desk.key({key::kEscape});
    CHECK(!desk.studio.placing());

    // Dragged off its tile: only the one.
    float tx, ty;
    CHECK(desk.find("Checkpoint", tx, ty));
    const auto [x2, y2] = desk.see(0, 8, 0);
    desk.drag(tx, ty, x2, y2);
    CHECK(desk.course().checkpoints.size() == 1);
    CHECK(!desk.studio.placing());
    CHECK(desk.chosen().what == Thing::What::Checkpoint);

    // Copied beside it, and taken away.
    desk.key({key::kCtrl, key::kD});
    CHECK(desk.course().checkpoints.size() == 2);
    desk.key({key::kDelete});
    CHECK(desk.course().checkpoints.size() == 1);
    desk.click_at(0, 12, 0);
    desk.key({key::kCtrl, key::kC});
    desk.to(x1, y1);
    desk.key({key::kCtrl, key::kV});
    CHECK(desk.pieces() == 10);
    CHECK(near(desk.course().pieces.back().spot.at[0], 16));
}

void whom_to_put_in() {
    Desk desk("mobys");
    CHECK(desk.click_text("Enemies"));
    desk.key({key::kCtrl, key::kF});
    CHECK(desk.studio.typing());
    desk.type("scorpio");
    // Its letters are no keys.
    CHECK(desk.builder().chosen().empty());
    float x, y;
    desk.tick();
    CHECK(desk.find("Scorpio", x, y));
    const auto [tx, ty] = desk.see(0, 12, 0);
    desk.drag(x, y, tx, ty);
    CHECK(!desk.studio.typing());
    CHECK(desk.course().placed.size() == 1);
    if (desk.course().placed.empty()) return;
    CHECK(!desk.course().placed[0].ally);
    CHECK(near(desk.course().placed[0].spot.at[1], 12));
    // It is a boss, who fights for nobody.
    CHECK(desk.find("On your side", x, y));
    desk.click(desk.hands.width - 150, y);
    CHECK(!desk.course().placed[0].ally);
    const int oclass = desk.course().placed[0].group.oclass;

    // Another in its place, where it is.
    CHECK(desk.to_value("Enemy"));
    desk.press(kLeftButton);
    desk.release();
    desk.key({key::kCtrl, key::kF});
    desk.type(std::string(12, '\b') + "bashbot");
    desk.tick();
    CHECK(desk.click_text("Bashbot"));
    CHECK(desk.course().placed.size() == 1);
    CHECK(desk.course().placed[0].group.oclass != oclass);
    CHECK(near(desk.course().placed[0].spot.at[1], 12));
    // Which side it is on, and how it comes in: boxes to tick, each of which can be undone.
    CHECK(desk.find("On your side", x, y));
    desk.click(desk.hands.width - 150, y);
    CHECK(desk.course().placed[0].ally);
    CHECK(desk.find("Teleports in", x, y));
    desk.click(desk.hands.width - 150, y);
    CHECK(desk.course().placed[0].teleports);
    CHECK(desk.builder().undo() && !desk.course().placed[0].teleports && desk.course().placed[0].ally);
    CHECK(desk.builder().undo() && !desk.course().placed[0].ally);

    // An ally is one.
    CHECK(desk.click_text("Allies"));
    desk.key({key::kCtrl, key::kF});
    desk.type(std::string(12, '\b') + "ranger");
    desk.tick();
    CHECK(desk.find("Galactic Ranger", x, y));
    const auto [ax, ay] = desk.see(0, 8, 0);
    desk.drag(x, y, ax, ay);
    CHECK(desk.course().placed.size() == 2 && desk.course().placed[1].ally);
}

void its_ways() {
    Desk desk("ways");
    Builder& builder = desk.builder();
    desk.click_at(0, 12, 0);
    // Typed.
    CHECK(desk.to_value("Right"));
    desk.press(kLeftButton);
    desk.release();
    CHECK(desk.studio.typing());
    desk.type("-7.5");
    CHECK(near(desk.course().pieces[1].spot.at[0], 0));
    desk.key({key::kEnter});
    CHECK(!desk.studio.typing());
    CHECK(near(desk.course().pieces[1].spot.at[0], -7.5f));
    // Dragged: one change, however far.
    CHECK(desk.to_value("Ahead"));
    desk.press(kLeftButton);
    for (int i = 0; i < 10; ++i) desk.to(desk.hands.x + 3, desk.hands.y);
    desk.release();
    CHECK(desk.course().pieces[1].spot.at[1] > 13);
    CHECK(builder.undo());
    CHECK(near(desk.course().pieces[1].spot.at[1], 12));
    CHECK(near(desk.course().pieces[1].spot.at[0], -7.5f));
    // With the wheel.
    CHECK(desk.to_value("Goes up"));
    desk.hands.wheel = 1;
    desk.tick();
    CHECK(near(desk.course().pieces[1].move[2], 0.5f));

    // Of several at once, those that have it.
    desk.key({key::kCtrl, key::kA});
    CHECK(desk.to_value("Goes right"));
    desk.hands.wheel = 1;
    desk.tick();
    for (const Piece& each : desk.course().pieces) CHECK(near(each.move[0], 0.5f));

    // The course's own, with nothing chosen: words, and a box to tick.
    desk.key({key::kEscape});
    CHECK(desk.to_value("Name"));
    desk.press(kLeftButton);
    desk.release();
    desk.type("Lava walk");
    desk.key({key::kEnter});
    CHECK(desk.editor.challenge().name == "Lava walk");
    float x, y;
    CHECK(desk.find("No damage", x, y));
    desk.click(desk.hands.width - 150, y);
    CHECK(desk.editor.challenge().rules.no_damage);
    // A list to choose from, where a letter goes to what begins with it.
    CHECK(desk.click_text("The arena's own"));
    CHECK(!desk.find("Koros, interior", x, y));
    desk.type("k");
    CHECK(desk.click_text("Koros, interior"));
    CHECK((desk.editor.challenge().rules.music == Music{14, 2}));
    CHECK(desk.click_text("Koros, interior"));
    desk.key({key::kEscape});
    CHECK(!desk.find("Kerwan", x, y));
}

void the_bar() {
    Desk desk("bar");
    CHECK(desk.click_text("Play"));
    CHECK(desk.tested == std::vector<bool>{false});
    CHECK(desk.click_text("Play here"));
    CHECK(desk.tested.size() == 2 && desk.tested[1]);
    // Over the lava: the nearest floor.
    desk.click_at(16, 12, 0);
    const Spot here = desk.studio.here();
    CHECK(near(here.at[2], 0) && std::fabs(here.at[0]) <= 2);
    desk.key({key::kF});
    CHECK(desk.click_text("Leave"));
    CHECK(desk.left);
    desk.library.refresh();
    bool saved = false;
    for (const Entry& entry : desk.library.entries()) saved = saved || (!entry.path.empty() && entry.challenge.course && entry.challenge.course->pieces.size() == 4);
    CHECK(saved);
}

// The course has the more room the wider the picture is and the less there is of the panels.
void the_room() {
    Desk desk("room");
    float area[4], less[4];
    desk.studio.view_area(area);
    CHECK(area[2] > 780 && area[3] > 480);
    // The tab that is open puts the panel at the foot away, and any brings it back.
    CHECK(desk.click_text("Pieces"));
    desk.studio.view_area(less);
    CHECK(less[2] == area[2] && less[3] > area[3] + 140);
    CHECK(!desk.click_text("Round Floor"));
    CHECK(desk.click_text("Enemies"));
    desk.studio.view_area(less);
    CHECK(less[3] == area[3]);
    desk.key({key::kB});
    desk.studio.view_area(less);
    CHECK(less[3] > area[3]);
    // To look for something it is there again.
    desk.key({key::kCtrl, key::kF});
    desk.studio.view_area(less);
    CHECK(less[3] == area[3]);
    desk.key({key::kEscape});
    desk.key({key::kTab});
    desk.studio.view_area(less);
    CHECK(less[2] == 1280 && less[3] > 650);
    desk.key({key::kTab});
    // On a narrow one the bar still has room for all that is on it, one beside the other.
    for (const float width : {960.0f, 1100.0f, 1280.0f, 1370.0f, 1720.0f}) {
        desk.hands.width = width;
        desk.click_at(0, 8, 0);
        desk.tick();
        float end = 0;
        for (const char* each : {"Undo", "Redo", "Duplicate", "Delete", "To camera", "Play here", "Save", "Leave"}) {
            float x = -1, y;
            CHECK(desk.find(each, x, y));
            const float half = static_cast<float>(std::string(each).size()) * 3.5f;
            CHECK(x - half >= end);
            end = x + half;
        }
        CHECK(end < width);
        desk.studio.view_area(less);
        CHECK(less[2] > 0.55f * width);
    }
}

// What is chosen goes to where the camera is, as it stands together.
void to_the_camera() {
    Desk desk("camera");
    const auto spot = [&desk](int i) -> const Spot& { return desk.course().pieces[static_cast<std::size_t>(i)].spot; };
    desk.key({key::kCtrl, key::kShift, key::kF});
    CHECK(near(spot(0).at[1], 8));
    desk.click_at(0, 8, 0);
    desk.keys[key::kCtrl] = 1;
    desk.click_at(0, 12, 0);
    desk.keys[key::kCtrl] = 0;
    CHECK(desk.builder().chosen().size() == 2);
    desk.eye.at = {6.04f, 2.01f, 21.5f};
    desk.key({key::kCtrl, key::kShift, key::kF});
    CHECK(near(spot(1).at[0], 6) && near(spot(1).at[1], 2) && near(spot(1).at[2], 21.5f));
    CHECK(near(spot(0).at[0], 6) && near(spot(0).at[1], -2) && near(spot(0).at[2], 21.5f));
    CHECK(near(spot(2).at[1], 16));
    desk.key({key::kCtrl, key::kZ});
    CHECK(near(spot(0).at[1], 8) && near(spot(1).at[1], 12) && near(spot(1).at[2], 0));
    CHECK(desk.click_text("To camera") && near(spot(1).at[2], 21.5f));
}

void anything() {
    Desk desk("anything");
    // A dropship as well, whose stops are things of their own.
    Placed ship;
    ship.group.oclass = 0x1A90;
    ship.spot = {{0, 12, 0}, 0};
    ship.stops = {{{6, 12, 0}, 0}, {{-6, 12, 0}, 0}};
    desk.builder().change().placed.push_back(ship);
    desk.builder().done();
    std::mt19937 random(7);
    const auto below = [&](int most) { return static_cast<int>(random() % static_cast<unsigned>(most)); };
    const int keys[] = {key::kDelete, key::kR, key::kG, key::kEscape, key::kOne, key::kOne + 3, key::kUp, key::kLeft, key::kPageUp, key::kPageDown, key::kEnter, key::kH, key::kTab, key::kF, key::kB};
    const int with_ctrl[] = {key::kZ, key::kY, key::kD, key::kC, key::kV, key::kX, key::kA, key::kF};
    for (int i = 0; i < 20000; ++i) {
        const float x = static_cast<float>(below(1280)), y = static_cast<float>(below(720));
        switch (below(12)) {
            case 0: case 1: case 2: desk.to(x, y); break;
            case 3: case 4: desk.press(kLeftButton); break;
            case 5: case 6: case 7: desk.release(); break;
            case 8: desk.press(below(2) ? kRightButton : kMiddleButton); break;
            case 9: desk.key({keys[below(static_cast<int>(std::size(keys)))]}); break;
            case 10: desk.key({key::kCtrl, with_ctrl[below(static_cast<int>(std::size(with_ctrl)))]}); break;
            case 11:
                desk.hands.wheel = static_cast<float>(below(3) - 1);
                desk.type(std::string(1, static_cast<char>("a7.\b-"[below(5)])));
                break;
        }
        if (i % 500 == 0) desk.studio.show(1280, desk.eye, {});
    }
    desk.release();
    desk.builder().let_go();
    const Challenge& made = desk.editor.challenge();
    CHECK(static_cast<int>(made.course->pieces.size()) <= kPiecesMax && static_cast<int>(made.course->placed.size()) <= kPlacedMax);
    try {
        const Course read = *parse_challenge(format_challenge(made)).course;
        CHECK(read.pieces.size() == made.course->pieces.size() && read.placed.size() == made.course->placed.size());
    } catch (const std::exception& error) {
        std::cerr << error.what() << "\n";
        CHECK(false);
    }
}

}  // namespace

int main() {
    choosing();
    choosing_many();
    moving();
    placing();
    whom_to_put_in();
    its_ways();
    the_bar();
    the_room();
    to_the_camera();
    anything();
    return result("studio_test");
}
