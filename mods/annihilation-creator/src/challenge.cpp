#include "challenge.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "catalogue.hpp"
#include "exact.hpp"
#include "json.hpp"
#include "marks.hpp"

namespace annihilation {
namespace {

// The most of the arena's own fighters one round releases: its six spawners take four each, and the
// game goes round five of them.
constexpr int kNativeGround = 20;
constexpr int kSceneryNumberMax = 65535;
constexpr const char* kScenerySorts[] = {"structure", "detail", "area"};
constexpr const char* kGoals[] = {"reach", "defeat", "hold"};

const char* const kItems[] = {"none", "crates", "special"};
const char* const kModes[] = {"rounds", "fixed", "shuffle", "off"};
const char* const kCentre[] = {"off", "pedestal", "turret"};
const char* const kTurret[] = {"rounds", "always", "never"};
const char* const kHeroes[] = {"ratchet", "clank", "giant clank", "none"};
constexpr const char* kOwnLook = "Default";
constexpr int kDropship = 0x1A90, kGunship = 0x19B1;  // they bring others,
constexpr int kUsualCrewLevel = 1;                    // and these are of that level

[[noreturn]] void fail(const std::string& where, const std::string& what) {
    throw ChallengeError(where.empty() ? what : where + ": " + what);
}

// One JSON object being read: its members by name, and a complaint about any that is not known.
class Reader {
public:
    Reader(const json::Value& value, std::string where) : value_(value), where_(std::move(where)) {
        if (!value.is_object()) fail(where_, "must be an object");
    }

    std::string at(const char* key) const { return where_.empty() ? key : where_ + "." + key; }

    const json::Value* get(const char* key, bool required = false) {
        known_.push_back(key);
        const json::Value* found = value_.find(key);
        if (!found && required) fail(at(key), "is missing");
        return found;
    }

    void text(const char* key, std::string& out, int most) {
        const json::Value* found = get(key);
        if (!found) return;
        if (!found->is_string()) fail(at(key), "must be a text");
        if (static_cast<int>(found->text().size()) > most)
            fail(at(key), "is longer than " + std::to_string(most) + " characters");
        for (unsigned char c : found->text())
            if (c < 32 || c == 127) fail(at(key), "holds a control character");
        out = found->text();
    }

    void flag(const char* key, bool& out) {
        const json::Value* found = get(key);
        if (!found) return;
        if (!found->is_bool()) fail(at(key), "must be true or false");
        out = found->as_bool();
    }

    void number(const char* key, int& out, int least, int most, bool required = false) {
        const json::Value* found = get(key, required);
        if (!found) return;
        const auto whole = found->is_number() ? found->as_int64() : std::nullopt;
        if (!whole || *whole < least || *whole > most)
            fail(at(key), "must be a whole number from " + std::to_string(least) + " to " + std::to_string(most));
        out = static_cast<int>(*whole);
    }

    void numbers(const char* key, std::vector<int>& out, int many, int least, int most) {
        const json::Value* found = get(key);
        if (!found) return;
        if (!found->is_array() || static_cast<int>(found->elements().size()) > many) fail(at(key), "must be a list of " + std::to_string(many) + " numbers at most");
        for (const json::Value& each : found->elements()) {
            const auto whole = each.is_number() ? each.as_int64() : std::nullopt;
            if (!whole || *whole < least || *whole > most) fail(at(key), "must have whole numbers from " + std::to_string(least) + " to " + std::to_string(most));
            out.push_back(static_cast<int>(*whole));
        }
    }

    template <std::size_t N>
    void choice(const char* key, int& out, const char* const (&values)[N]) {
        const json::Value* found = get(key);
        if (!found) return;
        std::string list;
        for (std::size_t i = 0; i < N; ++i) {
            if (found->is_string() && found->text() == values[i]) {
                out = static_cast<int>(i);
                return;
            }
            list += (i ? ", \"" : "\"") + std::string(values[i]) + "\"";
        }
        fail(at(key), "must be one of " + list);
    }

