// The toys in the running game: made where they are put, run as their own code has it, picked up, turned, stopped
// and taken away again, and what the player can do with the world around them. The level's own mobys can be picked
// up too. The addresses' names are the decomp's.
#pragma once

#include <map>
#include <openrac/mod.hpp>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "blows.hpp"
#include "bosses.hpp"
#include "gunners.hpp"
#include "online.hpp"
#include "toy.hpp"
#include "track.hpp"
#include "turncoats.hpp"
#include "walk.hpp"
#include "war.hpp"

namespace sandbox {

using annihilation::Ray;

class Toybox {
public:
    Toybox(openrac::Mod& mod, annihilation::Scenery& scenery);

    // Somebody or something that is there: one of the toys by its number, or else a moby of the level's own.
    struct Pick {
        int id = -1, slot = -1;
        explicit operator bool() const { return id >= 0 || slot >= 0; }
        bool operator==(const Pick& o) const { return id == o.id && slot == o.slot; }
        bool operator!=(const Pick& o) const { return !(*this == o); }
    };

    // Puts so many of a toy there, and says why it cannot, or "".
    std::string put(const Toy& toy, const How& how, const Vec& at, float yaw);
    // A spawner of it (spawner.cpp).
    std::string put_spawner(const Toy& toy, const How& how, const Spawning& spawns, const Vec& at, float yaw);
    // It is another from now on, where it is.
    void set_spawner(const Pick& pick, const Toy& toy, const How& how, const Spawning& spawns);
    struct Spawner {
        Pick pick;
        Vec at;
        std::string of;
        Spawning spawns;
        int alive = 0, made = 0;
    };
    std::vector<Spawner> spawners() const;
    // What it made so far goes: how many that were.
    int remove_made(const Pick& pick);
    // What is undone, or "" when there is nothing.
    std::string undo();
    enum class Which { All, Lives, Pieces };
    int remove(Which which);
    void remove(const Pick& pick);

    std::size_t count() const { return things_.size(); }
    std::vector<Stood> all() const;
    // All of a scene's things, a few with each tick.
    void queue(std::vector<Stood> things);
    bool busy() const { return !waiting_.empty(); }

    // The ground a ray meets: where one could stand.
    std::optional<Vec> aim(const Ray& ray, float most) const;
    std::optional<Vec> ground(const Vec& at, float up, float down) const;
    // The first of them on a ray.
    Pick pick(const Ray& ray, float most) const;
    bool there(const Pick& pick) const;
    std::string name(const Pick& pick) const;
    // The ball it is in.
    bool ball(const Pick& pick, Vec& middle, float& radius) const;
    Vec place(const Pick& pick) const;
    float facing(const Pick& pick) const;
    std::optional<Stood> stood(const Pick& pick) const;    // what one would be made as again

    // In hand it does not run.
    void take(const Pick& pick);
    void let_go();
    bool move(const Pick& pick, const Vec& to);
    bool turn(const Pick& pick, float to);
    // It is made again where it stands, as this: the pick is the new one's.
    Pick change(const Pick& pick, const How& how);
    Pick resize(const Pick& pick, float times);
    bool frozen(const Pick& pick) const;
    void freeze(const Pick& pick, bool on);
    // Whether a friend comes along with the hero from now on.
    void follow(const Pick& pick, bool on);
    // A battledrone on the hero's side that he stands by, and that is not in his squad yet; and it joins that.
    Pick recruit() const;
    std::string enlist(const Pick& pick);
    // The hero beside it, facing it. False when there is no room.
    bool go_to(const Pick& pick) const;

    // Somebody of a list goes on coming to where the hero is, and all of them go when it ends (warfare.cpp).
    void set_warfare(const Warfare& war);
    int fighters() const;
    bool cramped() const;           // there is no place to come to

    // For a mode that fills the level itself (summon.cpp): the thing's number, -1 where there is no room.
    int summon(const Stood& one, bool fades);
    bool ready(int id) const;       // it has come and is at work
    int slot_of(int id) const;
    std::vector<int> bodies(int id) const { return slots({id, -1}); }   // the mobys it is made of
    int whose(int slot) const;      // which of them it is, or fired it: -1 for none
    // Of one that can be hurt; below 0 for none that can.
    float health(int id) const;
    void set_health(int id, float health) const;
    void feel_next(int id) const;
    std::optional<Vec> foothold(const Vec& at, float up, float down) const;
    bool clear_between(const Vec& from, const Vec& to) const;
    bool room_at(const Vec& at, float round) const;
    std::vector<Vec> placed() const;
    bool place_hero(const Vec& at, float yaw) const;
    float lowest() const;           // who is under that has fallen out of the level
    int clear_level(bool missions = false);              // the level's own enemies, allies, vendors and missions go, or only the last: how many those were
    annihilation::Blows& blows() { return blows_; }

    struct World {
        bool unhurt = false;
        bool still = false;         // nobody thinks
        bool chaos = false;         // everybody fights everybody (chaos.cpp)
        float slow = 1;
    };
    World& world() { return world_; }
    void heal() const;

