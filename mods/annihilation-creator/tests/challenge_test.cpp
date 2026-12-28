// The challenge model: its JSON read, written and refused, its limits, and the catalogue behind it.
#include "challenge.hpp"

#include <algorithm>
#include <cfenv>
#include <chrono>
#include <set>

#include "catalogue.hpp"
#include "check.hpp"
#include "marks.hpp"
#include "residents.hpp"

using namespace annihilation;

namespace {

// What parse_challenge says is wrong with `text`, "" for nothing.
std::string complaint(const std::string& text) {
    try {
        parse_challenge(text);
        return "";
    } catch (const ChallengeError& error) {
        return error.what();
    }
}

bool mentions(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

std::string file(const std::string& rounds, const std::string& more = "") {
    return R"({"format": "openrac-annihilation-challenge", "version": 1, "name": "Test", )" + more + R"("rounds": )" +
           rounds + "}";
}

void the_catalogue() {
    std::set<int> seen;
    for (const Enemy& enemy : enemies()) {
        CHECK(seen.insert(enemy.oclass).second);
        CHECK(has_class(enemy.oclass, enemy.level));
        if (!has_class(enemy.oclass, enemy.level)) std::cerr << "  " << class_name(enemy.oclass) << "\n";
        const std::string kind = class_kind(enemy.oclass);
        CHECK(kind == "Enemy" || kind == "Boss" || kind == "Character");
        // Each look is a class of some level, with a name of its own, and is not listed as a moby.
        std::set<std::string> names;
        for (const Look& look : looks_of(enemy.oclass)) {
            CHECK(!levels_with(look.oclass).empty() && names.insert(look.name).second);
            CHECK(has_class(look.oclass, look_level(look.oclass, enemy.level)));
            CHECK((look.oclass == look.base) == (std::string(class_kind(look.oclass)) != "Look"));
        }
    }
    for (const Ally& ally : allies()) CHECK(has_class(ally.oclass, ally.level) && find_ally(ally.oclass));
    for (const Enemy& enemy : enemies()) CHECK(fights_beside(enemy.oclass) != enemy.boss && sides_with_nobody(enemy.oclass) == enemy.boss);
    CHECK(find_look(0x16BD, 0x1ED8) && !find_look(0x16BD, 0x1F04) && looks_of(0x1619).empty());
    CHECK(look_level(0x1BA0, 4) == 4 && look_level(0x1ED8, 4) == 12);
    CHECK(class_name(0x16BD) == "One-Eyed Tyhrranoid");
    CHECK(class_name(0x01F4) == "Wooden Crate");
    CHECK(class_name(0x3FFF) == "Moby 3FFF");
    CHECK(levels_with(0x3FFF).empty());
    CHECK(!has_class(0x16BD, 0) && !has_class(0x16BD, 99) && !has_class(0x16BD, 7));
    for (int level : campaign_levels()) {
        CHECK(*level_name(level) != 0);
    }
    // Florana's boss runs its level's story.
    CHECK(is_story(0x16CB) && !has_class(0x16CB, 2) && levels_with(0x16CB).empty() && !is_story(0x16BD));
    // Everything to choose from: each once, enemies first, no looks and none of those that cannot come.
    CHECK(std::set<int>(classes().begin(), classes().end()).size() == classes().size() && classes().size() > 900);
    CHECK(std::string(class_kind(classes().front())) == "Enemy" && class_kinds().front() == "Enemy");
    // Qwark's own, and one that other levels have as well.
    CHECK(std::find(classes().begin(), classes().end(), 0x1644) == classes().end() && is_comic(levels_with(0x1644).front()));
    for (int oclass : classes()) CHECK(!is_comic(levels_with(oclass).front()));
    for (int oclass : classes()) CHECK(!levels_with(oclass).empty() && std::string(class_kind(oclass)) != "Look");
    CHECK(find_native(0x19D2, 7) && !find_native(0x19D2, 4) && !find_native(0x16BD, 7));
}

// A file made to be slow or long is refused at once.
void hostile_files() {
    const auto refused = [](const std::string& text) {
        try {
            parse_challenge(text);
        } catch (const ChallengeError&) {
            return true;
        }
        return false;
    };
    std::string values = "[0", keys = "{\"k\":0";
    for (int i = 0; i < 200000; ++i) values += ",0";
    for (int i = 0; i < 40000; ++i) keys += ",\"" + std::to_string(i) + "\":0";
    const auto start = std::chrono::steady_clock::now();
    CHECK(refused(values + "]") && refused(keys + "}"));
    CHECK(refused(std::string(kChallengeBytes + 1, ' ')));
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(2));
}

void written_and_read_back() {
    for (Challenge challenge : examples()) {
        CHECK(problem(challenge).empty());
        if (challenge.course) {
            const Challenge again = parse_challenge(format_challenge(challenge));
            CHECK(again.course && again.course->pieces == challenge.course->pieces && again.course->placed == challenge.course->placed);
            continue;
        }
        challenge.rules.time_limit = 90;
        challenge.rules.hero = Hero::GiantClank;
        challenge.rules.weapon = 71;
        challenge.rules.turret = TurretMode::Always;
        challenge.rounds[0].groups[0].scale = 1.35f;
        challenge.rounds[0].groups[0].required = false;
        challenge.rounds[0].groups[0].health = 77;
        challenge.rounds[0].groups[0].damage = 2.5f;
        Group ally;
        ally.oclass = 0x1A92;
        ally.count = 2;
        ally.required = false;
        ally.health = 90;
        ally.damage = 0.0f;
        challenge.rounds[1].allies = {ally};
        challenge.rounds[0].groups[0].look = looks_of(challenge.rounds[0].groups[0].oclass).empty()
                                                 ? 0 : looks_of(challenge.rounds[0].groups[0].oclass).back().oclass;
        challenge.description = "Quotes \" and \\ and \xC3\xA9";
        const std::string text = format_challenge(challenge);
        const Challenge again = parse_challenge(text);
        CHECK(format_challenge(again) == text);
        CHECK(again.name == challenge.name && again.description == challenge.description);
        CHECK(again.rounds.size() == challenge.rounds.size());
        CHECK(again.rules.weapon == 71 && again.rules.turret == TurretMode::Always && again.rules.hero == Hero::GiantClank);
        CHECK(again.rounds[1].allies.size() == 1 && again.rounds[1].allies[0].count == 2 && again.rounds[0].allies.size() == challenge.rounds[0].allies.size());
        CHECK(!again.rounds[1].allies[0].required);
        CHECK(again.rounds[0].groups[0].health == 77 && again.rounds[1].allies[0].health == 90 && again.rounds[1].groups[0].health == 0);
        CHECK(again.rounds[0].groups[0].damage == 2.5f && again.rounds[1].allies[0].damage == 0.0f && again.rounds[1].groups[0].damage == 1.0f);
        CHECK(again.rounds[0].groups[0].look == challenge.rounds[0].groups[0].look);
        CHECK(again.rounds[0].groups[0].scale == 1.35f && !again.rounds[0].groups[0].required);
    }
}

void the_music() {
    CHECK(parse_challenge(file("[]")).rules.music == Music{});
    CHECK(format_challenge(new_challenge()).find("music") == std::string::npos);
    for (int i = 0; i <= static_cast<int>(tunes().size()); ++i) {
        const Music music = music_at(i);
        CHECK(music_index(music) == i && !music_name(music).empty());
        CHECK((find_tune(music) == nullptr) == (i == 0));
        Challenge challenge = new_challenge();
        challenge.rules.music = music;
        CHECK(parse_challenge(format_challenge(challenge)).rules.music == music);
    }
    CHECK(music_name({0, 1}) == "The arena's own" && music_name({4, 2}) == "Marcadia, interior" && music_name({4, 4}) == "No music" && music_name({4, 1}) == "Marcadia" && music_name({6, 1}) == "Phoenix Assault");
    std::vector<std::string> names = music_names();
    std::sort(names.begin(), names.end());
    CHECK(std::adjacent_find(names.begin(), names.end()) == names.end());
    CHECK(mentions(complaint(file("[]", R"("rules": {"music": {"planet": 4, "track": 9}}, )")), "rules.music: is not on the disc"));
    CHECK(mentions(complaint(file("[]", R"("rules": {"music": {"planet": 15}}, )")), "rules.music"));
    CHECK(mentions(complaint(file("[]", R"("rules": {"music": {"track": 1}}, )")), "rules.music.planet: is missing"));
    CHECK(mentions(complaint(file("[]", R"("rules": {"music": "Marcadia"}, )")), "rules.music"));
}

void the_hero() {
    CHECK(parse_challenge(file("[]")).rules.hero == Hero::Ratchet);
    CHECK(parse_challenge(file("[]", R"("rules": {"hero": "clank"}, )")).rules.hero == Hero::Clank);
    CHECK(mentions(complaint(file("[]", R"("rules": {"hero": "qwark"}, )")), "\"ratchet\", \"clank\", \"giant clank\", \"none\""));
    // What only Ratchet can do is kept in the file, and does not hold.
    Rules rules;
    rules.weapon = 71;
    rules.weapon_roulette = true;
    rules.turret = TurretMode::Always;
    rules.time_limit = 90;
    CHECK(rules_in_force(rules).weapon == 71 && rules_in_force(rules).turret == TurretMode::Always);
    rules.hero = Hero::Clank;
    const Rules held = rules_in_force(rules);
    CHECK(held.weapon == -1 && !held.weapon_roulette && held.turret == TurretMode::Never && held.time_limit == 90);
}

void nobody_to_play_as() {
    const auto watched = [](const char* round) { return parse_challenge(file(round, R"("rules": {"hero": "none", "no_damage": true, "health_drain": true, "time_limit": 90}, )")); };
    const Challenge fight = watched(R"([{"enemies": [{"class": "16BD", "count": 3}], "allies": [{"class": "1A92", "count": 2}]}])");
    CHECK(fight.rules.hero == Hero::None && problem(fight).empty());
    CHECK(parse_challenge(format_challenge(fight)).rules.hero == Hero::None);
    const Rules held = rules_in_force(fight.rules);
    CHECK(!held.no_damage && !held.health_drain && held.turret == TurretMode::Never && held.time_limit == 90);
    // Somebody has to fight, which a bystander does not.
    CHECK(mentions(problem(watched(R"([{"enemies": [{"class": "16BD", "count": 3}]}])")), "needs an ally who fights"));
    CHECK(mentions(problem(watched(R"([{"enemies": [{"class": "16BD", "count": 3}], "allies": [{"class": "1D75", "level": 26, "count": 1}]}])")), "needs an ally who fights"));
    CHECK(mentions(problem(watched(R"([{"enemies": [{"class": "16BD", "count": 3}], "allies": [{"class": "1B29", "count": 1}]}])")), "needs an ally who fights"));
    // The arena's fighters come, its bosses do not.
    CHECK(problem(watched(R"([{"enemies": [{"class": "19D2", "count": 3}], "allies": [{"class": "19BE", "count": 2}]}])")).empty());
    CHECK(mentions(problem(watched(R"([{"enemies": [{"class": "1A18", "count": 1}], "allies": [{"class": "1A92", "count": 2}]}])")), "only fights a hero"));
}

void the_short_form() {
    // Only a class and a count are needed: the rest has its usual value.
    const Challenge read = parse_challenge(file(R"([{"enemies": [{"class": "0x16bd", "count": 3}, {"class": 500, "count": 1}]}])"));
    CHECK(read.rounds[0].groups[0].oclass == 0x16BD && read.rounds[0].groups[0].level == 4);
    CHECK(read.rounds[0].groups[0].required && read.rounds[0].groups[0].look == 0);
    const Challenge tiger = parse_challenge(file(R"([{"enemies": [{"class": "16BD", "count": 1, "look": "Tiger"}]}])"));
    CHECK(tiger.rounds[0].groups[0].look == 0x1ED8 && group_name(tiger.rounds[0].groups[0]) == "Tiger One-Eyed Tyhrranoid");
    // Each level's have their own health, and one given that is as good as none given.
    CHECK(default_health(0x1625, 5) == 16 && default_health(0x1625, 14) == 115 && default_health(0x16BD, 4) == 1);
    CHECK(default_health(0x1F4, 4) == 0 && default_health(0x1A92, 4) == default_health(0x1A92, 4, true) && default_health(0x1B29, 4, true) == 0);
    const Challenge tough = parse_challenge(file(R"([{"enemies": [{"class": "1625", "count": 1, "health": 200},
        {"class": "1625", "count": 1, "health": 16}, {"class": "1625", "count": 1, "health": "Default"}]}])"));
    CHECK(tough.rounds[0].groups[0].health == 200 && tough.rounds[0].groups[1].health == 0 && tough.rounds[0].groups[2].health == 0);
    // A crate is nobody to defeat unless the file says so.
    CHECK(read.rounds[0].groups[1].oclass == 0x1F4 && !read.rounds[0].groups[1].required);
    CHECK(read.rules.weapon == -1 && read.rules.max_alive == 12);
}

