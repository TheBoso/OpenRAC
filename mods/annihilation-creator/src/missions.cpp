#include "missions.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <optional>

#include "catalogue.hpp"
#include "disc.hpp"
#include "model.hpp"
#include "residents.hpp"

namespace annihilation {
namespace {

// Where a level's data has what (its gameplay file; the extractor's games.py and Wrench name the same).
constexpr std::size_t kTexts = 0x10, kMobys = 0x4C, kGroups = 0x50, kVarsTable = 0x5C, kVars = 0x60, kCuboids = 0x68, kAreas = 0x98;
constexpr std::size_t kMobySize = 0x88, kMobyClass = 0x28, kMobyAt = 0x40, kMobyTurn = 0x54, kMobyVars = 0x68;
constexpr std::size_t kHead = 0x10, kCuboidSize = 0x80, kAreaSize = 0x30;

constexpr int kTerminal = 0x19E2, kRound = 0x19E3, kSpawner = 0x19E5;
constexpr int kSquadRanger = 0x1B78, kRanger = 0x1A92, kShip = 0x107E;
constexpr int kNone = -1;

// Of a mission's own variables.
constexpr std::size_t kStartsAt = 0x10, kFirstRound = 0x18, kName = 0x1C, kBriefing = 0x24;
// Of a round's: the next, who comes, and what ends it (challenge_round_succeeded).
constexpr std::size_t kNext = 0x00, kComes = 0x0C, kLasts = 0x34, kReaches = 0x3C, kDefeats = 0x40, kMarks = 0x44, kSets = 0x48, kSetsAll = 0x4C, kShare = 0x58, kKills = 0x5C, kMarkShare = 0x60, kMarkCount = 0x64, kNobodyLeft = 0x68;
// Of a spawner's (enemy_spawner_init): the class, its places as a group and one more, how many at once at first,
// how many there are at most, how many come after them (below 0: without end), how many have to fall,
// whether they are to be kept alive, and what the places are when something brings them.
constexpr std::size_t kSpawns = 0x00, kPlaces = 0x04, kPlace = 0x08, kFirst = 0x10, kAtOnce = 0x18, kMore = 0x30, kToFall = 0x3C, kKeptAlive = 0x40, kMarked = 0x44,
                      kBroughtTo = 0xD0, kBroughtToOne = 0xE0;
constexpr int kBrings = 4;

constexpr int kShortest = 8;              // seconds: less is a pause for what is said,
constexpr int kAWhile = 30;               // and as long as this against those without end
constexpr int kGateLeast = 5, kGateMost = 15;  // units from the middle of a gate
constexpr float kAboard = 10.0f;          // of a ship from where the hero starts
constexpr int kSidesMost = 90;            // whom a mission may place, of kPlacedMax
constexpr int kEach = 8;                  // of one spawner at once
constexpr float kBeside = 2.0f;           // units between two of the same place
constexpr float kStepUp = 1.5f, kFallsMost = 40.0f;  // units from a place to the ground of it
constexpr int kMissionRoams = 60, kRangerRoams = 40;

class Data {
public:
    explicit Data(const std::vector<std::uint8_t>& bytes) : bytes_(bytes) {}

    std::int32_t number(std::size_t at) const {
        if (at + 4 > bytes_.size()) throw Broken{};
        std::int32_t value;
        std::memcpy(&value, &bytes_[at], 4);
        return value;
    }
    std::size_t place(std::size_t at) const {
        const std::int32_t value = number(at);
        if (value < 0) throw Broken{};
        return static_cast<std::size_t>(value);
    }
    float real(std::size_t at) const {
        const std::int32_t value = number(at);
        float made;
        std::memcpy(&made, &value, 4);
        if (!std::isfinite(made)) throw Broken{};
        return made;
    }
    Vec vec(std::size_t at) const { return {real(at), real(at + 4), real(at + 8)}; }

