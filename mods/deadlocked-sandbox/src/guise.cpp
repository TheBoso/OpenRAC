#include "guise.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>
#include <vector>

#include "catalogue.hpp"
#include "rac4.hpp"

namespace sandbox {

using namespace rac4;

namespace {

constexpr int kAnswersIn = 30;
constexpr gaddr kHeroPlace = 0xA0, kHeroSpeed = 0x130;      // vectors

// The button of each attack, those the creature has first. Cross jumps and Triangle leaves. L1 is the last: on a keyboard
// it may be the key that jumps, and then it does only that.
constexpr std::uint32_t kAttacks[] = {OPENRAC_PAD_SQUARE | OPENRAC_PAD_R1, OPENRAC_PAD_CIRCLE, OPENRAC_PAD_R2, OPENRAC_PAD_L2, OPENRAC_PAD_L1};
constexpr int kButtons = static_cast<int>(std::size(kAttacks));
constexpr int kDown = 2;    // for one that flies: Cross takes it up, and the button of this attack down

// The hero's size, about: of one that is so much bigger the camera is so much farther away. And how near it
// is to a wall, and how much lower than that it is.
constexpr float kHeroHeight = 2.2f, kHeroRadius = 1.1f, kFromWall = 0.3f, kLower = 0.75f;

}  // namespace

bool has_guise(const Toy& toy) {
    const Mount* game = nullptr;
    const Mounted* const one = toy.lives() ? find_mounted(toy.oclass, game) : nullptr;
    return one && one->lives;
}

std::string Guise::button(std::uint32_t which, const char* name) const {
    int kind = OPENRAC_HOOK_UNKNOWN;
    const std::string label = mod_.button_label(which, &kind);
    return kind == OPENRAC_BUTTONS_LETTERS || kind == OPENRAC_BUTTONS_KEYS ? label : name;
}

std::string Guise::begin(const Toybox::Pick& pick) {
    const auto one = box_.stood(pick);
    if (!one || !has_guise(one->toy)) return "Only creatures of a mounted game can be played.";
    end();
    side_ = one->how.side;
    if (box_.frozen(pick)) box_.freeze(pick, false);
    // Those against the hero are who it fights, and they fight it.
    How how = one->how;
    how.side = Side::Friend;
    how.follow = false;
    pick_ = side_ == Side::Friend && pick.id >= 0 && !one->how.follow ? pick : box_.change(pick, how);
    deaf_ = 0;
    told_ = flies_ = false;
    seen_ = box_.place(pick_);
    return pick_ ? "" : "That did not work here.";
}

// His body, the wrench on him and what he has in each of his places, left and right: the picture goes without them. None
// is in the table moby_hide goes by, and his own update shows what is hidden in the game's way.
void Guise::show_hero(bool shown) const {
    std::vector<openrac_moby_visual> gone;
    const auto hide = [&](gaddr moby) {
        if (moby && std::none_of(gone.begin(), gone.end(), [&](const auto& each) { return each.moby == moby; })) gone.push_back({moby, -1, 0});
    };
    if (const gaddr who = hero(mod_); who && !shown) {
        hide(word(mod_, who + kHeroMoby));
        hide(word(mod_, who + kHeroWrench));
        for (gaddr i = 0; i < kHeldPlaces; ++i) {
            hide(word(mod_, who + kHeroHeld + i * kHeldSize));
            hide(word(mod_, who + kHeroHeld + i * kHeldSize + 4));
        }
    }
    mod_.moby_visuals(gone.data(), static_cast<int>(gone.size()));
}

// The game's own camera is where it is for the hero. Of somebody big it would only see the back.
void Guise::look(const openrac_play_as& who) {
    const Vec at = box_.place(pick_), was = std::exchange(seen_, at);
    const auto one = box_.stood(pick_);
    const float far = std::max(who.height / kHeroHeight, who.radius / kHeroRadius) * (one ? one->how.scale : 1.0f);
    openrac_camera camera{};
    if (far <= 1.0f || !mod_.camera_view(camera)) return;
    const Vec from = at + Vec{0, 0, who.height * 0.5f};
    Vec off = (Vec{camera.eye[0], camera.eye[1], camera.eye[2]} - was) * far;
    off.z *= kLower;
    Vec eye = at + off;
    openrac_line_hit wall{};
    const float a[] = {from.x, from.y, from.z}, b[] = {eye.x, eye.y, eye.z};
    if (mod_.collision_line(a, b, wall, OPENRAC_LINE_LEVEL) && wall.hit)
        eye = Vec{wall.point[0], wall.point[1], wall.point[2]} + Vec{camera.forward[0], camera.forward[1], camera.forward[2]} * kFromWall;
    camera.eye[0] = eye.x;
    camera.eye[1] = eye.y;
    camera.eye[2] = eye.z;
    away_ = mod_.camera_set(camera);
}

void Guise::end() {
    if (!on()) return;
    const Toybox::Pick was = std::exchange(pick_, {});
    if (std::exchange(away_, false)) mod_.camera_release();
    show_hero(true);
    if (!box_.there(was)) return;
    if (!box_.go_to(was)) hold_hero();
    if (const auto one = box_.stood(was); one && side_ != Side::Friend) {
        How how = one->how;
        how.side = side_;
        box_.change(was, how);
    }
}

void Guise::forget() {
    pick_ = {};
    away_ = false;
}

void Guise::hold_hero() const {
    const gaddr who = hero(mod_), body = word(mod_, who + kHeroMoby);
    if (!on() || !body || !box_.there(pick_)) return;
    const Vec at = box_.place(pick_);
    put_vec(mod_, who + kHeroPlace, at);
    put_vec(mod_, who + kHeroSpeed, {});
    put_vec(mod_, body + kPosition, at);
}

std::string Guise::tick(const Pad& pad, float yaw) {
    if (!on()) return "";
    if (!box_.there(pick_)) {
        end();
        return "It is dead.";
    }
    if (pad.pressed & OPENRAC_PAD_TRIANGLE) {
        end();
        return "";
    }
    openrac_play_as says{};
    says.walk[0] = std::cos(yaw) * pad.ahead + std::sin(yaw) * pad.right;
    says.walk[1] = std::sin(yaw) * pad.ahead - std::cos(yaw) * pad.right;
    says.yaw = yaw;
    says.attack = -1;
    for (int i = kButtons; i-- > 0;)
        if ((pad.held & kAttacks[i]) && !(flies_ && i == kDown) && !(kAttacks[i] == OPENRAC_PAD_L1 && pad.held & OPENRAC_PAD_CROSS)) says.attack = i;
    says.jumps = (pad.pressed & OPENRAC_PAD_CROSS) != 0;
    says.climb = !flies_ ? 0.0f : pad.held & OPENRAC_PAD_CROSS ? 1.0f : pad.held & kAttacks[kDown] ? -1.0f : 0.0f;
    if (!mod_.moby_play_as(box_.slot(pick_), says)) {
        if (++deaf_ < kAnswersIn) return "";
        end();
        return "It cannot be played.";
    }
    deaf_ = 0;
    flies_ = says.flies != 0;
    show_hero(false);
    hold_hero();
    look(says);
    if (std::exchange(told_, true)) return "";
    std::string text = button(OPENRAC_PAD_SQUARE, "Square") + ": attack";
    const char* const names[] = {"", "Circle", "R2", "L2", "L1"};
    const std::string jump = button(OPENRAC_PAD_CROSS, "X");
    bool first = true;
    for (int i = 1; i < std::min(says.attack_count, kButtons); ++i)
        if (const std::string name = button(kAttacks[i], names[i]); name != jump && !(flies_ && i == kDown)) text += (std::exchange(first, false) ? "    Others: " : ", ") + name;
    text += "    " + jump + (flies_ ? ": up    " + button(kAttacks[kDown], names[kDown]) + ": down" : ": jump");
    return text + "    " + button(OPENRAC_PAD_TRIANGLE, "Triangle") + ": leave";
}

}  // namespace sandbox