void refused() {
    CHECK(mentions(complaint(""), "line 1"));
    CHECK(mentions(complaint("{}"), "not an Annihilation Nation challenge"));
    CHECK(mentions(complaint("[]"), "must be an object"));
    CHECK(mentions(complaint(R"({"format": "openrac-annihilation-challenge", "version": 4, "name": "a", "rounds": []})"), "newer"));
    CHECK(mentions(complaint(file("{}")), "rounds: must be a list"));
    CHECK(mentions(complaint(file("[{}]")), "rounds[0].enemies: is missing"));
    CHECK(mentions(complaint(file("[]", R"("colour": 1, )")), "colour: is not known"));
    const auto enemy = [](const std::string& members) { return file(R"([{"enemies": [{)" + members + "}]}]"); };
    CHECK(mentions(complaint(enemy(R"("count": 1)")), "class: is missing"));
    CHECK(mentions(complaint(enemy(R"("class": "16BD")")), "count: is missing"));
    CHECK(mentions(complaint(enemy(R"("class": "16BX", "count": 1)")), "must be a moby class"));
    CHECK(mentions(complaint(enemy(R"("class": "", "count": 1)")), "must be a moby class"));
    CHECK(mentions(complaint(enemy(R"("class": "0x", "count": 1)")), "must be a moby class"));
    CHECK(mentions(complaint(enemy(R"("class": -4, "count": 1)")), "must be a moby class"));
    CHECK(mentions(complaint(enemy(R"("class": "3FFF", "count": 1)")), "no level"));
    CHECK(mentions(complaint(enemy(R"("class": "16BD", "level": 7, "count": 1)")), "has no One-Eyed"));
    CHECK(mentions(complaint(enemy(R"("class": "16BD", "count": 0)")), "from 1 to 40"));
    CHECK(mentions(complaint(enemy(R"("class": "16BD", "count": 1.5)")), "from 1 to 40"));
    CHECK(mentions(complaint(enemy(R"("class": "16BD", "count": 1e99)")), "from 1 to 40"));
    CHECK(mentions(complaint(enemy(R"("class": "16BD", "count": 1, "scale": 9)")), "0.25 to 4"));
    CHECK(mentions(complaint(enemy(R"("class": "16BD", "count": 1, "health": 0)")), "1 to 30000"));
    CHECK(mentions(complaint(enemy(R"("class": "16BD", "count": 1, "damage": 21)")), "0 to 20"));
    CHECK(mentions(complaint(enemy(R"("class": "16BD", "count": 1, "damage": -1)")), "0 to 20"));
    CHECK(mentions(complaint(enemy(R"("class": "1F4", "count": 1, "health": 5)")), "cannot be set for a"));
    CHECK(mentions(complaint(enemy(R"("class": "16BD", "count": 1, "look": "Dark robot")")), "\"Default\", \"Organic\", \"Tiger\", \"Robot\""));
    CHECK(mentions(complaint(enemy(R"("class": "1619", "count": 1, "look": 3)")), "one of \"Default\" for a Ninjabot"));
    const auto ally = [](const std::string& members) { return file(R"([{"enemies": [], "allies": [{"class": "1A92", )" + members + "}]}]"); };
    CHECK(mentions(complaint(ally(R"("count": 21)")), "rounds[0].allies[0].count: must be a whole number from 1 to 20"));
    CHECK(mentions(complaint(ally(R"("count": 1, "required": true)")), "required: is not known"));
    // An enemy can be an ally, a boss cannot.
    const auto friendly = [](const char* oclass) {
        return file(std::string(R"([{"enemies": [], "allies": [{"count": 1, "class": ")") + oclass + "\"}]}]");
    };
    CHECK(parse_challenge(friendly("18A2")).rounds[0].allies[0].oclass == 0x18A2);
    CHECK(mentions(complaint(friendly("1A18")), "nobody's ally") && mentions(complaint(friendly("1A13")), "nobody's ally"));
    CHECK(mentions(complaint(file("[]", R"("rules": {"weapon": "Banana"}, )")), "rules.weapon"));
    CHECK(mentions(complaint(file("[]", R"("rules": {"turret": true}, )")), "\"rounds\", \"always\", \"never\""));
    CHECK(mentions(complaint(file("[]", R"("author": "a\nb", )")), "control character"));
    CHECK(mentions(complaint(file("[]", R"("author": ")" + std::string(99, 'a') + R"(", )")), "longer"));
    std::string many = "[";
    for (int i = 0; i <= kRoundsMax; ++i) many += std::string(i ? "," : "") + R"({"enemies": []})";
    CHECK(mentions(complaint(file(many + "]")), "more than 100"));
}

