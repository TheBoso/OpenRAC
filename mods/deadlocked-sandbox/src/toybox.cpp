#include "toybox.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "catalogue.hpp"
#include "rac4.hpp"

namespace sandbox {
namespace {

using namespace rac4;

constexpr float kReach = 24.0f;
constexpr int kWakeTicks = 3, kStillTicks = 20, kStillShip = 75, kSleepsMost = 120;
constexpr int kGlow = 7721;
constexpr float kApart = 2.2f, kTurnApart = 2.4f;     // of several at once: a spiral
constexpr float kWalkersApart = 9.0f;                 // the Landstalkers' legs reach far
constexpr float kFallen = 90.0f;                      // under its place, for one that is lost
constexpr float kSkyAbove = 150.0f, kSkyBelow = 150.0f; // how far from where it stands a Hovership of another planet goes
constexpr int kEach = 3;                              // a tick, of a scene
constexpr int kSettles = 45;    // ticks of play in a level, before anything is put in
constexpr float kEyeInWall = 1.0f;
constexpr float kPadBall = 0.9f;                      // of a spawner that has no pad
constexpr float kLeastBall = 0.35f, kMostBall = 12.0f; // of what can be pointed at
constexpr float kPartNear = 12.0f;                    // how far from somebody a part of them is, at most

// Those that are of no use to anybody unless they do what they do at home.
bool always_runs(const Toy& toy) {
    const Class* const known = toy.form == Toy::Form::Object ? find_class(toy.oclass) : nullptr;
    return known && (rides(toy) || known->kind == Kind::Crate || known->kind == Kind::Pickup || known->kind == Kind::Pad);
}

// A vehicle's variables are as a level has them, so what suits a mission there is put right: it is there from the start
// and not put away for a pad to bring; it is not locked, for another game only, or with the hero in it already; and no
// other mobys of the level belong to it. The Landstalker is a turret that stands where it is unless it has legs.
struct Garage {
    int oclass;
    gaddr there, legs;
    std::array<gaddr, 4> off;     // bytes, 0 for none
    gaddr links;
    int linked;
    gaddr rule;                   // its byte in the rules of a match
};
constexpr Garage kGarages[] = {
    {8248, 0x35F, 0x2F0, {0x354}, 0, 0, 3},                        // Landstalker (ridden_vehicle_init, walker_reset)
    {8292, 0x2D4, 0, {0x2D5, 0x334}, 0x354, 7, 0},                 // Puma (turret_vehicle_init)
    {8276, 0x20F, 0, {0x20E, 0x210, 0x212}, 0, 0, 2},              // Hoverbike (hoverbike_setup)
    {8366, 0x1D4, 0, {0x1D5, 0x1D6, 0x1DC}, 0x188, 18, 1},         // Hovership (hover_ship_init)
    {9790, 0x14C, 0, {0xCB, 0x272, 0x273}, 0, 0, 0},               // Hover Turret (turret_setup)
};

// A Landstalker's gun with no legs, and the byte that says whether it has them (gun_turret_reset).
constexpr int kWalkingGun = 10018, kStandingGun = kWalkingGun + kOtherForm;
constexpr gaddr kGunLegs = 0x224;

constexpr int kLegs = 8507, kGhostLegs = 9329, kLegsAway = 3;     // the lower half of a trooper, and its state when it is put away

SceneryKey key_of(const Toy& toy) { return {toy.level, toy.sort, toy.oclass}; }

}  // namespace

gaddr Toybox::moby(int slot) const { return moby_in(mod_, slot); }
int Toybox::class_in(int slot) const { return mod_.memory().read<std::uint16_t>(moby(slot) + kClass); }
bool Toybox::dead(int slot) const { return slot < 0 || slot >= mobys(mod_) || mod_.memory().read<std::uint8_t>(moby(slot) + kState) >= kDead; }

const Toybox::Thing* Toybox::find(int id) const {
    const auto at = std::find_if(things_.begin(), things_.end(), [id](const Thing& each) { return each.id == id; });
    return id < 0 || at == things_.end() ? nullptr : &*at;
}

bool Toybox::gone(const Thing& thing) const {
    // A spawner goes on without its pad.
    if (thing.stood.spawns) return false;
    if (thing.stood.toy.scenery()) return !stage_.has(thing.scene);
    if (dead(thing.slot) || class_in(thing.slot) != moby_class(thing.stood.toy.oclass)) return true;
    // A pair of legs that is shot is put away unseen, for the next trooper that comes apart (home_wanderer_die).
    return (thing.stood.toy.oclass == kLegs || thing.stood.toy.oclass == kGhostLegs) && mod_.memory().read<std::uint8_t>(moby(thing.slot) + kState) == kLegsAway;
}

// ---- making and taking away --------------------------------------------------------------------------------

std::string Toybox::put(const Toy& toy, const How& how, const Vec& at, float yaw) {
    const int group = ++last_group_;
    for (int i = 0; i < std::max(1, how.count); ++i) {
        const float n = static_cast<float>(i), out = i == 0 ? 0.0f : (toy.oclass == kWalkingGun ? kWalkersApart : kApart) * std::max(1.0f, how.scale) * std::sqrt(n);
        Stood one{toy, how, {at.x + std::cos(n * kTurnApart) * out, at.y + std::sin(n * kTurnApart) * out, at.z}, yaw, {}};
        one.how.count = 1;
        if (i > 0)
            if (const auto floor = ground(one.at, 3.0f, 12.0f)) one.at = *floor;
        if (std::string wrong = world_.covered && glows(toy) ? make_later(one, group) : make(one, group); !wrong.empty()) return i ? std::to_string(i) + " of " + std::to_string(how.count) + ": " + wrong : wrong;
    }
    return "";
}

// Once the menu is closed, for the player to see them appear.
std::string Toybox::make_later(const Stood& stood, int group) {
    if (count() >= kThingsMost) return "Object limit reached: remove something first.";
    if (!mod_.moby_prepare_from(moby_class(stood.toy.oclass), stood.toy.level)) return "This level has no room for " + class_name(stood.toy.oclass) + ".";
    later_.emplace_back(stood, group);
    return "";
}

std::string Toybox::make(const Stood& stood, int group, bool shown) {
    if (things_.size() >= kThingsMost) return "Object limit reached: remove something first.";
    Thing thing;
    thing.id = ++last_id_;
    thing.group = group;
    thing.war = group == kWarGroup;
    thing.stood = stood;
    const Toy& toy = stood.toy;
    if (always_runs(toy)) thing.stood.how.runs = true;
    if (stood.spawns) {
        thing.slot = pad(stood);
    } else if (toy.scenery()) {
        if (!scenery_.has(key_of(toy))) return "OpenRAC has not extracted that level yet.";
        if ((thing.scene = stage_.add(key_of(toy), stood.at, stood.yaw, stood.how.scale, stood.how.solid)) < 0) return "This level has no room for more scenery.";
    } else if (std::string wrong = live(thing, shown); !wrong.empty()) {
        return wrong;
    }
    things_.push_back(std::move(thing));
    return "";
}

// A moby of any level's class: its slot, below 0 when there is no room.
int Toybox::send(const Stood& stood, int oclass, int level, std::uint32_t flags, float reach) {
    openrac_spawn_from from{};
    from.oclass = moby_class(oclass);
    from.level = level;
    const float at[3] = {stood.at.x, stood.at.y, stood.at.z};
    std::copy(at, at + 3, from.position);
    std::copy(at, at + 3, from.centre);
    std::fill(from.extent, from.extent + 3, reach);
    from.yaw = stood.yaw;
    from.scale = stood.how.scale == 1.0f ? 0.0f : stood.how.scale;
    from.flags = flags | kit_of(oclass);
    const int slot = mod_.moby_spawn_from(from);
    if (slot < 0) return -1;
    // A slot that comes round again is a new moby's.
    for (Thing& each : things_)
        if (each.slot == slot) each.slot = -1;
    stopped_.erase(slot);
    loose_.erase(slot);
    return slot;
}

std::string Toybox::live(Thing& thing, bool shown) {
    const Toy& toy = thing.stood.toy;
    const How& how = thing.stood.how;
    if (rides(toy) && !drives_on(toy.oclass, mod_.loaded_level())) return "The " + class_name(toy.oclass) + " cannot be driven on this planet.";
    if (rides(toy) && !vehicle_room()) return "Vehicle limit reached: remove one first.";
    std::uint32_t flags = 0;
    if (toy.lives()) {
        flags = OPENRAC_SPAWN_FROM_ALONE | (how.side == Side::Friend ? OPENRAC_SPAWN_FROM_FRIENDLY : OPENRAC_SPAWN_FROM_HOSTILE);
        if (how.side == Side::Calm) flags |= OPENRAC_SPAWN_FROM_NO_HERO;
    }
    if (shown && glows(toy)) flags |= OPENRAC_SPAWN_FROM_ARRIVE;
    // A war is not fought in one place.
    thing.slot = send(thing.stood, toy.oclass, toy.level, flags, kReach * (thing.war ? 2.0f : 1.0f));
    if (thing.slot < 0) return "This level has no room for " + class_name(toy.oclass) + ".";
    for (const Garage& each : kGarages) {
        if (each.oclass != toy.oclass) continue;
        const gaddr vars = word(mod_, moby(thing.slot) + kVars);
        if (!vars) continue;
        mod_.memory().write<std::uint8_t>(vars + each.there, 1);
        // A match without this vehicle puts it away as it sets itself up.
        if (const gaddr rules = word(mod_, mod_.relocate(kMatchRules))) mod_.memory().write<std::uint8_t>(rules + each.rule, 1);
        if (each.legs) mod_.memory().write<std::uint8_t>(vars + each.legs, 1);
        for (const gaddr flag : each.off)
            if (flag) mod_.memory().write<std::uint8_t>(vars + flag, 0);
        for (gaddr i = 0; i < static_cast<gaddr>(each.linked); ++i) mod_.memory().write<std::int32_t>(vars + each.links + i * 4, -1);
        if (each.oclass == kShip && toy.level != mod_.loaded_level()) let_fly(vars, thing.stood.at.z);
    }
    // It asks for its legs as it sets itself up, or stands on a base.
    if (const gaddr vars = toy.oclass == kStandingGun ? word(mod_, moby(thing.slot) + kVars) : 0) mod_.memory().write<std::uint8_t>(vars + kGunLegs, 0);
    if (toy.lives()) thing.wake_in = kWakeTicks;
    else if (!how.runs) stand(thing.slot);
    return "";
}

// A Hovership keeps to the sky of the planet it is from: here it gets the sky around where it stands, and
// an area with no volumes, as the one it names is another here or none.
void Toybox::let_fly(gaddr vars, float z) const {
    auto memory = mod_.memory();
    memory.write<float>(vars + kShipCeiling, z + kSkyAbove);
    memory.write<float>(vars + kShipFloor, z - kSkyBelow);
    const gaddr empty = mod_.guest_block("area", kAreaSize * 2);
    if (!empty) return;
    for (gaddr i = 0; i < kAreaSize * 2; i += 4) memory.write<std::uint32_t>(empty + i, 0);
    const auto away = static_cast<std::int32_t>(empty - word(mod_, mod_.relocate(kAreas)) - kAreaFirst), size = static_cast<std::int32_t>(kAreaSize);
    memory.write<std::int32_t>(vars + kShipArea, away / size + (away % size > 0 ? 1 : 0));
}

bool Toybox::vehicle_room() const {
    const int count = static_cast<int>(word(mod_, mod_.relocate(kVehicleCount)));
    if (count < kVehiclesMost) return true;
    for (int i = 0; i < kVehiclesMost; ++i)
        if (!word(mod_, mod_.relocate(kVehicles) + static_cast<gaddr>(i) * kVehicleSize + kVehicleMoby)) return true;
    return false;
}

// What it is made of beside itself: a walker's upper half, what somebody holds.
std::vector<int> Toybox::parts(int slot) const {
    std::vector<int> list;
    if (dead(slot)) return list;
    const auto& memory = mod_.memory();
    const gaddr whole = moby(slot);
    const Vec at = vec(mod_, whole + kPosition);
    for (int i = 0, n = mobys(mod_); i < n; ++i) {
        const gaddr each = moby(i);
        // The glow it appears with goes on by itself.
        if (i != slot && class_in(i) != kGlow && memory.read<gaddr>(each + kParent) == whole && memory.read<std::uint8_t>(each + kState) < kDead && length(vec(mod_, each + kPosition) - at) < kPartNear) list.push_back(i);
    }
    return list;
}

// The hero gets off what is about to go, as the game has them do it (vehicle_eject_hero).
void Toybox::let_off(int slot) const {
    for (const gaddr hero : heroes(mod_)) {
        const gaddr vehicle = word(mod_, hero + kHeroVehicle);
        if (!vehicle || word(mod_, vehicle + kVehicleMoby) != moby(slot)) continue;
        const bool drives = word(mod_, vehicle + kVehicleDriver) == hero;
        if (const auto leave = rac4::game<void (*)(gaddr, gaddr, int, int)>(mod_, drives ? kExitDriver : kExitPassenger)) leave(vehicle, hero, 1, 0);
        // That leaves who rides a Hoverbike as they are, for the game has them thrown off it.
        if (static_cast<int>(word(mod_, hero + kHeroState)) != kRidesBike) continue;
        const gaddr set = word(mod_, word(mod_, hero + kHeroMethods) + kSetAction);
        if (const auto act = mod_.function_at<void (*)(gaddr, int, int, int, int)>(set)) act(hero, kStands, 1, 1, 1);
    }
}

void Toybox::kill_moby(int slot) {
    let_off(slot);
    std::vector<int> all = parts(slot);
    all.push_back(slot);
    for (const int each : all) {
        mod_.moby_kill(each);
        stopped_.erase(each);
        loose_.erase(each);
    }
}

void Toybox::kill(Thing& thing) {
    if (thing.scene >= 0) stage_.drop(thing.scene);
    else if (!dead(thing.slot) && class_in(thing.slot) == moby_class(thing.stood.toy.oclass)) kill_moby(thing.slot);
}

void Toybox::drop(std::size_t index) {
    kill(things_[index]);
    things_.erase(things_.begin() + static_cast<std::ptrdiff_t>(index));
}

// Its own code takes them away as it dies, and does not get to when it is taken away.
void Toybox::note_made() {
    made_.erase(std::remove_if(made_.begin(), made_.end(), [&](const Made& each) { return dead(each.slot) || class_in(each.slot) != each.oclass; }), made_.end());
    std::map<int, std::pair<int, int>> makers;      // by slot: whose it is, and with what it was put in
    for (const Thing& thing : things_)
        if (thing.slot >= 0) makers[thing.slot] = {thing.id, thing.group};
    for (const Made& each : made_) makers[each.slot] = {each.id, each.group};
    const auto& memory = mod_.memory();
    for (int slot = 0, n = mobys(mod_); slot < n; ++slot) {
        if (memory.read<std::uint8_t>(moby(slot) + kState) >= kDead || makers.count(slot)) continue;
        const int maker = mod_.moby_maker(slot);
        const auto known = maker < 0 ? makers.end() : makers.find(maker);
        if (known == makers.end()) continue;
        const auto [id, group] = known->second;
        made_.push_back({slot, class_in(slot), id, group});
        makers[slot] = {id, group};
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
    if (!later_.empty()) {
        const int group = later_.back().second;
        const std::string name = name_of(later_.back().first);
        const auto first = std::find_if(later_.begin(), later_.end(), [group](const auto& each) { return each.second == group; });
        const auto many = later_.end() - first;
        later_.erase(first, later_.end());
        // Those of it that are there already go as well.
        if (std::none_of(things_.begin(), things_.end(), [group](const Thing& each) { return each.group == group; })) return many > 1 ? std::to_string(many) + " objects" : name;
    }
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
    if (which != Which::Pieces) {
        kill_made([](const Made&) { return true; });
        count += static_cast<int>(later_.size());
        later_.clear();
    }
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
    kill_moby(pick.slot);
}

std::vector<Stood> Toybox::all() const {
    std::vector<Stood> list;
    // What a spawner made it makes again.
    for (const Thing& thing : things_)
        if (const auto one = thing.from < 0 && !thing.war ? stood({thing.id, -1}) : std::nullopt) list.push_back(*one);
    for (const auto& each : later_) list.push_back(each.first);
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
    Met met;
    const bool is = line_test(mod_, from, to, flags, met);
    for (std::size_t i = 0; i < held_.size(); ++i) memory.write<gaddr>(moby(held_[i]) + kHits, shapes[i]);
    if (is) hit = met.at;
    return is;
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
    const gaddr at = moby(slot);
    middle = vec(mod_, at + kBall) * (1 / kBallUnit);
    radius = mod_.memory().read<float>(at + kBall + 12) / kBallUnit;
    return std::isfinite(radius) && radius > 0.05f && radius < 100.0f;
}

bool Toybox::heros(int slot) const {
    const gaddr at = moby(slot), parent = word(mod_, at + kParent);
    const std::vector<gaddr> all = heroes(mod_);
    return std::any_of(all.begin(), all.end(), [&](gaddr hero) {
        const gaddr body = word(mod_, hero + kHeroMoby);
        return body && (at == body || parent == body);
    });
}

bool Toybox::theirs(int slot) const {
    if (dead(slot) || class_in(slot) == 0 || heros(slot) || stage_.ours(slot)) return false;
    if (std::any_of(made_.begin(), made_.end(), [slot](const auto& each) { return each.slot == slot; })) return false;
    const gaddr at = moby(slot), parent = word(mod_, at + kParent);
    return std::none_of(things_.begin(), things_.end(), [&](const Thing& thing) { return thing.slot >= 0 && (thing.slot == slot || (parent && parent == moby(thing.slot))); });
}

// One of the level's own that there is something to see of.
bool Toybox::wild(int slot) const {
    const auto& memory = mod_.memory();
    const gaddr at = moby(slot);
    if (dead(slot) || !find_class(class_in(slot)) || heros(slot) || stage_.ours(slot)) return false;
    return !(memory.read<std::uint16_t>(at + kMode) & kUnseen) && memory.read<std::uint8_t>(at + kInView) != 0 && memory.read<std::uint16_t>(at + kDrawFrom) != 0;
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
    for (const Thing& thing : things_) {
        if (thing.scene < 0) continue;
        const Shape* shape = scenery_.shape(key_of(thing.stood.toy));
        const auto far = shape ? shape->meets(ray, thing.stood.at, thing.stood.yaw, thing.stood.how.scale) : std::nullopt;
        if (!far || *far >= blocked) continue;
        blocked = *far;
        wall = {thing.id, -1};
    }
    for (const Thing& thing : things_) {
        const Pick self{thing.id, -1};
        for (const int slot : slots(self)) ours.push_back(slot);
        if (thing.scene >= 0) continue;
        Vec middle;
        float radius;
        if (ball(self, middle, radius)) meets(middle, radius, self);
    }
    for (int slot = 0, n = mobys(mod_); slot < n; ++slot) {
        if (std::find(ours.begin(), ours.end(), slot) != ours.end() || !wild(slot)) continue;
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
    const Thing* const thing = pick.id >= 0 ? find(pick.id) : nullptr;
    if (thing && thing->scene >= 0) return stage_.slots(thing->scene);
    const int slot = thing ? thing->slot : pick.slot;
    if (dead(slot)) return {};
    std::vector<int> list = parts(slot);
    list.insert(list.begin(), slot);
    return list;
}

int Toybox::slot(const Pick& pick) const {
    const Thing* const thing = pick.id >= 0 ? find(pick.id) : nullptr;
    return pick.id < 0 ? pick.slot : thing && thing->scene < 0 && !thing->stood.spawns ? thing->slot : -1;
}

std::string Toybox::name(const Pick& pick) const {
    if (const Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr) return name_of(thing->stood);
    return pick.slot >= 0 ? class_name(class_in(pick.slot)) : "";
}

bool Toybox::ball(const Pick& pick, Vec& middle, float& radius) const {
    if (!there(pick)) return false;
    const Thing* const thing = pick.id >= 0 ? find(pick.id) : nullptr;
    if (thing && thing->scene >= 0) {
        const Shape* shape = scenery_.shape(key_of(thing->stood.toy));
        if (!shape) return false;
        const Vec size = Vec{shape->size[0], shape->size[1], shape->size[2]} * thing->stood.how.scale;
        middle = thing->stood.at + Vec{0, 0, size.z / 2};
        radius = length(size) / 2;
        return true;
    }
    const int slot = thing ? thing->slot : pick.slot;
    if (thing && thing->stood.spawns && dead(slot)) {
        middle = thing->stood.at + Vec{0, 0, kPadBall * 0.5f};
        radius = kPadBall;
        return true;
    }
    return ball_of(slot, middle, radius);
}

Vec Toybox::place(const Pick& pick) const {
    const Thing* const thing = pick.id >= 0 ? find(pick.id) : nullptr;
    if (thing && (thing->stood.spawns || thing->scene >= 0)) return thing->stood.at;
    const int slot = thing ? thing->slot : pick.slot;
    return dead(slot) ? Vec{} : vec(mod_, moby(slot) + kPosition);
}

float Toybox::facing(const Pick& pick) const {
    const Thing* const thing = pick.id >= 0 ? find(pick.id) : nullptr;
    if (thing && (thing->stood.spawns || thing->scene >= 0)) return thing->stood.yaw;
    const int slot = thing ? thing->slot : pick.slot;
    return dead(slot) ? 0.0f : mod_.memory().read<float>(moby(slot) + kYaw);
}

std::optional<Stood> Toybox::stood(const Pick& pick) const {
    if (!there(pick)) return std::nullopt;
    Stood one;
    if (const Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr) {
        one = thing->stood;
    } else {
        const int oclass = class_in(pick.slot), level = mod_.loaded_level();
        const std::vector<int> levels = levels_with(oclass);
        if (levels.empty()) return std::nullopt;
        one.toy = toy_of_class(oclass, std::find(levels.begin(), levels.end(), level) != levels.end() ? level : levels.front());
        one.how.runs = !one.lives();
        if (usual_ally(one.toy)) one.how.side = Side::Friend;
    }
    // Where it is now.
    one.at = place(pick);
    one.yaw = facing(pick);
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
    const Thing* const thing = pick.id >= 0 ? find(pick.id) : nullptr;
    if (thing && thing->scene >= 0) return;
    for (const int slot : held_) stop(slot, [](Stopped& each) { each.held = true; });
}

void Toybox::let_go() {
    for (const int slot : held_)
        if (stopped_.count(slot)) stop(slot, [](Stopped& each) { each.held = false; });
    held_.clear();
}

bool Toybox::move(const Pick& pick, const Vec& to) {
    if (!there(pick)) return false;
    Thing* const thing = pick.id >= 0 ? find(pick.id) : nullptr;
    if (thing && thing->scene >= 0) {
        thing->stood.at = to;
        stage_.move(thing->scene, to, thing->stood.yaw);
        return true;
    }
    const Vec by = to - place(pick);
    for (const int slot : slots(pick)) {
        const gaddr at = moby(slot);
        put_vec(mod_, at + kPosition, vec(mod_, at + kPosition) + by);
        update_bounds(mod_, at);
    }
    if (thing) thing->stood.at = to;
    return true;
}

bool Toybox::turn(const Pick& pick, float to) {
    if (!there(pick)) return false;
    to = std::remainder(to, 2 * kPi);
    if (Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr) {
        thing->stood.yaw = to;
        if (thing->scene >= 0) {
            stage_.move(thing->scene, thing->stood.at, to);
            return true;
        }
    }
    for (const int slot : slots(pick)) {
        mod_.memory().write<float>(moby(slot) + kYaw, to);
        update_bounds(mod_, moby(slot));
    }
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
    if (!make(again, group, false).empty()) return {};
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
        if (thing->scene >= 0) return how == thing->stood.how ? pick : change(pick, how);
        thing->stood.how.scale = how.scale;
    }
    for (const int slot : slots(pick)) {
        const gaddr at = moby(slot);
        mod_.memory().write<float>(at + kScale, mod_.memory().read<float>(at + kScale) * times);
        update_bounds(mod_, at);
    }
    return pick;
}

void Toybox::stand(int slot) { stop(slot, [](Stopped& each) { each.itself = true; }); }

bool Toybox::frozen(const Pick& pick) const {
    if (const Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr; thing && thing->stood.spawns) return !thing->stood.spawns->on;
    const std::vector<int> all = slots(pick);
    if (!all.empty() && frozen_.count(all[0])) return true;
    const auto known = all.empty() ? stopped_.end() : stopped_.find(all[0]);
    return known != stopped_.end() && known->second.itself;
}

void Toybox::freeze(const Pick& pick, bool on) {
    if (Thing* thing = pick.id >= 0 ? find(pick.id) : nullptr; thing && thing->stood.spawns) {
        thing->stood.spawns->on = !on;
        return;
    }
    for (const int slot : slots(pick)) {
        stop(slot, [on](Stopped& each) { each.itself = on; });
        if (on && thinks(slot)) frozen_[slot] = class_in(slot);
        else frozen_.erase(slot);
    }
}

// Whether there is anything in one of the level's own that could be called so.
bool Toybox::thinks(int slot) const {
    const Class* const known = find_class(class_in(slot));
    return known && (has_mind(*known) || known->kind == Kind::Character) && !heros(slot);
}

// A hit waits for it, or its last one has it die: that is no thought.
bool Toybox::hurt(int slot) const {
    const auto& memory = mod_.memory();
    const gaddr at = moby(slot);
    if (memory.read<std::uint8_t>(at + kWaitingHit) != kNoHit) return true;
    const gaddr damage = record(mod_, at, kDamageRecord);
    return damage && memory.read<std::int32_t>(damage + kHealthFull) > 0 && memory.read<float>(damage + kHealthLeft) <= 0;
}

// One the player froze can be hurt all the same: for that it runs for a tick, with all that it is made of.
void Toybox::hold_frozen() {
    std::map<int, bool> runs;
    for (auto each = frozen_.begin(); each != frozen_.end();) {
        if (dead(each->first) || class_in(each->first) != each->second) {
            each = frozen_.erase(each);
            continue;
        }
        int whole = each->first;
        for (const auto& other : frozen_)
            if (word(mod_, moby(each->first) + kParent) == moby(other.first)) whole = other.first;
        runs[whole] = runs[whole] || hurt(each->first);
        ++each;
    }
    for (const auto& each : frozen_) {
        int whole = each.first;
        for (const auto& other : frozen_)
            if (word(mod_, moby(each.first) + kParent) == moby(other.first)) whole = other.first;
        const auto known = stopped_.find(each.first);
        const bool stands = known != stopped_.end() && known->second.itself;
        if (stands == runs[whole]) stop(each.first, [stands](Stopped& one) { one.itself = !stands; });
    }
}

// The level's own as well, and as above.
void Toybox::hold_everybody() {
    if (!world_.still) {
        std::vector<int> all;
        for (const auto& each : stopped_)
            if (each.second.everybody) all.push_back(each.first);
        for (const int slot : all) stop(slot, [](Stopped& each) { each.everybody = false; });
        return;
    }
    const auto hold = [&](int slot, bool now) {
        const auto known = stopped_.find(slot);
        if (now) {
            if (known != stopped_.end() && known->second.everybody) stop(slot, [](Stopped& each) { each.everybody = false; });
            return;
        }
        if (known == stopped_.end() || !known->second.everybody || known->second.oclass != class_in(slot)) stop(slot, [](Stopped& each) { each.everybody = true; });
    };
    // The upper half of somebody is hurt with the lower one.
    std::set<int> ours;
    const auto hold_all = [&](int slot) {
        std::vector<int> all = parts(slot);
        all.push_back(slot);
        const bool now = std::any_of(all.begin(), all.end(), [this](int each) { return hurt(each); });
        for (const int each : all) {
            ours.insert(each);
            hold(each, now);
        }
    };
    for (const Thing& thing : things_) {
        if (thing.slot < 0) continue;
        ours.insert(thing.slot);
        if (thing.stood.lives() && !gone(thing) && thing.wake_in == 0) hold_all(thing.slot);
    }
    for (int slot = 0, n = mobys(mod_); slot < n; ++slot)
        if (!ours.count(slot) && !dead(slot) && thinks(slot)) hold_all(slot);
}

// ---- each tick ---------------------------------------------------------------------------------------------

void Toybox::wake(Thing& thing) {
    const auto& memory = mod_.memory();
    const gaddr at = moby(thing.slot);
    // Not before the game has run it for the first time, in which it sets itself up: as a level begins that takes a while.
    if (memory.read<std::uint8_t>(at + kState) == 0 && thing.asleep < kSleepsMost) {
        ++thing.asleep;
        return;
    }
    if (--thing.wake_in > 0) return;
    const How& how = thing.stood.how;
    if (how.health)
        if (const gaddr damage = record(mod_, at, kDamageRecord)) {
            memory.write<float>(damage + kHealthLeft, static_cast<float>(how.health));
            memory.write<std::int32_t>(damage + kHealthFull, how.health);
        }
    if (how.damage != 1.0f) mod_.moby_damage_set(thing.slot, how.damage);
    if (follows(thing)) mod_.moby_follow(thing.slot, true);
    // A Dropship comes down first.
    if (how.still) thing.wake_in = thing.stood.toy.oclass == kDropship ? -kStillShip : -kStillTicks;
}

void Toybox::tick() {
    ++ticks_;
    const gaddr hero = rac4::hero(mod_);
    // A hero who gets up again may be in a level as it was before anything was put in, without another load of it.
    const bool down = hero && mod_.memory().read<float>(hero + kHeroHealth) <= 0;
    const auto lost = [this](const Thing& thing) { return !thing.stood.spawns && gone(thing); };
    if (down_ && !down && !things_.empty() && std::all_of(things_.begin(), things_.end(), lost)) forget(To::Same);
    down_ = down;
    if (world_.slow != slowed_) {
        slowed_ = world_.slow;
        mod_.time_stretch(slowed_);
    }
    // The level puts in its own first.
    const bool settled = here_ >= kSettles || ++here_ >= kSettles;
    for (int i = 0; i < kEach && settled && !waiting_.empty(); ++i) {
        const Stood next = waiting_.front();
        waiting_.erase(waiting_.begin());
        if (const std::string wrong = make(next, waiting_group_, false); !wrong.empty()) mod_.warn(name_of(next.toy) + ": " + wrong);
    }
    for (int i = 0; i < kEach && settled && !world_.covered && !later_.empty(); ++i) {
        const auto [next, group] = later_.front();
        later_.erase(later_.begin());
        if (const std::string wrong = make(next, group); !wrong.empty()) mod_.warn(name_of(next.toy) + ": " + wrong);
    }
    if (settled && !along_.empty()) bring_along();
    if (!things_.empty() || !made_.empty()) note_made();
    for (std::size_t i = things_.size(); i-- > 0;) {
        const Thing& thing = things_[i];
        if (gone(thing) || (thing.stood.lives() && place({thing.id, -1}).z < thing.stood.at.z - kFallen)) drop(i);
    }
    if (settled) run_spawners();
    for (Thing& thing : things_) {
        if (!thing.stood.lives()) continue;
        if (thing.wake_in > 0) wake(thing);
        else if (thing.wake_in < 0 && ++thing.wake_in == 0) freeze({thing.id, -1}, true);
    }
    follow_hero();
    if (settled) run_warfare();
    if (settled) run_chaos();
    if (!frozen_.empty()) hold_frozen();
    if (world_.still || were_still_) hold_everybody();
    were_still_ = world_.still;
    if (ticks_ % 6 == 0 && std::any_of(things_.begin(), things_.end(), [](const Thing& thing) { return thing.scene >= 0; })) {
        std::vector<Vec> about;
        for (const gaddr each : heroes(mod_))
            if (const gaddr body = word(mod_, each + kHeroMoby)) about.push_back(vec(mod_, body + kPosition));
        for (const Thing& thing : things_)
            if (thing.stood.lives() && about.size() < 24) about.push_back(place({thing.id, -1}));
        if (!about.empty()) stage_.tend(about);
    }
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
        for (const auto& each : later_) back.push_back(each.first);
        back.insert(back.end(), waiting_.begin(), waiting_.end());
    }
    queue(std::move(back));
    later_.clear();
    things_.clear();
    made_.clear();
    stopped_.clear();
    frozen_.clear();
    held_.clear();
    loose_.clear();
    here_ = 0;
    were_still_ = false;
    war_next_ = war_room_ = 0;
    walk_.clear();
    slowed_ = 1;
    stage_.clear();
}

}  // namespace sandbox
