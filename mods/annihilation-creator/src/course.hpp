// A course: a challenge that is a way to go instead of rounds to win, as eight of the arena's own are. What
// it is made of and where all of it stands. No game in here (track.cpp builds one).
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "group.hpp"

namespace annihilation {

inline constexpr int kPiecesMax = 200;       // with the enemies, within what the level has room for
inline constexpr int kPlacedMax = 250;       // enemies and allies,
inline constexpr int kPlacedAtOnce = 30;     // and as many as the game has at once: those nearest to the hero
inline constexpr int kCheckpointsMax = 10;
inline constexpr int kLivesMax = 99;
inline constexpr int kObjectivesMax = 20;
inline constexpr int kTimesMax = 99;         // one that comes again
inline constexpr int kWithinLeast = 2, kWithinMost = 40;  // units
inline constexpr int kHoldMost = 600;        // seconds
inline constexpr int kOrderMax = 60;         // letters of what the player is told to do
inline constexpr int kNoticesMax = 100;      // units
inline constexpr int kRoamsMax = 60;
inline constexpr int kStopsMax = 5;          // where a dropship lets some down, after its own place
inline constexpr int kMarksMax = 40;         // of one that comes again, or of a dropship's crew
inline constexpr int kMarkMost = 4095;
inline constexpr float kSceneryLeast = 0.1f, kSceneryMost = 5.0f;  // times its own size
inline constexpr float kMotionMax = 60.0f;   // units, and seconds
// How far a course goes from where it starts: the canyon's walls, its lava and its roof.
// A tower may rise out of the lava. On another planet it is from where its hero starts to anywhere on it.
struct Bounds {
    float least[3], most[3];
    float lowest;        // for scenery
};
const Bounds& bounds_of(int planet);

// A place on the course, in the game's units: to the right, ahead and up from where the arena's own courses
// start, which is the pad in the canyon; and the way it faces, in degrees to the left of straight ahead. A
// floor's place is the middle of its top, everything else's where it stands.
struct Spot {
    float at[3] = {0, 0, 0};
    float turn = 0;

    bool operator==(const Spot& o) const { return at[0] == o.at[0] && at[1] == o.at[1] && at[2] == o.at[2] && turn == o.turn; }
};

enum class PieceKind {
    Floor, Round, Falling, Fire, Block, Wall, Gate, Object, WoodenCrate, AmmoCrate, NanotechCrate, MetalCrate, ExplosiveCrate, Barricade, Scenery, Count,
};

// What a level's scenery is of: a building or a rock, a tie as the level files call it; a plant or another
// small thing, a shrub; or an area, a square of the ground with all that stands there (area.hpp).
enum class ScenerySort { Structure, Detail, Area };

// What there is to know of a kind.
struct PieceInfo {
    const char* key;      // in the file
    const char* name;
    const char* note;
    int oclass, level;    // the moby it is
    float size[3];        // before it is turned
    float lift;           // from its spot up to the moby's own place
    float turn;           // the moby's own, when its spot faces ahead
    bool moves;           // whether it can go to and fro
};
const PieceInfo& piece_info(PieceKind kind);

struct Piece {
    PieceKind kind = PieceKind::Floor;
    Spot spot;
    // Of an object, any moby of any level: which, and how big. It stands still unless it `runs`. Of a
    // barricade the level only, for that planet's own; 0 for Marcadia's. Of scenery,
    // any level's as well (scenery.hpp): its number there, and whether anybody can stand on it.
    int oclass = 0, level = 0;
    float scale = 1.0f;
    float tilt = 0, lean = 0;  // and in degrees, how far it is laid back round its right, and over round its front
    bool runs = false;
    ScenerySort sort = ScenerySort::Structure;
    bool solid = true;
    int look = 0;         // of somebody shown as an object while the course is built: Group's
    // Of a falling floor: how long it holds, in seconds.
    float holds = 1.0f;
    // Of a fire floor: how long it burns and rests, and how long before it first burns.
    float burns = 1.0f, rests = 1.5f, late = 0.0f;
    // To and fro: how far it goes, how long that takes and how long it waits at either end.
    float move[3] = {0, 0, 0};
    float takes = 3.0f, waits = 1.0f;
    bool moving() const { return move[0] != 0 || move[1] != 0 || move[2] != 0; }

