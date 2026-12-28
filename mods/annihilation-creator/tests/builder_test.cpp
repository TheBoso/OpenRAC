// Building a course, without a game: the cursor, what is in hand, and what the course has after each press.
#include "builder.hpp"
#include "check.hpp"

using namespace annihilation;

namespace {

Piece piece(PieceKind kind, float x, float y, float z = 0) {
    Piece it;
    it.kind = kind;
    it.spot = {{x, y, z}, 0};
    return it;
}

Course small() {
    Course course;
    course.finish = {{0, 20, 0}, 0};
    course.pieces = {piece(PieceKind::Floor, 0, 8)};
    return course;
}

void the_cursor() {
    Course course = small();
    Builder builder;
    builder.begin(course);
    builder.go({{0.5f, 8, 0}, 0});
    CHECK(builder.step() == 2.0f);
    // To the grid's next line first, whichever way.
    builder.move(1, 0, 0);
    CHECK(builder.cursor().at[0] == 2.0f);
    builder.go({{0.5f, 8, 0}, 0});
    builder.move(-1, 0, 0);
    CHECK(builder.cursor().at[0] == 0.0f);
    builder.move(0, 0, 1);
    CHECK(builder.cursor().at[2] == 0.5f);
    for (int i = 0; i < 1000; ++i) builder.move(1, 1, 1);
    for (int i = 0; i < 3; ++i) CHECK(builder.cursor().at[i] == bounds_of(0).most[i]);
}

void placing() {
    Course course = small();
    Builder builder;
    builder.begin(course);
    builder.go({{0, 14, 0}, 0});
    CHECK(!builder.under());
    CHECK(!builder.lifts());
    builder.turn(2);
    CHECK(builder.act());
    CHECK(course.pieces.size() == 2);
    CHECK(course.pieces[1].spot.at[1] == 14.0f);
    CHECK(course.pieces[1].spot.turn == 30.0f);
    CHECK(builder.take_note() == "Floor placed");
    CHECK(builder.take_note().empty());

    // The same press on a floor picks it up, and puts it down elsewhere.
    CHECK(builder.lifts());
    CHECK(builder.act());
    CHECK(builder.carrying());
    CHECK(course.pieces.size() == 1);
    builder.move(0, 2, 0);
    CHECK(builder.act());
    CHECK(!builder.carrying());
    CHECK(course.pieces.size() == 2);
    CHECK(course.pieces[1].spot.at[1] == 18.0f);
    CHECK(course.pieces[1].spot.turn == 30.0f);
    CHECK(builder.undo());
    CHECK(course.pieces[1].spot.at[1] == 14.0f);
    CHECK(builder.undo());
    CHECK(course.pieces == small().pieces);
    CHECK(!builder.undo());
}

void what_is_chosen() {
    Course course = small();
    Builder builder;
    builder.begin(course);
    const auto floor = [](int index) { return Which{Thing::What::Piece, index}; };
    builder.go({{0, 14, 0}, 0});
    CHECK(builder.put_down());
    builder.go({{0, 20, 0}, 0});
    CHECK(builder.put_down());
    CHECK(course.pieces.size() == 3);
    CHECK(builder.chosen() == std::vector<Which>{floor(2)});
    // On top of another as well: the mouse picks things up by choosing them.
    CHECK(builder.put_down());
    CHECK(course.pieces.size() == 4);
    CHECK(builder.undo());

    // One more, and one less.
    builder.choose(floor(0));
    builder.choose(floor(2), true);
    CHECK(builder.chosen().size() == 2);
    CHECK(builder.is_chosen(floor(0)) && !builder.is_chosen(floor(1)));
    builder.choose(floor(0), true);
    CHECK(builder.chosen() == std::vector<Which>{floor(2)});

    // A way that is dragged is one step for undo.
    for (int i = 1; i <= 5; ++i) builder.place(floor(2), {{static_cast<float>(i), 20, 0}, 0});
    builder.done();
    CHECK(course.pieces[2].spot.at[0] == 5.0f);
    builder.place(floor(2), {{5, 20, 3}, 0});
    CHECK(builder.undo());
    CHECK(course.pieces[2].spot.at[0] == 5.0f && course.pieces[2].spot.at[2] == 0.0f);
    CHECK(builder.undo());
    CHECK(course.pieces[2].spot.at[0] == 0.0f);
    CHECK(builder.redo());
    CHECK(builder.redo());
    CHECK(!builder.redo());
    CHECK(course.pieces[2].spot.at[2] == 3.0f);
    CHECK(builder.chosen() == std::vector<Which>{floor(2)});

    // What is chosen is the same thing when one before it goes.
    CHECK(builder.remove(floor(0)));
    CHECK(builder.chosen() == std::vector<Which>{floor(1)});
    CHECK(builder.undo());
    builder.choose({floor(0), {Thing::What::Finish, 0}, floor(2)});
    CHECK(builder.remove_chosen());
    CHECK(course.pieces.size() == 1);
    CHECK(course.pieces[0].spot.at[1] == 14.0f);
    builder.choose({Thing::What::Start, 0});
    CHECK(!builder.remove_chosen());

    // Copies of several at once.
    CHECK(builder.undo());
    CHECK(course.pieces.size() == 3);
    CHECK(builder.put_down({builder.at(floor(0)), builder.at({Thing::What::Start, 0}), builder.at(floor(1))}));
    CHECK(course.pieces.size() == 5);
    CHECK(builder.chosen() == (std::vector<Which>{floor(3), floor(4)}));
    const Course before = course;
    CHECK(!builder.put_down({builder.at({Thing::What::Start, 0})}));
    CHECK(course.pieces == before.pieces);
    CHECK(builder.chosen().size() == 2);
}

void one_on_another() {
    Course course = small();
    Builder builder;
    builder.begin(course);
    Thing enemy;
    enemy.what = Thing::What::Placed;
    builder.take(enemy);
    builder.go({{0, 8, 0}, 0});
    // Somebody goes on a floor; and once they are there, it is them the next press is about.
    CHECK(!builder.lifts());
    CHECK(builder.act());
    CHECK(course.placed.size() == 1);
    CHECK(builder.under().what == Thing::What::Placed);
    CHECK(builder.lifts());

    CHECK(builder.copy());
    builder.move(1, 0, 0);
    CHECK(builder.act());
    CHECK(course.placed.size() == 2);
    CHECK(builder.remove());
    CHECK(course.placed.size() == 1);

    // Taken away in hand: gone. Let go of: back where it was.
    builder.go({{0, 8, 0}, 0});
    CHECK(builder.act());
    builder.move(3, 0, 0);
    builder.let_go();
    CHECK(!builder.carrying());
    CHECK(course.placed.size() == 1);
    CHECK(course.placed[0].spot.at[0] == 0.0f);
}

void the_marks() {
    Course course = small();
    Builder builder;
    builder.begin(course);
    builder.go({{0, 20, 0}, 0});
    CHECK(builder.under().what == Thing::What::Finish);
    CHECK(!builder.remove());
    CHECK(course.finish.at[1] == 20.0f);
    builder.go({{4, 30, 1}, 0});
    builder.put_mark(Thing::What::Finish);
    CHECK(course.finish.at[0] == 4.0f && course.finish.at[1] == 30.0f && course.finish.at[2] == 1.0f);
    for (int i = 0; i < kCheckpointsMax; ++i) builder.put_mark(Thing::What::Checkpoint);
    CHECK(static_cast<int>(course.checkpoints.size()) == kCheckpointsMax);
    builder.take_note();
    builder.put_mark(Thing::What::Checkpoint);
    CHECK(static_cast<int>(course.checkpoints.size()) == kCheckpointsMax);
    CHECK(!builder.take_note().empty());
}

void what_is_next() {
    Course course = small();
    Builder builder;
    builder.begin(course);
    const Thing first = builder.hand();
    builder.turn(1);
    int others = 0;
    do {
        builder.next(1);
        ++others;
    } while (others < 100 && !(builder.hand().what == first.what && builder.hand().piece.kind == first.piece.kind));
    // Every piece but an object and scenery, and the three marks.
    CHECK(others == static_cast<int>(PieceKind::Count) - 2 + 4);
    CHECK(builder.hand().spot().turn == 15.0f);
}

void the_objectives() {
    Course course = small();
    Builder builder;
    builder.begin(course);
    const auto size = builder.all().size();
    for (int i = 0; i < 3; ++i) {
        builder.go({{0, 10.0f * static_cast<float>(i), 0}, 0});
        builder.put_mark(Thing::What::Objective);
    }
    // They end the course: no finish any more.
    CHECK(course.objectives.size() == 3 && builder.all().size() == size + 2);
    Thing somebody;
    somebody.what = Thing::What::Placed;
    somebody.placed.spot = {{4, 4, 0}, 0};
    for (int i = 0; i <= 3; ++i) {
        somebody.placed.objective = i;
        course.placed.push_back(somebody.placed);
    }
    const auto with = [&course] {
        std::string all;
        for (const Placed& each : course.placed) all += std::to_string(each.objective);
        return all;
    };
    // Picked up and put down, it is still the second.
    Thing mark;
    mark.what = Thing::What::Checkpoint;
    builder.take(mark);
    builder.go({{0, 10, 0}, 0});
    CHECK(builder.act() && builder.carrying() && builder.hand().what == Thing::What::Objective);
    builder.go({{6, 10, 0}, 0});
    CHECK(builder.act() && !builder.carrying() && course.objectives.size() == 3 && course.objectives[1].spot.at[0] == 6);
    CHECK(with() == "0123");
    // Another turn, and who comes with it still does.
    builder.choose({Thing::What::Objective, 2});
    builder.reorder(2, 0);
    CHECK(course.objectives[0].spot.at[1] == 20 && with() == "0231");
    CHECK(builder.chosen()[0] == (Which{Thing::What::Objective, 0}));
    CHECK(builder.name_of({Thing::What::Objective, 1}) == "2. Reach the target");
    builder.undo();
    CHECK(with() == "0123" && course.objectives[2].spot.at[1] == 20);
    // Gone: who came with it comes with the next, or with the last there is.
    CHECK(builder.remove({Thing::What::Objective, 0}) && with() == "0112");
    CHECK(builder.remove({Thing::What::Objective, 1}) && with() == "0111");
    CHECK(builder.remove({Thing::What::Objective, 0}) && with() == "0000");
    CHECK(builder.all()[1] == (Which{Thing::What::Finish, 0}));
    // Taken away while it is in hand.
    builder.go({{0, 30, 0}, 0});
    builder.put_mark(Thing::What::Objective);
    CHECK(builder.act() && builder.carrying() && builder.remove() && course.objectives.empty());
    for (int i = 0; i < kObjectivesMax + 1; ++i) builder.put_mark(Thing::What::Objective);
    CHECK(static_cast<int>(course.objectives.size()) == kObjectivesMax);
}

// Where a dropship lets its crew down: each a thing of its own, and gone with the ship.
void where_a_dropship_stops() {
    Course course = new_course();
    Builder builder;
    builder.begin(course);
    Placed ship, other;
    ship.group.oclass = 0x1A90;
    ship.spot = {{4, 4, 0}, 0};
    course.placed = {ship, other, ship};
    CHECK(builder.add_stop(2) && builder.add_stop(0) && builder.add_stop(0));
    CHECK(course.placed[0].stops.size() == 2 && course.placed[2].stops.size() == 1);
    CHECK(course.placed[0].stops[1].at[1] > course.placed[0].stops[0].at[1]);
    CHECK(builder.chosen().size() == 1 && builder.chosen()[0] == (Which{Thing::What::Stop, 1}));
    CHECK(builder.name_of({Thing::What::Stop, 1}) == "Drop-off point 3" && builder.name_of({Thing::What::Stop, 2}) == "Drop-off point 2");
    CHECK(builder.at({Thing::What::Stop, 2}).of == 2);
    // Moved by hand, it is still the first of the two.
    Thing mark;
    mark.what = Thing::What::Checkpoint;
    builder.take(mark);
    builder.go(course.placed[0].stops[0]);
    CHECK(builder.act() && builder.carrying() && builder.hand().what == Thing::What::Stop && course.placed[0].stops.size() == 1);
    builder.go({{40, 0, 3}, 0});
    CHECK(builder.act() && course.placed[0].stops.size() == 2 && course.placed[0].stops[0].at[0] == 40);
    // The ship is taken away with them, and what is chosen of the other stays that.
    builder.choose({Thing::What::Stop, 2});
    CHECK(builder.remove({Thing::What::Placed, 0}));
    CHECK(builder.chosen().size() == 1 && builder.chosen()[0] == (Which{Thing::What::Stop, 0}) && builder.at({Thing::What::Stop, 0}).of == 1);
    CHECK(builder.undo() && course.placed.size() == 3);
    // All at once, the ship and its own.
    builder.choose({{Thing::What::Placed, 0}, {Thing::What::Stop, 1}, {Thing::What::Stop, 0}});
    CHECK(builder.remove_chosen() && course.placed.size() == 2 && course.placed[1].stops.size() == 1);
    builder.undo();
    // Copies are of the same ship, as long as there is room.
    CHECK(builder.put_down({builder.at({Thing::What::Stop, 0}), builder.at({Thing::What::Stop, 2})}));
    CHECK(course.placed[0].stops.size() == 3 && course.placed[2].stops.size() == 2);
    CHECK(builder.chosen().size() == 2 && builder.chosen()[0] == (Which{Thing::What::Stop, 2}) && builder.chosen()[1] == (Which{Thing::What::Stop, 4}));
    while (course.placed[0].stops.size() < static_cast<std::size_t>(kStopsMax)) CHECK(builder.add_stop(0));
    CHECK(!builder.add_stop(0) && !builder.take_note().empty());
}

}  // namespace

int main() {
    where_a_dropship_stops();
    the_objectives();
    the_cursor();
    placing();
    one_on_another();
    what_is_chosen();
    the_marks();
    what_is_next();
    return result("builder_test");
}
