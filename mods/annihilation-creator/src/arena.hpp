// Annihilation Nation running a custom challenge (Up Your Arsenal PAL, level 7).
//
// The arena runs it itself: its controller and terminal are given a challenge of ours in place of one of
// their own, so the fades, the round counter, the timer, the rules, its own fighters, the items and the
// obstacles are the game's. This adds what the game's rounds cannot hold, the enemies of other levels:
// each round it makes them, and holds the round until they are gone. The addresses' names are the
// decomp's (arena_controller_update and its neighbours).
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <openrac/mod.hpp>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "blows.hpp"
#include "builder.hpp"
#include "bosses.hpp"
#include "challenge.hpp"
#include "marks.hpp"
#include "spectator.hpp"
#include "track.hpp"
#include "turncoats.hpp"
#include "workshop.hpp"
#include "world.hpp"

namespace annihilation {

class Arena {
public:
    Arena(openrac::Mod& mod, Scenery& scenery);

    // Starts the challenge, after the flight to Annihilation Nation when it is not loaded. Returns why
    // it cannot, or "".
    std::string start(const Challenge& challenge);
    // Starts building the challenge's course, which is the builder's: see arena_build.cpp.
    std::string start_building(const Challenge& challenge, Builder& builder);
    // Whether the canyon is there to build in, and the pad moves the cursor; or the player tries the course.
    bool building() const { return builder_ != nullptr && phase_ == Phase::Play && !run_.trying; }
    bool builds() const { return builder_ != nullptr; }
    bool trying() const { return builder_ != nullptr && phase_ == Phase::Play && run_.trying; }
    Workshop& workshop() { return workshop_; }
    void try_course(const Challenge& challenge, bool from_cursor);
    void stop_trying(std::string note);
    void stop_building();
    // The button that opens the editor, by its name: it ends a try too.
    void set_open_name(std::string name) { open_name_ = std::move(name); }
    // The player's disc, for how the enemies of its missions go about.
    void set_disc(std::filesystem::path disc) { marks_ = std::make_unique<Marks>(std::move(disc)); }
    // What is on the course that is built, and the room each takes in the level.
    std::vector<Solid> solids() const;
    // After each of the game's frames.
    void tick();
    // After what is in the level has moved, and before it is drawn.
    void before_drawing();
    // Puts the game's own tables back and takes the mod's enemies away: the mod is being unloaded.
    void stop();

    bool busy() const { return phase_ != Phase::Idle; }
    // Whether the challenge has begun, and whether it is over and the arena goes back to its menu.
    bool begun() const { return phase_ == Phase::Start || phase_ == Phase::Play; }
    bool ending() const { return phase_ == Phase::Leave; }
    // Whether the hero stands at the arena's terminal, which waits for him.
    bool beside_terminal() const;
    // Whether the terminal's menu is to be told to start: the pad's Cross is held for it.
    bool wants_start() const { return phase_ == Phase::Start && from_menu_; }
    // Whether the challenge has no hero and is on the screen: the pad moves the camera.
    bool watching() const { return spectator_.on(); }
    Spectator& spectator() { return spectator_; }
    // How the last challenge ended, once.
    struct Result {
        std::string text;
        bool won = false;
        bool shown = false;  // the arena's own panel has said it
        bool seen = false;   // over the fight, for one that is watched: only the menu says it again
        bool refused = false;  // it never started
    };
    std::optional<Result> take_result();
    const Challenge& challenge() const { return challenge_; }

    // For the overlay: "Preparing 2 of 5", or "" in play but for a fight that is watched.
    std::string status() const;

private:
    std::string open_name_;
    enum class Phase { Idle, Travel, Prepare, Start, Play, Leave };

