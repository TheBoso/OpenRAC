#include "studio.hpp"

#include <algorithm>
#include <cmath>

#include "exact.hpp"
#include "marks.hpp"
#include "studio_look.hpp"

namespace annihilation {
namespace {

constexpr float kLookRate = 0.0032f;            // radians a pixel
constexpr float kPanRate = 0.03f;               // units a pixel
constexpr float kFly = 0.32f, kFast = 3.0f;     // units a tick
constexpr float kWheel = 2.5f;
constexpr float kClickReach = 4.0f;             // how far a press may go and still be a click
constexpr float kGrabReach = 7.0f;              // of a handle
constexpr float kFarthest = 220.0f;             // from the eye, for a place under the pointer
constexpr float kUpStep = 0.5f;
constexpr float kOverHit = 1.0f;
constexpr float kOverLava = -3.0f;
constexpr float kSmallScenery = 6.0f;          // across: such a one goes from floor to floor as an enemy does
constexpr float kFromEdge = 0.5f;               // for what stands on a floor
constexpr int kTurnStep = 15;                   // degrees
constexpr int kTurns = 3;                       // of those, each press
constexpr int kNoteTicks = 3 * 60;
constexpr float kSeesWhole = 2.0f, kBackMost = 110.0f;  // how far back from one in hand, for its width
constexpr float kLookFrom = 1.1f;               // of how big it is
constexpr float kHandle = 84.0f;                // how long a handle is on the picture
constexpr float kRingPart = 0.72f;
constexpr int kRing = 3, kAround = 40;
constexpr float kCrewRoom = 6.0f;               // round where a dropship lets its crew down

Vec axis_of(int i) { return {i == 0 ? 1.0f : 0.0f, i == 1 ? 1.0f : 0.0f, i == 2 ? 1.0f : 0.0f}; }

float to_segment(float x, float y, float x0, float y0, float x1, float y1) {
    const float dx = x1 - x0, dy = y1 - y0, whole = dx * dx + dy * dy;
    const float part = whole < 0.001f ? 0 : std::clamp(((x - x0) * dx + (y - y0) * dy) / whole, 0.0f, 1.0f);
    return std::hypot(x - x0 - dx * part, y - y0 - dy * part);
}

}  // namespace

float Studio::limited(float value, int axis) const { return std::clamp(value, builder().bounds().least[axis], builder().bounds().most[axis]); }

Spot Studio::moved(const Thing& thing, Spot spot, const Vec& by) const {
    spot.at[0] = limited(spot.at[0] + by.x, 0);
    spot.at[1] = limited(spot.at[1] + by.y, 1);
    spot.at[2] = std::clamp(spot.at[2] + by.z, thing.lowest(builder().bounds()), builder().bounds().most[2]);
    return spot;
}

Box box_of(const Thing& thing) {
    float size[3] = {2, 2, 2};
    switch (thing.what) {
        case Thing::What::Piece:
            for (int i = 0; i < 3; ++i) size[i] = piece_info(thing.piece.kind).size[i] * (thing.piece.kind == PieceKind::Object ? thing.piece.scale : 1.0f);
            break;
        case Thing::What::Placed:
            size[0] = size[1] = 1.8f * thing.placed.group.scale;
            size[2] = 2.6f * thing.placed.group.scale;
            break;
        case Thing::What::Checkpoint:
        case Thing::What::Stop: size[0] = size[1] = 2.6f; break;
        case Thing::What::Start: size[2] = 0.5f; break;
        case Thing::What::Finish:
        case Thing::What::Objective: size[0] = size[1] = 3.0f; break;
    }
    Box box;
    box.half = {size[0] / 2, size[1] / 2, size[2] / 2};
    box.middle = at_spot(thing.spot()) + Vec{0, 0, thing.floor() ? -box.half.z : box.half.z};
    box.turn = thing.spot().turn * kPi / 180.0f;
    return box;
}

Solid solid_of(const Which& which, const Piece& piece, const Shape& shape) {
    Solid solid{which, {}, &shape, at_spot(piece.spot), piece.scale};
    solid.box.half = Vec{shape.size[0], shape.size[1], shape.size[2]} * (piece.scale / 2);
    solid.box.middle = solid.at + Vec{0, 0, solid.box.half.z - shape.under * piece.scale};
    solid.box.turn = piece.spot.turn * kPi / 180.0f;
    // As thin as a leaf, it still has a block round it.
    solid.box.half = {std::max(solid.box.half.x, 0.05f), std::max(solid.box.half.y, 0.05f), std::max(solid.box.half.z, 0.05f)};
    return solid;
}

namespace {

// How far along the ray the thing is; `top`: at a place where something could stand.
std::optional<float> meets(const Ray& ray, const Solid& solid, bool* top = nullptr) {
    if (!solid.shape) return meets(ray, solid.box, top);
    const auto far = solid.shape->meets(ray, solid.at, solid.box.turn, solid.scale, top);
    return far && *far > 0.05f ? far : std::nullopt;
}

}  // namespace

void Studio::begin() {
    doing_ = Doing::Nothing;
    placing_ = replacing_ = help_ = escaped_ = false;
    field_ = {};
    popup_ = {};
    hovered_.reset();
    starts_.clear();
    list_first_ = ways_first_ = tiles_first_ = 0;
    list_shows_ = anchor_ = {};
    fresh_ = true;
    note_.clear();
    note_ticks_ = 0;
    // New floors go on where the course has got to.
    level_ = limited(builder().cursor().at[2], 2);
}

void Studio::say(const std::string& note) {
    if (note.empty()) return;
    note_ = note;
    note_ticks_ = kNoteTicks;
}

bool Studio::ctrl() const { return held(key::kCtrl) || held(key::kRightCtrl); }
bool Studio::shift() const { return held(key::kShift) || held(key::kRightShift); }
bool Studio::alt() const { return held(key::kAlt) || held(key::kRightAlt); }

bool Studio::over(float x, float y, float w, float h) const {
    return !by_pad_ && hands_.x >= x && hands_.x < x + w && hands_.y >= y && hands_.y < y + h;
}

// What takes a click has it for itself. While something is held there are none.
bool Studio::click(float x, float y, float w, float h) {
    if (!hands_.left_down || doing_ != Doing::Nothing || !over(x, y, w, h)) return false;
    hands_.left_down = false;
    return true;
}

void Studio::take_hands(const Hands& hands, const Eye& eye, const std::vector<Solid>& solids) {
    canvas_.clear();
    steer_ = {};
    tip_.clear();
    hands_ = hands;
    eye_ = eye;
    solids_ = solids;
    if (note_ticks_ > 0) --note_ticks_;
}

void Studio::show(float width, const Eye& eye, const std::vector<Solid>& solids) {
    const Exact exact;
    Hands none;
    none.width = width;
    by_pad_ = true;
    take_hands(none, eye, solids);
    doing_ = Doing::Nothing;
    placing_ = replacing_ = in_view_ = help_ = false;
    field_ = {};
    popup_ = {};
    hovered_.reset();
    // What the pad's cursor is on is what the panels are about.
    const Which there = builder().under();
    std::vector<Which> about;
    if (there) about.push_back(there);
    if (builder().chosen() != about) builder().choose(about);
    draw_course();
    draw_panels();
    by_pad_ = false;
}

void Studio::tick(const Hands& hands, const Eye& eye, const std::vector<Solid>& solids) {
    const Exact exact;
    take_hands(hands, eye, solids);
    if (builder().carrying()) placing_ = true;
    idle_ = hands.dx != 0 || hands.dy != 0 ? 0 : idle_ + 1;
    // A click anywhere ends what is typed, and then does what it does.
    if (hands_.left_down && field_.on == Field::On::Row) end_field(true);
    if (help_ && (hands_.left_down || hands_.right_down)) help_ = hands_.left_down = hands_.right_down = false;
    float area[4];
    view_area(area);
    in_view_ = !popup_.open && over(area[0], area[1], area[2], area[3]);
    if (std::exchange(fresh_, false)) look_at_chosen();
    keys();
    use_popup();
    in_view();
    draw_course();
    draw_panels();
}

// ---- the keyboard

void Studio::keys() {
    if (pressed(key::kEscape)) {
        if (!escape()) escaped_ = true;
        return;
    }
    if (typing()) {
        type();
        return;
    }
    if (popup_.open) return;
    if (doing_ == Doing::Nothing || doing_ == Doing::Look) shortcuts();
    fly();
}

// The last thing begun is ended. False when there is none.
bool Studio::escape() {
    if (field_.on == Field::On::Search && !field_.text.empty()) {
        field_.text.clear();
        search_.text.clear();
    } else if (typing()) {
        end_field(false);
    } else if (popup_.open) {
        popup_.open = false;
    } else if (help_) {
        help_ = false;
    } else if (doing_ == Doing::Move || doing_ == Doing::Axis || doing_ == Doing::Ring) {
        // Back where it was.
        for (const Start& each : starts_) builder().place(each.which, each.spot);
        drop();
        doing_ = Doing::Nothing;
    } else if (doing_ != Doing::Nothing) {
        doing_ = Doing::Nothing;
    } else if (replacing_) {
        replacing_ = false;
    } else if (placing_) {
        stop_placing();
    } else if (!builder().chosen().empty()) {
        builder().choose(Which{});
    } else {
        return false;
    }
    return true;
}

void Studio::type() {
    if (pressed(key::kEnter) || pressed(key::kTab)) {
        if (field_.on == Field::On::Search) field_ = {};
        else end_field(true);
        return;
    }
    for (const char c : hands_.typed) {
        if (std::exchange(field_.whole, false)) field_.text.clear();
        if (c == '\b') {
            while (!field_.text.empty() && (field_.text.back() & 0xC0) == 0x80) field_.text.pop_back();
            if (!field_.text.empty()) field_.text.pop_back();
        } else if (static_cast<int>(field_.text.size()) < field_.most && (!field_.number || (c >= '0' && c <= '9') || c == '.' || c == '-')) {
            field_.text += c;
        }
    }
    if (field_.on == Field::On::Search && search_.text != field_.text) {
        search_.text = field_.text;
        tiles_first_ = 0;
    }
}

void Studio::shortcuts() {
    Builder& it = builder();
    if (ctrl()) {
        if (pressed(key::kZ)) shift() ? it.redo() : it.undo();
        else if (pressed(key::kY)) it.redo();
        else if (pressed(key::kD)) duplicate();
        else if (pressed(key::kC)) copy();
        else if (pressed(key::kV)) paste();
        else if (pressed(key::kA)) it.choose(it.all());
        else if (pressed(key::kS)) say(editor_.save_now() ? "Saved." : "It could not be saved.");
        else if (pressed(key::kX)) {
            copy();
            it.remove_chosen();
        } else if (pressed(key::kF) && shift()) {
            bring_to_eye();
        } else if (pressed(key::kF)) {
            things_ = true;
            if (tab_ == Tab::Pieces || tab_ == Tab::Areas || tab_ == Tab::Scenery) tab_ = Tab::Enemies;
            panels_ = true;
            field_ = {Field::On::Search, "", search_.text, 24, false, !search_.text.empty()};
        }
        return;
    }
    if (pressed(key::kDelete) || pressed(key::kBackspace)) {
        if (placing_) stop_placing();
        else it.remove_chosen();
    }
    if (pressed(key::kR)) {
        const int by = shift() ? -kTurns : kTurns;
        if (placing_) {
            it.turn(by);
        } else {
            for (const Which& each : it.chosen()) {
                Spot spot = it.at(each).spot();
                spot.turn = turned(spot.turn + static_cast<float>(by * kTurnStep));
                it.place(each, spot);
            }
            it.done();
        }
    }
    if (pressed(key::kF)) look_at_chosen();
    if (pressed(key::kG)) it.next_step(shift() ? -1 : 1);
    if (pressed(key::kH)) help_ = !help_;
    if (pressed(key::kTab)) panels_ = !panels_;
    if (pressed(key::kB)) things_ = !things_;
    for (int i = 0; i < 9; ++i)
        if (pressed(key::kOne + i)) take_piece(i);
    if (pressed(key::kRight)) nudge(1, 0, 0);
    if (pressed(key::kLeft)) nudge(-1, 0, 0);
    if (pressed(key::kUp)) nudge(0, 1, 0);
    if (pressed(key::kDown)) nudge(0, -1, 0);
    if (pressed(key::kPageUp)) nudge(0, 0, 1);
    if (pressed(key::kPageDown)) nudge(0, 0, -1);
}

void Studio::fly() {
    if (ctrl()) return;
    const float speed = kFly * (shift() ? kFast : 1.0f);
    const auto way = [this](int more, int less) { return static_cast<float>(held(more)) - static_cast<float>(held(less)); };
    steer_.move = steer_.move + (eye_.right() * way(key::kD, key::kA) + eye_.ahead() * way(key::kW, key::kS) + Vec{0, 0, way(key::kE, key::kQ)}) * speed;
}

// By a step of the grid. The way of it that is nearest to where the eye looks is ahead. With something in
// hand, up and down are how high it is.
void Studio::nudge(int side, int ahead, int up) {
    if (placing_ || builder().chosen().empty()) {
        level_ = limited(level_ + static_cast<float>(up) * kUpStep, 2);
        return;
    }
    const int quarter = static_cast<int>(std::lround(eye_.yaw / (kPi / 2))) & 3;
    const int x[] = {1, 0, -1, 0}, y[] = {0, 1, 0, -1};
    const float step = builder().step();
    begin_move();
    move_by({static_cast<float>(x[quarter] * ahead + y[quarter] * side) * step, static_cast<float>(y[quarter] * ahead - x[quarter] * side) * step,
             static_cast<float>(up) * kUpStep});
    drop();
}

// ---- what is chosen

// As the game has it, for what has a shape the course does not know.
Box Studio::room_of(const Which& which) const {
    const Thing thing = builder().at(which);
    if (thing.what != Thing::What::Piece || thing.piece.kind == PieceKind::Object || thing.piece.kind == PieceKind::Scenery)
        for (const Solid& each : solids_)
            if (each.which == which) return each.box;
    return box_of(thing);
}

void Studio::choose(const Which& which, bool also) {
    placing_ = replacing_ = false;
    builder().let_go();
    builder().choose(which, also);
    anchor_ = which;
    if (which) level_ = limited(builder().at(which).spot().at[2], 2);
}

void Studio::choose_all(const std::vector<Which>& list, bool also) {
    placing_ = replacing_ = false;
    builder().let_go();
    std::vector<Which> chosen;
    if (also) chosen = builder().chosen();
    chosen.erase(std::remove_if(chosen.begin(), chosen.end(), [&list](const Which& each) { return std::find(list.begin(), list.end(), each) != list.end(); }), chosen.end());
    chosen.insert(chosen.end(), list.begin(), list.end());
    builder().choose(std::move(chosen));
    if (!list.empty()) level_ = limited(builder().at(list.back()).spot().at[2], 2);
}

void Studio::put_in_hand() {
    if (!placing_) builder().choose(Which{});
    placing_ = true;
    replacing_ = false;
}

void Studio::step_back() {
    const Piece& piece = builder().hand().piece;
    const Shape* shape = editor_.scenery() ? editor_.scenery()->shape(scenery_of(piece)) : nullptr;
    if (!shape) return;
    float area[4];
    view_area(area);
    const Vec along = eye_.through(area[0] + area[2] / 2, area[1] + area[3] / 2, hands_.width).along;
    const float away = std::min(std::max(shape->size[0], shape->size[1]) * piece.scale * kSeesWhole, kBackMost);
    const auto on = meets_level({eye_.at, along}, level_, 1.0e4f);
    if (!on) return;
    if (const float now = length(*on - eye_.at); now < away) steer_.go_to = *on - along * away;
}

void Studio::stop_placing() {
    builder().let_go();
    placing_ = false;
    doing_ = Doing::Nothing;
}

void Studio::look_at_chosen() {
    std::vector<Which> about = builder().chosen();
    if (about.empty()) about = builder().all();
    Vec least{1e9f, 1e9f, 1e9f}, most{-1e9f, -1e9f, -1e9f};
    const auto take_in = [&](const Vec& at, float wide) {
        least = {std::min(least.x, at.x - wide), std::min(least.y, at.y - wide), std::min(least.z, at.z)};
        most = {std::max(most.x, at.x + wide), std::max(most.y, at.y + wide), std::max(most.z, at.z)};
    };
    for (const Which& each : about) {
        // A dropship is bigger than its place, and it goes to the others.
        const Thing thing = builder().at(each);
        if (thing.what == Thing::What::Placed && brings_crew(thing.placed.group.oclass)) {
            take_in(at_spot(thing.placed.spot), kCrewRoom);
            for (const Spot& stop : thing.placed.stops) take_in(at_spot(stop), kCrewRoom);
        }
        const Box room = room_of(each);
        for (int i = 0; i < 8; ++i) {
            take_in(room.corner(i), 0);
        }
    }
    // To where it is in the middle of what the panels leave.
    float area[4];
    view_area(area);
    const float away = std::clamp(length(most - least) * kLookFrom + 5.0f, 8.0f, 90.0f);
    steer_.go_to = (least + most) * 0.5f - eye_.through(area[0] + area[2] / 2, area[1] + area[3] / 2, hands_.width).along * away;
}

void Studio::bring_to_eye() {
    if (placing_ || builder().chosen().empty()) return;
    const auto tenth = [](float value) { return std::round(value * 10) / 10; };
    begin_move();
    const Vec to{tenth(eye_.at.x), tenth(eye_.at.y), tenth(eye_.at.z)};
    move_by(to - at_spot(starts_[0].spot));
    drop();
    say("Moved to the camera. Ctrl+Z: back.");
}

void Studio::copy() {
    if (builder().chosen().empty()) return;
    copied_.clear();
    for (const Which& each : builder().chosen()) copied_.push_back(builder().at(each));
    say((copied_.size() == 1 ? thing_name(copied_[0]) : std::to_string(copied_.size()) + " things") + " copied. Ctrl+V: paste at the pointer.");
}

// Beside what they are copies of, and chosen: the next thing is to move them.
void Studio::duplicate() {
    std::vector<Thing> things;
    float across = 0;
    for (const Which& each : builder().chosen()) {
        things.push_back(builder().at(each));
        across = std::max(across, room_of(each).half.x * 2);
    }
    for (Thing& thing : things) thing.spot() = moved(thing, thing.spot(), {std::ceil(across / builder().step()) * builder().step(), 0, 0});
    if (builder().put_down(things)) say("Duplicated: drag it to its place.");
}

void Studio::paste() {
    if (copied_.empty()) return;
    std::vector<Thing> things = copied_;
    if (const auto to = in_view_ ? spot_at(eye_.through(hands_.x, hands_.y, hands_.width), things[0].floor(), false) : std::nullopt) {
        const Vec by = *to - at_spot(things[0].spot());
        for (Thing& thing : things) thing.spot() = moved(thing, thing.spot(), by);
    }
    if (builder().put_down(things)) say("Pasted.");
}

// At what is chosen, or where they look; on the nearest floor, if that is over the lava.
Spot Studio::here() const {
    float area[4];
    view_area(area);
    std::optional<Vec> at;
    if (!builder().chosen().empty()) at = at_spot(builder().at(builder().chosen().back()).spot());
    else at = spot_at(in_view_ ? eye_.through(hands_.x, hands_.y, hands_.width) : eye_.through(area[0] + area[2] / 2, area[1] + area[3] / 2, hands_.width), false, false);
    const Vec from = at ? *at : eye_.at;
    float least = 1e9f;
    Vec best = from;
    for (const Piece& piece : builder().course().pieces) {
        Thing thing;
        thing.piece = piece;
        if (!thing.floor()) continue;
        const Box box = box_of(thing);
        const float dx = from.x - box.middle.x, dy = from.y - box.middle.y, c = std::cos(box.turn), s = std::sin(box.turn);
        const float out_x = std::max(0.0f, std::fabs(dx * c + dy * s) - box.half.x), out_y = std::max(0.0f, std::fabs(dy * c - dx * s) - box.half.y);
        const float away = std::hypot(out_x, out_y) + std::fabs(from.z - box.top());
        if (away >= least) continue;
        least = away;
        best = away < 1.0f ? from : Vec{box.middle.x, box.middle.y, box.top()};
    }
    Spot spot;
    spot.at[0] = best.x;
    spot.at[1] = best.y;
    spot.at[2] = best.z;
    return spot;
}

// ---- the mouse over the course

std::optional<Which> Studio::thing_at(const Ray& ray) const {
    const Solid* best = nullptr;
    float least = kFarthest * 2;
    for (const Solid& each : solids_) {
        const auto far = meets(ray, each);
        if (!far || *far > kFarthest * 2 || (each.which && !builder().has(each.which))) continue;
        // The nearest, but one that stands in the room of a bigger one goes before it.
        const bool within = best && !best->shape && best->box.size() > each.box.size() && best->box.holds(ray.at(*far));
        const bool round = best && !each.shape && each.box.size() > best->box.size() && each.box.holds(ray.at(least));
        if (best && !within && (round || *far >= least)) continue;
        least = *far;
        best = &each;
    }
    return best && best->which ? std::optional<Which>(best->which) : std::nullopt;
}

float Studio::snapped(float value, float step) const { return alt() ? std::round(value * 10) / 10 : std::round(value / step) * step; }

std::optional<Vec> Studio::spot_at(const Ray& ray, bool floor, bool but_chosen) const {
    const float step = builder().step();
    const Solid* found = nullptr;
    float least = kFarthest;
    if (!floor)
        for (const Solid& each : solids_) {
            if ((but_chosen && builder().is_chosen(each.which)) || !carries(each)) continue;
            bool top = false;
            const auto far = meets(ray, each, &top);
            if (!far || *far >= least) continue;
            least = *far;
            found = top ? &each : nullptr;
        }
    if (found && found->shape) {
        // As high as it is on the grid, if that is about as high; or just where the pointer is.
        const Vec at = ray.at(least), over{snapped(at.x, step), snapped(at.y, step), at.z + kOverHit};
        const auto down = meets({over, {0, 0, -1}}, *found);
        return down && std::fabs(*down - kOverHit) < kOverHit ? Vec{over.x, over.y, over.z - *down} : at;
    }
    if (const Box* on = found ? &found->box : nullptr) {
        // On the floor, and not over its edge.
        const Vec at = ray.at(least);
        const float dx = snapped(at.x, step) - on->middle.x, dy = snapped(at.y, step) - on->middle.y, c = std::cos(on->turn), s = std::sin(on->turn);
        const Vec there{snapped(at.x, step), snapped(at.y, step), on->top()};
        // Where one floor meets another is no edge.
        const auto under = [&there](const Solid& each) {
            const float ax = there.x - each.box.middle.x, ay = there.y - each.box.middle.y, ac = std::cos(each.box.turn), as = std::sin(each.box.turn);
            return !each.shape && std::fabs(each.box.top() - there.z) < 0.1f && std::fabs(ax * ac + ay * as) < each.box.half.x + 0.01f && std::fabs(ay * ac - ax * as) < each.box.half.y + 0.01f;
        };
        if (std::count_if(solids_.begin(), solids_.end(), [&](const Solid& each) { return carries(each) && under(each); }) > 1) return there;
        const float room_x = std::max(0.0f, on->half.x - kFromEdge), room_y = std::max(0.0f, on->half.y - kFromEdge);
        const float x = std::clamp(dx * c + dy * s, -room_x, room_x), y = std::clamp(dy * c - dx * s, -room_y, room_y);
        return Vec{on->middle.x + x * c - y * s, on->middle.y + x * s + y * c, on->top()};
    }
    const auto at = meets_level(ray, level_, kFarthest);
    if (!at) return std::nullopt;
    return Vec{limited(snapped(at->x, step), 0), limited(snapped(at->y, step), 1), level_};
}

void Studio::in_view() {
    const Ray ray = eye_.through(hands_.x, hands_.y, hands_.width);
    hovered_ = in_view_ && !placing_ && doing_ == Doing::Nothing ? thing_at(ray) : std::nullopt;
    gone_ = doing_ == Doing::Nothing ? 0 : std::max(gone_, std::hypot(hands_.x - from_x_, hands_.y - from_y_));

    if (doing_ == Doing::Nothing && in_view_) {
        if (hands_.right_down || hands_.middle_down) {
            doing_ = hands_.right_down ? Doing::Look : Doing::Pan;
            scrub_ = 0;
        } else if (hands_.wheel != 0) {
            // Nearer to what the pointer is on; with something in hand and Ctrl, higher and lower.
            if (placing_ && ctrl()) level_ = limited(level_ + (hands_.wheel > 0 ? kUpStep : -kUpStep), 2);
            else steer_.move = steer_.move + ray.along * (hands_.wheel * kWheel * (shift() ? kFast : 1.0f));
        }
    }
    if (doing_ == Doing::Look || doing_ == Doing::Pan) {
        const bool look = doing_ == Doing::Look;
        scrub_ += std::fabs(hands_.dx) + std::fabs(hands_.dy);
        if (scrub_ > kClickReach) {
            steer_.holds_mouse = true;
            if (look) {
                steer_.turn = -hands_.dx * kLookRate;
                steer_.tilt = -hands_.dy * kLookRate;
            } else {
                steer_.move = steer_.move + eye_.right() * (-hands_.dx * kPanRate) + eye_.up() * (hands_.dy * kPanRate);
            }
        }
        if (look ? hands_.right : hands_.middle) return;
        // Only a click: enough of these.
        if (look && scrub_ <= kClickReach) {
            if (placing_) stop_placing();
            else builder().choose(Which{});
        }
        doing_ = Doing::Nothing;
        return;
    }
    if (placing_) place_hand();
    else if (hands_.left_down && in_view_) press_view();
    drag();
}

// What is in hand goes with the pointer. While the button is held, floors are laid side by side.
void Studio::place_hand() {
    const Thing hand = builder().hand();
    const bool floor = hand.floor();
    const auto at = in_view_ ? spot_at(eye_.through(hands_.x, hands_.y, hands_.width), floor, false) : std::nullopt;
    if (at) {
        Spot spot;
        spot.at[0] = at->x;
        spot.at[1] = at->y;
        spot.at[2] = at->z;
        builder().go(spot);
    }
    if (doing_ == Doing::Tile && !hands_.left) {
        // Dragged from its tile onto the course: just the one.
        doing_ = Doing::Nothing;
        if (gone_ > kClickReach && at && builder().put_down()) placing_ = false;
        return;
    }
    if (doing_ == Doing::Paint && !hands_.left) doing_ = Doing::Nothing;
    if (!at) return;
    if (hands_.left_down) {
        hands_.left_down = false;
        const bool carried = builder().carrying();
        for (const Piece& each : builder().course().pieces)
            if (!carried && floor && each.kind == hand.piece.kind && std::fabs(each.spot.at[0] - at->x) + std::fabs(each.spot.at[1] - at->y) + std::fabs(each.spot.at[2] - at->z) < 0.1f) {
                say("There is one here already.");
                doing_ = Doing::Paint;
                return;
            }
        if (!builder().put_down()) return;
        if (carried) placing_ = false;
        else if (floor) doing_ = Doing::Paint;
    } else if (doing_ == Doing::Paint) {
        const float mine = piece_info(hand.piece.kind).size[0] / 2;
        for (const Piece& each : builder().course().pieces) {
            Thing there;
            there.piece = each;
            const float apart = mine + piece_info(each.kind).size[0] / 2 - 0.05f;
            if (there.floor() && std::fabs(each.spot.at[2] - at->z) < 0.9f && std::fabs(each.spot.at[0] - at->x) < apart && std::fabs(each.spot.at[1] - at->y) < apart) return;
        }
        if (!builder().put_down()) doing_ = Doing::Nothing;
    }
}

void Studio::press_view() {
    hands_.left_down = false;
    from_x_ = hands_.x;
    from_y_ = hands_.y;
    gone_ = 0;
    const Ray ray = eye_.through(hands_.x, hands_.y, hands_.width);
    const bool also = ctrl() || shift();
    if (!builder().chosen().empty() && !also) {
        const Vec at = handles_of(builder().chosen().back());
        if (const int handle = handle_at(at); handle >= 0) {
            begin_move();
            pivot_ = at;
            axis_ = handle;
            doing_ = handle == kRing ? Doing::Ring : Doing::Axis;
            if (handle != kRing) {
                grip_at_ = nearest_along(ray, at, axis_of(handle));
            } else {
                const auto grip = meets_level(ray, at.z, kFarthest);
                grip_at_ = grip ? std::atan2(grip->y - at.y, grip->x - at.x) : 0;
            }
            return;
        }
    }
    const auto there = thing_at(ray);
    if (!there) {
        doing_ = Doing::Area;
        return;
    }
    new_choice_ = also || !builder().is_chosen(*there);
    if (new_choice_) choose(*there, also);
    if (builder().is_chosen(*there)) doing_ = Doing::Press;
}

void Studio::begin_move() {
    starts_.clear();
    const std::vector<Which>& chosen = builder().chosen();
    for (std::size_t i = chosen.size(); i-- > 0;) starts_.push_back({chosen[i], builder().at(chosen[i]).spot()});
}

void Studio::move_by(const Vec& by) {
    for (const Start& each : starts_) builder().place(each.which, moved(builder().at(each.which), each.spot, by));
}

void Studio::drop() {
    builder().done();
    if (!starts_.empty()) level_ = limited(builder().at(starts_[0].which).spot().at[2], 2);
    starts_.clear();
}

void Studio::drag() {
    const Ray ray = eye_.through(hands_.x, hands_.y, hands_.width);
    if (doing_ == Doing::Press) {
        if (!hands_.left) {
            // A click on one of several is for that one.
            if (const auto there = thing_at(ray); there && !new_choice_) choose(*there, false);
            doing_ = Doing::Nothing;
            return;
        }
        if (gone_ <= kClickReach) return;
        const Ray from = eye_.through(from_x_, from_y_, hands_.width);
        const auto held_one = thing_at(from);
        begin_move();
        if (starts_.empty()) {
            doing_ = Doing::Nothing;
            return;
        }
        // The one that is held leads.
        for (Start& each : starts_)
            if (held_one && each.which == *held_one) std::swap(starts_[0], each);
        const Vec at = at_spot(starts_[0].spot);
        // What slides is held where the pointer took it: it stays under the pointer that way.
        pivot_ = at;
        if (slides(starts_[0].which) && !builder().at(starts_[0].which).floor())
            for (const Solid& each : solids_)
                if (each.which == starts_[0].which)
                    if (const auto far = meets(from, each)) pivot_.z = from.at(*far).z;
        const auto grip = meets_level(from, pivot_.z, kFarthest);
        grip_ = grip ? *grip - at : Vec{};
        level_ = limited(at.z, 2);
        doing_ = Doing::Move;
    }
    if (doing_ == Doing::Area && !hands_.left) {
        doing_ = Doing::Nothing;
        const bool also = ctrl() || shift();
        std::vector<Which> inside;
        if (also) inside = builder().chosen();
        const float left = std::min(from_x_, hands_.x), right = std::max(from_x_, hands_.x), top = std::min(from_y_, hands_.y), bottom = std::max(from_y_, hands_.y);
        for (const Solid& each : solids_) {
            float x, y;
            if (!each.which || gone_ <= kClickReach || !eye_.shows(each.box.middle, hands_.width, x, y) || x < left || x > right || y < top || y > bottom) continue;
            if (std::find(inside.begin(), inside.end(), each.which) == inside.end()) inside.push_back(each.which);
        }
        builder().choose(std::move(inside));
    }
    if (doing_ != Doing::Move && doing_ != Doing::Axis && doing_ != Doing::Ring) return;
    if (!starts_.empty() && hands_.left) return drag_one(ray);
    drop();
    doing_ = Doing::Nothing;
}

void Studio::drag_one(const Ray& ray) {
    const Vec at = at_spot(starts_[0].spot);
    const float step = builder().step();
    if (doing_ == Doing::Move) {
        // A floor stays at its height; what stands goes over the floors, from one to another.
        std::optional<Vec> to;
        if (!slides(starts_[0].which)) {
            Ray beside = ray;
            beside.from = beside.from - Vec{grip_.x, grip_.y, 0};
            to = spot_at(beside, false, true);
        } else if (const auto on = meets_level(ray, pivot_.z, kFarthest)) {
            to = Vec{snapped(on->x - grip_.x, step), snapped(on->y - grip_.y, step), at.z};
        }
        if (to) move_by(*to - at);
    } else if (doing_ == Doing::Axis) {
        const float went = nearest_along(ray, pivot_, axis_of(axis_)) - grip_at_, was = axis_ == 0 ? at.x : axis_ == 1 ? at.y : at.z;
        if (std::fabs(went) < kFarthest) move_by(axis_of(axis_) * (snapped(was + went, axis_ == 2 ? kUpStep : step) - was));
    } else if (const auto on = meets_level(ray, pivot_.z, kFarthest)) {
        const float went = std::remainder(std::atan2(on->y - at.y, on->x - at.x) - grip_at_, 2 * kPi) * 180.0f / kPi, was = starts_[0].spot.turn;
        const float by = alt() ? std::round(went) : std::round((was + went) / kTurnStep) * kTurnStep - was;
        const float c = std::cos(by * kPi / 180.0f), s = std::sin(by * kPi / 180.0f);
        // Several go round the one that is held.
        for (const Start& each : starts_) {
            const float dx = each.spot.at[0] - at.x, dy = each.spot.at[1] - at.y;
            Spot spot = moved(builder().at(each.which), each.spot, {dx * c - dy * s - dx, dx * s + dy * c - dy, 0});
            spot.turn = turned(spot.turn + by);
            builder().place(each.which, spot);
        }
    }
}

// ---- what is drawn among the things of the course

// The handles are as long on the picture however far they are.
float Studio::handle_length(const Vec& at) const { return std::max(0.5f, eye_.depth(at)) * eye_.high * 2 * kHandle / kScreenHigh; }

Vec Studio::handles_of(const Which& which) const {
    const Thing thing = builder().at(which);
    Vec at = at_spot(thing.spot());
    if (builder().course().planet == 0 && thing.lowest(builder().bounds()) < builder().bounds().least[2]) at.z = std::max(at.z, std::min(kOverLava, room_of(which).top()));
    return at;
}

bool Studio::slides(const Which& which) const {
    const Thing thing = builder().at(which);
    if (thing.what != Thing::What::Piece || thing.piece.kind != PieceKind::Scenery) return thing.floor();
    const Box room = room_of(which);
    return std::max(room.half.x, room.half.y) > kSmallScenery / 2;
}

int Studio::handle_at(const Vec& at) const {
    float x0, y0;
    if (!eye_.shows(at, hands_.width, x0, y0)) return -1;
    const float reach = handle_length(at);
    int best = -1;
    float least = kGrabReach;
    for (int i = 0; i < 3; ++i) {
        // Not by its foot, where all three are.
        float x1, y1;
        if (!eye_.shows(at + axis_of(i) * reach, hands_.width, x1, y1)) continue;
        const float away = to_segment(hands_.x, hands_.y, x0 + (x1 - x0) * 0.25f, y0 + (y1 - y0) * 0.25f, x1, y1);
        if (away >= least) continue;
        least = away;
        best = i;
    }
    if (best >= 0) return best;
    float before_x = 0, before_y = 0;
    for (int i = 0; i <= kAround; ++i) {
        const float angle = static_cast<float>(i) * 2 * kPi / kAround;
        float x, y;
        if (!eye_.shows(at + Vec{std::cos(angle), std::sin(angle), 0} * (reach * kRingPart), hands_.width, x, y)) return -1;
        if (i > 0 && to_segment(hands_.x, hands_.y, before_x, before_y, x, y) < kGrabReach - 1) return kRing;
        before_x = x;
        before_y = y;
    }
    return -1;
}

void Studio::draw_box(const Box& box, float thick, std::uint32_t colour) {
    constexpr int kEdges[12][2] = {{0, 1}, {1, 3}, {3, 2}, {2, 0}, {4, 5}, {5, 7}, {7, 6}, {6, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    for (const auto& edge : kEdges) canvas_.world(box.corner(edge[0]), box.corner(edge[1]), thick, colour);
}

void Studio::draw_circle(const Vec& middle, float radius, float thick, std::uint32_t colour) {
    Vec before = middle + Vec{radius, 0, 0};
    for (int i = 1; i <= kAround; ++i) {
        const float angle = static_cast<float>(i) * 2 * kPi / kAround;
        const Vec now = middle + Vec{std::cos(angle) * radius, std::sin(angle) * radius, 0};
        canvas_.world(before, now, thick, colour);
        before = now;
    }
}

void Studio::draw_grid(const Vec& middle) {
    constexpr int kLines = 7;
    const float step = std::max(1.0f, builder().step()), reach = step * kLines;
    const float x = std::round(middle.x / step) * step, y = std::round(middle.y / step) * step;
    for (int i = -kLines; i <= kLines; ++i) {
        const float at = static_cast<float>(i) * step;
        const std::uint32_t colour = look::kGrid | static_cast<std::uint32_t>(96 - 9 * std::abs(i));
        canvas_.world({x + at, y - reach, middle.z}, {x + at, y + reach, middle.z}, 1.0f, colour);
        canvas_.world({x - reach, y + at, middle.z}, {x + reach, y + at, middle.z}, 1.0f, colour);
    }
}

void Studio::draw_handles() {
    if (builder().chosen().empty()) return;
    const Vec at = handles_of(builder().chosen().back());
    float x, y;
    if (!eye_.shows(at, hands_.width, x, y)) return;
    const float reach = handle_length(at);
    const bool busy = doing_ == Doing::Axis || doing_ == Doing::Ring;
    const int bright = busy ? axis_ : doing_ == Doing::Nothing && in_view_ ? handle_at(at) : -1;
    draw_circle(at, reach * kRingPart, bright == kRing ? 3.0f : 2.0f, bright == kRing ? look::kBright : look::kRing);
    for (int i = 0; i < 3; ++i) {
        const std::uint32_t colour = bright == i ? look::kBright : look::kAxes[i];
        const Vec along = axis_of(i), tip = at + along * reach, side = axis_of(i == 2 ? 0 : 1 - i) * (reach * 0.07f), neck = at + along * (reach * 0.84f);
        canvas_.world(at, tip, bright == i ? 4.5f : 3.0f, colour);
        canvas_.world(tip, neck + side, 3.0f, colour);
        canvas_.world(tip, neck - side, 3.0f, colour);
    }
    const char* tips[] = {"Drag to move right and left. Alt: off the grid.", "Drag to move ahead and back. Alt: off the grid.", "Drag to move up and down. Alt: off the grid.",
                          "Drag to turn. Alt: by single degrees."};
    if (bright >= 0) tip_ = tips[bright];
}

// From where a dropship stops first to the next, and how much room its crew takes there.
void Studio::draw_stops(const Placed& ship) {
    const Vec up{0, 0, 0.1f};
    Vec before = at_spot(ship.spot) + up;
    draw_circle(before, kCrewRoom, 1.5f, look::kWay);
    for (const Spot& each : ship.stops) {
        const Vec now = at_spot(each) + up;
        canvas_.world(before, now, 2.0f, look::kWay);
        draw_circle(now, kCrewRoom, 1.5f, look::kWay);
        before = now;
    }
}

void Studio::draw_course() {
    const std::vector<Which>& chosen = builder().chosen();
    if (placing_ && in_view_) draw_grid(at_spot(builder().cursor()));
    else if ((doing_ == Doing::Move || doing_ == Doing::Axis) && !starts_.empty()) draw_grid(at_spot(builder().at(starts_[0].which).spot()));
    if (hovered_ && !builder().is_chosen(*hovered_)) draw_box(room_of(*hovered_), 1.5f, look::kHover);
    for (const Which& each : chosen) {
        const Thing thing = builder().at(each);
        const Box room = room_of(each);
        const bool last = each == chosen.back();
        draw_box(room, last ? 2.0f : 1.5f, last ? look::kChosen : look::kAlso);
        if (thing.what == Thing::What::Piece && thing.piece.moving()) {
            // Where it goes to.
            Box there = room;
            there.middle = there.middle + Vec{thing.piece.move[0], thing.piece.move[1], thing.piece.move[2]};
            canvas_.world(room.middle, there.middle, 2.0f, look::kWay);
            draw_box(there, 1.2f, look::kWay);
        }
        if (thing.what == Thing::What::Objective && thing.objective.goal == Objective::Goal::Reach) draw_circle(at_spot(thing.objective.spot) + Vec{0, 0, 0.1f}, static_cast<float>(thing.objective.within), 1.5f, look::kRoams);
        if (thing.what == Thing::What::Stop) draw_stops(builder().course().placed[static_cast<std::size_t>(thing.of)]);
        if (thing.what == Thing::What::Placed && brings_crew(thing.placed.group.oclass)) draw_stops(thing.placed);
        if (thing.what == Thing::What::Placed && last && (brings_crew(thing.placed.group.oclass) || !by_marks(thing.placed, builder().course().planet))) {
            // How near it notices the player, and how far it goes about.
            const Vec at = at_spot(thing.placed.spot) + Vec{0, 0, 0.1f};
            draw_circle(at, static_cast<float>(thing.placed.notices), 1.5f, look::kNotices);
            if (thing.placed.roams) draw_circle(at, static_cast<float>(thing.placed.roams), 1.5f, look::kRoams);
        }
    }
    if (!by_pad_ && !placing_) draw_handles();
    if (doing_ == Doing::Area && gone_ > kClickReach) {
        const float x = std::min(from_x_, hands_.x), y = std::min(from_y_, hands_.y), w = std::fabs(hands_.x - from_x_), h = std::fabs(hands_.y - from_y_);
        canvas_.fill(x, y, w, h, look::kAreaFill);
        canvas_.frame(x, y, w, h, look::kChosen);
    }
}

}  // namespace annihilation
