#include "toybox.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "arena_memory.hpp"
#include "catalogue.hpp"
#include "part.hpp"
#include "shared.hpp"
#include "wake.hpp"

namespace sandbox {
namespace {

using namespace annihilation::level7;
using annihilation::moby_in;
using annihilation::shared;
using annihilation::Shared;

constexpr gaddr kBall = 0x00, kScale = 0x2C, kDrawn = 0x31, kParent = 0xB8;
constexpr std::uint16_t kUnseen = 0x01, kTakesHits = 0x20;
// The ring of hits, whom each is for, and which of them waits for a moby.
constexpr gaddr kRing = 0x001ECE80, kHitSize = 0x40, kHitCount = 64, kHitVictim = 0x38, kWaitingHit = 0xA8;
constexpr gaddr kMostHealth = 4;                // of a damage record, what is left comes first
constexpr gaddr kHeroMoby = 0x001A71A0;         // the hero's moby
constexpr gaddr kRatchet = 0x001A57D8;          // and Ratchet's, which is there unseen while he is somebody else
constexpr gaddr kBody = 0x001A71C4;             // whose body he has (OPENRAC_HERO_BODY_*)
constexpr gaddr kHealth = 0x001A7430, kHerosMost = 0x00142668;  // and health
// What he rides, his seat in it, the camera he asks for, and whether he is held to a turret.
constexpr gaddr kVehicle = 0x001A65C0, kSeat = 0x001A65C4, kCameraAsked = 0x001A73EC, kHeld = 0x001A71C5;
constexpr gaddr kClassData = 0x24, kClassHits = 0x10;   // of a moby, and in that its shape to be touched by
constexpr int kHerosSide = 1, kEnemiesSide = 3; // of who can be looked for
constexpr int kLevelOnly = 0x01;                // of the collision's flags

constexpr float kDegree = 0.017453293f;
constexpr float kReach[3] = {24.0f, 24.0f, 12.0f};
constexpr float kRoams = 16.0f;
constexpr int kWakeTicks = 3, kStillTicks = 20, kComesIn = 9;
constexpr float kApart = 2.2f, kTurnApart = 2.4f;     // of several at once: a spiral
constexpr float kShipOut = 40.0f, kShipUp = 26.0f, kStopUp = 7.0f;
constexpr int kCrew = 4, kCrewClass = 0x16BD, kCrewLevel = 1, kNextOut = 40;
constexpr int kTwin = 0x1A1C;
constexpr float kFallen = 90.0f;                      // under its place, for one that is lost
constexpr int kEach = 3;                              // a tick, of a scene
constexpr int kSleepsMost = 120;
constexpr int kFoesEvery = 12;
constexpr int kSettles = 45;    // ticks of play in a level, before anything is put in
constexpr float kEyeInWall = 1.0f;
constexpr float kPadBall = 0.9f;                      // of a spawner that has no pad
constexpr float kLeastBall = 0.35f, kMostBall = 12.0f; // of what can be pointed at

// The memory the pieces have: the solid scenery near by, and variables of their own.
constexpr std::uint32_t kSolidSize = 0x200000;
constexpr std::size_t kRooms = kThingsMost * 2 + 4;

annihilation::Spot spot_of(const Vec& at, float yaw) {
    annihilation::Spot spot;
    spot.at[0] = at.x;
    spot.at[1] = at.y;
    spot.at[2] = at.z;
    spot.turn = yaw / kDegree - 90.0f;
    return spot;
}

gaddr memory_for(openrac::Mod& mod) { return mod.level_block(kSolidSize + annihilation::Track::rooms_size(kRooms)); }

annihilation::Track::Store store_of(openrac::Mod& mod) {
    return {[&mod] { return memory_for(mod); },
            [&mod] {
                const gaddr all = memory_for(mod);
                return all ? all + kSolidSize : 0;
            },
            kSolidSize, kRooms};
}

}  // namespace

Toybox::Toybox(openrac::Mod& mod, annihilation::Scenery& scenery)
    : mod_(mod), scenery_(scenery), blows_(mod), bosses_(mod), turncoats_(mod), online_(mod, among_them()), gunners_(mod, for_gunners()), track_(mod, scenery, store_of(mod)) {
    // Their places are the level's own.
    const Vec origin{};
    annihilation::Track::set_origin(&origin);
    const auto whom = [this](int slot, openrac_pose& pose) { return prey(slot, pose); };
    bosses_.look_for(whom);
    turncoats_.look_for(whom);
}

gaddr Toybox::moby(int slot) const { return moby_in(mod_, slot); }
int Toybox::class_in(int slot) const { return mod_.memory().read<std::uint16_t>(moby(slot) + kClass); }
bool Toybox::dead(int slot) const { return slot < 0 || mod_.memory().read<std::uint8_t>(moby(slot) + kState) >= 0x80; }

const Toybox::Thing* Toybox::find(int id) const {
    const auto at = std::find_if(things_.begin(), things_.end(), [id](const Thing& each) { return each.id == id; });
    return id < 0 || at == things_.end() ? nullptr : &*at;
}

const Toybox::Thing* Toybox::in_slot(int slot) const {
    const auto at = std::find_if(things_.begin(), things_.end(), [slot](const Thing& each) { return each.stood.lives() && each.slot == slot; });
    return slot < 0 || at == things_.end() ? nullptr : &*at;
}

bool Toybox::gone(const Thing& thing) const {
    if (thing.stood.spawns && thing.piece < 0) return false;  // there is nothing of it to see
    return thing.stood.lives() ? dead(thing.slot) || class_in(thing.slot) != thing.stood.toy.oclass : !track_.has(thing.piece);
}

// ---- making and taking away --------------------------------------------------------------------------------

std::string Toybox::put(const Toy& toy, const How& how, const Vec& at, float yaw) {
    const int group = ++last_group_;
    for (int i = 0; i < std::max(1, how.count); ++i) {
        const float n = static_cast<float>(i), out = i == 0 ? 0.0f : kApart * std::max(1.0f, how.scale) * std::sqrt(n);
        Stood one{toy, how, {at.x + std::cos(n * kTurnApart) * out, at.y + std::sin(n * kTurnApart) * out, at.z}, yaw};
        one.how.count = 1;
        if (i > 0)
            if (const auto floor = ground(one.at, 3.0f, 12.0f)) one.at = *floor;
        if (std::string wrong = make(one, group); !wrong.empty()) return i ? std::to_string(i) + " of " + std::to_string(how.count) + ": " + wrong : wrong;
    }
    return "";
}

std::string Toybox::make(const Stood& stood, int group) {
    if (things_.size() >= kThingsMost) return "Object limit reached: remove something first.";
    Thing thing;
    thing.id = ++last_id_;
    thing.group = group;
    thing.war = group == kWarGroup;
    thing.stood = stood;
    // It is made to be got on.
    if (rides(stood.toy)) thing.stood.how.runs = true;
    if (stood.lives()) {
        if (std::string wrong = live(thing); !wrong.empty()) return wrong;
    } else {
        Piece piece = stood.toy.piece;
        const bool scenery = piece.kind == PieceKind::Scenery;
        if ((piece.kind == PieceKind::Falling || piece.kind == PieceKind::Fire) && mod_.loaded_level() != annihilation::kArenaLevel) return "This only works in Annihilation Nation.";
        if (scenery && !scenery_.has(annihilation::scenery_of(piece))) return "OpenRAC has not extracted that level yet.";
        if (stood.spawns) {
            thing.piece = pad(stood);
            things_.push_back(std::move(thing));
            return "";
        }
        if (!memory_for(mod_)) return "Not enough memory: another mod is using it.";
        piece.spot = spot_of(stood.at, stood.yaw);
        piece.scale = stood.how.scale;
        piece.runs = thing.stood.how.runs;
        piece.solid = stood.how.solid;
        if ((thing.piece = track_.add(piece)) < 0) return "This level has no room for more objects.";
    }
    things_.push_back(std::move(thing));
    return "";
}

// As the arena does with those of other levels (annihilation-creator's arena.cpp).
std::string Toybox::live(Thing& thing) {
    using annihilation::Bosses;
    using annihilation::Online;
    using annihilation::Turncoats;
    const Toy& toy = thing.stood.toy;
    const How& how = thing.stood.how;
    const int oclass = toy.oclass;
    // Bosses too, which fight beside nobody in the arena.
    const bool ally = how.side == Side::Friend, fights = annihilation::fights_beside(oclass) || annihilation::sides_with_nobody(oclass) || is_manned(toy);
    thing.fights = fights || !ally;
    openrac_spawn_from from{};
    from.oclass = oclass;
    from.level = Bosses::home(oclass, toy.level);
    Vec at = thing.stood.at;
    at.z += annihilation::hovers(oclass) + Bosses::height(oclass) + Online::height(oclass);
    if (Bosses::lands_crew(oclass)) at = at + Vec{std::cos(thing.stood.yaw) * -kShipOut, std::sin(thing.stood.yaw) * -kShipOut, kShipUp};
    const Vec& centre = thing.stood.at;
    const float middle[3] = {centre.x, centre.y, centre.z};
    from.position[0] = at.x;
    from.position[1] = at.y;
    from.position[2] = at.z;
    from.yaw = thing.stood.yaw;
    const float scale = how.scale * Bosses::size(oclass) * Online::size(oclass);
    from.scale = scale == 1.0f ? 0.0f : scale;
    if (Turncoats::is(oclass) || (is_manned(toy) && !ally)) from.flags = how.side == Side::Enemy ? OPENRAC_SPAWN_FROM_HOSTILE : 0u;
    else if (Online::is(oclass) && how.side == Side::Enemy && !Online::against_all(toy.look)) from.flags = OPENRAC_SPAWN_FROM_HOSTILE;
    else if (ally && fights) from.flags = OPENRAC_SPAWN_FROM_FRIENDLY;
    if (how.side == Side::Calm) from.flags |= OPENRAC_SPAWN_FROM_NO_HERO;
    from.flags |= OPENRAC_SPAWN_FROM_ALONE;
    // A war is not fought in one place.
    float reach[3];
    for (int i = 0; i < 3; ++i) reach[i] = kReach[i] * (thing.war ? 2.0f : 1.0f);
    std::copy(middle, middle + 3, from.centre);
    std::copy(reach, reach + 3, from.extent);
    if (!Online::is(oclass)) {
        from.look = toy.look;
        from.look_level = annihilation::look_level(toy.look, toy.level);
    }
    const int slot = mod_.moby_spawn_from(from);
    if (slot < 0) return "This level has no room for " + annihilation::class_name(oclass) + ".";
    // A slot that comes round again is a new moby's.
    for (std::size_t i = things_.size(); i-- > 0;)
        if (things_[i].slot == slot) things_.erase(things_.begin() + static_cast<std::ptrdiff_t>(i));
    stopped_.erase(slot);
    thing.slot = slot;
    if (only_stands(toy)) {
        thing.fights = false;
        const gaddr mode = moby(slot) + kMode;
        mod_.memory().write<std::uint16_t>(mode, static_cast<std::uint16_t>(mod_.memory().read<std::uint16_t>(mode) & ~kUnseen));
        stop(slot, [](Stopped& each) { each.itself = true; });
        if (const auto bounds = shared<void (*)(gaddr)>(mod_, Shared::UpdateBounds)) bounds(moby(slot));
        return "";
    }
    thing.health = how.health;
    blows_.set(slot, oclass, how.damage);
    if (Online::is(oclass)) {
        Online::Setup setup;
        setup.flags = from.flags;
        setup.look = toy.look;
        setup.health = how.health;
        setup.size = how.scale;
        setup.calm = how.side == Side::Calm;
        online_.add(slot, oclass, setup);
        thing.health = 0;
        thing.wake_in = 1;
        return "";
    }
    if (is_manned(toy)) {
        if (!gunners_.add(slot, how, from)) {
            mod_.moby_kill(slot);
            thing.slot = -1;
            return "This level has no room for " + name_of(toy) + ".";
        }
        thing.health = 0;
        thing.wake_in = 1;
        return "";
    }
    annihilation::prepare(mod_.memory(), moby(slot), oclass);
    if (Turncoats::is(oclass)) {
        Turncoats::Ground ground{};
        std::copy(middle, middle + 3, ground.centre);
        std::copy(reach, reach + 3, ground.extent);
        ground.reach = kRoams;
        turncoats_.add(slot, how.side != Side::Enemy, how.health ? how.health : annihilation::default_health(oclass, toy.level, how.side != Side::Enemy), ground);
        thing.health = 0;
    } else if (how.health && !annihilation::raises_own_health(oclass)) {
        set_health(slot, how.health);
    }
    bosses_.add(slot, oclass, ally, middle, reach, kRoams);
    thing.part = annihilation::give_part(mod_, slot, oclass, from.scale, middle, reach);
    thing.wake_in = kWakeTicks;
    if (Bosses::lands_crew(oclass)) {
        thing.wake_in = kComesIn;
        thing.crew = kCrew;
        bosses_.send(slot, {{centre, thing.stood.yaw}}, how.scale);
    }
    bosses_.start(slot);
    if (const auto bounds = shared<void (*)(gaddr)>(mod_, Shared::UpdateBounds)) bounds(moby(slot));
    return "";
}

void Toybox::set_health(int slot, int health) const {
    const auto& memory = mod_.memory();
    const gaddr at = moby(slot), vars = memory.read<gaddr>(at + kVars);
    if (vars == 0 || (memory.read<std::uint16_t>(at + kMode) & kTakesHits) == 0) return;
    const gaddr record = memory.read<gaddr>(vars);
    if (record == 0) return;
    memory.write<float>(record, static_cast<float>(health));
    memory.write<std::int16_t>(record + kMostHealth, static_cast<std::int16_t>(health));
}

// The other half of one that the game makes in two, -1 for none or none yet.
int Toybox::upper(int slot) const {
    const int oclass = annihilation::upper_of(class_in(slot));
    if (oclass == 0) return -1;
    const auto& memory = mod_.memory();
    const gaddr legs = moby(slot), first = moby(0);
    for (gaddr at = first, end = annihilation::every_mobys_end(mod_); at < end; at += annihilation::kMobySize)
        if (memory.read<std::uint8_t>(at + kState) < 0x80 && memory.read<std::uint16_t>(at + kClass) == oclass && memory.read<gaddr>(at + kParent) == legs)
            return static_cast<int>((at - first) / annihilation::kMobySize);
    return -1;
}

// The hero gets off what is about to go, as its own code would have him do it.
void Toybox::let_off(const Thing& ridden) {
    const auto& memory = mod_.memory();
    const int slot = ridden.stood.spawns ? -1 : track_.slot(ridden.piece);
    const auto teleport = shared<void (*)(gaddr, gaddr, int, int)>(mod_, Shared::HeroTeleport);
    const gaddr goal = mod_.guest_block("goal", 32);
    openrac_pose hero{};
    hero.size = sizeof hero;
    if (slot < 0 || memory.read<gaddr>(kVehicle) != moby(slot) || !teleport || !goal || !mod_.hero_pose(hero)) return;
    const auto to = beside(hero, 1.0f, ridden.id);
    const float all[8] = {to ? to->x : hero.position[0], to ? to->y : hero.position[1], to ? to->z : hero.position[2], 1.0f, 0.0f, 0.0f, hero.rotation[2], 0.0f};
    for (gaddr i = 0; i < 8; ++i) memory.write<float>(goal + i * 4, all[i]);
    memory.write<gaddr>(kVehicle, 0);
    memory.write<std::int32_t>(kSeat, -1);
    memory.write<std::int32_t>(kCameraAsked, 0);
    memory.write<std::uint8_t>(kHeld, 0);
    const gaddr own = memory.read<gaddr>(kHeroMoby), data = memory.read<gaddr>(own + kClassData);
    memory.write<gaddr>(own + kHits, memory.read<gaddr>(data + kClassHits));
    teleport(goal, goal + 16, kHeroIdle, 1);
}

void Toybox::kill(Thing& thing) {
    if (!thing.stood.lives()) {
        if (rides(thing.stood.toy)) let_off(thing);
        if (thing.piece >= 0) track_.drop(thing.piece);
        return;
    }
    const bool here = !gone(thing);
    drop_fade(thing);
    const int half = here ? upper(thing.slot) : -1;
    if (half >= 0) {
        mod_.moby_kill(half);
        stopped_.erase(half);
    }
    annihilation::take_part(mod_, thing.slot, thing.stood.toy.oclass, thing.part);
    blows_.set(thing.slot, thing.stood.toy.oclass, 1.0f);
    online_.remove(thing.slot);
    gunners_.remove(thing.slot);
    if (here) mod_.moby_kill(thing.slot);
    stopped_.erase(thing.slot);
}

void Toybox::drop(std::size_t index) {
    kill(things_[index]);
    things_.erase(things_.begin() + static_cast<std::ptrdiff_t>(index));
}

// Its own code takes them away as it dies, and does not get to when it is taken away.
void Toybox::note_made() {
    made_.erase(std::remove_if(made_.begin(), made_.end(), [&](const Made& each) { return dead(each.slot) || class_in(each.slot) != each.oclass; }), made_.end());
    const auto& memory = mod_.memory();
    const gaddr first = moby(0), end = annihilation::every_mobys_end(mod_);
    for (int slot = 0; first + static_cast<gaddr>(slot) * annihilation::kMobySize < end; ++slot) {
        if (memory.read<std::uint8_t>(moby(slot) + kState) >= 0x80) continue;
        const int maker = mod_.moby_maker(slot);
        if (maker < 0 || std::any_of(made_.begin(), made_.end(), [slot](const Made& each) { return each.slot == slot; })) continue;
        const auto thing = std::find_if(things_.begin(), things_.end(), [&](const Thing& each) { return (each.stood.lives() ? each.slot : track_.slot(each.piece)) == maker; });
        const auto other = std::find_if(made_.begin(), made_.end(), [maker](const Made& each) { return each.slot == maker; });
        if (thing != things_.end()) made_.push_back({slot, class_in(slot), thing->id, thing->group});
        else if (other != made_.end()) made_.push_back({slot, class_in(slot), other->id, other->group});
        else continue;
        // It may have made some that stand before it in the table.
        slot = -1;
    }
}

template <class Fn>
void Toybox::kill_made(Fn&& which) {
    note_made();
    for (std::size_t i = made_.size(); i-- > 0;)
        if (which(made_[i])) {
            mod_.moby_kill(made_[i].slot);
            stopped_.erase(made_[i].slot);
            made_.erase(made_.begin() + static_cast<std::ptrdiff_t>(i));
        }
}

std::string Toybox::undo() {
    let_go();
    waiting_.clear();
    // The last that was put in: a spawner goes on making things of an earlier one, and Warfare is not undone.
    if (std::all_of(things_.begin(), things_.end(), [](const Thing& each) { return each.war; })) return "";
    const auto last = std::max_element(things_.begin(), things_.end(), [](const Thing& a, const Thing& b) { return a.group < b.group; });
    const int group = last->group;
    const bool spawner = last->stood.spawns.has_value();
    const std::string name = name_of(last->stood);
    int count = 0;
    kill_made([group](const Made& each) { return each.group == group; });
    for (std::size_t i = things_.size(); i-- > 0;)
        if (things_[i].group == group) {
            drop(i);
            ++count;
        }
    return count > 1 && !spawner ? std::to_string(count) + " objects" : name;
}

int Toybox::remove(Which which) {
    let_go();
    waiting_.clear();
    int count = 0;
    if (which != Which::Pieces) kill_made([](const Made&) { return true; });
    for (std::size_t i = things_.size(); i-- > 0;)
        if (which == Which::All || things_[i].stood.lives() == (which == Which::Lives)) {
            drop(i);
            ++count;
        }
    return count;
}

void Toybox::remove(const Pick& pick) {
    if (!there(pick)) return;
    let_go();
    if (pick.id >= 0) {
        kill_made([&pick](const Made& each) { return each.id == pick.id; });
        for (std::size_t i = 0; i < things_.size(); ++i)
            if (things_[i].id == pick.id) return drop(i);
        return;
    }
    if (const int half = upper(pick.slot); half >= 0) mod_.moby_kill(half);
    mod_.moby_kill(pick.slot);
    stopped_.erase(pick.slot);
}

std::vector<Stood> Toybox::all() const {
    std::vector<Stood> list;
    // What a spawner made it makes again.
    for (const Thing& thing : things_)
        if (const auto one = thing.from < 0 && !thing.war ? stood({thing.id, -1}) : std::nullopt) list.push_back(*one);
    list.insert(list.end(), waiting_.begin(), waiting_.end());
    return list;
}

void Toybox::queue(std::vector<Stood> things) {
    waiting_ = std::move(things);
    waiting_group_ = ++last_group_;
}

// ---- finding them ------------------------------------------------------------------------------------------

bool Toybox::line(const Vec& from, const Vec& to, int flags, Vec& hit) const {
    const auto& memory = mod_.memory();
    std::vector<gaddr> shapes;
    for (const int slot : held_) {
        shapes.push_back(memory.read<gaddr>(moby(slot) + kHits));
        memory.write<gaddr>(moby(slot) + kHits, 0);
    }
    float at[3] = {};
    const bool met = first_hit(mod_, {from.x, from.y, from.z}, {to.x, to.y, to.z}, flags, 0, at);
    for (std::size_t i = 0; i < held_.size(); ++i) memory.write<gaddr>(moby(held_[i]) + kHits, shapes[i]);
    if (met) hit = {at[0], at[1], at[2]};
    return met;
}

std::optional<Vec> Toybox::ground(const Vec& at, float up, float down) const {
    Vec hit;
    if (!line(at + Vec{0, 0, up}, at - Vec{0, 0, down}, kSolid, hit)) return std::nullopt;
    return hit;
}

std::optional<Vec> Toybox::aim(const Ray& ray, float most) const {
    const Vec to = ray.at(most);
    Vec at = to;
    const bool met = line(ray.from, to, kSolid, at);
    // Down from a little before it: a wall is no place to stand. Over nothing it is where it was pointed.
    const float back = std::fabs(ray.along.z) > 0.7f ? 0.1f : 0.6f;
    if (const auto floor = ground(at - ray.along * back, 0.6f, 60.0f)) return floor;
    return met ? std::optional<Vec>(at) : std::nullopt;
}

// Where the game has it round what is seen.
bool Toybox::ball_of(int slot, Vec& middle, float& radius) const {
    const auto& memory = mod_.memory();
    const gaddr at = moby(slot);
    middle = {memory.read<float>(at + kBall), memory.read<float>(at + kBall + 4), memory.read<float>(at + kBall + 8)};
    radius = memory.read<float>(at + kBall + 12);
    if (radius > 100.0f) {
        // One that has not been drawn yet has it in the units of its model.
        middle = middle * (1.0f / 1024.0f);
        radius /= 1024.0f;
    }
    return radius > 0.05f && radius < 100.0f;
}

// One of the level's own that there is something to see of.
bool Toybox::wild(int slot) const {
    const auto& memory = mod_.memory();
    const gaddr at = moby(slot), hero = memory.read<gaddr>(kHeroMoby), parent = memory.read<gaddr>(at + kParent);
    if (dead(slot) || at == hero || at == memory.read<gaddr>(kRatchet) || (parent && parent == hero)) return false;
    if ((memory.read<std::uint16_t>(at + kMode) & kUnseen) || memory.read<std::uint8_t>(at + kDrawn) == 0) return false;
    // Gear is what somebody wears or holds, the hero's backpack too.
    const std::string kind = annihilation::class_kind(class_in(slot));
    return !kind.empty() && kind != "Unseen" && kind != "Shot" && kind != "Gear";
}

Toybox::Pick Toybox::pick(const Ray& ray, float most) const {
    // Scenery is met where it is. The rest has a ball round it, which may be much bigger than what is seen of
    // it: of those the pointer is in, the one whose middle it is nearest to, as big as they are. The level hides
    // those whose ball begins behind it, but for one that the eye itself is in: the ground that one stands on is
    // met before its middle when one points at its feet.
    Pick best, wall;
    float blocked = most, least = 1.0f, hidden = most;
    if (Vec hit; line(ray.at(kEyeInWall), ray.at(most), kLevelOnly, hit)) hidden = std::max(length(hit - ray.from), kEyeInWall) + 0.5f;
    std::vector<int> ours;
    const auto meets = [&](const Vec& middle, float radius, const Pick& which) {
        radius = std::max(radius, kLeastBall);
        const float along = dot(middle - ray.from, ray.along), aside = length(middle - ray.at(along));
        if (along <= 0 || aside > radius) return;
        const float half = std::sqrt(radius * radius - aside * aside);
        if (along - half * 0.5f >= blocked || along - half >= hidden || aside / radius >= least) return;
        least = aside / radius;
        best = which;
    };
    const auto is_scenery = [](const Thing& thing) { return !thing.stood.lives() && !thing.stood.spawns && thing.stood.toy.piece.kind == PieceKind::Scenery; };
    for (const Thing& thing : things_) {
        if (!is_scenery(thing)) continue;
        const annihilation::Shape* shape = scenery_.shape(annihilation::scenery_of(thing.stood.toy.piece));
        const auto far = shape ? shape->meets(ray, thing.stood.at, thing.stood.yaw, thing.stood.how.scale) : std::nullopt;
        if (!far || *far >= blocked) continue;
        blocked = *far;
        wall = {thing.id, -1};
    }
    for (const Thing& thing : things_) {
        const Pick self{thing.id, -1};
        for (const int slot : slots(self)) ours.push_back(slot);
        if (is_scenery(thing)) continue;
        Vec middle;
        float radius;
        if (ball(self, middle, radius)) meets(middle, radius, self);
    }
    const auto& memory = mod_.memory();
    const gaddr first = moby(0), end = annihilation::every_mobys_end(mod_);
    for (int slot = 0; first + static_cast<gaddr>(slot) * annihilation::kMobySize < end; ++slot) {
        if (memory.read<std::uint8_t>(moby(slot) + kState) >= 0x80 || std::find(ours.begin(), ours.end(), slot) != ours.end() || !wild(slot)) continue;
        Vec middle;
        float radius;
        if (ball_of(slot, middle, radius) && radius < kMostBall) meets(middle, radius, {-1, slot});
    }
    return best ? best : wall;
}

bool Toybox::there(const Pick& pick) const {
    if (pick.id >= 0) {
        const Thing* thing = find(pick.id);
        return thing && !gone(*thing);
    }
    return pick.slot >= 0 && !dead(pick.slot);
}

std::vector<int> Toybox::slots(const Pick& pick) const {
    std::vector<int> list;
    const Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr;
    const int slot = thing ? thing->stood.lives() ? thing->slot : track_.slot(thing->piece) : pick.slot;
    if (slot < 0) return list;
    list.push_back(slot);
    if (const int half = upper(slot); half >= 0) list.push_back(half);
    if (thing && is_manned(thing->stood.toy))
        for (const int half : gunners_.crew(slot)) list.push_back(half);
    if (thing && thing->part >= 0 && !dead(thing->part)) list.push_back(thing->part);
    return list;
}

std::string Toybox::name(const Pick& pick) const {
    if (const Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr) return name_of(thing->stood);
    return pick.slot >= 0 ? annihilation::class_name(class_in(pick.slot)) : "";
}

bool Toybox::ball(const Pick& pick, Vec& middle, float& radius) const {
    if (!there(pick)) return false;
    if (const Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr; thing && !thing->stood.lives() && !thing->stood.spawns && thing->stood.toy.piece.kind == PieceKind::Scenery) {
        const annihilation::Shape* shape = scenery_.shape(annihilation::scenery_of(thing->stood.toy.piece));
        if (!shape) return false;
        const Vec size = Vec{shape->size[0], shape->size[1], shape->size[2]} * thing->stood.how.scale;
        middle = thing->stood.at + Vec{0, 0, size.z / 2};
        radius = length(size) / 2;
        return true;
    }
    const std::vector<int> all = slots(pick);
    if (const Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr; thing && thing->stood.spawns && all.empty()) {
        middle = thing->stood.at + Vec{0, 0, kPadBall * 0.5f};
        radius = kPadBall;
        return true;
    }
    if (all.empty() || !ball_of(all[0], middle, radius)) return false;
    Vec other;
    float size;
    if (all.size() > 1 && ball_of(all[1], other, size)) {
        middle = (middle + other) * 0.5f;
        radius = std::max(radius, size);
    }
    return true;
}

Vec Toybox::place(const Pick& pick) const {
    const Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr;
    if (thing && !thing->stood.lives() && (thing->stood.spawns || !thing->stood.how.runs)) return thing->stood.at;
    const std::vector<int> all = slots(pick);
    if (all.empty()) return {};
    const gaddr at = moby(all[0]) + kPosition;
    return {mod_.memory().read<float>(at), mod_.memory().read<float>(at + 4), mod_.memory().read<float>(at + 8)};
}

float Toybox::facing(const Pick& pick) const {
    const Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr;
    if (thing && !thing->stood.lives()) return thing->stood.yaw;
    const std::vector<int> all = slots(pick);
    return all.empty() ? 0.0f : mod_.memory().read<float>(moby(all[0]) + kYaw);
}

std::optional<Stood> Toybox::stood(const Pick& pick) const {
    if (!there(pick)) return std::nullopt;
    if (const Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr) {
        Stood one = thing->stood;
        // One that flies stands over where it was put.
        if (one.lives() && !annihilation::Bosses::flies(one.toy.oclass)) {
            one.at = place(pick);
            one.at.z -= annihilation::hovers(one.toy.oclass) + annihilation::Online::height(one.toy.oclass);
            one.yaw = facing(pick);
        }
        // Where it was left.
        if (const int slot = one.spawns || !rides(one.toy) ? -1 : track_.slot(thing->piece); slot >= 0) {
            one.at = place(pick);
            one.yaw = mod_.memory().read<float>(moby(slot) + kYaw);
        }
        return one;
    }
    const int oclass = class_in(pick.slot), level = mod_.loaded_level();
    if (!annihilation::has_class(oclass, level) || annihilation::is_comic(level)) return std::nullopt;
    const std::string kind = annihilation::class_kind(oclass);
    const bool lives = kind == "Enemy" || kind == "Boss" || annihilation::find_ally(oclass);
    Stood one{lives ? somebody(oclass, level) : object(oclass, level), {}, place(pick), facing(pick)};
    one.how.runs = !lives;
    if (const annihilation::Ally* ally = annihilation::find_ally(oclass); ally && ally->fights) one.how.side = Side::Friend;
    return one;
}

// ---- in hand -----------------------------------------------------------------------------------------------

template <class Fn>
void Toybox::stop(int slot, Fn&& why) {
    const auto& memory = mod_.memory();
    const gaddr at = moby(slot);
    auto known = stopped_.find(slot);
    // Another has the slot since.
    if (known != stopped_.end() && (dead(slot) || class_in(slot) != known->second.oclass || memory.read<gaddr>(at + kUpdate) != 0)) {
        stopped_.erase(known);
        known = stopped_.end();
    }
    if (dead(slot)) return;
    if (known == stopped_.end()) known = stopped_.emplace(slot, Stopped{class_in(slot), memory.read<gaddr>(at + kUpdate), false, false, false}).first;
    why(known->second);
    if (known->second.any()) {
        memory.write<gaddr>(at + kUpdate, 0);
    } else {
        if (known->second.update) memory.write<gaddr>(at + kUpdate, known->second.update);
        stopped_.erase(known);
    }
}

void Toybox::take(const Pick& pick) {
    let_go();
    held_ = slots(pick);
    if (const Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr; thing && !thing->stood.lives())
        for (const int slot : track_.slots(thing->piece))
            if (std::find(held_.begin(), held_.end(), slot) == held_.end()) held_.push_back(slot);
    for (const int slot : held_) stop(slot, [](Stopped& each) { each.held = true; });
}

void Toybox::let_go() {
    for (const int slot : held_)
        if (stopped_.count(slot)) stop(slot, [](Stopped& each) { each.held = false; });
    held_.clear();
}

bool Toybox::move(const Pick& pick, const Vec& to) {
    if (!there(pick)) return false;
    Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr;
    if (thing && !thing->stood.lives()) {
        thing->stood.at = to;
        return thing->piece < 0 || track_.shift(thing->piece, spot_of(to, thing->stood.yaw));
    }
    const auto& memory = mod_.memory();
    const auto bounds = shared<void (*)(gaddr)>(mod_, Shared::UpdateBounds);
    const Vec by = to - place(pick);
    for (const int slot : slots(pick)) {
        const gaddr at = moby(slot);
        const float parts[] = {by.x, by.y, by.z};
        for (gaddr i = 0; i < 3; ++i) memory.write<float>(at + kPosition + i * 4, memory.read<float>(at + kPosition + i * 4) + parts[i]);
        if (bounds) bounds(at);
    }
    if (thing) thing->stood.at = to;
    return true;
}

bool Toybox::turn(const Pick& pick, float to) {
    if (!there(pick)) return false;
    to = std::remainder(to, 6.2831853f);
    if (Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr) {
        thing->stood.yaw = to;
        if (!thing->stood.lives()) return thing->piece < 0 || track_.shift(thing->piece, spot_of(thing->stood.at, to));
    }
    for (const int slot : slots(pick)) mod_.memory().write<float>(moby(slot) + kYaw, to);
    return true;
}

Toybox::Pick Toybox::change(const Pick& pick, const How& how) {
    const auto one = stood(pick);
    if (!one) return {};
    if (one->spawns) {
        find(pick.id)->stood.how = how;
        return pick;
    }
    Stood again = *one;
    again.how = how;
    again.how.count = 1;
    const int group = pick.id >= 0 ? find(pick.id)->group : ++last_group_;
    const bool still = frozen(pick);
    remove(pick);
    if (!make(again, group).empty()) return {};
    const Pick made{things_.back().id, -1};
    if (still) freeze(made, true);
    return made;
}

Toybox::Pick Toybox::resize(const Pick& pick, float times) {
    if (!there(pick)) return {};
    if (Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr) {
        // It is what it makes that would have a size.
        if (thing->stood.spawns) return pick;
        How how = thing->stood.how;
        how.scale = std::clamp(how.scale * times, kScaleLeast, kScaleMost);
        times = how.scale / thing->stood.how.scale;
        if (!thing->stood.lives()) return how == thing->stood.how ? pick : change(pick, how);
        thing->stood.how.scale = how.scale;
    }
    const auto bounds = shared<void (*)(gaddr)>(mod_, Shared::UpdateBounds);
    for (const int slot : slots(pick)) {
        const gaddr at = moby(slot);
        mod_.memory().write<float>(at + kScale, mod_.memory().read<float>(at + kScale) * times);
        if (bounds) bounds(at);
    }
    return pick;
}

bool Toybox::frozen(const Pick& pick) const {
    if (const Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr; thing && thing->stood.spawns) return !thing->stood.spawns->on;
    const std::vector<int> all = slots(pick);
    const auto known = all.empty() ? stopped_.end() : stopped_.find(all[0]);
    return known != stopped_.end() && known->second.itself;
}

void Toybox::freeze(const Pick& pick, bool on) {
    if (Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr; thing && thing->stood.spawns) {
        thing->stood.spawns->on = !on;
        return;
    }
    for (const int slot : slots(pick)) stop(slot, [on](Stopped& each) { each.itself = on; });
}

// Whether there is anything in one of the level's own that could be called so.
bool Toybox::thinks(int slot) const {
    const std::string kind = annihilation::class_kind(class_in(slot));
    return kind == "Enemy" || kind == "Boss" || kind == "Character" || annihilation::find_ally(class_in(slot)) || annihilation::is_online(class_in(slot));
}

// A hit waits for it, or its last one has it die: that is no thought.
bool Toybox::hurt(int slot) const {
    const auto& memory = mod_.memory();
    const gaddr at = moby(slot), vars = memory.read<gaddr>(at + kVars);
    if (const gaddr hit = memory.read<std::uint8_t>(at + kWaitingHit); hit < kHitCount && memory.read<gaddr>(annihilation::here(mod_, kRing) + hit * kHitSize + kHitVictim) == at) return true;
    const gaddr record = vars && (memory.read<std::uint16_t>(at + kMode) & kTakesHits) ? memory.read<gaddr>(vars) : 0;
    return record && memory.read<std::int16_t>(record + kMostHealth) > 0 && memory.read<float>(record) <= 0;
}

// The level's own as well. They can be hurt all the same: for that each runs for a tick.
void Toybox::hold_everybody() {
    if (!world_.still) {
        std::vector<int> all;
        for (const auto& each : stopped_)
            if (each.second.everybody) all.push_back(each.first);
        for (const int slot : all) stop(slot, [](Stopped& each) { each.everybody = false; });
        return;
    }
    const auto hold = [&](int slot) {
        const auto known = stopped_.find(slot);
        if (hurt(slot)) {
            if (known != stopped_.end() && known->second.everybody) stop(slot, [](Stopped& each) { each.everybody = false; });
            return;
        }
        if (known == stopped_.end() || !known->second.everybody || known->second.oclass != class_in(slot)) stop(slot, [](Stopped& each) { each.everybody = true; });
    };
    std::vector<int> ours;
    for (const Thing& thing : things_)
        for (const int slot : slots({thing.id, -1})) {
            ours.push_back(slot);
            if (thing.stood.lives() && thing.wake_in == 0 && !thing.arrives && !only_stands(thing.stood.toy)) hold(slot);
        }
    const gaddr first = moby(0), end = annihilation::every_mobys_end(mod_);
    for (int slot = 0; first + static_cast<gaddr>(slot) * annihilation::kMobySize < end; ++slot)
        if (!dead(slot) && thinks(slot) && std::find(ours.begin(), ours.end(), slot) == ours.end()) hold(slot);
}

// ---- each tick ---------------------------------------------------------------------------------------------

void Toybox::heal() const { mod_.memory().write<std::int32_t>(kHealth, mod_.memory().read<std::int32_t>(kHerosMost)); }

void Toybox::wake(Thing& thing) {
    const auto& memory = mod_.memory();
    if (annihilation::Online::is(thing.stood.toy.oclass)) {
        thing.wake_in = 0;
        if (thing.stood.how.still) return freeze({thing.id, -1}, true);
        return online_.start(thing.slot);
    }
    // Not before the game has run it for the first time, in which it sets itself up: as a level begins that takes a while.
    if (memory.read<std::uint8_t>(moby(thing.slot) + kState) == 0 && thing.asleep < kSleepsMost) {
        ++thing.asleep;
        return;
    }
    if (--thing.wake_in > 0) return;
    if (is_manned(thing.stood.toy)) {
        if (thing.stood.how.still) freeze({thing.id, -1}, true);
        return;
    }
    const int oclass = thing.stood.toy.oclass;
    if (thing.fights) annihilation::wake(memory, moby(thing.slot), oclass);
    if (!annihilation::Bosses::flies(oclass)) annihilation::let_over_rims(memory, moby(thing.slot));
    turncoats_.start(thing.slot);
    // Some set themselves up in their first tick.
    if (thing.health) set_health(thing.slot, thing.health);
    if (thing.stood.how.still) thing.wake_in = -kStillTicks;
}

// Some Tyhrranoids leap out where a dropship hangs, one by one, and then it fights.
void Toybox::land_crew(std::size_t index) {
    Thing& ship = things_[index];
    if (ship.crew < 0 || !bosses_.unloading(ship.slot) || ++ship.pause < kNextOut) return;
    ship.pause = 0;
    if (ship.crew == 0) {
        ship.crew = -1;
        return bosses_.unloaded(ship.slot, annihilation::Bosses::Next::Fight);
    }
    --ship.crew;
    Stood one;
    one.toy = somebody(kCrewClass, kCrewLevel);
    one.how.side = ship.stood.how.side;
    const float turn = static_cast<float>(ship.crew) * 1.5708f;
    one.at = ship.stood.at + Vec{std::cos(turn) * 2.0f, std::sin(turn) * 2.0f, 0};
    if (const auto floor = ground(one.at, kStopUp, 20.0f)) one.at = *floor;
    one.yaw = ship.stood.yaw;
    make(one, ship.group);  // the ship may be elsewhere in the list now
}

bool Toybox::is_friend(const Thing& thing) { return thing.stood.lives() && thing.stood.how.side == Side::Friend; }

// jumping_boss_leap_around: a Twin jumps to 20 units from whom she is after, which the arena has room for on all sides.
// Elsewhere that can be over nothing, or where she stands already. She is given ground to come down on, across from her
// first, then nearer to him.
void Toybox::land_twin(int slot) const {
    constexpr int kGathers = 19;
    constexpr gaddr kGoesTo = 0x2F0, kAfter = 0x190;
    constexpr float kLeast = 8.0f, kStep = 6.0f;
    const auto& memory = mod_.memory();
    const gaddr at = moby(slot), vars = memory.read<gaddr>(at + kVars);
    if (vars == 0 || memory.read<std::uint8_t>(at + kState) != kGathers) return;
    const auto vec = [&](gaddr from) { return Vec{memory.read<float>(from), memory.read<float>(from + 4), memory.read<float>(from + 8)}; };
    const auto lands = [&](const Vec& to, const Vec& from) {
        const auto floor = ground(to, kStep, kStep);
        return floor && std::hypot(to.x - from.x, to.y - from.y) >= kLeast ? floor : std::nullopt;
    };
    const Vec from = vec(at + kPosition);
    if (lands(vec(vars + kGoesTo), from)) return;
    const gaddr after = memory.read<gaddr>(vars + kAfter);
    const Vec middle = after ? vec(after + kPosition) : from;
    const float across = std::atan2(middle.y - from.y, middle.x - from.x);
    for (const float far : {20.0f, 14.0f, 9.0f})
        for (int i = 0; i < 8; ++i) {
            const float way = across + static_cast<float>(i % 2 ? -(i + 1) / 2 : i / 2) * 45.0f * kDegree;
            const auto floor = lands(middle + Vec{std::cos(way) * far, std::sin(way) * far, 0}, from);
            if (!floor) continue;
            memory.write<float>(vars + kGoesTo, floor->x);
            memory.write<float>(vars + kGoesTo + 4, floor->y);
            memory.write<float>(vars + kGoesTo + 8, floor->z);
            return;
        }
}

// All that the arena does for its fighters.
void Toybox::run() {
    for (std::size_t i = 0; i < things_.size(); ++i) {
        if (!things_[i].stood.lives()) continue;
        if (things_[i].wake_in > 0) wake(things_[i]);
        else if (things_[i].wake_in < 0 && ++things_[i].wake_in == 0) freeze({things_[i].id, -1}, true);
        else annihilation::step_in(mod_.memory(), moby(things_[i].slot));
        if (things_[i].stood.toy.oclass == kTwin) land_twin(things_[i].slot);
        if (annihilation::Bosses::lands_crew(things_[i].stood.toy.oclass)) land_crew(i);
    }
    bosses_.tick();
    turncoats_.tick();
    gunners_.tick();
    if (ticks_ % kFoesEvery == 0 && (world_.chaos || online_.any() || gunners_.any() || std::any_of(things_.begin(), things_.end(), is_friend))) look_for_foes();
    follow_hero();
    run_online();
    if (world_.chaos) return;
    for (Thing& thing : things_)
        if (thing.stood.lives() && gunners_.wrecked(thing.slot)) thing.fights = false;
    const bool friends = std::any_of(things_.begin(), things_.end(), is_friend);
    const auto add = shared<void (*)(gaddr, int)>(mod_, Shared::RosterAdd);
    if (!add) return;
    for (const Thing& thing : things_) {
        if (!thing.stood.lives() || !thing.fights || gone(thing) || annihilation::Turncoats::is(thing.stood.toy.oclass)) continue;
        // One that fights everybody has both sides after it.
        const bool all = against_all(thing.stood);
        if (friends) add(moby(thing.slot), thing.stood.how.side == Side::Friend ? kHerosSide : kEnemiesSide);
        if (all) add(moby(thing.slot), kHerosSide);
    }
}

void Toybox::tick() {
    ++ticks_;
    // A hero who gets up again is in a level as it was before anything was put in, without another load of it.
    const bool down = mod_.memory().read<std::int32_t>(kHealth) <= 0;
    if (down_ && !down && std::any_of(things_.begin(), things_.end(), [this](const Thing& thing) { return gone(thing); })) forget(To::Same);
    down_ = down;
    blows_.spare_hero(world_.unhurt);
    // Giant Clank feels his hits by himself: they are made good.
    if (world_.unhurt && !down && mod_.memory().read<std::uint8_t>(kBody) == OPENRAC_HERO_BODY_GIANT_CLANK && mod_.memory().read<std::int32_t>(kHealth) < mod_.memory().read<std::int32_t>(kHerosMost)) heal();
    if (world_.slow != slowed_) {
        slowed_ = world_.slow;
        mod_.time_stretch(slowed_);
    }
    // The level puts in its own first.
    const bool settled = here_ >= kSettles || ++here_ >= kSettles;
    for (int i = 0; i < kEach && settled && !waiting_.empty(); ++i) {
        const Stood next = waiting_.front();
        waiting_.erase(waiting_.begin());
        if (const std::string wrong = make(next, waiting_group_); !wrong.empty()) mod_.warn(name_of(next.toy) + ": " + wrong);
    }
    if (settled && !along_.empty()) bring_along();
    if (!things_.empty() || !made_.empty()) note_made();
    for (std::size_t i = things_.size(); i-- > 0;) {
        const Thing& thing = things_[i];
        const bool lost = gone(thing);
        // A scene may take them out of the level, as the flight to Aquatos does: who follows comes again.
        if (lost && paused_ && follows(thing)) along_.push_back(thing.stood);
        if (lost || (thing.stood.lives() && place({thing.id, -1}).z < thing.stood.at.z - kFallen)) drop(i);
    }
    annihilation::clear_shells(mod_);
    paused_ = false;
    if (settled) run_spawners();
    run();
    if (settled) run_warfare();
    if (settled) run_chaos();
    if (world_.still || were_still_) hold_everybody();
    were_still_ = world_.still;
    track_.tick();
    if (ticks_ % 6 == 0) {
        std::vector<Vec> about;
        openrac_pose hero{};
        hero.size = sizeof hero;
        if (mod_.hero_pose(hero)) about.push_back({hero.position[0], hero.position[1], hero.position[2]});
        for (const Thing& thing : things_)
            if (thing.stood.lives() && about.size() < 24) about.push_back(place({thing.id, -1}));
        if (!about.empty()) track_.tend(about);
    }
    blows_.tick();
}

void Toybox::forget(To to) {
    std::vector<Stood> back;
    if (to == To::Nowhere) along_.clear();
    if (to == To::Other)
        for (const Thing& thing : things_)
            if (follows(thing)) along_.push_back(thing.stood);
    if (to == To::Same) {
        for (const Thing& thing : things_)
            if (thing.from < 0 && !thing.war) back.push_back(thing.stood);
        back.insert(back.end(), waiting_.begin(), waiting_.end());
    }
    queue(std::move(back));
    things_.clear();
    made_.clear();
    foes_.clear();
    stopped_.clear();
    held_.clear();
    here_ = 0;
    were_still_ = false;
    in_chaos_ = false;
    loose_.clear();
    war_next_ = war_room_ = 0;
    walk_.clear();
    slowed_ = 1;
    bosses_.clear();
    blows_.clear();
    turncoats_.clear();
    online_.clear();
    gunners_.clear();
    turncoats_.fight_all(false);
    online_.fight_all(false);
    gunners_.fight_all(false);
    track_.clear();
}

}  // namespace sandbox
