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
#include <numeric>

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

// "x", "-y": 1 to 3, less than 0 for against the axis. Without one it is x.
int axis_of(std::string_view name) {
    const int axis = name.ends_with('y') ? 2 : name.ends_with('z') ? 3 : 1;

    return name.starts_with('-') ? -axis : axis;
}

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

// What a side's own value is: one of the list, a foe's, a friend's and a neutral one's, or the one value all have.
// Without its own a neutral one has a foe's.
const json::Value& of_side(const json::Value& from, int side) {
    const auto at = static_cast<std::size_t>(side);

    return from.items().empty() ? from : from[at < from.items().size() ? at : 0];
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

// Reads a thing it holds. False for none.
bool read_held(const json::Value& from, openrac_creature_held& out) {
    const json::Value& spins = from["spins"];

    out.number = whole(from, "number");
    out.joint = whole(from, "joint");
    out.sequence = whole(from, "sequence", -1);
    out.trails = number(from, "trails");
    out.until = number(from, "until");
    out.above = from["above"].boolean(false) ? 1 : 0;
    out.parts = parts_of(from);
    out.scale = number(from, "scale", 1.0f);

    for (const char axis : from["turned"].string()) {
        out.turned |= axis >= 'x' && axis <= 'z' ? 1 << (axis - 'x') : 0;
    }

    for (std::size_t k = 0; k < 3; ++k) {
        out.at[k] = static_cast<float>(from["at"][k].number(0.0));
    }

    for (std::size_t k = 0; k < 2; ++k) {
        out.spins[k] = radians(
            static_cast<float>((spins.items().empty() ? spins : spins[k]).number(0.0))
        );
    }

    return out.number != 0;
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

    for (std::size_t k = 0; k < 2; ++k) {
        out.sweeps[k] = radians(static_cast<float>(from["sweeps"][k].number(0.0)));
    }

    out.barrel = from["barrel"].is_string() || out.strays > 0.0f ? axis_of(from["barrel"].string()) : 0;
    out.missile = whole(from, "missile");
    out.brings_most = whole(from["brings"], "most", 3);
    out.brings_speed = number(from["brings"], "speed");
    out.brings_up = radians(number(from["brings"], "up"));

    for (const json::Value& oclass : from["brings"]["classes"].items()) {
        if (out.brings_count < OPENRAC_ATTACK_BRINGS) {
            out.brings[out.brings_count++] = static_cast<int>(oclass.number());
        }
    }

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
    out.start = number(from, "start");
    out.ends = number(from, "ends");
    out.walks = from["walks"].boolean(false) ? 1 : 0;
    out.health_least = static_cast<float>(from["health"][std::size_t{0}].number(0.0));
    out.health_most = static_cast<float>(from["health"][std::size_t{1}].number(1.0));
    out.turn = std::clamp(whole(from, "turn", -1), -1, OPENRAC_CREATURE_ATTACKS - 1);

    for (const json::Value& mark : from["at_health"].items()) {
        if (out.mark_count < OPENRAC_ATTACK_MARKS) {
            out.marks[out.mark_count++] = static_cast<float>(mark.number());
        }
    }

    out.then = whole(from, "then");
    out.taunt = whole(from, "taunt");
    out.joint = whole(from, "joint");
    out.other = whole(from, "other", -1);

    for (std::size_t k = 0; k < 2; ++k) {
        const json::Value& held = from["held"].items().empty() ? from["held"] : from["held"][k];

        out.held[k] = held.boolean(false) ? 1
                                          : std::clamp(
                                                static_cast<int>(held.number(-1.0)) + 1, 0,
                                                OPENRAC_CREATURE_HELD
                                            );
    }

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
    out.step_in = read_step(from["step_in"]);
    const json::Value& dash = from["dash"];

    out.dash = number(dash, "speed");
    out.dash_gain = number(dash, "acceleration", 40.0f);
    out.dash_from = number(dash, "from");
    out.dash_to = number(dash, "to");
    out.dash_follows = dash["follows"].boolean(false) ? 1 : 0;
    out.repeats = std::max(1, whole(from, "repeats", 1));
    out.bolt = whole(from, "bolt", whole(from["zap"], "bolt", -1));
    out.bursts = number(from, "bursts");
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
    out.rises = number(flies, "rises", out.speed);
    out.hover = number(flies, "height", 1.0f);
    out.follows_up = flies["over"].is_number() ? 1 : 0;
    out.over = number(flies, "over");
    out.leans = radians(number(flies, "leans"));
    out.sight = number(sight, "range", 20.0f);
    out.sight_height = number(sight, "height", 10.0f);

    if (read_held(from["holds"], out.held[0])) {
        out.held_count = 1;

        for (const json::Value& also : from["holds"]["also"].items()) {
            if (out.held_count < OPENRAC_CREATURE_HELD && read_held(also, out.held[out.held_count])) {
                ++out.held_count;
            }
        }
    }

    for (int part = 0; part < OPENRAC_CREATURE_PARTS; ++part) {
        out.sheds[part] = number(from["sheds"], std::to_string(part));
    }

    out.notices = whole(from["notices"], "action");
    out.notices_often = number(from["notices"], "often", 1.0f);
    out.jumps = whole(from, "jumps");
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

    out.tints = std::max(1, whole(from, "tints", 1));

    for (const json::Value& blade : from["blades"].items()) {
        if (out.blade_count < OPENRAC_CREATURE_BLADES) {
            out.blades[out.blade_count++] = {
                whole(blade, "bolt", -1), whole(blade, "from"), whole(blade, "to"),
                number(blade, "length"), number(blade, "draws")
            };
        }
    }

    return out;
}

// Reads a colour written as "rrggbbaa" into the game's order, 80 for all of its alpha.
std::uint32_t clear_colour(const std::string& text, std::uint32_t fallback) {
    std::uint32_t rgba = 0;

    if (text.size() != 8
        || std::from_chars(text.data(), text.data() + text.size(), rgba, 16).ptr
               != text.data() + text.size()) {
        return fallback;
    }

    return rgba << 24 | (rgba & 0xFF00u) << 8 | (rgba >> 8 & 0xFF00u) | rgba >> 24;
}

// Reads two values: a list of them, or the one that both are.
void both(const json::Value& from, std::string_view key, float (&out)[2], float fallback = 0.0f) {
    const json::Value& of = from[key];

    for (std::size_t k = 0; k < 2; ++k) {
        const auto value =
            static_cast<float>((of.items().empty() ? of : of[k]).number(fallback));

        out[k] = std::isfinite(value) ? value : fallback;
    }
}

// Reads the colours of all sides, the first and the last; the last is the first's without the alpha
// when `vanishes` and it is not said, and otherwise the same.
void two_colours(
    const json::Value& from, std::string_view last, bool vanishes, std::uint32_t (&out)[OPENRAC_SIDES][2]
) {
    for (int side = 0; side < OPENRAC_SIDES; ++side) {
        out[side][0] = clear_colour(of_side(from["colour"], side).string(), 0x80808080u);
        out[side][1] = clear_colour(
            of_side(from[last], side).string(), vanishes ? out[side][0] & 0xFFFFFFu : out[side][0]
        );
    }
}

int blend_of(const json::Value& from) {
    const std::string& blend = from["blend"].string();

    return blend == "normal"   ? OPENRAC_MIX_NORMAL
           : blend == "full"   ? OPENRAC_MIX_FULL
           : blend == "either" ? OPENRAC_MIX_EITHER
                               : OPENRAC_MIX_ADD;
}

openrac_bolt_layer read_layer(const json::Value& from) {
    openrac_bolt_layer out{};
    const std::string& shape = from["shape"].string();

    out.shape = shape == "ball"    ? OPENRAC_LAYER_BALL
                : shape == "plane" ? OPENRAC_LAYER_PLANE
                : shape == "arc"   ? OPENRAC_LAYER_ARC
                : shape == "trail" ? OPENRAC_LAYER_TRAIL
                                   : OPENRAC_LAYER_STRIP;
    out.picture = std::clamp(whole(from, "picture"), 0, 255);
    out.blend = blend_of(from);
    out.turned = from["turned"].boolean(false) ? 1 : 0;
    out.from = number(from, "from");
    out.to = number(from, "to", number(from, "at"));
    out.whole = from["at"].string() == "tail" || !from["from"].is_number() ? 1 : 0;

    // A ball is at its head, unless it is at its tail.
    if (out.shape == OPENRAC_LAYER_BALL) {
        out.whole = from["at"].string() == "tail" ? 1 : 0;
    }

    both(from, out.shape == OPENRAC_LAYER_BALL ? "size" : "width", out.width, 0.5f);
    both(from, "flickers", out.flickers);
    out.as_one = from["as_one"].boolean(false) ? 1 : 0;
    both(from, "shines", out.shines, 1.0f);
    two_colours(from, "colour_behind", false, out.colour);
    out.scroll = number(from, "scroll");
    out.repeats = number(from, "repeats", 1.0f);
    out.per = number(from, "per");
    out.turns_any = from["turns"].string() == "any" ? 1 : 0;
    out.turns = radians(number(from, "turns"));
    out.toward = number(from, "toward");
    out.times = std::clamp(whole(from, "times", 1), 1, 4);

    for (std::size_t corner = 0; corner < 4; ++corner) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            out.corners[corner][axis] =
                static_cast<float>(from["corners"][corner][axis].number(0.0));
        }
    }

    out.strays = number(from, "strays");
    out.copies = std::clamp(whole(from, "copies", 1), 1, 4);
    out.tapers = from["tapers"].boolean(false) ? 1 : 0;
    out.branches = std::clamp(whole(from, "branches"), 0, 8);
    out.overlaps = number(from, "overlaps");
    out.places = std::clamp(whole(from, "places", 10), 2, OPENRAC_BOLT_PLACES);
    both(from, "edges", out.edges);
    out.swings = from["swings"].boolean(false) ? 1 : 0;
    out.between = from["between"].boolean(false) ? 1 : 0;
    return out;
}

