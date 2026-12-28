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
    CHECK(others == static_cast<int>(PieceKind::Count) - 2 + 3);
    CHECK(builder.hand().spot().turn == 15.0f);
}

}  // namespace

int main() {
    the_cursor();
    placing();
    one_on_another();
    what_is_chosen();
    the_marks();
    what_is_next();
    return result("builder_test");
}