void what_can_be_played() {
    Challenge challenge = new_challenge();
    CHECK(problem(challenge).empty());
    challenge.rounds.push_back(Round{});
    CHECK(mentions(problem(challenge), "Round 2 has nothing"));
    Group scenery;
    scenery.oclass = 0x1F4;
    scenery.required = false;
    challenge.rounds[1].groups = {scenery};
    CHECK(mentions(problem(challenge), "nothing to defeat"));
    challenge.rounds.clear();
    CHECK(mentions(problem(challenge), "no rounds"));

    // The arena's own come from pools of a few.
    Round round;
    Group bash;
    bash.oclass = 0x19BE;
    bash.level = 7;
    bash.count = 5;
    round.groups = {bash};
    challenge.rounds = {round};
    CHECK(native_room(challenge.rounds[0], challenge.rounds[0].groups[0]) == 4);
    CHECK(mentions(problem(challenge), "more of Bashbot than"));
    challenge.rounds[0].groups[0].count = 4;
    CHECK(problem(challenge).empty());
    challenge.rounds[0].groups.push_back(bash);
    CHECK(native_room(challenge.rounds[0], challenge.rounds[0].groups[1]) == 0);
    Group scorpio = bash, twins = bash;
    scorpio.oclass = 0x1A18;
    twins.oclass = 0x1A1C;
    scorpio.count = twins.count = 1;
    scorpio.required = false;  // the arena waits for it all the same
    challenge.rounds[0].groups = {scorpio};
    CHECK(problem(challenge).empty());
    challenge.rounds[0].groups = {scorpio, twins};
    CHECK(mentions(problem(challenge), "two of the arena's bosses"));
}

