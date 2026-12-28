#include "builder.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace annihilation {
namespace {

constexpr float kSteps[] = {0.5f, 1.0f, 2.0f, 4.0f};
constexpr float kUpStep = 0.5f;
constexpr float kNearAcross = 0.9f, kNearUp = 0.9f;  // of a thing's place, for the cursor to be at it
constexpr std::size_t kUndoMost = 60;
constexpr int kTurnStep = 15;
constexpr float kNextStop = 12.0f;           // from one place where a dropship stops to a new one

bool stands(PieceKind kind) {
    switch (kind) {
        case PieceKind::Floor: case PieceKind::Round: case PieceKind::Falling: case PieceKind::Fire: case PieceKind::Block: return false;
        default: return true;
    }
}

template <class T>
void take_out(std::vector<T>& list, int index) {
    list.erase(list.begin() + index);
}

}  // namespace

bool Thing::floor() const { return what == What::Piece && !stands(piece.kind); }

std::string thing_name(const Thing& thing) {
    switch (thing.what) {
        case Thing::What::Piece: return thing.piece.kind == PieceKind::Object && thing.piece.oclass == 0 ? "Object" : piece_name(thing.piece);
        case Thing::What::Placed: return group_name(thing.placed.group);
        case Thing::What::Checkpoint: return "Checkpoint";
        case Thing::What::Start: return "Start";
        case Thing::What::Finish: return "Finish";
        case Thing::What::Objective: return order_of(thing.objective);
        case Thing::What::Stop: return "Drop-off point";
    }
    return "";
}

void Builder::begin(Course& course) {
    course_ = &course;
    cursor_ = {};
    // Where the course has got to.
    for (const Piece& piece : course.pieces)
        if (piece.spot.at[1] > cursor_.at[1]) std::copy(piece.spot.at, piece.spot.at + 3, cursor_.at);
    if (course.pieces.empty()) cursor_.at[1] = 8.0f;
    hand_ = {};
    carrying_ = false;
    chosen_.clear();
    undo_.clear();
    redo_.clear();
    open_change_ = false;
    note_.clear();
    ++changes_;
}

float Builder::step() const { return kSteps[step_]; }

void Builder::next_step(int by) {
    const int count = static_cast<int>(std::size(kSteps));
    step_ = ((step_ + by) % count + count) % count;
}

void Builder::move(int right, int ahead, int up) {
    const int by[3] = {right, ahead, up};
    open_change_ = false;
    for (int i = 0; i < 3; ++i) {
        if (by[i] == 0) continue;
        const float each = i == 2 ? kUpStep : step(), from = cursor_.at[i] / each;
        // Off the lines, the first step is to the next of them.
        const float line = by[i] > 0 ? std::floor(from + 0.001f) : std::ceil(from - 0.001f);
        cursor_.at[i] = std::clamp((line + static_cast<float>(by[i])) * each, i == 2 ? hand_.lowest(bounds()) : bounds().least[i], bounds().most[i]);
    }
}

void Builder::go(const Spot& spot) {
    std::copy(spot.at, spot.at + 3, cursor_.at);
    open_change_ = false;
}

Thing Builder::hand() const {
    Thing thing = hand_;
    std::copy(cursor_.at, cursor_.at + 3, thing.spot().at);
    return thing;
}

void Builder::take(Thing thing) {
    if (carrying_) return;
    if (thing.what == Thing::What::Placed) {
        const auto same = std::find_if(known_.begin(), known_.end(), [&](const Placed& each) { return each.ally == thing.placed.ally; });
        if (same == known_.end()) known_.push_back(thing.placed);
        else *same = thing.placed;
    }
    hand_ = std::move(thing);
}

void Builder::next(int by) {
    if (carrying_) {
        note_ = "Put it down first.";
        return;
    }
    // In a row: the pieces, those who were chosen, the marks. An object only once it is one.
    std::vector<Thing> row;
    for (int i = 0; i < static_cast<int>(PieceKind::Count); ++i) {
        Thing each;
        each.piece.kind = static_cast<PieceKind>(i);
        if (each.piece.kind == PieceKind::Object || each.piece.kind == PieceKind::Scenery) continue;
        row.push_back(each);
    }
    if (hand_.what == Thing::What::Piece && (hand_.piece.kind == PieceKind::Object || hand_.piece.kind == PieceKind::Scenery)) row.push_back(hand_);
    for (const Placed& each : known_) {
        Thing one;
        one.what = Thing::What::Placed;
        one.placed = each;
        row.push_back(one);
    }
    for (const Thing::What what : {Thing::What::Checkpoint, Thing::What::Objective, Thing::What::Start, Thing::What::Finish}) {
        Thing each;
        each.what = what;
        row.push_back(each);
    }
    const auto here = std::find_if(row.begin(), row.end(), [this](const Thing& each) {
        return each.what == hand_.what && (each.what != Thing::What::Piece || each.piece.kind == hand_.piece.kind) &&
               (each.what != Thing::What::Placed || each.placed.ally == hand_.placed.ally);
    });
    const int count = static_cast<int>(row.size()), at = here == row.end() ? 0 : static_cast<int>(here - row.begin());
    const float turn = hand_.spot().turn;
    hand_ = row[static_cast<std::size_t>(((at + by) % count + count) % count)];
    hand_.spot().turn = turn;
}