    struct Waiting {
        Group group;
        int ticks;       // until it may come in
    };
    // An enemy on its way in: the game's update of it stands still until it lands.
    struct Leap {
        int ticks = 0;      // how long it takes, 0 for one that is in already
        int done = 0;       // below 0 while it waits its turn
        float height = 0;   // of the arc over the arena's live rim
        float from[3] = {}, to[3] = {};
    };
    struct Fighter {
        int slot;
        int oclass;
        bool required;
        bool ally = false;
        int level = 0;
        int machine = -1;   // the one it stands in, waiting for its lid
        openrac::gaddr update = 0;  // what runs it, while it is held
        openrac::gaddr upper = 0, upper_update = 0;  // the same of its upper half, and that one
        int settles = 0;    // ticks it had to make that half before it was held
        Leap leap;          // its way from there to the floor
        int outside = 0;    // ticks it has been out of the arena
        int untouchable = 0;  // and that nothing could hit it
        int wake_in = 0;    // ticks until it is told to fight
        bool appears = false;  // an ally that is still to fade in
        // It fades in, and its other half: what each was before.
        struct Before {
            openrac::gaddr at = 0;  // 0 for none
            std::uint8_t opacity = 0;
            std::uint16_t mode = 0;
            openrac::gaddr hits = 0;
        } before[2];
        int part = -1;      // what it holds, a moby of its own
        int health = 0;     // the round's for it, 0 its own
        int ride = -1;      // the slot of what it rides in,
        int seat = 0;       // the joint of that it sits on,
        openrac::gaddr hits = 0;  // and the shape it is hit by, which it has not there
        int brought = -1;   // the slot of the dropship that let it down, or kShipGone
        bool pooled = false;  // one of the arena's own on its own: it does not die but waits to be used again
        Turncoats::Ground ground{};  // where it fights
        int notices = -1;   // on a course: how near the hero wakes it, -1 once it is awake,
        int roams = -1;     // how far from its place it goes, -1 for anywhere,
        int came = -1;      // and which of coming_ it is, -1 for none
        float stood[3] = {};  // where a floor was under it last
        bool stands = false;  // there was one
        int aloft = 0;        // ticks it has been well over it: one that flies
        bool marked = false;  // it goes about as its mark says: nothing here sees to that
        int aboard = -1;      // the slot of the saucer that is still to let it down,
        int since = 0;        // and the tick of play it went aboard
    };
    static constexpr int kShipGone = -2;
    // A dropship, and whom it brings.
    struct Ship {
        int slot = -1;
        bool ally = false, required = false, leaves = false;
        std::vector<Group> crew;       // one by one
        int loads = 0;                 // how often it brings them, and has
        int done = 0;
        int out = 0;                   // of this load
        int pause = 0;                 // ticks since the last came out, or fell
        float size = 1;
        // Of a course: as it was put there, where it lets some down, and which of those is next.
        std::optional<Placed> placed;
        std::vector<Bosses::Stop> stops;
        int stop = 0;
    };
    // On a course: one who is not there from the start, or comes more than once.
    struct Coming {
        Placed placed;
        int left;             // how often it still comes, below 0 without end
        bool here = false;
        int pause = 0;        // ticks until it may come again
        int waited = 0;       // and how long it could have come already
        int failed = 0;       // how often there was no room for it
        int came = 0;         // and how often it came
        bool stands = false;  // it is there from the start, as far as anybody can tell: it comes while the hero is far
    };
    static constexpr int kComesIn = 40;                    // ticks of the light one teleports in by
    static constexpr int kTriesMost = 10, kTryAgain = 60;  // for one there was no room for
    // One of the six machines at the arena's edge that roll in, open and let the enemies out.
    struct Machine {
        bool ours = false;             // it runs for our enemies now, not for the arena's own
        int ticks = 0;                 // since it was sent
        std::vector<Waiting> load;     // who it lets out when it opens
        std::vector<int> out;          // their slots, once it has
    };

