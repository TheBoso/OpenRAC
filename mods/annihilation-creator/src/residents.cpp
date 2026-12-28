#include "residents.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "catalogue.hpp"

namespace annihilation {
namespace {

constexpr float kSame = 0.5f;                                     // units apart: the same one
constexpr float kObjectLeast = 0.25f, kObjectMost = 4.0f;         // times its own size, as a challenge has it

const PieceKind kCrates[] = {PieceKind::WoodenCrate, PieceKind::AmmoCrate, PieceKind::NanotechCrate, PieceKind::MetalCrate, PieceKind::ExplosiveCrate};

const PieceKind* crate_of(int oclass) {
    const auto at = std::find_if(std::begin(kCrates), std::end(kCrates), [oclass](PieceKind kind) { return piece_info(kind).oclass == oclass; });
    return at == std::end(kCrates) ? nullptr : at;
}

// Those that need no ground, so that one alone over nothing is where it belongs.
constexpr int kFlyers[] = {0x18AD, 0x19B1, 0x1B39, 0x1C08};
constexpr float kUnder = 1.5f, kOver = 20.0f;      // units that the ground may be over or under one that stands there
constexpr float kRow = 8.0f, kLevel = 0.05f;       // between spares, which are all at one height
constexpr float kHangs = 3.0f, kField = 40.0f;     // units over the ground, and how wide a field of spares is there
constexpr int kFieldLeast = 10;
// Of what a planet brings, so that there is room for more: people, crates, all pieces, and everything, which the editor
// has to show at once.
constexpr int kMoveIn = 220, kCratesIn = 120, kPiecesIn = 160, kShownIn = 330;
constexpr float kFinishFrom = 80.0f;               // units from the start, or as near to that as there is ground known
constexpr float kFar = 1.0e9f;

float apart(const Vec& a, const float (&b)[3]) { return length(a - Vec{b[0], b[1], b[2]}); }

// `own`: the size of the first of its class there, which is the one that others are made like.
Thing thing_of(const Resident& resident, int planet, ResidentSort sort, float own) {
    const float scale = std::clamp(own > 0 ? std::round(resident.scale / own * 100.0f) / 100.0f : resident.scale, kObjectLeast, kObjectMost);
    Thing made;
    Spot spot;
    spot.at[0] = resident.at.x;
    spot.at[1] = resident.at.y;
    spot.at[2] = resident.at.z;
    spot.turn = resident.turn;
    if (sort == ResidentSort::Enemy) {
        const Who is = who_is(resident.oclass);
        made.what = Thing::What::Placed;
        made.placed.group.oclass = is.enemy->oclass;
        made.placed.group.level = has_class(is.enemy->oclass, planet) ? planet : is.enemy->level;
        made.placed.group.look = is.look;
        made.placed.group.required = false;
        made.placed.group.scale = made.placed.group.level == planet ? scale : std::clamp(resident.scale, kObjectLeast, kObjectMost);
        made.placed.spot = spot;
        return made;
    }
    made.piece.spot = spot;
    if (const PieceKind* crate = crate_of(resident.oclass)) {
        made.piece.kind = *crate;
        return made;
    }
    made.piece.kind = PieceKind::Object;
    made.piece.oclass = resident.oclass;
    made.piece.level = planet;
    made.piece.scale = scale;
    made.piece.tilt = resident.tilt;
    made.piece.lean = resident.lean;
    return made;
}

Thing thing_of(const Resident& resident, const std::vector<Resident>& all, int planet, ResidentSort sort) {
    const auto first = std::find_if(all.begin(), all.end(), [&resident](const Resident& each) { return each.oclass == resident.oclass; });
    return thing_of(resident, planet, sort, first->scale);
}

std::vector<Thing> gather(const std::vector<Resident>& all, const Course& course, const Vec& place, ResidentSort sort, float within, int most) {
    const bool enemies = sort == ResidentSort::Enemy;
    std::vector<std::pair<float, const Resident*>> near;
    for (const Resident& each : all)
        if (const float far = length(each.at - place); !each.spare && far < within && resident_sort(each, course.planet) == sort) near.push_back({far, &each});
    std::stable_sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<Thing> list;
    for (const auto& each : near) {
        if (static_cast<int>(list.size()) >= most) break;
        Thing thing = thing_of(*each.second, all, course.planet, sort);
        const Vec at = each.second->at;
        const auto same_one = [&](const auto& other, int oclass) { return oclass == (enemies ? thing.placed.group.oclass : piece_class(thing.piece)) && apart(at, other.spot.at) < kSame; };
        const bool here = (enemies ? std::any_of(course.placed.begin(), course.placed.end(), [&](const Placed& o) { return same_one(o, o.group.oclass); })
                                   : std::any_of(course.pieces.begin(), course.pieces.end(), [&](const Piece& o) { return same_one(o, piece_class(o)); })) ||
                          std::any_of(list.begin(), list.end(), [&](const Thing& o) { return enemies ? same_one(o.placed, o.placed.group.oclass) : same_one(o.piece, piece_class(o.piece)); });
        if (!here) list.push_back(std::move(thing));
    }
    return list;
}

// As it was brought: a file has its place to the hundredth.
template <class T>
bool untouched(T now, const T& brought) {
    if (std::hypot(now.spot.at[0] - brought.spot.at[0], now.spot.at[1] - brought.spot.at[1], now.spot.at[2] - brought.spot.at[2]) > 0.02f) return false;
    now.spot = brought.spot;
    return now == brought;
}

// Where somebody of the planet stands, or a crate, a good way from the start: there is ground, and a way to it.
Spot far_place(const std::vector<Resident>& all, int planet) {
    const Resident* best = nullptr;
    float least = kFar;
    for (const ResidentSort sort : {ResidentSort::Enemy, ResidentSort::Crate}) {
        for (const Resident& each : all) {
            if (each.spare || resident_sort(each, planet) != sort || std::find(std::begin(kFlyers), std::end(kFlyers), each.oclass) != std::end(kFlyers)) continue;
            if (const float off = std::fabs(length(each.at) - kFinishFrom); off < least) least = off, best = &each;
        }
        if (best) break;
    }
    Spot spot = new_course().finish;
    if (best) spot.at[0] = best->at.x, spot.at[1] = best->at.y, spot.at[2] = best->at.z;
    return spot;
}

void move_in(Course& course, const std::vector<Resident>& all) {
    const Vec start{course.start.at[0], course.start.at[1], course.start.at[2]};
    for (const Thing& each : gather(all, course, start, ResidentSort::Enemy, kFar, kMoveIn - static_cast<int>(course.placed.size()))) course.placed.push_back(each.placed);
    int crates = 0;
    for (const ResidentSort sort : {ResidentSort::Crate, ResidentSort::Object})
        for (const Thing& each : gather(all, course, start, sort, kFar, kPiecesMax)) {
            if (static_cast<int>(course.pieces.size()) >= std::min(kPiecesIn, kShownIn - static_cast<int>(course.placed.size()))) return;
            // Machines and people do something on their planet: here they would only stand there.
            if (sort == ResidentSort::Object && std::string(class_kind(each.piece.oclass)) != "Scenery") continue;
            if (sort == ResidentSort::Crate && crates == kCratesIn) break;
            course.pieces.push_back(each.piece);
            // Metal crates are of what there is room for only so much.
            if (!course_problem(course).empty()) course.pieces.pop_back();
            else crates += sort == ResidentSort::Crate;
        }
}

void move_out(Course& course, const std::vector<Resident>& all) {
    std::vector<Placed> people;
    std::vector<Piece> things;
    for (const Resident& each : all) {
        const ResidentSort sort = resident_sort(each, course.planet);
        if (sort == ResidentSort::None) continue;
        const Thing brought = thing_of(each, all, course.planet, sort);
        if (sort == ResidentSort::Enemy) people.push_back(brought.placed);
        else things.push_back(brought.piece);
    }
    const auto leave = [](auto& list, const auto& brought) {
        list.erase(std::remove_if(list.begin(), list.end(), [&](const auto& now) { return std::any_of(brought.begin(), brought.end(), [&now](const auto& each) { return untouched(now, each); }); }), list.end());
    };
    leave(course.placed, people);
    leave(course.pieces, things);
}

}  // namespace

Who who_is(int oclass) {
    if (const Enemy* enemy = find_enemy(oclass)) return {enemy, 0};
    for (const Enemy& each : enemies())
        if (find_look(each.oclass, oclass)) return {&each, oclass};
    return {};
}

ResidentSort resident_sort(const Resident& resident, int planet) {
    if (crate_of(resident.oclass)) return ResidentSort::Crate;
    if (brings_crew(resident.oclass)) return ResidentSort::None;
    if (const Who is = who_is(resident.oclass); is.enemy) return is.enemy->boss ? ResidentSort::None : ResidentSort::Enemy;
    if (is_story(resident.oclass) || !has_class(resident.oclass, planet) || resident.scale < kObjectLeast || resident.scale > kObjectMost) return ResidentSort::None;
    const std::string kind = class_kind(resident.oclass);
    return kind == "Scenery" || kind == "Machine" || kind == "Vehicle" || kind == "Character" ? ResidentSort::Object : ResidentSort::None;
}

int residents_at_once(ResidentSort sort) { return sort == ResidentSort::Enemy ? 10 : 40; }

void find_spares(std::vector<Resident>& all, int planet, const std::function<std::vector<float>(const Vec&)>& floors) {
    for (Resident& each : all) {
        const ResidentSort sort = resident_sort(each, planet);
        if (sort != ResidentSort::Enemy && sort != ResidentSort::Crate) continue;
        const std::vector<float> under = floors(each.at);
        const auto alike = [&](float within) {
            return std::count_if(all.begin(), all.end(), [&](const Resident& other) {
                return &other != &each && other.oclass == each.oclass && std::fabs(other.at.z - each.at.z) < kLevel && length(other.at - each.at) < within;
            });
        };
        const auto ground = [&](float down) { return std::any_of(under.begin(), under.end(), [&](float height) { return height < each.at.z + kUnder && height > each.at.z - down; }); };
        if (ground(kHangs)) continue;
        if (ground(kOver)) {
            each.spare = sort == ResidentSort::Enemy && alike(kField) >= kFieldLeast;
            continue;
        }
        const bool flies = std::find(std::begin(kFlyers), std::end(kFlyers), each.oclass) != std::end(kFlyers);
        // Crates are stacked, and hang where something holds them.
        each.spare = sort == ResidentSort::Crate ? under.empty() : !flies || alike(kRow) > 0;
    }
}

std::vector<Thing> residents_near(const std::vector<Resident>& all, const Course& course, const Vec& place, ResidentSort sort) {
    const int room = sort == ResidentSort::Enemy ? kPlacedMax - static_cast<int>(course.placed.size()) : kPiecesMax - static_cast<int>(course.pieces.size());
    return gather(all, course, place, sort, kResidentsFrom, std::min(room, residents_at_once(sort)));
}

void go_to(Course& course, int planet, const std::function<const std::vector<Resident>&(int)>& residents) {
    if (planet == course.planet) return;
    const Course fresh = new_course();
    if (course.planet != 0) {
        const std::vector<Resident>& all = residents(course.planet);
        if (course.finish == far_place(all, course.planet)) course.finish = fresh.finish;
        move_out(course, all);
    }
    if (planet == 0 && course.pieces.empty()) course.pieces = fresh.pieces;
    if (planet != 0 && course.pieces == fresh.pieces) course.pieces.clear();
    move_to(course, planet);
    if (planet == 0) return;
    const std::vector<Resident>& all = residents(planet);
    if (course.finish == fresh.finish) course.finish = far_place(all, planet);
    move_in(course, all);
}

}  // namespace annihilation
