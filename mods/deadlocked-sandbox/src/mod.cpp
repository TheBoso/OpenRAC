// Sandbox: a spawn menu for any level (spawnmenu.cpp), a hand to move things about (hand.cpp) and what they do in the
// game (toybox.cpp). This file joins them to OpenRAC: the keys, the pad, the frame and what the menu asks for.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <memory>
#include <openrac/games/rac4.hpp>
#include <openrac/mod.hpp>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "armoury.hpp"
#include "brush.hpp"
#include "catalogue.hpp"
#include "field.hpp"
#include "flat.hpp"
#include "clipboard.hpp"
#include "folder.hpp"
#include "guise.hpp"
#include "hand.hpp"
#include "portraits.hpp"
#include "rac4.hpp"
#include "roam.hpp"
#include "scenery.hpp"
#include "shelf.hpp"
#include "slate.hpp"
#include "spawnmenu.hpp"
#include "toybox.hpp"

namespace {

using namespace sandbox;

constexpr int kTap = 11;                         // ticks a key is down, for the menu to stay when it is up
constexpr int kRepeatAfter = 20, kRepeatEach = 4;
constexpr int kNoticeTicks = 4 * 60, kFades = 30;
constexpr int kPadAfter = 10;                    // ticks without the keyboard and mouse, for a button to be the pad's
constexpr int kPlainPlay = 30;
constexpr int kSettles = 45;                     // ticks of play, before a scene is put into a level
constexpr float kStickSpeed = 15.0f;
constexpr float kLooks = 20.0f, kPoints = 120.0f, kAhead = 10.0f, kTooNear = 3.0f;
constexpr int kBolts = 100000;
constexpr int kKeptAfter = 60;

// HID usages (openrac/keys.h).
constexpr int kKeyA = 0x04, kKeyOne = 0x1E, kKeyEnter = 0x28, kKeyEscape = 0x29, kKeyBackspace = 0x2A, kKeySpace = 0x2C, kKeyMinus = 0x2D,
              kKeyQuote = 0x34, kKeyComma = 0x36, kKeyPeriod = 0x37, kKeySlash = 0x38, kKeyCtrl = 0xE0, kKeyShift = 0xE1, kKeyRightCtrl = 0xE4, kKeyRightShift = 0xE5;

// A key that is held for as long as something is to be there, or tapped to have it stay.
struct Tap {
    int key = 0;
    int ticks = 0;
    bool ours = false;      // what is there came with this press
};

enum class Mode { None, Menu, Hand };

struct State {
    openrac::Mod* mod = nullptr;
    std::unique_ptr<Scenery> scenery;
    std::unique_ptr<Folder> folder;
    std::unique_ptr<Shelf> shelf;
    std::unique_ptr<Brush> brush;
    std::unique_ptr<Portraits> portraits;
    std::unique_ptr<Toybox> box;
    std::unique_ptr<Armoury> armoury;
    std::unique_ptr<Roam> roam;
    std::unique_ptr<Flat> flat;
    bool direct = false;                // the game was started on a level, which is to be free as one travelled to
    bool flat_first = false;            // that one begins on the flat map
    std::unique_ptr<SpawnMenu> menu;
    std::unique_ptr<Hand> hand;
    std::unique_ptr<Guise> guise;
    Slate slate;

    Mode mode = Mode::None;
    Tap menu_key, hand_key;
    int search_key = 0, undo_key = 0;
    std::string menu_name, undo_name, hand_name;
    std::uint32_t menu_pad = 0;

    // The pad, as its last report had it.
    std::uint32_t held = 0, pressed = 0;      // and since the last tick
    int held_for = 0;
    float stick_x = 0, stick_y = 0;
    float walk_x = 0, walk_y = 0;             // the left one
    std::uint32_t guise_pressed = 0;
    float x = 640, y = 360;                   // its pointer
    bool pad = false;                         // who has it
    int quiet = 0;                            // ticks since the keyboard and mouse did something
    bool swallow = false;                     // until every button is up
    bool keep_from_game = false;              // a key that is ours is down
    int backspace = 0;

    bool hud_away = false;
    bool mouse_free = false, mouse_looks = true;
    int plain_play = 0;

    std::uint32_t loads = 0;
    int level = -1;
    int played = 0;                           // ticks in this level
    bool travelled = false;
    std::optional<Scene> to_come;    // once its level is there
    bool arms_known = false, planets_known = false;

    bool war = false, chaos = false, still = false;   // as they were in the last tick
    bool unhurt = false, endless = false;     // the hero, and his ammo
    bool online = false;                      // somebody plays from elsewhere: the mod does nothing
    int war_kept_in = 0;                              // ticks until its setup is written to its file