    openrac::gaddr moby(int slot) const;
    openrac::gaddr other_half(const Fighter& fighter) const;
    openrac::gaddr upper_half(const Fighter& fighter) const;
    void fade_in(Fighter& fighter);
    void go_on_fading(Fighter& fighter);
    void choose_sides();
    openrac::gaddr terminal() const;
    openrac::gaddr controller() const;
    int state_of(openrac::gaddr moby) const;
    bool in_arena_level() const;
    void begin();
    void gather(const Challenge& challenge);
    bool in_menu() const;
    void write_tables();
    void restore_tables();
    void restore_seen();
    void lend_weapon(bool on);
    bool watched() const { return challenge_.rules.hero == Hero::None; }
    // The arena's own that it runs itself, from its pools: of a fight that is watched, none.
    bool pooled(const Group& group) const;
    void watch();
    void put_hero_away();
    bool judge();
    void close();
    bool prey(int slot, openrac_pose& pose) const;
    int allies_most() const;
    bool enter_body();
    void leave_body();
    void start_round(int round);
    void run_round();
    void set_health(openrac::gaddr moby, int health) const;
    void dress_natives();
    void undress_natives();
    void send_machines();
    void run_machines();
    void open_machine(Machine& machine, openrac::gaddr at);
    void release_machine(Machine& machine, openrac::gaddr at);
    openrac::gaddr machine_at(std::size_t index) const;
    // Makes one of `group` at `position`, and returns its slot, -1 when it cannot be made.
    // One that is `placed` waits on a course.
    int make(const Group& group, const float (&position)[3], bool ally = false, const Placed* placed = nullptr);
    void call_allies();
    void arm(Fighter& fighter, float scale);
    void carry_parts();
    void drop_part(const Fighter& fighter) const;
    void leap(Fighter& fighter, const float (&to)[3], float height, int ticks, int wait);
    void run_leaps();
    void hold(Fighter& fighter);
    void land(Fighter& fighter);
    void drop(const Group& group, bool ally = false);
    void board(int ship, bool required, bool ally);
    void carry_crews();
    Vec land_in_arena(float x, float y) const;
    // ---- the dropships (arena_ships.cpp)
    void man(int slot, const Group& group, const Placed* placed);
    void fly_in(int index);
    int aboard(const Ship& ship) const;
    void unload_dropships();
    void unload(Ship& ship, Fighter& self);
    void let_out(Ship& ship, int came);
    void send_out(Fighter& fighter);
    void wake_fighters();
    void keep_inside();
    void count_fighters();
    void remove_fighters();
    bool held() const;
    void finish(std::string result, bool won, bool shown);
    void refuse(std::string why);
    // ---- a course (arena_course.cpp)
    void want_course(const std::function<void(const Group&)>& want) const;
    static Turncoats::Ground ground_of(const Placed& placed);
    openrac::gaddr course_controller() const;
    bool course_is_starting() const;
    void begin_course();
    void run_course();
    bool rules_hold(const openrac_pose& hero);
    void hold_weapon() const;
    void release_weapon() const;
    void wake_placed(const openrac_pose& hero);
    void keep_to_places();
    void keep_aloft(const Fighter& fighter) const;
    const Marked* mark_for(const Placed& placed, int nth) const;
    bool follow(Fighter& fighter, const Marked& mark) const;
    void take_aboard(int saucer, const Placed& placed);
    void leave_aboard();
    void keep_on_floor(Fighter& fighter);
    void stand_at(const Spot& spot);
    const Spot& last_spot() const;
    void fall(bool dead);
    void start_over();
    void place_fighters();
    void call_in(const openrac_pose& hero);
    void bring_in(int index, const openrac_pose& hero);
    bool put_back(const openrac_pose& hero, float nearer);
    bool make_room(const openrac_pose& hero);
    bool wanted(const Coming& coming) const;
    // ---- what there is to do on one (arena_orders.cpp)
    void begin_orders();
    void run_orders(const openrac_pose& hero);
    void call_after(const openrac_pose& hero);
    bool floor_at(const float (&position)[3], float (&floor)[3]) const;
    bool beside(const openrac_pose& hero, int index, float (&floor)[3]) const;
    int left_to_defeat() const;
    std::string order_status() const;
    void leave_canyon(int state, int outcome) const;
    void end_course(std::string text, bool won);
    void hide_placers(bool hidden) const;
    void open_doors(bool open) const;
    void heal() const;
    void clear_course();
    std::string course_status() const;
    // ---- building one (arena_build.cpp)
    bool bring(const Piece& piece);
    void run_building();
    bool go_to_planet();
    void go_and_try();
    void put_away(const float (&over)[3]);
    void leave();
    void forget();

