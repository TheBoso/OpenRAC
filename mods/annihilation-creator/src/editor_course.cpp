// The editor's pages about a course: its rules, the menu while it is built, and what is on it.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "catalogue.hpp"
#include "editor.hpp"
#include "marks.hpp"
#include "residents.hpp"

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
    add_residents(list);
    return list;
}

// While a course is built on another planet: what lives there can come too.
void Editor::add_residents(std::vector<Row>& list) {
    const int planet = challenge_.course->planet;
    if (planet == 0 || !builder_.on() || !host_.scenery) return;
    const Spot& cursor = builder_.cursor();
    const Vec place = looks_at_ ? *looks_at_ : Vec{cursor.at[0], cursor.at[1], cursor.at[2]};
    const struct {
        ResidentSort sort;
        const char *label, *note;
    } sorts[] = {
        {ResidentSort::Enemy, "Its enemies", "Those the planet has around here, where they stand there. They can be changed like any others."},
        {ResidentSort::Crate, "Its crates", "The crates the planet has around here."},
        {ResidentSort::Object, "Its objects", "What else stands around here on the planet: doors, machines, ships and people. They stand still."},
    };
    for (const auto& each : sorts) {
        const std::vector<Thing> near = residents_near(host_.scenery->residents(planet), *challenge_.course, place, each.sort);
        list.push_back({each.label, near.empty() ? "None here" : "Bring " + std::to_string(near.size()), !near.empty(), each.note,
                        [this, near] {
                            if (builder_.carrying()) message_ = "Put down what is in hand first.";
                            if (!builder_.put_down(near)) return;
                            builder_.say(std::to_string(near.size()) + (near.size() == 1 ? " is here" : " are here") + ". Undo takes them away again.");
                            changed_ = true;
                        }, {}, {}, {}});
    }
}

void Editor::did() {
    if (on_thing_) commit_thing();
    else changed_ = true;
}

void Editor::replace(const Found& found, bool crew) {
    if (!on_thing_ || (crew && ship().crew.empty())) return;
    in_crew_ = crew;
    pick(found.oclass, found.level, found.look);
    in_crew_ = false;
    commit_thing();
}

void Editor::take(Search::For what, const Found& found) {
    Thing thing = what == Search::For::Objects ? Thing{} : somebody(what == Search::For::Allies);
    if (what == Search::For::Objects) thing.piece.kind = PieceKind::Object;
    begin_thing({}, std::move(thing));
    replace(found);
}

void Editor::take(const SceneryKey& key) {
    Thing thing;
    thing.piece.kind = PieceKind::Scenery;
    begin_thing({}, std::move(thing));
    replace(key);
}

void Editor::replace(const SceneryKey& key) {
    if (!on_thing_ || thing_.what != Thing::What::Piece || thing_.piece.kind != PieceKind::Scenery) return;
    thing_.piece.level = key.level;
    thing_.piece.sort = key.sort;
    thing_.piece.oclass = key.number;
    commit_thing();
}

// The next of its planet's.
void Editor::next_scenery(int by) {
    if (!host_.scenery) return;
    const std::vector<SceneryItem>& list = host_.scenery->like(thing_.piece.level, thing_.piece.sort);
    if (list.empty()) return;
    const SceneryKey now = scenery_of(thing_.piece);
    const auto here = std::find_if(list.begin(), list.end(), [&now](const SceneryItem& item) { return item.key == now; });
    const int count = static_cast<int>(list.size()), at = here == list.end() ? 0 : static_cast<int>(here - list.begin());
    const SceneryKey next = list[static_cast<std::size_t>(((at + by) % count + count) % count)].key;
    thing_.piece.sort = next.sort;
    thing_.piece.oclass = next.number;
}