openrac_bolt_puff read_puff(const json::Value& from) {
    openrac_bolt_puff out{};
    const std::string& at = from["at"].string();
    const std::string& on = from["on"].string();
    float count[2];

    out.list = std::clamp(static_cast<int>(from["picture"][std::size_t{0}].number(0.0)), 0, 149);
    out.entry = std::clamp(static_cast<int>(from["picture"][std::size_t{1}].number(0.0)), 0, 31);
    out.among = std::clamp(whole(from, "among", 1), 1, 16);
    out.blend = blend_of(from);
    both(from, "count", count, 1.0f);
    out.count[0] = static_cast<int>(std::clamp(count[0], 0.0f, 200.0f));
    out.count[1] = static_cast<int>(std::clamp(count[1], count[0], 200.0f));
    out.rate = std::max(0.0f, number(from, "rate"));
    out.on = on == "wall"       ? OPENRAC_PUFF_ON_WALL
             : on == "somebody" ? OPENRAC_PUFF_ON_SOMEBODY
                                : OPENRAC_PUFF_ALWAYS;
    out.at = at == "tail"   ? OPENRAC_PUFF_TAIL
             : at == "ends" ? OPENRAC_PUFF_ENDS
             : at == "ring" ? OPENRAC_PUFF_RING
             : at == "way"  ? OPENRAC_PUFF_WAY
                            : OPENRAC_PUFF_HEAD;
    both(from, "along", out.along);
    out.ring = number(from, "ring");
    out.ring_turns = number(from, "ring_turns") * 2.0f * std::numbers::pi_v<float>;
    out.strays = number(from, "strays");
    two_colours(from, "colour_end", true, out.colour);
    both(from, "life", out.life, 0.2f);
    out.quick = number(from, "quick");
    both(from, "size", out.size, 0.5f);

    if (from["size_end"].is_number() || !from["size_end"].items().empty()) {
        both(from, "size_end", out.size_end);
    } else {
        std::copy(std::begin(out.size), std::end(out.size), std::begin(out.size_end));
    }

    out.spin = number(from, "spin") * 2.0f * std::numbers::pi_v<float>;
    both(from, "speed", out.speed);
    out.within = radians(number(from, "within", 180.0f));
    both(from, "up", out.up);
    both(from, "ahead", out.ahead);
    both(from, "bursts", out.bursts);
    both(from, "gathers", out.gathers);
    both(from, "after", out.after);
    out.ray = number(from, "ray");
    out.ray_behind = number(from, "ray_behind", 1.0f);
    out.gravity = number(from, "gravity");
    out.near = number(from, "near");
    return out;
}

