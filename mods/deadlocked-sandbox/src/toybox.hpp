// The toys in the running game: made where they are put, run as their own code has it, picked up, turned, stopped
// and taken away again, and what the player can do with the world around them. The level's own mobys can be picked
// up too. Whose side they are on is OpenRAC's work (moby_spawn_from), as is whom they look for.
#pragma once

#include <map>
#include <openrac/mod.hpp>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "stage.hpp"
#include "toy.hpp"
#include "walk.hpp"
#include "war.hpp"

namespace sandbox {

class Toybox {
public:
    Toybox(openrac::Mod& mod, Scenery& scenery) : mod_(mod), scenery_(scenery), stage_(mod, scenery) {}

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

    std::size_t count() const { return things_.size() + later_.size(); }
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
    // Of the level: no hero's, and nothing that was put in.
    bool theirs(int slot) const;
    std::string name(const Pick& pick) const;
    int slot(const Pick& pick) const;    // the moby it is now, -1 for none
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
    // The hero beside it, facing it. False when there is no room.
    bool go_to(const Pick& pick) const;

    // Somebody of a list goes on coming to where the hero is, and all of them go when it ends (warfare.cpp).
    void set_warfare(const Warfare& war);
    int fighters() const;
    bool cramped() const;           // there is no place to come to

    struct World {
        bool still = false;         // nobody thinks
        bool chaos = false;         // everybody fights everybody (chaos.cpp)
        bool covered = false;       // the menu is over it: who is put in comes when it is seen
        float slow = 1;
    };
    World& world() { return world_; }

    // Before each of the game's frames in play.
    void tick();
    // The level they were in is gone, and so are they. In the same one again they come back, and in another
    // the friends that follow the hero do.
    enum class To { Same, Other, Nowhere };
    void forget(To to);

private:
    struct Thing {
        int id = 0, group = 0;
        Stood stood;                // where it was put
        int slot = -1;              // the moby it is, or the pad of a spawner
        int scene = -1;             // of scenery: its number on the stage
        int wake_in = 0;            // ticks until it is up; below 0, until one that only stands there is stopped
        int asleep = 0;             // ticks it was not run by the game yet
        // Of a friend that follows the hero:
        Vec was;                    // where it was a while ago, and for how long it has been
        int since = 0, stuck = 0;
        int fetched = 0;            // ticks since it began to fade, 0: it does not
        Vec to;                     // and where it goes
        int from = -1;              // the spawner that made it
        bool war = false;           // Warfare put it in
        // Of a spawner: ticks to the next, and how many so far.
        int next_in = 0, made = 0;
    };
    // What one of them made by itself: its shots, and those it lets out.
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
    int class_in(int slot) const;
    bool dead(int slot) const;
    void let_fly(openrac::gaddr vars, float z) const;
    bool vehicle_room() const;
    const Thing* find(int id) const;
    Thing* find(int id) { return const_cast<Thing*>(std::as_const(*this).find(id)); }
    bool gone(const Thing& thing) const;
    static bool follows(const Thing& thing) { return thing.stood.lives() && thing.stood.how.side == Side::Friend && thing.stood.how.follow; }
    std::string make_later(const Stood& stood, int group);
    // `shown`: with the glow the game's own appear with, where it lives.
    std::string make(const Stood& stood, int group, bool shown = true);
    std::string live(Thing& thing, bool shown);
    int send(const Stood& stood, int oclass, int level, std::uint32_t flags, float reach);
    std::vector<int> parts(int slot) const;
    void kill_moby(int slot);
    void kill(Thing& thing);
    void let_off(int slot) const;
    void drop(std::size_t index);
    void note_made();
    template <class Fn>
    void kill_made(Fn&& which);
    std::vector<int> slots(const Pick& pick) const;
    void wake(Thing& thing);
    void follow_hero();
    void walk(Thing& thing, const openrac_pose& hero);
    bool busy_fighting(int slot) const;
    std::optional<Vec> beside(const openrac_pose& hero, float room, int id) const;
    bool fetch(Thing& thing, const openrac_pose& hero);
    void go_on_fetching(Thing& thing);
    void show(const Thing& thing, float part) const;
    void bring_along();
    int pad(const Stood& stood);
    int alive(int spawner) const;
    void run_spawners();
    bool spawn(int spawner);
    Vec spawn_place(const Stood& spawner);
    int end_warfare();
    float lowest() const;           // who is under that has fallen out of the level
    std::optional<Vec> footing(const Vec& at, float up, float down, bool level_only) const;
    std::optional<Vec> war_place(const Vec& hero);
    bool war_spawn(const Vec& hero);
    void run_warfare();
    void run_chaos();
    bool thinks(int slot) const;
    bool hurt(int slot) const;
    bool heros(int slot) const;     // one of the heroes, or what one wears
    // Looks for ground as if what is in hand were not there: it would find the thing itself.
    bool line(const Vec& from, const Vec& to, int flags, Vec& hit) const;
    template <class Fn>
    void stop(int slot, Fn&& why);
    void stand(int slot);           // it does nothing from now on
    void hold_everybody();
    void hold_frozen();
    bool wild(int slot) const;
    bool ball_of(int slot, Vec& middle, float& radius) const;

    openrac::Mod& mod_;
    Scenery& scenery_;
    Stage stage_;
    std::vector<Thing> things_;
    std::vector<Made> made_;
    std::vector<Stood> waiting_;
    std::vector<std::pair<Stood, int>> later_;  // put in while the menu covers the world, and the group of each
    std::vector<Stood> along_;          // who came with the hero from another level, and is not made yet
    bool down_ = false;                 // the hero had no health left
    int here_ = 0;                      // ticks of play in this level, as far as it matters
    int waiting_group_ = 0;
    std::map<int, Stopped> stopped_;    // by slot
    std::map<int, int> frozen_;         // the creatures the player froze: slots, and their classes
    std::vector<int> held_;
    World world_;
    bool were_still_ = false;
    static constexpr int kWarGroup = 0;  // before all others
    Warfare war_;
    Walk walk_;
    int war_next_ = 0, war_room_ = 0;    // ticks to the next, and how often there was no room for one
    std::map<int, int> loose_;           // who fights everybody now: by slot, the class
    float slowed_ = 1;
    int last_id_ = -1, last_group_ = 0;
    unsigned ticks_ = 0;
    std::minstd_rand dice_;
};

}  // namespace sandbox
