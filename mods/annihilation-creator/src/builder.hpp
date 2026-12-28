// Building a course: the place under the cursor, what is in hand there, and putting things down, picking
// them up, turning, copying and taking them away again. It knows nothing of the game or of the pages:
// workshop.cpp moves it with the pad and shows it, and the editor has its menu.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "course.hpp"

namespace annihilation {

// Any of what a course has. Its place and turn are its own.
struct Thing {
    enum class What { Piece, Placed, Checkpoint, Start, Finish, Objective, Stop };
    What what = What::Piece;
    Piece piece;
    Placed placed;
    annihilation::Objective objective;
    Spot mark;              // of the others
    int of = 0;             // of a stop, where a dropship lets some down after its own place: which of those placed that is
    Spot& spot() { return what == What::Piece ? piece.spot : what == What::Placed ? placed.spot : what == What::Objective ? objective.spot : mark; }
    const Spot& spot() const { return const_cast<Thing*>(this)->spot(); }
    // Whether it is something to stand on.
    bool floor() const;
    // How low it may be.
    float lowest(const Bounds& bounds) const { return what == What::Piece && piece.kind == PieceKind::Scenery ? bounds.lowest : bounds.least[2]; }
    bool operator==(const Thing& o) const {
        return what == o.what && (what == What::Piece ? piece == o.piece : what == What::Placed ? placed == o.placed : what == What::Objective ? objective == o.objective : mark == o.mark && of == o.of);
    }
};
std::string thing_name(const Thing& thing);
// Whether there is always one, and only one.
inline bool single(Thing::What what) { return what == Thing::What::Start || what == Thing::What::Finish; }

// Which of the course's things: the index is of its list, and 0 for the start and the finish. The stops are one
// list, of the first dropship and then of the next.
struct Which {
    Thing::What what = Thing::What::Piece;
    int index = -1;         // -1 for nothing
    explicit operator bool() const { return index >= 0; }
    bool operator==(const Which& o) const { return index == o.index && (index < 0 || what == o.what); }
};

class Builder {
public:
    // Builds on this course, which has to stay where it is until end().
    void begin(Course& course);
    void end() { course_ = nullptr; }
    bool on() const { return course_ != nullptr; }
    const Course& course() const { return *course_; }
    const Bounds& bounds() const { return bounds_of(course_ ? course_->planet : 0); }

    // The cursor: where what is in hand goes.
    const Spot& cursor() const { return cursor_; }
    // By so many steps to the right, ahead and up. Across, the steps meet the grid's lines.
    void move(int right, int ahead, int up);
    void go(const Spot& spot);
    float step() const;
    void next_step(int by);

    // What is in hand, at the cursor.
    Thing hand() const;
    bool carrying() const { return carrying_; }
    void take(Thing thing);
    // The next or the one before of what can be put down: the pieces, whom was last chosen, and the marks.
    void next(int by);
    void turn(int by);

    // What is at the cursor, that act(), copy() and remove() are about.
    Which under() const;
    Thing at(const Which& which) const;
    // Whether there is one: not after some were taken away.
    bool has(const Which& which) const { return which && which.index <= last(which.what).index; }
    // All there is, as the list of it shows: floors last.
    std::vector<Which> all() const;

    // Whether act() picks up what is there.
    bool lifts() const { return would_lift(under()); }
    // Puts down what is in hand; or picks up what is there, when it would go in the same place.
    bool act();
    bool copy();
    bool remove();
    bool remove(const Which& which);
    bool undo();
    // What was picked up is back where it was.
    void let_go();
    // The course, for a page that changes something on it: undo() takes that back at once with whatever
    // else is changed until the next move.
    Course& change();
    // The cursor goes along with what it is at.
    void set(const Which& which, const Thing& thing);
    void put_mark(Thing::What what);
    // One more place for the dropship at `placed` to let some down, a way on from its last: that one is chosen, and the
    // cursor is there. False when it has as many as it can.
    bool add_stop(int placed);
    // The objective at `index` is done at another place in their order.
    void reorder(int index, int to);
    // What a list of them says: an objective with its number.
    std::string name_of(const Which& which) const;

    // ---- by what is chosen, as the mouse has it (studio.hpp): the last of it is the one the rest goes by
    const std::vector<Which>& chosen() const { return chosen_; }
    bool is_chosen(const Which& which) const;
    // Only this, or nothing; `also`: as well as the rest, or no more when it is.
    void choose(const Which& which, bool also = false);
    void choose(std::vector<Which> list);
    // All the changes until this one are one for undo().
    void done() { open_change_ = false; }
    void place(const Which& which, const Spot& spot);
    // What is in hand is put down at the cursor, whatever is there, and is what is chosen then.
    bool put_down();
    // All of these are put down, and chosen.
    bool put_down(const std::vector<Thing>& things);
    bool remove_chosen();
    bool redo();
    bool can_undo() const { return !undo_.empty(); }
    bool can_redo() const { return !redo_.empty(); }

    // How often the course has been changed.
    unsigned changes() const { return changes_; }
    // What to say of the last press, once.
    std::string take_note();
    void say(std::string note) { note_ = std::move(note); }

private:
    struct State {
        Course course;
        std::vector<Which> chosen;
    };

    bool put(const Thing& thing);
    // Which dropship a stop is of, and which of its own it is; and back.
    std::pair<int, int> stop_at(int index) const;
    int stop_index(int placed, int stop) const;
    int stops() const { return stop_index(static_cast<int>(course_->placed.size()), 0); }
    Which last(Thing::What what) const;
    void take_off(const Which& which);
    void go_back(std::vector<State>& from, std::vector<State>& to);
    void keep();
    bool near(const Spot& spot) const;
    bool would_lift(const Which& there) const;

    Course* course_ = nullptr;
    Spot cursor_;
    int step_ = 2;
    Thing hand_;
    Thing before_;          // in hand before something was picked up
    bool carrying_ = false;
    int carried_ = 0;       // where in their order an objective in hand is
    std::vector<Placed> known_;     // whom was chosen, an enemy and an ally
    std::vector<Which> chosen_;
    std::vector<State> undo_, redo_;
    bool open_change_ = false;
    unsigned changes_ = 0;
    std::string note_;
};

}  // namespace annihilation
