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

}  // namespace

Who who_is(int oclass) {
    if (const Enemy* enemy = find_enemy(oclass)) return {enemy, 0};
    for (const Enemy& each : enemies())
        if (find_look(each.oclass, oclass)) return {&each, oclass};
    return {};
}

ResidentSort resident_sort(const Resident& resident, int planet) {
    if (crate_of(resident.oclass)) return ResidentSort::Crate;
    if (const Who is = who_is(resident.oclass); is.enemy) return is.enemy->boss ? ResidentSort::None : ResidentSort::Enemy;
    if (is_story(resident.oclass) || !has_class(resident.oclass, planet) || resident.scale < kObjectLeast || resident.scale > kObjectMost) return ResidentSort::None;
    const std::string kind = class_kind(resident.oclass);
    return kind == "Scenery" || kind == "Machine" || kind == "Vehicle" || kind == "Character" ? ResidentSort::Object : ResidentSort::None;
}

int residents_at_once(ResidentSort sort) { return sort == ResidentSort::Enemy ? 10 : 40; }

std::vector<Thing> residents_near(const std::vector<Resident>& all, const Course& course, const Vec& place, ResidentSort sort) {
    const bool enemies = sort == ResidentSort::Enemy;
    const int room = enemies ? kPlacedMax - static_cast<int>(course.placed.size()) : kPiecesMax - static_cast<int>(course.pieces.size());
    std::vector<std::pair<float, const Resident*>> near;
    for (const Resident& each : all)
        if (const float far = length(each.at - place); far < kResidentsFrom && resident_sort(each, course.planet) == sort) near.push_back({far, &each});
    std::stable_sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<Thing> list;
    auto waiting = std::count_if(course.placed.begin(), course.placed.end(), [](const Placed& placed) { return placed.waits(); });
    for (const auto& each : near) {
        if (static_cast<int>(list.size()) >= std::min(room, residents_at_once(sort))) break;
        const auto first = std::find_if(all.begin(), all.end(), [&](const Resident& o) { return o.oclass == each.second->oclass; });
        Thing thing = thing_of(*each.second, course.planet, sort, first->scale);
        const Vec at = each.second->at;
        const bool here = enemies ? std::any_of(course.placed.begin(), course.placed.end(), [&](const Placed& o) { return o.group.oclass == thing.placed.group.oclass && apart(at, o.spot.at) < kSame; })
                                  : std::any_of(course.pieces.begin(), course.pieces.end(), [&](const Piece& o) { return piece_class(o) == piece_class(thing.piece) && apart(at, o.spot.at) < kSame; });
        if (here) continue;
        // No more wait there than there is room for.
        if (enemies && waiting >= kPlacedAtOnce) thing.placed.teleports = true;
        waiting += enemies;
        list.push_back(std::move(thing));
    }
    return list;
}

}  // namespace annihilation
