// A course, in Annihilation Nation's own canyon. The arena starts one of its courses, which brings the
// canyon in, the fade, the music and the panel at the end; that course's own things are put away again
// before anybody sees them, and ours stand in their place. The addresses' names are the decomp's.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

#include "arena.hpp"
#include "arena_memory.hpp"
#include "catalogue.hpp"
#include "wake.hpp"

namespace annihilation {
namespace {

using namespace level7;

constexpr gaddr kCourseReset = 0x003BA970;       // arena_challenge_reset(controller)
constexpr gaddr kSay = 0x003A2380;               // sound_stream_queue_add(line, moby, ?, volume)
constexpr gaddr kSoundsStop = 0x004A95C0;        // class_sounds_stop(sound, moby)
constexpr gaddr kItemRequest = 0x0044D628;       // hero_item_request(item)

// The courses' controller (arena_l07_controller_update): of its own fields, how many of a
// course's announcements have been made, and whether the hero is unhurt, for a skill point.
constexpr gaddr kAnnounced = 0xA2, kUnhurt = 0xB0;
constexpr gaddr kCounts = 0x94, kCountsEnd = 0xAE;

// The hero's.
constexpr gaddr kHero = 0x001A4BE0;
constexpr gaddr kHeroState = kHero + 0x25C4, kHeroDoing = kHero + 0x25CC, kHealth = kHero + 0x2850, kItemOut = kHero + 0x1200, kItem = kHero + 0x1228,
                kItemLocked = kHero + 0x28C9;
constexpr gaddr kMostHealth = 0x00142668;        // hero_max_health
constexpr int kDead = 57, kInLava = 125;
constexpr int kDying = 20;                       // the kind of state those are

constexpr int kPlacer = 0x1A4A;                  // the arena's marks for its own courses' tiles, tiles themselves
constexpr int kPlacerReady = 0, kPlacerAway = 2;

constexpr gaddr kDoorUpdate = 0x003B24C8;        // extending_platform_update
constexpr gaddr kDoorOpen = 0x14;                // of its fields: how far it is, 0 to 1
constexpr std::uint8_t kDoorAsked = 4;           // that it opens, among the bits at kEntered

constexpr float kNear = 2.6f, kUnder = 1.5f, kOver = 4.0f;  // of a checkpoint and the finish, across and up
constexpr float kTooNear = 1.0f, kShort = 1.5f;
constexpr float kInTheWay = 2.5f;                // of the hero, for one that comes in
constexpr float kUnderfoot = 4.0f;               // how far down is still over a floor
constexpr float kAloft = 1.5f;                   // over it, and for longer than a jump:
constexpr int kFlies = 90;
constexpr float kDarkRate = 0.04f;               // a tick
constexpr float kDrainRate = 0.006f;             // the arena's own
constexpr int kNoteTicks = 2 * 60;
constexpr int kRiseTicks = 30;
constexpr int kOverTicks = 12;                   // of the dark in which it starts over: the game has room again by then
constexpr float kFootingDown = 30.0f;            // how far under the hero a floor is still the one they fight over
// Of those who stand on a course with more of them than the game has at once: how near one is there, how many come in a
// tick, and how much further away one has to be to make room for it.
constexpr float kStandsFrom = 110.0f, kFurther = 12.0f;
constexpr float kRuns = 95.0f;                    // the game runs nobody who is much further from the camera
constexpr int kStandATick = 3;
constexpr int kBoards = 3;                       // ticks until one aboard a saucer has set itself up
constexpr std::uint16_t kAsleep = 0x0002;        // in a moby's mode: its update does not run
constexpr int kApart = 6, kAgain = 2 * 60;       // ticks between two who teleport in, and until one comes again
constexpr float kReachMost = 36.0f;              // of anyone's own arena
constexpr int kHelpTicks = 6 * 60;
constexpr int kGoodLines[] = {0x4F, 0x50, 0x67, 0x68, 0x69};  // the announcer's, at a course's end

}  // namespace

void Arena::want_course(const std::function<void(const Group&)>& want) const {
    const auto bring = [&](const Piece& piece) {
        Group one;
        one.oclass = piece_class(piece);
        one.level = piece_level(piece);
        want(one);
    };
    for (const Piece& piece : challenge_.course->pieces) bring(piece);
    bring(mark_of({}, true));
    if (!challenge_.course->checkpoints.empty()) bring(mark_of({}, false));
    for (const Placed& each : challenge_.course->placed) {
        want(each.group);
        if (each.drops.empty()) continue;
        Group one;
        one.oclass = kDropped;
        one.level = each.group.level;
        want(one);
    }
}

// What one that is placed takes for its arena.
Turncoats::Ground Arena::ground_of(const Placed& placed) {
    Turncoats::Ground ground{};
    Track::place(placed.spot, ground.centre);
    const float reach = std::clamp(static_cast<float>(placed.notices) * 0.6f, 6.0f, kReachMost);
    ground.extent[0] = ground.extent[1] = reach;
    ground.extent[2] = 10.0f;
    ground.reach = static_cast<float>(placed.roams);
    return ground;
}

gaddr Arena::course_controller() const {
    return moby(mod_.memory().read<std::int32_t>(mod_.memory().read<gaddr>(terminal() + kVars) + kCourseSlot));
}

bool Arena::course_is_starting() const {
    const int state = state_of(course_controller());
    return state == kCourseFading || state == kCourseRunning;
}

// The arena's marks stand where its own courses have their floors.
void Arena::hide_placers(bool hidden) const {
    const auto& memory = mod_.memory();
    for (gaddr at = memory.read<gaddr>(kMobys), end = memory.read<gaddr>(kMobysEnd); at < end; at += 0x100)
        if (memory.read<std::uint16_t>(at + kClass) == kPlacer && state_of(at) < 0x80)
            memory.write<std::uint8_t>(at + kState, hidden ? kPlacerAway : kPlacerReady);
}

// The canyon's ten doors, which its own courses open as the hero comes near: a course of ours may go
// through any of them, so all of them are open from the start.
void Arena::open_doors(bool open) const {
    const auto& memory = mod_.memory();
    for (gaddr at = memory.read<gaddr>(kMobys), end = memory.read<gaddr>(kMobysEnd); at < end; at += 0x100) {
        if (state_of(at) >= 0x80 || memory.read<gaddr>(at + kUpdate) != kDoorUpdate) continue;
        const std::uint8_t asked = memory.read<std::uint8_t>(at + kEntered);
        memory.write<std::uint8_t>(at + kEntered, static_cast<std::uint8_t>(open ? asked | kDoorAsked : asked & ~kDoorAsked));
        if (open) memory.write<float>(memory.read<gaddr>(at + kVars) + kDoorOpen, 1.0f);
    }
}

void Arena::stand_at(const Spot& spot) {
    const auto& memory = mod_.memory();
    const auto teleport = mod_.function_at<void (*)(gaddr, gaddr, int, int)>(kHeroTeleport);
    const gaddr place = mod_.guest_block("away", 32);
    if (!teleport || !place) throw openrac::Error("this disc's arena is not the one the mod knows");
    float at[3];
    Track::place(spot, at);
    // Two in the very same place are no distance apart, which neither the game's camera nor its hero can
    // work with. The hero comes a step short of whoever is there: still on the floor under both.
    for (const Fighter& fighter : fighters_) {
        const gaddr other = moby(fighter.slot) + kPosition;
        if (std::hypot(memory.read<float>(other) - at[0], memory.read<float>(other + 4) - at[1]) < kTooNear &&
            std::fabs(memory.read<float>(other + 8) - at[2]) < kUnder + kOver) {
            at[1] -= kShort;
            break;
        }
    }
    // Nobody dead does anything else (hero_can_change_state): only the level starting again undoes it.
    if (memory.read<std::int32_t>(kHeroDoing) == kDying) memory.write<std::int32_t>(kHeroDoing, 0);
    for (gaddr i = 0; i < 8; ++i) memory.write<float>(place + i * 4, i < 3 ? at[i] : i == 3 ? 1.0f : i == 6 ? Track::yaw(spot) : 0.0f);
    track_.tend({{at[0], at[1], at[2]}});
    teleport(place, place + 16, kHeroIdle, 1);
}

const Spot& Arena::last_spot() const {
    const Course& course = *challenge_.course;
    return run_.checkpoint < 0 ? (run_.from ? *run_.from : course.start) : course.checkpoints[static_cast<std::size_t>(run_.checkpoint)];
}

// The arena has just started the course that ours stands in for, and the screen is still dark.
void Arena::begin_course() {
    const auto& memory = mod_.memory();
    const gaddr arena = course_controller(), vars = memory.read<gaddr>(arena + kVars);
    const auto reset = mod_.function_at<void (*)(gaddr)>(kCourseReset);
    if (!reset) throw openrac::Error("this disc's arena is not the one the mod knows");
    // No skill point for that one.
    memory.write<std::uint8_t>(vars + kUnhurt, 0);
    reset(arena);
    hide_placers(true);
    open_doors(true);
    for (gaddr i = kCounts; i < kCountsEnd; i += 2) memory.write<std::uint16_t>(vars + i, 0);
    // All said already: its announcements, and with them its finish, are at places of its own.
    memory.write<std::uint16_t>(vars + kAnnounced, 0xFFFF);
    memory.write<std::uint8_t>(arena + kPrevious, 0);
    memory.write<std::uint8_t>(arena + kState, kCourseFading);
    memory.write<std::uint8_t>(arena + kEntered, static_cast<std::uint8_t>(memory.read<std::uint8_t>(arena + kEntered) & ~3u));

    run_ = {};
    run_.on = true;
    phase_ = Phase::Play;
    ticks_ = 0;
    if (!world_.enter()) {
        if (!builder_) return end_course(world_.problem(), false);
        unshown_ = challenge_.course->planet;
        builder_->say(world_.problem());
    }
    if (builder_) {
        workshop_.begin(*builder_, false, world_.ground());
        return run_building();
    }
    if (!track_.build(*challenge_.course)) return end_course("The level has no room for all of this course: take some of it out.", false);
    begin_orders();
    place_fighters();
    if (!enter_body()) return end_course("This game has only Ratchet to play as.", false);
    stand_at(challenge_.course->start);
}

void Arena::place_fighters() {
    coming_.clear();
    const std::vector<Placed>& placed = challenge_.course->placed;
    const bool many = std::count_if(placed.begin(), placed.end(), [](const Placed& each) { return each.waits(); }) > kPlacedAtOnce;
    for (const Placed& each : placed) {
        const bool later = !each.waits() || many;
        const int again = each.times > 0 ? each.times - 1 : -1;
        if (later) {
            coming_.push_back({each, each.times > 0 ? each.times : -1});
            coming_.back().stands = each.waits();
            continue;
        }
        float at[3];
        Track::place(each.spot, at);
        if (make(each.group, at, each.ally, &each) < 0) continue;
        Fighter& fighter = fighters_.back();
        fighter.required = each.counts();
        if (again != 0) {
            fighter.came = static_cast<int>(coming_.size());
            coming_.push_back({each, again, true});
        }
        fighter.notices = each.notices;
        fighter.roams = each.roams;
        hold(fighter);
    }
}

// Whether one comes now, with the hero near enough. Those that an objective waits for come after it as well.
bool Arena::wanted(const Coming& coming) const {
    const int now = run_.objective + 1, with = coming.placed.objective;
    return !coming.here && coming.left != 0 && coming.pause == 0 && (with == 0 || with == now || (with < now && coming.placed.counts()));
}

// Those that teleport in as the hero comes near, the nearest first and one after another.
void Arena::call_in(const openrac_pose& hero) {
    for (std::size_t i = 0; i < coming_.size(); ++i) {
        Coming& each = coming_[i];
        if (each.pause > 0) --each.pause;
        if (!each.here || std::any_of(fighters_.begin(), fighters_.end(), [i](const Fighter& f) { return f.came == static_cast<int>(i); })) continue;
        each.here = false;
        each.pause = each.placed.group.delay > 0 ? 0 : kAgain;
    }
    const auto away_from_hero = [&hero](const Coming& each) {
        float at[3];
        Track::place(each.placed.spot, at);
        return length(Vec{hero.position[0] - at[0], hero.position[1] - at[1], hero.position[2] - at[2]});
    };
    for (int i = 0; i < kStandATick; ++i) {
        int nearest = -1;
        float least = kStandsFrom;
        for (std::size_t k = 0; k < coming_.size(); ++k)
            if (coming_[k].stands && wanted(coming_[k]))
                if (const float away = away_from_hero(coming_[k]); away < least) least = away, nearest = static_cast<int>(k);
        if (nearest < 0 || (fighters_.size() >= static_cast<std::size_t>(kPlacedAtOnce) && !put_back(hero, least))) break;
        bring_in(nearest, hero);
    }
    if (run_.gap > 0) {
        --run_.gap;
        return;
    }
    int next = -1;
    float least = 1e9f;
    for (std::size_t i = 0; i < coming_.size(); ++i) {
        Coming& each = coming_[i];
        if (each.stands || !wanted(each)) continue;
        const float away = away_from_hero(each);
        // The game's missions wait for nobody.
        if (away > static_cast<float>(each.placed.notices) && !mark_for(each.placed, 0)) continue;
        if (each.waited++ < each.placed.group.delay * 60 || away >= least) continue;
        least = away;
        next = static_cast<int>(i);
    }
    if (next < 0 || (fighters_.size() >= static_cast<std::size_t>(kPlacedAtOnce) && !make_room(hero) && !put_back(hero, least))) return;
    bring_in(next, hero);
    run_.gap = kApart;
}

void Arena::bring_in(int index, const openrac_pose& hero) {
    Coming& each = coming_[static_cast<std::size_t>(index)];
    if (Bosses::lands_crew(each.placed.group.oclass)) return fly_in(index);
    float at[3];
    Track::place(each.placed.spot, at);
    // Not where the hero is.
    if (float floor[3]; !each.stands && std::hypot(at[0] - hero.position[0], at[1] - hero.position[1]) < kInTheWay && std::fabs(at[2] - hero.position[2]) < kOver && beside(hero, index, floor)) std::copy(floor, floor + 3, at);
    const Marked* mark = mark_for(each.placed, each.came);
    if (mark) {
        // As far from its first mark as it was put.
        const Vec on = mark->at - mark_for(each.placed, 0)->at;
        at[0] += on.x, at[1] += on.y, at[2] += on.z - (mark->rises ? kRisesBy : 0.0f);
    } else if (const float over = hovers(each.placed.group.oclass); over > 0) {
        at[2] = std::max(at[2], run_.footing.value_or(at[2]) + over);
    }
    if (make(each.placed.group, at, each.placed.ally, &each.placed) < 0) {
        each.pause = kTryAgain;
        if (++each.failed >= kTriesMost) each.left = 0;
        return;
    }
    Fighter& fighter = fighters_.back();
    fighter.required = each.placed.counts();
    fighter.roams = each.placed.roams;
    fighter.came = index;
    each.here = true;
    each.waited = 0;
    ++each.came;
    if (each.left > 0) --each.left;
    if (mark && follow(fighter, *mark)) {
        fighter.appears = !mark->rises;
        fighter.wake_in = kComesIn;
        return take_aboard(fighter.slot, each.placed);
    }
    if (each.stands) {
        fighter.notices = each.placed.notices;
        return hold(fighter);
    }
    // What it stands on is solid only once somebody is there.
    std::copy(at, at + 3, fighter.stood);
    fighter.stands = true;
    keep_on_floor(fighter);
    fighter.appears = true;
    fighter.wake_in = kComesIn;
    bosses_.start(fighter.slot);
}

// What one of the game's missions says of it, the `nth` time that it comes. Null for one that is to see to it itself,
// and where the mission's planet is not there or this OpenRAC cannot do it.
const Marked* Arena::mark_for(const Placed& placed, int nth) const {
    const int planet = world_.planet();
    if (!marks_ || planet == 0 || planet != challenge_.course->planet || !by_marks(placed, planet) || !has_marks(placed.group.oclass) || !mod_.has_moby_home()) return nullptr;
    const Marked& mark = marks_->of(planet, placed.marks[static_cast<std::size_t>(nth) % placed.marks.size()], placed.group.oclass);
    return mark.orders.empty() ? nullptr : &mark;
}

// One just made is told what its mark says, and has its level's own places for it.
bool Arena::follow(Fighter& fighter, const Marked& mark) const {
    const auto& memory = mod_.memory();
    const gaddr at = moby(fighter.slot), vars = memory.read<gaddr>(at + kVars);
    constexpr float there[3] = {0, 0, 0};  // the planet is where it is at home
    if (vars == 0 || !mod_.moby_home(fighter.slot, there)) return false;
    for (const Order& each : mark.orders) {
        if (each.size == 1) memory.write<std::int8_t>(vars + each.at, static_cast<std::int8_t>(each.value));
        else if (each.size == 2) memory.write<std::int16_t>(vars + each.at, static_cast<std::int16_t>(each.value));
        else memory.write<std::int32_t>(vars + each.at, each.value);
    }
    memory.write<std::uint8_t>(at + kUpdateFrom, 255);
    fighter.marked = true;
    fighter.roams = -1;
    return true;
}

// Whom a saucer lets down as it flies over the hero comes with it, out of sight (tyhrranoid_saucer_load_passengers).
void Arena::take_aboard(int saucer, const Placed& placed) {
    const auto& memory = mod_.memory();
    Group one;
    one.oclass = kDropped;
    one.level = placed.group.level;
    one.required = false;
    float at[3];
    for (gaddr i = 0; i < 3; ++i) at[i] = memory.read<float>(moby(saucer) + kPosition + i * 4);
    gaddr seat = memory.read<gaddr>(moby(saucer) + kVars) + kDropsAt;
    for (const int each : placed.drops) {
        const Marked& mark = marks_->of(one.level, each, kDropped);
        if (mark.orders.empty() || fighters_.size() >= static_cast<std::size_t>(kPlacedAtOnce) || make(one, at, false, &placed) < 0) return;
        Fighter& fighter = fighters_.back();
        follow(fighter, mark);
        const Order waits = waits_aboard();
        memory.write<std::int16_t>(memory.read<gaddr>(moby(fighter.slot) + kVars) + waits.at, static_cast<std::int16_t>(waits.value));
        fighter.aboard = saucer;
        fighter.since = run_.ticks;
        memory.write<std::int32_t>(seat, fighter.slot);
        seat += 4;
    }
}

// Those a saucer has let down fight on by themselves; with it go those it has not.
void Arena::leave_aboard() {
    const auto& memory = mod_.memory();
    for (std::size_t i = 0; i < fighters_.size();) {
        Fighter& each = fighters_[i];
        const int saucer = each.aboard;
        const gaddr mode = moby(each.slot) + kMode;
        const std::uint16_t now = memory.read<std::uint16_t>(mode);
        // It sleeps from then on, and the saucer wakes it as it lets it down.
        if (saucer >= 0 && run_.ticks == each.since + kBoards) memory.write<std::uint16_t>(mode, now | kAsleep);
        else if (saucer >= 0 && run_.ticks > each.since + kBoards && !(now & kAsleep)) each.aboard = -1;
        if (each.aboard < 0 || std::any_of(fighters_.begin(), fighters_.end(), [saucer](const Fighter& f) { return f.slot == saucer && f.oclass == kSaucer; })) {
            ++i;
            continue;
        }
        mod_.moby_kill(each.slot);
        fighters_.erase(fighters_.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

// The furthest of those who stand on the course goes, for one that is nearer: it is there again when the hero comes back.
bool Arena::put_back(const openrac_pose& hero, float nearer) {
    const auto& memory = mod_.memory();
    auto furthest = fighters_.end();
    float most = nearer + kFurther;
    for (auto fighter = fighters_.begin(); fighter != fighters_.end(); ++fighter) {
        if (fighter->came < 0 || !coming_[static_cast<std::size_t>(fighter->came)].stands) continue;
        const gaddr at = moby(fighter->slot) + kPosition;
        const float away = length(Vec{hero.position[0] - memory.read<float>(at), hero.position[1] - memory.read<float>(at + 4), hero.position[2] - memory.read<float>(at + 8)});
        if (away <= most) continue;
        most = away;
        furthest = fighter;
    }
    if (furthest == fighters_.end()) return false;
    Coming& each = coming_[static_cast<std::size_t>(furthest->came)];
    each.here = false;
    each.pause = 0;
    if (each.left >= 0) ++each.left;
    drop_part(*furthest);
    mod_.moby_kill(furthest->slot);
    fighters_.erase(furthest);
    return true;
}

// Who came with an objective that is over and is not to be defeated goes, the furthest from the hero first.
bool Arena::make_room(const openrac_pose& hero) {
    const auto& memory = mod_.memory();
    auto furthest = fighters_.end();
    float most = 0;
    for (auto fighter = fighters_.begin(); fighter != fighters_.end(); ++fighter) {
        if (fighter->required || fighter->ally || fighter->came < 0) continue;
        const int with = coming_[static_cast<std::size_t>(fighter->came)].placed.objective;
        if (with == 0 || with > run_.objective) continue;
        const gaddr at = moby(fighter->slot) + kPosition;
        const float away = std::hypot(memory.read<float>(at) - hero.position[0], memory.read<float>(at + 4) - hero.position[1]);
        if (away < most) continue;
        most = away;
        furthest = fighter;
    }
    if (furthest == fighters_.end()) return false;
    drop_part(*furthest);
    mod_.moby_kill(furthest->slot);
    fighters_.erase(furthest);
    return true;
}

void Arena::run_course() {
    const auto& memory = mod_.memory();
    const int state = state_of(course_controller());
    if (state != kCourseFading && state != kCourseRunning) return finish("The course was stopped.", false, true);
    world_.tick();
    if (run_.again > 0) return start_over();
    track_.tick();
    count_fighters();
    openrac_pose hero{};
    hero.size = sizeof hero;
    const bool there = mod_.hero_pose(hero);
    if (there) {
        std::vector<Vec> about{{hero.position[0], hero.position[1], hero.position[2]}};
        for (const Fighter& fighter : fighters_) {
            // One that still sleeps does not fall.
            if (fighter.notices >= 0) continue;
            const gaddr at = moby(fighter.slot) + kPosition;
            about.push_back({memory.read<float>(at), memory.read<float>(at + 4), memory.read<float>(at + 8)});
        }
        track_.tend(about);
    }
    if (state == kCourseFading || !there) return;
    ++run_.ticks;
    if (run_.note_ticks > 0) --run_.note_ticks;
    if (run_.dark > 0) {
        run_.dark = std::max(0.0f, run_.dark - kDarkRate);
        memory.write<float>(kFade, run_.dark);
    }
    const float over[3] = {hero.position[0], hero.position[1], hero.position[2] + 1.0f}, under[3] = {hero.position[0], hero.position[1], hero.position[2] - kFootingDown};
    if (float hit[3]; first_hit(mod_, over, under, kSolid, 0, hit) && hit[2] > world_.lowest()) run_.footing = hit[2];
    wake_placed(hero);
    call_in(hero);
    bosses_.tick();
    unload_dropships();
    turncoats_.tick();
    choose_sides();
    run_leaps();
    carry_crews();
    carry_parts();
    wake_fighters();
    leave_aboard();
    keep_to_places();

    const int doing = memory.read<std::int32_t>(kHeroState);
    const bool down = doing == kDead || doing == kInLava || hero.position[2] < world_.lowest();
    if (run_.rising > 0) {
        // The game lets go of a hero who was down only on its next frames.
        if (!down) run_.rising = 0;
        else if (--run_.rising == 0) {
            heal();
            stand_at(last_spot());
            run_.rising = kRiseTicks;
        }
        return;
    }
    if (down) return fall(doing == kDead);
    if (!rules_hold(hero)) return;
    const auto at = [&](const Spot& spot) {
        float middle[3];
        Track::place(spot, middle);
        const float up = hero.position[2] - middle[2];
        return std::hypot(hero.position[0] - middle[0], hero.position[1] - middle[1]) < kNear && up > -kUnder && up < kOver;
    };
    const Course& course = *challenge_.course;
    for (int i = 0; i < static_cast<int>(course.checkpoints.size()); ++i)
        if (!(run_.reached & 1u << i) && at(course.checkpoints[static_cast<std::size_t>(i)])) {
            run_.checkpoint = i;
            run_.reached |= 1u << i;
            track_.reached(i);
            run_.note = "Checkpoint";
            run_.note_ticks = kNoteTicks;
        }
    if (!course.objectives.empty()) return run_orders(hero);
    if (!at(course.finish)) return;
    if (!held()) return end_course("You won! \"" + challenge_.name + "\" complete.", true);
    run_.note = "Defeat everyone who has to be first";
    run_.note_ticks = kNoteTicks;
}

// Time, health and weapons, as the arena sees to them itself in its rounds (arena_challenge_rules_update).
bool Arena::rules_hold(const openrac_pose&) {
    const auto& memory = mod_.memory();
    const Rules& rules = challenge_.rules;
    const int health = memory.read<std::int32_t>(kHealth);
    if (rules.time_limit && run_.ticks >= rules.time_limit * 60) {
        end_course("Time is up.", false);
        return false;
    }
    if (rules.no_damage && health < run_.health) {
        end_course("You were hit.", false);
        return false;
    }
    if (rules.health_drain && (run_.drained += kDrainRate) >= 1.0f && health > 0) {
        run_.drained -= 1.0f;
        memory.write<std::int32_t>(kHealth, health - 1);
    }
    run_.health = std::max(run_.health, health);
    if (rules.weapon > 0) hold_weapon();
    return true;
}

void Arena::hold_weapon() const {
    const auto& memory = mod_.memory();
    if (memory.read<std::int32_t>(kItemOut) != 0 && memory.read<std::int32_t>(kItem) == challenge_.rules.weapon) {
        memory.write<std::uint8_t>(kItemLocked, 1);
        return;
    }
    memory.write<std::uint8_t>(kItemLocked, 0);
    if (const auto request = mod_.function_at<void (*)(int)>(kItemRequest)) request(challenge_.rules.weapon);
}

void Arena::release_weapon() const { mod_.memory().write<std::uint8_t>(kItemLocked, 0); }

void Arena::wake_placed(const openrac_pose& hero) {
    const auto& memory = mod_.memory();
    for (Fighter& fighter : fighters_) {
        if (fighter.notices < 0) continue;
        float away = 0;
        for (gaddr i = 0; i < 3; ++i) {
            const float d = hero.position[i] - memory.read<float>(moby(fighter.slot) + kPosition + i * 4);
            away += d * d;
        }
        if (fighter.settles > 0 && !fighter.update && away < kRuns * kRuns) hold(fighter);
        if (away > static_cast<float>(fighter.notices * fighter.notices)) continue;
        fighter.notices = -1;
        keep_on_floor(fighter);  // where that is, before it can jump
        land(fighter);
    }
}

// There is lava round most floors, and nobody but the hero knows: they keep to their part of the course,
// and one that walks or jumps keeps to where there is a floor.
void Arena::keep_to_places() {
    const auto& memory = mod_.memory();
    for (Fighter& fighter : fighters_) {
        if (fighter.marked || fighter.roams < 0 || fighter.notices >= 0 || Bosses::roams(fighter.oclass)) continue;
        const gaddr at = moby(fighter.slot);
        const float x = memory.read<float>(at + kPosition) - fighter.ground.centre[0], y = memory.read<float>(at + kPosition + 4) - fighter.ground.centre[1];
        const float away = std::hypot(x, y), most = static_cast<float>(fighter.roams);
        if (away > std::max(most, 0.05f)) {
            memory.write<float>(at + kPosition, fighter.ground.centre[0] + x / away * most);
            memory.write<float>(at + kPosition + 4, fighter.ground.centre[1] + y / away * most);
        }
        if (hovers(fighter.oclass) > 0) keep_aloft(fighter);
        else keep_on_floor(fighter);
    }
}

// One that hovers goes by the ground under it, and with none by the height 0: over water or a drop it would sink
// under everything. It stays over the hero's floor then, or over its own where that is the higher one.
void Arena::keep_aloft(const Fighter& fighter) const {
    if (!run_.footing) return;
    const auto& memory = mod_.memory();
    const gaddr one = moby(fighter.slot), at = one + kPosition;
    // As the game itself looks for it (raycast_down_height).
    const float x = memory.read<float>(at), y = memory.read<float>(at + 4), from[3] = {x, y, memory.read<float>(at + 8) + 0.5f}, to[3] = {x, y, 0.01f};
    float hit[3];
    const float ground = first_hit(mod_, from, to, kSolid, 0, hit) ? hit[2] : 0.0f;
    hover(memory, one, std::max(ground, *run_.footing) + hovers(fighter.oclass) - ground);
}

void Arena::keep_on_floor(Fighter& fighter) {
    if (fighter.aloft > kFlies) return;
    const auto& memory = mod_.memory();
    const gaddr at = moby(fighter.slot) + kPosition;
    const float here[3] = {memory.read<float>(at), memory.read<float>(at + 4), memory.read<float>(at + 8)};
    // From a step over it down, as the game's own walkers look for their ground (walker_probe_ground).
    const float from[3] = {here[0], here[1], here[2] + 1.0f}, to[3] = {here[0], here[1], here[2] - kUnderfoot};
    float hit[3];
    const float floor = first_hit(mod_, from, to, kSolid, moby(fighter.slot), hit) ? hit[2] : -1e9f;
    if (floor > world_.lowest()) {
        fighter.aloft = here[2] - floor > kAloft ? fighter.aloft + 1 : 0;
        fighter.stands = true;
        std::copy(here, here + 3, fighter.stood);
        fighter.stood[2] = floor;
    } else if (fighter.stands) {
        memory.write<float>(at, fighter.stood[0]);
        memory.write<float>(at + 4, fighter.stood[1]);
        memory.write<float>(at + 8, std::max(here[2], fighter.stood[2]));
    }
}

// One who fell with nothing left would die again where he is put.
void Arena::heal() const {
    const auto& memory = mod_.memory();
    if (memory.read<std::int32_t>(kHealth) <= 0) memory.write<std::int32_t>(kHealth, memory.read<std::int32_t>(kMostHealth));
}

// The hero is back at the last checkpoint, or it all starts over, or that was the last time.
void Arena::fall(bool dead) {
    const auto& memory = mod_.memory();
    const int lives = run_.trying ? 0 : challenge_.course->lives;
    ++run_.falls;
    if (lives && run_.falls >= lives) return end_course(lives == 1 ? (dead ? "You were beaten." : "You fell.") : "No lives are left.", false);
    run_.rising = kRiseTicks;
    run_.dark = 1.0f;
    memory.write<float>(kFade, run_.dark);
    if (challenge_.course->starts_over()) {
        remove_fighters();
        track_.remove();
        run_.again = kOverTicks;
        memory.write<std::int32_t>(kHealth, memory.read<std::int32_t>(kMostHealth));
    }
    heal();
    stand_at(last_spot());
    track_.put_back();
    if (!lives) return;
    run_.note = std::to_string(lives - run_.falls) + (lives - run_.falls == 1 ? " life left" : " lives left");
    run_.note_ticks = kNoteTicks;
}

// All of the course again, once the game has made room of what was there. The hero is held where it starts.
void Arena::start_over() {
    mod_.memory().write<float>(kFade, 1.0f);
    if (--run_.again > 0) return stand_at(last_spot());
    const Run before = std::exchange(run_, {});
    run_.on = true;
    run_.trying = before.trying;
    run_.from = before.from;
    run_.falls = before.falls;
    run_.note = before.note;
    run_.note_ticks = before.note_ticks;
    run_.dark = 1.0f;
    run_.rising = kRiseTicks;
    if (!track_.build(*challenge_.course)) return end_course("The level has no room for all of this course: take some of it out.", false);
    begin_orders();
    place_fighters();
    stand_at(last_spot());
}

// The arena's panel says how it went, and it fades back to its menu.
void Arena::end_course(std::string text, bool won) {
    if (run_.trying) return stop_trying(!won ? std::move(text) : challenge_.course->objectives.empty() ? "That was the finish." : "That was the last of it.");
    const auto& memory = mod_.memory();
    const gaddr arena = course_controller();
    if (won)
        if (const auto say = mod_.function_at<void (*)(int, gaddr, int, int)>(kSay)) say(kGoodLines[random_() % std::size(kGoodLines)], arena, 0, 100);
    if (const auto stop = mod_.function_at<void (*)(int, gaddr)>(kSoundsStop))
        for (const int sound : {0, 1}) stop(sound, arena);
    // Not into the lava while it is up.
    if (!won) stand_at(last_spot());
    memory.write<float>(kFade, 0.0f);
    leave_canyon(kShowing, won ? kWonNoBolts : kLost);
    run_.note.clear();
    finish(std::move(text), won, true);
}

// The terminal goes on from `state`: its panel, or the way back to its menu.
void Arena::leave_canyon(int state, int outcome) const {
    const auto& memory = mod_.memory();
    const gaddr arena = course_controller(), screen = terminal(), says = memory.read<gaddr>(screen + kVars);
    memory.write<std::uint8_t>(kItemLocked, 0);
    memory.write<std::uint8_t>(arena + kState, 0);
    memory.write<std::int32_t>(says + kOutcome, outcome);
    memory.write<std::uint8_t>(says + kAllDone, 0);
    memory.write<std::uint8_t>(screen + kPrevious, memory.read<std::uint8_t>(screen + kState));
    memory.write<std::uint8_t>(screen + kState, static_cast<std::uint8_t>(state));
    memory.write<std::int16_t>(screen + kTimer, 0);
    memory.write<std::uint8_t>(screen + kEntered, static_cast<std::uint8_t>(memory.read<std::uint8_t>(screen + kEntered) & ~3u));
}

void Arena::clear_course() {
    if (!run_.on) return;
    track_.remove();
    hide_placers(false);
    open_doors(false);
    mod_.memory().write<std::uint8_t>(kItemLocked, 0);
    run_ = {};
}

std::string Arena::course_status() const {
    if (run_.note_ticks > 0) return run_.note;
    if (run_.trying && run_.ticks < kHelpTicks) return "Trying it. " + (open_name_.empty() ? "The editor's button" : open_name_) + ": back to building";
    std::string says;
    if (challenge_.rules.time_limit) {
        const int left = std::max(0, challenge_.rules.time_limit - run_.ticks / 60);
        char text[32];
        std::snprintf(text, sizeof text, "%d:%02d", left / 60, left % 60);
        says = text;
    }
    if (run_.objective < 0) return says;
    return says + (says.empty() ? "" : "   ") + order_status();
}

}  // namespace annihilation
