#include "course.hpp"

#include <algorithm>
#include <cmath>

#include "catalogue.hpp"

namespace annihilation {
namespace {

constexpr std::ptrdiff_t kRunningMost = 62;

const PieceInfo kPieces[] = {
    {"floor", "Floor", "A plain tile, four across.", 0x197F, kArenaLevel, {4, 4, 1}, -0.5446f, 0, true},
    {"round floor", "Round floor", "The arena's lift, eight across.", 0x1D73, kArenaLevel, {8.3f, 8.3f, 0.6f}, -0.35f, 0, true},
    {"falling floor", "Falling floor", "Shakes under whoever stands on it, and drops.", 0x1A66, kArenaLevel, {4, 4, 1}, -0.5446f, 0, false},
    {"fire floor", "Fire floor", "Burns and rests in turn. It smokes before it burns.", 0x197E, kArenaLevel, {4, 4, 1}, -0.5446f, 0, false},
    {"block", "Block", "Ten long and two wide, as those that slide on the arena's courses.", 0x1982, kArenaLevel, {2, 10, 2}, -1.0f, 90, true},
    {"wall", "Wall", "Half a shutter: four wide and six high.", 0x1D7A, kArenaLevel, {4, 1, 6}, 2.6f, 90, true},
    {"gate", "Gate", "A large shutter, shut: six wide and four high.", 0x1D79, kArenaLevel, {5.8f, 1, 4}, 2.0f, 90, true},
    {"object", "Object", "Any moby of any level, standing still.", 0, 0, {2, 2, 2}, 0.0f, 0, true},
    {"wooden crate", "Wooden crate", "Bolts.", 0x1F4, kArenaLevel, {1, 1, 1}, 0.0f, 0, false},
    {"ammo crate", "Ammo crate", "Ammo for the weapons the player has.", 0x1FF, kArenaLevel, {1, 1, 1}, 0.0f, 0, false},
    {"nanotech crate", "Nanotech crate", "Health.", 0x1F5, kArenaLevel, {1, 1, 1}, 0.0f, 0, false},
    {"metal crate", "Metal crate", "Does not break by hand.", 0x1F6, 19, {1, 1, 1}, 0.0f, 0, false},
    {"explosive crate", "Explosive crate", "Counts down, and goes off.", 0x1F9, 4, {1, 1, 1}, 0.0f, 0, false},
    // A quarter of a ring round its place: the moby's own front is at one end of it.
    {"barricade", "Barricade", "Cover for whoever stands at its place. It breaks. Two at one place, a quarter turn apart, are what the Rangers have.", 0x1BAE, 4, {4.3f, 4.3f, 1}, 0.0f, 45, false},
    // A tile nobody sees has its place.
    {"scenery", "Scenery", "A building, a rock, a plant or a whole area of any planet.", 0x197F, kArenaLevel, {4, 4, 4}, 0.0f, 0, true},
};
static_assert(std::size(kPieces) == static_cast<std::size_t>(PieceKind::Count));

constexpr float kFinishApart = 6.0f;         // from the start, across

}  // namespace

const PieceInfo& piece_info(PieceKind kind) { return kPieces[static_cast<std::size_t>(kind)]; }

int piece_class(const Piece& piece) { return piece.kind == PieceKind::Object ? piece.oclass : piece_info(piece.kind).oclass; }

int piece_level(const Piece& piece) {
    const bool own = piece.kind == PieceKind::Object || (piece.kind == PieceKind::Barricade && piece.level != 0);
    return own ? piece.level : piece_info(piece.kind).level;
}

std::string piece_name(const Piece& piece) {
    if (piece.kind == PieceKind::Scenery) return (piece.sort == ScenerySort::Structure ? "Structure " : piece.sort == ScenerySort::Detail ? "Detail " : "Area ") + std::to_string(piece.oclass);
    return piece.kind == PieceKind::Object ? class_name(piece.oclass) : piece_info(piece.kind).name;
}

Piece mark_of(const Spot& spot, bool finish) {
    Piece mark;
    mark.kind = PieceKind::Object;
    mark.spot = spot;
    mark.oclass = finish ? 0x19CD : 0x10E9;  // the Phoenix's teleporter, and a ring of light from Crash Site
    mark.level = finish ? 3 : 5;
    mark.scale = finish ? 1.0f : 1.6f;
    return mark;
}

const char* goal_name(Objective::Goal goal) {
    constexpr const char* names[] = {"Go there", "Defeat them all", "Hold out"};
    return names[static_cast<std::size_t>(goal)];
}

std::string order_of(const Objective& objective) { return objective.order.empty() ? goal_name(objective.goal) : objective.order; }

void move_objective(Course& course, int index, int to) {
    auto& list = course.objectives;
    const Objective moved = list[static_cast<std::size_t>(index)];
    list.erase(list.begin() + index);
    if (to >= 0) list.insert(list.begin() + to, moved);
    for (Placed& each : course.placed) {
        if (each.objective == 0) continue;
        int now = each.objective - 1;
        if (now == index) now = to >= 0 ? to : std::min(index, static_cast<int>(list.size()) - 1);
        else {
            if (now > index) --now;
            if (to >= 0 && now >= to) ++now;
        }
        each.objective = now + 1;
    }
}

const Bounds& bounds_of(int planet) {
    static const Bounds canyon{{-105.0f, -70.0f, -4.0f}, {80.0f, 260.0f, 80.0f}, -150.0f}, another{{-1500.0f, -1500.0f, -600.0f}, {1500.0f, 1500.0f, 600.0f}, -800.0f};
    return planet == 0 ? canyon : another;
}

float turned(float degrees) {
    const float whole = std::fmod(std::round(degrees), 360.0f);
    return whole < 0 ? whole + 360.0f : whole;
}

Course new_course() {
    Course course;
    for (int i = 0; i < 6; ++i) {
        Piece piece;
        piece.kind = i == 2 ? PieceKind::Falling : i == 4 ? PieceKind::Fire : PieceKind::Floor;
        piece.spot.at[1] = 8.0f + 6.0f * static_cast<float>(i);
        course.pieces.push_back(piece);
    }
    course.finish = course.pieces.back().spot;
    return course;
}

void move_to(Course& course, int planet) {
    course.planet = planet;
    const Bounds& bounds = bounds_of(planet);
    const auto keep = [&bounds](Spot& spot, float least = -1e9f) {
        for (int i = 0; i < 3; ++i) spot.at[i] = std::clamp(spot.at[i], i == 2 && least > -1e8f ? least : bounds.least[i], bounds.most[i]);
    };
    keep(course.start);
    keep(course.finish);
    for (Spot& each : course.checkpoints) keep(each);
    for (Piece& each : course.pieces) keep(each.spot, each.kind == PieceKind::Scenery ? bounds.lowest : -1e9f);
    for (Placed& each : course.placed) {
        keep(each.spot);
        for (Spot& stop : each.stops) keep(stop);
    }
    for (Objective& each : course.objectives) keep(each.spot);
}

const std::vector<int>& course_planets() {
    static const std::vector<int> all = [] {
        std::vector<int> made{0};
        for (const int level : campaign_levels())
            if (level != kArenaLevel) made.push_back(level);
        return made;
    }();
    return all;
}

const char* place_name(int planet) { return planet == 0 ? "The canyon" : level_name(planet); }

std::string course_problem(const Course& course) {
    if (course.pieces.empty() && course.planet == 0) return "The course has no floor yet.";
    for (const Piece& piece : course.pieces)
        if (piece.kind == PieceKind::Object && piece.oclass == 0) return "One of its objects is no moby yet.";
    // Each round floor has a tile in its middle (track.cpp).
    const auto round = std::count_if(course.pieces.begin(), course.pieces.end(), [](const Piece& piece) { return piece.kind == PieceKind::Round; });
    if (static_cast<std::ptrdiff_t>(course.pieces.size()) + round > kPiecesMax) return "There are too many pieces, and a round floor counts as two: take some out.";
    // OpenRAC has room for so many of other levels' mobys that run; the pieces that only lie there do not count.
    const auto runs = [](const Piece& piece) {
        return piece.kind == PieceKind::MetalCrate || piece.kind == PieceKind::ExplosiveCrate || (piece.kind == PieceKind::Object && piece.runs);
    };
    const auto waiting = std::count_if(course.placed.begin(), course.placed.end(), [](const Placed& placed) { return placed.waits(); });
    if (waiting > kPlacedAtOnce) return "At most " + std::to_string(kPlacedAtOnce) + " enemies and allies can wait on it: have the others teleport in.";
    const auto running = std::count_if(course.pieces.begin(), course.pieces.end(), runs) + 2 * std::min<std::ptrdiff_t>(kPlacedAtOnce, static_cast<std::ptrdiff_t>(course.placed.size()));
    if (running > kRunningMost) return "There are too many metal and explosive crates, objects that run and enemies: take some out.";
    if (!course.objectives.empty()) return "";
    if (std::hypot(course.finish.at[0] - course.start.at[0], course.finish.at[1] - course.start.at[1]) < kFinishApart &&
        std::fabs(course.finish.at[2] - course.start.at[2]) < kFinishApart)
        return "The finish is where the course starts.";
    return "";
}

}  // namespace annihilation
