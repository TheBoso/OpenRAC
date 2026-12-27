// A course, in Annihilation Nation's own canyon. The arena starts one of its courses, which brings the
// canyon in, the fade, the music and the panel at the end; that course's own things are put away again
// before anybody sees them, and ours stand in their place. The addresses' names are the decomp's.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "arena.hpp"
#include "arena_memory.hpp"
#include "catalogue.hpp"

namespace annihilation {
namespace {

using namespace level7;

constexpr gaddr kCourseReset = 0x003BA970;       // arena_challenge_reset(controller)
constexpr gaddr kSay = 0x003A2380;               // sound_stream_queue_add(line, moby, ?, volume)
constexpr gaddr kSoundsStop = 0x004A95C0;        // class_sounds_stop(sound, moby)
constexpr gaddr kItemRequest = 0x0044D628;       // hero_item_request(item)

// The courses' controller (arena_l07_controller_update): its states, and of its own fields how many of a
// course's announcements have been made, and whether the hero is unhurt, for a skill point.
enum { kFading = 2, kRunning = 3 };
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

constexpr float kNear = 2.6f, kUnder = 1.5f, kOver = 4.0f;  // of a checkpoint and the finish, across and up
constexpr float kLava = 420.5f;                  // too low for the hero
constexpr float kDarkRate = 0.04f;               // a tick
constexpr float kDrainRate = 0.006f;             // the arena's own
constexpr int kNoteTicks = 2 * 60;
constexpr int kRiseTicks = 30;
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
    for (const Placed& each : challenge_.course->placed) want(each.group);
}

// What one that is placed takes for its arena.
Turncoats::Ground Arena::ground_of(const Placed& placed) {
    Turncoats::Ground ground{};
    Track::place(placed.spot, ground.centre);
    const float reach = std::max(6.0f, static_cast<float>(placed.notices) * 0.6f);
    ground.extent[0] = ground.extent[1] = reach;
    ground.extent[2] = 10.0f;
    ground.reach = static_cast<float>(placed.roams);
    return ground;
}

gaddr Arena::course_controller() const {
    return moby(mod_.memory().read<std::int32_t>(mod_.memory().read<gaddr>(terminal() + kVars) + kCourseSlot));
}

bool Arena::course_is_starting() const { return state_of(course_controller()) == kFading; }

// The arena's marks stand where its own courses have their floors.
void Arena::hide_placers(bool hidden) const {
    const auto& memory = mod_.memory();
    for (gaddr at = memory.read<gaddr>(kMobys), end = memory.read<gaddr>(kMobysEnd); at < end; at += 0x100)
        if (memory.read<std::uint16_t>(at + kClass) == kPlacer && state_of(at) < 0x80)
            memory.write<std::uint8_t>(at + kState, hidden ? kPlacerAway : kPlacerReady);
}

void Arena::stand_at(const Spot& spot) const {
    const auto& memory = mod_.memory();
    const auto teleport = mod_.function_at<void (*)(gaddr, gaddr, int, int)>(kHeroTeleport);
    const gaddr place = mod_.guest_block("away", 32);
    if (!teleport || !place) throw openrac::Error("this disc's arena is not the one the mod knows");
    float at[3];
    Track::place(spot, at);
    // Nobody dead does anything else (hero_can_change_state): only the level starting again undoes it.
    if (memory.read<std::int32_t>(kHeroDoing) == kDying) memory.write<std::int32_t>(kHeroDoing, 0);
    for (gaddr i = 0; i < 8; ++i) memory.write<float>(place + i * 4, i < 3 ? at[i] : i == 3 ? 1.0f : i == 6 ? Track::yaw(spot) : 0.0f);
    teleport(place, place + 16, kHeroIdle, 1);
}

const Spot& Arena::last_spot() const {
    const Course& course = *challenge_.course;
    return run_.checkpoint < 0 ? course.start : course.checkpoints[static_cast<std::size_t>(run_.checkpoint)];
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
    for (gaddr i = kCounts; i < kCountsEnd; i += 2) memory.write<std::uint16_t>(vars + i, 0);
    // All said already: its announcements, and with them its finish, are at places of its own.
    memory.write<std::uint16_t>(vars + kAnnounced, 0xFFFF);
    memory.write<std::uint8_t>(arena + kPrevious, 0);
    memory.write<std::uint8_t>(arena + kState, kFading);
    memory.write<std::uint8_t>(arena + kEntered, static_cast<std::uint8_t>(memory.read<std::uint8_t>(arena + kEntered) & ~3u));

    run_ = {};
    run_.on = true;
    phase_ = Phase::Play;
    ticks_ = 0;
    if (!track_.build(*challenge_.course)) return end_course("The level has no room for all of this course: take some of it out.", false);
    for (const Placed& each : challenge_.course->placed) {
        float at[3];
        Track::place(each.spot, at);
        if (make(each.group, at, each.ally, &each) < 0) continue;
        Fighter& fighter = fighters_.back();
        if (each.ally) fighter.required = false;
        fighter.notices = each.notices;
        fighter.roams = each.roams;
        hold(fighter);
    }
    if (!enter_body()) return end_course("This game has only Ratchet to play as.", false);
    stand_at(challenge_.course->start);
}

void Arena::run_course() {
    const auto& memory = mod_.memory();
    const int state = state_of(course_controller());
    if (state != kFading && state != kRunning) return finish("The course was stopped.", false, true);
    track_.tick();
    count_fighters();
    openrac_pose hero{};
    hero.size = sizeof hero;
    if (state == kFading || !mod_.hero_pose(hero)) return;
    ++run_.ticks;
    if (run_.note_ticks > 0) --run_.note_ticks;
    if (run_.dark > 0) {
        run_.dark = std::max(0.0f, run_.dark - kDarkRate);
        memory.write<float>(kFade, run_.dark);
    }
    wake_placed(hero);
    bosses_.tick();
    turncoats_.tick();
    choose_sides();
    run_leaps();
    carry_crews();
    carry_parts();
    wake_fighters();
    keep_to_places();

    const int doing = memory.read<std::int32_t>(kHeroState);
    const bool down = doing == kDead || doing == kInLava || hero.position[2] < kLava;
    if (run_.rising > 0) {
        // The game lets go of a hero who was down only on its next frames.
        if (!down) run_.rising = 0;
        else if (--run_.rising == 0) {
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
    for (int i = run_.checkpoint + 1; i < static_cast<int>(course.checkpoints.size()); ++i)
        if (at(course.checkpoints[static_cast<std::size_t>(i)])) {
            run_.checkpoint = i;
            for (int each = 0; each <= i; ++each) track_.reached(each);
            run_.note = "Checkpoint";
            run_.note_ticks = kNoteTicks;
        }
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

void Arena::wake_placed(const openrac_pose& hero) {
    const auto& memory = mod_.memory();
    for (Fighter& fighter : fighters_) {
        if (fighter.notices < 0) continue;
        float away = 0;
        for (gaddr i = 0; i < 3; ++i) {
            const float d = hero.position[i] - memory.read<float>(moby(fighter.slot) + kPosition + i * 4);
            away += d * d;
        }
        if (away > static_cast<float>(fighter.notices * fighter.notices)) continue;
        fighter.notices = -1;
        land(fighter);
    }
}

// There is lava round most floors, and nobody but the hero knows.
void Arena::keep_to_places() {
    const auto& memory = mod_.memory();
    for (const Fighter& fighter : fighters_) {
        if (fighter.roams < 0 || fighter.notices >= 0 || Bosses::roams(fighter.oclass)) continue;
        const gaddr at = moby(fighter.slot);
        const float x = memory.read<float>(at + kPosition) - fighter.ground.centre[0], y = memory.read<float>(at + kPosition + 4) - fighter.ground.centre[1];
        const float away = std::hypot(x, y), most = static_cast<float>(fighter.roams);
        if (away <= std::max(most, 0.05f)) continue;
        memory.write<float>(at + kPosition, fighter.ground.centre[0] + x / away * most);
        memory.write<float>(at + kPosition + 4, fighter.ground.centre[1] + y / away * most);
    }
}

// The hero is back at the last checkpoint, or that was the last time.
void Arena::fall(bool dead) {
    const auto& memory = mod_.memory();
    const int lives = challenge_.course->lives;
    ++run_.falls;
    if (lives && run_.falls >= lives) return end_course(lives == 1 ? (dead ? "You were beaten." : "You fell.") : "No lives are left.", false);
    run_.rising = kRiseTicks;
    run_.dark = 1.0f;
    memory.write<float>(kFade, run_.dark);
    if (dead) memory.write<std::int32_t>(kHealth, memory.read<std::int32_t>(kMostHealth));
    stand_at(last_spot());
    track_.put_back();
    if (!lives) return;
    run_.note = std::to_string(lives - run_.falls) + (lives - run_.falls == 1 ? " life left" : " lives left");
    run_.note_ticks = kNoteTicks;
}

// The arena's panel says how it went, and it fades back to its menu.
void Arena::end_course(std::string text, bool won) {
    const auto& memory = mod_.memory();
    const gaddr arena = course_controller(), screen = terminal(), says = memory.read<gaddr>(screen + kVars);
    if (won)
        if (const auto say = mod_.function_at<void (*)(int, gaddr, int, int)>(kSay)) say(kGoodLines[random_() % std::size(kGoodLines)], arena, 0, 100);
    if (const auto stop = mod_.function_at<void (*)(int, gaddr)>(kSoundsStop))
        for (const int sound : {0, 1}) stop(sound, arena);
    // Not into the lava while it is up.
    if (!won) stand_at(last_spot());
    memory.write<float>(kFade, 0.0f);
    memory.write<std::uint8_t>(kItemLocked, 0);
    memory.write<std::uint8_t>(arena + kState, 0);
    memory.write<std::int32_t>(says + kOutcome, won ? kWonNoBolts : kLost);
    memory.write<std::uint8_t>(says + kAllDone, 0);
    memory.write<std::uint8_t>(screen + kPrevious, memory.read<std::uint8_t>(screen + kState));
    memory.write<std::uint8_t>(screen + kState, kShowing);
    memory.write<std::int16_t>(screen + kTimer, 0);
    memory.write<std::uint8_t>(screen + kEntered, static_cast<std::uint8_t>(memory.read<std::uint8_t>(screen + kEntered) & ~3u));
    run_.note.clear();
    finish(std::move(text), won, true);
}

void Arena::clear_course() {
    if (!run_.on) return;
    track_.remove();
    hide_placers(false);
    mod_.memory().write<std::uint8_t>(kItemLocked, 0);
    run_ = {};
}

std::string Arena::course_status() const {
    if (run_.note_ticks > 0) return run_.note;
    if (!challenge_.rules.time_limit) return "";
    const int left = std::max(0, challenge_.rules.time_limit - run_.ticks / 60);
    char text[32];
    std::snprintf(text, sizeof text, "%d:%02d", left / 60, left % 60);
    return text;
}

}  // namespace annihilation
