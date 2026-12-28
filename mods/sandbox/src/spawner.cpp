// Spawners: places that go on making somebody or something, every so many seconds and no more than so many at a time.
// Who comes out of one comes with the game's teleport effect (follow.cpp). Part of the toybox.
#include <algorithm>
#include <cmath>

#include "arena_memory.hpp"
#include "toybox.hpp"

namespace sandbox {
namespace {

using namespace annihilation::level7;

constexpr float kTicks = 60.0f;                 // a second
constexpr int kNoRoom = 90;                     // ticks until it tries again
constexpr int kTries = 8;
constexpr float kUp = 3.0f, kDown = 12.0f, kChest = 1.0f;
// What is seen of one: a teleporter's pad.
constexpr int kPadClass = 0x0C60, kPadLevel = 4;

}  // namespace

std::string Toybox::put_spawner(const Toy& toy, const How& how, const Spawning& spawns, const Vec& at, float yaw) {
    Stood one{toy, how, at, yaw, spawns};
    one.how.count = 1;
    return make(one, ++last_group_);
}

int Toybox::pad(const Stood& stood) {
    if (!stood.spawns->seen) return -1;
    Piece piece = object(kPadClass, kPadLevel).piece;
    piece.spot = {{stood.at.x, stood.at.y, stood.at.z}, 0};
    return track_.add(piece);
}

void Toybox::set_spawner(const Pick& pick, const Toy& toy, const How& how, const Spawning& spawns) {
    Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr;
    if (!thing || !thing->stood.spawns) return;
    const bool seen = thing->stood.spawns->seen;
    thing->stood.toy = toy;
    thing->stood.how = how;
    thing->stood.how.count = 1;
    thing->stood.spawns = spawns;
    thing->next_in = std::min(thing->next_in, static_cast<int>(spawns.every * kTicks));
    // One that had made all it was to make goes on when that is more, or begins again.
    if (spawns.in_all && thing->made >= spawns.in_all && alive(thing->id) == 0) thing->made = 0;
    if (seen == spawns.seen) return;
    if (thing->piece >= 0) track_.drop(thing->piece);
    thing->piece = pad(thing->stood);
}

int Toybox::alive(int spawner) const {
    return static_cast<int>(std::count_if(things_.begin(), things_.end(), [&](const Thing& each) { return each.from == spawner && !gone(each); }));
}

std::vector<Toybox::Spawner> Toybox::spawners() const {
    std::vector<Spawner> list;
    for (const Thing& thing : things_)
        if (thing.stood.spawns) list.push_back({{thing.id, -1}, thing.stood.at, name_of(thing.stood.toy), *thing.stood.spawns, alive(thing.id), thing.made});
    return list;
}

int Toybox::remove_made(const Pick& pick) {
    if (pick.id < 0) return 0;
    std::vector<int> ids;
    for (const Thing& thing : things_)
        if (thing.from == pick.id) ids.push_back(thing.id);
    for (const int id : ids) remove({id, -1});
    return static_cast<int>(ids.size());
}

// Somewhere round it that can be stood on, with nothing in between.
Vec Toybox::spawn_place(const Stood& spawner) {
    const Vec chest{0, 0, kChest};
    std::uniform_real_distribution<float> part(0.0f, 1.0f);
    for (int i = 0; i < kTries && spawner.spawns->round > 0.05f; ++i) {
        const float way = part(dice_) * 2 * annihilation::kPi, out = std::sqrt(part(dice_)) * spawner.spawns->round;
        const auto floor = ground(spawner.at + Vec{std::cos(way) * out, std::sin(way) * out, 0}, kUp, kDown);
        Vec hit;
        if (floor && !line(spawner.at + chest, *floor + chest, kSolid, hit)) return *floor;
    }
    return spawner.at;
}

// False when the level has no room for another now.
bool Toybox::spawn(int spawner) {
    const Thing* const from = find(spawner);
    Stood one = from->stood;
    const int group = from->group;
    one.at = spawn_place(one);
    one.spawns.reset();
    if (!make(one, group).empty()) return false;
    Thing& made = things_.back();
    made.from = spawner;
    made.arrives = made.stood.lives() && !only_stands(made.stood.toy);
    if (Thing* const still = find(spawner)) ++still->made;
    return true;
}

void Toybox::run_spawners() {
    openrac_pose hero{};
    hero.size = sizeof hero;
    if (world_.frozen || !mod_.hero_pose(hero)) return;
    std::vector<int> due;
    for (Thing& thing : things_) {
        if (!thing.stood.spawns || !thing.stood.spawns->on) continue;
        const Spawning& spawns = *thing.stood.spawns;
        const Vec to = Vec{hero.position[0], hero.position[1], hero.position[2]} - thing.stood.at;
        if ((spawns.in_all && thing.made >= spawns.in_all) || (spawns.near > 0 && length(to) > spawns.near)) continue;
        // Its time begins as there is room for one.
        if (alive(thing.id) >= spawns.alive) thing.next_in = static_cast<int>(spawns.every * kTicks);
        else if (--thing.next_in <= 0) due.push_back(thing.id);
    }
    for (const int id : due) {
        const Spawning spawns = *find(id)->stood.spawns;
        bool room = true;
        for (int i = 0; i < spawns.at_once && room; ++i) {
            const Thing* const thing = find(id);
            if (!thing || alive(id) >= spawns.alive || (spawns.in_all && thing->made >= spawns.in_all)) break;
            room = spawn(id);
        }
        if (Thing* const thing = find(id)) thing->next_in = room ? static_cast<int>(spawns.every * kTicks) : kNoRoom;
    }
}

}  // namespace sandbox
