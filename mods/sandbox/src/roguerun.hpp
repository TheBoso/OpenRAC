// A run of Roguelike Mode in the running game (rogue.hpp has its rules, and rogueview.hpp what it looks like): it puts
// the player's things aside, sends him to a planet and finds out where one can walk on it, puts chests, crates and the
// teleporter there, sends the enemies, makes each hit what the items have it be, and gives everything back at the end.
#pragma once

#include <deque>
#include <map>
#include <openrac/mod.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "armoury.hpp"
#include "folder.hpp"
#include "loadout.hpp"
#include "rogue.hpp"
#include "rogueview.hpp"
#include "survey.hpp"
#include "toybox.hpp"

namespace sandbox {

class RogueRun {
public:
    // While the mod loads: it takes some of the game's functions over, which do as ever outside of a run.
    RogueRun(openrac::Mod& mod, Toybox& box, Armoury& armoury, const Folder& folder);

    bool on() const { return phase_ != Phase::Off; }
    const rogue::Profile& profile() const { return profile_; }
    void set_setup(const rogue::Setup& setup);

    // In a level, in play. "" or why it cannot.
    std::string start(int level);
    void abandon();
    void leave();                            // the summary has been read
    void choose(int card);
    void skip();

    // A page is put to the player: he needs a pointer, and the hero stands.
    bool asks() const { return on() && (!choices_.empty() || over()); }
    bool over() const { return phase_ == Phase::Over; }
    bool busy() const { return phase_ == Phase::Departing || phase_ == Phase::Surveying || phase_ == Phase::Returning; }

    struct Keys {
        bool use = false, gadget = false;
        bool page = false;                   // he reads his own page meanwhile
        std::string gadget_name;
    };
    // Another level is there, or the same again.
    void arrive(int level);
    // The game shows something else than play.
    void pause(int phase);
    void tick(const Keys& keys);
    // What it wants of the world this tick.
    bool still() const;
    bool unhurt() const;
    const rogue::RunView& view() const { return view_; }
    Noise take_noise() { return std::exchange(noise_, Noise::None); }

private:
    enum class Phase { Off, Departing, Surveying, Exploring, Charging, Cleared, Over, Returning };
    struct Unit {
        int id = -1;
        rogue::Foe foe;
        rogue::Elite elite = rogue::Elite::None;
        bool boss = false, ally = false, ready = false, dead = false;
        int stand = -1;                      // of the site whose fight it is
        float most = 1, last = 1;            // health
        Vec at;
        int item = 0;                        // of the hero's last hit
        int by = -1, by_tick = -1000;        // that hit's moby
        int hurt = -100000, hit = -100000;   // the ticks it was last hurt by our side, and hit somebody
        int crit = -1000;
        float poison = 0;                    // still to come
        int ticks = 0, life = 0;             // of an ally that does not stay
        int next = 0, rounds = 0;            // when it fires at the ground, and how often it has
        int lost = 0;                        // ticks it has been due to die and has not
        int astray = 0;                      // ticks it has been too far off to do anything
    };
    struct Coming {                          // one that has still to be put in
        rogue::Foe foe;
        rogue::Elite elite = rogue::Elite::None;
        bool boss = false, ally = false;
        int stand = -1;
        float health = 0;                    // it had left, 0: all of it
        int life = 0;
        bool close = false;                  // it was too far off before
        int tries = 0;
    };
    struct Stand {                           // what stands about
        rogue::Site site = rogue::Site::Chest;
        Vec at;
        int thing = -1;
        bool there = false, used = false, fighting = false;
        int uses = 0, price = 0;
        int wins = 0;
    };
    struct Choice {
        enum class Of { Weapon, Gear, End };
        Of of = Of::Gear;
        std::string title;
        std::vector<rogue::Offer> weapons;
        std::vector<rogue::Gear> gear;
    };
    struct Later {                           // a rocket on its way, and the like
        int in = 0;
        Vec at;
        float damage = 0, round = 0, size = 1;
        int id = -1;                         // where this one is by then
    };
    struct Shell {                           // one of theirs on its way: the ground says where it comes down
        Vec from, at;
        int in = 0, of = 1;                  // ticks
        float round = 3, damage = 0;
        int by = -1;
    };
    struct Seen {
        rogue::RunView::Number number;
        int ticks = 0, most = 1;
    };

    // Coming and going.
    void go(int level);
    void begin_planet();
    void survey();
    bool try_start();
    void settle_in();
    void place_next();
    void drop(const std::string& ended);
    void end(const std::string& ended);
    void save();
    void clear_things();

