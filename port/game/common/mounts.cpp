// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors

#include "mounts.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <fstream>
#include <map>
#include <numbers>

#include "common/json.h"
#include "common/log.h"

namespace fs = std::filesystem;

namespace openrac::mounts {

namespace {

// What mount.py writes, and the class numbers and sizes the game has room for.
constexpr int kFormat = 1;
constexpr int kClassNumbers = 0x2800;
constexpr std::uint32_t kLeastClass = 0x48;
constexpr std::uint32_t kMostClass = 4u << 20;

// The games that can be mounted, by their number.
constexpr std::array kGames = {"rac1", "rac2", "rac3"};

std::vector<Mount> g_mounts;
// The data of the classes used so far, by number: the numbers of two games are never the same.
std::map<int, std::vector<std::uint8_t>> g_data;

// Returns a member that is a number, `fallback` for one that is not there or not finite.
float number(const json::Value& of, std::string_view key, float fallback = 0.0f) {
    const auto value = static_cast<float>(of[key].number(fallback));

    return std::isfinite(value) ? value : fallback;
}

int whole(const json::Value& of, std::string_view key, int fallback = 0) {
    const double value = of[key].number(fallback);

    return value >= -1e9 && value <= 1e9 ? static_cast<int>(value) : fallback;
}

float radians(float degrees) { return degrees * std::numbers::pi_v<float> / 180.0f; }

// Reads a colour written as "rrggbb" into the game's order, as bright as its flashes are.
std::uint32_t colour(const std::string& text) {
    std::uint32_t rgb = 0xFFFFFF;

    if (text.size() == 6) {
        std::from_chars(text.data(), text.data() + text.size(), rgb, 16);
    }

    return 0x84000000u | (rgb & 0xFFu) << 16 | (rgb & 0xFF00u) | (rgb >> 16 & 0xFFu);
}

// What a side's own value is: one of the list of two, a foe's and a friend's, or the one value both have.
const json::Value& of_side(const json::Value& from, int side) {
    return from.items().empty() ? from : from[static_cast<std::size_t>(side)];
}

// Reads which parts of a model are drawn: a list of their numbers, as a bit for each.
int parts_of(const json::Value& from) {
    int parts = 0;

    for (const json::Value& part : from["parts"].items()) {
        const double number = part.number(-1.0);

        parts |= number >= 0.0 && number < 15.0 ? 1 << static_cast<int>(number) : 0;
    }

    return parts;
}

// Reads what only an attack with shots has.
void read_shots(const json::Value& from, openrac_creature_attack& out) {
    for (const json::Value& frame : from["shots"].items()) {
        if (out.shot_count < OPENRAC_ATTACK_SHOTS) {
            out.shots[out.shot_count++] = static_cast<float>(frame.number());
        }
    }

    out.speed = std::max(1.0f, number(from, "speed", 20.0f));
    out.spread = radians(number(from, "spread"));
    out.strays = std::clamp(number(from, "strays"), 0.0f, 1.0f);
    out.missile = whole(from, "missile");
    out.look = whole(from, "look");
    out.flash = number(from, "flash");

    for (int side = 0; side < OPENRAC_SIDES; ++side) {
        out.colour[side] = static_cast<int>(
            std::clamp(of_side(from["colour"], side).number(-1.0), -1.0, 15.0)
        );
        out.light[side] = colour(of_side(from["light"], side).string());
    }
}

openrac_creature_leap read_leap(const json::Value& from) {
    openrac_creature_leap out{};

    out.speed = number(from, "speed");
    out.rise = number(from, "rise");
    out.aside = number(from, "aside");
    out.near = number(from, "near");
    out.from = number(from, "from");
    out.lands = number(from, "lands");
    out.highest = std::clamp(number(from, "highest"), out.from, std::max(out.from, out.lands));
    return out;
}

openrac_creature_step read_step(const json::Value& from) {
    return {number(from, "speed"), number(from, "from"), number(from, "to")};
}

// Reads an attack. False for a kind this version does not know.
bool read_attack(const json::Value& from, openrac_creature_attack& out) {
    const std::string& kind = from["kind"].string();

    out = {};

    if (kind == "melee") {
        out.kind = OPENRAC_ATTACK_MELEE;
    } else if (kind == "shot") {
        out.kind = OPENRAC_ATTACK_SHOT;
        read_shots(from, out);
    } else {
        return false;
    }

    out.before = whole(from, "before");
    out.action = whole(from, "action");
    out.above = whole(from["above"], "plays", -1);
    out.above_then = whole(from["above"], "then", -1);
    out.follows = from["follows"].boolean(false) ? 1 : 0;
    out.often = std::max(whole(from, "often", 1), 1);
    out.then = whole(from, "then");
    out.taunt = whole(from, "taunt");
    out.joint = whole(from, "joint");
    out.other = whole(from, "other", -1);
    out.held = from["held"].boolean(false) ? 1 : 0;
    out.near = number(from, "near");
    out.reach = number(from, "reach", 1.0f);
    out.angle = radians(number(from, "angle", 30.0f));
    out.from = number(from, "from");
    out.to = number(from, "to");
    out.radius = number(from, "radius", 0.5f);
    out.damage = number(from, "damage", 1.0f);
    out.push = number(from, "push");
    out.back = number(from, "back");
    out.leap = read_leap(from["leap"]);
    out.leap_after = read_leap(from["leap_after"]);
    out.step = read_step(from["step"]);
    out.step_after = read_step(from["step_after"]);
    const json::Value& dash = from["dash"];

    out.dash = number(dash, "speed");
    out.dash_gain = number(dash, "acceleration", 40.0f);
    out.dash_from = number(dash, "from");
    out.dash_to = number(dash, "to");
    out.dash_follows = dash["follows"].boolean(false) ? 1 : 0;
    out.repeats = std::max(1, whole(from, "repeats", 1));
    out.zap = number(from["zap"], "length");
    out.zap_colour = colour(from["zap"]["light"].string());
    // Written in frames, of two ticks each, as all that is in a definition.
    const json::Value& rest = from["rest"];

    out.rest_least = std::max(0, static_cast<int>(rest[std::size_t{0}].number(10.0) * 2.0));
    out.rest_most =
        std::max(out.rest_least, static_cast<int>(rest[std::size_t{1}].number(25.0) * 2.0));
    return out.action > 0 || out.above >= 0;
}

openrac_creature read_creature(const json::Value& from) {
    openrac_creature out{};
    const json::Value& body = from["body"];
    const json::Value& move = from["move"];
    const json::Value& sight = from["sight"];
    const json::Value& scale = from["scale"];

    out.scale[0] = static_cast<float>(scale[std::size_t{0}].number(1.0));
    out.scale[1] = static_cast<float>(scale[std::size_t{1}].number(out.scale[0]));
    out.health = std::max(1.0f, number(from, "health", 1.0f));
    const std::string& dies = from["dies"].string();

    out.dies = dies == "explodes"   ? OPENRAC_DIES_EXPLODES
               : dies == "splashes" ? OPENRAC_DIES_SPLASHES
                                    : OPENRAC_DIES_FADES;
    out.splash = number(from, "splash", 1.0f);
    out.splash_colour = colour(from["splash_light"].string());
    out.parts = parts_of(from);

    for (int side = 0; side < OPENRAC_SIDES; ++side) {
        out.palette[side] = static_cast<int>(
            std::clamp(of_side(from["palette"], side).number(0.0), 0.0, 15.0)
        );
    }

    out.radius = number(body, "radius", 0.5f);
    out.height = number(body, "height", 1.0f);
    out.step = number(body, "step", 0.5f);
    out.drop = number(body, "drop", 1.0f);
    out.speed = number(move, "speed", 3.0f);
    out.roams = number(move, "roams", out.speed * 0.5f);
    out.acceleration = number(move, "acceleration", 16.0f);
    out.turn = number(move, "turn", 6.28f);
    out.turn_acceleration = number(move, "turn_acceleration", 31.4f);
    out.keeps = number(move, "keeps");
    out.retreats = number(move, "retreats");
    const json::Value& circles = move["circles"];
    const json::Value& waits = circles["waits"];

    out.circles_near = number(circles, "near");
    out.circles_far = std::max(out.circles_near, number(circles, "far"));
    out.waits_least = std::max(0, static_cast<int>(waits[std::size_t{0}].number(0.0) * 2.0));
    out.waits_most =
        std::max(out.waits_least, static_cast<int>(waits[std::size_t{1}].number(30.0) * 2.0));
    const json::Value& flies = from["flies"];

    out.flies = flies.is_object() ? 1 : 0;
    out.hover = number(flies, "height", 1.0f);
    out.follows_up = flies["over"].is_number() ? 1 : 0;
    out.over = number(flies, "over");
    out.leans = radians(number(flies, "leans"));
    out.sight = number(sight, "range", 20.0f);
    out.sight_height = number(sight, "height", 10.0f);
    out.holds = whole(from["holds"], "number");
    out.holds_joint = whole(from["holds"], "joint");
    out.holds_parts = parts_of(from["holds"]);
    std::fill(std::begin(out.upper_plays), std::end(out.upper_plays), std::int8_t{-1});
    std::size_t sequence = 0;

    // Which sequence of its upper half goes with each of its own.
    for (const json::Value& plays : from["holds"]["plays"].items()) {
        if (sequence < OPENRAC_CREATURE_SEQUENCES) {
            out.upper_plays[sequence++] =
                static_cast<std::int8_t>(std::clamp(plays.number(-1.0), -1.0, 127.0));
            out.upper = 1;
        }
    }

    for (const json::Value& action : from["fidgets"].items()) {
        if (out.fidget_count < OPENRAC_CREATURE_FIDGETS) {
            out.fidgets[out.fidget_count++] = static_cast<int>(action.number());
        }
    }

    for (const json::Value& attack : from["attacks"].items()) {
        if (out.attack_count < OPENRAC_CREATURE_ATTACKS
            && read_attack(attack, out.attacks[out.attack_count])) {
            ++out.attack_count;
        }
    }

    return out;
}

openrac_missile read_missile(const json::Value& from) {
    openrac_missile out{};
    const json::Value& homes = from["homes"];
    const json::Value& rises = homes["rises"];
    const json::Value& dives = homes["dives"];
    const std::string& trail = from["trail"].string();
    const std::string& tint = from["trail_light"].string();

    out.scale = number(from, "scale", 1.0f);
    out.size = std::max(0.1f, number(from, "size", 0.3f));
    out.blast = number(from, "blast");
    out.life = std::clamp(number(from, "life", 3.0f), 0.1f, 60.0f);
    out.gravity = number(from, "gravity");
    out.lands = number(from, "lands");
    out.acceleration = number(homes, "acceleration", 40.0f);
    out.turn = radians(number(homes, "turn"));
    out.climbs = number(homes, "climbs");
    out.rise_within = number(rises, "within");
    out.rise_climbs = number(rises, "climbs");
    out.rise_speed = number(rises, "speed", 10.0f);
    out.rise_turn = radians(number(rises, "turn", 180.0f));
    out.dive_within = number(dives, "within");
    out.dive_speed = number(dives, "speed", 30.0f);
    out.rolls = radians(number(from, "rolls"));
    out.tumbles = radians(number(from, "tumbles"));
    out.burst = number(from, "burst");
    out.splash = number(from, "splash");
    out.splash_colour = colour(from["splash_light"].string());
    out.trail = trail == "smoke"   ? OPENRAC_TRAIL_SMOKE
                : trail == "flame" ? OPENRAC_TRAIL_FLAME
                : trail == "glow"  ? OPENRAC_TRAIL_GLOW
                                   : OPENRAC_TRAIL_NONE;
    out.trail_size = number(from, "trail_size", 1.0f);
    out.trail_colour = colour(tint.empty() ? "808080" : tint);
    out.glow = number(from, "glow");
    out.glow_colour = colour(from["light"].string());
    out.behind = number(from, "behind");
    return out;
}

// Reads a class of the list. False for one that does not fit in the `bytes` of classes.bin.
bool read_class(const json::Value& from, std::uintmax_t bytes, Class& out) {
    out.oclass = whole(from, "class", -1);
    out.number = whole(from, "number", -1);
    out.level = whole(from, "level", -1);
    const int at = whole(from, "at", -1), size = whole(from, "size", -1);

    out.joints = whole(from, "joints");
    out.sequences = whole(from, "sequences");
    out.kind = from["kind"].string();
    out.name = from["name"].string();

    if (out.oclass < 0 || out.number <= 0 || out.number >= kClassNumbers || out.level < 0 || at < 0
        || size < static_cast<int>(kLeastClass) || size > static_cast<int>(kMostClass)
        || static_cast<std::uintmax_t>(at) + static_cast<std::uintmax_t>(size) > bytes) {
        return false;
    }

    out.at = static_cast<std::uint32_t>(at);
    out.size = static_cast<std::uint32_t>(size);

    if (from["mind"].is_object()) {
        out.creature = read_creature(from["mind"]);
    }

    if (from["missile"].is_object()) {
        out.missile = read_missile(from["missile"]);
    }

    return true;
}

// Returns the data of `of`, read when it is first asked for; empty when it cannot be.
const std::vector<std::uint8_t>& class_data(const Mount& mount, const Class& of) {
    const auto found = g_data.find(of.number);

    if (found != g_data.end()) {
        return found->second;
    }

    std::vector<std::uint8_t> bytes(of.size);
    std::ifstream file(mount.folder / "classes.bin", std::ios::binary);

    file.seekg(of.at);
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));