void read_puffs(const json::Value& from, openrac_bolt_puffs& out) {
    for (const json::Value& puff : from.items()) {
        if (out.count < OPENRAC_BOLT_PUFFS) {
            out.puffs[out.count++] = read_puff(puff);
        }
    }
}

openrac_bolt read_bolt(const json::Value& from) {
    openrac_bolt out{};
    const json::Value& across = from["across"];
    const json::Value& path = from["path"];
    const json::Value& dome = from["dome"];

    for (const json::Value& speed : from["speeds"].items()) {
        if (out.speed_count < OPENRAC_BOLT_SPEEDS) {
            out.speeds[out.speed_count++] = {
                number(speed, "until"), number(speed, "head"), number(speed, "tail")
            };
        }
    }

    out.at_joint = from["tail"].string() == "joint" ? 1 : 0;
    out.life = std::clamp(number(from, "life"), 0.0f, 60.0f);
    out.ends = from["ends"].boolean(false) ? 1 : 0;
    out.size = number(from, "size");
    out.stays = from["stays"].boolean(false) ? 1 : 0;
    out.least = number(from, "least");
    out.through = from["through"].boolean(false) ? 1 : 0;
    out.level = number(from, "level");
    out.across = across.is_object() ? 1 : 0;
    out.across_from = number(across, "from");
    out.across_speed = number(across, "speed");
    out.across_to = number(across, "to");
    out.grows_from = number(from["grows"], "from", 1.0f);
    out.grows_speed = number(from["grows"], "speed");
    out.narrows_after = number(from["narrows"], "after");
    out.narrows_speed = number(from["narrows"], "speed");
    out.narrows_least = number(from["narrows"], "least");
    out.near_within = number(from["shrinks_near"], "within");
    out.near_to = number(from["shrinks_near"], "to", 1.0f);
    out.fades = number(from, "fades");
    const json::Value& swells = from["swells"];

    out.swell_step = std::max(0.0f, number(swells, "step"));

    for (const json::Value& size : swells["sizes"].items()) {
        if (out.swell_count < OPENRAC_BOLT_SWELLS) {
            out.swell_alphas[out.swell_count] = static_cast<float>(
                swells["alphas"][static_cast<std::size_t>(out.swell_count)].number(1.0)
            );
            out.swells[out.swell_count++] = static_cast<float>(size.number(1.0));
        }
    }

    out.charges = number(from, "charges");
    out.points = std::clamp(whole(path, "points", 8), 2, OPENRAC_BOLT_POINTS);
    out.bow = number(path, "bow");
    out.bow_turns = radians(number(path, "bow_turns"));
    out.far = number(path, "far");
    both(path, "sways", out.sways);
    both(path, "swings", out.swings);
    out.swings[0] = radians(out.swings[0]);
    out.swings[1] = radians(out.swings[1]);
    out.path_strays = number(path, "strays");
    out.holds = number(path, "holds");

    for (const json::Value& layer : from["layers"].items()) {
        if (out.layer_count < OPENRAC_BOLT_LAYERS) {
            out.layers[out.layer_count++] = read_layer(layer);
        }
    }

    read_puffs(from["leaves"], out.leaves);
    read_puffs(from["charge"], out.charge);
    read_puffs(from["muzzle"], out.muzzle);
    read_puffs(from["impact"], out.impact);
    read_puffs(from["touch"], out.touch);
    out.flash = whole(from["flash"], "bolt", -1);
    out.flash_size = number(from["flash"], "size", 1.0f);
    out.dome = number(dome, "size");

    for (int side = 0; side < OPENRAC_SIDES; ++side) {
        out.dome_colour[side] = clear_colour(of_side(dome["colour"], side).string(), 0x28808080u);
    }

    return out;
}