    std::string notice;
    int notice_ticks = 0;
} state;

void say(std::string text) {
    if (text.empty()) return;
    state.notice = std::move(text);
    state.notice_ticks = kNoticeTicks;
}

void play_noise(Noise noise) {
    if (noise == Noise::None) return;
    if (const auto sound = rac4::game<void (*)(int, int, int)>(*state.mod, rac4::kSoundPlay)) sound(noise == Noise::Move ? 0 : noise == Noise::Choose ? 7 : 8, 0, 0);
}

// Somebody plays from another machine: there nothing may be put in that only this one has.
bool with_others() {
    const std::vector<openrac::gaddr> all = rac4::heroes(*state.mod);
    return std::any_of(all.begin(), all.end(), [](openrac::gaddr hero) { return state.mod->memory().read<std::uint8_t>(hero + rac4::kHeroLocal) == 0; });
}

bool playing() { return !state.online && state.mod->play_status().phase == OPENRAC_PLAY_PLAYING; }
void set_mode(Mode mode, bool search = false) {
    if (state.mode == Mode::Hand && mode != Mode::Hand) state.hand->leave();
    if (state.mode == Mode::Menu && mode != Mode::Menu) state.menu->close();
    if (mode == Mode::Menu) {
        state.menu->open(search);
        if (!state.planets_known) {
            state.planets_known = true;
            std::vector<std::string> planets;
            for (const Item& each : state.shelf->items(Tab::Planets, 0)) planets.push_back(each.code);
            state.portraits->ahead(std::move(planets));
        }
    }
    if (mode == Mode::Hand && state.mode != Mode::Hand) play_noise(Noise::Move);
    if (mode != Mode::None && state.mode == Mode::None) {
        state.x = state.brush->width() / 2;
        state.y = kScreenHigh / 2;
        state.pressed = 0;
    }
    if (mode == Mode::None) state.swallow = true;
    state.mode = mode;
}

// ---- where to -------------------------------------------------------------------------------------------------

Vec hero() {
    openrac_pose pose{};
    pose.size = sizeof pose;
    if (!state.mod->hero_pose(pose)) return {};
    return {pose.position[0], pose.position[1], pose.position[2]};
}

Eye eye() {
    Eye eye;
    openrac_camera camera{};
    if (!state.mod->camera_view(camera)) return eye;
    eye.at = {camera.eye[0], camera.eye[1], camera.eye[2]};
    eye.yaw = std::atan2(camera.forward[1], camera.forward[0]);
    eye.pitch = std::asin(std::clamp(camera.forward[2], -1.0f, 1.0f));
    eye.wide = state.brush->wide();
    eye.high = state.brush->high();
    return eye;
}

// Under the pointer, or else where the player looks: in front of the hero.
std::optional<Vec> spot(const Hands* pointed) {
    const Eye from = eye();
    const Vec at = hero();
    if (pointed) return state.box->aim(from.through(pointed->x, pointed->y, pointed->width), kPoints);
    const Vec ahead{std::cos(from.yaw), std::sin(from.yaw), 0};
    const auto aimed = state.box->aim({from.at, from.ahead()}, length(at - from.at) + kLooks);
    if (aimed && dot(*aimed - at, ahead) > kTooNear && std::fabs(aimed->z - at.z) < kLooks) return aimed;
    for (const float far : {kAhead, kAhead / 2})
        if (const auto floor = state.box->ground(at + ahead * far, 4.0f, 30.0f)) return floor;
    return state.box->ground(at, 1.0f, 60.0f);
}

void put(const Order& order, const Hands& hands) {
    const auto at = spot(order.pointed ? &hands : nullptr);
    if (!at) return say("No ground there.");
    const Vec to = hero() - *at;
    const float yaw = std::atan2(to.y, to.x);
    if (!order.spawns) return say(state.box->put(order.item.toy, order.how, *at, yaw));
    const std::string wrong = state.box->put_spawner(order.item.toy, order.how, *order.spawns, *at, yaw);
    say(wrong.empty() ? "Spawner placed: " + order.item.name + (state.pad ? "" : ". Hold " + state.hand_name + " and right click to edit") : wrong);
}

// ---- what the menu asks for -----------------------------------------------------------------------------------

// The flat map where the hero is, or the planet again.
void go_flat() {
    if (state.flat->on()) {
        state.flat->leave();
        return say("Back on " + level_name(state.level));
    }
    const Vec at = hero();
    const auto floor = state.box->ground(at, 1.0f, 60.0f);
    const std::string wrong = state.flat->enter(floor ? *floor : at);
    say(wrong.empty() ? "Flat map. Choose it again to leave" : wrong);
    if (wrong.empty()) set_mode(Mode::None);
}

void travel(int level, bool missions = false) {
    if (level == kFlatMap) return go_flat();
    // A match is set up by the game's own pages: its map is no place to leave for a planet.
    if (state.mod->memory().read<std::int32_t>(state.mod->relocate(rac4::kIsMultiplayer))) return say("Leave the match to travel to another planet.");
    const int result = state.mod->play_travel(level);
    if (result != OPENRAC_HOOK_OK) return say("Cannot travel there right now.");
    state.travelled = true;
    state.roam->go(level, missions);
    set_mode(Mode::None);
}

void load_scene(Scene scene) {
    const std::size_t count = scene.things.size();
    if (scene.level == state.level) {
        state.box->remove(Toybox::Which::All);
        state.box->queue(std::move(scene.things));
        return say(scene.name + ": " + std::to_string(count) + (count == 1 ? " object" : " objects"));
    }
    const int level = scene.level;
    state.to_come = std::move(scene);
    travel(level);
    if (!state.travelled) state.to_come.reset();
}

void show_scenes() { state.shelf->set_scenes(state.folder->scenes()); }

void save_scene() {
    Scene scene;
    scene.level = state.level;
    scene.things = state.box->all();
    if (scene.things.empty()) return say("Nothing to save: nothing has been spawned yet.");
    scene.name = state.folder->new_name(level_name(state.level));
    state.folder->save(scene);
    show_scenes();
    say("Saved as " + scene.name);
}

void removed(int count) { say(count == 0 ? "Nothing to remove." : std::to_string(count) + (count == 1 ? " object removed" : " objects removed")); }

void undo() {
    const std::string what = state.box->undo();
    say(what.empty() ? "Nothing to undo." : "Undone: " + what);
    play_noise(what.empty() ? Noise::Back : Noise::Choose);
}

void carry_out(const Order& order, const Hands& hands) {
    using Do = Order::Do;
    using Which = Toybox::Which;
    const auto arm = [&]() -> const Arm& { return state.shelf->arms().at(static_cast<std::size_t>(order.item.number)); };
    const auto scene = [&]() -> const Saved& { return state.shelf->scenes().at(static_cast<std::size_t>(order.item.number)); };
    switch (order.what) {
        case Do::Put: return put(order, hands);
        case Do::Give:
            state.armoury->give(arm());
            return say(arm().name);
        case Do::Raise:
            state.armoury->raise(arm(), order.number);
            return say(arm().name + ", level " + std::to_string(order.number));
        case Do::Arms:
            for (const Arm& each : state.shelf->arms())
                if (!state.armoury->has(each)) state.armoury->give(each);
            state.armoury->fill();
            return say("All weapons and gadgets unlocked");
        case Do::Travel: return travel(order.number, order.missions);
        case Do::Mod: return say(state.armoury->fit(weapon_mods().at(static_cast<std::size_t>(order.item.number))));
        case Do::Undo: return undo();
        case Do::RemoveLives: return removed(state.box->remove(Which::Lives));
        case Do::RemovePieces: return removed(state.box->remove(Which::Pieces));
        case Do::RemoveAll:
            // Or more would come at once.
            state.menu->stop_war();
            removed(state.box->remove(Which::All));
            return state.box->set_warfare(state.menu->war());
        case Do::Heal: return state.armoury->heal();
        case Do::Bolts:
            state.mod->bolts(kBolts);
            return say(std::to_string(kBolts) + " bolts");
        case Do::Save: return save_scene();
        case Do::Load: return load_scene(state.folder->read(scene()));
        case Do::Erase: {
            const std::string name = scene().name;
            const bool gone = state.folder->erase(scene());
            show_scenes();
            return say(gone ? name + " deleted" : name + " could not be deleted");
        }
        case Do::Copy:
            return say(state.mod->clipboard_set(scene_text(state.folder->read(scene()))) ? scene().name + " copied to the clipboard" : "Could not copy to the clipboard.");
        case Do::Paste: {
            const std::string text = clipboard_text();
            if (text.empty()) return say("The clipboard is empty.");
            const Scene pasted = read_scene(text);
            state.folder->save(pasted);
            show_scenes();
            return say(pasted.name + " imported");
        }
        case Do::Respawn: return state.box->set_spawner({order.number, -1}, order.item.toy, order.how, *order.spawns);
        case Do::Unspawn: return state.box->remove({order.number, -1});
        case Do::War:
            // A slider that is pulled says so with each tick.
            state.war_kept_in = kKeptAfter;
            return state.box->set_warfare(state.menu->war());
        case Do::Favourites: return state.folder->set_favourites(state.shelf->favourites());
    }
}

// ---- hands ---------------------------------------------------------------------------------------------------

char letter(int usage, bool shift) {
    if (usage >= kKeyA && usage < kKeyA + 26) return static_cast<char>((shift ? 'A' : 'a') + usage - kKeyA);
    if (usage >= kKeyOne && usage < kKeyOne + 10) return "1234567890"[usage - kKeyOne];
    switch (usage) {
        case kKeySpace: return ' ';
        case kKeyMinus: return '-';
        case kKeyQuote: return '\'';
        case kKeyComma: return ',';
        case kKeyPeriod: return '.';
        case kKeySlash: return '/';
        case kKeyBackspace: return '\b';
        default: return 0;
    }
}

// The game has only the camera's stick of it, and its own menu.
void clear_for_guise(std::uint8_t* report, int size) {
    constexpr std::uint32_t kept = OPENRAC_PAD_START | OPENRAC_PAD_SELECT;
    report[0] |= static_cast<std::uint8_t>(~kept & 0xFF);
    report[1] = 0xFF;
    for (int i = 4; i < size; ++i) report[i] = i < 6 ? 0x80 : 0;
}

void clear(std::uint8_t* report, int size, bool walks) {
    report[0] = report[1] = 0xFF;
    for (int i = 2; i < size; ++i)
        if (!walks || (i != 4 && i != 5)) report[i] = i < 6 ? 0x80 : 0;
}

void on_pad(int port, std::uint8_t* report, int size) {
    if (port != 0 || size < 2) return;
    const std::uint32_t down = static_cast<std::uint16_t>(~(report[0] | report[1] << 8));
    const std::uint32_t pressed = down & ~state.held;
    state.held_for = down == state.held ? state.held_for + 1 : 0;
    state.held = down;
    if (!playing()) {
        state.swallow = false;
        return;
    }
    state.pressed |= pressed;
    if (size >= 4) {
        const auto way = [](std::uint8_t at) {
            const float off = (static_cast<float>(at) - 128.0f) / 127.0f, size_of = std::fabs(off);
            return size_of < 0.2f ? 0.0f : std::copysign((size_of - 0.2f) / 0.8f, off);
        };
        state.stick_x = way(report[2]);
        state.stick_y = way(report[3]);
        state.walk_x = size >= 6 ? way(report[4]) : 0.0f;
        state.walk_y = size >= 6 ? way(report[5]) : 0.0f;
    }
    state.guise_pressed |= pressed;
    const bool ours = state.mode != Mode::None;
    if (ours || state.swallow || state.keep_from_game) {
        if (!ours && !state.keep_from_game && down == 0) state.swallow = false;
        clear(report, size, !(ours && state.menu->typing()) && !state.guise->on());
    } else if (state.guise->on()) {
        clear_for_guise(report, size);
    }
}

Hands mouse_hands(const openrac::Input& input) {
    Hands hands;
    hands.width = state.brush->width();
    // The pointer is given on the 4:3 middle of the picture.
    const float middle = std::min(hands.width, kScreenHigh * 4 / 3);
    hands.x = hands.width / 2 + (input.pointer_x() - 0.5f) * middle;
    hands.y = input.pointer_y() * kScreenHigh;
    if (!input.focused() || input.overlay()) return hands;
    const openrac_input& raw = input.raw();
    hands.left = (raw.mouse_held & OPENRAC_MOUSE_LEFT) != 0;
    hands.right = (raw.mouse_held & OPENRAC_MOUSE_RIGHT) != 0;
    hands.left_down = (raw.mouse_pressed & OPENRAC_MOUSE_LEFT) != 0;
    hands.right_down = (raw.mouse_pressed & OPENRAC_MOUSE_RIGHT) != 0;
    // A click that was over within the tick.
    hands.left = hands.left || hands.left_down;
    hands.wheel = raw.wheel_y;
    hands.shift = input.held(kKeyShift) || input.held(kKeyRightShift);
    hands.ctrl = input.held(kKeyCtrl) || input.held(kKeyRightCtrl);
    hands.enter = input.pressed(kKeyEnter);
    hands.escape = input.pressed(kKeyEscape);
    for (int usage = kKeyA; usage <= kKeySlash; ++usage)
        if (const char c = input.pressed(usage) ? letter(usage, hands.shift) : 0) hands.typed += c;
    state.backspace = input.held(kKeyBackspace) ? state.backspace + 1 : 0;
    if (state.backspace > kRepeatAfter && state.backspace % kRepeatEach == 0) hands.typed += '\b';
    return hands;
}

Hands pad_hands() {
    Hands hands;
    hands.width = state.brush->width();
    const bool again = state.held_for >= kRepeatAfter && (state.held_for - kRepeatAfter) % kRepeatEach == 0;
    const std::uint32_t steps = state.pressed | (again ? state.held : 0u);
    const auto has = [](std::uint32_t buttons, std::uint32_t which) { return (buttons & which) != 0; };
    if (state.mode == Mode::Menu) {
        hands.step_x = has(steps, OPENRAC_PAD_RIGHT) - has(steps, OPENRAC_PAD_LEFT);
        hands.step_y = has(steps, OPENRAC_PAD_DOWN) - has(steps, OPENRAC_PAD_UP);
        if (hands.step_x || hands.step_y) std::tie(state.x, state.y) = state.menu->next(state.x, state.y, hands.step_x, hands.step_y);
        hands.page = has(state.pressed, OPENRAC_PAD_R1) - has(state.pressed, OPENRAC_PAD_L1);
    }
    const float far = std::hypot(state.stick_x, state.stick_y);
    state.x = std::clamp(state.x + state.stick_x * far * kStickSpeed, 0.0f, hands.width - 1);
    state.y = std::clamp(state.y + state.stick_y * far * kStickSpeed, 0.0f, kScreenHigh - 1);
    hands.x = state.x;
    hands.y = state.y;
    hands.wheel = (has(state.held, OPENRAC_PAD_L2) ? 0.2f : 0.0f) - (has(state.held, OPENRAC_PAD_R2) ? 0.2f : 0.0f);
    hands.left = has(state.held, OPENRAC_PAD_CROSS);
    hands.left_down = has(state.pressed, OPENRAC_PAD_CROSS);
    hands.right_down = has(state.pressed, OPENRAC_PAD_SQUARE);
    hands.escape = has(state.pressed, OPENRAC_PAD_TRIANGLE);
    return hands;
}

// Held, it is there until the key is up; tapped, until the next tap.
void follow(Tap& tap, Mode mode, const openrac::Input& input) {
    if (!tap.key) return;
    if (input.pressed(tap.key)) {
        tap.ticks = 0;
        tap.ours = state.mode != mode;
        if (tap.ours) set_mode(mode);
        else set_mode(Mode::None);
        state.pad = false;
        return;
    }
    if (input.held(tap.key)) {
        ++tap.ticks;
        return;
    }
    // What is being done is not cut off.
    if (tap.ours && tap.ticks > kTap && state.mode == mode && !(mode == Mode::Menu ? state.menu->typing() || state.menu->dragging() : mode == Mode::Hand && state.hand->busy())) set_mode(Mode::None);
    if (tap.ticks <= kTap || state.mode != mode) tap.ours = false;
}

void read_keys(const openrac::Input& input) {
    state.keep_from_game = false;
    if (!input.focused()) ++state.quiet;
    if (!input.focused() || input.overlay()) return;
    const openrac_input& raw = input.raw();
    bool used = raw.mouse_held || raw.mouse_pressed || raw.wheel_y != 0 || std::fabs(raw.mouse_dx) + std::fabs(raw.mouse_dy) > 2;
    for (int usage = kKeyA; usage < OPENRAC_KEY_COUNT && !used; ++usage) used = input.held(usage) || input.pressed(usage);
    state.quiet = used ? 0 : state.quiet + 1;
    if (used) state.pad = false;
    for (const int key : {state.menu_key.key, state.hand_key.key, state.search_key, state.undo_key})
        if (key && input.held(key)) state.keep_from_game = true;
    const bool typing = state.mode == Mode::Menu && state.menu->typing();
    if (!typing) {
        follow(state.menu_key, Mode::Menu, input);
        follow(state.hand_key, Mode::Hand, input);
        if (state.undo_key && input.pressed(state.undo_key)) undo();
    }
    if (state.search_key && input.pressed(state.search_key)) {
        state.menu_key.ours = false;
        set_mode(Mode::Menu, true);
    }
}

void read_pad() {
    if (state.quiet > kPadAfter && (state.held || state.stick_x != 0 || state.stick_y != 0)) state.pad = true;
    if (!state.pad) return;
    if (state.menu_pad && (state.pressed & state.menu_pad)) {
        set_mode(state.mode == Mode::None ? Mode::Menu : Mode::None);
        state.pressed = 0;
    } else if (state.mode == Mode::Menu && (state.pressed & OPENRAC_PAD_CIRCLE)) {
        set_mode(Mode::Hand);
        state.pressed = 0;
    }
}

// The game has the mouse in play, to look round with; while there is something to point at it is free.
void share_mouse(const openrac::Input& input) {
    const bool free = state.mode != Mode::None && !state.pad;
    if (free) {
        state.mod->capture_mouse(false);
        state.plain_play = 0;
    } else if (state.mouse_free) {
        if (playing()) state.mod->capture_mouse(state.mouse_looks);
    } else if (playing() && input.focused() && !input.overlay() && ++state.plain_play > kPlainPlay) {
        state.mouse_looks = input.captured();
    }
    state.mouse_free = free;
}

// ---- the frame -------------------------------------------------------------------------------------------------

// The mounted game's map that the level loaded is, 0 for none.
int map_loaded() {
    openrac_mount_map map;
    for (int i = 0, n = static_cast<int>(mounts().size()); i < n; ++i)
        for (int k = 0; state.mod->mount_map(i, k, map); ++k)
            if (map.flags & OPENRAC_MOUNT_MAP_LOADED) return map.number;
    return 0;
}

// Another level, or the same again.
void arrive() {
    auto play = state.mod->play_status();
    // Whether it is a map is known only once its files are there.
    if (play.loads == state.loads && !(state.played == 0 && play.phase == OPENRAC_PLAY_PLAYING)) return;
    if (const int map = map_loaded()) play.level = map;
    if (play.loads == state.loads && play.level == state.level) return;
    const bool again = play.level == state.level && !state.travelled;
    state.loads = play.loads;
    state.level = play.level;
    state.travelled = false;
    state.played = 0;
    set_mode(Mode::None);
    const auto& levels = story_levels();
    using To = Toybox::To;
    state.guise->forget();
    state.flat->forget();
    state.box->forget(again ? To::Same : play.level >= kFirstMounted || std::find(levels.begin(), levels.end(), play.level) != levels.end() ? To::Other : To::Nowhere);
    state.shelf->set_level(play.level);
    if (play.level > 0 && std::exchange(state.direct, false)) state.roam->go(play.level, false);
}

// What goes on or off for the whole level is said.
void tell_tools() {
    const WorldWishes& wishes = state.menu->world();
    const auto changed = [](bool& was, bool is, const char* name) {
        if (std::exchange(was, is) != is) say(std::string(name) + (is ? " enabled" : " disabled"));
    };
    if (std::exchange(state.still, wishes.still) != wishes.still) say(wishes.still ? "All AI disabled" : "All AI enabled");
    changed(state.chaos, wishes.chaos, "Chaos");
    changed(state.war, state.menu->war().on, "Warfare");
    if (state.war_kept_in == 0 || --state.war_kept_in > 0) return;
    try {
        state.folder->set_warfare(state.menu->war());
    } catch (const std::exception& wrong) {
        state.mod->warn(std::string("warfare.json: ") + wrong.what());
    }
}

// The menu lies over the whole HUD, so the game puts that away meanwhile, as it does for its own pages.
void share_hud() {
    const bool away = state.mode == Mode::Menu && !state.menu->dragging();
    if (away == state.hud_away) return;
    const auto page = state.mod->relocate(rac4::kHudPages);
    const int from = away ? rac4::kHudPlay : rac4::kHudNone, to = away ? rac4::kHudNone : rac4::kHudPlay;
    state.hud_away = away;
    if (state.mod->memory().read<std::int32_t>(page) != from) return;
    if (const auto set = rac4::game<void (*)(int, int)>(*state.mod, rac4::kSetPlayerMode)) set(0, to);
}

void draw_notice() {
    if (state.notice_ticks <= 0) return;
    --state.notice_ticks;
    const auto alpha = static_cast<std::uint32_t>(std::min(1.0f, static_cast<float>(state.notice_ticks) / kFades) * 255.0f);
    const float size = 0.8f, width = state.brush->width();
    const std::string text = state.brush->letters().fit(state.notice, width - 80, size, Face::Narrow);
    const float w = state.brush->letters().measure(text, size, Face::Narrow);
    const bool menu = state.mode == Mode::Menu && !state.menu->dragging();
    const float x = (width - w) / 2, y = menu ? 6.0f : kScreenHigh * 0.8f;
    state.slate.fill(x - 14, y - 3, w + 28, 26, alpha * 2 / 3);
    state.slate.text(x, y, size, Face::Narrow, 0xFFFFFF00 | alpha, text);
}

void draw_pointer() {
    const float x = state.x, y = state.y;
    for (const bool shadow : {true, false}) {
        const float off = shadow ? 1.5f : 0.0f;
        const std::uint32_t colour = shadow ? 0x000000C0 : 0xFFFFFFFF;
        state.slate.quad(x + off, y + off, x + off, y + off, x + off, y + 22 + off, x + 16 + off, y + 15 + off, colour);
    }
}

// Whoever the player is now has the pad, while nothing of the mod's is over the game.
void play_guise() {
    Guise::Pad pad;
    if (state.mode == Mode::None && !state.swallow) pad = {state.walk_x, -state.walk_y, state.held, state.guise_pressed};
    state.guise_pressed = 0;
    say(state.guise->tick(pad, eye().yaw));
}

void frame() {
    state.slate.clear();
    if (!state.mod->has_input()) return;
    const auto input = state.mod->input();
    arrive();
    state.roam->tick(state.level);
    state.online = with_others();
    if (!playing()) {
        if (state.mode != Mode::None) set_mode(Mode::None);
        state.menu->take_noise();
        state.pressed = 0;
        share_mouse(input);
        return;
    }
    ++state.played;
    state.brush->learn();
    if (!state.arms_known && state.played > kPlainPlay) {
        state.arms_known = true;
        state.shelf->set_arms(state.armoury->all());
    }
    if (state.to_come && state.level == state.to_come->level && state.played > kSettles) {
        Scene scene = std::move(*state.to_come);
        state.to_come.reset();
        load_scene(std::move(scene));
    }
    if (state.flat_first && state.played > kSettles) {
        state.flat_first = false;
        go_flat();
    }
    read_keys(input);
    read_pad();
    const Hands hands = state.pad ? pad_hands() : mouse_hands(input);
    state.pressed = 0;
    if (state.mode == Mode::Menu) {
        Facts facts;
        facts.level = state.level;
        facts.things = state.box->count();
        facts.fighters = state.box->fighters();
        facts.cramped = state.box->cramped();
        facts.has = [](const Arm& arm) { return state.armoury->has(arm) ? state.armoury->level(arm) : 0; };
        state.menu->show_hints(state.pad, state.menu_name, state.undo_name);
        state.menu->tick(hands, facts, state.slate);
        for (const Order& order : state.menu->take_orders()) {
            try {
                carry_out(order, hands);
            } catch (const std::exception& wrong) {
                say(wrong.what());
            }
        }
        if (state.mode == Mode::Menu && !state.menu->is_open()) set_mode(Mode::None);
    } else if (state.mode == Mode::Hand) {
        const bool busy = state.hand->busy();
        state.hand->tick(hands, eye(), hero(), state.pad, state.slate);
        say(state.hand->take_note());
        play_noise(state.hand->take_noise());
        if (const int id = state.hand->take_edit(); id >= 0)
            if (const auto spawner = state.box->stood({id, -1})) {
                set_mode(Mode::Menu);
                state.menu->edit(id, *spawner);
            }
        if (const auto who = state.hand->take_guise()) {
            set_mode(Mode::None);
            say(state.guise->begin(who));
        }
        if (hands.escape && !busy) set_mode(Mode::None);
    }
    play_guise();
    play_noise(state.menu->take_noise());
    if (state.mode != Mode::None && state.pad) draw_pointer();
    draw_notice();
    const WorldWishes& wishes = state.menu->world();
    Toybox::World& world = state.box->world();
    state.unhurt = wishes.unhurt;
    state.endless = wishes.ammo;
    world.still = wishes.still;
    world.chaos = wishes.chaos;
    world.covered = state.mode == Mode::Menu && !state.menu->dragging();
    tell_tools();
    world.slow = static_cast<float>(1 << wishes.slow);
    state.box->tick();
    state.flat->tick();
    state.armoury->tick(wishes.ammo);
    state.portraits->prepare(state.slate);
    share_mouse(input);
    share_hud();
}

void draw(void*, const openrac_overlay* overlay) {
    state.brush->look(overlay, eye());
    state.brush->paint(overlay, state.slate, *state.portraits);
}

std::uint32_t button_named(const std::string& name) {
    if (name == "l3") return OPENRAC_PAD_L3;
    if (name == "r3") return OPENRAC_PAD_R3;
    if (name == "select") return OPENRAC_PAD_SELECT;
    return 0;
}

// The player's other games, which the port has mounted.
void find_mounts(const openrac::Mod& mod) {
    std::vector<Mount> games;
    openrac_mount game;
    for (int i = 0; mod.mount_info(i, game); ++i) {
        Mount mount{game.level, game.title, std::filesystem::u8path(mod.mount_folder(i)), {}, {}};
        openrac_mount_class one;
        for (int k = 0; mod.mount_class(i, k, one); ++k) mount.classes.push_back({one.oclass, one.own_oclass, one.own_level, one.kind, one.name, (one.flags & OPENRAC_MOUNT_CLASS_LIVES) != 0});
        openrac_mount_map map;
        for (int k = 0; mod.mount_map(i, k, map); ++k) mount.maps.push_back({map.number, map.own_level, map.name});
        games.push_back(std::move(mount));
    }
    set_mounts(std::move(games));
}

void load(openrac::Mod& mod) {
    if (mod.game() != "rac4" || mod.version() != "ntsc") throw openrac::Error("this mod is for the NTSC disc of Ratchet: Deadlocked");
    state.mod = &mod;
    const auto key = [&mod](const char* name) { return openrac::bind_from_name(mod.setting<std::string>(name)); };
    state.menu_key.key = key("menu_key");
    state.hand_key.key = key("grab_key");
    state.search_key = key("search_key");
    state.undo_key = key("undo_key");
    // "KeyQ" is Q to the player.
    const auto name = [&mod](const char* of) {
        const std::string text = mod.setting<std::string>(of);
        return text.rfind("Key", 0) == 0 ? text.substr(3) : text;
    };
    state.menu_name = name("menu_key");
    state.undo_name = name("undo_key");
    state.hand_name = name("grab_key");
    state.menu_pad = button_named(mod.setting<std::string>("menu_pad"));
    const auto levels = std::filesystem::u8path(mod.levels_folder()), own = std::filesystem::u8path(mod.data_dir());
    find_mounts(mod);
    state.brush = std::make_unique<Brush>(mod);
    if (!state.brush->works()) throw openrac::Error("this OpenRAC cannot show the menu");
    state.scenery = std::make_unique<Scenery>(levels, own);
    state.folder = std::make_unique<Folder>(own);
    state.shelf = std::make_unique<Shelf>(state.scenery->any() ? state.scenery.get() : nullptr);
    state.shelf->set_favourites(state.folder->favourites());
    show_scenes();
    state.portraits = std::make_unique<Portraits>(mod, levels, own);
    state.box = std::make_unique<Toybox>(mod, *state.scenery);
    state.flat = std::make_unique<Flat>(mod, own, [](int slot) { return state.box->theirs(slot); });
    state.armoury = std::make_unique<Armoury>(mod);
    state.menu = std::make_unique<SpawnMenu>(*state.shelf, state.brush->letters());
    state.menu->set_war(state.folder->warfare());
    state.roam = std::make_unique<Roam>(mod);
    const char* const direct = std::getenv("OPENRAC_DIRECT");
    state.direct = direct && *direct == '1';
    state.flat_first = state.direct && mod.setting<bool>("start_flat");
    state.hand = std::make_unique<Hand>(*state.box, state.brush->letters());
    state.guise = std::make_unique<Guise>(mod, *state.box);
    // Over the scenes too: a planet's title is there while its own begins.
    if (!mod.on_overlay_phases(&draw, nullptr, OPENRAC_OVERLAY_PLAYING | OPENRAC_OVERLAY_SCENE)) mod.on_overlay(&draw);
    mod.on_pad(&on_pad);
    // All of this machine's heroes: who is hurt by nothing, and whose shots cost nothing.
    mod.hook<openrac::rac4::Hero_TakeDamage>([](auto original, auto hero, auto damage) {
        if (!state.unhurt && !state.guise->on()) original(hero, damage);
    });
    mod.hook<openrac::rac4::Weapon_TakeAmmo>([](auto original, auto inventory, auto item, auto amount) {
        if (!state.endless) original(inventory, item, amount);
    });
    // The hero is carried along by whom the player is.
    mod.hook<openrac::rac4::Hero_Update>([](auto original, auto hero) {
        state.guise->hold_hero();
        original(hero);
        state.guise->hold_hero();
    });
    mod.on_tick_boundary([](auto) { frame(); });
    mod.info("scenes are in " + mod.data_dir());
}

}  // namespace

OPENRAC_MOD_CPP("deadlocked-sandbox", "0.1.0", load)

extern "C" OPENRAC_MOD_EXPORT void openrac_mod_unload(void) {
    if (state.guise) state.guise->end();
    if (state.box) state.box->remove(sandbox::Toybox::Which::All);
    if (state.flat) state.flat->leave();
    state.portraits.reset();
}