void the_obstacles() {
    Challenge challenge = new_challenge();
    challenge.rounds.push_back(challenge.rounds[0]);
    challenge.rounds[0].obstacles = {kCentreTurret, true, false};
    challenge.rounds[1].obstacles = {1, false, true};
    const auto last = [](int below) { return below - 1; };
    CHECK(obstacles_for(challenge, 1, last) == challenge.rounds[1].obstacles);
    challenge.rules.obstacles = ObstacleMode::Fixed;
    CHECK(obstacles_for(challenge, 1, last) == challenge.rounds[0].obstacles);
    challenge.rules.turret = TurretMode::Never;
    CHECK((obstacles_for(challenge, 1, last) == Obstacles{0, true, false}));
    challenge.rules.obstacles = ObstacleMode::Shuffle;
    CHECK((obstacles_for(challenge, 1, last) == Obstacles{0, true, true}));
    challenge.rules.obstacles = ObstacleMode::Off;
    CHECK((obstacles_for(challenge, 0, last) == Obstacles{}));
    challenge.rules.turret = TurretMode::Always;
    CHECK((obstacles_for(challenge, 0, last) == Obstacles{kCentreTurret, false, false}));
}

std::string course_file(const std::string& course) {
    return R"({"format": "openrac-annihilation-challenge", "version": 2, "name": "Test", "course": {"start": {"at": [0, 0, 0]}, "finish": {"at": [0, 40, 0]}, )" +
           course + "}}";
}