    if (!file) {
        log::warn("class {} of the mounted {} cannot be read", of.oclass, mount.game);
        bytes.clear();
    }

    return g_data.emplace(of.number, std::move(bytes)).first->second;
}

}  // namespace

bool read(const fs::path& folder, const fs::path& games_root, Mount& out, std::string& error) {
    json::Value root;

    if (!json::parse_file((folder / "mount.json").string(), root, error)) {
        return false;
    }

    out = {};
    out.game = root["game"].string();
    const auto game = std::find(kGames.begin(), kGames.end(), out.game);

    if (whole(root, "format") != kFormat || game == kGames.end()) {
        error = "made by another version of mount.py";
        return false;
    }

    std::error_code none;
    const std::uintmax_t bytes = fs::file_size(folder / "classes.bin", none);

    if (none) {
        error = "classes.bin is missing";
        return false;
    }

    out.title = root["title"].string();
    out.version = root["version"].string();
    out.level = OPENRAC_MOUNT_LEVEL + 1 + static_cast<int>(game - kGames.begin());
    out.folder = folder;
    const std::string& named = root["levels"].string();
    out.levels = !named.empty()
                     ? fs::path(std::u8string(named.begin(), named.end()))
                     : games_root / out.game / "data" / "port" / out.version;

    for (const json::Value& entry : root["classes"].items()) {
        Class of;

        if (!read_class(entry, bytes, of)) {
            error = "a class is not in classes.bin";
            return false;
        }

        out.classes.push_back(std::move(of));
    }

    std::ranges::sort(out.classes, {}, &Class::number);

    if (std::ranges::adjacent_find(out.classes, {}, &Class::number) != out.classes.end()) {
        error = "two classes have one number";
        return false;
    }

    return true;
}

