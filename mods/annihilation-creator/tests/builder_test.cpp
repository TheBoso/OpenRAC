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
    for (int i = 0; i < 3; ++i) CHECK(builder.cursor().at[i] == kCourseMost[i]);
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
    // Every piece but an object, and the three marks.
    CHECK(others == static_cast<int>(PieceKind::Count) - 1 + 3);
    CHECK(builder.hand().spot().turn == 15.0f);
}

}  // namespace

int main() {
    the_cursor();
    placing();
    one_on_another();
    the_marks();
    what_is_next();
    return result("builder_test");
}