void on_a_planet() {
    // It needs no floor of its own, and goes as far as the planet does.
    const Challenge read = parse_challenge(course_file(R"("planet": 4, "pieces": [{"piece": "floor", "at": [0, 900, 0]}])"));
    CHECK(read.course->planet == 4 && read.course->pieces[0].spot.at[1] == 900);
    CHECK(parse_challenge(format_challenge(read)).course->planet == 4);
    Challenge bare = read;
    bare.course->pieces.clear();
    CHECK(problem(bare).empty());
    bare.course->planet = 0;
    CHECK(mentions(problem(bare), "floor"));
    CHECK(format_challenge(bare).find("planet") == std::string::npos);
    CHECK(mentions(complaint(course_file(R"("planet": 99)")), "course.planet"));
    for (const int planet : course_planets()) CHECK(*place_name(planet) != 0);

    // What lives there: the nearest first, no farther than it is looked for, and nobody twice.
    std::vector<Resident> all;
    for (int i = 0; i < 30; ++i) all.push_back({0x16BD, {static_cast<float>(i * 3), 0, 1}, 90, 1});
    all.push_back({0x1F4, {5, 5, 0}, 0, 1});
    Course course = *read.course;
    const std::vector<Thing> some = residents_near(all, course, {}, ResidentSort::Enemy);
    CHECK(static_cast<int>(some.size()) == residents_at_once(ResidentSort::Enemy));
    for (std::size_t i = 0; i < some.size(); ++i) CHECK(some[i].placed.spot.at[0] == static_cast<float>(i * 3) && !some[i].placed.group.required);
    for (const Thing& each : some) course.placed.push_back(each.placed);
    const std::vector<Thing> more = residents_near(all, course, {}, ResidentSort::Enemy);
    CHECK(more.size() == 10 && more[0].placed.spot.at[0] == 30 && more.back().placed.spot.at[0] == 57);
    for (const Thing& each : more) course.placed.push_back(each.placed);
    CHECK(residents_near(all, course, {}, ResidentSort::Enemy).empty());
    const std::vector<Thing> crates = residents_near(all, course, {}, ResidentSort::Crate);
    CHECK(crates.size() == 1 && crates[0].what == Thing::What::Piece && crates[0].piece.kind == PieceKind::WoodenCrate);
    CHECK(residents_near(all, course, {}, ResidentSort::Object).empty());
}

// A course that goes to a planet has those who live there on it, and they stay behind when it goes on.
void who_lives_there() {
    std::vector<Resident> here, there;
    for (int i = 0; i < 40; ++i) here.push_back({0x16BD, {static_cast<float>(i * 5), 0, 0}, 0, 0, 0, 1});
    for (int i = 0; i < 6; ++i) here.push_back({0x16BD, {900, static_cast<float>(i * 4), 100}, 0, 0, 0, 1});
    here.push_back({0x1C08, {300, 0, 40}, 0, 0, 0, 1});
    here.push_back({0x1A90, {10, 10, 0}, 0, 0, 0, 1});
    here.push_back({0x1F4, {5, 5, 0}, 0, 0, 0, 1});
    there.push_back({0x1625, {50, 50, 3}, 0, 0, 0, 1});
    // Those in a row over nothing are spares; one that flies is at home there.
    find_spares(here, 4, [](const Vec& at) { return at.x < 250 ? std::vector<float>{0.0f} : std::vector<float>{}; });
    CHECK(std::count_if(here.begin(), here.end(), [](const Resident& each) { return each.spare; }) == 6 && here[40].spare && !here[46].spare);
    const auto of = [&](int planet) -> const std::vector<Resident>& { return planet == 4 ? here : there; };

    Challenge challenge = new_course_challenge();
    Course& course = *challenge.course;
    go_to(course, 4, of);
    CHECK(course.planet == 4 && course.placed.size() == 41 && course.pieces.size() == 1 && course.pieces[0].kind == PieceKind::WoodenCrate);
    CHECK(std::none_of(course.placed.begin(), course.placed.end(), [](const Placed& each) { return each.teleports || each.group.required; }));
    CHECK(course.finish.at[0] == 80 && problem(challenge).empty());
    // What was changed stays, and so does what was put there.
    challenge = parse_challenge(format_challenge(challenge));
    Course& read = *challenge.course;
    read.placed[3].group.health = 5;
    Piece mine;
    mine.spot.at[1] = 20;
    read.pieces.push_back(mine);
    go_to(read, 5, of);
    CHECK(read.placed.size() == 2 && read.placed[0].group.health == 5 && read.placed[1].group.oclass == 0x1625);
    CHECK(read.pieces.size() == 1 && read.pieces[0] == mine && read.finish.at[0] == 50);
    // The canyon needs a floor.
    Course back = new_course();
    go_to(back, 5, of);
    go_to(back, 0, of);
    CHECK(back.planet == 0 && back.pieces == new_course().pieces && back.placed.empty() && back.finish == new_course().finish);
}