    // Before each of the game's frames in play, and in its scenes.
    void tick();
    void pause() { paused_ = true; }
    // The level they were in is gone, and so are they. In the same one again they come back, and in another
    // the friends that follow the hero do.
    enum class To { Same, Other, Nowhere };
    void forget(To to);

private:
    struct Thing {
        int id = 0, group = 0;
        Stood stood;                // where it was put
        int piece = -1;             // the track's number for it, or else who lives:
        int slot = -1, part = -1;
        int wake_in = 0;            // ticks until it is up; below 0, until one that only stands there is stopped
        int asleep = 0;                 // ticks it was not run by the game yet
        int health = 0;
        bool fights = false;        // for one of the sides
        int crew = 0, pause = 0;    // of a dropship: who is still aboard
        // Of a friend that follows the hero:
        bool comes = false;         // on the way now
        Vec was;                    // where it was a while ago, and for how long it has been
        int since = 0, stuck = 0;
        int fetched = 0;            // ticks since it began to fade, 0: it does not
        bool arrives = false;       // it came to this level with the hero, or out of a spawner, and is not seen yet
        int from = -1;              // the spawner that made it
        bool war = false;           // Warfare put it in
        // Of a spawner: ticks to the next, and how many so far.
        int next_in = 0, made = 0;
        struct Half {
            int slot;
            std::uint8_t opacity;
            std::uint16_t mode;
            openrac::gaddr hits;
            Vec to;
        };
        std::vector<Half> halves;   // what fades, as it was
    };
    // What one of them made by itself: its shots, the links of its chain, those it lets out.
    struct Made {
        int slot, oclass, id, group;
    };
    // One that does not run now, and what ran it.
    struct Stopped {
        int oclass;
        openrac::gaddr update;
        bool itself, everybody, held;
        bool any() const { return itself || everybody || held; }
    };

    openrac::gaddr moby(int slot) const;
    openrac::gaddr record(int id) const;
    int class_in(int slot) const;
    bool dead(int slot) const;
    const Thing* find(int id) const;
    const Thing* in_slot(int slot) const;
    Thing* find(int id) { return const_cast<Thing*>(std::as_const(*this).find(id)); }
    bool gone(const Thing& thing) const;
    static bool follows(const Thing& thing);
    static bool is_friend(const Thing& thing);
    std::string make(const Stood& stood, int group);
    std::string live(Thing& thing);
    int upper(int slot) const;
    void kill(Thing& thing);
    void let_off(const Thing& ridden);
    void drop(std::size_t index);
    void note_made();
    template <class Fn>
    void kill_made(Fn&& which);
    std::vector<int> slots(const Pick& pick) const;
    void set_health(int slot, int health) const;
    void wake(Thing& thing);
    void land_crew(std::size_t index);
    void land_twin(int slot) const;
    void follow_hero();
    void walk(Thing& thing, const openrac_pose& hero);
    bool come(Thing& thing, const openrac_pose* hero);
    void look_for_foes();
    bool runs(const Thing& thing) const;
    bool against_all(const Stood& one) const;
    // For the multiplayer's creatures (online.hpp).
    annihilation::Online::World among_them();
    Gunners::World for_gunners();
    annihilation::Online::Target nearest(int slot, const Vec& from, float reach) const;
    int send(int slot, int oclass, const Vec& at, float yaw);
    void run_online();
    std::optional<Vec> beside(const openrac_pose& hero, float room, int id) const;
    bool fetch(Thing& thing, const openrac_pose& hero);
    void go_on_fetching(Thing& thing);
    void drop_fade(const Thing& thing);
    void bring_along();
    int pad(const Stood& stood);
    int alive(int spawner) const;
    void run_spawners();
    bool spawn(int spawner);
    Vec spawn_place(const Stood& spawner);
    int end_warfare();
    std::optional<Vec> footing(const Vec& at, float up, float down, bool level_only) const;
    std::optional<Vec> war_place(const Vec& hero);
    bool war_spawn(const Vec& hero);
    void run_warfare();
    bool fights_at_home(int slot) const;
    void run_chaos();
    bool prey(int slot, openrac_pose& pose) const;
    bool thinks(int slot) const;
    bool hurt(int slot) const;
    void run();
    // Looks for ground as if what is in hand were not there: it would find the thing itself.
    bool line(const Vec& from, const Vec& to, int flags, Vec& hit) const;
    template <class Fn>
    void stop(int slot, Fn&& why);
    void hold_everybody();
    bool wild(int slot) const;
    bool ball_of(int slot, Vec& middle, float& radius) const;

    openrac::Mod& mod_;
    annihilation::Scenery& scenery_;
    annihilation::Blows blows_;
    annihilation::Bosses bosses_;
    annihilation::Turncoats turncoats_;
    annihilation::Online online_;
    Gunners gunners_;
    annihilation::Track track_;
    std::vector<Thing> things_;
    std::vector<Made> made_;
    std::vector<Stood> waiting_;
    std::vector<Stood> along_;          // who came with the hero from another level, and is not made yet
    bool down_ = false;                 // the hero had no health left
    bool paused_ = false;               // the game showed something else until now
    int here_ = 0;                      // ticks of play in this level, as far as it matters
    struct Foe {
        int slot;
        Vec at;
        bool wild;                      // one of the level's own
    };
    std::vector<Foe> foes_;             // where the enemies are
    int waiting_group_ = 0;
    std::map<int, Stopped> stopped_;   // by slot
    std::vector<int> held_;
    World world_;
    bool were_still_ = false;
    static constexpr int kWarGroup = 0;  // before all others
    Warfare war_;
    Walk walk_;
    int war_next_ = 0, war_room_ = 0;    // ticks to the next, and how often there was no room for one
    bool in_chaos_ = false;
    std::set<int> loose_;                // who fights everybody now
    float slowed_ = 1;
    int last_id_ = -1, last_group_ = 0;
    unsigned ticks_ = 0;
    std::minstd_rand dice_;
};

}  // namespace sandbox