void Builder::turn(int by) {
    float& turn = hand_.spot().turn;
    turn = turned(turn + static_cast<float>(by * kTurnStep));
}

Thing Builder::at(const Which& which) const {
    Thing thing;
    thing.what = which.what;
    const auto index = static_cast<std::size_t>(std::max(0, which.index));
    switch (which.what) {
        case Thing::What::Piece: thing.piece = course_->pieces[index]; break;
        case Thing::What::Placed: thing.placed = course_->placed[index]; break;
        case Thing::What::Checkpoint: thing.mark = course_->checkpoints[index]; break;
        case Thing::What::Start: thing.mark = course_->start; break;
        case Thing::What::Finish: thing.mark = course_->finish; break;
        case Thing::What::Objective: thing.objective = course_->objectives[index]; break;
        case Thing::What::Stop: {
            const auto [placed, stop] = stop_at(which.index);
            thing.of = placed;
            thing.mark = course_->placed[static_cast<std::size_t>(placed)].stops[static_cast<std::size_t>(stop)];
            break;
        }
    }
    return thing;
}

std::pair<int, int> Builder::stop_at(int index) const {
    for (std::size_t i = 0; i < course_->placed.size(); ++i) {
        const int count = static_cast<int>(course_->placed[i].stops.size());
        if (index < count) return {static_cast<int>(i), index};
        index -= count;
    }
    return {0, 0};
}

int Builder::stop_index(int placed, int stop) const {
    for (int i = 0; i < placed; ++i) stop += static_cast<int>(course_->placed[static_cast<std::size_t>(i)].stops.size());
    return stop;
}

bool Builder::add_stop(int placed) {
    const Placed& ship = course_->placed[static_cast<std::size_t>(placed)];
    Thing stop;
    stop.what = Thing::What::Stop;
    stop.of = placed;
    stop.mark = ship.stops.empty() ? ship.spot : ship.stops.back();
    stop.mark.at[1] = std::min(stop.mark.at[1] + kNextStop, bounds().most[1]);
    keep();
    if (!put(stop)) {
        undo_.pop_back();
        return false;
    }
    chosen_ = {{Thing::What::Stop, stop_index(placed, static_cast<int>(ship.stops.size()) - 1)}};
    go(stop.mark);
    note_ = "Drop-off point placed";
    ++changes_;
    return true;
}

std::vector<Which> Builder::all() const {
    std::vector<Which> list{{Thing::What::Start, 0}};
    // Objectives end a course without one.
    if (course_->objectives.empty()) list.push_back({Thing::What::Finish, 0});
    const auto add = [&list](Thing::What what, std::size_t count) {
        for (std::size_t i = 0; i < count; ++i) list.push_back({what, static_cast<int>(i)});
    };
    add(Thing::What::Objective, course_->objectives.size());
    add(Thing::What::Checkpoint, course_->checkpoints.size());
    add(Thing::What::Placed, course_->placed.size());
    add(Thing::What::Stop, static_cast<std::size_t>(stops()));
    for (const bool floors : {false, true})
        for (std::size_t i = 0; i < course_->pieces.size(); ++i)
            if (stands(course_->pieces[i].kind) != floors) list.push_back({Thing::What::Piece, static_cast<int>(i)});
    return list;
}

bool Builder::near(const Spot& spot) const {
    return std::hypot(spot.at[0] - cursor_.at[0], spot.at[1] - cursor_.at[1]) <= kNearAcross && std::fabs(spot.at[2] - cursor_.at[2]) <= kNearUp;
}

