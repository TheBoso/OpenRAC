// The Rangers' missions, from a level's data made up here: who comes with which objective, how often, and what
// is to be done. And the disc's packing of such data.
#include "missions.hpp"

#include <algorithm>
#include <cstring>

#include "check.hpp"
#include "disc.hpp"
#include "marks.hpp"
#include "residents.hpp"

using namespace annihilation;

namespace {

using Bytes = std::vector<std::uint8_t>;

void put(Bytes& to, std::size_t at, std::int32_t value) {
    if (to.size() < at + 4) to.resize(at + 4);
    std::memcpy(&to[at], &value, 4);
}

void put(Bytes& to, std::size_t at, float value) {
    std::int32_t bits;
    std::memcpy(&bits, &value, 4);
    put(to, at, bits);
}

void put(Bytes& to, std::size_t at, const Vec& value) {
    put(to, at, value.x);
    put(to, at + 4, value.y);
    put(to, at + 8, value.z);
}

// A level with what a mission is made of.
struct Made {
    Bytes mobys = Bytes(16), groups, vars, table, cuboids = Bytes(16), areas = Bytes(0x24), texts = Bytes(8), words;
    std::vector<std::vector<int>> lists;
    std::vector<std::string> said;
    int count = 0, blocks = 0, places = 0;

    // Its variables are -1 but for those given.
    int moby(int oclass, const Vec& at, std::vector<std::pair<int, std::int32_t>> own = {}) {
        const std::size_t to = 16 + static_cast<std::size_t>(count) * 0x88;
        mobys.resize(to + 0x88);
        put(mobys, to + 0x28, oclass);
        put(mobys, to + 0x40, at);
        put(mobys, to + 0x68, own.empty() ? -1 : static_cast<std::int32_t>(table.size() / 8));
        if (!own.empty()) {
            const std::size_t from = vars.size();
            int size = 0x100;
            for (const auto& each : own) size = std::max(size, each.first + 4);
            for (int i = 0; i < size; i += 4) put(vars, from + static_cast<std::size_t>(i), -1);
            for (const auto& [where, value] : own) put(vars, from + static_cast<std::size_t>(where), value);
            put(table, table.size(), static_cast<std::int32_t>(from));
            put(table, table.size(), size);
        }
        return count++;
    }
    int group(std::vector<int> list) {
        lists.push_back(std::move(list));
        return static_cast<int>(lists.size()) - 1;
    }
    int cuboid(const Vec& at, float turned = 0) {
        const std::size_t to = 16 + static_cast<std::size_t>(blocks) * 0x80;
        cuboids.resize(to + 0x80);
        put(cuboids, to + 0x30, at);
        put(cuboids, to + 0x78, turned);
        return blocks++;
    }
    int area(const Vec& at, float reach) {
        const std::size_t to = 0x24 + static_cast<std::size_t>(places) * 0x30;
        areas.resize(to + 0x30);
        put(areas, to, at);
        put(areas, to + 12, reach);
        return places++;
    }
    // Its number is one more than its place.
    int text(std::string says) {
        said.push_back(std::move(says));
        return static_cast<int>(said.size());
    }
    int spawner(int oclass, const std::vector<Vec>& at, int first, int at_once, int more, std::vector<std::pair<int, std::int32_t>> own = {}) {
        std::vector<int> stand;
        for (const Vec& each : at) stand.push_back(moby(0x19E6, each));
        own.insert(own.begin(), {{0x00, oclass}, {0x04, group(stand)}, {0x10, first}, {0x18, at_once}, {0x30, more}, {0x3C, 0}, {0x40, 0}, {0x44, 0}});
        return moby(0x19E5, {}, own);
    }