openrac_missile read_missile(const json::Value& from) {
    openrac_missile out{};
    const json::Value& homes = from["homes"];
    const json::Value& rises = homes["rises"];
    const json::Value& dives = homes["dives"];
    const json::Value& drops = from["drops"];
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
    out.starts_up = radians(number(homes, "up"));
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
    out.drops_from = number(drops, "from");
    out.drops_after = std::clamp(number(drops, "after", 2.0f), 0.1f, 10.0f);
    out.drops_ahead = number(drops, "ahead");
    out.drops_marks = std::clamp(number(drops, "marks", 1.0f), 0.1f, 10.0f);
    out.drops_size = number(drops, "mark", 0.8f);
    out.drops_strays = number(drops, "strays");
    out.drops_straight = std::clamp(number(drops, "straight"), 0.0f, 1.0f);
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

// Reads the bytes `text` has two hexadecimal digits for each of; none for another text.
std::vector<std::uint8_t> from_hex(const std::string& text) {
    std::vector<std::uint8_t> out(text.size() / 2);

    for (std::size_t i = 0; i < out.size(); ++i) {
        const char* const from = text.data() + 2 * i;
        const auto [end, error] = std::from_chars(from, from + 2, out[i], 16);

        if (error != std::errc{} || end != from + 2) {
            return {};
        }
    }

    return out;
}

// Reads what a match on a map needs: its mobys, and the words that they are given.
void read_match(const json::Value& from, Map& out) {
    out.match_host = whole(from, "host");
    out.nodes = whole(from, "nodes");

    for (const json::Value& entry : from["mobys"].items()) {
        const auto real = [&entry](std::size_t i) { return static_cast<float>(entry[i].number()); };
        const auto number = [&entry](std::size_t i) { return static_cast<std::int32_t>(entry[i].number()); };

        out.mobys.push_back({number(0),
                             {real(1), real(2), real(3)},
                             {real(4), real(5), real(6)},
                             real(7),
                             number(8),
                             {number(9), number(10), number(11)}});
    }

    for (const json::Value& entry : from["words"].items()) {
        const auto number = [&entry](std::size_t i) { return static_cast<std::int32_t>(entry[i].number()); };

        // The place of a word is a whole word's, and the game's own tables say how many there are.
        if (number(0) >= 0 && static_cast<std::size_t>(number(0)) < out.mobys.size() && number(1) >= 0
            && number(1) % 4 == 0) {
            out.words.push_back({number(0), number(1), number(2)});
        }
    }
}

// Reads what stands on a map for its siege. One with a unit that leads to none of them has no siege.
void read_siege(const json::Value& from, Map& out) {
    for (const json::Value& entry : from["nodes"].items()) {
        const auto real = [&entry](std::size_t i) { return static_cast<float>(entry[i].number()); };

        out.stations.push_back({{real(0), real(1), real(2)}, real(3), static_cast<std::int32_t>(entry[4].number())});
    }

    for (const json::Value& entry : from["units"].items()) {
        const auto real = [&entry](std::size_t i) { return static_cast<float>(entry[i].number()); };
        const auto number = [&entry](std::size_t i) { return static_cast<std::int32_t>(entry[i].number()); };

        out.units.push_back({number(0), number(1), number(2), number(3), {real(4), real(5), real(6)}, real(7), real(8),
                             real(9), real(10), real(11), real(12), number(13), number(14)});
    }

    const auto wrong = [&out](const openrac_siege_unit& unit) {
        return unit.team < 0 || unit.team > OPENRAC_SIEGE_WAITS
               || unit.node >= static_cast<std::int32_t>(out.stations.size())
               || unit.other >= static_cast<std::int32_t>(out.units.size());
    };

    if (out.stations.empty() || out.units.size() > OPENRAC_SIEGE_UNITS || std::ranges::any_of(out.units, wrong)) {
        out.stations.clear();
        out.units.clear();
    }
}

// Reads a map of `mount`'s list. False for one whose ground does not fit in the `bytes` of maps.bin.
bool read_map(const json::Value& from, const Mount& mount, std::uintmax_t bytes, Map& out) {
    out.level = whole(from, "level", -1);
    out.host = whole(from, "host", -1);
    out.name = from["name"].string();
    const int at = whole(from, "at", -1);
    std::uintmax_t end = at < 0 ? 0 : static_cast<std::uintmax_t>(at);

    for (std::size_t i = 0; i < out.parts.size(); ++i) {
        const double size = from["parts"][i].number();

        // No part is near this large; what is not a size is none.
        out.parts[i] = size > 0.0 && size < 0x10000000 ? static_cast<std::uint32_t>(size) : 0;
        end += out.parts[i];
    }

    if (out.level < 0 || out.level >= OPENRAC_MAP_NUMBERS || out.host <= 0 || at < 0 || out.parts[0] == 0
        || end > bytes) {
        return false;
    }

    out.number = mount.level * OPENRAC_MAP_NUMBERS + out.level;
    out.at = static_cast<std::uint32_t>(at);
    read_match(from["match"], out);
    read_siege(from["siege"], out);
    out.settings = from_hex(from["settings"].string());
    out.lights = from_hex(from["lights"].string());

    for (std::size_t i = 0; i < out.start.size(); ++i) {
        out.start[i] = static_cast<float>(from["start"][i].number());
    }

    for (std::size_t i = 0; i < out.plan.size(); ++i) {
        out.plan[i] = static_cast<float>(from["plan"][i].number());
    }

    const std::string folder = "level_" + std::string(out.level < 10 ? "0" : "") + std::to_string(out.level);
    const std::u8string scenery = (mount.levels / folder).u8string();

    out.scenery.assign(scenery.begin(), scenery.end());
    return true;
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

    for (const json::Value& bolt : root["bolts"].items()) {
        out.bolts.push_back(read_bolt(bolt));
    }

    for (const json::Value& entry : root["maps"].items()) {
        const std::uintmax_t grounds = fs::file_size(folder / "maps.bin", none);
        Map map;

        if (none || !read_map(entry, out, grounds, map)) {
            error = "a map is not in maps.bin";
            return false;
        }

        out.maps.push_back(std::move(map));
    }

    for (const json::Value& kept : root["keeps"].items()) {
        out.keeps.push_back(static_cast<std::int32_t>(kept.number()));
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
            log::info("{} is mounted: {} classes, {} maps", mount.title, mount.classes.size(), mount.maps.size());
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

const Map* find_map(int number) {
    const Mount* mount = of_level(number / OPENRAC_MAP_NUMBERS);

    if (mount == nullptr) {
        return nullptr;
    }

    const auto found = std::ranges::find(mount->maps, number, &Map::number);

    return found != mount->maps.end() ? &*found : nullptr;
}

}  // namespace openrac::mounts

extern "C" int openrac_game_match_map(int place) {
    for (const openrac::mounts::Mount& mount : openrac::mounts::all()) {
        for (const openrac::mounts::Map& map : mount.maps) {
            if (map.match_host != 0 && place-- == 0) {
                return map.number;
            }
        }
    }

    return 0;
}

extern "C" const openrac_siege* openrac_game_mounted_siege(int number) {
    static std::map<int, openrac_siege> known;
    const openrac::mounts::Map* map = openrac::mounts::find_map(number);

    if (map == nullptr || map->units.empty()) {
        return nullptr;
    }

    openrac_siege& siege = known[number];

    siege = {map->stations.data(), static_cast<std::int32_t>(map->stations.size()), map->units.data(),
             static_cast<std::int32_t>(map->units.size())};
    return &siege;
}

extern "C" int openrac_game_mounted_map(int number, openrac_mounted_map* out) {
    using namespace openrac::mounts;
    // What maps.bin has of the map asked for last, which is all that is needed at a time.
    static std::vector<std::uint8_t> ground;
    static int ground_of = 0;
    const Map* map = find_map(number);

    if (map == nullptr) {
        return 0;
    }

    const Mount& mount = *of_level(number / OPENRAC_MAP_NUMBERS);

    if (ground_of != number) {
        std::ifstream file(mount.folder / "maps.bin", std::ios::binary);

        ground.resize(std::accumulate(map->parts.begin(), map->parts.end(), std::size_t{0}));
        file.seekg(map->at);
        file.read(reinterpret_cast<char*>(ground.data()), static_cast<std::streamsize>(ground.size()));
        ground_of = file ? number : 0;
    }

    if (ground_of == 0) {
        openrac::log::warn("the ground of {} cannot be read", map->name);
        return 0;
    }

    *out = {};
    out->number = number;
    out->host = map->host;
    out->name = map->name.c_str();
    out->scenery = map->scenery.c_str();
    out->ground = ground.data();
    out->ground_size = map->parts[0];
    out->sky = out->ground + out->ground_size;
    out->sky_size = map->parts[1];
    out->cuboids = out->sky + out->sky_size;
    out->cuboids_size = map->parts[2];
    out->paths = out->cuboids + out->cuboids_size;
    out->paths_size = map->parts[3];
    out->plan = map->parts[4] == OPENRAC_PLAN_SIZE * OPENRAC_PLAN_SIZE / 2 ? out->paths + out->paths_size : nullptr;
    std::ranges::copy(map->plan, out->plan_square);
    out->settings = map->settings.data();
    out->settings_size = static_cast<std::uint32_t>(map->settings.size());
    out->lights = map->lights.data();
    out->lights_size = static_cast<std::uint32_t>(map->lights.size());
    std::ranges::copy(map->start, out->start);
    out->keeps = mount.keeps.data();
    out->keep_count = static_cast<std::int32_t>(mount.keeps.size());
    out->match_host = map->match_host;
    out->nodes = map->nodes;
    out->mobys = map->mobys.data();
    out->moby_count = static_cast<std::int32_t>(map->mobys.size());
    out->words = map->words.data();
    out->word_count = static_cast<std::int32_t>(map->words.size());
    return 1;
}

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

extern "C" const openrac_bolt* openrac_game_bolt(int level, int index) {
    const openrac::mounts::Mount* mount = openrac::mounts::of_level(level);

    return mount != nullptr && index >= 0 && static_cast<std::size_t>(index) < mount->bolts.size()
               ? &mount->bolts[static_cast<std::size_t>(index)]
               : nullptr;
}
