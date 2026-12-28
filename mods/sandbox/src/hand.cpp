#include "hand.hpp"

#include <algorithm>
#include <cmath>

namespace sandbox {
namespace {

constexpr float kSees = 150.0f, kReaches = 120.0f;     // units
constexpr float kNotch = 0.2617994f;                   // of the wheel: 15 degrees
constexpr float kLiftNotch = 0.5f, kLiftMost = 60.0f, kSizeNotch = 1.1f, kOffMost = 6.0f;
constexpr float kBeside = 3.0f;
constexpr float kLabels = 90.0f, kLabelUp = 1.6f;      // units: how far a spawner says what it does, and how high over it
constexpr std::uint32_t kText = 0xFFCC66FF, kBright = 0xFFFFFFFF, kFound = 0xFFCC66D0, kTaken = 0x8CE08CE0;
constexpr float kPlain = 0.72f, kSmall = 0.62f;

float to_face(const Vec& from, const Vec& to) { return std::atan2(to.y - from.y, to.x - from.x); }

}  // namespace

void Hand::leave() {
    if (carrying_) box_.let_go();
    carrying_ = false;
    pick_ = {};
    lines_.close();
}

void Hand::begin(const annihilation::Ray& ray) {
    const Vec at = box_.place(pick_);
    box_.take(pick_);
    carrying_ = true;
    const auto floor = box_.ground(at, 1.0f, kLiftMost);
    lift_ = floor ? std::max(0.0f, at.z - floor->z) : 0.0f;
    const auto aimed = box_.aim(ray, kReaches);
    off_ = aimed ? Vec{at.x - aimed->x, at.y - aimed->y, 0} : Vec{};
    if (length(off_) > kOffMost) off_ = {};
    noise_ = Noise::Choose;
}

void Hand::carry(const Hands& hands, const annihilation::Ray& ray) {
    if (hands.wheel != 0 && hands.ctrl) pick_ = box_.resize(pick_, std::pow(kSizeNotch, hands.wheel));
    else if (hands.wheel != 0 && hands.shift) lift_ = std::clamp(lift_ + hands.wheel * kLiftNotch, 0.0f, kLiftMost);
    else if (hands.wheel != 0) box_.turn(pick_, box_.facing(pick_) + hands.wheel * kNotch);
    if (hands.wheel != 0 && hands.ctrl) box_.take(pick_);  // it may be a new one
    const auto aimed = box_.aim(ray, kReaches);
    if (!aimed) return;
    Vec to = *aimed + off_;
    if (length(off_) > 0.05f)
        if (const auto floor = box_.ground(to, 2.0f, 8.0f)) to = *floor;
    to.z += lift_;
    box_.move(pick_, to);
}

void Hand::ask_spawner(const Hands& hands, const Vec& hero, const Stood& one) {
    const Toybox::Pick pick = pick_;
    std::vector<Lines::Line> lines;
    lines.push_back({"Change it", [this, pick] { edit_ = pick.id; }});
    lines.push_back({one.spawns->on ? "Turn it off" : "Turn it on", [this, pick, one] {
                         box_.freeze(pick, one.spawns->on);
                         note_ = one.spawns->on ? "It is off" : "It is on";
                     }});
    lines.push_back({"Take away what it made", [this, pick] {
                         const int count = box_.remove_made(pick);
                         note_ = count == 1 ? "1 is gone" : std::to_string(count) + " are gone";
                     }});
    lines.push_back({"Take it away", [this, pick] {
                         note_ = box_.name(pick) + " is gone";
                         box_.remove(pick);
                     }});
    lines.push_back({"Take it and all of them away", [this, pick] {
                         note_ = box_.name(pick) + " is gone";
                         box_.remove_made(pick);
                         box_.remove(pick);
                     }});
    lines.push_back({"Another one", [this, one, hero] {
                         const float way = to_face(one.at, hero) + annihilation::kPi / 2;
                         Vec at = one.at + Vec{std::cos(way), std::sin(way), 0} * kBeside;
                         if (const auto floor = box_.ground(at, 3.0f, 12.0f)) at = *floor;
                         note_ = box_.put_spawner(one.toy, one.how, *one.spawns, at, one.yaw);
                     }});
    lines.push_back({"Go to it", [this, pick] {
                         if (!box_.go_to(pick)) note_ = "There is no room beside it.";
                     }});
    lines_.open(hands.x, hands.y, box_.name(pick), std::move(lines));
    noise_ = Noise::Move;
}

// What each of them does, over it. Returns the one whose words the pointer is on: what it made may stand before it.
Toybox::Pick Hand::label_spawners(const Hands& hands, const annihilation::Eye& eye, Slate& slate) const {
    Toybox::Pick on;
    for (const Toybox::Spawner& each : box_.spawners()) {
        float x, y;
        if (length(each.at - eye.at) > kLabels || !eye.shows(each.at + Vec{0, 0, kLabelUp}, hands.width, x, y)) continue;
        const Spawning& spawns = each.spawns;
        const std::string left = spawns.in_all ? ", " + std::to_string(std::max(0, spawns.in_all - each.made)) + " to come" : "";
        const std::string lines[] = {each.of, spawns.on ? std::to_string(each.alive) + " of " + std::to_string(spawns.alive) + left : "Off"};
        for (int i = 0; i < 2; ++i) {
            const float wide = letters_.measure(lines[i], kSmall, Face::Narrow);
            slate.fill(x - wide / 2 - 4, y + static_cast<float>(i) * 16 - 1, wide + 8, 16, 0x00000070);
            slate.text(x - wide / 2, y + static_cast<float>(i) * 16, kSmall, Face::Narrow, i ? kBright : kText, lines[i]);
            if (std::fabs(hands.x - x) <= wide / 2 + 4 && hands.y >= y - 1 && hands.y < y + 32) on = each.pick;
        }
    }
    return on;
}

void Hand::ask(const Hands& hands, const Vec& hero) {
    const Toybox::Pick pick = pick_;
    std::vector<Lines::Line> lines;
    const auto one = box_.stood(pick);
    lines.push_back({"Take it away", [this, pick] {
                         note_ = box_.name(pick) + " is gone";
                         box_.remove(pick);
                     }});
    if (one && one->spawns) return ask_spawner(hands, hero, *one);
    const bool figure = one && only_stands(one->toy);
    if (!figure) lines.push_back({box_.frozen(pick) ? "Let it go on" : "Freeze it", [this, pick] { box_.freeze(pick, !box_.frozen(pick)); }});
    if (one) {
        lines.push_back({"Another one", [this, one, hero] {
                             // Beside it, as the player sees it.
                             const float way = to_face(one->at, hero) + annihilation::kPi / 2;
                             Vec at = one->at + Vec{std::cos(way), std::sin(way), 0} * (kBeside * std::max(1.0f, one->how.scale));
                             if (const auto floor = box_.ground(at, 3.0f, 12.0f)) at = *floor;
                             note_ = box_.put(one->toy, one->how, at, one->yaw);
                         }});
        if (one->toy.lives && !figure) {
            constexpr const char* sides[] = {"Make it an enemy", "Make it a friend", "Make it leave me alone"};
            for (int i = 0; i < 3; ++i)
                if (pick.id < 0 || static_cast<int>(one->how.side) != i) lines.push_back({sides[i], [this, pick, one, i] {
                                                                                             How how = one->how;
                                                                                             how.side = static_cast<Side>(i);
                                                                                             box_.change(pick, how);
                                                                                         }});
            if (pick.id >= 0 && one->how.side == Side::Friend)
                lines.push_back({one->how.follow ? "Have it stay here" : "Have it follow me", [this, pick, one] {
                                     box_.follow(pick, !one->how.follow);
                                     note_ = box_.name(pick) + (one->how.follow ? " stays" : " follows you");
                                 }});
        } else if (pick.id >= 0 && one->toy.piece.kind == PieceKind::Object && !rides(one->toy)) {
            lines.push_back({one->how.runs ? "Have it stand still" : "Have it do what it does", [this, pick, one] {
                                 How how = one->how;
                                 how.runs = !how.runs;
                                 box_.change(pick, how);
                             }});
        }
    }
    lines.push_back({"Bigger", [this, pick] { pick_ = box_.resize(pick, 1.25f); }});
    lines.push_back({"Smaller", [this, pick] { pick_ = box_.resize(pick, 0.8f); }});
    lines.push_back({"Turn it to me", [this, pick, hero] { box_.turn(pick, to_face(box_.place(pick), hero)); }});
    lines.push_back({"Bring it here", [this, pick, hero] {
                         const Vec from = box_.place(pick), way = from - hero;
                         const float far = std::hypot(way.x, way.y);
                         Vec to = hero + (far > 0.1f ? Vec{way.x / far, way.y / far, 0} : Vec{1, 0, 0}) * 5.0f;
                         if (const auto floor = box_.ground(to, 4.0f, 20.0f)) to = *floor;
                         box_.move(pick, to);
                     }});
    lines.push_back({"Go to it", [this, pick] {
                         if (!box_.go_to(pick)) note_ = "There is no room beside it.";
                     }});
    lines_.open(hands.x, hands.y, box_.name(pick), std::move(lines));
    noise_ = Noise::Move;
}

void Hand::tick(const Hands& hands, const annihilation::Eye& eye, const Vec& hero, bool pad, Slate& slate) {
    const annihilation::Ray ray = eye.through(hands.x, hands.y, hands.width);
    if (!box_.there(pick_)) {
        if (carrying_) box_.let_go();
        carrying_ = false;
        lines_.close();
        pick_ = {};
    }
    if (carrying_ && !hands.left) {
        box_.let_go();
        carrying_ = false;
        noise_ = Noise::Back;
    }
    if (carrying_) carry(hands, ray);
    else if (!lines_.on()) pick_ = box_.pick(ray, kSees);
    if (const Toybox::Pick on = label_spawners(hands, eye, slate); on && !carrying_ && !lines_.on()) pick_ = on;
    Vec middle;
    float radius;
    std::string text;
    if (pick_ && box_.ball(pick_, middle, radius)) {
        slate.ring(middle, radius, carrying_ ? kTaken : kFound);
        float x, y;
        text = box_.name(pick_);
        if (eye.shows(middle - Vec{0, 0, radius}, hands.width, x, y)) {
            const float wide = letters_.measure(text, kPlain, Face::Narrow);
            slate.text(std::clamp(x - wide / 2, 8.0f, std::max(8.0f, hands.width - wide - 8)), std::clamp(y + 8, 8.0f, annihilation::kScreenHigh - 60), kPlain, Face::Narrow, kBright, text);
        }
    }
    zones_.clear();
    if (lines_.on()) {
        noise_ = lines_.tick(hands, letters_, slate, zones_);
    } else if (pick_ && !carrying_) {
        if (hands.left_down) begin(ray);
        else if (hands.right_down) ask(hands, hero);
    }
    const std::string hint = pad ? "X: pick it up    L2 R2: turn it    Square: more    Triangle: done"
                             : carrying_ ? "Wheel: turn it    Shift and wheel: up and down    Ctrl and wheel: its size"
                                         : "Drag: move it    Right click: more";
    slate.text((hands.width - letters_.measure(hint, kSmall, Face::Narrow)) / 2, annihilation::kScreenHigh - 38, kSmall, Face::Narrow, kText, hint);
}

}  // namespace sandbox
