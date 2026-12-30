// Roguelike Mode's rules: what comes out of a seed, what the items add up to, the record's file, and a run played by a
// player who shoots straight half of the time, to see that it stays a game.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "check.hpp"
#include "rogue.hpp"
#include "survey.hpp"

using namespace sandbox::rogue;

namespace {

std::vector<int> known() {
    std::vector<int> all;
    for (const Planet& each : planets()) all.push_back(each.level);
    return all;
}

void seeds() {
    for (const std::uint64_t seed : {0ull, 1ull, 123456789ull, kSeeds - 1}) {
        const std::string text = seed_text(seed);
        CHECK(text.size() == 9 && text[4] == '-');
        CHECK(read_seed(text) == seed);
    }
    CHECK(read_seed("abcd-efgh") == read_seed(" ABCDEFGH\n"));
    for (const char* wrong : {"", "ABCD-EFG", "ABCD-EFGHJ", "ABCD-EFG1", "ABCD-EFG0"}) CHECK(!read_seed(wrong));
    // The same run twice, and another from another seed.
    Profile profile;
    Run a({}, 42, profile), b({}, 42, profile), c({}, 43, profile);
    bool other = false;
    for (int i = 0; i < 12; ++i) {
        for (Run* each : {&a, &b, &c}) each->next_planet(known());
        CHECK(a.level == b.level && a.twists == b.twists && a.sites() == b.sites() && a.deck.size() == b.deck.size());
        other = other || a.level != c.level;
    }
    CHECK(other);
    // None again before all were seen.
    std::set<int> seen;
    Run d({}, 7, profile);
    for (std::size_t i = 0; i < planets().size(); ++i) {
        d.next_planet(known());
        CHECK(seen.insert(d.level).second);
        CHECK(!d.deck.empty());
        CHECK(d.has(Twist::None) == false);
    }
    CHECK(d.stage == static_cast<int>(planets().size()));
    d.next_planet({5});
    CHECK(d.level == 5);
}

void texts() {
    std::set<std::string> ids;
    for (int i = 0; i < kGears; ++i) {
        const GearInfo& one = info(static_cast<Gear>(i));
        CHECK(ids.insert(one.id).second && *one.name && *one.text);
        CHECK(sandbox::toy_of(one.icon).has_value());
    }
    for (int i = 1; i < static_cast<int>(Gadget::Count); ++i) CHECK(ids.insert(info(static_cast<Gadget>(i)).id).second && sandbox::toy_of(info(static_cast<Gadget>(i)).icon));
    for (int i = 0; i < kKits; ++i) CHECK(ids.insert(info(static_cast<Kit>(i)).id).second && sandbox::toy_of(info(static_cast<Kit>(i)).icon));
    for (int i = 0; i < static_cast<int>(Site::Count); ++i) CHECK(sandbox::toy_of(info(static_cast<Site>(i)).code));
    for (const std::vector<Foe>* list : {&foes(), &bosses()})
        for (const Foe& each : *list) CHECK(sandbox::toy_of("one" + std::to_string(each.oclass) + ":" + std::to_string(each.level)));
    for (const Unlock& each : unlocks()) CHECK(!reward_name(each).empty() && ((each.gear != Gear::Count) + (each.gadget != Gadget::None) + (each.kit != Kit::Count)) == 1);
}

void adds_up() {
    Run run({}, 1, {});
    run.next_planet(known());
    const Stats plain = run.stats();
    CHECK(plain.health == 100 && plain.damage == 1.0f && plain.armour == 1.0f && plain.block == 0.0f);
    // More of the same is always more, and what is a part of something never gets to all of it.
    for (int i = 0; i < 30; ++i) {
        const Stats before = run.stats();
        run.add(Gear::Plating);
        run.add(Gear::Deflector);
        run.add(Gear::Loader);
        run.add(Gear::Amplifier);
        const Stats now = run.stats();
        CHECK(now.armour < before.armour && now.armour > 0 && now.block > before.block && now.block < 1 && now.spare > before.spare && now.spare < 1 && now.cooldown < before.cooldown && now.cooldown > 0);
    }
    Run glass({}, 1, {});
    glass.next_planet(known());
    glass.add(Gear::Glass);
    CHECK(glass.stats().damage == 2.0f && glass.stats().health == 50);
    glass.add(Gear::Shield, 2);
    glass.tick(10);
    CHECK(std::fabs(glass.shield - 15.0f) < 0.01f);
    Dice dice(3);
    CHECK(glass.hurt(10, dice) == 0 && std::fabs(glass.shield - 5.0f) < 0.01f);
    CHECK(std::fabs(glass.hurt(10, dice) - 5.0f) < 0.01f && glass.shield == 0);
    // Luck.
    Run lucky({}, 1, {});
    lucky.next_planet(known());
    const auto part = [&](const Run& of) {
        int hits = 0;
        for (int i = 0; i < 20000; ++i) hits += of.lucky(0.1f, dice);
        return hits / 20000.0;
    };
    CHECK(std::fabs(part(lucky) - 0.1) < 0.02);
    lucky.add(Gear::Lucky);
    CHECK(std::fabs(part(lucky) - 0.19) < 0.02);
    Target near;
    near.most = near.health = 100;
    near.away = 5;
    lucky.add(Gear::PointBlank);
    lucky.add(Gear::Breach);
    float least = 1e9f;
    for (int i = 0; i < 50; ++i) least = std::min(least, lucky.strike(10, near, dice).damage);
    CHECK(std::fabs(least - 17.0f) < 0.01f);
}

void harder() {
    Run easy({Difficulty::Easy}, 5, {}), hard({Difficulty::Hard}, 5, {});
    for (Run* each : {&easy, &hard}) each->next_planet(known());
    CHECK(easy.coeff() == 1.0 && hard.enemy_level() == 1);
    double before = 0;
    for (int i = 0; i < 40; ++i) {
        easy.tick(60);
        hard.tick(60);
        CHECK(hard.coeff() > easy.coeff() && hard.coeff() > before);
        before = hard.coeff();
        CHECK(*threat_name(before) && threat_part(before) >= 0 && threat_part(before) <= 1);
    }
    CHECK(hard.health_of(foes()[0], Elite::Omega) > hard.health_of(foes()[0], Elite::None));
    // The game keeps health in 16 bits.
    hard.tick(60000);
    CHECK(hard.health_of(bosses().back(), Elite::Omega) <= 32000.0f);
    // What a planet costs is settled when it begins.
    const int price = easy.price(Site::Chest);
    CHECK(price > 0 && price % 10 == 0);
    easy.next_planet(known());
    CHECK(easy.price(Site::Chest) > price);
    CHECK(easy.price(Site::Teleporter) == 0);
    for (int i = 1; i <= kOverchargeMost; ++i) CHECK(*overcharge_text(i));
    CHECK(!*overcharge_text(0) && !*overcharge_text(kOverchargeMost + 1));
}

void loot() {
    Profile profile;
    Run run({}, 11, profile);
    run.next_planet(known());
    Dice dice(4);
    for (int i = 0; i < 3000; ++i) {
        const Tier tier = roll_tier(Site::Chest, run, dice);
        const Gear one = roll(tier, run, dice);
        CHECK(info(one).tier == tier && run.available(one));
        CHECK(run.available(roll_gadget(run, dice)));
    }
    CHECK(!run.available(Gear::Ryno) && run.available(Gear::Rounds));
    profile.done.insert("victory");
    CHECK(Run({}, 11, profile).available(Gear::Ryno));
    // A daily one is the same for everybody.
    Setup daily;
    daily.seeded = Setup::Seed::Daily;
    CHECK(Run(daily, 11, {}).available(Gear::Ryno));
    for (int i = 0; i < 300; ++i) {
        const std::vector<Offer> three = roll_weapons({{39, 2}, {47, 8}}, 3, run, dice);
        CHECK(three.size() == 3);
        for (const Offer& each : three) CHECK(find_weapon(each.item) && (each.item != 39 || (each.level == 3 && !each.fresh)) && each.item != 47);
        CHECK(three[0].item != three[1].item && three[1].item != three[2].item && three[0].item != three[2].item);
    }
    Setup brawler;
    brawler.kit = Kit::Brawler;
    Run fists(brawler, 3, {});
    fists.next_planet(known());
    const std::vector<Site> all = fists.sites();
    CHECK(std::find(all.begin(), all.end(), Site::WeaponCrate) == all.end());
    for (int i = 0; i < 60; ++i) {
        CHECK(!roll_bosses(run, 2, dice).empty());
        run.next_planet(known());
        CHECK(!run.deck.empty() && !run.sites().empty());
        if (run.stage % kPlanetsToWin == 0) CHECK(roll_bosses(run, 1, dice)[0].oclass == bosses().back().oclass);
    }
}

void record() {
    Profile profile;
    CHECK(profile.has(Kit::Cadet) && !profile.has(Kit::Ranger) && !profile.has(Gear::Ryno) && profile.has(Gear::Rounds) && !profile.has(Gadget::AirStrike) && profile.has(Gadget::Flask));
    Setup setup;
    setup.difficulty = Difficulty::Hard;
    Run run(setup, 99, profile);
    run.next_planet(known());
    run.kills = 200;
    run.won = true;
    Moment moment;
    moment.cleared = true;
    const std::vector<const Unlock*> now = check(run, moment, profile);
    CHECK(now.size() == 5);      // first, exterminator, old school, in a hurry, victory
    CHECK(check(run, moment, profile).empty());
    for (int i = 0; i < 20; ++i) finish(run, "2026-12-30", "", profile);
    CHECK(profile.runs == 20 && profile.last.size() == 12 && profile.wins[2] == 20 && profile.overcharge == 1);
    profile.found = {"rounds", "flask"};
    profile.setup.kit = Kit::Ranger;
    profile.setup.seeded = Setup::Seed::Fixed;
    profile.setup.seed = 77;
    const std::string text = profile_text(profile);
    const Profile again = read_profile(text);
    CHECK(profile_text(again) == text);
    CHECK(again.setup.kit == Kit::Ranger && again.setup.seed == 77 && again.done == profile.done);
    for (const char* wrong : {"", "[]", "{}", "{\"warfare\":1}"}) {
        bool thrown = false;
        try {
            read_profile(wrong);
        } catch (const std::runtime_error&) {
            thrown = true;
        }
        CHECK(thrown);
    }
    // One that was written by hand does no harm.
    const Profile odd = read_profile(R"({"roguelike":1,"wins":[1,"x",-4],"overcharge":99,"setup":{"kit":"nobody","overcharge":50,"difficulty":9,"seed":"?"},"last":[1,{"seed":5}]})");
    CHECK(odd.overcharge == kOverchargeMost && odd.setup.kit == Kit::Cadet && odd.wins[2] == 0 && odd.last.size() == 1);
    CHECK(clock_text(65) == "01:05" && clock_text(3725) == "1:02:05");
}

// A floor with a wall across it, a door in that, a step too high and a hole.
void surveys() {
    using annihilation::Vec;
    const auto floor = [](const Vec& at, float up, float down) -> std::optional<Vec> {
        float z = 0;
        if (std::fabs(at.x) > 60 || std::fabs(at.y) > 40) return std::nullopt;
        if (at.x > 40) z = 9;                                        // nobody gets up there
        if (at.x < -30 && at.x > -45) return std::nullopt;           // nor over that
        if (z > at.z + up || z < at.z - down) return std::nullopt;
        return Vec{at.x, at.y, z};
    };
    const auto clear = [](const Vec& a, const Vec& b) { return !((a.x < 10.5f) != (b.x < 10.5f) && std::fabs(a.y) > 4); };
    sandbox::Survey survey;
    survey.start({0, 0, 1}, floor);
    int ticks = 0;
    while (survey.tick(floor, clear) && ticks < 1000) ++ticks;
    CHECK(survey.places().size() > 400);
    bool beyond = false, wrong = false;
    for (const auto& each : survey.places()) {
        beyond = beyond || each.at.x > 20;
        wrong = wrong || each.at.x > 41 || each.at.x < -31;
    }
    CHECK(beyond && !wrong);
    Dice dice(5);
    const auto any = [](const Vec&) { return true; };
    std::vector<Vec> taken;
    for (int i = 0; i < 12; ++i)
        if (const auto at = survey.pick(dice, 0.1f, 1.0f, 9.0f, taken, any)) taken.push_back(*at);
    CHECK(taken.size() == 12);
    for (std::size_t i = 0; i < taken.size(); ++i)
        for (std::size_t k = 0; k < i; ++k) CHECK(length(taken[i] - taken[k]) >= 9.0f);
    CHECK(!survey.pick(dice, 0, 1, 0, {}, [](const Vec&) { return false; }));
}

// Minutes of play, with a player who hits as often as people do and opens what they can pay for.
void plays(Difficulty difficulty, bool loud) {
    Setup setup;
    setup.difficulty = difficulty;
    Run run(setup, 2024, {});
    Dice dice(9);
    double bolts = 0;
    int weapon = 1;
    for (int planet = 0; planet < 7; ++planet) {
        run.next_planet(known());
        Director director;
        director.begin(run);
        struct One {
            Foe foe;
            Elite elite;
            float health, most;
            int age;
        };
        std::vector<One> alive;
        std::vector<Site> sites = run.sites();
        std::size_t next = 0;
        double lost = 0, crowd = 0;
        const int before = run.kills;
        for (int second = 0; second < 270; ++second) {
            run.tick(1);
            if (const auto send = director.tick(run, 1, static_cast<int>(alive.size()), second > 190, dice))
                for (int i = 0; i < send->count; ++i) {
                    const float most = run.health_of(send->foe, send->elite);
                    alive.push_back({send->foe, send->elite, most, most, 0});
                }
            for (One& one : alive) ++one.age;
            // Three shots a second, half of which hit, at those that have come near; a third of the time on the way.
            for (int shot = 0; shot < 3 && second % 12 < 8; ++shot) {
                if (alive.empty() || alive.front().age < 5 || !dice.chance(0.55f)) continue;
                One& one = alive.front();
                one.health -= run.strike(3.0f * weapon_growth(weapon), {one.health, one.most, 12, one.elite != Elite::None}, dice).damage;
                if (one.health > 0) continue;
                bolts += run.killed(one.foe, one.elite, dice).bolts;
                alive.erase(alive.begin());
            }
            for (const One& one : alive)
                if (one.age > 5 && dice.chance(0.06f)) lost += static_cast<double>(run.hurt(run.damage_of(one.foe, one.elite), dice));
            crowd += static_cast<double>(alive.size());
            while (next < sites.size() && run.price(sites[next]) <= bolts && second > static_cast<int>(next + 1) * 14) {
                const Site site = sites[next++];
                bolts -= run.price(site);
                if (site == Site::WeaponCrate) weapon = std::min(8, weapon + 1);
                else run.add(roll(roll_tier(site, run, dice), run, dice));
            }
        }
        const Stats stats = run.stats();
        if (loud)
            std::printf("  %s %d: coeff %.2f level %d hero %d, %d kills, %.1f there, items %d, weapon %d, hurt %.0f of %d, bolts left %.0f, chest %d, boss %.0f, dps %.0f\n", difficulty_name(difficulty), run.stage, run.coeff(), run.enemy_level(),
                        run.hero_level, run.kills - before, crowd / 270, run.items(), weapon, lost, stats.health, bolts, run.price(Site::Chest), static_cast<double>(run.health_of(bosses()[0], Elite::None)), static_cast<double>(3.0f * weapon_growth(weapon) * stats.damage * 1.65f));
        CHECK(run.kills - before > 15);
        weapon = std::min(5, std::max(weapon, 1 + run.stage));
    }
    CHECK(run.items() > 12);
}

}  // namespace

int main(int count, char**) {
    seeds();
    texts();
    adds_up();
    harder();
    loot();
    record();
    surveys();
    for (const Difficulty each : {Difficulty::Easy, Difficulty::Normal, Difficulty::Hard}) plays(each, count > 1);
    return result("rogue_test");
}