    int mobys() const { return number(place(kMobys)); }
    std::size_t moby(int index) const {
        if (index < 0 || index >= mobys()) throw Broken{};
        return place(kMobys) + kHead + static_cast<std::size_t>(index) * kMobySize;
    }
    int oclass(int index) const { return number(moby(index) + kMobyClass); }
    // One of a moby's own variables; kNone past their end.
    std::int32_t var(int index, std::size_t at) const {
        const std::int32_t which = number(moby(index) + kMobyVars);
        if (which < 0) return kNone;
        const std::size_t row = place(kVarsTable) + static_cast<std::size_t>(which) * 8;
        return at + 4 <= place(row + 4) ? number(place(kVars) + place(row) + at) : kNone;
    }
    float share(int index, std::size_t at) const {
        const std::int32_t value = var(index, at);
        float made;
        std::memcpy(&made, &value, 4);
        return made;
    }
    // The mobys of a group: the last has the highest bit of its number.
    std::vector<int> group(int index) const {
        const std::size_t table = place(kGroups), count = place(table);
        if (index < 0 || static_cast<std::size_t>(index) >= count) return {};
        const std::int32_t from = number(table + kHead + static_cast<std::size_t>(index) * 4);
        std::vector<int> list;
        if (from < 0) return list;
        for (std::size_t at = table + kHead + (count * 4 + 15) / 16 * 16 + static_cast<std::size_t>(from);; at += 2) {
            if (at + 2 > bytes_.size()) throw Broken{};
            const int each = bytes_[at] | bytes_[at + 1] << 8;
            list.push_back(each & 0x7FFF);
            if (each & 0x8000) return list;
        }
    }
    // The middle of an area, and how far it goes to its sides: of the ball that all of it is in, or of the
    // first of its blocks. The others are there for whoever goes round that.
    std::pair<Vec, float> area(int index) const {
        const std::size_t table = place(kAreas) + 4;
        if (index < 0 || index >= number(table)) throw Broken{};
        const std::size_t at = table + 0x20 + static_cast<std::size_t>(index) * kAreaSize;
        if (number(at + 0x10) >> 16 <= 0) return {vec(at), real(at + 12)};
        const std::size_t block = cuboid(number(table + place(table + 8) + place(at + 0x20)));
        const Vec one = vec(block), other = vec(block + 0x10);
        return {vec(block + 0x30), std::max(std::hypot(one.x, one.y), std::hypot(other.x, other.y))};
    }
    std::size_t cuboid(int index) const {
        const std::size_t table = place(kCuboids);
        if (index < 0 || index >= number(table)) throw Broken{};
        return table + kHead + static_cast<std::size_t>(index) * kCuboidSize;
    }
    // A text of the level's by its number: without its buttons and colours, and with no two spaces together.
    std::string text(int number_of) const {
        const std::size_t table = place(kTexts), count = place(table);
        for (std::size_t i = 0; number_of > 0 && i < count; ++i) {
            const std::size_t row = table + 8 + i * 16;
            if (number(row + 4) != number_of) continue;
            std::string made;
            for (std::size_t at = table + 8 + place(row); at < bytes_.size() && bytes_[at] != 0; ++at) {
                const char c = static_cast<char>(bytes_[at] < 32 || bytes_[at] > 126 ? ' ' : bytes_[at]);
                if (c != ' ' || (!made.empty() && made.back() != ' ')) made += c;
            }
            while (!made.empty() && made.back() == ' ') made.pop_back();
            return made;
        }
        return "";
    }

private:
    const std::vector<std::uint8_t>& bytes_;
};

// No longer than `most`, and whole words.
std::string cut(std::string text, std::size_t most) {
    if (text.size() <= most) return text;
    const std::size_t space = text.rfind(' ', most - 3);
    text.resize(space == std::string::npos ? most - 3 : space);
    return text + "...";
}

// Some who come together: at first as the disc has them.
struct Squad {
    Placed one;
    std::vector<std::pair<Vec, float>> places;  // and the way each faces, in degrees
    int total = 0;                              // 0: without end
    int at_once = 1;
};

class Maker {
public:
    Maker(const Data& data, int planet, const Vec& arrival) : data_(data), planet_(planet), arrival_(arrival) {}