void those_who_teleport_in() {
    Challenge challenge = parse_challenge(course_file(R"("pieces": [{"piece": "floor", "at": [0, 8, 0]}], "enemies": [{"class": "16BD", "at": [0, 8, 0], "teleports": true}, {"class": "16BD", "at": [0, 8, 0]}])"));
    std::vector<Placed>& placed = challenge.course->placed;
    CHECK(placed[0].teleports && !placed[1].teleports);
    CHECK(parse_challenge(format_challenge(challenge)).course->placed == placed);
    // The game has only so many at once, but a course may have more of either.
    const Placed later = placed[0], waits = placed[1];
    placed.assign(static_cast<std::size_t>(kPlacedAtOnce), waits);
    CHECK(problem(challenge).empty());
    placed.push_back(waits);
    CHECK(problem(challenge).empty());
    placed.back() = later;
    placed.resize(static_cast<std::size_t>(kPlacedMax), later);
    CHECK(problem(challenge).empty());
    CHECK(parse_challenge(format_challenge(challenge)).course->placed.size() == static_cast<std::size_t>(kPlacedMax));
    placed.push_back(later);
    CHECK(mentions(complaint(format_challenge(challenge)), "more than 250"));
}

void what_there_is_to_do() {
    Challenge challenge = parse_challenge(course_file(R"("pieces": [{"piece": "floor", "at": [0, 8, 0]}], "objectives": [
        {"goal": "reach", "at": [0, 8, 0], "within": 9}, {"goal": "defeat", "at": [0, 8, 0], "order": "Clear the bridge"}, {"goal": "hold", "at": [0, 8, 0], "seconds": 45}],
        "enemies": [{"class": "16BD", "at": [0, 8, 0], "objective": 2, "times": 3, "required": true}, {"class": "16BD", "at": [0, 8, 0], "objective": 3, "times": 0}])"));
    const Course& course = *challenge.course;
    CHECK(course.objectives.size() == 3 && course.objectives[0].within == 9 && course.objectives[2].seconds == 45);
    CHECK(order_of(course.objectives[0]) == "Reach the target" && order_of(course.objectives[1]) == "Clear the bridge");
    CHECK(course.placed[0].objective == 2 && course.placed[0].times == 3 && course.placed[0].counts() && !course.placed[1].counts());
    const std::string text = format_challenge(challenge);
    const Challenge again = parse_challenge(text);
    CHECK(again.course->objectives == course.objectives && again.course->placed == course.placed);
    CHECK(mentions(text, "\"version\": 3"));
    // No finish is needed, wherever it is.
    challenge.course->finish = challenge.course->start;
    CHECK(problem(challenge).empty());
    challenge.course->objectives.clear();
    CHECK(!problem(challenge).empty());
    CHECK(!complaint(course_file(R"("pieces": [], "objectives": [{"goal": "dance", "at": [0, 8, 0]}])")).empty());
    CHECK(!complaint(course_file(R"("pieces": [{"piece": "barricade", "level": 7, "at": [0, 8, 0]}])")).empty());
}