    openrac::Mod& mod_;
    Blows blows_;
    Bosses bosses_;
    Turncoats turncoats_;
    Spectator spectator_;
    Scenery& scenery_;
    Track track_;
    Workshop workshop_;
    World world_;
    std::unique_ptr<Marks> marks_;        // null without the player's disc
    int unshown_ = -1;                    // a planet that could not be there, which the player knows
    Builder* builder_ = nullptr;          // while a course is built
    unsigned built_ = 0;                  // its changes that are shown
    int emptying_ = 0;                    // ticks until the game has the room of what was there before
    std::vector<Which> shown_;            // what each of the pieces shown is
    struct Run {
        bool on = false;
        bool trying = false;     // while the course is built,
        bool starting = false;   // and about to be
        std::optional<Spot> from;    // where that began
        int checkpoint = -1;     // the last one reached,
        std::uint32_t reached = 0;  // and all that were, by bits
        int falls = 0;
        int rising = 0;          // ticks for the hero to be up again after one
        int ticks = 0;           // of play
        int health = 0;          // the most the hero has had
        float drained = 0;
        float dark = 0;          // of the screen, after a fall
        std::string note;        // what the line at the foot says, for a while
        int note_ticks = 0;
        int objective = -1;      // which is on, -1 without any,
        int on_it = 0;           // for how many ticks,
        float away = 0;          // of its place from the hero
        int again = 0;           // ticks until the course starts over
        std::optional<float> footing;  // how high the hero's floor is, for those that hover
        int gap = 0;             // ticks until the next one comes in
    } run_;
    std::mt19937 random_;
    Phase phase_ = Phase::Idle;
    Challenge challenge_;
    std::uint32_t loads_ = 0;
    int ticks_ = 0;                       // in this phase
    int round_ = -1;
    int rounds_seen_ = 0;
    // What to read in before the start: each class, and each look one is given.
    struct Wanted {
        int oclass, level, look;
        bool operator==(const Wanted& o) const { return oclass == o.oclass && level == o.level && look == o.look; }
    };
    std::vector<Wanted> classes_;
    std::size_t prepared_ = 0;
    std::vector<Wanted> brought_;         // while a course is built: those that are here already,
    std::vector<Wanted> refused_;         // and those there is no room for
    std::vector<Waiting> waiting_;
    std::vector<Waiting> allies_;  // of the hero's, who have not come yet
    std::vector<Fighter> fighters_;
    std::vector<Ship> ships_;
    std::vector<Coming> coming_;      // of a course
    std::array<Machine, 6> machines_;
    // The looks, health and damage of the arena's own fighters: those the round still owes, by class; who is in the
    // fight; and the class and the health of each one changed, which it gets back.
    struct Dress {
        int look, health;
        float damage;
    };
    std::map<int, std::vector<Dress>> looks_;
    std::map<int, int> healths_;
    std::set<int> natives_in_;
    std::map<int, int> undressed_;
    std::set<std::pair<int, float>> big_;  // (class, scale) of those too big for a machine
    bool from_menu_ = false;              // the terminal's menu was up at the start
    Result result_;
    bool result_ready_ = false;
    bool tables_ours_ = false;
    std::uint8_t row_[16] = {};
    bool seen_ours_ = false;              // the borrowed challenge is marked as seen for us
    int weapon_lent_ = -1;                // the weapon the player does not have, and whether they have it now
    bool weapon_out_ = false;
    // Of a fight that is watched: how it went, and for how long that has been up.
    std::string verdict_;
    int verdict_ticks_ = 0;
    bool body_on_ = false;                // the hero is in the challenge's body
    std::uint32_t used_loads_ = 0;        // the visit to the arena that has read classes in
    std::uint32_t leaving_ = 0;           // the one being left, on a flight
    bool flown_again_ = false;            // it was left to make room
};

}  // namespace annihilation