Which Builder::under() const {
    Which best;
    float least = 1.0e9f;
    // The nearest; of those in one place, what stands there before the floor under it.
    for (const Which& each : all()) {
        const Spot spot = at(each).spot();
        const float away = std::hypot(spot.at[0] - cursor_.at[0], spot.at[1] - cursor_.at[1]) + std::fabs(spot.at[2] - cursor_.at[2]);
        if (!near(spot) || away > least - 0.01f) continue;
        least = away;
        best = each;
    }
    return best;
}

// What stands goes on a floor, and a floor goes under what stands: there it is put down.
bool Builder::would_lift(const Which& there) const {
    if (!there || carrying_) return false;
    if (!hand_.floor() || at(there).floor()) return hand_.floor() || !at(there).floor();
    const auto here = [this](const Piece& piece) {
        Thing floor;
        floor.piece = piece;
        return floor.floor() && near(piece.spot);
    };
    return std::any_of(course_->pieces.begin(), course_->pieces.end(), here);
}

bool Builder::act() {
    const Which there = under();
    if (would_lift(there)) {
        const Thing thing = at(there);
        keep();
        // The start and the finish are always somewhere, and an objective has its place among them: they stay until they are put down.
        if (there.what == Thing::What::Stop) carried_ = stop_at(there.index).second;
        if (there.what == Thing::What::Objective) carried_ = there.index;
        else take_off(there);
        before_ = hand_;
        hand_ = thing;
        carrying_ = true;
        go(thing.spot());
        note_ = thing_name(thing) + " picked up";
        return true;
    }
    const Thing thing = hand();
    if (!carrying_) keep();
    if (!put(thing)) {
        if (!carrying_) undo_.pop_back();
        return false;
    }
    note_ = thing_name(thing) + (carrying_ ? " put down" : " placed");
    if (carrying_) hand_ = before_;
    carrying_ = false;
    ++changes_;
    return true;
}

bool Builder::put(const Thing& thing) {
    const auto full = [this](std::size_t count, int most, const char* what) {
        if (static_cast<int>(count) < most) return false;
        note_ = "There can be at most " + std::to_string(most) + " " + what + ".";
        return true;
    };
    switch (thing.what) {
        case Thing::What::Piece:
            if (full(course_->pieces.size(), kPiecesMax, "pieces")) return false;
            course_->pieces.push_back(thing.piece);
            return true;
        case Thing::What::Placed:
            if (full(course_->placed.size(), kPlacedMax, "enemies and allies")) return false;
            course_->placed.push_back(thing.placed);
            return true;
        case Thing::What::Checkpoint:
            if (full(course_->checkpoints.size(), kCheckpointsMax, "checkpoints")) return false;
            course_->checkpoints.push_back(thing.mark);
            return true;
        case Thing::What::Start: course_->start = thing.mark; return true;
        case Thing::What::Finish: course_->finish = thing.mark; return true;
        case Thing::What::Objective:
            if (carrying_) {
                course_->objectives[static_cast<std::size_t>(carried_)] = thing.objective;
                return true;
            }
            if (full(course_->objectives.size(), kObjectivesMax, "objectives")) return false;
            course_->objectives.push_back(thing.objective);
            return true;
        case Thing::What::Stop: {
            if (thing.of >= static_cast<int>(course_->placed.size()) || !brings_crew(course_->placed[static_cast<std::size_t>(thing.of)].group.oclass)) {
                note_ = "Its dropship is gone.";
                return false;
            }
            auto& list = course_->placed[static_cast<std::size_t>(thing.of)].stops;
            if (full(list.size(), kStopsMax, "drop-off points for a dropship, after its own place")) return false;
            list.insert(list.begin() + (carrying_ ? std::min(carried_, static_cast<int>(list.size())) : static_cast<int>(list.size())), thing.mark);
            return true;
        }
    }
    return false;
}

void Builder::put_mark(Thing::What what) {
    Thing mark;
    mark.what = what;
    std::copy(cursor_.at, cursor_.at + 3, mark.spot().at);
    mark.spot().turn = hand_.spot().turn;
    keep();
    if (!put(mark)) {
        undo_.pop_back();
        return;
    }
    note_ = thing_name(mark) + " placed";
    ++changes_;
}

bool Builder::copy() {
    const Which there = under();
    if (!there || carrying_) {
        note_ = carrying_ ? "Put it down first." : "Nothing here to copy.";
        return false;
    }
    take(at(there));
    note_ = thing_name(hand_) + " copied";
    return true;
}