void Editor::next_planet(int by) {
    if (!host_.scenery) return;
    const std::vector<int>& levels = campaign_levels();
    int at = static_cast<int>(std::find(levels.begin(), levels.end(), thing_.piece.level) - levels.begin());
    for (std::size_t tried = 0; tried < levels.size(); ++tried) {
        at = around(at, by, static_cast<int>(levels.size()));
        const std::vector<SceneryItem>& list = host_.scenery->like(levels[static_cast<std::size_t>(at)], thing_.piece.sort);
        if (list.empty()) continue;
        thing_.piece.level = levels[static_cast<std::size_t>(at)];
        thing_.piece.sort = list[0].key.sort;
        thing_.piece.oclass = list[0].key.number;
        return;
    }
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
    list.push_back({"Put in scenery", "", host_.scenery != nullptr, "A building, a rock, a plant or a whole area of any planet.",
                    [this] {
                        if (builder_.carrying()) {
                            message_ = "Put down what is in hand first.";
                            return;
                        }
                        // The one that was in hand, or the first there is.
                        Thing thing = builder_.hand();
                        if (thing.what != Thing::What::Piece || thing.piece.kind != PieceKind::Scenery) {
                            thing = Thing{};
                            thing.piece.kind = PieceKind::Scenery;
                        }
                        begin_thing({}, std::move(thing));
                        if (thing_.piece.oclass == 0) next_planet(1);
                        commit_thing();
                        show_thing({});
                    },
                    {}, {}, {}});
    looks_at_.reset();
    add_residents(list);
    const auto mark = [this](Thing::What what) {
        return [this, what] {
            builder_.put_mark(what);
            open_ = false;
        };
    };
    list.push_back({"A checkpoint here", "", true, "Where the player goes on after a fall.", mark(Thing::What::Checkpoint), {}, {}, {}});
    list.push_back({"An objective here", "", true, "Something to do, one after another: go there, defeat everyone or hold out. Enemies can come with each.",
                    [this] {
                        const std::size_t before = challenge_.course->objectives.size();
                        builder_.put_mark(Thing::What::Objective);
                        if (challenge_.course->objectives.size() == before) message_ = builder_.take_note();
                        else show_thing({Thing::What::Objective, static_cast<int>(before)});
                    },
                    {}, {}, {}});
    if (challenge_.course->objectives.empty())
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
        row.label = builder_.name_of(which);
        row.value = place(thing.spot());
        row.friendly = thing.what == Thing::What::Placed && thing.placed.ally;
        if (thing.what == Thing::What::Placed) row.note = std::string("From ") + level_name(thing.placed.group.level) + ".";
        else if (thing.what == Thing::What::Piece) row.note = piece_info(thing.piece.kind).note;
        row.choose = [this, which] { show_thing(which); };
        if (which.what == Thing::What::Objective) row.move = [this, which](int by) { builder_.reorder(which.index, which.index + by); };
        if (!single(which.what))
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
        add_ship(list);
        Placed& placed = thing_.placed;
        const bool boss = class_kind(placed.group.oclass) == std::string("Boss");
        const auto side = [this] {
            Placed& here = thing_.placed;
            here.ally = ally_ = !here.ally;
            if (here.ally) here.group.required = false;
        };
        list.push_back({"On your side", placed.ally ? "Yes" : "No", !boss, boss ? "A boss is nobody's ally." : "Whether it fights for the player or against them: any enemy can, and any friend.", side,
                        [side](int) { side(); }, {}, {}, placed.ally});
        const bool marked = by_marks(placed, builder_.course().planet) && !brings_crew(placed.group.oclass);
        if (placed.freely || by_marks(placed, builder_.course().planet)) {
            const auto freely = [this] { thing_.placed.freely = !thing_.placed.freely; };
            list.push_back({"Goes about", placed.freely ? "Freely" : "As in the mission", true,
                            "As in the game's own mission: it takes the same paths, fights from the same places and sees as far. Or freely, straight at whom it fights.", freely, [freely](int) { freely(); }, {}, {}});
        }
        if (!marked) whole("Notices", &placed.notices, kNoticesMax, units(static_cast<float>(placed.notices)) + " away",
              "How near the player has to be before it does anything. A tile is four wide.");
        if (!marked) whole("Goes how far", &placed.roams, kRoamsMax, placed.roams ? units(static_cast<float>(placed.roams)) + " from there" : "Stays there",
              "How far it may go from its place: there is lava round most floors.");
        add_coming(list);
        const auto flip = [this] { thing_.placed.teleports = !thing_.placed.teleports; };
        if (placed.objective == 0 && !brings_crew(placed.group.oclass)) list.push_back({"Teleports in", placed.teleports ? "Yes" : "No", true,
                        "It is not there until the player is that near, and then comes out of a light. A course can have more of those.", flip,
                        [flip](int) { flip(); }, {}, {}});
    } else if (thing_.what == Thing::What::Objective) {
        list = objective_rows();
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
            amount("Tilt", &piece.tilt, 5, -180, 180, plain_number(piece.tilt) + " degrees", "Laid back, or below 0 forward.");
            amount("Lean", &piece.lean, 5, -180, 180, plain_number(piece.lean) + " degrees", "Over to a side.");
            const auto flip = [this] { thing_.piece.runs = !thing_.piece.runs; };
            list.push_back({"Does what it does", piece.runs ? "Yes" : "No", true,
                            "No: it only stands there, or goes where you send it. Yes: as in its own level, which not everything can here.", flip,
                            [flip](int) { flip(); }, {}, {}});
        } else if (piece.kind == PieceKind::Scenery) {
            const Shape* shape = host_.scenery ? host_.scenery->shape(scenery_of(piece)) : nullptr;
            std::string note = "This level's files do not have it: it is left out.";
            if (shape && piece.sort == ScenerySort::Area) note = "Its middle is at the height that most of its floor has.";
            else if (shape) note = units(shape->size[0]) + " wide, " + units(shape->size[1]) + " deep and " + units(shape->size[2]) + " high at its own size.";
            list.push_back({"Scenery", piece_name(piece), true, note, {}, [this](int by) { next_scenery(by); }, {}, {}});
            list.back().picks = true;
            const auto other = [this] {
                // The first of the other list.
                thing_.piece.sort = thing_.piece.sort == ScenerySort::Area ? ScenerySort::Structure : ScenerySort::Area;
                next_scenery(0);
            };
            if (!beside_)
                list.push_back({"Is", piece.sort == ScenerySort::Area ? "An area" : "A building or a plant", true, "A building or a plant alone, or a whole area of the planet with all that is there.", other, [other](int) { other(); }, {}, {}});
            list.push_back({"From", level_name(piece.level), true, "The planet it is taken from.", {}, [this](int by) { next_planet(by); }, {}, {}});
            char scale[16];
            std::snprintf(scale, sizeof scale, "x%.2f", static_cast<double>(piece.scale));
            amount("Size", &piece.scale, 0.05f, kSceneryLeast, kSceneryMost, scale, "Times its own.");
            const auto flip = [this] { thing_.piece.solid = !thing_.piece.solid; };
            list.push_back({"Solid", piece.solid ? "Yes" : "No", true, "Yes: it can be stood on and is in the way. No: it is only there to see.", flip, [flip](int) { flip(); }, {}, {}});
        } else {
            // One kind for another, where it is.
            list.push_back({"Kind", info.name, true, info.note, {},
                            [this](int by) {
                                int kind = static_cast<int>(thing_.piece.kind);
                                do kind = around(kind, by, static_cast<int>(PieceKind::Count));
                                while (static_cast<PieceKind>(kind) == PieceKind::Object || static_cast<PieceKind>(kind) == PieceKind::Scenery);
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
    const Bounds& bounds = builder_.bounds();
    for (int i = 0; i < 3; ++i) amount(axes[i], &spot.at[i], 0.5f, i == 2 ? thing_.lowest(bounds) : bounds.least[i], bounds.most[i], units(spot.at[i]), "Where it is, from the start pad's middle.");
    if (const Shape* shape = thing_.what == Thing::What::Piece && thing_.piece.kind == PieceKind::Scenery && thing_.piece.sort != ScenerySort::Area && host_.scenery ? host_.scenery->shape(scenery_of(thing_.piece)) : nullptr) {
        // To make a floor of its roof: how far that is up, whatever its size.
        const float high = shape->size[2] * thing_.piece.scale, top = std::round((spot.at[2] + high) * 100) / 100;
        const auto set = [this, high](float number) { thing_.spot().at[2] = std::clamp(number - high, thing_.lowest(builder_.bounds()), builder_.bounds().most[2]); };
        list.push_back({"Its top", units(top), true, "How high its highest point is. At 0 it is as high as the start pad, to walk onto.", {},
                        [set, top](int by) { set((std::round(top / 0.5f) + static_cast<float>(by)) * 0.5f); }, {}, {}, false, set, plain_number(top)});
    }
    if (!beside_ && !single(which_.what))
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

// ---- a dropship: whom it brings, how often and where

void Editor::add_crew() {
    std::vector<Group>& crew = ship().crew;
    int all = 0;
    for (const Group& each : crew) all += each.count;
    if (static_cast<int>(crew.size()) >= kCrewKindsMax || all >= kCrewMax) {
        message_ = "A dropship brings at most " + std::to_string(kCrewKindsMax) + " kinds, and " + std::to_string(kCrewMax) + " in all.";
        builder_.say(message_);
        return;
    }
    Group made;
    if (ally_) {
        made.oclass = allies()[0].oclass;
        made.level = allies()[0].level;
    }
    made.required = false;
    crew.push_back(made);
    crew_ = static_cast<int>(crew.size()) - 1;
    changed_ = true;
    if (beside_) return;
    in_crew_ = true;
    go(Page::Group);
    open_list();
}

void Editor::take_crew(int index) {
    std::vector<Group>& crew = ship().crew;
    // The last one stays: one that brings nobody is told so.
    if (crew.size() == 1) ship().loads = 0;
    else crew.erase(crew.begin() + index);
    changed_ = true;
}

void Editor::add_ship(std::vector<Row>& list) {
    Group& here = ship();
    if (in_crew_ || !brings_crew(here.oclass)) return;
    if (here.crew.empty()) here.crew = crew_of(here);
    crew_ = std::clamp(crew_, 0, static_cast<int>(here.crew.size()) - 1);
    list.push_back({"Brings some", here.loads == 0 ? "Never" : here.loads == 1 ? "Once" : std::to_string(here.loads) + " times", true,
                    "How often it lets its crew down: again once they are all beaten. Never: it only fights.", {},
                    [this](int by) {
                        ship().loads = std::clamp(ship().loads + by, 0, kLoadsMax);
                        changed_ = true;
                    },
                    {}, {}, false,
                    [this](float value) {
                        ship().loads = std::clamp(static_cast<int>(value), 0, kLoadsMax);
                        changed_ = true;
                    },
                    std::to_string(here.loads)});
    const auto flip = [this] {
        ship().leaves = !ship().leaves;
        changed_ = true;
    };
    list.push_back({"Then leaves", here.leaves ? "Yes" : "No", true, "Yes: it flies away once the last of them are out, and nobody waits for it to be shot down. No: it stays and fights.", flip,
                    [flip](int) { flip(); }, {}, {}});
    const int kinds = static_cast<int>(here.crew.size());
    if (here.loads > 0 && beside_) {
        // One kind at a time, and what a kind has as a group of its own.
        Row which;
        which.label = "Crew";
        which.note = "Whom it brings, from any planet. Choose one to change it, or another kind to come as well.";
        for (const Group& each : here.crew) which.options.push_back(std::to_string(each.count) + " " + group_name(each));
        which.value = which.options[static_cast<std::size_t>(crew_)];
        which.options.push_back("Another kind...");
        which.option = crew_;
        which.adds = which.crew = true;
        which.pick = [this, kinds](int i) {
            if (i < kinds) crew_ = i;
            else {
                beside_ = true;
                add_crew();
                beside_ = false;
            }
        };
        list.push_back(std::move(which));
        in_crew_ = true;
        std::vector<Row> rows = group_rows();
        in_crew_ = false;
        const auto in = [this](auto does) {
            return [this, does](auto... with) {
                in_crew_ = true;
                does(with...);
                in_crew_ = false;
            };
        };
        for (Row& row : rows) {
            std::string label = row.label;
            if (row.picks) label = "who";
            else if (label == "How many") label = "count";
            else label[0] = static_cast<char>(label[0] - 'A' + 'a');
            row.label = "Crew " + label;
            row.crew = true;
            if (row.choose) row.choose = in(row.choose);
            if (row.step) row.step = in(row.step);
            if (row.write) row.write = in(row.write);
            list.push_back(std::move(row));
        }
        list.push_back({"This kind", "Take it out", true, "It does not come any more.", [this] { take_crew(crew_); }, {}, {}, {}});
    } else if (here.loads > 0) {
        for (int i = 0; i < kinds; ++i) {
            const Group& each = here.crew[static_cast<std::size_t>(i)];
            Row row;
            row.label = "- " + group_name(each);
            row.value = "x" + std::to_string(each.count);
            row.friendly = ally_;
            row.note = std::string("It brings these. From ") + level_name(each.level) + ".";
            row.choose = [this, i] {
                crew_ = i;
                in_crew_ = true;
                go(Page::Group);
            };
            row.step = [this, i](int by) {
                crew_ = i;
                in_crew_ = true;
                group().count = std::clamp(group().count + by, 1, most(group()));
                in_crew_ = false;
                changed_ = true;
            };
            row.remove = [this, i] { take_crew(i); };
            list.push_back(std::move(row));
        }
        list.push_back({"Another for its crew", "", true, "From any planet: a dropship can bring several kinds.", [this] { add_crew(); }, {}, {}, {}});
    }
    if (!on_thing_ || here.loads == 0) return;
    const int stops = static_cast<int>(thing_.placed.stops.size());
    list.push_back({"Drop-off points", beside_ ? std::to_string(stops + 1) + ": add another" : std::to_string(stops + 1), static_cast<bool>(which_) && stops < kStopsMax,
                    which_ ? "Where it stops, one after another, with a share of its crew for each. The first is its own place. Choose this for one more, and move that where you want it."
                           : "The first is its own place: put it down, then it can have more.",
                    [this, beside = beside_] {
                        const bool added = builder_.add_stop(which_.index);
                        thing_ = builder_.at(which_);
                        if (beside || !added) return;
                        // Straight to the cursor, with it in hand.
                        builder_.act();
                        on_thing_ = false;
                        stack_.pop_back();
                        open_ = false;
                    },
                    {}, {}, {}});
}

// When somebody comes, and how often.
void Editor::add_coming(std::vector<Row>& list) {
    Placed& placed = thing_.placed;
    const auto& objectives = challenge_.course->objectives;
    if (!objectives.empty()) {
        Row row;
        row.label = "Comes with";
        row.note = "The objective it is not there before. Then it comes out of a light, once the player is as near as it notices.";
        row.options.push_back("The start");
        for (std::size_t i = 0; i < objectives.size(); ++i) row.options.push_back(std::to_string(i + 1) + ". " + order_of(objectives[i]));
        const int count = static_cast<int>(row.options.size());
        row.option = std::clamp(placed.objective, 0, count - 1);
        row.value = row.options[static_cast<std::size_t>(row.option)];
        const auto set = [this](int i) {
            // An objective is about those who come with it, unless the player says otherwise.
            if ((i > 0) != (thing_.placed.objective > 0)) thing_.placed.group.required = i > 0 && !thing_.placed.ally;
            thing_.placed.objective = i;
        };
        row.step = [this, set, count](int by) { set(around(thing_.placed.objective, by, count)); };
        row.pick = set;
        list.push_back(std::move(row));
    }
    const std::string often = placed.times == 1 ? "Once" : placed.times > 1 ? std::to_string(placed.times) + " times" : placed.objective > 0 ? "As long as that lasts" : "Again and again";
    list.push_back({"Comes", often, true, "Each time once the one before is gone. Below one: without end, and then nobody waits for it to be defeated.", {},
                    [this](int by) { thing_.placed.times = std::clamp(thing_.placed.times + by, 0, kTimesMax); }, {}, {}, false,
                    [this](float number) { thing_.placed.times = std::clamp(static_cast<int>(number), 0, kTimesMax); }, std::to_string(placed.times)});
    if (placed.waits()) return;
    const int delay = placed.group.delay;
    list.push_back({"Comes after", delay ? std::to_string(delay) + (delay == 1 ? " second" : " seconds") : "At once", true, "How long it is until it comes, from when it could: with its objective, or as the player is near.", {},
                    [this](int by) { thing_.placed.group.delay = std::clamp(thing_.placed.group.delay + by, 0, kDelayMax); }, {}, {}, false,
                    [this](float number) { thing_.placed.group.delay = std::clamp(static_cast<int>(number), 0, kDelayMax); }, std::to_string(delay)});
}

std::vector<Editor::Row> Editor::objective_rows() {
    using Goal = Objective::Goal;
    std::vector<Row> list;
    Objective& here = thing_.objective;
    const char* notes[] = {"The player has to come this near to where it is.", "Everyone has to be defeated who came with it or before, but for those nobody waits for.",
                           "The player has to stay alive for so long."};
    Row goal;
    goal.label = "To do";
    goal.value = goal_name(here.goal);
    goal.note = notes[static_cast<std::size_t>(here.goal)];
    goal.option = static_cast<int>(here.goal);
    for (const Goal each : {Goal::Reach, Goal::Defeat, Goal::Hold}) goal.options.push_back(goal_name(each));
    goal.pick = [this](int i) { thing_.objective.goal = static_cast<Goal>(i); };
    goal.step = [this](int by) { thing_.objective.goal = static_cast<Goal>(around(static_cast<int>(thing_.objective.goal), by, 3)); };
    list.push_back(std::move(goal));
    const auto number = [&list](const char* label, int* value, int each, int least, int most, std::string shown, const char* note) {
        list.push_back({label, std::move(shown), true, note, {}, [=](int by) { *value = std::clamp(*value + by * each, least, most); }, {}, {}, false,
                        [=](float typed) { *value = std::clamp(static_cast<int>(typed), least, most); }, std::to_string(*value)});
    };
    if (here.goal == Goal::Reach) number("Within", &here.within, 1, kWithinLeast, kWithinMost, units(static_cast<float>(here.within)), "How near is near enough. A tile is four wide.");
    if (here.goal == Goal::Hold) {
        char time[16];
        std::snprintf(time, sizeof time, "%d:%02d", here.seconds / 60, here.seconds % 60);
        number("For", &here.seconds, 5, 5, kHoldMost, time, "How long.");
    }
    Row says;
    says.label = "Says";
    says.value = order_of(here);
    says.note = "What the player reads while it is on.";
    says.text = &here.order;
    says.most = kOrderMax;
    if (!beside_) says.choose = [this] { write_text(&thing_.objective.order, kOrderMax, "Says"); };
    list.push_back(std::move(says));
    if (which_) {
        const int count = static_cast<int>(challenge_.course->objectives.size());
        list.push_back({"Its turn", std::to_string(which_.index + 1) + " of " + std::to_string(count), count > 1, "They are done one after another. Who comes with it still does.", {},
                        [this, count](int by) {
                            const int to = std::clamp(which_.index + by, 0, count - 1);
                            builder_.reorder(which_.index, to);
                            which_.index = to;
                        },
                        {}, {}});
    }
    return list;
}

// The Rangers' missions of one planet after another.
std::vector<Editor::Row> Editor::missions_rows() {
    std::vector<Row> list;
    const std::vector<int>& planets = Missions::planets();
    const int count = static_cast<int>(planets.size()), planet = planets[static_cast<std::size_t>(missions_of_)];
    list.push_back({"From", level_name(planet), true, "The planet they are on.", {}, [this, count](int by) { missions_of_ = around(missions_of_, by, count); }, {}, {}});
    const std::vector<Mission>& missions = host_.missions(planet);
    if (missions.empty()) list.push_back({"None can be read", "", false, "The player's disc or this planet's files are not where OpenRAC has them.", {}, {}, {}, {}});
    for (std::size_t i = 0; i < missions.size(); ++i) {
        const Mission& mission = missions[i];
        const std::size_t steps = mission.course.objectives.size();
        std::string note = mission.about;
        if (mission.flown) note += (note.empty() ? "" : " ") + std::string("The game has a ship for this one: here it is on foot.");
        if (note.empty()) note = "The game says nothing of it.";
        list.push_back({challenge_of(mission, planet).name, std::to_string(steps) + (steps == 1 ? " objective" : " objectives"), true, note,
                        [this, planet, i] {
                            edit(challenge_of(host_.missions(planet)[i], planet), {});
                            changed_ = true;
                        },
                        {}, {}, {}});
    }
    return list;
}

// The course goes to a planet; while it is built, undo() takes that back.
void Editor::set_place(int planet) {
    if (planet == challenge_.course->planet) return;
    Course& course = builder_.on() ? builder_.change() : *challenge_.course;
    if (host_.scenery) go_to(course, planet, [this](int of) -> const std::vector<Resident>& { return host_.scenery->residents(of); });
    else move_to(course, planet);
    changed_ = true;
}

void Editor::next_place(int by) {
    const std::vector<int>& all = course_planets();
    const auto at = static_cast<int>(std::find(all.begin(), all.end(), challenge_.course->planet) - all.begin());
    set_place(all[static_cast<std::size_t>(around(at, by, static_cast<int>(all.size())))]);
}

// Heard as it is chosen.
Editor::Row Editor::music_row() {
    const auto set = [this](int index) {
        challenge_.rules.music = music_at(index);
        changed_ = hears_ = true;
    };
    const int now = music_index(challenge_.rules.music), count = static_cast<int>(tunes().size()) + 1;
    Row row{"Music", music_name(challenge_.rules.music), true, "Of any planet, and what the arena plays by itself.", {},
            [set, now, count](int by) { set(((now + by) % count + count) % count); }, {}, {}};
    row.options = music_names();
    row.option = now;
    row.pick = set;
    return row;
}

std::vector<Editor::Row> Editor::course_rules_rows() {
    Rules& rules = challenge_.rules;
    std::vector<Row> list;
    list.push_back({"Place", place_name(challenge_.course->planet), true, "The canyon, or another planet: all of it is there, and the course starts where its hero does.", {},
                    [this](int by) { next_place(by); }, {}, {}});
    for (const int planet : course_planets()) {
        if (planet == challenge_.course->planet) list.back().option = static_cast<int>(list.back().options.size());
        list.back().options.push_back(place_name(planet));
    }
    list.back().pick = [this](int i) { set_place(course_planets()[static_cast<std::size_t>(i)]); };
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
    list.push_back({"Lives", lives ? std::to_string(lives) : "Unlimited", true, "How often the player may fall or be beaten.", {},
                    [this](int by) {
                        challenge_.course->lives = std::clamp(challenge_.course->lives + by, 0, kLivesMax);
                        changed_ = true;
                    },
                    {}, {}});
    const auto over_again = [this](int) {
        challenge_.course->all_over = !challenge_.course->starts_over();
        changed_ = true;
    };
    list.push_back({"After a death", challenge_.course->starts_over() ? "Start over" : "Go on", true, "Start over: all of it from the beginning, with everybody back. Go on: from the last checkpoint, and who is beaten stays beaten.",
                    [over_again] { over_again(1); }, over_again, {}, {}});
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
    list.push_back(music_row());
    return list;
}

}  // namespace annihilation