    Bytes all() const {
        Bytes data(0xA0);
        const auto add = [&data](std::size_t where, const Bytes& part) {
            put(data, where, static_cast<std::int32_t>(data.size()));
            data.insert(data.end(), part.begin(), part.end());
        };
        Bytes many = mobys, listed(16), blocked = cuboids, reached = areas, spoken(8 + said.size() * 16);
        put(many, 0, count);
        put(blocked, 0, blocks);
        put(reached, 4, places);
        put(listed, 0, static_cast<std::int32_t>(lists.size()));
        const std::size_t from = 16 + (lists.size() * 4 + 15) / 16 * 16;
        listed.resize(from);
        for (std::size_t i = 0; i < lists.size(); ++i) {
            put(listed, 16 + i * 4, lists[i].empty() ? -1 : static_cast<std::int32_t>(listed.size() - from));
            for (std::size_t j = 0; j < lists[i].size(); ++j) {
                const int each = lists[i][j] | (j + 1 == lists[i].size() ? 0x8000 : 0);
                listed.push_back(static_cast<std::uint8_t>(each));
                listed.push_back(static_cast<std::uint8_t>(each >> 8));
            }
        }
        put(spoken, 0, static_cast<std::int32_t>(said.size()));
        for (std::size_t i = 0; i < said.size(); ++i) {
            put(spoken, 8 + i * 16, static_cast<std::int32_t>(spoken.size() - 8));
            put(spoken, 12 + i * 16, static_cast<std::int32_t>(i + 1));
            spoken.insert(spoken.end(), said[i].begin(), said[i].end());
            spoken.push_back(0);
        }
        add(0x10, spoken);
        add(0x4C, many);
        add(0x50, listed);
        add(0x5C, table);
        add(0x60, vars);
        add(0x68, blocked);
        add(0x98, reached);
        return data;
    }
};

constexpr int kEnemy = 0x162B, kSquad = 0x1B78;

void a_mission() {
    Made level;
    // From its end: each round has the number of the next.
    const int endless = level.spawner(kEnemy, {{140, 100, 5}}, 1, 1, -1);
    const int fourth = level.moby(0x19E3, {}, {{0x0C, level.group({endless})}, {0x34, 45}});
    const int third = level.moby(0x19E3, {}, {{0x00, fourth}, {0x3C, level.area({150, 100, 5}, 9)}});
    // Two places, three of them at first and two more.
    const int some = level.spawner(kEnemy, {{120, 100, 5}, {120, 110, 5}}, 3, 3, 2);
    const int second = level.moby(0x19E3, {}, {{0x00, third}, {0x0C, level.group({some})}, {0x40, 1}});
    const int squad = level.spawner(kSquad, {{100, 98, 5}}, 2, 2, 0);
    const int first = level.moby(0x19E3, {}, {{0x00, second}, {0x0C, level.group({squad})}});
    level.moby(0x19E2, {}, {{0x10, level.cuboid({100, 100, 6})}, {0x18, first}, {0x1C, level.text("Part 1: The  Bridge")}, {0x24, level.text("Take\x01 it back.")}});

    const std::vector<Mission> list = missions_in(level.all(), 4, {90, 100, 5});
    CHECK(list.size() == 1);
    if (list.empty()) return;
    const Mission& made = list[0];
    CHECK(made.name == "The Bridge" && made.about == "Take it back." && !made.flown);
    const Course& course = made.course;
    CHECK(course.planet == 4 && course.start.at[0] == 10 && course.start.at[2] == 1);
    CHECK(course.objectives.size() == 3);
    if (course.objectives.size() != 3) return;
    CHECK(course.objectives[0].goal == Objective::Goal::Defeat && course.objectives[0].spot.at[0] == 30);
    CHECK(course.objectives[1].goal == Objective::Goal::Reach && course.objectives[1].within == 9 && course.objectives[1].spot.at[0] == 60);
    CHECK(course.objectives[2].goal == Objective::Goal::Hold && course.objectives[2].seconds == 45);
    // Two of the squad, three places for the five, and the one without end.
    CHECK(course.placed.size() == 6 && made.enemies == 5);
    int allies = 0, times = 0, without_end = 0;
    for (const Placed& each : course.placed) {
        CHECK(each.objective >= 1 && each.objective <= 3);
        if (each.ally) ++allies;
        else if (each.times == 0) ++without_end;
        else times += each.times;
        if (each.times == 0) CHECK(each.objective == 3 && !each.counts());
    }
    CHECK(allies == 2 && times == 5 && without_end == 1);

    const Challenge challenge = challenge_of(made, 4);
    CHECK(problem(challenge).empty());
    const Challenge again = parse_challenge(format_challenge(challenge));
    CHECK(again.course && again.course->objectives == course.objectives && again.course->placed.size() == course.placed.size());
    CHECK(format_challenge(again) == format_challenge(challenge));
}

// Those a dropship brings, and one that is there to fight.
void a_dropship() {
    Made level;
    const int pilot = level.moby(0x194C, {300, 300, 60}, {{0xC80, level.cuboid({120, 100, 25})}, {0xC84, level.cuboid({130, 100, 25}, 3.1415927f)}});
    const int brought = level.spawner(kEnemy, {{120, 100, 5}, {120, 110, 5}}, 0, 2, 4, {{0x6C, pilot}, {0x20, 5 * 60}});
    // The ship that brings the hero: its ramp is where they start, with their back to it.
    level.moby(0x19E1, {}, {{0x28, level.cuboid({115, 90, 6}, 1.5707964f)}});
    const int alone = level.spawner(0x194C, {}, 0, 1, 1, {{0x6C, level.moby(0x194C, {}, {{0xC80, level.cuboid({140, 90, 30})}})}});
    const int round = level.moby(0x19E3, {}, {{0x0C, level.group({brought, alone})}, {0x40, 1}});
    level.moby(0x19E2, {}, {{0x18, round}});
    const std::vector<Mission> list = missions_in(level.all(), 4, {100, 100, 5});
    CHECK(list.size() == 1 && list[0].course.placed.size() == 2 && list[0].enemies == 5);
    if (list.empty() || list[0].course.placed.size() != 2) return;
    Course course = list[0].course;
    const Placed &one = course.placed[0], &other = course.placed[1];
    CHECK(one.group.oclass == 0x1A90 && one.group.leaves && one.group.loads == 1 && one.times == 2 && one.counts());
    CHECK(one.group.crew.size() == 1 && one.group.crew[0].count == 2 && one.group.crew[0].oclass == who_is(kEnemy).enemy->oclass);
    CHECK(one.spot.at[0] == 20 && one.stops.size() == 1 && one.stops[0].at[0] == 30);
    CHECK(one.spot.turn == 270 && one.stops[0].turn == 90 && one.group.delay == 5 && one.group.crew[0].delay == 0 && other.group.delay == 0);
    CHECK(course.start.at[0] == 15 && course.start.at[1] == -10 && course.start.turn == 180);
    CHECK(other.group.oclass == 0x1A90 && !other.group.leaves && other.group.loads == 0 && other.times == 1 && other.counts());
    set_down(course, {100, 100, 5}, [](float, float) { return std::vector<float>{4}; });
    CHECK(one.spot.at[2] == -1 && one.stops[0].at[2] == -1);
    const Challenge challenge = challenge_of(list[0], 4);
    CHECK(problem(challenge).empty() && parse_challenge(format_challenge(challenge)).course->placed == challenge.course->placed);
}

// Each knows the marks that it comes at, one after another, and what they say.
void their_marks() {
    Made level;
    const int one = level.moby(0x19E6, {120, 100, 5}, {{0x00, 0}, {0x04, 0}, {0x10, 21}, {0x18, 22}, {0x80, 0x101}}), two = level.moby(0x19E6, {130, 100, 5}), three = level.moby(0x19E6, {140, 100, 5});
    const auto spawner = [&level](int oclass, std::vector<int> at, int at_once, int more, std::vector<std::pair<int, std::int32_t>> own = {}) {
        own.insert(own.begin(), {{0x00, oclass}, {0x04, level.group(std::move(at))}, {0x10, at_once}, {0x18, at_once}, {0x30, more}, {0x3C, 0}, {0x40, 0}, {0x44, 0}});
        return level.moby(0x19E5, {}, own);
    };
    const int walkers = spawner(0x16E5, {one, two, three}, 2, 3);
    // A saucer that lets two down, of three, and a dropship with two stops.
    const int a = level.moby(0x19E6, {150, 100, 9}), b = level.moby(0x19E6, {150, 100, 9}), c = level.moby(0x19E6, {150, 100, 9});
    const int saucer = level.moby(0x19E6, {150, 100, 19}, {{0x30, 0}, {0x4C, 2}});
    const int saucers = spawner(0x18AD, {saucer}, 1, 0, {{0xD0, level.group({a, b, c})}});
    const int pilot = level.moby(0x194C, {300, 300, 60}, {{0xC80, level.cuboid({120, 100, 25})}, {0xC84, level.cuboid({130, 100, 25})}});
    const int brought = spawner(0x18A2, {}, 4, 0, {{0x6C, pilot}, {0xD0, level.group({a, b})}, {0xE4, c}});
    level.moby(0x19E2, {}, {{0x18, level.moby(0x19E3, {}, {{0x0C, level.group({walkers, saucers, brought})}, {0x40, 1}})}});
    const Bytes data = level.all();
    const std::vector<Mission> list = missions_in(data, 4, {100, 100, 5});
    CHECK(list.size() == 1 && list[0].course.placed.size() == 4);
    if (list.empty() || list[0].course.placed.size() != 4) return;
    const std::vector<Placed>& placed = list[0].course.placed;
    using Numbers = std::vector<int>;
    CHECK(placed[0].marks == (Numbers{one, three}) && placed[1].marks == Numbers{two});
    CHECK(placed[2].marks == Numbers{saucer} && placed[2].drops == (Numbers{a, b}) && placed[0].drops.empty());
    CHECK(placed[3].group.oclass == 0x1A90 && placed[3].stops.size() == 1 && placed[3].marks == (Numbers{a, b, c, c}));

    const Marked says = read_mark(data, one, 0x16E5);
    const auto told = [&says](std::uint32_t at) {
        for (const Order& each : says.orders)
            if (each.at == at) return each.value;
        return -99;
    };
    CHECK(says.at.x == 120 && told(0x30C) == 21 && told(0x31C) == 22 && told(0x2E0) == 0 && told(0x2E4) == -99 && told(0x25D) == 0x101 && told(0x310) == -1);
    CHECK(read_mark(data, pilot, 0x16E5).orders.empty() && read_mark(data, one, 0x0001).orders.empty() && read_mark(data, 9999, 0x16E5).orders.empty() && read_mark({}, one, 0x16E5).orders.empty());
    CHECK(!says.rises && !read_mark(data, saucer, 0x18AD).rises);
}

// One that waits under the ground is where it comes up to, and one that hangs in the air stays there.
void saucers() {
    Made level;
    const int under = level.moby(0x19E6, {120, 100, -5}, {{0x30, 1}}), over = level.moby(0x19E6, {130, 100, 12}, {{0x30, 0}});
    const int some = level.moby(0x19E5, {}, {{0x00, 0x18AD}, {0x04, level.group({under, over})}, {0x10, 2}, {0x18, 2}, {0x30, 0}, {0x3C, 0}, {0x40, 0}, {0x44, 0}});
    level.moby(0x19E2, {}, {{0x18, level.moby(0x19E3, {}, {{0x0C, level.group({some})}, {0x40, 1}})}});
    const std::vector<Mission> list = missions_in(level.all(), 4, {100, 100, 5});
    CHECK(list.size() == 1 && list[0].course.placed.size() == 2);
    if (list.empty() || list[0].course.placed.size() != 2) return;
    CHECK(list[0].course.placed[0].spot.at[2] == 0 && list[0].course.placed[1].spot.at[2] == 7);
}

// What it sets down that is nobody: the walls they fight behind, as they are turned, and once each.
void its_cover() {
    Made level;
    const int post = level.moby(0x19E6, {120, 100, 5}), other = level.moby(0x19E6, {120, 100, 5});
    put(level.mobys, 16 + static_cast<std::size_t>(other) * 0x88 + 0x54, 1.5707964f);
    const std::vector<std::pair<int, std::int32_t>> walls{{0x00, 0x1BAE}, {0x04, level.group({post, other})}, {0x10, 2}};
    const int some = level.spawner(kEnemy, {{120, 100, 5}}, 1, 1, 0), nothing = level.spawner(0x0001, {{110, 100, 5}}, 1, 1, 0);
    const int turret = level.spawner(0x1AD5, {{100, 101, 5}, {130, 100, 5}}, 2, 2, 0);
    const int round = level.moby(0x19E3, {}, {{0x0C, level.group({level.moby(0x19E5, {}, walls), level.moby(0x19E5, {}, walls), some, nothing, turret})}, {0x40, 1}});
    level.moby(0x19E2, {}, {{0x10, level.cuboid({100, 100, 5})}, {0x18, round}});
    const std::vector<Mission> list = missions_in(level.all(), 4, {100, 100, 5});
    CHECK(list.size() == 1 && list[0].course.placed.size() == 1);
    if (list.empty()) return;
    // The turret at the start is the hero's seat.
    const std::vector<Piece>& pieces = list[0].course.pieces;
    CHECK(pieces.size() == 3);
    if (pieces.size() != 3) return;
    CHECK(pieces[0].kind == PieceKind::Barricade && pieces[0].spot.at[0] == 20 && pieces[0].spot.turn == 225 && piece_level(pieces[0]) == 4);
    CHECK(pieces[1].kind == PieceKind::Barricade && pieces[1].spot.at[0] == 20 && pieces[1].spot.turn == 315);
    CHECK(pieces[2].kind == PieceKind::Object && pieces[2].oclass == 0x1AD5 && pieces[2].spot.at[0] == 30 && !pieces[2].runs);
    const Challenge challenge = challenge_of(list[0], 4);
    CHECK(problem(challenge).empty() && parse_challenge(format_challenge(challenge)).course->pieces == pieces);
}

// Whatever is cut short or not there makes no mission, and no crash.
void broken_data() {
    Made level;
    const int some = level.spawner(kEnemy, {{120, 100, 5}}, 1, 1, 0);
    const int round = level.moby(0x19E3, {}, {{0x0C, level.group({some})}, {0x40, 1}});
    level.moby(0x19E2, {}, {{0x18, round}});
    const Bytes whole = level.all();
    CHECK(missions_in(whole, 4, {}).size() == 1);
    for (std::size_t size = 0; size < whole.size(); size += 4) missions_in(Bytes(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(size)), 4, {});
    for (std::size_t at = 0; at < whole.size(); at += 4)
        for (const std::int32_t value : {-1, 0x7FFFFFFF, 0x10000}) {
            Bytes other = whole;
            put(other, at, value);
            missions_in(other, 4, {});
        }
    // A round after itself comes to an end too.
    Made round_and_round;
    round_and_round.moby(0x19E3, {}, {{0x00, 0}, {0x3C, round_and_round.area({50, 0, 0}, 5)}});
    round_and_round.moby(0x19E2, {}, {{0x18, 0}});
    CHECK(missions_in(round_and_round.all(), 4, {}).empty());
}

void on_the_ground() {
    Course course;
    course.start.at[2] = 3;
    course.objectives.resize(2);
    course.objectives[0].spot.at[2] = 3;
    course.objectives[1].goal = Objective::Goal::Hold;
    course.objectives[1].spot.at[2] = 3;
    set_down(course, {0, 0, 100}, [](float, float) { return std::vector<float>{90, 101, 120}; });
    CHECK(course.start.at[2] == 1 && course.objectives[0].spot.at[2] == 1 && course.objectives[1].spot.at[2] == 3);
    // Over nothing it stays.
    set_down(course, {0, 0, 100}, [](float, float) { return std::vector<float>{}; });
    CHECK(course.start.at[2] == 1);
}

void packed_data() {
    const auto pack = [](const Bytes& body) {
        Bytes packed(16);
        std::memcpy(packed.data(), "WAD", 3);
        packed.insert(packed.end(), body.begin(), body.end());
        const auto size = static_cast<std::uint32_t>(packed.size());
        std::memcpy(&packed[3], &size, 4);
        return packed;
    };
    // "abcd" as it is, and then four of what was four before.
    const Bytes plain = unpacked(pack({0x15, 'a', 'b', 'c', 'd', 0x6C, 0x00}));
    CHECK(std::string(plain.begin(), plain.end()) == "abcdabcd");
    // From before its start, past its end, and no such thing at all.
    CHECK(unpacked(pack({0x15, 'a', 'b', 'c', 'd', 0x6C, 0x10})).empty());
    CHECK(unpacked(pack({0x20, 'a'})).empty());
    CHECK(unpacked({1, 2, 3}).empty());
    CHECK(level_data("no such disc", 4).empty());
}

}  // namespace

int main() {
    a_mission();
    a_dropship();
    their_marks();
    saucers();
    its_cover();
    broken_data();
    on_the_ground();
    packed_data();
    return result("missions");
}