    void done() const {
        for (const json::Member& member : value_.members())
            if (std::find(known_.begin(), known_.end(), member.key) == known_.end())
                fail(at(member.key.c_str()), "is not known (line " + std::to_string(member.line) + ")");
    }

private:
    const json::Value& value_;
    std::string where_;
    std::vector<std::string> known_;
};

int read_class(const json::Value& value, const std::string& where) {
    if (const auto whole = value.is_number() ? value.as_int64() : std::nullopt)
        if (*whole > 0 && *whole < 0x4000) return static_cast<int>(*whole);
    if (value.is_string()) {
        const std::string& text = value.text();
        const std::size_t start = text.rfind("0x", 0) == 0 || text.rfind("0X", 0) == 0 ? 2 : 0;
        int number = 0;
        const std::size_t digits = text.size() - start;
        if (digits > 0 && digits <= 4) {
            for (std::size_t i = start; i < text.size(); ++i) {
                const char c = text[i];
                const int digit = c >= '0' && c <= '9'   ? c - '0'
                                  : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                  : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                                         : -1;
                if (digit < 0) {
                    number = -1;
                    break;
                }
                number = number * 16 + digit;
            }
            if (number > 0 && number < 0x4000) return number;
        }
    }
    fail(where, "must be a moby class, such as \"16BD\"");
}

// Which moby, of what level, and how big.
Group read_moby(Reader& reader, bool ally = false) {
    Group group;
    group.oclass = read_class(*reader.get("class", true), reader.at("class"));
    reader.get("name");  // written for people; the class decides
    const std::vector<int> levels = levels_with(group.oclass);
    if (is_story(group.oclass)) fail(reader.at("class"), class_number(group.oclass) + " is part of its level's story and cannot come");
    if (levels.empty()) fail(reader.at("class"), "no level of the campaign has class " + class_number(group.oclass));
    if (ally && sides_with_nobody(group.oclass))
        fail(reader.at("class"), "a boss is nobody's ally: " + class_name(group.oclass) + " can only be an enemy");
    const Enemy* enemy = find_enemy(group.oclass);
    const Ally* known = find_ally(group.oclass);
    group.level = ally && known ? known->level : enemy ? enemy->level : levels.front();
    reader.number("level", group.level, 1, 36);
    if (!has_class(group.oclass, group.level))
        fail(reader.at("level"), "level " + std::to_string(group.level) + " has no " + class_name(group.oclass));
    if (const json::Value* scale = reader.get("scale")) {
        if (!scale->is_number() || !(scale->as_double() >= 0.25 && scale->as_double() <= 4.0))
            fail(reader.at("scale"), "must be a number from 0.25 to 4");
        group.scale = static_cast<float>(scale->as_double());
    }
    return group;
}

// Some of a round, one that is placed on a course, or some that a dropship brings.
enum class Of { Round, Course, Ship };

// `ally`: on the hero's side, where nobody has to be defeated.
Group read_group(Reader& reader, bool ally, Of of = Of::Round) {
    Group group = read_moby(reader, ally);
    // One that is placed is one, and wakes when the hero is near.
    if (of != Of::Course) reader.number("count", group.count, 1, of == Of::Ship ? kCrewMax : ally ? kAllyCountMax : kCountMax, true);
    if (of != Of::Ship) reader.number("delay", group.delay, 0, kDelayMax);
    // The crew has to be defeated when the ship has.
    group.required = find_enemy(group.oclass) != nullptr && !ally && of == Of::Round;
    if (!ally && of != Of::Ship) reader.flag("required", group.required);
    if (const json::Value* damage = reader.get("damage")) {
        if (!damage->is_number() || !(damage->as_double() >= 0.0 && damage->as_double() <= static_cast<double>(kDamageMax)))
            fail(reader.at("damage"), "must be a number from 0 to " + std::to_string(static_cast<int>(kDamageMax)));
        group.damage = static_cast<float>(damage->as_double());
    }
    const int own_health = default_health(group.oclass, group.level, ally);
    if (const json::Value* health = reader.get("health"); health && !(health->is_string() && health->text() == kOwnLook)) {
        if (own_health == 0) fail(reader.at("health"), "cannot be set for a " + class_name(group.oclass));
        reader.number("health", group.health, 1, kHealthMax);
        if (group.health == own_health) group.health = 0;
    }
    if (const json::Value* look = reader.get("look"); look && !(look->is_string() && look->text() == kOwnLook)) {
        std::string list = std::string("\"") + kOwnLook + "\"";
        for (const Look& each : looks_of(group.oclass)) {
            if (look->is_string() && look->text() == each.name) group.look = each.oclass;
            list += std::string(", \"") + each.name + "\"";
        }
        if (group.look == 0) fail(reader.at("look"), "must be one of " + list + " for a " + class_name(group.oclass));
    }
    if (of == Of::Ship && !rides_along(group.oclass)) fail(reader.at("class"), "a " + class_name(group.oclass) + " cannot come with a dropship");
    if (!brings_crew(group.oclass)) return group;
    reader.number("loads", group.loads, 0, kLoadsMax);
    reader.flag("leaves", group.leaves);
    if (const json::Value* list = reader.get("crew")) {
        if (!list->is_array()) fail(reader.at("crew"), "must be a list");
        if (list->size() > static_cast<std::size_t>(kCrewKindsMax)) fail(reader.at("crew"), "has more than " + std::to_string(kCrewKindsMax) + " kinds");
        int all = 0;
        for (std::size_t i = 0; i < list->size(); ++i) {
            Reader each((*list)[i], reader.at("crew") + "[" + std::to_string(i) + "]");
            group.crew.push_back(read_group(each, ally, Of::Ship));
            each.done();
            all += group.crew.back().count;
        }
        if (all > kCrewMax) fail(reader.at("crew"), "has more than " + std::to_string(kCrewMax) + " in all");
    }
    return group;
}

Round read_round(const json::Value& value, const std::string& where) {
    Reader reader(value, where);
    Round round;
    int items = 0;
    reader.choice("items", items, kItems);
    round.items = static_cast<Items>(items);
    if (const json::Value* obstacles = reader.get("obstacles")) {
        Reader inside(*obstacles, reader.at("obstacles"));
        inside.choice("centre", round.obstacles.centre, kCentre);
        inside.flag("spinning_traps", round.obstacles.inner);
        inside.flag("shock_traps", round.obstacles.outer);
        inside.done();
    }
    const auto side = [&reader](const char* key, std::vector<Group>& groups, int most, bool ally) {
        const json::Value* list = reader.get(key, !ally);
        if (!list) return;
        if (!list->is_array()) fail(reader.at(key), "must be a list");
        if (list->size() > static_cast<std::size_t>(most)) fail(reader.at(key), "has more than " + std::to_string(most) + " kinds");
        for (std::size_t i = 0; i < list->size(); ++i) {
            Reader each((*list)[i], reader.at(key) + "[" + std::to_string(i) + "]");
            groups.push_back(read_group(each, ally));
            each.done();
        }
    };
    side("enemies", round.groups, kGroupsMax, false);
    side("allies", round.allies, kAllyKindsMax, true);
    reader.done();
    return round;
}

Rules read_rules(const json::Value& value) {
    Reader reader(value, "rules");
    Rules rules;
    int hero = 0;
    reader.choice("hero", hero, kHeroes);
    rules.hero = static_cast<Hero>(hero);
    reader.number("time_limit", rules.time_limit, 0, kTimeMax);
    reader.flag("no_damage", rules.no_damage);
    reader.flag("health_drain", rules.health_drain);
    reader.flag("weapon_roulette", rules.weapon_roulette);
    int turret = 0;
    reader.choice("turret", turret, kTurret);
    rules.turret = static_cast<TurretMode>(turret);
    reader.number("max_alive", rules.max_alive, 1, kAliveMax);
    int mode = 0;
    reader.choice("obstacles", mode, kModes);
    rules.obstacles = static_cast<ObstacleMode>(mode);
    if (const json::Value* weapon = reader.get("weapon")) {
        bool found = false;
        for (const Weapon& known : weapons())
            if (weapon->is_string() && weapon->text() == known.name) {
                rules.weapon = known.item;
                found = true;
            }
        if (!found) fail("rules.weapon", "is not a weapon's name (\"Any\", \"Shock Blaster\" ...)");
    }
    if (const json::Value* music = reader.get("music")) {
        Reader inside(*music, reader.at("music"));
        inside.number("planet", rules.music.planet, 1, 36, true);
        inside.number("track", rules.music.track, 1, 9);
        inside.done();
        if (!find_tune(rules.music)) fail("rules.music", "is not on the disc: that planet has no such track");
    }
    reader.done();
    return rules;
}

json::Value object(std::initializer_list<std::pair<const char*, json::Value>> members) {
    json::Value value = json::Value::object();
    for (const auto& member : members) value.set(member.first, member.second);
    return value;
}

// Two decimals, which is all the editor steps by.
double rounded(float value) { return std::round(static_cast<double>(value) * 100.0) / 100.0; }

// Whether it says more of a dropship than the first versions could.
bool tells_crew(const Group& group) { return brings_crew(group.oclass) && ((!group.crew.empty() && !(group.crew == crew_of({}))) || group.loads != kLoads || group.leaves); }

json::Value write_group(const Group& group, bool ally, Of of = Of::Round) {
    const Look* look = find_look(group.oclass, group.look);
    json::Value made = object({
        {"class", class_number(group.oclass)},
        {"name", class_name(group.oclass)},
        {"level", group.level},
    });
    if (of != Of::Course) made.set("count", group.count);
    if (of == Of::Round) made.set("delay", group.delay);
    made.set("scale", rounded(group.scale));
    made.set("damage", rounded(group.damage));
    made.set("look", look ? look->name : kOwnLook);
    if (default_health(group.oclass, group.level, ally) != 0) {
        if (group.health)
            made.set("health", group.health);
        else
            made.set("health", kOwnLook);
    }
    if (!ally && of != Of::Ship) made.set("required", group.required);
    if (tells_crew(group)) {
        json::Value crew = json::Value::array();
        for (const Group& each : group.crew) crew.push_back(write_group(each, ally, Of::Ship));
        made.set("loads", group.loads);
        made.set("leaves", group.leaves);
        if (!group.crew.empty()) made.set("crew", crew);
    }
    return made;
}

json::Value write_groups(const std::vector<Group>& groups, bool ally) {
    json::Value list = json::Value::array();
    for (const Group& group : groups) list.push_back(write_group(group, ally));
    return list;
}

// ---- a course ----------------------------------------------------------------------------------------

void read_numbers(Reader& reader, const char* key, float (&out)[3], const float (&least)[3], const float (&most)[3], bool required) {
    const json::Value* found = reader.get(key, required);
    if (!found) return;
    if (!found->is_array() || found->size() != 3) fail(reader.at(key), "must be three numbers: right, ahead and up");
    for (std::size_t i = 0; i < 3; ++i) {
        const json::Value& each = (*found)[i];
        const auto value = each.is_number() ? static_cast<float>(each.as_double()) : 1.0e9f;
        if (!(value >= least[i] && value <= most[i]))
            fail(reader.at(key), std::string(i == 0 ? "the first" : i == 1 ? "the second" : "the third") + " must be a number from " +
                                     std::to_string(static_cast<int>(least[i])) + " to " + std::to_string(static_cast<int>(most[i])));
        out[i] = static_cast<float>(rounded(value));
    }
}

void read_seconds(Reader& reader, const char* key, float& out, double least) {
    const json::Value* found = reader.get(key);
    if (!found) return;
    if (!found->is_number() || !(found->as_double() >= least && found->as_double() <= static_cast<double>(kMotionMax)))
        fail(reader.at(key), "must be a number of seconds from " + json::dump(json::Value(least)) + " to " + std::to_string(static_cast<int>(kMotionMax)));
    out = static_cast<float>(rounded(static_cast<float>(found->as_double())));
}

void read_spot(Reader& reader, Spot& spot, const Bounds& bounds, bool scenery = false) {
    const float least[3] = {bounds.least[0], bounds.least[1], scenery ? bounds.lowest : bounds.least[2]};
    read_numbers(reader, "at", spot.at, least, bounds.most, true);
    int turn = 0;
    reader.number("turn", turn, 0, 359);
    spot.turn = static_cast<float>(turn);
}

void read_spot(Reader& course, const char* key, Spot& spot, const Bounds& bounds) {
    const json::Value* found = course.get(key, true);
    Reader reader(*found, course.at(key));
    read_spot(reader, spot, bounds);
    reader.done();
}

Piece read_piece(Reader& reader, const Bounds& bounds) {
    Piece piece;
    const char* keys[static_cast<std::size_t>(PieceKind::Count)];
    for (std::size_t i = 0; i < std::size(keys); ++i) keys[i] = piece_info(static_cast<PieceKind>(i)).key;
    int kind = 0;
    if (!reader.get("piece", true)) return piece;
    reader.choice("piece", kind, keys);
    piece.kind = static_cast<PieceKind>(kind);
    read_spot(reader, piece.spot, bounds, piece.kind == PieceKind::Scenery);
    if (piece.kind == PieceKind::Object) {
        const Group group = read_moby(reader);
        piece.oclass = group.oclass;
        piece.level = group.level;
        piece.scale = group.scale;
        reader.flag("runs", piece.runs);
        for (const auto& [key, to] : {std::pair{"tilt", &piece.tilt}, std::pair{"lean", &piece.lean}}) {
            int degrees = 0;
            reader.number(key, degrees, -180, 180);
            *to = static_cast<float>(degrees);
        }
    }
    if (piece.kind == PieceKind::Barricade) {
        reader.number("level", piece.level, 1, 36);
        if (piece.level != 0 && !has_class(piece_class(piece), piece.level)) fail(reader.at("level"), "has no barricades: levels 4, 12, 18 and 26 do");
    }
    if (piece.kind == PieceKind::Scenery) {
        // Each sort has numbers of its own.
        int sorts = 0;
        for (int i = 0; i < 3; ++i)
            if (reader.get(kScenerySorts[i])) {
                piece.sort = static_cast<ScenerySort>(i);
                if (++sorts > 1) fail(reader.at(kScenerySorts[i]), "cannot be there beside another of the three: \"structure\", \"detail\" and \"area\"");
            }
        reader.number(kScenerySorts[static_cast<int>(piece.sort)], piece.oclass, piece.sort == ScenerySort::Area ? 0 : 1, kSceneryNumberMax, true);
        reader.number("level", piece.level, 1, 36, true);
        if (const json::Value* scale = reader.get("scale")) {
            if (!scale->is_number() || !(scale->as_double() >= 0.1 && scale->as_double() <= static_cast<double>(kSceneryMost)))
                fail(reader.at("scale"), "must be a number from 0.1 to " + std::to_string(static_cast<int>(kSceneryMost)));
            piece.scale = static_cast<float>(scale->as_double());
        }
        reader.flag("solid", piece.solid);
    }
    if (piece.kind == PieceKind::Falling) read_seconds(reader, "holds", piece.holds, 0.1);
    if (piece.kind == PieceKind::Fire) {
        read_seconds(reader, "burns", piece.burns, 0.1);
        read_seconds(reader, "rests", piece.rests, 0.5);
        read_seconds(reader, "late", piece.late, 0.0);
        if (piece.late > piece.rests) fail(reader.at("late"), "is longer than it rests");
    }
    if (piece_info(piece.kind).moves) {
        constexpr float least[3] = {-kMotionMax, -kMotionMax, -kMotionMax}, most[3] = {kMotionMax, kMotionMax, kMotionMax};
        read_numbers(reader, "move", piece.move, least, most, false);
        read_seconds(reader, "takes", piece.takes, 0.5);
        read_seconds(reader, "waits", piece.waits, 0.0);
    }
    reader.done();
    return piece;
}

// Each of the list `key`, which may be missing.
void each_of(Reader& reader, const char* key, int most, const std::function<void(Reader&)>& read) {
    const json::Value* list = reader.get(key);
    if (!list) return;
    if (!list->is_array()) fail(reader.at(key), "must be a list");
    if (list->size() > static_cast<std::size_t>(most)) fail(reader.at(key), "has more than " + std::to_string(most));
    for (std::size_t i = 0; i < list->size(); ++i) {
        Reader each((*list)[i], reader.at(key) + "[" + std::to_string(i) + "]");
        read(each);
    }
}

Course read_course(const json::Value& value) {
    Reader reader(value, "course");
    Course course;
    reader.number("planet", course.planet, 1, 36);
    const Bounds& bounds = bounds_of(course.planet);
    read_spot(reader, "start", course.start, bounds);
    read_spot(reader, "finish", course.finish, bounds);
    reader.number("lives", course.lives, 0, kLivesMax);
    if (reader.get("starts_over")) {
        course.all_over = false;
        reader.flag("starts_over", *course.all_over);
    }
    each_of(reader, "checkpoints", kCheckpointsMax, [&](Reader& each) {
        course.checkpoints.emplace_back();
        read_spot(each, course.checkpoints.back(), bounds);
        each.done();
    });
    each_of(reader, "pieces", kPiecesMax, [&](Reader& each) { course.pieces.push_back(read_piece(each, bounds)); });
    each_of(reader, "objectives", kObjectivesMax, [&](Reader& each) {
        Objective one;
        int goal = 0;
        each.choice("goal", goal, kGoals);
        one.goal = static_cast<Objective::Goal>(goal);
        read_spot(each, one.spot, bounds);
        each.text("order", one.order, kOrderMax);
        each.number("within", one.within, kWithinLeast, kWithinMost);
        each.number("seconds", one.seconds, 1, kHoldMost);
        each.done();
        course.objectives.push_back(one);
    });
    for (const bool ally : {false, true})
        each_of(reader, ally ? "allies" : "enemies", kPlacedMax, [&](Reader& each) {
            Placed one;
            one.ally = ally;
            one.group = read_group(each, ally, Of::Course);
            read_spot(each, one.spot, bounds);
            each.number("notices", one.notices, 0, kNoticesMax);
            each.number("roams", one.roams, 0, kRoamsMax);
            each.flag("teleports", one.teleports);
            each.number("objective", one.objective, 0, static_cast<int>(course.objectives.size()));
            each.number("times", one.times, 0, kTimesMax);
            if (brings_crew(one.group.oclass))
                each_of(each, "stops", kStopsMax, [&](Reader& stop) {
                    one.stops.emplace_back();
                    read_spot(stop, one.stops.back(), bounds);
                    stop.done();
                });
            each.numbers("marks", one.marks, kMarksMax, 0, kMarkMost);
            each.numbers("drops", one.drops, kDropsMost, 0, kMarkMost);
            each.flag("freely", one.freely);
            each.done();
            course.placed.push_back(one);
        });
    if (static_cast<int>(course.placed.size()) > kPlacedMax)
        fail("course", "has more than " + std::to_string(kPlacedMax) + " enemies and allies");
    reader.done();
    return course;
}

void write_spot(json::Value& to, const Spot& spot) {
    json::Value at = json::Value::array();
    for (const float each : spot.at) at.push_back(rounded(each));
    to.set("at", at);
    if (spot.turn != 0) to.set("turn", static_cast<int>(turned(spot.turn)));
}

json::Value write_spot(const Spot& spot) {
    json::Value made = json::Value::object();
    write_spot(made, spot);
    return made;
}

json::Value write_course(const Course& course) {
    json::Value checkpoints = json::Value::array(), pieces = json::Value::array(), enemies = json::Value::array(), allies = json::Value::array();
    for (const Spot& each : course.checkpoints) checkpoints.push_back(write_spot(each));
    for (const Piece& piece : course.pieces) {
        json::Value made = object({{"piece", piece_info(piece.kind).key}});
        if (piece.kind == PieceKind::Object) {
            made.set("class", class_number(piece.oclass));
            made.set("name", class_name(piece.oclass));
            made.set("level", piece.level);
            made.set("scale", rounded(piece.scale));
            made.set("runs", piece.runs);
            if (piece.tilt != 0) made.set("tilt", static_cast<int>(std::lround(piece.tilt)));
            if (piece.lean != 0) made.set("lean", static_cast<int>(std::lround(piece.lean)));
        }
        if (piece.kind == PieceKind::Barricade && piece.level != 0) made.set("level", piece.level);
        if (piece.kind == PieceKind::Scenery) {
            made.set("level", piece.level);
            made.set(kScenerySorts[static_cast<int>(piece.sort)], piece.oclass);
            made.set("scale", rounded(piece.scale));
            made.set("solid", piece.solid);
        }
        write_spot(made, piece.spot);
        if (piece.kind == PieceKind::Falling) made.set("holds", rounded(piece.holds));
        if (piece.kind == PieceKind::Fire) {
            made.set("burns", rounded(piece.burns));
            made.set("rests", rounded(piece.rests));
            made.set("late", rounded(piece.late));
        }
        if (piece.moving() && piece_info(piece.kind).moves) {
            json::Value move = json::Value::array();
            for (const float each : piece.move) move.push_back(rounded(each));
            made.set("move", move);
            made.set("takes", rounded(piece.takes));
            made.set("waits", rounded(piece.waits));
        }
        pieces.push_back(made);
    }
    for (const Placed& one : course.placed) {
        json::Value made = write_group(one.group, one.ally, Of::Course);
        write_spot(made, one.spot);
        made.set("notices", one.notices);
        made.set("roams", one.roams);
        if (one.teleports) made.set("teleports", true);
        if (one.objective) made.set("objective", one.objective);
        if (one.times != 1) made.set("times", one.times);
        if (one.group.delay) made.set("delay", one.group.delay);
        if (!one.stops.empty()) {
            json::Value stops = json::Value::array();
            for (const Spot& each : one.stops) stops.push_back(write_spot(each));
            made.set("stops", stops);
        }
        const auto marks = [&made](const char* name, const std::vector<int>& list) {
            if (list.empty()) return;
            json::Value all = json::Value::array();
            for (const int each : list) all.push_back(each);
            made.set(name, all);
        };
        marks("marks", one.marks);
        marks("drops", one.drops);
        if (one.freely) made.set("freely", true);
        (one.ally ? allies : enemies).push_back(made);
    }
    json::Value made = json::Value::object();
    if (course.planet != 0) made.set("planet", course.planet);
    made.set("lives", course.lives);
    if (course.all_over) made.set("starts_over", *course.all_over);
    made.set("start", write_spot(course.start));
    made.set("finish", write_spot(course.finish));
    made.set("checkpoints", checkpoints);
    if (!course.objectives.empty()) {
        json::Value objectives = json::Value::array();
        for (const Objective& one : course.objectives) {
            json::Value each = object({{"goal", kGoals[static_cast<std::size_t>(one.goal)]}});
            if (!one.order.empty()) each.set("order", one.order);
            write_spot(each, one.spot);
            if (one.goal == Objective::Goal::Reach) each.set("within", one.within);
            if (one.goal == Objective::Goal::Hold) each.set("seconds", one.seconds);
            objectives.push_back(each);
        }
        made.set("objectives", objectives);
    }
    made.set("pieces", pieces);
    made.set("enemies", enemies);
    made.set("allies", allies);
    return made;
}

Group group(int oclass, int count, int delay = 0) {
    Group made;
    made.oclass = oclass;
    made.level = find_enemy(oclass)->level;
    made.count = count;
    made.delay = delay;
    return made;
}

Spot spot(float right, float ahead, float up, float turn = 0) { return {{right, ahead, up}, turn}; }

// The example of a course: out from the pad, left past two fires, over on a floor that goes to and fro, and
// up along the canyon's wall.
Challenge over_the_lava() {
    Challenge made;
    made.name = "Over the Lava";
    made.author = "Annihilation Creator";
    made.description = "Every kind of floor, and some who live there. Do not stand still for long.";
    Course course;
    const auto piece = [&course](PieceKind kind, const Spot& where) -> Piece& {
        course.pieces.push_back({kind, where});
        return course.pieces.back();
    };
    const auto someone = [&course](int oclass, const Spot& where, int notices, bool ally = false) -> Placed& {
        course.placed.push_back({group(oclass, 1), ally, where, notices, 2});
        course.placed.back().group.required = !ally;
        return course.placed.back();
    };
    for (const float ahead : {8.0f, 12.0f}) piece(PieceKind::Floor, spot(0, ahead, 0));
    for (const float ahead : {16.0f, 20.0f}) piece(PieceKind::Falling, spot(0, ahead, 0)).holds = 1.5f;
    course.checkpoints.push_back(spot(0, 25, 0));
    piece(PieceKind::Round, spot(0, 27, 0));
    someone(0x16BD, spot(-1.8f, 29, 0, 180), 9);
    someone(0x16BD, spot(0.5f, 30, 0, 180), 9);
    someone(0x16BD, spot(2.6f, 28.6f, 0, 180), 9);
    for (const float right : {-6.0f, -10.0f}) {
        Piece& fire = piece(PieceKind::Fire, spot(right, 27, 0));
        fire.burns = 1.5f;
        fire.rests = 2.0f;
        fire.late = right < -6.0f ? 1.0f : 0.0f;
    }
    piece(PieceKind::Floor, spot(-14, 27, 0));
    Piece& ferry = piece(PieceKind::Floor, spot(-18, 27, 0));
    ferry.move[0] = -8;
    ferry.move[2] = 3;
    ferry.waits = 2;
    course.checkpoints.push_back(spot(-32, 25, 3));
    piece(PieceKind::Round, spot(-32, 27, 3));
    piece(PieceKind::AmmoCrate, spot(-34.5f, 24.5f, 3));
    piece(PieceKind::NanotechCrate, spot(-34.5f, 29.5f, 3));
    someone(0x18A2, spot(-33.8f, 28.5f, 3, 270), 12).group.damage = 0.5f;
    someone(0x16E5, spot(-30.5f, 29.5f, 3, 270), 12);
    someone(0x1A92, spot(2.6f, 24.6f, 0), 3, true);
    piece(PieceKind::Floor, spot(-32, 34, 4));
    piece(PieceKind::Falling, spot(-32, 38, 5)).holds = 1.5f;
    piece(PieceKind::Round, spot(-32, 45, 6));
    course.finish = spot(-32, 47, 6);
    made.course = course;
    return made;
}

}  // namespace

Challenge parse_challenge(std::string_view text) {
    const Exact exact;
    if (text.size() > kChallengeBytes) fail("", "too long to be a challenge");
    json::Value document;
    try {
        document = json::parse(text);
    } catch (const json::Error& error) {
        throw ChallengeError(error.what());
    }
    Reader reader(document, "");
    const json::Value* format = reader.get("format");
    if (!format || !format->is_string() || format->text() != kFormatName)
        fail("", std::string("not an Annihilation Nation challenge (no \"format\": \"") + kFormatName + "\")");
    int version = 0;
    reader.number("version", version, 1, 1000000, true);
    if (version > kFormatVersion) fail("version", "made by a newer version of this mod");

    Challenge challenge;
    challenge.name.clear();
    reader.text("name", challenge.name, kNameMax);
    if (challenge.name.empty()) fail("name", "is missing");
    reader.text("author", challenge.author, kNameMax);
    reader.text("description", challenge.description, kTextMax);
    if (const json::Value* rules = reader.get("rules")) challenge.rules = read_rules(*rules);
    if (const json::Value* course = reader.get("course")) {
        challenge.course = read_course(*course);
        if (reader.get("rounds")) fail("rounds", "a course has none");
        reader.done();
        return challenge;
    }
    const json::Value* rounds = reader.get("rounds", true);
    if (!rounds->is_array()) fail("rounds", "must be a list");
    if (rounds->size() > static_cast<std::size_t>(kRoundsMax))
        fail("rounds", "has more than " + std::to_string(kRoundsMax));
    for (std::size_t i = 0; i < rounds->size(); ++i)
        challenge.rounds.push_back(read_round((*rounds)[i], "rounds[" + std::to_string(i) + "]"));
    reader.done();
    return challenge;
}

// The first version that can say all of it.
static int version_of(const Challenge& challenge) {
    const auto tells = [](const std::vector<Group>& groups) { return std::any_of(groups.begin(), groups.end(), tells_crew); };
    if (!challenge.course) return std::any_of(challenge.rounds.begin(), challenge.rounds.end(), [&](const Round& round) { return tells(round.groups) || tells(round.allies); }) ? kFormatVersion : 1;
    const Course& course = *challenge.course;
    if (std::any_of(course.pieces.begin(), course.pieces.end(), [](const Piece& piece) { return piece.kind == PieceKind::Barricade || piece.tilt != 0 || piece.lean != 0; })) return kFormatVersion;
    return !course.objectives.empty() || std::any_of(course.placed.begin(), course.placed.end(), [](const Placed& one) { return tells_crew(one.group) || !one.stops.empty() || one.times != 1 || one.group.delay != 0; }) ? kFormatVersion : 2;
}

std::string format_challenge(const Challenge& challenge) {
    const Exact exact;
    const Rules& rules = challenge.rules;
    json::Value rounds = json::Value::array();
    for (const Round& round : challenge.rounds) {
        rounds.push_back(object({
            {"items", kItems[static_cast<int>(round.items)]},
            {"obstacles", object({
                              {"centre", kCentre[round.obstacles.centre]},
                              {"spinning_traps", round.obstacles.inner},
                              {"shock_traps", round.obstacles.outer},
                          })},
            {"enemies", write_groups(round.groups, false)},
            {"allies", write_groups(round.allies, true)},
        }));
    }
    json::Value held = object({
        {"hero", kHeroes[static_cast<int>(rules.hero)]},
        {"time_limit", rules.time_limit},
        {"no_damage", rules.no_damage},
        {"health_drain", rules.health_drain},
        {"weapon_roulette", rules.weapon_roulette},
        {"weapon", weapon_name(rules.weapon)},
        {"turret", kTurret[static_cast<int>(rules.turret)]},
        {"obstacles", kModes[static_cast<int>(rules.obstacles)]},
        {"max_alive", rules.max_alive},
    });
    if (rules.music.planet != 0) held.set("music", object({{"planet", rules.music.planet}, {"track", rules.music.track}}));
    json::Value made = object({
                          {"format", kFormatName},
                          {"version", version_of(challenge)},
                          {"name", challenge.name},
                          {"author", challenge.author},
                          {"description", challenge.description},
                          {"rules", held},
                      });
    if (challenge.course) made.set("course", write_course(*challenge.course));
    else made.set("rounds", rounds);
    return json::dump(made, 2) + "\n";
}

int native_room(const Round& round, const Group& group) {
    const Native* native = find_native(group.oclass, group.level);
    if (!native) return kCountMax;
    int same = 0, ground = 0;
    for (const Group& other : round.groups) {
        if (&other == &group) continue;
        const Native* fighter = find_native(other.oclass, other.level);
        if (!fighter) continue;
        if (fighter->oclass == native->oclass) same += other.count;
        if (fighter->type >= 0 && fighter->type < 6) ground += other.count;
    }
    int room = native->most - same;
    if (native->type >= 0 && native->type < 6) room = std::min(room, kNativeGround - ground);
    return std::max(room, 0);
}

Obstacles obstacles_for(const Challenge& challenge, int index, const std::function<int(int)>& random) {
    Obstacles made;
    switch (challenge.rules.obstacles) {
        case ObstacleMode::Rounds: made = challenge.rounds[static_cast<std::size_t>(index)].obstacles; break;
        case ObstacleMode::Fixed: made = challenge.rounds[0].obstacles; break;
        case ObstacleMode::Shuffle:
            made.centre = random(3);
            made.inner = random(2) != 0;
            made.outer = random(2) != 0;
            break;
        case ObstacleMode::Off: break;
    }
    if (challenge.rules.turret == TurretMode::Always) made.centre = kCentreTurret;
    if (challenge.rules.turret == TurretMode::Never && made.centre == kCentreTurret) made.centre = 0;
    return made;
}

std::string group_name(const Group& group) {
    const Look* look = find_look(group.oclass, group.look);
    return look ? std::string(look->name) + " " + class_name(group.oclass) : class_name(group.oclass);
}

bool brings_crew(int oclass) { return oclass == kDropship; }

bool rides_along(int oclass) { return !sides_with_nobody(oclass) && !brings_crew(oclass) && oclass != kGunship; }

std::vector<Group> crew_of(const Group& ship) {
    if (!ship.crew.empty()) return ship.crew;
    std::vector<Group> usual(2);
    usual[0].oclass = 0x16E4;
    usual[1].oclass = 0x16BD;
    usual[1].count = 4;
    for (Group& each : usual) {
        each.level = kUsualCrewLevel;
        each.required = false;
    }
    return usual;
}

std::vector<Group> crew_one_by_one(const Group& ship) {
    std::vector<Group> kinds = crew_of(ship), list;
    for (bool more = true; more;) {
        more = false;
        for (Group& kind : kinds) {
            if (kind.count <= 0) continue;
            --kind.count;
            more = true;
            list.push_back(kind);
            list.back().count = 1;
        }
    }
    return list;
}

int heads_of(const Group& group) {
    if (!brings_crew(group.oclass)) return 1;
    return static_cast<int>(crew_one_by_one(group).size()) * group.loads + (group.leaves ? 0 : 1);
}

int enemy_count(const Round& round) {
    int count = 0;
    for (const Group& group : round.groups) count += group.count;
    return count;
}

Rules rules_in_force(const Rules& rules) {
    Rules held = rules;
    if (rules.hero != Hero::Ratchet) {
        held.weapon_roulette = false;
        held.weapon = -1;
        held.turret = TurretMode::Never;
    }
    if (rules.hero == Hero::None) held.no_damage = held.health_drain = false;
    return held;
}

std::string problem(const Challenge& challenge) {
    if (challenge.course) {
        if (challenge.rules.hero == Hero::None) return "A course needs a hero to run it.";
        return course_problem(*challenge.course);
    }
    if (challenge.rounds.empty()) return "It has no rounds.";
    const bool watched = challenge.rules.hero == Hero::None;
    if (watched) {
        const auto& allies = challenge.rounds[0].allies;
        if (std::none_of(allies.begin(), allies.end(), [](const Group& ally) { return can_fall(ally.oclass); }))
            return "With no hero, round 1 needs an ally who fights, and not only turrets.";
    }
    for (std::size_t i = 0; i < challenge.rounds.size(); ++i) {
        const Round& round = challenge.rounds[i];
        const std::string where = "Round " + std::to_string(i + 1) + " ";
        bool required = false;
        int bosses = 0;
        for (const Group& group : round.groups) {
            const Native* native = find_native(group.oclass, group.level);
            // The arena counts its own fighters whatever the file says.
            required = required || group.required || native;
            if (native && native->boss >= 0) ++bosses;
            if (watched && native && native->boss >= 0) return where + "has " + class_name(group.oclass) + ", who only fights a hero.";
            if (native && group.count > native_room(round, group))
                return where + "has more of " + class_name(group.oclass) + " than the arena keeps.";
        }
        if (!required) return where + "has nothing to defeat.";
        if (bosses > 1) return where + "has two of the arena's bosses.";
    }
    return "";
}

Challenge new_challenge() {
    Challenge challenge;
    Round round;
    round.groups.push_back(group(0x16BD, 4));
    challenge.rounds.push_back(round);
    return challenge;
}

Challenge new_course_challenge() {
    Challenge challenge;
    challenge.name = "New course";
    challenge.course = new_course();
    return challenge;
}

const std::vector<Challenge>& examples() {
    static const std::vector<Challenge> made = [] {
        std::vector<Challenge> list;

        Challenge invasion;
        invasion.name = "Tyhrranoid Invasion";
        invasion.author = "Annihilation Creator";
        invasion.description = "The organic ones, the tigers, and then the robots.";
        invasion.rounds.resize(4);
        invasion.rounds[0].groups = {group(0x16BD, 6)};
        invasion.rounds[1].groups = {group(0x16BD, 4), group(0x16E5, 2, 3)};
        invasion.rounds[1].groups[0].look = 0x1ED8;
        invasion.rounds[1].groups[1].look = 0x1F04;
        invasion.rounds[1].obstacles.inner = true;
        invasion.rounds[2].groups = {group(0x16E5, 4), group(0x16BD, 4, 5)};
        invasion.rounds[2].items = Items::Crates;
        invasion.rounds[2].obstacles.centre = 1;
        invasion.rounds[3].groups = {group(0x18A2, 1), group(0x16BD, 6, 6)};
        for (Group& each : invasion.rounds[3].groups) each.look = each.oclass == 0x18A2 ? 0x1F03 : 0x1BA0;
        invasion.rounds[3].items = Items::Special;
        list.push_back(invasion);

        Challenge robots;
        robots.name = "Robots' Reunion";
        robots.author = "Annihilation Creator";
        robots.description = "The arena's own fighters meet their relatives. No turret to help.";
        robots.rules.turret = TurretMode::Never;
        robots.rules.obstacles = ObstacleMode::Shuffle;
        robots.rounds.resize(3);
        robots.rounds[0].groups = {group(0x19D2, 6), group(0x1619, 2)};
        robots.rounds[1].groups = {group(0x195E, 3), group(0x1625, 3, 4)};
        robots.rounds[1].items = Items::Crates;
        robots.rounds[2].groups = {group(0x19BE, 2), group(0x162B, 2), group(0x1619, 3, 5)};
        list.push_back(robots);

        Challenge mixed;
        mixed.name = "Galaxy Gathering";
        mixed.author = "Annihilation Creator";
        mixed.description = "Several planets in every round.";
        mixed.rounds.resize(3);
        mixed.rounds[0].groups = {group(0x16AD, 3), group(0x16BD, 3), group(0x1625, 2, 3)};
        mixed.rounds[1].groups = {group(0x1969, 2), group(0x1B6C, 2), group(0x1BF6, 2, 4)};
        mixed.rounds[1].items = Items::Crates;
        mixed.rounds[2].groups = {group(0x1E02, 3), group(0x1AB8, 2), group(0x1B29, 2, 3)};
        mixed.rounds[2].items = Items::Special;
        list.push_back(mixed);

        Challenge mutiny;
        mutiny.name = "Ranger Mutiny";
        mutiny.author = "Annihilation Creator";
        mutiny.description = "Some of the Galactic Rangers have changed sides. Not all of them.";
        mutiny.rounds.resize(3);
        mutiny.rounds[0].groups = {group(0x1A92, 3)};
        mutiny.rounds[1].groups = {group(0x1B29, 2), group(0x1A92, 3, 4)};
        mutiny.rounds[1].items = Items::Crates;
        mutiny.rounds[2].groups = {group(0x16BD, 6), group(0x1A92, 3, 3), group(0x16E5, 2, 6)};
        mutiny.rounds[2].allies = {group(0x1A92, 2)};
        mutiny.rounds[2].allies[0].required = false;
        mutiny.rounds[2].items = Items::Special;
        list.push_back(mutiny);

        Challenge friends;
        friends.name = "Strange Friends";
        friends.author = "Annihilation Creator";
        friends.description = "Tyhrranoids and robots, on your side for once.";
        friends.rounds.resize(3);
        friends.rounds[0].groups = {group(0x16BD, 6)};
        friends.rounds[0].allies = {group(0x16BD, 3)};
        friends.rounds[1].groups = {group(0x16E5, 3), group(0x16BD, 4, 5)};
        friends.rounds[1].allies = {group(0x195E, 2)};
        friends.rounds[1].items = Items::Crates;
        friends.rounds[2].groups = {group(0x1A92, 4), group(0x1B29, 1)};
        friends.rounds[2].allies = {group(0x18A2, 2), group(0x1A92, 2)};
        friends.rounds[2].items = Items::Special;
        for (Round& each : friends.rounds)
            for (Group& ally : each.allies) ally.required = false;
        list.push_back(friends);

        Challenge raid;
        raid.name = "Air Raid";
        raid.author = "Annihilation Creator";
        raid.description = "Dropships, gunships, and whoever they bring.";
        raid.rounds.resize(3);
        raid.rounds[0].groups = {group(0x1A90, 1)};
        raid.rounds[1].groups = {group(0x1A90, 1), group(0x19B1, 1, 10)};
        raid.rounds[1].items = Items::Crates;
        raid.rounds[2].groups = {group(0x1A90, 2), group(0x16E5, 2, 6)};
        raid.rounds[2].items = Items::Special;
        list.push_back(raid);

        Challenge giant;
        giant.name = "Giant Among Rangers";
        giant.author = "Annihilation Creator";
        giant.description = "You are giant Clank. They have been warned.";
        giant.rules.hero = Hero::GiantClank;
        giant.rounds.resize(3);
        giant.rounds[0].groups = {group(0x16BD, 6)};
        giant.rounds[1].groups = {group(0x1A92, 3), group(0x16E5, 2, 6)};
        giant.rounds[1].items = Items::Crates;
        giant.rounds[2].groups = {group(0x18A2, 1), group(0x1A92, 4, 8)};
        giant.rounds[2].items = Items::Crates;
        list.push_back(giant);

        Challenge stand;
        stand.name = "The Rangers' Stand";
        stand.author = "Annihilation Creator";
        stand.description = "Nothing to do but watch: the Galactic Rangers against all comers.";
        stand.rules.hero = Hero::None;
        stand.rounds.resize(3);
        stand.rounds[0].groups = {group(0x16BD, 8)};
        stand.rounds[0].allies = {group(0x1A92, 6)};
        stand.rounds[1].groups = {group(0x16E5, 3), group(0x18A2, 2, 4)};
        stand.rounds[1].allies = {group(0x1A92, 2), group(0x1B29, 1)};
        stand.rounds[2].groups = {group(0x1BC5, 1)};
        stand.rounds[2].allies = {group(0x1A92, 6)};
        stand.rounds[2].allies[0].damage = 2.0f;
        for (Round& each : stand.rounds)
            for (Group& ally : each.allies) ally.required = false;
        list.push_back(stand);
        list.push_back(over_the_lava());

        Challenge bosses;
        bosses.name = "Boss Rush";
        bosses.author = "Annihilation Creator";
        bosses.description = "One after the other. Give them more health if they fall too fast.";
        for (const int boss : {0x1A1C, 0x1BC5, 0x1A0A, 0x1A13, 0x1AFD}) {
            Round round;
            round.groups = {group(boss, 1)};
            round.items = Items::Crates;
            bosses.rounds.push_back(round);
        }
        list.push_back(bosses);
        return list;
    }();
    return made;
}

}  // namespace annihilation