bool Builder::remove() {
    if (carrying_) {
        // It is off the course already.
        note_ = thing_name(hand_) + " taken away";
        if (hand_.what == Thing::What::Objective) take_off({hand_.what, carried_});
        if (single(hand_.what)) note_ = thing_name(hand_) + " left where it was";
        hand_ = before_;
        carrying_ = false;
        ++changes_;
        return true;
    }
    return remove(under());
}

bool Builder::remove(const Which& which) {
    if (!which) {
        note_ = "Nothing here to take away.";
        return false;
    }
    const std::string name = thing_name(at(which));
    if (single(which.what)) {
        note_ = "A course needs its " + std::string(which.what == Thing::What::Start ? "start" : "finish") + ": pick it up to move it.";
        return false;
    }
    keep();
    take_off(which);
    note_ = name + " taken away";
    return true;
}

void Builder::keep() {
    if (undo_.size() >= kUndoMost) undo_.erase(undo_.begin());
    undo_.push_back({*course_, chosen_});
    redo_.clear();
    open_change_ = false;
    ++changes_;
}

bool Builder::undo() {
    if (undo_.empty()) {
        note_ = "Nothing to undo.";
        return false;
    }
    if (carrying_) hand_ = before_;
    carrying_ = false;
    go_back(undo_, redo_);
    note_ = "Undone";
    return true;
}

bool Builder::redo() {
    if (redo_.empty() || carrying_) {
        note_ = "Nothing to do again.";
        return false;
    }
    go_back(redo_, undo_);
    note_ = "Done again";
    return true;
}

void Builder::go_back(std::vector<State>& from, std::vector<State>& to) {
    to.push_back({*course_, chosen_});
    *course_ = std::move(from.back().course);
    chosen_ = std::move(from.back().chosen);
    from.pop_back();
    open_change_ = false;
    ++changes_;
}

// Off the course, and what is chosen is the same things still.
void Builder::take_off(const Which& which) {
    if (which.what == Thing::What::Piece) take_out(course_->pieces, which.index);
    else if (which.what == Thing::What::Stop) {
        const auto [placed, stop] = stop_at(which.index);
        take_out(course_->placed[static_cast<std::size_t>(placed)].stops, stop);
    } else if (which.what == Thing::What::Placed) {
        // Its stops go with it.
        const int from = stop_index(which.index, 0), to = stop_index(which.index + 1, 0);
        chosen_.erase(std::remove_if(chosen_.begin(), chosen_.end(), [&](const Which& each) { return each.what == Thing::What::Stop && each.index >= from && each.index < to; }), chosen_.end());
        for (Which& each : chosen_)
            if (each.what == Thing::What::Stop && each.index >= to) each.index -= to - from;
        if (hand_.what == Thing::What::Stop && hand_.of > which.index) --hand_.of;
        take_out(course_->placed, which.index);
    }
    else if (which.what == Thing::What::Checkpoint) take_out(course_->checkpoints, which.index);
    else if (which.what == Thing::What::Objective) move_objective(*course_, which.index, -1);
    else return;
    chosen_.erase(std::remove(chosen_.begin(), chosen_.end(), which), chosen_.end());
    for (Which& each : chosen_)
        if (each.what == which.what && each.index > which.index) --each.index;
}

Which Builder::last(Thing::What what) const {
    switch (what) {
        case Thing::What::Piece: return {what, static_cast<int>(course_->pieces.size()) - 1};
        case Thing::What::Placed: return {what, static_cast<int>(course_->placed.size()) - 1};
        case Thing::What::Checkpoint: return {what, static_cast<int>(course_->checkpoints.size()) - 1};
        case Thing::What::Objective: return {what, static_cast<int>(course_->objectives.size()) - 1};
        case Thing::What::Stop: return {what, stops() - 1};
        default: return {what, 0};
    }
}

bool Builder::is_chosen(const Which& which) const { return std::find(chosen_.begin(), chosen_.end(), which) != chosen_.end(); }

void Builder::choose(const Which& which, bool also) {
    open_change_ = false;
    const auto there = std::find(chosen_.begin(), chosen_.end(), which);
    if (also && there != chosen_.end()) {
        chosen_.erase(there);
        return;
    }
    if (!also) chosen_.clear();
    if (!which) return;
    chosen_.push_back(which);
    if (!carrying_) go(at(which).spot());
}

void Builder::choose(std::vector<Which> list) {
    open_change_ = false;
    chosen_ = std::move(list);
}

void Builder::place(const Which& which, const Spot& spot) {
    Thing thing = at(which);
    if (thing.spot() == spot) return;
    thing.spot() = spot;
    set(which, thing);
}

