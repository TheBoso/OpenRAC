#include "arena.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "arena_memory.hpp"
#include "catalogue.hpp"
#include "wake.hpp"

namespace annihilation {
namespace {

using namespace level7;

// The PAL level's globals and functions.
constexpr gaddr kChallenges = 0x002B0D40;       // arena_challenge_table: 16 bytes each
constexpr gaddr kSeen = 0x001426E0 + 0xAD;      // story_flags: a bit for each challenge seen
constexpr gaddr kOwned = 0x00142CA0;            // item_owned: a byte for each item
constexpr gaddr kRoulette = 0x002B0EB0;         // the weapon roulette's sixteen items {item, shots}
constexpr gaddr kChallengeEnd = 0x00330F30;     // arena_challenge_end(controller)
constexpr gaddr kAnnounceWin = 0x00335230;      // arena_announce_win(controller)
constexpr gaddr kSendMachine = 0x003B0FC0;      // enemy_l07_spawner_activate(spawner)
constexpr gaddr kAttach = 0x00450278;          // moby_attach_to_joint(owner, part, joint, flags)
constexpr gaddr kRosterAdd = 0x004570F0;        // enemy_roster_add(moby, side)
constexpr gaddr kTimeLeft = 0xA4;               // of the controller's variables, in its own frames
constexpr std::int16_t kLastMoment = 3;
constexpr gaddr kClassChange = 0x004464A0;      // moby_class_change(moby, class, the class whose moves it has)

// More of a moby's fields, and the controller's own.
constexpr gaddr kRadius = 0x0C;                 // of the sphere round it, in 1024ths
constexpr gaddr kUpdateFrom = 0x30, kDrawn = 0x31, kDrawFrom = 0x32, kParent = 0xB8;
constexpr std::uint16_t kTakesHits = 0x20;      // its first variable is its damage record
constexpr std::uint16_t kAttached = 0x06;      // what kAttach leaves it with: no update, and turned as the joint is
constexpr int kHerosSide = 1, kEnemiesSide = 3; // of who can be looked for
constexpr gaddr kMostHealth = 4;                // in that; what is left of it comes first
constexpr gaddr kRound = 0x9F;                  // the controller's round

// The controller's states (arena_controller_update).
enum { kScreenBack = 3, kRoundSetup = 4, kRoundOpening = 5, kFighting = 6, kRoundOver = 7, kEnding = 8 };

// A machine's (enemy_l07_spawner_update), and its own fields: how many of each type of the arena's own
// it lets out, and the mobys its lid waits for while they are inside (enemy_spawner_is_clear).
enum { kMachineRest = 1, kMachineOpen = 2, kMachineIn = 3, kMachineOpening = 4, kMachineClosing = 5, kMachineOut = 6 };
constexpr gaddr kMachineCounts = 0x0C, kMachineInside = 0x30, kMachineLid = 0x48;
constexpr float kLidClear = 0.8f;               // how far up the lid is when they set off
constexpr std::size_t kMachineTypes = 7, kMachineRoom = 4;

// Enemies that hold something their own code gives them on their own level only: the Two-Eyed
// Tyhrranoid's cannon (tyhrranoid_two_eyed_init, which asks for Veldin). It keeps it in its variables, and
// from then on carries it, fires it and takes it along by itself.
struct Part {
    int oclass;
    int part, level;
    int joint;
    gaddr at[2];
};
constexpr Part kParts[] = {{0x16E4, 0x1AA2, 1, 1, {0x360, 0x240}}};

const Part* part_of(int oclass) {
    for (const Part& each : kParts)
        if (each.oclass == oclass) return &each;
    return nullptr;
}

// The state one of the arena's own fighters waits in, in its pool; and what the arena keeps with it: who
// runs its group, and the function that sends it out.
constexpr int kInPool = 1;
constexpr gaddr kGroupBlock = 0x240, kGroupBlock195E = 0x270, kSendOut = 4;

// The Tyhrranoids' gunship, and who sits where in it.
struct Seat {
    int oclass, joint;
};
constexpr int kCrewed = 0x19B1, kCrewLevel = 1;
constexpr Seat kSeats[] = {{0x16E4, 1}, {0x16BD, 2}, {0x16BD, 3}, {0x16BD, 4}, {0x16BD, 5}};
constexpr float kClear = 5.0f;                  // how far from it they land
// Who comes out of the dropship, by its hatch, and how often it brings that many.
constexpr int kDropCrew[] = {0x16E4, 0x16BD, 0x16BD, 0x16BD, 0x16BD};
constexpr int kDropLoads = 3, kHatchJoint = 8;
constexpr int kNextOut = 40, kNoRoom = 8 * 60, kNextLoad = 12 * 60;     // ticks
constexpr float kBehind = 5.0f, kAside = 2.2f;  // where they land, from its middle

// The game's challenge the custom one stands in for while it runs, and its line of the menu. Any that
// has one set of rules for all its rounds and no other after it does; its record comes back at the end.
constexpr int kBorrowed = 7;
constexpr int kBorrowedLine = 10;
constexpr int kBorrowedCourse = 12;               // the same of a course

// The arena: the middle of its floor, how far out the floor goes before the live rim round it, and
// where an enemy is lost.
constexpr float kCentre[3] = {462.36f, 814.80f, 212.0f};
constexpr float kReach[3] = {24.0f, 24.0f, 12.0f};
constexpr float kFloor = 21.0f;
constexpr float kLanding = 19.0f;               // where one from a machine lands
constexpr float kRing = 13.0f, kDropFrom = 22.0f;  // where one too big for a machine lands, and falls from
constexpr float kLeapHeight = 3.0f;
constexpr float kBeside = 4.0f;                 // from the hero, where an ally comes in
constexpr int kShy = 0x1C13;                    // it does not come at all within nine of the hero
constexpr float kShyBeside = 11.0f;
constexpr float kLostAcross = 50.0f, kLostUp = 40.0f, kLostDown = 12.0f;
constexpr float kRim = 2.0f;                    // how far over the rim one is still turned back
constexpr float kUnder = 1.0f, kOver = 0.3f;    // the floor: too low for one that stands on it, and on its discs
constexpr float kStep = 0.12f;                  // a frame, of one that is turned back
// A machine's room: how far its enemies stand from its middle, and the most one may measure to use it.
constexpr float kMachineSpread = 2.0f, kMachineDrop = 2.5f, kMachineFits = 3.0f;

// The hero's other bodies, by Hero.
constexpr int kBodyLevel = 23;
constexpr struct {
    int oclass, body;
} kBodies[] = {{0, OPENRAC_HERO_BODY_OWN}, {0x57, OPENRAC_HERO_BODY_CLANK}, {0x27D, OPENRAC_HERO_BODY_GIANT_CLANK}};

constexpr float kPromptReach = 8.0f;
constexpr float kHeroUp = 70.0f;                // how far over the arena the hero is of a fight that is watched
constexpr float kAmong = 3.0f, kApart = 1.9f, kTurnApart = 2.4f;  // where the allies come in then: a spiral round the middle

constexpr int kTicks = 60;                      // a second
constexpr int kTravelTicks = 60 * kTicks;       // for the arena to be free after the flight
constexpr int kSettleTicks = kTicks;            // of play before the start
constexpr int kStartTicks = 20 * kTicks;
constexpr int kMenuTicks = 2 * kTicks;           // for the terminal's menu to start it
// teleport_fade_start(moby, place, turn, goes, then six numbers), as the arena's own fighters come: their
// colours, which are blue. It makes a moby of its own, which says whom it fades.
constexpr gaddr kFadeStart = 0x0040AA58;
constexpr int kFadeClass = 0x1B10, kFadeTicks = 0x25;
constexpr std::uint32_t kFadeBright = 0xFF8040, kFadeDark = 0x8F1010;
constexpr gaddr kOpacity = 0x23;
constexpr std::uint16_t kUnseen = 1;              // of a moby's flags
constexpr std::uint16_t kFadeModes = 0x1042;      // of those, what the fade changes and does not put back
constexpr int kWakeTicks = 3;                     // of its own update, which sets it up first
constexpr int kLostTicks = 2 * kTicks;          // outside before it is taken for lost
constexpr int kUntouchableTicks = 10 * kTicks;  // before one that nothing can hit is given up
constexpr int kMachineTicks = 20 * kTicks;      // for a machine to come, let its enemies out and go
constexpr int kVerdictTicks = 5 * kTicks;       // for the player to read who won
constexpr int kLeapTicks = 45, kLeapGap = 12, kDropTicks = 50;

}  // namespace

Arena::Arena(openrac::Mod& mod, Scenery& scenery)
    : mod_(mod), blows_(mod), bosses_(mod), turncoats_(mod), spectator_(mod), scenery_(scenery), track_(mod, scenery), workshop_(mod), world_(mod, scenery), random_(std::random_device{}()) {
    const auto prey = [this](int slot, openrac_pose& pose) { return this->prey(slot, pose); };
    bosses_.look_for(prey);
    turncoats_.look_for(prey);
}

bool Arena::pooled(const Group& group) const {
    const Native* native = find_native(group.oclass, group.level);
    return native && !challenge_.course && (!watched() || native->boss >= 0);
}

gaddr Arena::moby(int slot) const { return mod_.memory().read<gaddr>(kMobys) + (static_cast<gaddr>(slot) << 8); }

gaddr Arena::terminal() const { return mod_.memory().read<gaddr>(kTerminal); }

gaddr Arena::controller() const {
    const gaddr vars = mod_.memory().read<gaddr>(terminal() + kVars);
    return moby(mod_.memory().read<std::int32_t>(vars + kControllerSlot));
}

int Arena::state_of(gaddr moby) const { return mod_.memory().read<std::uint8_t>(moby + kState); }

bool Arena::in_arena_level() const {
    const auto play = mod_.play_status();
    return play.level == kArenaLevel && play.phase >= OPENRAC_PLAY_PLAYING && terminal() != 0;
}

bool Arena::beside_terminal() const {
    if (busy() || !in_arena_level() || state_of(terminal()) != kWaiting) return false;
    openrac_pose pose{};
    pose.size = sizeof pose;
    if (!mod_.hero_pose(pose)) return false;
    float away = 0;
    for (gaddr i = 0; i < 3; ++i) {
        const float d = pose.position[i] - mod_.memory().read<float>(terminal() + kPosition + i * 4);
        away += d * d;
    }
    return away < kPromptReach * kPromptReach;
}

// The terminal's own menu is up, which is no pause of what this does.
bool Arena::in_menu() const {
    const auto play = mod_.play_status();
    return in_arena_level() && play.phase == OPENRAC_PLAY_MENU && state_of(terminal()) == kMenu;
}

// All the classes the challenge brings in.
void Arena::gather(const Challenge& challenge) {
    classes_.clear();
    const auto want = [this](const Group& group) {
        const Wanted wanted{group.oclass, Bosses::home(group.oclass, group.level), group.look};
        if (std::find(classes_.begin(), classes_.end(), wanted) == classes_.end()) classes_.push_back(wanted);
    };
    for (const Round& round : challenge.rounds) {
        for (const Group& group : round.groups)
            if (!pooled(group)) want(group);
        for (const Group& ally : round.allies) want(ally);
    }
    if (challenge.course) want_course(want);
    // And what they hold and fire.
    for (std::size_t i = 0, count = classes_.size(); i < count; ++i) {
        Group own;
        own.look = 0;
        if (const Part* part = part_of(classes_[i].oclass)) {
            own.oclass = part->part;
            own.level = part->level;
            want(own);
        }
        if (Turncoats::waits(classes_[i].oclass)) {
            own.oclass = Turncoats::kShot;
            own.level = Turncoats::kShotLevel;
            want(own);
        }
        if (Bosses::lands_crew(classes_[i].oclass)) {
            own.level = Bosses::kPilotLevel;
            own.oclass = Bosses::kPilot;
            want(own);
            for (const int each : kDropCrew) {
                own.oclass = each;
                want(own);
                own.oclass = part_of(each) ? part_of(each)->part : each;
                want(own);
            }
        }
    }
    if (challenge.rules.hero != Hero::Ratchet && !watched()) {
        Group body;
        body.oclass = kBodies[static_cast<int>(challenge.rules.hero)].oclass;
        body.level = kBodyLevel;
        body.look = 0;
        want(body);
    }
}

std::string Arena::start(const Challenge& challenge) {
    if (busy()) return "A challenge is on already.";
    if (const std::string wrong = builder_ ? "" : problem(challenge); !wrong.empty()) return wrong;
    const auto play = mod_.play_status();
    from_menu_ = in_menu();
    if (play.phase != OPENRAC_PLAY_PLAYING && !from_menu_) return "Load a game first.";
    challenge_ = challenge;
    challenge_.rules = rules_in_force(challenge.rules);
    result_ready_ = false;
    ticks_ = 0;
    if (challenge.rules.hero != Hero::Ratchet && !watched() && !mod_.has_hero_body())
        return "This OpenRAC has only Ratchet to play as: it needs an update.";
    gather(challenge);
    if (!classes_.empty() && !mod_.has_moby_spawn_from())
        return "This OpenRAC cannot bring in other levels' enemies: it needs an update.";
    prepared_ = 0;
    flown_again_ = false;
    leaving_ = play.loads;
    if (play.level != kArenaLevel) {
        if (mod_.play_travel(kArenaLevel) != OPENRAC_HOOK_OK) return "Annihilation Nation cannot be reached from here.";
        phase_ = Phase::Travel;
        return "";
    }
    if (!from_menu_ && (terminal() == 0 || state_of(terminal()) != kWaiting)) return "The arena is busy.";
    loads_ = play.loads;
    phase_ = Phase::Prepare;
    return "";
}

std::optional<Arena::Result> Arena::take_result() {
    if (!result_ready_) return std::nullopt;
    result_ready_ = false;
    return result_;
}

std::string Arena::status() const {
    switch (phase_) {
        case Phase::Travel: return "On the way to Annihilation Nation";
        case Phase::Prepare:
            if (prepared_ >= classes_.size())
                return challenge_.course && challenge_.course->planet && world_.ready() < 100 ? "Getting " + std::string(place_name(challenge_.course->planet)) + " ready: " + std::to_string(world_.ready()) + "%" : "";
            return "Getting everyone ready: " + std::to_string(prepared_ + 1) + " of " + std::to_string(classes_.size());
        case Phase::Play: return building() ? workshop_.desk() ? "" : workshop_.hint(*builder_) : challenge_.course ? course_status() : verdict_.empty() ? spectator_.hint() : verdict_;
        // The menu says it too, but not the dark before it.
        case Phase::Leave: return watching() ? verdict_ : "";
        default: return "";
    }
}

// ---- the game's tables ------------------------------------------------------------------------------

void Arena::write_tables() {
    const auto& memory = mod_.memory();
    const gaddr row = kChallenges + kBorrowed * 16;
    const gaddr waves = mod_.guest_block("waves", kRoundsMax * 12);
    const gaddr objective = mod_.guest_block("objective", 16);
    if (!waves || !objective) throw openrac::Error("no game memory for the challenge");

    // One record a round: items, obstacles, the arena's own fighters by type and its bosses.
    for (std::size_t i = 0; i < challenge_.rounds.size(); ++i) {
        const Round& round = challenge_.rounds[i];
        std::uint8_t wave[12] = {};
        wave[0] = static_cast<std::uint8_t>(round.items);
        const Obstacles obstacles = obstacles_for(challenge_, static_cast<int>(i), [this](int below) {
            return static_cast<int>(random_() % static_cast<unsigned>(below));
        });
        // arena_obstacle_layouts: four of the two rings for each of the middle's three.
        wave[1] = static_cast<std::uint8_t>(obstacles.centre * 4 + (obstacles.outer ? 2 : 0) + (obstacles.inner ? 1 : 0));
        for (const Group& group : round.groups) {
            const Native* native = find_native(group.oclass, group.level);
            if (!native || !pooled(group)) continue;
            if (native->type >= 0) wave[2 + native->type] = static_cast<std::uint8_t>(wave[2 + native->type] + group.count);
            // The Twins are two flags together.
            else if (native->boss == 0) wave[9] = 1;
            else wave[10] = wave[11] = 1;
        }
        std::memcpy(memory.pointer(waves + static_cast<gaddr>(i) * 12), wave, sizeof wave);
    }

    const Rules& rules = challenge_.rules;
    memory.write<std::uint8_t>(objective, rules.no_damage ? 0 : 1);
    memory.write<std::uint8_t>(objective + 1, 0);
    memory.write<std::uint8_t>(objective + 2, rules.health_drain ? 1 : 0);
    memory.write<std::uint8_t>(objective + 3, rules.weapon_roulette ? 1 : 0);
    // The game counts its limits in sixtieths, and turns them into its own frames.
    memory.write<std::int32_t>(objective + 4, rules.time_limit ? rules.time_limit * 60 : -1);
    memory.write<std::int32_t>(objective + 8, rules.weapon_roulette ? -1 : rules.weapon);

    std::memcpy(row_, memory.pointer(row), sizeof row_);
    tables_ours_ = true;
    memory.write<std::int16_t>(row, static_cast<std::int16_t>(challenge_.rounds.size()));
    memory.write<gaddr>(row + 4, waves);
    memory.write<gaddr>(row + 8, objective);
    memory.write<std::uint8_t>(row + 12, 0);
    // Seen: no flight round the arena at the start, which would mark the borrowed one in the save. Only
    // until then: the player may save during the challenge.
    const auto seen = memory.read<std::uint8_t>(kSeen + kBorrowed / 8);
    seen_ours_ = (seen >> (kBorrowed % 8) & 1) == 0;
    if (seen_ours_) memory.write<std::uint8_t>(kSeen + kBorrowed / 8, static_cast<std::uint8_t>(seen | 1u << (kBorrowed % 8)));
    // A weapon the player does not have is lent. The game's roulette looks for one that is theirs until
    // it finds it, so a player who has none of its sixteen is lent the first.
    int lent = rules.weapon;
    if (rules.weapon_roulette) {
        lent = memory.read<std::int32_t>(kRoulette);
        for (gaddr i = 0; i < 16; ++i)
            if (memory.read<std::uint8_t>(kOwned + static_cast<gaddr>(memory.read<std::int32_t>(kRoulette + i * 8))) != 0) lent = -1;
    }
    if (lent > 0 && memory.read<std::uint8_t>(kOwned + static_cast<gaddr>(lent)) == 0) {
        weapon_lent_ = lent;
        lend_weapon(true);
    }
}

// The borrowed challenge is as seen as it was.
void Arena::restore_seen() {
    if (!seen_ours_) return;
    const gaddr seen = kSeen + kBorrowed / 8;
    mod_.memory().write<std::uint8_t>(seen, static_cast<std::uint8_t>(mod_.memory().read<std::uint8_t>(seen) & ~(1u << (kBorrowed % 8))));
    seen_ours_ = false;
}

// Gives the player the challenge's weapon, or takes it back. They have it only while the fight runs:
// under the pause menu, where a game is saved and another loaded, what they own is what they own.
void Arena::lend_weapon(bool on) {
    if (weapon_lent_ <= 0 || on == weapon_out_) return;
    mod_.memory().write<std::uint8_t>(kOwned + static_cast<gaddr>(weapon_lent_), on ? 1 : 0);
    weapon_out_ = on;
}

// The hero in the challenge's body; false when the game has not got it.
bool Arena::enter_body() {
    if (body_on_ || challenge_.rules.hero == Hero::Ratchet || watched()) return true;
    body_on_ = mod_.hero_body_set(kBodies[static_cast<int>(challenge_.rules.hero)].body);
    return body_on_;
}

void Arena::leave_body() {
    if (body_on_) mod_.hero_body_set(OPENRAC_HERO_BODY_OWN);
    body_on_ = false;
}

void Arena::restore_tables() {
    if (!tables_ours_) return;
    const auto& memory = mod_.memory();
    std::memcpy(memory.pointer(kChallenges + kBorrowed * 16), row_, sizeof row_);
    restore_seen();
    lend_weapon(false);
    weapon_lent_ = -1;
    tables_ours_ = false;
}

// ---- the round's enemies ------------------------------------------------------------------------------

void Arena::start_round(int round) {
    round_ = round;
    ++rounds_seen_;
    waiting_.clear();
    looks_.clear();
    for (const Group& group : challenge_.rounds[static_cast<std::size_t>(round)].groups) {
        if (pooled(group)) {
            looks_[group.oclass].insert(looks_[group.oclass].end(), static_cast<std::size_t>(group.count), {group.look, group.health, group.damage});
            continue;
        }
        // The arena's own hold the round here as they do from its pools.
        Group one = group;
        one.required = group.required || find_native(group.oclass, group.level);
        for (int i = 0; i < group.count; ++i) waiting_.push_back({one, group.delay * kTicks});
    }
    allies_.clear();
    for (const Group& ally : challenge_.rounds[static_cast<std::size_t>(round)].allies)
        for (int i = 0; i < ally.count; ++i) allies_.push_back({ally, ally.delay * kTicks});
    // In the order they may come, so a full arena lets the longest waiting in first.
    std::stable_sort(waiting_.begin(), waiting_.end(),
                     [](const Waiting& a, const Waiting& b) { return a.ticks < b.ticks; });
    mod_.info("round " + std::to_string(round + 1) + ": " + std::to_string(waiting_.size()) + " from other levels");
}

// Sets the health of a moby just made: its damage record (moby_damage_record), what is left and the most.
void Arena::set_health(gaddr at, int health) const {
    const auto& memory = mod_.memory();
    const gaddr vars = memory.read<gaddr>(at + kVars);
    if (vars == 0 || (memory.read<std::uint16_t>(at + kMode) & kTakesHits) == 0) return;
    const gaddr record = memory.read<gaddr>(vars);
    if (record == 0) return;
    memory.write<float>(record, static_cast<float>(health));
    memory.write<std::int16_t>(record + kMostHealth, static_cast<std::int16_t>(health));
}

// The arena takes its own fighters from its pools: each one that joins the fight gets the look and the
// health of one of the round's, and those with none what the game gave it.
void Arena::dress_natives() {
    const auto& memory = mod_.memory();
    const auto change = mod_.function_at<int (*)(gaddr, int, int)>(kClassChange);
    const auto chosen = [](const auto& each) { return std::any_of(each.second.begin(), each.second.end(), [](const Dress& dress) { return dress.look != 0 || dress.health != 0 || dress.damage != 1.0f; }); };
    if (!change || (undressed_.empty() && healths_.empty() && natives_in_.empty() && std::none_of(looks_.begin(), looks_.end(), chosen))) return;
    const int count = static_cast<int>((memory.read<gaddr>(kMobysEnd) - memory.read<gaddr>(kMobys)) >> 8);
    for (int slot = 0; slot < count; ++slot) {
        const gaddr at = moby(slot);
        const int now = memory.read<std::uint16_t>(at + kClass), state = state_of(at);
        int base = 0;
        for (auto& each : looks_)
            if (now == each.first || find_look(each.first, now)) base = each.first;
        if (base == 0) continue;
        if (state <= kInPool || state >= 0x80) {
            if (natives_in_.erase(slot)) blows_.set(slot, 0, 1.0f);
            continue;
        }
        if (!natives_in_.insert(slot).second) continue;
        std::vector<Dress>& owed = looks_[base];
        const auto own = undressed_.find(slot);
        Dress dress{0, 0, 1.0f};
        if (!owed.empty()) {
            dress = owed.back();
            owed.pop_back();
        }
        if (dress.health || healths_.count(slot)) {
            const gaddr vars = memory.read<gaddr>(at + kVars), record = vars ? memory.read<gaddr>(vars) : 0;
            if (record) healths_.emplace(slot, memory.read<std::int16_t>(record + kMostHealth));
            if (record) set_health(at, dress.health ? dress.health : healths_[slot]);
        }
        int look = dress.look;
        if (look == 0) look = own == undressed_.end() ? now : own->second;
        blows_.set(slot, look, dress.damage);
        if (look == now) continue;
        undressed_.emplace(slot, now);
        change(at, look, base);
    }
}

void Arena::undress_natives() {
    const auto change = mod_.function_at<int (*)(gaddr, int, int)>(kClassChange);
    for (const auto& [slot, own] : undressed_) {
        const int now = mod_.memory().read<std::uint16_t>(moby(slot) + kClass);
        for (const Enemy& enemy : enemies())
            if (change && now != own && find_look(enemy.oclass, now) && find_look(enemy.oclass, own)) change(moby(slot), own, enemy.oclass);
    }
    for (const auto& [slot, own] : healths_) set_health(moby(slot), own);
    healths_.clear();
    undressed_.clear();
    natives_in_.clear();
    looks_.clear();
}

int Arena::make(const Group& group, const float (&position)[3], bool ally, const Placed* placed) {
    Turncoats::Ground ground{};
    std::copy(kCentre, kCentre + 3, ground.centre);
    std::copy(kReach, kReach + 3, ground.extent);
    ground.reach = kRing + 3.0f;
    if (placed) ground = ground_of(*placed);
    openrac_spawn_from from{};
    from.oclass = group.oclass;
    from.level = Bosses::home(group.oclass, group.level);
    std::copy(position, position + 3, from.position);
    from.yaw = placed ? Track::yaw(placed->spot) : std::atan2(kCentre[1] - position[1], kCentre[0] - position[0]);
    const float scale = group.scale * Bosses::size(group.oclass);
    from.scale = scale == 1.0f ? 0.0f : scale;
    if (Turncoats::is(group.oclass))
        from.flags = ally ? 0u : OPENRAC_SPAWN_FROM_HOSTILE;
    else if (ally && fights_beside(group.oclass))
        from.flags = OPENRAC_SPAWN_FROM_FRIENDLY;
    if (watched() && !ally) from.flags |= OPENRAC_SPAWN_FROM_NO_HERO;
    std::copy(ground.centre, ground.centre + 3, from.centre);
    std::copy(ground.extent, ground.extent + 3, from.extent);
    from.look = group.look;
    from.look_level = look_level(group.look, group.level);
    const int slot = mod_.moby_spawn_from(from);
    if (slot < 0) {
        mod_.warn("could not make a " + class_name(group.oclass) + " (" + class_number(group.oclass) + ")");
        return -1;
    }
    // A slot that comes round again is a new moby's.
    fighters_.erase(std::remove_if(fighters_.begin(), fighters_.end(), [slot](const Fighter& f) { return f.slot == slot; }),
                    fighters_.end());
    fighters_.push_back({slot, group.oclass, group.required, ally});
    fighters_.back().level = group.level;
    fighters_.back().ground = ground;
    blows_.set(slot, group.oclass, group.damage);
    prepare(mod_.memory(), moby(slot), group.oclass);
    if (Turncoats::is(group.oclass)) turncoats_.add(slot, ally, group.health ? group.health : default_health(group.oclass, group.level, ally), ground);
    if (!Turncoats::is(group.oclass)) {
        fighters_.back().health = group.health;
        if (group.health) set_health(moby(slot), group.health);
    }
    bosses_.add(slot, group.oclass, ally, ground.centre, ground.extent, ground.reach);
    arm(fighters_.back(), from.scale);
    return slot;
}

// Gives an enemy just made what it holds.
void Arena::arm(Fighter& fighter, float scale) {
    const Part* part = part_of(fighter.oclass);
    const auto& memory = mod_.memory();
    const gaddr at = moby(fighter.slot), vars = memory.read<gaddr>(at + kVars);
    if (!part || vars == 0) return;
    openrac_spawn_from from{};
    from.oclass = part->part;
    from.level = part->level;
    for (gaddr i = 0; i < 3; ++i) from.position[i] = memory.read<float>(at + kPosition + i * 4);
    from.yaw = memory.read<float>(at + kYaw);
    from.scale = scale;
    std::copy(fighter.ground.centre, fighter.ground.centre + 3, from.centre);
    std::copy(fighter.ground.extent, fighter.ground.extent + 3, from.extent);
    fighter.part = mod_.moby_spawn_from(from);
    if (fighter.part < 0) {
        mod_.warn("could not make the " + class_name(part->part) + " of a " + class_name(fighter.oclass));
        return;
    }
    // moby_follow_parent.
    const gaddr held = moby(fighter.part);
    memory.write<std::uint8_t>(held + kUpdateFrom, 255);
    memory.write<std::uint8_t>(held + kDrawn, 1);
    memory.write<std::uint16_t>(held + kDrawFrom, 255);
    memory.write<gaddr>(held + kParent, at);
    for (const gaddr where : part->at) memory.write<gaddr>(vars + where, held);
}

// Those on their way in do not run yet, and so do not carry it themselves.
void Arena::carry_parts() {
    const auto attach = mod_.function_at<void (*)(gaddr, gaddr, int, int)>(kAttach);
    for (const Fighter& fighter : fighters_)
        if (attach && fighter.part >= 0 && (fighter.machine >= 0 || fighter.ride >= 0 || fighter.leap.ticks != 0))
            attach(moby(fighter.slot), moby(fighter.part), part_of(fighter.oclass)->joint, 0);
}

// An enemy the arena took away leaves what it held; one that was beaten has seen to it.
void Arena::drop_part(const Fighter& fighter) const {
    if (fighter.part < 0) return;
    const auto& memory = mod_.memory();
    const gaddr held = moby(fighter.part);
    if (state_of(held) < 0x80 && memory.read<std::uint16_t>(held + kClass) == part_of(fighter.oclass)->part &&
        memory.read<gaddr>(held + kParent) == moby(fighter.slot))
        mod_.moby_kill(fighter.part);
}

// The hero's allies come in round the hero, on the floor.
void Arena::call_allies() {
    openrac_pose pose{};
    pose.size = sizeof pose;
    if (allies_.empty() || (!watched() && !mod_.hero_pose(pose))) return;
    std::ptrdiff_t alive = std::count_if(fighters_.begin(), fighters_.end(), [](const Fighter& f) { return f.ally; });
    for (std::size_t i = 0; i < allies_.size();) {
        if (allies_[i].ticks-- > 0 || alive >= allies_most()) {
            ++i;
            continue;
        }
        const Group group = allies_[i].group;
        allies_.erase(allies_.begin() + static_cast<std::ptrdiff_t>(i));
        // Behind the hero first, then to the sides.
        const float inward = std::atan2(kCentre[1] - pose.position[1], kCentre[0] - pose.position[0]);
        const float angle = inward + (alive % 2 ? 1.0f : -1.0f) * (0.7f + 0.6f * static_cast<float>(alive / 2));
        const float beside = group.oclass == kShy ? kShyBeside : kBeside;
        float x = pose.position[0] + std::cos(angle) * beside - kCentre[0], y = pose.position[1] + std::sin(angle) * beside - kCentre[1];
        if (watched()) {
            const float n = static_cast<float>(alive), among = kAmong + kApart * std::sqrt(n);
            const float ring = group.oclass == kShy ? std::max(among, kShyBeside) : among;  // the hero is over the middle
            x = std::cos(n * kTurnApart) * ring;
            y = std::sin(n * kTurnApart) * ring;
        }
        const float out = std::max(1.0f, std::hypot(x, y) / kLanding);
        const float place[3] = {kCentre[0] + x / out, kCentre[1] + y / out, kCentre[2] + hovers(group.oclass)};
        if (Bosses::is(group.oclass)) {
            drop(group, true);
            ++alive;
            continue;
        }
        if (make(group, place, true) < 0) continue;
        fighters_.back().required = false;
        fighters_.back().appears = true;
        fighters_.back().wake_in = kFadeTicks + kWakeTicks;
        ++alive;
    }
}

gaddr Arena::machine_at(std::size_t index) const {
    // The controller's first six numbers.
    const auto& memory = mod_.memory();
    return moby(memory.read<std::int32_t>(memory.read<gaddr>(controller() + kVars) + static_cast<gaddr>(index) * 4));
}

// Sends a machine for each few enemies whose time has come, as many as there is room for.
void Arena::send_machines() {
    for (Waiting& each : waiting_)
        if (each.ticks > 0) --each.ticks;
    std::size_t ready = 0;
    while (ready < waiting_.size() && waiting_[ready].ticks <= 0) ++ready;
    std::size_t inside = 0;
    for (const Machine& machine : machines_) inside += machine.load.size();
    const std::size_t foes = static_cast<std::size_t>(std::count_if(fighters_.begin(), fighters_.end(), [](const Fighter& f) { return !f.ally && f.ride < 0; }));
    const std::size_t alive = foes + inside, most = static_cast<std::size_t>(challenge_.rules.max_alive);
    ready = std::min(ready, alive < most ? most - alive : 0);
    // Those known not to fit in one come without.
    for (std::size_t i = 0; i < ready;) {
        const Group group = waiting_[i].group;
        if (!Bosses::is(group.oclass) && big_.count({group.oclass, group.scale}) == 0) {
            ++i;
            continue;
        }
        waiting_.erase(waiting_.begin() + static_cast<std::ptrdiff_t>(i));
        --ready;
        drop(group);
    }
    if (ready == 0) return;

    // Those at rest, that the arena has not sent for its own.
    const auto& memory = mod_.memory();
    std::vector<std::size_t> idle;
    for (std::size_t i = 0; i < machines_.size(); ++i) {
        const gaddr at = machine_at(i), counts = memory.read<gaddr>(at + kVars) + kMachineCounts;
        bool free = !machines_[i].ours && state_of(at) == kMachineRest;
        for (std::size_t type = 0; type < kMachineTypes; ++type)
            free = free && memory.read<std::uint8_t>(counts + static_cast<gaddr>(type)) == 0;
        if (free) idle.push_back(i);
    }
    const auto send = mod_.function_at<void (*)(gaddr)>(kSendMachine);
    if (!send) throw openrac::Error("this disc's arena is not the one the mod knows");
    std::shuffle(idle.begin(), idle.end(), random_);
    for (std::size_t k = 0; k < idle.size() && ready > 0; ++k) {
        // An even share each.
        const std::size_t left = idle.size() - k;
        const std::size_t share = std::min({(ready + left - 1) / left, kMachineRoom, ready});
        Machine& machine = machines_[idle[k]];
        machine.ours = true;
        machine.ticks = 0;
        machine.load.assign(waiting_.begin(), waiting_.begin() + static_cast<std::ptrdiff_t>(share));
        machine.out.clear();
        waiting_.erase(waiting_.begin(), waiting_.begin() + static_cast<std::ptrdiff_t>(share));
        ready -= share;
        send(machine_at(idle[k]));
    }
}

// The machine at `at` has rolled in and its lid lifts: its enemies are made inside.
void Arena::open_machine(Machine& machine, gaddr at) {
    const auto& memory = mod_.memory();
    const int slot = static_cast<int>((at - memory.read<gaddr>(kMobys)) >> 8);
    float middle[3] = {};
    if (!mod_.moby_joint_position(slot, 1, middle))
        for (gaddr i = 0; i < 3; ++i) middle[i] = memory.read<float>(at + kPosition + i * 4);
    const float yaw = memory.read<float>(at + kYaw);
    const int index = static_cast<int>(&machine - machines_.data());
    const gaddr inside = memory.read<gaddr>(at + kVars) + kMachineInside;
    for (std::size_t i = 0; i < machine.load.size(); ++i) {
        const float turn = yaw + static_cast<float>(i) * 1.5707964f;
        const float spread = machine.load.size() > 1 ? kMachineSpread : 0.0f;
        const float place[3] = {middle[0] + std::cos(turn) * spread, middle[1] + std::sin(turn) * spread,
                                middle[2] - kMachineDrop};
        const int made = make(machine.load[i].group, place);
        if (made < 0) continue;
        Fighter& fighter = fighters_.back();
        if (memory.read<float>(moby(made) + kRadius) / 1024.0f > kMachineFits) {
            big_.insert({fighter.oclass, machine.load[i].group.scale});
            drop_part(fighter);
            fighters_.pop_back();
            mod_.moby_kill(made);
            drop(machine.load[i].group);
            continue;
        }
        // It stands there until the lid is out of its way, as the arena's own do.
        hold(fighter);
        fighter.machine = index;
        memory.write<gaddr>(inside + static_cast<gaddr>(machine.out.size()) * 4, moby(made));
        machine.out.push_back(made);
    }
    machine.load.clear();
}

// Falls in from above, on the side of the arena away from the hero.
void Arena::drop(const Group& group, bool ally) {
    openrac_pose pose{};
    pose.size = sizeof pose;
    float angle = static_cast<float>(random_() % 6283) / 1000.0f;
    if (!watched() && mod_.hero_pose(pose))
        angle = std::atan2(kCentre[1] - pose.position[1], kCentre[0] - pose.position[0]) +
                (static_cast<float>(random_() % 2000) / 1000.0f - 1.0f);
    if (Bosses::lands_crew(group.oclass)) {
        // It flies in by itself.
        float outside[3];
        Bosses::comes_from(angle, kCentre, outside);
        const int ship = make(group, outside, ally);
        if (ship < 0) return;
        if (ally) fighters_.back().required = false;
        fighters_.back().wake_in = kWakeTicks * 3;
        bosses_.start(ship);
        return;
    }
    const float ring = Bosses::ring(group.oclass, kRing);
    const float to[3] = {kCentre[0] + std::cos(angle) * ring, kCentre[1] + std::sin(angle) * ring,
                         kCentre[2] + Bosses::height(group.oclass) + hovers(group.oclass)};
    const float from[3] = {to[0], to[1], to[2] + kDropFrom};
    const int slot = make(group, from, ally);
    if (slot < 0) return;
    if (ally) fighters_.back().required = false;
    hold(fighters_.back());
    leap(fighters_.back(), to, 0.0f, kDropTicks, 0);
    if (group.oclass == kCrewed) board(slot, group.required && !ally, ally);
}

// Puts a crew in the gunship: one who flies it and those it brings. They ride along until it is shot down.
void Arena::board(int ship, bool required, bool ally) {
    const auto& memory = mod_.memory();
    for (const Seat& seat : kSeats) {
        Group one;
        one.oclass = seat.oclass;
        one.level = kCrewLevel;
        one.required = required;
        float place[3] = {};
        for (gaddr i = 0; i < 3; ++i) place[i] = memory.read<float>(moby(ship) + kPosition + i * 4);
        const int slot = make(one, place, ally);
        if (slot < 0) continue;
        Fighter& fighter = fighters_.back();
        hold(fighter);
        fighter.ride = ship;
        fighter.seat = seat.joint;
        fighter.hits = memory.read<gaddr>(moby(slot) + kHits);
        memory.write<gaddr>(moby(slot) + kHits, 0);
    }
}

void Arena::carry_crews() {
    const auto& memory = mod_.memory();
    const auto attach = mod_.function_at<void (*)(gaddr, gaddr, int, int)>(kAttach);
    const auto bounds = mod_.function_at<void (*)(gaddr)>(kUpdateBounds);
    int out = 0;
    for (Fighter& fighter : fighters_) {
        if (fighter.ride < 0) continue;
        const gaddr at = moby(fighter.slot), ship = moby(fighter.ride);
        if (state_of(ship) < 0x80 && memory.read<std::uint16_t>(ship + kClass) == kCrewed) {
            if (attach) attach(ship, at, fighter.seat, 0);
            if (bounds) bounds(at);
            continue;
        }
        // It is down: they jump clear of it, each to a side of its own, and fight on.
        fighter.ride = -1;
        memory.write<gaddr>(at + kHits, fighter.hits);
        memory.write<std::uint16_t>(at + kMode, static_cast<std::uint16_t>(memory.read<std::uint16_t>(at + kMode) & ~kAttached));
        const float yaw = memory.read<float>(at + kYaw);
        for (gaddr i = 0; i < 4; ++i) memory.write<float>(at + kRotation + i * 4, i == 2 ? yaw : 0.0f);
        const float side = yaw + static_cast<float>(out++) * 1.2566371f;
        float x = memory.read<float>(at + kPosition) + std::cos(side) * kClear - kCentre[0];
        float y = memory.read<float>(at + kPosition + 4) + std::sin(side) * kClear - kCentre[1];
        const float far = std::max(1.0f, std::hypot(x, y) / kLanding);
        leap(fighter, {kCentre[0] + x / far, kCentre[1] + y / far, kCentre[2]}, 1.0f, kLeapTicks, 0);
    }
}

// A dropship that hangs still with its hatch open lets its crew out one by one, as many as there is room
// for. Once they are beaten it brings the next.
void Arena::unload_dropships() {
    const auto& memory = mod_.memory();
    // The list grows as they come out.
    for (std::size_t i = 0; i < fighters_.size(); ++i) {
        if (!Bosses::lands_crew(fighters_[i].oclass)) continue;
        const int ship = fighters_[i].slot;
        const bool ally = fighters_[i].ally, required = fighters_[i].required;
        ++fighters_[i].pause;
        if (!bosses_.unloading(ship)) {
            const bool any = std::any_of(fighters_.begin(), fighters_.end(), [ship](const Fighter& f) { return f.brought == ship; });
            if (any || fighters_[i].loads == 0) fighters_[i].pause = 0;
            if (fighters_[i].loads >= kDropLoads || fighters_[i].pause < kNextLoad) continue;
            fighters_[i].pause = 0;
            fighters_[i].unloaded = 0;
            bosses_.unload_again(ship);
            continue;
        }
        const int side = static_cast<int>(std::count_if(fighters_.begin(), fighters_.end(), [ally](const Fighter& f) { return f.ally == ally; }));
        const bool room = side < (ally ? allies_most() : challenge_.rules.max_alive);
        const int out = fighters_[i].unloaded;
        if (out == static_cast<int>(std::size(kDropCrew)) || (!room && fighters_[i].pause > kNoRoom)) {
            if (fighters_[i].pause < kNextOut) continue;
            fighters_[i].pause = 0;
            ++fighters_[i].loads;
            bosses_.unloaded(ship);
            continue;
        }
        if (!room || fighters_[i].pause < kNextOut) continue;
        fighters_[i].pause = 0;
        ++fighters_[i].unloaded;
        const gaddr at = moby(ship);
        float hatch[3] = {};
        if (!mod_.moby_joint_position(ship, kHatchJoint, hatch))
            for (gaddr k = 0; k < 3; ++k) hatch[k] = memory.read<float>(at + kPosition + k * 4);
        Group one;
        one.oclass = kDropCrew[out];
        one.level = Bosses::kPilotLevel;
        one.required = required;
        if (make(one, hatch, ally) < 0) continue;
        Fighter& fighter = fighters_.back();
        fighter.brought = ship;
        hold(fighter);
        // Behind it, now to one side and now to the other.
        const float yaw = memory.read<float>(at + kYaw), c = std::cos(yaw), s = std::sin(yaw);
        const float aside = static_cast<float>(out % 3 - 1) * kAside;
        const float x = memory.read<float>(at + kPosition) - c * kBehind - s * aside - kCentre[0];
        const float y = memory.read<float>(at + kPosition + 4) - s * kBehind + c * aside - kCentre[1];
        const float far = std::max(1.0f, std::hypot(x, y) / kLanding);
        memory.write<float>(moby(fighter.slot) + kYaw, std::remainder(yaw + 3.1415927f, 6.2831853f));
        leap(fighter, {kCentre[0] + x / far, kCentre[1] + y / far, kCentre[2]}, 1.0f, kLeapTicks, 0);
    }
}

void Arena::leap(Fighter& fighter, const float (&to)[3], float height, int ticks, int wait) {
    for (gaddr i = 0; i < 3; ++i) fighter.leap.from[i] = mod_.memory().read<float>(moby(fighter.slot) + kPosition + i * 4);
    std::copy(to, to + 3, fighter.leap.to);
    fighter.leap.height = height;
    fighter.leap.ticks = ticks;
    fighter.leap.done = -wait;
}

// Without its update an enemy stands as it was made (moby_drive does not reach this game's updates).
void Arena::hold(Fighter& fighter) {
    if (Turncoats::waits(fighter.oclass)) return;
    fighter.update = mod_.memory().read<gaddr>(moby(fighter.slot) + kUpdate);
    mod_.memory().write<gaddr>(moby(fighter.slot) + kUpdate, 0);
}

void Arena::land(Fighter& fighter) {
    fighter.leap = Leap{};
    fighter.machine = -1;
    if (fighter.update) mod_.memory().write<gaddr>(moby(fighter.slot) + kUpdate, fighter.update);
    fighter.wake_in = kWakeTicks;
    bosses_.start(fighter.slot);
}

void Arena::run_leaps() {
    const auto& memory = mod_.memory();
    const auto bounds = mod_.function_at<void (*)(gaddr)>(kUpdateBounds);
    for (Fighter& fighter : fighters_) {
        Leap& leap = fighter.leap;
        if (leap.ticks == 0 || ++leap.done <= 0) continue;
        const float t = static_cast<float>(leap.done) / static_cast<float>(leap.ticks);
        const float across = leap.height > 0.0f ? t : t * t;  // one from above only falls
        const gaddr at = moby(fighter.slot);
        for (gaddr i = 0; i < 3; ++i)
            memory.write<float>(at + kPosition + i * 4, leap.from[i] + (leap.to[i] - leap.from[i]) * across +
                                                            (i == 2 ? 4.0f * leap.height * t * (1.0f - t) : 0.0f));
        if (bounds) bounds(at);
        if (leap.done >= leap.ticks) land(fighter);
    }
}

// The machine at `at` is done with our enemies: it is the arena's again.
void Arena::release_machine(Machine& machine, gaddr at) {
    const auto& memory = mod_.memory();
    const gaddr inside = memory.read<gaddr>(at + kVars) + kMachineInside;
    for (std::size_t i = 0; i < kMachineRoom; ++i) memory.write<gaddr>(inside + static_cast<gaddr>(i) * 4, 0);
    const int index = static_cast<int>(&machine - machines_.data());
    for (Fighter& fighter : fighters_)
        if (fighter.machine == index) land(fighter);
    // Any it could not let out wait for another.
    waiting_.insert(waiting_.begin(), machine.load.begin(), machine.load.end());
    machine = Machine{};
}

void Arena::run_machines() {
    const auto& memory = mod_.memory();
    for (std::size_t i = 0; i < machines_.size(); ++i) {
        Machine& machine = machines_[i];
        if (!machine.ours) continue;
        const gaddr at = machine_at(i);
        const int state = state_of(at);
        ++machine.ticks;
        if (!machine.load.empty() && (state == kMachineOpening || state == kMachineOpen)) open_machine(machine, at);
        if (machine.ticks > kMachineTicks || (machine.load.empty() && (state == kMachineOut || state == kMachineRest)))
            release_machine(machine, at);
    }
    // Once the lid is up they come out one after another, over the live rim and on to the floor.
    for (std::size_t i = 0; i < machines_.size(); ++i) {
        const gaddr at = machine_at(i);
        if (!machines_[i].ours || memory.read<float>(memory.read<gaddr>(at + kVars) + kMachineLid) < kLidClear) continue;
        const float bearing = std::atan2(memory.read<float>(at + kPosition + 4) - kCentre[1],
                                         memory.read<float>(at + kPosition) - kCentre[0]);
        int turn = 0;
        for (Fighter& fighter : fighters_) {
            if (fighter.machine != static_cast<int>(i) || fighter.leap.ticks != 0) continue;
            const float side = bearing + (static_cast<float>(turn) - 1.5f) * (machines_[i].out.size() > 1 ? 0.12f : 0.0f);
            leap(fighter, {kCentre[0] + std::cos(side) * kLanding, kCentre[1] + std::sin(side) * kLanding,
                           kCentre[2] + hovers(fighter.oclass)},
                 kLeapHeight, kLeapTicks, turn * kLeapGap);
            ++turn;
        }
    }
    run_leaps();
}

// The rim is live, and other levels' enemies do not know it: those that stray near it are turned back.
// One the hero knocks out there is too fast for this. And there is a floor under the floor, which some find
// at the edge of a disc: they come back up.
void Arena::keep_inside() {
    const auto& memory = mod_.memory();
    for (const Fighter& fighter : fighters_) {
        if (fighter.machine >= 0 || fighter.ride >= 0 || fighter.leap.ticks != 0 || Bosses::flies(fighter.oclass)) continue;
        const gaddr at = moby(fighter.slot);
        const float x = memory.read<float>(at + kPosition) - kCentre[0], y = memory.read<float>(at + kPosition + 4) - kCentre[1];
        const float away = std::hypot(x, y);
        if (away <= kFloor + kRim && state_of(at) < 0x80 && memory.read<float>(at + kPosition + 8) < kCentre[2] - kUnder)
            memory.write<float>(at + kPosition + 8, kCentre[2] + kOver);
        if (away <= kFloor || away > kFloor + kRim) continue;
        const float to = std::max(kFloor, away - kStep * 2);
        memory.write<float>(at + kPosition, kCentre[0] + x / away * to);
        memory.write<float>(at + kPosition + 4, kCentre[1] + y / away * to);
    }
}

// One of the arena's own fighters, made apart from its pool: on its way as the arena sends them.
void Arena::send_out(Fighter& fighter) {
    const auto& memory = mod_.memory();
    const gaddr at = moby(fighter.slot), vars = memory.read<gaddr>(at + kVars);
    if (vars == 0) return;
    const gaddr block = vars + (fighter.oclass == 0x195E ? kGroupBlock195E : kGroupBlock);
    memory.write<gaddr>(block, controller());
    // Its bosses have none: they wait where they are.
    const gaddr sender = memory.read<gaddr>(block + kSendOut);
    const auto go = sender ? mod_.function_at<void (*)(gaddr)>(sender) : nullptr;
    if (!go) return;
    go(at);
    fighter.pooled = true;
}

// What else is drawn of it: what it holds, a Ranger's upper half, or one that says it is its. 0 for nothing.
gaddr Arena::other_half(const Fighter& fighter) const {
    if (fighter.part >= 0) return moby(fighter.part);
    if (const gaddr upper = turncoats_.upper_half(fighter.slot)) return upper;
    const auto& memory = mod_.memory();
    const gaddr whole = moby(fighter.slot);
    for (gaddr at = memory.read<gaddr>(kMobys); state_of(at) != 0xFF; at += 0x100)
        if (state_of(at) < 0x80 && memory.read<gaddr>(at + kParent) == whole && memory.read<std::uint16_t>(at + kClass) != kFadeClass) return at;
    return 0;
}

// An ally comes as the arena's own fighters do: out of a blue light, from the first time it is drawn.
void Arena::fade_in(Fighter& fighter) {
    fighter.appears = false;
    const auto& memory = mod_.memory();
    const auto fade = mod_.function_at<int (*)(gaddr, gaddr, gaddr, int, int, int, int, int, std::uint32_t, std::uint32_t)>(kFadeStart);
    const gaddr both[] = {moby(fighter.slot), other_half(fighter)};
    // One that has hidden comes by itself, as the Nefarious Megabot does once there is somebody to fight.
    const bool hidden = memory.read<std::uint16_t>(both[0] + kMode) & kUnseen;
    if (!fade || (hidden && !find_native(fighter.oclass, fighter.level))) return;
    for (int i = 0; i < 2; ++i) {
        const gaddr at = both[i];
        if (!at) continue;
        fighter.before[i] = {at, memory.read<std::uint8_t>(at + kOpacity), memory.read<std::uint16_t>(at + kMode), memory.read<gaddr>(at + kHits)};
        // One that is seen would first go.
        memory.write<std::uint16_t>(at + kMode, static_cast<std::uint16_t>(memory.read<std::uint16_t>(at + kMode) | kUnseen));
        fade(at, at + kPosition, at + kRotation, 0, 2, 3, kFadeTicks, kFadeTicks, kFadeBright, kFadeDark);
    }
}

// The effect ends at once, and leaves it clear as glass, with one it finds no place for its sparks on (a node
// turret). So how clear it is comes from here, and in the end what the effect has changed is put back.
void Arena::go_on_fading(Fighter& fighter) {
    const auto& memory = mod_.memory();
    const int ticks = kFadeTicks + kWakeTicks - fighter.wake_in;
    for (int i = 0; i < 2; ++i) {
        Fighter::Before& before = fighter.before[i];
        const gaddr at = before.at;
        if (!at || state_of(at) >= 0x80) continue;
        memory.write<std::uint8_t>(at + kOpacity, static_cast<std::uint8_t>(before.opacity * std::min(ticks, kFadeTicks) / kFadeTicks));
        if (fighter.wake_in > 0) continue;
        memory.write<std::uint16_t>(at + kMode, static_cast<std::uint16_t>((memory.read<std::uint16_t>(at + kMode) & ~kFadeModes) | (before.mode & kFadeModes)));
        // Its own update may have changed that of one that fights.
        if (i == 1 || !fights_beside(fighter.oclass)) memory.write<gaddr>(at + kHits, before.hits);
        before.at = 0;
    }
}

void Arena::before_drawing() {
    if (phase_ != Phase::Play) return;
    for (Fighter& fighter : fighters_)
        if (fighter.appears) fade_in(fighter);
}

void Arena::wake_fighters() {
    for (Fighter& fighter : fighters_) {
        if (fighter.wake_in <= 0) continue;
        --fighter.wake_in;
        go_on_fading(fighter);
        if (fighter.wake_in == 0) {
            if (!fighter.ally || fights_beside(fighter.oclass)) wake(mod_.memory(), moby(fighter.slot), fighter.oclass);
            if (!find_native(fighter.oclass, fighter.level) && !Bosses::flies(fighter.oclass)) let_over_rims(mod_.memory(), moby(fighter.slot));
            turncoats_.start(fighter.slot);
            // Those of the arena's own that are here did not come from its pools.
            if (find_native(fighter.oclass, fighter.level)) send_out(fighter);
            // Some set themselves up in their first tick.
            if (fighter.health) set_health(moby(fighter.slot), fighter.health);
        }
    }
}

// Those that do not say they are there, at home nobody's prey but the hero's, are told of for the allies;
// and an ally that does not is told of for them.
void Arena::choose_sides() {
    const auto add = mod_.function_at<void (*)(gaddr, int)>(kRosterAdd);
    if (!add || std::none_of(fighters_.begin(), fighters_.end(), [](const Fighter& f) { return f.ally; })) return;
    for (const Fighter& fighter : fighters_) {
        if (fighter.machine >= 0 || fighter.ride >= 0 || fighter.leap.ticks != 0 || fighter.notices >= 0 || Turncoats::is(fighter.oclass)) continue;
        if (!fighter.ally || fights_beside(fighter.oclass)) add(moby(fighter.slot), fighter.ally ? kHerosSide : kEnemiesSide);
    }
}

void Arena::count_fighters() {
    const auto& memory = mod_.memory();
    // Whom an ally could be hit by. Some hide until there is one.
    const bool foes = std::any_of(fighters_.begin(), fighters_.end(), [](const Fighter& f) { return !f.ally && f.machine < 0; });
    fighters_.erase(
        std::remove_if(fighters_.begin(), fighters_.end(),
                       [&](Fighter& fighter) {
                           const gaddr at = moby(fighter.slot);
                           if (fighter.pooled && state_of(at) == kInPool) {
                               mod_.moby_kill(fighter.slot);
                               return true;
                           }
                           if (state_of(at) >= 0x80 || memory.read<std::uint16_t>(at + kClass) != fighter.oclass) {
                               drop_part(fighter);
                               return true;
                           }
                           const float (&middle)[3] = fighter.ground.centre;
                           const float across = std::hypot(memory.read<float>(at + kPosition) - middle[0],
                                                           memory.read<float>(at + kPosition + 4) - middle[1]);
                           const float up = memory.read<float>(at + kPosition + 8) - middle[2];
                           // One that goes far from its place has further to go.
                           const float far = static_cast<float>(std::max(0, fighter.roams)), down = std::max(kLostDown, far / 2);
                           const bool out = !(across < std::max(kLostAcross, far + kBeside) && up < kLostUp && up > -down);
                           fighter.outside = out ? fighter.outside + 1 : 0;
                           // One that hides from everything would hold the round for ever.
                           const bool in = fighter.machine < 0 && fighter.ride < 0 && fighter.leap.ticks == 0 && fighter.notices < 0;
                           fighter.untouchable = in && (!fighter.ally || (watched() && foes && fights_beside(fighter.oclass))) && memory.read<gaddr>(at + kHits) == 0 ? fighter.untouchable + 1 : 0;
                           if (fighter.outside < kLostTicks && fighter.untouchable < kUntouchableTicks) return false;
                           // As the arena does with its own strays: nobody could reach it.
                           mod_.info(class_name(fighter.oclass) + (out ? " left the arena" : " could not be reached"));
                           drop_part(fighter);
                           mod_.moby_kill(fighter.slot);
                           return true;
                       }),
        fighters_.end());
}

void Arena::remove_fighters() {
    count_fighters();
    for (const Fighter& fighter : fighters_) {
        drop_part(fighter);
        mod_.moby_kill(fighter.slot);
    }
    fighters_.clear();
    coming_.clear();
    allies_.clear();
    bosses_.remove();
    blows_.clear();
    turncoats_.remove();
    undress_natives();
    waiting_.clear();
    for (std::size_t i = 0; i < machines_.size(); ++i)
        if (machines_[i].ours) {
            machines_[i].load.clear();
            release_machine(machines_[i], machine_at(i));
        }
}

bool Arena::held() const {
    const auto required = [](const auto& each) { return each.required; };
    return std::any_of(fighters_.begin(), fighters_.end(), required) ||
           std::any_of(coming_.begin(), coming_.end(), [this](const Coming& each) { return each.placed.counts() && each.left > 0 && each.placed.objective <= run_.objective + 1; }) ||
           std::any_of(waiting_.begin(), waiting_.end(), [](const Waiting& each) { return each.group.required; }) ||
           std::any_of(machines_.begin(), machines_.end(), [](const Machine& machine) {
               return std::any_of(machine.load.begin(), machine.load.end(),
                                  [](const Waiting& each) { return each.group.required; });
           });
}

// ---- a fight that is watched --------------------------------------------------------------------------

int Arena::allies_most() const { return watched() ? std::max(kAlliesAlive, challenge_.rules.max_alive) : kAlliesAlive; }

// Whom the enemy in `slot` is after: the hero, or with none the ally nearest to it.
bool Arena::prey(int slot, openrac_pose& pose) const {
    if (!watched()) return mod_.hero_pose(pose);
    const auto& memory = mod_.memory();
    const auto at = [&](int of, gaddr axis) { return memory.read<float>(moby(of) + kPosition + axis * 4); };
    float least = 1.0e9f;
    for (const Fighter& fighter : fighters_) {
        if (!fighter.ally || !can_fall(fighter.oclass) || fighter.ride >= 0 || state_of(moby(fighter.slot)) >= 0x80) continue;
        const float away = std::hypot(at(fighter.slot, 0) - at(slot, 0), at(fighter.slot, 1) - at(slot, 1));
        if (away >= least) continue;
        least = away;
        for (gaddr i = 0; i < 3; ++i) pose.position[i] = at(fighter.slot, i);
    }
    return least < 1.0e9f;
}

// The hero stands in the air over the arena, put back each tick. The state the game has for one who is not
// to be seen to (116) would do, but nobody looks for anybody while the hero is in it (enemy_find_target).
void Arena::put_hero_away() { put_away(kCentre); }

void Arena::put_away(const float (&over)[3]) {
    const auto& memory = mod_.memory();
    blows_.spare_hero(true);
    const auto teleport = mod_.function_at<void (*)(gaddr, gaddr, int, int)>(kHeroTeleport);
    const gaddr place = mod_.guest_block("away", 32);
    if (!teleport || !place) throw openrac::Error("this disc's arena is not the one the mod knows");
    for (gaddr i = 0; i < 8; ++i) memory.write<float>(place + i * 4, i < 3 ? over[i] + (i == 2 ? kHeroUp : 0.0f) : i == 3 ? 1.0f : 0.0f);
    teleport(place, place + 16, kHeroIdle, 1);
}

void Arena::watch() {
    const auto& memory = mod_.memory();
    put_hero_away();
    if (!spectator_.on()) spectator_.begin(kCentre);
    std::vector<Spectator::Seen> seen;
    for (const Fighter& fighter : fighters_) {
        const gaddr at = moby(fighter.slot);
        if (fighter.machine >= 0 || fighter.ride >= 0 || state_of(at) >= 0x80) continue;
        Spectator::Seen one{fighter.slot, {}, 2.0f * memory.read<float>(at + kRadius) / 1024.0f, class_name(fighter.oclass), fighter.ally};
        for (gaddr i = 0; i < 3; ++i) one.at[i] = memory.read<float>(at + kPosition + i * 4);
        seen.push_back(std::move(one));
    }
    if (!spectator_.tick(seen)) {
        spectator_.end();
        verdict_ = "This OpenRAC cannot show a fight without a hero: it needs an update.";
        verdict_ticks_ = 0;
        close();
    }
}

// Who has won, once one side is gone. True while the fight has nothing more to say.
bool Arena::judge() {
    const auto& memory = mod_.memory();
    // The arena ends it by itself as its clock runs out, which would show the hero: it stays short of that.
    const gaddr time = memory.read<gaddr>(controller() + kVars) + kTimeLeft;
    const bool out_of_time = challenge_.rules.time_limit && memory.read<std::int16_t>(time) <= kLastMoment;
    if (out_of_time) memory.write<std::int16_t>(time, kLastMoment);
    if (verdict_.empty()) {
        const auto fights = [](const Fighter& f) { return f.ally && can_fall(f.oclass); };
        const bool allies = std::any_of(fighters_.begin(), fighters_.end(), fights) ||
                            std::any_of(allies_.begin(), allies_.end(), [](const Waiting& each) { return can_fall(each.group.oclass); });
        const bool last = round_ + 1 >= static_cast<int>(challenge_.rounds.size());
        const std::string round = challenge_.rounds.size() > 1 ? " in round " + std::to_string(round_ + 1) : "";
        if (!allies) verdict_ = (held() ? "The enemies win" : "Nobody is left") + round + "!";
        else if (last && !held()) verdict_ = "The allies win!";
        else if (spectator_.leaving()) verdict_ = "The fight was stopped.";
        else if (out_of_time) verdict_ = "Time is up: nobody wins.";
        else return false;
        verdict_ticks_ = spectator_.leaving() ? kTicks : kVerdictTicks;
        mod_.info(verdict_);
    }
    if (verdict_ticks_ > 0 && --verdict_ticks_ == 0) close();
    return true;
}

// The arena fades out and back to its menu. No panel of its own: those speak to the hero.
void Arena::close() {
    const auto& memory = mod_.memory();
    if (const auto end = mod_.function_at<void (*)(gaddr)>(kChallengeEnd)) end(controller());
    const gaddr screen = terminal();
    memory.write<std::uint8_t>(screen + kPrevious, memory.read<std::uint8_t>(screen + kState));
    memory.write<std::uint8_t>(screen + kState, kFadeOut);
    memory.write<std::int16_t>(screen + kTimer, 0);
    memory.write<std::uint8_t>(screen + kEntered, static_cast<std::uint8_t>(memory.read<std::uint8_t>(screen + kEntered) & ~3u));
    finish(verdict_, false, false);
}

// ---- the challenge -----------------------------------------------------------------------------------

void Arena::begin() {
    if (!challenge_.course) write_tables();
    const auto& memory = mod_.memory();
    const auto start = mod_.function_at<void (*)(gaddr)>(kStartSelected);
    if (!start) throw openrac::Error("this disc's arena is not the one the mod knows");
    round_ = -1;
    rounds_seen_ = 0;
    verdict_.clear();
    verdict_ticks_ = 0;
    bosses_.leave_hero(watched());
    fighters_.clear();
    bosses_.clear();
    blows_.clear();
    turncoats_.clear();
    looks_.clear();
    natives_in_.clear();
    undressed_.clear();
    healths_.clear();
    waiting_.clear();
    machines_ = {};
    memory.write<std::uint8_t>(memory.read<gaddr>(terminal() + kVars) + kSelected, challenge_.course ? kBorrowedCourse : kBorrowedLine);
    // The menu starts what is under its cursor, and puts itself away: its button is pressed for it.
    if (!from_menu_) start(terminal());
    phase_ = Phase::Start;
    ticks_ = 0;
    mod_.info("challenge \"" + challenge_.name + "\" started");
}

void Arena::finish(std::string result, bool won, bool shown) {
    result_ = {std::move(result), won, shown, !verdict_.empty()};
    phase_ = Phase::Leave;
    ticks_ = 0;
}

// The challenge does not start.
void Arena::refuse(std::string why) {
    leave_body();
    restore_tables();
    phase_ = Phase::Idle;
    result_ = {std::move(why), false};
    result_ready_ = true;
}

void Arena::leave() {
    leave_body();
    clear_course();
    world_.leave();
    spectator_.end();
    workshop_.end();
    builder_ = nullptr;
    blows_.spare_hero(false);
    remove_fighters();
    restore_tables();
    phase_ = Phase::Idle;
    result_ready_ = true;
    mod_.info(result_.text);
}

// The level is gone, and with it everything of ours in it but what is in the save. A player who went by
// the pause menu, and may have loaded another game there, has given that back already.
void Arena::forget() {
    restore_seen();
    lend_weapon(false);
    weapon_lent_ = -1;
    body_on_ = false;
    track_.clear();
    world_.forget();
    run_ = {};
    spectator_.end();
    workshop_.end();
    builder_ = nullptr;
    blows_.spare_hero(false);
    tables_ours_ = false;
    fighters_.clear();
    bosses_.clear();
    blows_.clear();
    turncoats_.clear();
    looks_.clear();
    natives_in_.clear();
    undressed_.clear();
    healths_.clear();
    waiting_.clear();
    machines_ = {};
    phase_ = Phase::Idle;
}

void Arena::stop() {
    if (!busy()) return;
    if (in_arena_level() && mod_.play_status().loads == loads_) {
        leave_body();
        clear_course();
        world_.leave();
        remove_fighters();
        restore_tables();
    }
    forget();
}

void Arena::run_round() {
    const auto& memory = mod_.memory();
    const gaddr arena = controller();
    const int state = state_of(arena);
    if (watched()) watch();
    if (phase_ != Phase::Play) return;
    if (state >= kEnding || state < kRoundSetup) {
        // It ended without us: time, a hit, an empty weapon or the hero's death, after which the arena
        // may be at rest again before this sees it.
        if (watched()) return finish("Time is up: nobody wins.", false, true);
        finish("You lost in round " + std::to_string(round_ + 1) + " of " + std::to_string(challenge_.rounds.size()) + ".", false, true);
        return;
    }
    const int round = memory.read<std::uint8_t>(memory.read<gaddr>(arena + kVars) + kRound);
    if (round != round_ && round < static_cast<int>(challenge_.rounds.size())) start_round(round);
    bosses_.tick();
    turncoats_.tick();
    dress_natives();
    count_fighters();
    choose_sides();
    if (state >= kRoundOpening) {
        send_machines();
        call_allies();
    }
    run_machines();
    carry_crews();
    unload_dropships();
    carry_parts();
    wake_fighters();
    keep_inside();
    if (watched()) {
        if (state >= kFighting && judge()) {
            if (phase_ == Phase::Play && state == kRoundOver) memory.write<std::uint8_t>(arena + kState, kFighting);
            return;
        }
    }
    if (state != kRoundOver) return;

    if (held()) {
        // The arena has nobody left, but the round has: back to the fight.
        memory.write<std::uint8_t>(arena + kState, kFighting);
        return;
    }
    if (round_ + 1 < static_cast<int>(challenge_.rounds.size())) return;
    // Won. The arena's own ending pays the borrowed challenge's prize and counts it as done in the save,
    // so that is left out: its announcer, its clean-up, and the terminal's panel for a win with no bolts.
    if (const auto announce = mod_.function_at<void (*)(gaddr)>(kAnnounceWin)) announce(arena);
    if (const auto end = mod_.function_at<void (*)(gaddr)>(kChallengeEnd)) end(arena);
    const gaddr screen = terminal(), says = memory.read<gaddr>(screen + kVars);
    memory.write<std::int32_t>(says + kOutcome, kWonNoBolts);
    memory.write<std::uint8_t>(says + kAllDone, 0);
    // moby_set_state.
    memory.write<std::uint8_t>(screen + kPrevious, memory.read<std::uint8_t>(screen + kState));
    memory.write<std::uint8_t>(screen + kState, kShowing);
    memory.write<std::int16_t>(screen + kTimer, 0);
    memory.write<std::uint8_t>(screen + kEntered, static_cast<std::uint8_t>(memory.read<std::uint8_t>(screen + kEntered) & ~3u));
    finish("You won! \"" + challenge_.name + "\" complete.", true, true);
}

void Arena::tick() {
    if (phase_ == Phase::Idle) return;
    const auto play = mod_.play_status();
    const auto& memory = mod_.memory();

    if (phase_ == Phase::Travel) {
        if (play.phase == OPENRAC_PLAY_FRONT_END) return forget();
        if (play.loads == leaving_) return;
        // The terminal opens its menu for who arrives.
        from_menu_ = in_menu();
        if (play.level != kArenaLevel || (play.phase != OPENRAC_PLAY_PLAYING && !from_menu_)) return;
        ++ticks_;
        if (from_menu_ || (terminal() && state_of(terminal()) == kWaiting && ticks_ >= kSettleTicks)) {
            loads_ = play.loads;
            phase_ = Phase::Prepare;
        } else if (ticks_ > kTravelTicks) {
            refuse("The arena has something to show first. Try again after it.");
        }
        return;
    }
    if (play.level != kArenaLevel || play.loads != loads_) {
        // A death starts the level over, which may be before the terminal has shown how it ended.
        const bool over = phase_ == Phase::Leave;
        forget();
        if (over) result_ready_ = true;
        mod_.info(over ? result_.text : "the level was left");
        return;
    }
    blows_.tick();
    // Nothing moves under the pause menu. The terminal's is up before the start and at the end.
    const bool menu = in_menu();
    lend_weapon(play.phase != OPENRAC_PLAY_MENU || menu);
    if (play.phase != OPENRAC_PLAY_PLAYING && !(menu && (from_menu_ || phase_ == Phase::Leave))) return;
    ++ticks_;

    switch (phase_) {
        case Phase::Prepare:
            // One class a frame, so the line on the screen says which.
            if (prepared_ < classes_.size()) {
                const auto [oclass, level, look] = classes_[prepared_];
                if (!mod_.moby_prepare_from(oclass, level, look, look_level(look, level))) {
                    // The level keeps the classes earlier challenges brought in until it is left: it has
                    // room for this one's once it starts over.
                    if (used_loads_ == loads_ && !flown_again_ && mod_.play_travel(kArenaLevel) == OPENRAC_HOOK_OK) {
                        flown_again_ = true;
                        leaving_ = play.loads;
                        prepared_ = 0;
                        ticks_ = 0;
                        phase_ = Phase::Travel;
                        return;
                    }
                    // Those that did come have taken their room.
                    used_loads_ = loads_;
                    return refuse(class_name(oclass) + " cannot come here, or there is no room for it: take it out.");
                }
                ++prepared_;
            } else if (challenge_.course && !world_.prepare(challenge_.course->planet)) {
                break;
            } else {
                used_loads_ = loads_;
                begin();
            }
            break;
        case Phase::Start:
            if (menu) {
                if (ticks_ > kMenuTicks) refuse("The arena did not start.");
                break;
            }
            from_menu_ = false;
            if (challenge_.course) {
                if (course_is_starting()) begin_course();
                else if (ticks_ > kStartTicks) finish("The course did not start.", false, false);
                break;
            }
            // The hero stands in the arena by the time the screen comes back.
            if (watched() && state_of(controller()) >= kScreenBack) watch();
            if (phase_ != Phase::Start) break;
            if (state_of(controller()) >= kScreenBack && !enter_body()) {
                finish("This game has only Ratchet to play as.", false, false);
                break;
            }
            if (state_of(controller()) >= kRoundSetup) {
                restore_seen();
                phase_ = Phase::Play;
                run_round();
            } else if (ticks_ > kStartTicks) {
                finish("The arena did not start.", false, false);
            }
            break;
        case Phase::Play:
            if (building()) run_building();
            else if (challenge_.course) run_course();
            else run_round();
            break;
        case Phase::Leave: {
            world_.tick();
            // The terminal shows how it ended, fades out, sends the hero back to itself and opens its menu.
            const int state = state_of(terminal());
            if (watching() && state != kFadeIn && state != kMenu && state != kWaiting) {
                put_hero_away();  // or he falls into the picture before it is dark
                spectator_.tick({});
            }
            if (state == kFadeIn || state == kMenu || state == kWaiting || ticks_ > kStartTicks) leave();
            break;
        }
        default:
            break;
    }
}

}  // namespace annihilation
