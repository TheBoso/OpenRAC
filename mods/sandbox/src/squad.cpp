// What the multiplayer's creatures (annihilation-creator's online.hpp) are told of the rest that is there: whom they
// go for, whom they send out and which of them go along with the hero. Part of the toybox.
#include <algorithm>
#include <cmath>

#include "arena_memory.hpp"
#include "catalogue.hpp"
#include "toybox.hpp"

namespace sandbox {
namespace {

using namespace annihilation::level7;
using annihilation::Online;

constexpr gaddr kHeroMoby = 0x001A71A0, kHealth = 0x001A7430, kVehicle = 0x001A65C0;
constexpr float kChest = 1.0f, kBeside = 3.0f;   // as near as in the multiplayer (squad_bot_update)

}  // namespace

// One of neither team goes for everybody, unless it is told whose side it is on.
bool Toybox::against_all(const Stood& one) const { return world_.chaos || one.how.side == Side::Enemy && Online::is(one.toy.oclass) && Online::against_all(one.toy.look); }

bool Toybox::runs(const Thing& thing) const { return thing.wake_in == 0 && thing.fetched == 0 && !thing.arrives && stopped_.count(thing.slot) == 0; }

Online::World Toybox::among_them() {
    Online::World world;
    world.look = [this](int slot, const Vec& from, float reach) { return nearest(slot, from, reach); };
    world.send = [this](int slot, int oclass, const Vec& at, float yaw) { return send(slot, oclass, at, yaw); };
    world.alive = [this](int slot) {
        const Thing* const thing = in_slot(slot);
        return thing ? alive(thing->id) : 0;
    };
    world.runs = [this](int slot) {
        const Thing* const thing = in_slot(slot);
        return thing && runs(*thing);
    };
    world.spares = [this](int slot, int other) {
        const Thing* const from = in_slot(slot);
        if (!from || against_all(from->stood)) return false;
        if (const Thing* const to = in_slot(other)) return to->stood.lives() && !against_all(to->stood) && to->stood.how.side == from->stood.how.side;
        return from->stood.how.side == Side::Enemy && std::any_of(foes_.begin(), foes_.end(), [&](const Foe& foe) { return foe.wild && foe.slot == other; });
    };
    return world;
}

Gunners::World Toybox::for_gunners() {
    Gunners::World world;
    world.look = [this](int slot, const Vec& from, float reach) { return nearest(slot, from, reach); };
    world.runs = [this](int slot) {
        const Thing* const thing = in_slot(slot);
        return thing && runs(*thing);
    };
    return world;
}

Online::Target Toybox::nearest(int slot, const Vec& from, float reach) const {
    Online::Target best;
    const Thing* const self = in_slot(slot);
    if (!self || (self->stood.how.side == Side::Calm && !world_.chaos)) return best;
    const Side side = self->stood.how.side;
    const bool all = against_all(self->stood);
    const auto offer = [&](int other, const Vec& middle, float room) {
        const float far = length(middle - from);
        if (far >= reach) return;
        reach = far;
        best.slot = other;
        best.at = middle;
        best.room = room;
    };
    const auto offer_moby = [&](int other) {
        Vec middle;
        float radius = kChest;
        if (!ball_of(other, middle, radius)) middle = place({-1, other}) + Vec{0, 0, kChest};
        offer(other, middle, radius);
    };
    const auto& memory = mod_.memory();
    openrac_pose hero{};
    hero.size = sizeof hero;
    if ((side == Side::Enemy || world_.chaos) && memory.read<std::int32_t>(kHealth) > 0 && mod_.hero_pose(hero))
        offer(static_cast<int>((memory.read<gaddr>(kHeroMoby) - moby(0)) / annihilation::kMobySize), Vec{hero.position[0], hero.position[1], hero.position[2] + kChest}, kChest);
    for (const Thing& other : things_) {
        if (&other == self || !other.stood.lives() || (other.stood.how.side == Side::Calm && !world_.chaos) || !other.fights || other.fetched > 0 || other.arrives || gone(other)) continue;
        if (all || against_all(other.stood) || other.stood.how.side != side) offer_moby(other.slot);
    }
    if (side == Side::Friend || all)
        for (const Foe& foe : foes_)
            if (foe.wild && !dead(foe.slot)) offer_moby(foe.slot);
    return best;
}

int Toybox::send(int slot, int oclass, const Vec& at, float yaw) {
    const Thing* const from = in_slot(slot);
    if (!from) return -1;
    const int id = from->id, group = from->group;
    Stood one{somebody(oclass, annihilation::kOnlineLevel), from->stood.how, at, yaw, {}};
    one.how.health = 0;
    one.how.count = 1;
    if (!make(one, group).empty()) return -1;
    things_.back().from = id;
    return things_.back().slot;
}

Toybox::Pick Toybox::recruit() const {
    openrac_pose hero{};
    hero.size = sizeof hero;
    if (!mod_.hero_pose(hero) || mod_.memory().read<gaddr>(kVehicle) != 0) return {};
    Pick best;
    float reach = kBeside;
    for (const Thing& thing : things_) {
        if (!thing.stood.lives() || thing.stood.toy.oclass != annihilation::kSquadDrone || thing.stood.how.side != Side::Friend || thing.stood.how.follow || !runs(thing) || gone(thing)) continue;
        const Vec at = place({thing.id, -1});
        const float far = std::hypot(at.x - hero.position[0], at.y - hero.position[1]);
        if (far >= reach || std::fabs(at.z - hero.position[2]) > kBeside) continue;
        reach = far;
        best = {thing.id, -1};
    }
    return best;
}

std::string Toybox::enlist(const Pick& pick) {
    if (!there(pick)) return "";
    follow(pick, true);
    if (const Thing* const thing = find(pick.id)) online_.greet(thing->slot);
    return name(pick) + " joined your squad";
}

void Toybox::run_online() {
    if (!online_.any()) return;
    openrac_pose hero{};
    hero.size = sizeof hero;
    const bool there = mod_.hero_pose(hero);
    int place = 0;
    for (const Thing& thing : things_) {
        if (!thing.stood.lives() || !Online::travels(thing.stood.toy.oclass)) continue;
        const bool goes = there && !world_.chaos && follows(thing) && runs(thing);
        online_.lead(thing.slot, goes ? &hero : nullptr, place);
        if (goes) ++place;
    }
    online_.tick();
}

}  // namespace sandbox