    std::optional<Mission> make(int terminal) {
        Mission made;
        made.name = data_.text(data_.var(terminal, kName));
        // "Part 3: Tower Attack"
        if (const std::size_t colon = made.name.find(": "); made.name.rfind("Part ", 0) == 0 && colon != std::string::npos) made.name.erase(0, made.name.find_first_not_of(' ', colon + 1));
        made.name = cut(made.name, kNameMax);
        made.about = cut(data_.text(data_.var(terminal, kBriefing)), kTextMax);
        made.course.planet = planet_;
        if (const int from = data_.var(terminal, kStartsAt); from >= 0) start_ = data_.vec(data_.cuboid(from) + 0x30);
        for (int round = data_.var(terminal, kFirstRound), i = 0; round >= 0 && i < 64 && data_.oclass(round) == kRound; round = data_.var(round, kNext), ++i) add(made.course, round);
        // Whom nothing waits for any more.
        if (foes_with(comes_with_)) push(made.course, Objective::Goal::Defeat, {});
        if (std::none_of(squads_.begin(), squads_.end(), [](const Squad& squad) { return !squad.one.ally; }) || made.course.objectives.empty()) return {};
        place(made);
        made.course.start = spot(start_ ? *start_ : first_place());
        made.flown = flown_;
        return made;
    }

private:
    Spot spot(const Vec& at, float turn = 0) const {
        Spot made;
        const Vec from = at - arrival_;
        const float each[3] = {from.x, from.y, from.z};
        for (int i = 0; i < 3; ++i) made.at[i] = std::round(each[i] * 100.0f) / 100.0f;
        made.turn = turned(turn);
        return made;
    }

    bool foes_with(int objective) const {
        return std::any_of(squads_.begin(), squads_.end(), [objective](const Squad& squad) { return !squad.one.ally && squad.one.objective == objective; });
    }

    bool counted_with(int objective) const {
        return std::any_of(squads_.begin(), squads_.end(), [objective](const Squad& squad) { return squad.one.counts() && squad.one.objective == objective; });
    }

    void push(Course& course, Objective::Goal goal, const Objective& with) {
        if (static_cast<int>(course.objectives.size()) >= kObjectivesMax) return;
        Objective made = with;
        made.goal = goal;
        // Those who come without end are not to be defeated.
        if (goal == Objective::Goal::Defeat && !counted_with(comes_with_))
            made.goal = Objective::Goal::Hold;
        // The light is where the first of those who come are.
        if (goal != Objective::Goal::Reach)
            for (auto squad = squads_.rbegin(); squad != squads_.rend(); ++squad)
                if (!squad->one.ally && squad->one.objective == comes_with_) made.spot = spot(squad->places.front().first);
        course.objectives.push_back(made);
        ++comes_with_;
    }