void the_courses() {
    Challenge challenge = new_course_challenge();
    CHECK(challenge.course && problem(challenge).empty() && challenge.rounds.empty());
    Course& course = *challenge.course;
    course.lives = 3;
    course.start.turn = 90;
    course.checkpoints.push_back({{1.5f, 12, 2}, 180});
    Piece piece;
    piece.kind = PieceKind::Object;
    CHECK((course.pieces.push_back(piece), !course_problem(course).empty()));
    course.pieces.back().oclass = 0x19CD;
    course.pieces.back().level = 3;
    course.pieces.back().scale = 1.5f;
    course.pieces.back().move[2] = -4;
    course.pieces.back().tilt = 117;
    course.pieces.back().lean = -20;
    Piece wall;
    wall.kind = PieceKind::Barricade;
    CHECK(piece_level(wall) == 4);
    wall.level = 18;
    CHECK(piece_level(wall) == 18);
    course.pieces.insert(course.pieces.begin(), wall);
    CHECK(course_problem(course).empty() && piece_name(course.pieces.back()) == class_name(0x19CD));
    Placed enemy, ally;
    enemy.group.oclass = 0x16BD;
    enemy.group.level = 4;
    enemy.group.count = 1;
    enemy.group.required = true;
    enemy.group.health = 50;
    enemy.notices = 12;
    enemy.roams = 0;
    enemy.spot = {{0, 20.5f, 0}, 270};
    ally.group.oclass = 0x1A92;
    ally.group.count = 1;
    ally.group.level = find_ally(0x1A92)->level;
    ally.group.required = false;
    ally.ally = true;
    course.placed = {enemy, ally};

    const std::string text = format_challenge(challenge);
    CHECK(mentions(text, "\"version\": 3") && !mentions(text, "\"rounds\": ["));
    // Without what is new, the version before reads it.
    Challenge plain = challenge;
    plain.course->pieces.erase(plain.course->pieces.begin());
    plain.course->pieces.back().tilt = plain.course->pieces.back().lean = 0;
    CHECK(mentions(format_challenge(plain), "\"version\": 2"));
    const Challenge read = parse_challenge(text);
    CHECK(read.course && format_challenge(read) == text);
    const Course& got = *read.course;
    CHECK(got.lives == 3 && got.start.turn == 90 && got.checkpoints.size() == 1 && got.checkpoints[0].at[0] == 1.5f);
    CHECK(got.pieces.size() == course.pieces.size() && got.pieces.back().oclass == 0x19CD && got.pieces.back().scale == 1.5f);
    CHECK(got.pieces.back().moving() && got.pieces.back().move[2] == -4);
    CHECK(got.placed.size() == 2 && got.placed[0].group.required && got.placed[0].group.health == 50 && got.placed[0].roams == 0);
    CHECK(got.placed[0].notices == 12 && got.placed[0].spot.at[1] == 20.5f && got.placed[1].ally && !got.placed[1].group.required);

    // What a death does: over again with objectives, on from there without, unless the course says it.
    CHECK(!got.starts_over() && !mentions(text, "starts_over"));
    challenge.course->all_over = true;
    CHECK(parse_challenge(format_challenge(challenge)).course->starts_over());
    CHECK(parse_challenge(course_file(R"("pieces": [], "objectives": [{"goal": "reach", "at": [0, 8, 0]}])")).course->starts_over());
    CHECK(!parse_challenge(course_file(R"("pieces": [], "starts_over": false, "objectives": [{"goal": "reach", "at": [0, 8, 0]}])")).course->starts_over());
    CHECK(mentions(complaint(course_file(R"("pieces": [], "starts_over": 1)")), "starts_over"));

    // A challenge of rounds is as it was, for those with the version before.
    CHECK(mentions(format_challenge(new_challenge()), "\"version\": 1"));

    CHECK(complaint(course_file(R"("pieces": [{"piece": "floor", "at": [0, 8, 0]}])")).empty());
    CHECK(mentions(complaint(course_file(R"("pieces": [{"piece": "carpet", "at": [0, 8, 0]}])")), "piece"));
    CHECK(mentions(complaint(course_file(R"("pieces": [{"piece": "floor", "at": [0, 900, 0]}])")), "at"));
    CHECK(mentions(complaint(course_file(R"("pieces": [{"piece": "floor"}])")), "at"));
    CHECK(mentions(complaint(course_file(R"("pieces": [{"piece": "floor", "at": [0, 8, 0], "holds": 1}])")), "holds"));
    CHECK(mentions(complaint(course_file(R"("pieces": [{"piece": "object", "at": [0, 8, 0], "class": "3FFF"}])")), "3FFF"));
    CHECK(mentions(complaint(course_file(R"("enemies": [{"class": "16BD", "at": [0, 8, 0], "notices": 500}])")), "notices"));
    CHECK(mentions(complaint(course_file(R"("enemies": [{"class": "16BD", "at": [0, 8, 0], "count": 4}])")), "count"));
    std::string many = R"({"piece": "floor", "at": [0, 8, 0]})";
    Challenge wide = new_course_challenge();
    wide.course->pieces.assign(static_cast<std::size_t>(kPiecesMax) / 2, Piece{PieceKind::Round, {{0, 8, 0}}});
    CHECK(problem(wide).empty());
    wide.course->pieces.push_back({PieceKind::Floor, {{0, 16, 0}}});
    CHECK(mentions(problem(wide), "counts as two"));
    for (int i = 0; i < kPiecesMax; ++i) many += R"(, {"piece": "floor", "at": [0, 8, 0]})";
    CHECK(!complaint(course_file("\"pieces\": [" + many + "]")).empty());
}

// The game rounds towards 0; its files do not show it.
void numbers_as_written() {
    Challenge challenge = new_course_challenge();
    challenge.course->pieces[0].spot.at[1] = 7.98f;
    challenge.course->pieces[1].spot.at[1] = 244.3f;
    std::fesetround(FE_TOWARDZERO);
    const std::string text = format_challenge(challenge);
    const Challenge back = parse_challenge(text);
    CHECK(std::fegetround() == FE_TOWARDZERO);
    std::fesetround(FE_TONEAREST);
    CHECK(mentions(text, "[0, 7.98, 0]"));
    CHECK(mentions(text, "[0, 244.3, 0]"));
    CHECK(back.course->pieces == challenge.course->pieces);
}

