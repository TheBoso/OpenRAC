// The editor's pages about a course: its rules, the menu while it is built, and what is on it.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "catalogue.hpp"
#include "editor.hpp"

namespace annihilation {
namespace {

constexpr int kFirstObject = 0x1F4;  // a crate: where the list of objects opens

std::string units(float value) {
    char text[24];
    std::snprintf(text, sizeof text, "%.1f", static_cast<double>(value) + 0.0);
    return text;
}

// As it is typed: "1.5", "8".
std::string plain_number(float value) {
    char text[24];
    std::snprintf(text, sizeof text, "%g", static_cast<double>(value) + 0.0);
    return text;
}

std::string seconds(float value) { return units(value) + " s"; }

// "0 right, 12 ahead, 1.5 up"
std::string place(const Spot& spot) {
    const auto part = [](float value, const char* more, const char* less) {
        char text[32];
        std::snprintf(text, sizeof text, "%g %s", static_cast<double>(std::fabs(value)), value < 0 ? less : more);
        return std::string(text);
    };
    return part(spot.at[0], "right", "left") + ", " + part(spot.at[1], "ahead", "behind") + ", " + part(spot.at[2], "up", "down");
}

int around(int value, int by, int count) { return ((value + (by > 0 ? 1 : -1)) % count + count) % count; }

}  // namespace

void Editor::stop_building() {
    if (!building_) return;
    builder_.let_go();
    building_ = on_thing_ = new_thing_ = false;
    while (!stack_.empty() && stack_.back().page != Page::Challenge) stack_.pop_back();
    if (unsaved()) save();
}

void Editor::begin_thing(const Which& which, Thing thing) {
    which_ = which;
    thing_ = std::move(thing);
    on_thing_ = true;
    ally_ = thing_.what == Thing::What::Placed && thing_.placed.ally;
    object_ = Group{};
    object_.oclass = thing_.piece.oclass;
    object_.level = thing_.piece.level;
}

void Editor::show_thing(const Which& which) {
    begin_thing(which, which ? builder_.at(which) : builder_.hand());
    if (which && building_) builder_.go(thing_.spot());
    go(Page::Thing);
}

// Somebody new, or something: chosen from the list, and then in hand.
void Editor::put_in(Thing thing) {
    if (builder_.carrying()) {
        message_ = "Put down what is in hand first.";
        return;
    }
    begin_thing({}, std::move(thing));
    new_thing_ = true;
    object_.oclass = kFirstObject;
    object_.level = kArenaLevel;
    if (thing_.what == Thing::What::Piece && search_.show == 0) search_.show = 1;
    go(Page::Thing);
    open_list();
}

Thing Editor::somebody(bool ally) {
    Thing thing;
    thing.what = Thing::What::Placed;
    thing.placed.ally = ally;
    if (ally) {
        thing.placed.group.oclass = allies()[0].oclass;
        thing.placed.group.level = allies()[0].level;
    }
    thing.placed.group.required = false;
    return thing;
}

// ---- beside the course

std::vector<Editor::Row> Editor::about(const Which& which) {
    begin_thing(which, which ? builder_.at(which) : builder_.hand());
    beside_ = true;
    std::vector<Row> list = thing_rows();
    beside_ = false;
    return list;
}

std::vector<Editor::Row> Editor::about_course() {
    on_thing_ = false;
    std::vector<Row> list;
    const auto words = [&list](const char* label, std::string& text, int most, const char* note) {
        Row row;
        row.label = label;
        row.value = text;
        row.note = note;
        row.text = &text;
        row.most = most;
        list.push_back(std::move(row));
    };
    words("Name", challenge_.name, kNameMax, "What the arena's menu calls it.");
    words("Author", challenge_.author, kNameMax, "");
    words("Description", challenge_.description, kTextMax, "The arena's menu shows it under the picture.");
    beside_ = true;
    for (Row& row : course_rules_rows()) list.push_back(std::move(row));
    beside_ = false;
    return list;
}

void Editor::did() {
    if (on_thing_) commit_thing();
    else changed_ = true;
}

void Editor::replace(const Found& found) {
    if (!on_thing_) return;
    pick(found.oclass, found.level, found.look);
    commit_thing();
}

void Editor::take(Search::For what, const Found& found) {
    Thing thing = what == Search::For::Objects ? Thing{} : somebody(what == Search::For::Allies);
    if (what == Search::For::Objects) thing.piece.kind = PieceKind::Object;
    begin_thing({}, std::move(thing));
    replace(found);
}

// One was chosen from the list for the thing.
void Editor::picked() {
    if (thing_.what == Thing::What::Piece) {
        thing_.piece.oclass = object_.oclass;
        thing_.piece.level = object_.level;
    }
    if (!new_thing_) return;
    new_thing_ = false;
    commit_thing();
    on_thing_ = false;
    // Straight to the cursor, with it in hand.
    stack_.pop_back();
    open_ = false;
}

// What the page changed is the course's, or the hand's.
void Editor::commit_thing() {
    if (which_) {
        if (builder_.at(which_) == thing_) return;
        builder_.set(which_, thing_);
    } else if (!new_thing_ && !builder_.carrying()) {
        Thing thing = thing_;
        builder_.take(std::move(thing));
    }
}

std::vector<Editor::Row> Editor::build_rows() {
    std::vector<Row> list;
    const auto test = [this](bool here) {
        return [this, here] {
            if (const std::string wrong = here ? "" : problem(challenge_); !wrong.empty()) {
                message_ = wrong;
                return;
            }
            if (unsaved()) save();
            if (host_.test) host_.test(here);
            open_ = false;
        };
    };
    list.push_back({"Try it from here", "", true, "From the cursor. The same button that opens the editor brings you back.", test(true), {}, {}, {}});
    list.push_back({"Try it from the start", "", true, "As it is played, but for the lives.", test(false), {}, {}, {}});
    const Which there = builder_.under();
    if (there)
        list.push_back({"Change what is here", thing_name(builder_.at(there)), true, "Its ways, and how it is turned.", [this, there] { show_thing(there); }, {}, {}, {}});
    list.push_back({"In hand", thing_name(builder_.hand()), true, builder_.carrying() ? "Picked up: put it down first." : "What the next one put down is.",
                    [this] {
                        if (builder_.carrying()) message_ = "Put it down first.";
                        else show_thing({});
                    },
                    [this](int by) { builder_.next(by > 0 ? 1 : -1); }, {}, {}});
    list.push_back({"Put in an enemy", "", true, "From any planet. It waits where you put it until the player is near.", [this] { put_in(somebody(false)); }, {}, {}, {}});
    list.push_back({"Put in an ally", "", true, "Someone on the player's side, from any planet.", [this] { put_in(somebody(true)); }, {}, {}, {}, true});
    list.push_back({"Put in an object", "", true, "Any moby of any level, to stand there or to stand on.",
                    [this] {
                        Thing thing;
                        thing.piece.kind = PieceKind::Object;
                        put_in(std::move(thing));
                    },
                    {}, {}, {}});
    const auto mark = [this](Thing::What what) {
        return [this, what] {
            builder_.put_mark(what);
            open_ = false;
        };
    };
    list.push_back({"A checkpoint here", "", true, "Where the player goes on after a fall.", mark(Thing::What::Checkpoint), {}, {}, {}});
    list.push_back({"The finish here", "", true, place(challenge_.course->finish) + " now.", mark(Thing::What::Finish), {}, {}, {}});
    list.push_back({"The start here", "", true, place(challenge_.course->start) + " now.", mark(Thing::What::Start), {}, {}, {}});
    list.push_back({"Grid", units(builder_.step()), true, "How far the cursor goes at a time. A tile is four wide.", {},
                    [this](int by) { builder_.next_step(by > 0 ? 1 : -1); }, {}, {}});
    list.push_back({"What is on it", std::to_string(builder_.all().size()), true, "All of it, as a list: choose one to go there.", [this] { go(Page::Things); }, {}, {}, {}});
    list.push_back({"Undo", "", true, "Takes back the last change.",
                    [this] {
                        builder_.undo();
                        message_ = builder_.take_note();
                    },
                    {}, {}, {}});
    list.push_back({"Save and leave", "", true, "Back to the challenge's own page.",
                    [this] {
                        builder_.let_go();
                        if (unsaved() && !save()) return;
                        open_ = false;
                        if (host_.leave) host_.leave();
                    },
                    {}, {}, {}});
    return list;
}

std::vector<Editor::Row> Editor::things_rows() {
    std::vector<Row> list;
    for (const Which& which : builder_.all()) {
        const Thing thing = builder_.at(which);
        Row row;
        row.label = thing_name(thing);
        row.value = place(thing.spot());
        row.friendly = thing.what == Thing::What::Placed && thing.placed.ally;
        if (thing.what == Thing::What::Placed) row.note = std::string("From ") + level_name(thing.placed.group.level) + ".";
        else if (thing.what == Thing::What::Piece) row.note = piece_info(thing.piece.kind).note;
        row.choose = [this, which] { show_thing(which); };
        if (which.what != Thing::What::Start && which.what != Thing::What::Finish)
            row.remove = [this, which] {
                builder_.remove(which);
                message_ = builder_.take_note();
            };
        list.push_back(std::move(row));
    }
    return list;
}

std::vector<Editor::Row> Editor::thing_rows() {
    std::vector<Row> list;
    // A number of the thing's, by steps; the shoulder buttons go ten of them.
    const auto amount = [&list](const char* label, float* value, float step, float least, float most, std::string shown, std::string note) {
        list.push_back({label, std::move(shown), true, std::move(note), {},
                        [value, step, least, most](int by) {
                            *value = std::clamp((std::round(*value / step) + static_cast<float>(by)) * step, least, most);
                        },
                        {}, {}, false, [value, least, most](float number) { *value = std::clamp(number, least, most); }, plain_number(*value)});
    };
    const auto whole = [&list](const char* label, int* value, int most, std::string shown, std::string note) {
        list.push_back({label, std::move(shown), true, std::move(note), {}, [value, most](int by) { *value = std::clamp(*value + by, 0, most); }, {}, {}, false,
                        [value, most](float number) { *value = std::clamp(static_cast<int>(number), 0, most); }, std::to_string(*value)});
    };
    if (thing_.what == Thing::What::Placed) {
        list = group_rows();
        Placed& placed = thing_.placed;
        whole("Notices", &placed.notices, kNoticesMax, units(static_cast<float>(placed.notices)) + " away",
              "How near the player has to be before it does anything. A tile is four wide.");
        whole("Goes about", &placed.roams, kRoamsMax, placed.roams ? units(static_cast<float>(placed.roams)) + " from there" : "Stays there",
              "How far it may go from its place: there is lava round most floors.");
    } else if (thing_.what == Thing::What::Piece) {
        Piece& piece = thing_.piece;
        const PieceInfo& info = piece_info(piece.kind);
        if (piece.kind == PieceKind::Object) {
            list.push_back({"Object", piece_name(piece), true, std::string(class_kind(piece.oclass)) + ", class " + class_number(piece.oclass) + ".",
                            [this] { open_list(); }, {}, {}, {}});
            list.back().picks = true;
            const std::vector<int> levels = levels_with(piece.oclass);
            list.push_back({"From", level_name(piece.level), true, "The level it is taken from.", {},
                            [this, levels](int by) {
                                if (levels.empty()) return;
                                const int at = static_cast<int>(std::find(levels.begin(), levels.end(), thing_.piece.level) - levels.begin());
                                object_.level = thing_.piece.level = levels[static_cast<std::size_t>(around(at, by, static_cast<int>(levels.size())))];
                            },
                            {}, {}});
            char scale[16];
            std::snprintf(scale, sizeof scale, "x%.2f", static_cast<double>(piece.scale));
            amount("Size", &piece.scale, 0.05f, 0.25f, 4.0f, scale, "Times its own.");
            const auto flip = [this] { thing_.piece.runs = !thing_.piece.runs; };
            list.push_back({"Does what it does", piece.runs ? "Yes" : "No", true,
                            "No: it only stands there, or goes where you send it. Yes: as in its own level, which not everything can here.", flip,
                            [flip](int) { flip(); }, {}, {}});
        } else {
            // One kind for another, where it is.
            list.push_back({"Kind", info.name, true, info.note, {},
                            [this](int by) {
                                int kind = static_cast<int>(thing_.piece.kind);
                                do kind = around(kind, by, static_cast<int>(PieceKind::Count));
                                while (static_cast<PieceKind>(kind) == PieceKind::Object);
                                thing_.piece.kind = static_cast<PieceKind>(kind);
                                if (!piece_info(thing_.piece.kind).moves) std::fill(thing_.piece.move, thing_.piece.move + 3, 0.0f);
                            },
                            {}, {}});
        }
        if (piece.kind == PieceKind::Falling) amount("Holds for", &piece.holds, 0.1f, 0.1f, 4.0f, seconds(piece.holds), "Once somebody stands on it.");
        if (piece.kind == PieceKind::Fire) {
            amount("Burns for", &piece.burns, 0.1f, 0.1f, 20.0f, seconds(piece.burns), "");
            amount("Rests for", &piece.rests, 0.1f, 0.5f, 20.0f, seconds(piece.rests), "It smokes before it burns again.");
            piece.late = std::min(piece.late, piece.rests);
            amount("First after", &piece.late, 0.1f, 0.0f, piece.rests, seconds(piece.late), "So that not all of them burn at once.");
        }
        if (info.moves) {
            const char* ways[] = {"Goes right", "Goes ahead", "Goes up"};
            for (int i = 0; i < 3; ++i)
                amount(ways[i], &piece.move[i], 0.5f, -kMotionMax, kMotionMax, piece.move[i] == 0 ? "No" : units(piece.move[i]),
                       "How far it goes, there and back, with whoever stands on it. Below 0: the other way.");
            if (piece.moving()) {
                amount("Takes", &piece.takes, 0.5f, 0.5f, kMotionMax, seconds(piece.takes), "From one end to the other.");
                amount("Waits", &piece.waits, 0.5f, 0.0f, kMotionMax, seconds(piece.waits), "At either end.");
            }
        }
    }
    Spot& spot = thing_.spot();
    list.push_back({"Faces", units(spot.turn), true, beside_ ? "Degrees to the left of straight ahead." : "Degrees to the left of straight ahead. L1 and R1 turn it by 90.", {},
                    [this](int by) { thing_.spot().turn = turned(thing_.spot().turn + static_cast<float>(by == 10 || by == -10 ? by * 9 : by * 15)); }, {}, {}, false,
                    [this](float number) { thing_.spot().turn = turned(number); }, plain_number(spot.turn)});
    if (!which_) return list;
    const char* axes[] = {"Right", "Ahead", "Up"};
    for (int i = 0; i < 3; ++i) amount(axes[i], &spot.at[i], 0.5f, kCourseLeast[i], kCourseMost[i], units(spot.at[i]), "Where it is, from the start pad's middle.");
    if (!beside_ && which_.what != Thing::What::Start && which_.what != Thing::What::Finish)
        list.push_back({"Take it away", "", true, "",
                        [this] {
                            const Which gone = which_;
                            on_thing_ = false;
                            stack_.pop_back();
                            builder_.remove(gone);
                            message_ = builder_.take_note();
                        },
                        {}, {}, {}});
    return list;
}

std::vector<Editor::Row> Editor::course_rules_rows() {
    Rules& rules = challenge_.rules;
    std::vector<Row> list;
    const auto flag = [&](const char* label, bool& value, const char* note) {
        bool* at = &value;
        const auto flip = [this, at] {
            *at = !*at;
            changed_ = true;
        };
        list.push_back({label, value ? "Yes" : "No", true, note, flip, [flip](int) { flip(); }, {}, {}});
    };
    const bool ratchet = rules.hero == Hero::Ratchet;
    list.push_back({"Hero", ratchet ? "Ratchet" : rules.hero == Hero::Clank ? "Clank" : "Giant Clank", true, "Who the player is. Clank has no weapons, and jumps less far.", {},
                    [this](int by) {
                        challenge_.rules.hero = static_cast<Hero>(around(static_cast<int>(challenge_.rules.hero), by, 3));
                        changed_ = true;
                    },
                    {}, {}});
    const int lives = challenge_.course->lives;
    list.push_back({"Lives", lives ? std::to_string(lives) : "Unlimited", true, "How often the player may fall or be beaten. They go on from the last checkpoint.", {},
                    [this](int by) {
                        challenge_.course->lives = std::clamp(challenge_.course->lives + by, 0, kLivesMax);
                        changed_ = true;
                    },
                    {}, {}});
    char time[16];
    std::snprintf(time, sizeof time, "%d:%02d", rules.time_limit / 60, rules.time_limit % 60);
    list.push_back({"Time limit", rules.time_limit ? time : "None", true, beside_ ? "In seconds." : "L1 and R1 step by minutes.", {},
                    [this](int by) {
                        challenge_.rules.time_limit = std::clamp(challenge_.rules.time_limit + (by == 10 || by == -10 ? by * 6 : by * 10), 0, kTimeMax);
                        changed_ = true;
                    },
                    {}, {}, false,
                    [this](float number) {
                        challenge_.rules.time_limit = std::clamp(static_cast<int>(number), 0, kTimeMax);
                        changed_ = true;
                    },
                    std::to_string(rules.time_limit)});
    flag("No damage", rules.no_damage, "One hit and the course is over.");
    flag("Health drains", rules.health_drain, "Your health runs down on the way.");
    list.push_back({"Weapon", ratchet ? weapon_name(rules.weapon) : "Ratchet only", ratchet, "The only weapon allowed.", {},
                    [this](int by) {
                        const auto& all = weapons();
                        int at = 0;
                        for (std::size_t i = 0; i < all.size(); ++i)
                            if (all[i].item == challenge_.rules.weapon) at = static_cast<int>(i);
                        challenge_.rules.weapon = all[static_cast<std::size_t>(around(at, by, static_cast<int>(all.size())))].item;
                        changed_ = true;
                    },
                    {}, {}});
    return list;
}

}  // namespace annihilation