    void add(Course& course, int round) {
        for (const int each : data_.group(data_.var(round, kComes)))
            if (data_.oclass(each) == kSpawner) add_squad(each);
        const int lasts = data_.var(round, kLasts), area = data_.var(round, kReaches);
        Objective made;
        if (area >= 0) {
            const auto [middle, reach] = data_.area(area);
            made.spot = spot(middle);
            made.within = std::clamp(static_cast<int>(reach), kGateLeast, kGateMost);
            // The hero falls into some of them at the start.
            if (start_ && course.objectives.empty() && !foes_with(comes_with_) && std::hypot(middle.x - start_->x, middle.y - start_->y) < static_cast<float>(made.within)) return;
            return push(course, Objective::Goal::Reach, made);
        }
        const bool defeat = data_.var(round, kDefeats) > 0 || data_.var(round, kNobodyLeft) > 0 || data_.share(round, kShare) >= 0 || data_.var(round, kKills) > 0;
        // The game's turrets and cranks are not there, so what is to be done with them is to defeat who is there.
        const bool other = data_.var(round, kMarks) > 0 || data_.share(round, kMarkShare) >= 0 || data_.var(round, kMarkCount) > 0 || data_.var(round, kSets) >= 0 || data_.var(round, kSetsAll) >= 0;
        if (!foes_with(comes_with_)) {
            // It is about those who came before: the last objective waits for them as well, if that was only a while.
            if ((defeat || other) && !course.objectives.empty() && course.objectives.back().goal == Objective::Goal::Hold && counted_with(comes_with_ - 1)) course.objectives.back().goal = Objective::Goal::Defeat;
            return;
        }
        if (defeat) return push(course, Objective::Goal::Defeat, made);
        made.seconds = lasts >= kShortest ? std::min(lasts, kHoldMost) : kAWhile;
        push(course, Objective::Goal::Hold, made);
    }

    void add_squad(int spawner) {
        const int oclass = data_.var(spawner, kSpawns) & 0xFFFF;
        const Who who = who_is(oclass);
        const bool ranger = oclass == kSquadRanger;
        if (oclass == kShip && start_)
            for (const int each : data_.group(data_.var(spawner, kPlaces))) flown_ = flown_ || length(data_.vec(data_.moby(each) + kMobyAt) - *start_) < kAboard;
        if (!ranger && (!who.enemy || who.enemy->boss)) return;
        Squad squad;
        const auto from = [&](int moby) {
            const std::size_t at = data_.moby(moby);
            squad.places.push_back({data_.vec(at + kMobyAt), data_.real(at + kMobyTurn) * 57.29578f - 90.0f});
        };
        for (const int each : data_.group(data_.var(spawner, kPlaces))) from(each);
        if (const int each = data_.var(spawner, kPlace); each >= 0) from(each);
        for (std::size_t i = 0; i < kBrings; ++i) {
            for (const int each : data_.group(data_.var(spawner, kBroughtTo + i * 4))) from(each);
            if (const int each = data_.var(spawner, kBroughtToOne + i * 4); each >= 0) from(each);
        }
        if (squad.places.empty()) return;
        const int first = std::max(0, data_.var(spawner, kFirst)), more = data_.var(spawner, kMore), fall = data_.var(spawner, kToFall);
        squad.total = more >= 0 ? first + more : std::max(0, fall);
        if (more >= 0 && squad.total == 0) return;
        squad.at_once = std::clamp(std::max(first, data_.var(spawner, kAtOnce)), 1, kEach);
        Placed& one = squad.one;
        one.group.oclass = ranger ? kRanger : who.enemy->oclass;
        one.group.level = ranger ? find_enemy(kRanger)->level : has_class(who.enemy->oclass, planet_) ? planet_ : who.enemy->level;
        one.group.look = ranger ? 0 : who.look;
        one.ally = ranger;
        one.times = squad.total;
        one.group.required = !ranger && squad.total > 0 && data_.var(spawner, kKeptAlive) == 0 && data_.var(spawner, kMarked) == 0;
        one.teleports = true;
        one.objective = comes_with_;
        one.notices = kNoticesMax;
        one.roams = ranger ? kRangerRoams : kMissionRoams;
        squads_.push_back(std::move(squad));
    }

    Vec first_place() const {
        for (const Squad& squad : squads_)
            if (squad.one.ally) return squad.places.front().first;
        return squads_.empty() ? arrival_ : squads_.front().places.front().first;
    }