bool Builder::put_down() {
    const Thing thing = hand();
    if (!carrying_) keep();
    if (!put(thing)) {
        if (!carrying_) undo_.pop_back();
        return false;
    }
    chosen_ = {thing.what == Thing::What::Stop ? Which{thing.what, stop_index(thing.of, static_cast<int>(course_->placed[static_cast<std::size_t>(thing.of)].stops.size()) - 1)} : last(thing.what)};
    note_ = thing_name(thing) + " placed";
    if (carrying_) hand_ = before_;
    carrying_ = false;
    ++changes_;
    return true;
}

bool Builder::put_down(const std::vector<Thing>& things) {
    if (things.empty() || carrying_) return false;
    keep();
    chosen_.clear();
    std::vector<int> stopped;
    for (const Thing& thing : things) {
        // There is one start and one finish.
        if (single(thing.what)) continue;
        if (!put(thing)) break;
        // A stop is somewhere among the others: those chosen after it are further on then.
        if (thing.what != Thing::What::Stop) chosen_.push_back(last(thing.what));
        else stopped.push_back(thing.of);
    }
    for (std::size_t i = 0; i < stopped.size(); ++i) {
        const auto after = std::count(stopped.begin() + static_cast<std::ptrdiff_t>(i) + 1, stopped.end(), stopped[i]);
        chosen_.push_back({Thing::What::Stop, stop_index(stopped[i] + 1, 0) - 1 - static_cast<int>(after)});
    }
    if (chosen_.empty()) {
        go_back(undo_, redo_);
        redo_.pop_back();
        return false;
    }
    ++changes_;
    return true;
}

bool Builder::remove_chosen() {
    if (chosen_.empty()) return false;
    // The start and the finish stay.
    std::vector<Which> gone = chosen_;
    gone.erase(std::remove_if(gone.begin(), gone.end(), [](const Which& each) { return single(each.what); }), gone.end());
    if (gone.empty()) return remove(chosen_.back());
    const std::string name = gone.size() == 1 ? thing_name(at(gone[0])) : std::to_string(gone.size()) + " things";
    keep();
    // From the ends of the lists, so that the places of the others still hold; and the stops before the ships they are of.
    std::sort(gone.begin(), gone.end(), [](const Which& a, const Which& b) {
        const bool stop = a.what == Thing::What::Stop, other = b.what == Thing::What::Stop;
        return stop != other ? stop : a.index > b.index;
    });
    for (const Which& each : gone) take_off(each);
    note_ = name + " taken away";
    return true;
}

void Builder::let_go() {
    if (carrying_) undo();
}

Course& Builder::change() {
    if (!open_change_) keep();
    open_change_ = true;
    ++changes_;
    return *course_;
}

void Builder::set(const Which& which, const Thing& thing) {
    if (near(at(which).spot())) std::copy(thing.spot().at, thing.spot().at + 3, cursor_.at);
    Course& course = change();
    const auto index = static_cast<std::size_t>(std::max(0, which.index));
    switch (which.what) {
        case Thing::What::Piece: course.pieces[index] = thing.piece; break;
        case Thing::What::Placed: course.placed[index] = thing.placed; break;
        case Thing::What::Checkpoint: course.checkpoints[index] = thing.mark; break;
        case Thing::What::Start: course.start = thing.mark; break;
        case Thing::What::Finish: course.finish = thing.mark; break;
        case Thing::What::Objective: course.objectives[index] = thing.objective; break;
        case Thing::What::Stop: {
            const auto [placed, stop] = stop_at(which.index);
            course.placed[static_cast<std::size_t>(placed)].stops[static_cast<std::size_t>(stop)] = thing.mark;
            break;
        }
    }
}

void Builder::reorder(int index, int to) {
    to = std::clamp(to, 0, static_cast<int>(course_->objectives.size()) - 1);
    if (to == index) return;
    move_objective(change(), index, to);
    for (Which& each : chosen_) {
        if (each.what != Thing::What::Objective) continue;
        if (each.index == index) each.index = to;
        else if (index < each.index && each.index <= to) --each.index;
        else if (to <= each.index && each.index < index) ++each.index;
    }
}

std::string Builder::name_of(const Which& which) const {
    if (which.what == Thing::What::Stop) return thing_name(at(which)) + " " + std::to_string(stop_at(which.index).second + 2);
    return (which.what == Thing::What::Objective ? std::to_string(which.index + 1) + ". " : "") + thing_name(at(which));
}

std::string Builder::take_note() { return std::exchange(note_, ""); }

}  // namespace annihilation