// Whom a dropship brings, how often and where.
void a_dropship() {
    Challenge challenge = new_challenge();
    Group ship;
    ship.oclass = 0x1A90;
    challenge.rounds[0].groups = {ship};
    // The usual ones are not told, so that the versions before read it.
    CHECK(mentions(format_challenge(challenge), "\"version\": 1") && !mentions(format_challenge(challenge), "crew"));
    CHECK(crew_one_by_one(ship).size() == 5 && heads_of(ship) == 16);
    challenge.rounds[0].groups[0].crew = crew_of(ship);
    CHECK(mentions(format_challenge(challenge), "\"version\": 1"));

    Group rangers;
    rangers.oclass = 0x1A92;
    rangers.count = 3;
    rangers.required = false;
    Group mecha;
    mecha.oclass = 0x18A2;
    mecha.health = 77;
    mecha.required = false;
    ship.crew = {rangers, mecha};
    ship.loads = 2;
    ship.leaves = true;
    // One of each kind in turn.
    const std::vector<Group> all = crew_one_by_one(ship);
    CHECK(all.size() == 4 && all[0].oclass == 0x1A92 && all[1].oclass == 0x18A2 && all[2].oclass == 0x1A92 && all[3].count == 1);
    CHECK(heads_of(ship) == 8);
    challenge.rounds[0].groups = {ship};
    const std::string text = format_challenge(challenge);
    CHECK(mentions(text, "\"version\": 3"));
    CHECK(parse_challenge(text).rounds[0].groups[0] == ship && format_challenge(parse_challenge(text)) == text);

    Challenge course = new_course_challenge();
    Placed placed;
    placed.group = ship;
    placed.stops = {{{1, 9, 0}, 0}, {{3, 12, 0}, 90}};
    course.course->placed = {placed};
    CHECK(!placed.waits());
    const Challenge back = parse_challenge(format_challenge(course));
    CHECK(back.course->placed.size() == 1 && back.course->placed[0] == placed);
    // One that comes some time after.
    Placed late;
    late.group.oclass = 0x18A2;
    late.group.required = false;
    late.teleports = true;
    course.course->placed = {late};
    CHECK(mentions(format_challenge(course), "\"version\": 2") && !mentions(format_challenge(course), "delay"));
    course.course->placed[0].group.delay = 7;
    CHECK(mentions(format_challenge(course), "\"version\": 3") && parse_challenge(format_challenge(course)).course->placed == course.course->placed);

    const auto brings = [](const std::string& crew) { return complaint(course_file(R"("enemies": [{"class": "1A90", "at": [0, 8, 0], "crew": [)" + crew + "]}]")); };
    CHECK(brings(R"({"class": "16BD", "count": 2})").empty() && brings("").empty());
    CHECK(mentions(brings(R"({"class": "1A90", "count": 2})"), "cannot come with"));
    CHECK(mentions(brings(R"({"class": "1A0A", "count": 1})"), "cannot come with"));
    CHECK(mentions(brings(R"({"class": "16BD", "count": 21})"), "count"));
    CHECK(mentions(brings(R"({"class": "16BD", "count": 15}, {"class": "16E4", "count": 6})"), "in all"));
    CHECK(mentions(brings(R"({"class": "16BD", "count": 1, "delay": 3})"), "delay"));
    CHECK(mentions(complaint(course_file(R"("enemies": [{"class": "16BD", "at": [0, 8, 0], "stops": []}])")), "stops"));
    CHECK(mentions(complaint(course_file(R"("enemies": [{"class": "16BD", "at": [0, 8, 0], "crew": []}])")), "crew"));
}

// One of the game's own missions goes about as its marks there say.
void those_of_a_mission() {
    const Challenge read = parse_challenge(course_file(R"("planet": 4, "enemies": [{"class": "18AD", "level": 4, "at": [0, 8, 0], "marks": [12, 7], "drops": [3]}, {"class": "16E5", "level": 4, "at": [0, 8, 0], "marks": [0], "freely": true}])"));
    const std::vector<Placed>& placed = read.course->placed;
    CHECK(placed.size() == 2 && placed[0].marks == (std::vector<int>{12, 7}) && placed[0].drops == std::vector<int>{3} && !placed[0].freely && placed[1].freely);
    CHECK(by_marks(placed[0], 4) && !by_marks(placed[0], 12) && !by_marks(placed[1], 4));
    CHECK(parse_challenge(format_challenge(read)).course->placed == placed);
    Course moved = *read.course;
    move_to(moved, 4);
    CHECK(moved.placed == placed);
    move_to(moved, 12);
    CHECK(moved.placed[0].marks.empty() && moved.placed[0].drops.empty() && !moved.placed[1].freely);
    const auto with = [](const std::string& more) { return complaint(course_file(R"("enemies": [{"class": "18AD", "at": [0, 8, 0], )" + more + "}]")); };
    CHECK(with(R"("marks": [])").empty() && mentions(with(R"("marks": 1)"), "marks") && mentions(with(R"("marks": [-1])"), "marks") && mentions(with(R"("marks": [1.5])"), "marks"));
    CHECK(mentions(with(R"("drops": [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11])"), "drops") && mentions(with(R"("freely": 1)"), "freely"));
}

}  // namespace

int main() {
    those_of_a_mission();
    a_dropship();
    what_there_is_to_do();
    numbers_as_written();
    the_catalogue();
    hostile_files();
    written_and_read_back();
    the_music();
    the_hero();
    nobody_to_play_as();
    the_short_form();
    refused();
    what_can_be_played();
    the_obstacles();
    the_courses();
    on_a_planet();
    who_lives_there();
    those_who_teleport_in();
    return result("challenge_test");
}