void mount_all(const fs::path& data, const fs::path& games_root) {
    g_mounts.clear();
    g_data.clear();

    for (const char* game : kGames) {
        const fs::path folder = data / "mounts" / game;
        std::error_code none;

        if (data.empty() || !fs::is_regular_file(folder / "mount.json", none)) {
            continue;
        }

        Mount mount;
        std::string why;

        if (!read(folder, games_root, mount, why)) {
            log::warn("{} is not mounted: {}", game, why);
        } else if (!fs::is_directory(mount.levels, none)) {
            log::warn("{} is not mounted: its levels are not in {}", game, mount.levels.string());
        } else {
            log::info("{} is mounted: {} classes", mount.title, mount.classes.size());
            g_mounts.push_back(std::move(mount));
        }
    }
}

const std::vector<Mount>& all() { return g_mounts; }

const Mount* of_level(int level) {
    const auto found = std::ranges::find(g_mounts, level, &Mount::level);

    return found != g_mounts.end() ? &*found : nullptr;
}

const Class* find_class(const Mount& mount, int number) {
    const auto found = std::ranges::lower_bound(mount.classes, number, {}, &Class::number);

    return found != mount.classes.end() && found->number == number ? &*found : nullptr;
}

}  // namespace openrac::mounts

extern "C" int openrac_game_mounted_class(int oclass, int level, openrac_mounted_class* out) {
    using namespace openrac::mounts;
    const Mount* mount = of_level(level);
    const Class* of = mount != nullptr ? find_class(*mount, oclass) : nullptr;

    if (of == nullptr) {
        return 0;
    }

    const std::vector<std::uint8_t>& data = class_data(*mount, *of);

    if (data.empty()) {
        return 0;
    }

    out->data = data.data();
    out->data_size = static_cast<std::uint32_t>(data.size());
    out->creature = of->creature ? &*of->creature : nullptr;
    out->missile = of->missile ? &*of->missile : nullptr;
    return 1;
}