    bool operator==(const Piece& o) const {
        return kind == o.kind && spot == o.spot && oclass == o.oclass && level == o.level && scale == o.scale && tilt == o.tilt && lean == o.lean && runs == o.runs && sort == o.sort &&
               solid == o.solid && look == o.look &&
               holds == o.holds && burns == o.burns && rests == o.rests && late == o.late && move[0] == o.move[0] && move[1] == o.move[1] &&
               move[2] == o.move[2] && takes == o.takes && waits == o.waits;
    }
};
// The moby it is, and its level.
int piece_class(const Piece& piece);
int piece_level(const Piece& piece);
std::string piece_name(const Piece& piece);
// What shows a checkpoint, and the finish.
Piece mark_of(const Spot& spot, bool finish);

// Somebody waiting on the course, of any level. Its group counts one.
struct Placed {
    Group group;
    bool ally = false;
    Spot spot;
    int notices = 25;     // units from the hero at which it wakes
    int roams = 6;        // units from its place that it goes, 0 for one that stays there
    bool teleports = false;  // it is not there until then, and comes out of a light
    int objective = 0;    // it is not there before this one of the course's, from 1 on; 0 for one that is there from the start
    int times = 1;        // how often it comes, each time once the one before is gone; 0 for as long as its objective lasts
    std::vector<Spot> stops;  // of a dropship: where else it lets its crew down, one after another; the first is its spot
    // Of one from a mission of the game's: the marks it comes at there, one each time it comes, or of a dropship one
    // for each of its crew; and of a saucer those of whom it lets down on its way. They say how it goes about
    // (marks.hpp), unless it is to do so freely.
    std::vector<int> marks, drops;
    bool freely = false;

    bool operator==(const Placed& o) const {
        return group == o.group && ally == o.ally && spot == o.spot && notices == o.notices && roams == o.roams && teleports == o.teleports && objective == o.objective &&
               times == o.times && stops == o.stops && marks == o.marks && drops == o.drops && freely == o.freely;
    }
    // Whether it is there from the start: a dropship flies in.
    bool waits() const { return !teleports && objective == 0 && !brings_crew(group.oclass); }
    // Whether an objective waits for its end: not when there is none.
    bool counts() const { return !ally && group.required && times > 0; }
};

// What the hero has to do on a course, one after another, as in the Rangers' missions. With any, the course is
// won after the last, and has no finish of its own.
struct Objective {
    enum class Goal {
        Reach,   // go there
        Defeat,  // everyone who came with it or before, and has to be defeated
        Hold,    // stay alive for so long
    };
    Goal goal = Goal::Reach;
    Spot spot;            // where it is: a light shows the way
    int within = 5;       // units from there that are near enough
    int seconds = 30;     // to hold out
    std::string order;    // what the player reads, "" for what the goal is called

    bool operator==(const Objective& o) const { return goal == o.goal && spot == o.spot && within == o.within && seconds == o.seconds && order == o.order; }
};
const char* goal_name(Objective::Goal goal);
std::string order_of(const Objective& objective);

struct Course {
    int planet = 0;       // the level it is on, 0 for the arena's own canyon
    Spot start;
    Spot finish;
    std::vector<Spot> checkpoints;
    int lives = 0;        // how often the hero may fall before it is over, 0 for as often as it takes
    std::vector<Piece> pieces;
    std::vector<Placed> placed;
    std::vector<Objective> objectives;
    std::optional<bool> all_over;  // whether a hero who dies begins it again; none: as it is usual for one of its kind

    // A mission starts over with everybody in it, as the game's own do; else the hero goes on from the last checkpoint.
    bool starts_over() const { return all_over.value_or(!objectives.empty()); }
};

// A few floors to begin with.
Course new_course();

// The objective at `index`, from 0, is somewhere else in their order, or gone with to = -1; who comes with
// one still does.
void move_objective(Course& course, int index, int to);

// The nearest of 0 to 359 degrees.
float turned(float degrees);

// It goes to another planet, or to the canyon with 0; all that is on it stays as far from its start, or as far
// as there is room.
void move_to(Course& course, int planet);
// The planets there are for that, and what the player reads of one or of none.
const std::vector<int>& course_planets();
const char* place_name(int planet);

// Why the course cannot be run as it is, or "".
std::string course_problem(const Course& course);

}  // namespace annihilation