    // The player.
    std::optional<openrac_pose> hero() const;
    int hero_slot() const;
    float most_health() const;
    void heal(float amount, bool says = false);
    bool hurt(int native);
    void take(float amount, const Unit* by);
    void show_health();
    void fall_back();
    void keep_safe(const Vec& at);
    void refill(float part, int only = 0);
    void arm(int item, int level);
    void give_arms();
    void gain(rogue::Gear gear);
    void spend(int bolts);

    // Those who fight.
    Unit* unit(int id);
    int hit(const openrac_hit& hit);
    int item_of(const openrac_hit& hit);
    void post(const openrac_hit& from, Unit& to, float damage);
    void wound(Unit& to, float damage, std::uint32_t colour);
    void burst(const Vec& at, float damage, float round, float size, int but);
    void finish_off(Unit& to);
    void send_next();
    bool send(const Coming& one);
    void watch();
    void died(Unit& one);
    void powers(Unit& one, const Vec& hero);
    void shell(const Unit& by, const Vec& at, float round, int in, float part);
    void barrage(Unit& boss, const Vec& hero);
    void threaten(Unit& one, const Vec& hero);
    void land(const Vec& hero);
    int alive() const;
    void call_ally(int life);
    void say(const Vec& at, std::string text, std::uint32_t colour, float size = 0.8f, int ticks = 50);
    void tell(std::string icon, std::string name, std::string text, std::uint32_t colour, float seconds = 4.5f);

    // What stands about.
    Stand* nearest(const Vec& hero);
    void use(Stand& stand);
    void close(Stand& stand);
    std::string prompt(const Stand& stand, bool& can) const;
    void offer_weapons();
    void offer_gear();
    void start_teleporter();
    void clear_planet();
    void next_planet();
    const Stand* teleporter() const;

    void use_gadget();
    void gear_ticks(const Vec& hero);
    void look_at_challenges(bool cleared);
    void show();

    openrac::Mod& mod_;
    Toybox& box_;
    Armoury& armoury_;
    const Folder& folder_;
    Loadout loadout_;
    rogue::Profile profile_;

    Phase phase_ = Phase::Off;
    std::optional<rogue::Run> run_;
    std::vector<int> known_;                 // the planets it can be sent to
    int home_ = 0, goal_ = 0;
    int ticks_ = 0, phase_ticks_ = 0, waited_ = 0;
    std::string planet_;

    Survey survey_, best_;
    Vec start_, best_start_, middle_;
    std::vector<Vec> starts_;
    std::size_t next_start_ = 0;
    bool running_ = false;
    std::vector<rogue::Site> to_place_;

    std::vector<Unit> units_;
    std::deque<Coming> coming_;
    std::vector<Stand> stands_;
    std::deque<Choice> choices_;
    std::vector<Later> later_;
    std::vector<Shell> shells_;
    Vec last_seen_, goes_;                   // where he was, and how he moves in a tick
    std::vector<Seen> seen_;
    std::vector<rogue::RunView::Toast> toasts_;
    rogue::Director director_;
    rogue::Dice chance_{1}, send_{1}, loot_{1};

    float health_ = 100;
    int shown_ = 100;
    bool dying_ = false, dead_ = false;
    int dying_for_ = 0;
    std::string killer_;
    struct Blow {
        int tick = -1000;
        float amount = 0;
        int id = -1;
    } blow_;
    int safe_for_ = 0;                       // ticks nothing hurts him
    int frozen_for_ = 0;                     // everybody, by the dilator
    int slowed_ = 0, burns_ = 0;
    float burn_ = 0;
    int medkit_ = 0, uplink_ = 0, orbital_ = 0, autoload_ = 0;
    float red_ = 0;
    std::vector<Vec> safe_;                  // where he stood, the last one last
    float walks_ = 0;                        // how fast he is by himself
    std::map<int, float> owed_;              // parts of rounds
    std::map<int, float> strongest_;         // hits of each weapon at each of its levels
    std::map<int, int> shots_;               // whose shot a class is
    std::vector<std::string> unlocked_;
    std::string ended_;

    float charge_ = 0;
    bool untouched_ = true;
    int mountains_ = 0, bosses_left_ = 0, rewards_ = 0;
    bool won_asked_ = false;
    float title_ = 0;
    bool kept_out_ = false;                  // the game's death waits for the summary
    rogue::RunView view_;
    std::string gadget_name_;
    Noise noise_ = Noise::None;
};

}  // namespace sandbox