    // Each squad gets as many places as it has at once, and as often one after another as it has more.
    void place(Mission& made) {
        // Whom the game does not wait for either: the hero may leave them behind.
        for (Squad& squad : squads_) {
            squad.one.objective = std::min(squad.one.objective, static_cast<int>(made.course.objectives.size()));
            if (made.course.objectives[static_cast<std::size_t>(squad.one.objective - 1)].goal != Objective::Goal::Defeat) squad.one.group.required = false;
        }
        const auto wide = [](const Squad& squad, int most) { return std::min({squad.at_once, most, squad.total > 0 ? squad.total : kEach}); };
        int most = kEach, all = 0;
        do {
            all = 0;
            for (const Squad& squad : squads_) all += wide(squad, most);
        } while (all > kSidesMost && --most > 1);
        for (const Squad& squad : squads_) {
            const int count = wide(squad, most), places = static_cast<int>(squad.places.size());
            if (squad.one.counts()) made.enemies += squad.total;
            if (static_cast<int>(made.course.placed.size()) + count > kPlacedMax) return;
            for (int i = 0; i < count; ++i) {
                const auto& [at, turn] = squad.places[static_cast<std::size_t>(i % places)];
                Placed one = squad.one;
                // More of them than places: round it.
                const float way = static_cast<float>(i) * 2.4f, far = i < places ? 0.0f : kBeside;
                one.spot = spot({at.x + std::cos(way) * far, at.y + std::sin(way) * far, at.z}, turn);
                one.times = squad.total == 0 ? 0 : std::min(kTimesMax, squad.total / count + (i < squad.total % count));
                made.course.placed.push_back(one);
            }
        }
    }

    const Data& data_;
    int planet_;
    Vec arrival_;
    std::optional<Vec> start_;
    bool flown_ = false;
    std::vector<Squad> squads_;
    int comes_with_ = 1;
};

}  // namespace

std::vector<Mission> missions_in(const std::vector<std::uint8_t>& data, int planet, const Vec& arrival) {
    std::vector<Mission> list;
    if (data.size() < 0xA0) return list;
    const Data level(data);
    try {
        for (int i = 0; i < level.mobys(); ++i) {
            if (level.oclass(i) != kTerminal) continue;
            try {
                if (auto made = Maker(level, planet, arrival).make(i)) list.push_back(std::move(*made));
            } catch (const Broken&) {
            }
        }
    } catch (const Broken&) {
    }
    return list;
}

const std::vector<int>& Missions::planets() {
    static const std::vector<int> all{1, 4, 12, 18, 26, 29};
    return all;
}

void set_down(Course& course, const Vec& arrival, const std::function<std::vector<float>(float, float)>& floors) {
    const auto put = [&](Spot& spot) {
        const float now = spot.at[2] + arrival.z;
        std::optional<float> under;
        for (const float height : floors(spot.at[0] + arrival.x, spot.at[1] + arrival.y))
            if (height < now + kStepUp && height > now - kFallsMost && (!under || height > *under)) under = height;
        if (under) spot.at[2] = std::round((*under - arrival.z) * 100.0f) / 100.0f;
    };
    put(course.start);
    for (Objective& each : course.objectives)
        if (each.goal == Objective::Goal::Reach) put(each.spot);
}

const std::vector<Mission>& Missions::of(int planet, Level& level) {
    const auto [there, fresh] = read_.try_emplace(planet);
    if (!fresh || std::find(planets().begin(), planets().end(), planet) == planets().end()) return there->second;
    const Vec arrival = level.arrival();
    there->second = missions_in(level_data(disc_, planet), planet, arrival);
    for (Mission& each : there->second) set_down(each.course, arrival, [&level](float x, float y) { return level.floors(x, y); });
    return there->second;
}

Challenge challenge_of(const Mission& mission, int planet) {
    Challenge made;
    made.name = mission.name.empty() ? std::string(level_name(planet)) : mission.name;
    made.author = "Insomniac Games";
    made.description = mission.about;
    made.course = mission.course;
    made.rules.music = {planet, 1};
    if (!find_tune(made.rules.music)) made.rules.music = {};
    return made;
}

}  // namespace annihilation
