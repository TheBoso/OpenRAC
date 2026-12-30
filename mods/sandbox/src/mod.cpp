// Sandbox: a spawn menu for any level (spawnmenu.cpp), a hand to move things about (hand.cpp) and what they do in the
// game (toybox.cpp). This file joins them to OpenRAC: the keys, the pad, the frame and what the menu asks for.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <memory>
#include <openrac/mod.hpp>
#include <optional>
#include <string>
#include <tuple>
#include <utility>

#include "armoury.hpp"
#include "brush.hpp"
#include "catalogue.hpp"
#include "clipboard.hpp"
#include "folder.hpp"
#include "guise.hpp"
#include "hand.hpp"
#include "portraits.hpp"
#include "roguerun.hpp"
#include "scenery.hpp"
#include "shared.hpp"
#include "shelf.hpp"
#include "slate.hpp"
#include "spawnmenu.hpp"
#include "toybox.hpp"

namespace {

using annihilation::kScreenHigh;
using annihilation::Vec;
using sandbox::Noise;
using sandbox::Order;

constexpr int kTap = 11;                         // ticks a key is down, for the menu to stay when it is up
constexpr int kRepeatAfter = 20, kRepeatEach = 4;
constexpr int kNoticeTicks = 4 * 60, kFades = 30;
constexpr int kPadAfter = 10;                    // ticks without the keyboard and mouse, for a button to be the pad's
constexpr int kPlainPlay = 30;
constexpr int kSettles = 45;                     // ticks of play, before a scene is put into a level
constexpr float kStickSpeed = 15.0f;
constexpr float kLooks = 45.0f, kPoints = 120.0f, kAhead = 7.0f, kTooNear = 3.0f;
constexpr int kBolts = 100000;
constexpr int kKeptAfter = 60;

// HID usages (openrac/keys.h).
constexpr int kKeyA = 0x04, kKeyOne = 0x1E, kKeyEnter = 0x28, kKeyEscape = 0x29, kKeyBackspace = 0x2A, kKeySpace = 0x2C, kKeyMinus = 0x2D,
              kKeyQuote = 0x34, kKeyComma = 0x36, kKeyPeriod = 0x37, kKeySlash = 0x38, kKeyCtrl = 0xE0, kKeyShift = 0xE1, kKeyRightCtrl = 0xE4, kKeyRightShift = 0xE5;

// Annihilation Creator's, while it has the screen (its mod.cpp).
struct CreatorService {
    std::uint32_t size;
    int (*busy)();
};

// A key that is held for as long as something is to be there, or tapped to have it stay.
struct Tap {
    int key = 0;
    int ticks = 0;
    bool ours = false;      // what is there came with this press
};

enum class Mode { None, Menu, Hand, Run };

struct State {
    openrac::Mod* mod = nullptr;
    std::unique_ptr<annihilation::Scenery> scenery;
    std::unique_ptr<sandbox::Folder> folder;
    std::unique_ptr<sandbox::Shelf> shelf;
    std::unique_ptr<sandbox::Brush> brush;
    std::unique_ptr<sandbox::Portraits> portraits;
    std::unique_ptr<sandbox::Toybox> box;
    std::unique_ptr<sandbox::Armoury> armoury;
    std::unique_ptr<sandbox::Guise> guise;
    std::unique_ptr<sandbox::SpawnMenu> menu;
    std::unique_ptr<sandbox::Hand> hand;
    std::unique_ptr<sandbox::RogueRun> run;
    std::unique_ptr<sandbox::rogue::RunScreen> screen;
    const CreatorService* creator = nullptr;
    sandbox::Slate slate;

    Mode mode = Mode::None;
    Tap menu_key, hand_key;
    int search_key = 0, undo_key = 0, gadget_key = 0;
    std::string menu_name, undo_name, hand_name, gadget_name;
    std::uint32_t menu_pad = 0, gadget_pad = 0;
    bool run_asks = false;                   // it had a page for the player at the last tick

    // The pad, as its last report had it.
    std::uint32_t held = 0, pressed = 0;      // and since the last tick
    int held_for = 0;
    float stick_x = 0, stick_y = 0;
    float x = 640, y = 360;                   // its pointer
    bool pad = false;                         // who has it
    int quiet = 0;                            // ticks since the keyboard and mouse did something
    bool swallow = false;                     // until every button is up
    bool keep_from_game = false;              // a key that is ours is down
    int backspace = 0;

    bool mouse_free = false, mouse_looks = true;
    int plain_play = 0;

    std::uint32_t loads = 0;
    int level = -1;
    int played = 0;                           // ticks in this level
    bool travelled = false;
    std::optional<sandbox::Scene> to_come;    // once its level is there
    bool arms_known = false, planets_known = false;

    bool war = false, chaos = false, still = false;   // as they were in the last tick
    int war_kept_in = 0;                              // ticks until its setup is written to its file

    std::string notice;
    int notice_ticks = 0;
    sandbox::Toybox::Pick recruit;            // a battledrone that would join
    bool gadget = false;                      // asked for since the last tick of the run
    bool untold = false;                      // the run has not been told of this level yet
    unsigned scene_ticks = 0;
} state;

void say(std::string text) {
    if (text.empty()) return;
    state.notice = std::move(text);
    state.notice_ticks = kNoticeTicks;
}

void play_noise(Noise noise) {
    if (noise == Noise::None) return;
    using annihilation::Shared;
    if (const auto sound = annihilation::shared<void (*)(int, int, int)>(*state.mod, Shared::SoundPlay)) sound(noise == Noise::Move ? 3 : noise == Noise::Choose ? 4 : 5, 0, 0);
}

bool playing() { return state.mod->play_status().phase == OPENRAC_PLAY_PLAYING; }
// The creator has the keys and the camera while something is built there, or its pages are open.
bool elsewhere() { return state.creator && state.creator->busy && state.creator->busy(); }

void set_mode(Mode mode, bool search = false) {
    if (state.mode == Mode::Hand && mode != Mode::Hand) state.hand->leave();
    if (state.mode == Mode::Menu && mode != Mode::Menu) state.menu->close();
    if (mode == Mode::Menu) {
        state.menu->open(search);
        if (!state.planets_known) {
            state.planets_known = true;
            std::vector<std::string> planets;
            for (const sandbox::Item& each : state.shelf->items(sandbox::Tab::Planets, 0)) planets.push_back(each.code);
            state.portraits->ahead(std::move(planets));
        }
    }
    if (mode == Mode::Run && state.mode != Mode::Run) play_noise(Noise::Choose);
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

annihilation::Eye eye() {
    annihilation::Eye eye;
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
std::optional<Vec> spot(const sandbox::Hands* pointed) {
    const annihilation::Eye from = eye();
    const Vec at = hero();
    if (pointed) return state.box->aim(from.through(pointed->x, pointed->y, pointed->width), kPoints);
    const Vec ahead{std::cos(from.yaw), std::sin(from.yaw), 0};
    const auto aimed = state.box->aim({from.at, from.ahead()}, length(at - from.at) + kLooks);
    if (aimed && dot(*aimed - at, ahead) > kTooNear && std::fabs(aimed->z - at.z) < kLooks) return aimed;
    for (const float far : {kAhead, kAhead / 2})
        if (const auto floor = state.box->ground(at + ahead * far, 4.0f, 30.0f)) return floor;
    return state.box->ground(at, 1.0f, 60.0f);
}

void put(const Order& order, const sandbox::Hands& hands) {
    const auto at = spot(order.pointed ? &hands : nullptr);
    if (!at) return say("No ground there.");
    const Vec to = hero() - *at;
    const float yaw = std::atan2(to.y, to.x);
    if (!order.spawns) return say(state.box->put(order.item.toy, order.how, *at, yaw));
    const std::string wrong = state.box->put_spawner(order.item.toy, order.how, *order.spawns, *at, yaw);
    say(wrong.empty() ? "Spawner placed: " + order.item.name + (state.pad ? "" : ". Hold " + state.hand_name + " and right click to edit") : wrong);
}

// ---- what the menu asks for -----------------------------------------------------------------------------------

void travel(int level) {
    const int result = state.mod->play_travel(level);
    if (result != OPENRAC_HOOK_OK) return say("Cannot travel there right now.");
    state.travelled = true;
    set_mode(Mode::None);
}

void load_scene(sandbox::Scene scene) {
    const std::size_t count = scene.things.size();
    if (scene.level == state.level) {
        state.box->remove(sandbox::Toybox::Which::All);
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
    sandbox::Scene scene;
    scene.level = state.level;
    scene.things = state.box->all();
    if (scene.things.empty()) return say("Nothing to save: nothing has been spawned yet.");
    scene.name = state.folder->new_name(annihilation::level_name(state.level));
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

// Of a custom run: another one, or the one that is on the clipboard.
void set_seed(bool any) {
    sandbox::rogue::Setup setup = state.menu->rogue().setup;
    if (any) {
        setup.seed = sandbox::rogue::Dice(setup.seed + static_cast<std::uint64_t>(state.played) + 1).next() % sandbox::rogue::kSeeds;
    } else {
        const auto read = sandbox::rogue::read_seed(annihilation::clipboard_text());
        if (!read) return say("There is no seed on the clipboard.");
        setup.seed = *read;
    }
    state.run->set_setup(setup);
    state.menu->set_rogue(state.run->profile());
}

// The world is the run's alone.
void start_run() {
    state.menu->stop_war();
    state.box->set_warfare(state.menu->war());
    state.menu->world() = {};
    state.war = state.chaos = state.still = false;
    state.guise->leave();
    state.box->remove(sandbox::Toybox::Which::All);
    state.to_come.reset();
    state.run->set_setup(state.menu->rogue().setup);
    if (const std::string wrong = state.run->start(state.level); !wrong.empty()) return say(wrong);
    state.travelled = true;
    set_mode(Mode::None);
}

void carry_out(const Order& order, const sandbox::Hands& hands) {
    using Do = Order::Do;
    using Which = sandbox::Toybox::Which;
    const auto arm = [&]() -> const sandbox::Arm& { return state.shelf->arms().at(static_cast<std::size_t>(order.item.number)); };
    const auto scene = [&]() -> const sandbox::Saved& { return state.shelf->scenes().at(static_cast<std::size_t>(order.item.number)); };
    switch (order.what) {
        case Do::Put: return put(order, hands);
        case Do::Give:
            state.armoury->give(arm());
            return say(arm().name);
        case Do::Raise:
            state.armoury->raise(arm(), order.number);
            return say(arm().name + ", level " + std::to_string(order.number));
        case Do::Arms:
            for (const sandbox::Arm& each : state.shelf->arms())
                if (!state.armoury->has(each)) state.armoury->give(each);
            state.armoury->fill();
            return say("All weapons and gadgets unlocked");
        case Do::Travel: return travel(order.number);
        case Do::Undo: return undo();
        case Do::RemoveLives: return removed(state.box->remove(Which::Lives));
        case Do::RemovePieces: return removed(state.box->remove(Which::Pieces));
        case Do::RemoveAll:
            // Or more would come at once.
            state.menu->stop_war();
            removed(state.box->remove(Which::All));
            return state.box->set_warfare(state.menu->war());
        case Do::Heal: return state.box->heal();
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
            return say(state.mod->clipboard_set(sandbox::scene_text(state.folder->read(scene()))) ? scene().name + " copied to the clipboard" : "Could not copy to the clipboard.");
        case Do::Paste: {
            const std::string text = annihilation::clipboard_text();
            if (text.empty()) return say("The clipboard is empty.");
            const sandbox::Scene pasted = sandbox::read_scene(text);
            state.folder->save(pasted);
            show_scenes();
            return say(pasted.name + " imported");
        }
        case Do::Hero: return say(state.guise->wear(order.number));
        case Do::Respawn: return state.box->set_spawner({order.number, -1}, order.item.toy, order.how, *order.spawns);
        case Do::Unspawn: return state.box->remove({order.number, -1});
        case Do::War:
            // A slider that is pulled says so with each tick.
            state.war_kept_in = kKeptAfter;
            return state.box->set_warfare(state.menu->war());
        case Do::Rogue: return state.run->set_setup(state.menu->rogue().setup);
        case Do::RogueSeed: return set_seed(order.number != 0);
        case Do::Run: return start_run();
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
    }
    const bool ours = state.mode != Mode::None;
    // The game's own use of the button waits.
    if (!ours && (state.recruit || !state.run->view().prompt.empty())) report[1] |= static_cast<std::uint8_t>(OPENRAC_PAD_TRIANGLE >> 8);
    // R3 opens the map, which Select does too.
    if (!ours && state.run->on()) {
        report[0] |= static_cast<std::uint8_t>(state.gadget_pad & 0xFF);
        report[1] |= static_cast<std::uint8_t>(state.gadget_pad >> 8);
    }
    const bool held = state.run->busy();
    if (ours || held || state.swallow || state.keep_from_game) {
        if (!ours && !state.keep_from_game && down == 0) state.swallow = false;
        clear(report, size, !(ours && state.menu->typing()));
    }
}

sandbox::Hands mouse_hands(const openrac::Input& input) {
    sandbox::Hands hands;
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

sandbox::Hands pad_hands() {
    sandbox::Hands hands;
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
    if (state.mode == Mode::Run)
        if (const int x = has(steps, OPENRAC_PAD_RIGHT) - has(steps, OPENRAC_PAD_LEFT), y = has(steps, OPENRAC_PAD_DOWN) - has(steps, OPENRAC_PAD_UP); x || y) std::tie(state.x, state.y) = state.screen->next(state.x, state.y, x, y);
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
    for (const int key : {state.menu_key.key, state.hand_key.key, state.search_key, state.undo_key, state.run->on() ? state.gadget_key : 0})
        if (key && input.held(key)) state.keep_from_game = true;
    if (state.run->on()) {
        // The one page there is in a run, and what is put to the player stays until he has chosen.
        if (state.gadget_key && input.pressed(state.gadget_key)) state.gadget = true;
        if (!state.run->asks() && !state.run->busy()) follow(state.menu_key, Mode::Run, input);
        return;
    }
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
    if (state.run->on()) {
        if (state.gadget_pad && (state.pressed & state.gadget_pad)) state.gadget = true;
        if (state.menu_pad && (state.pressed & state.menu_pad) && !state.run->asks() && !state.run->busy()) {
            set_mode(state.mode == Mode::None ? Mode::Run : Mode::None);
            state.pressed = 0;
        }
        return;
    }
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

// Another level, or the same again.
void arrive() {
    const auto play = state.mod->play_status();
    if (play.loads == state.loads) return;
    const bool again = play.level == state.level && !state.travelled;
    state.loads = play.loads;
    state.untold = true;
    state.level = play.level;
    state.travelled = false;
    state.played = 0;
    set_mode(Mode::None);
    const auto& levels = annihilation::campaign_levels();
    using To = sandbox::Toybox::To;
    state.box->forget(state.run->on() ? To::Nowhere : again ? To::Same : std::find(levels.begin(), levels.end(), play.level) != levels.end() ? To::Other : To::Nowhere);
    state.shelf->set_level(play.level);
}

// What goes on or off for the whole level is said.
void tell_tools() {
    if (state.run->on()) return;
    const sandbox::WorldWishes& wishes = state.menu->world();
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

// A battledrone joins the squad as in the multiplayer: beside it, at the press of a button.
void offer_squad(bool pressed) {
    state.recruit = state.mode == Mode::None && !elsewhere() && !state.run->on() ? state.box->recruit() : sandbox::Toybox::Pick{};
    if (state.recruit && pressed) {
        say(state.box->enlist(state.recruit));
        state.recruit = {};
    }
}

// The button as OpenRAC has it for the player's pad or keyboard, before the words.
void draw_offer(const openrac_overlay* overlay) {
    constexpr float size = 0.9f, high = 26, gap = 10, y = kScreenHigh * 0.74f;
    const char* const words = "Add to squad";
    const float width = state.brush->width(), across = annihilation::kOverlayWide / width, down = annihilation::kOverlayHigh / kScreenHigh;
    const float button = overlay->text_width(overlay->context, high * down, OPENRAC_UI_TRIANGLE) / across;
    const float w = button + gap + state.brush->letters().measure(words, size, sandbox::Face::Narrow), x = (width - w) / 2;
    sandbox::Slate slate;
    slate.fill(x - 14, y - 5, w + 28, high + 10, 0x000000A0);
    slate.text(x + button + gap, y + 2, size, sandbox::Face::Narrow, 0xFFFFFFFF, words);
    state.brush->paint(overlay, slate, *state.portraits);
    overlay->text(overlay->context, x * across, y * down, high * down, 0xFFFFFFFF, OPENRAC_UI_TRIANGLE);
}

void draw_notice() {
    if (state.notice_ticks <= 0) return;
    --state.notice_ticks;
    const auto alpha = static_cast<std::uint32_t>(std::min(1.0f, static_cast<float>(state.notice_ticks) / kFades) * 255.0f);
    const float size = 0.8f, width = state.brush->width();
    const std::string text = state.brush->letters().fit(state.notice, width - 80, size, sandbox::Face::Narrow);
    const float w = state.brush->letters().measure(text, size, sandbox::Face::Narrow);
    const bool menu = state.mode == Mode::Menu && !state.menu->dragging();
    const float x = (width - w) / 2, y = menu ? 6.0f : kScreenHigh * 0.8f;
    state.slate.fill(x - 14, y - 3, w + 28, 26, alpha * 2 / 3);
    state.slate.text(x, y, size, sandbox::Face::Narrow, 0xFFFFFF00 | alpha, text);
}

// What the run has to show, and what the player answers.
void run_page(const sandbox::Hands& hands) {
    const auto answer = state.screen->tick(hands, state.pad, eye(), state.run->view(), state.mode == Mode::Run && !state.run->asks(), state.slate);
    play_noise(state.screen->take_noise());
    if (state.mode != Mode::Run) return;
    if (answer.card >= 0) state.run->choose(answer.card);
    if (answer.skip) state.run->skip();
    if (answer.leave) {
        state.run->leave();
        state.travelled = true;
    }
    if (answer.abandon) state.run->abandon();
    if (answer.close || (hands.escape && !state.run->asks())) set_mode(Mode::None);
}

// As the port names the button on the pad that is in use: R3 on one of Sony's, RS on an Xbox one.
std::string gadget_button() {
    if (!state.gadget_pad) return "";
    // For Sony's it gives a character of the game's font, and for the keyboard a key.
    int kind = 0;
    const std::string label = state.mod->button_label(state.gadget_pad, &kind);
    if (!label.empty() && kind == OPENRAC_BUTTONS_LETTERS) return label;
    return state.gadget_pad == OPENRAC_PAD_L3 ? "L3" : state.gadget_pad == OPENRAC_PAD_R3 ? "R3" : "Select";
}

void tick_run(bool use) {
    sandbox::RogueRun::Keys keys;
    keys.use = use;
    keys.gadget = std::exchange(state.gadget, false);
    keys.page = state.mode != Mode::None;
    keys.gadget_name = state.pad ? gadget_button() : state.gadget_name;
    const bool was = state.run->on(), asked = state.run_asks;
    state.run->tick(keys);
    play_noise(state.run->take_noise());
    if (was) state.menu->set_rogue(state.run->profile());
    if (state.run->asks() && state.mode != Mode::Run) set_mode(Mode::Run);
    else if ((asked && !state.run->asks() && state.mode == Mode::Run) || state.run->busy()) set_mode(Mode::None);
    state.run_asks = state.run->asks();
}

void draw_pointer() {
    const float x = state.x, y = state.y;
    for (const bool shadow : {true, false}) {
        const float off = shadow ? 1.5f : 0.0f;
        const std::uint32_t colour = shadow ? 0x000000C0 : 0xFFFFFFFF;
        state.slate.quad(x + off, y + off, x + off, y + off, x + off, y + 22 + off, x + 16 + off, y + 15 + off, colour);
    }
}

void frame() {
    state.slate.clear();
    if (!state.mod->has_input()) return;
    const auto input = state.mod->input();
    arrive();
    const int phase = state.mod->play_status().phase;
    if (state.untold && (phase == OPENRAC_PLAY_PLAYING || phase == OPENRAC_PLAY_SCENE)) {
        state.untold = false;
        state.run->arrive(state.level);
    }
    if (!playing()) {
        if (state.mode != Mode::None) set_mode(Mode::None);
        state.run->pause(phase);
        // The scenes of a planet and the way there are not what a run is for.
        if (state.run->on() && phase == OPENRAC_PLAY_SCENE && ++state.scene_ticks % 45 == 1) state.mod->play_skip();
        if (state.run->busy()) run_page({state.brush->width()});
        state.box->pause();
        state.recruit = {};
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
        sandbox::Scene scene = std::move(*state.to_come);
        state.to_come.reset();
        load_scene(std::move(scene));
    }
    if (elsewhere()) {
        if (state.mode != Mode::None) set_mode(Mode::None);
        state.keep_from_game = state.swallow = false;
    } else {
        read_keys(input);
        read_pad();
    }
    const sandbox::Hands hands = state.pad ? pad_hands() : mouse_hands(input);
    const bool use = (state.pressed & OPENRAC_PAD_TRIANGLE) != 0;
    offer_squad(use);
    state.pressed = 0;
    if (state.run->on()) {
        tick_run(use);
        run_page(hands);
    }
    if (state.mode == Mode::Menu) {
        sandbox::Facts facts;
        facts.level = state.level;
        facts.things = state.box->count();
        facts.hero = state.guise->now();
        facts.fighters = state.box->fighters();
        facts.cramped = state.box->cramped();
        facts.has = [](const sandbox::Arm& arm) { return state.armoury->has(arm) ? state.armoury->level(arm) : 0; };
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
        if (hands.escape && !busy) set_mode(Mode::None);
    }
    play_noise(state.menu->take_noise());
    if (state.mode != Mode::None && state.pad) draw_pointer();
    draw_notice();
    const sandbox::WorldWishes& wishes = state.menu->world();
    sandbox::Toybox::World& world = state.box->world();
    world.unhurt = wishes.unhurt || state.run->unhurt();
    world.still = wishes.still || state.run->still();
    world.chaos = wishes.chaos;
    tell_tools();
    world.slow = 1.0f / static_cast<float>(1 << wishes.slow);
    state.box->tick();
    state.armoury->tick(wishes.ammo);
    state.guise->tick();
    state.portraits->prepare(state.slate);
    share_mouse(input);
}

void draw(void*, const openrac_overlay* overlay) {
    state.brush->look(overlay, eye());
    state.brush->paint(overlay, state.slate, *state.portraits);
    if (state.recruit) draw_offer(overlay);
    if (const auto& button = state.screen->button(); button.high > 0 && state.run->on())
        overlay->text(overlay->context, button.x * annihilation::kOverlayWide / state.brush->width(), button.y * annihilation::kOverlayHigh / kScreenHigh, button.high * annihilation::kOverlayHigh / kScreenHigh, 0xFFFFFFFF, OPENRAC_UI_TRIANGLE);
}

std::uint32_t button_named(const std::string& name) {
    if (name == "l3") return OPENRAC_PAD_L3;
    if (name == "r3") return OPENRAC_PAD_R3;
    if (name == "select") return OPENRAC_PAD_SELECT;
    return 0;
}

void load(openrac::Mod& mod) {
    if (mod.game() != "rac3" || mod.version() != "pal") throw openrac::Error("this mod is for the PAL disc of Ratchet & Clank: Up Your Arsenal");
    state.mod = &mod;
    const auto key = [&mod](const char* name) { return openrac::bind_from_name(mod.setting<std::string>(name)); };
    state.menu_key.key = key("menu_key");
    state.hand_key.key = key("grab_key");
    state.search_key = key("search_key");
    state.undo_key = key("undo_key");
    state.gadget_key = key("gadget_key");
    // "KeyQ" is Q to the player.
    const auto name = [&mod](const char* of) {
        const std::string text = mod.setting<std::string>(of);
        return text.rfind("Key", 0) == 0 ? text.substr(3) : text;
    };
    state.menu_name = name("menu_key");
    state.undo_name = name("undo_key");
    state.hand_name = name("grab_key");
    state.gadget_name = name("gadget_key");
    state.menu_pad = button_named(mod.setting<std::string>("menu_pad"));
    state.gadget_pad = button_named(mod.setting<std::string>("gadget_pad"));
    const auto levels = std::filesystem::u8path(mod.levels_folder()), own = std::filesystem::u8path(mod.data_dir());
    state.brush = std::make_unique<sandbox::Brush>(mod);
    if (!state.brush->works()) throw openrac::Error("this OpenRAC cannot show the menu");
    state.scenery = std::make_unique<annihilation::Scenery>(levels, own);
    state.folder = std::make_unique<sandbox::Folder>(own);
    state.shelf = std::make_unique<sandbox::Shelf>(state.scenery->any() ? state.scenery.get() : nullptr);
    state.shelf->set_favourites(state.folder->favourites());
    show_scenes();
    state.portraits = std::make_unique<sandbox::Portraits>(mod, levels, own);
    state.box = std::make_unique<sandbox::Toybox>(mod, *state.scenery);
    state.armoury = std::make_unique<sandbox::Armoury>(mod);
    state.guise = std::make_unique<sandbox::Guise>(mod);
    state.menu = std::make_unique<sandbox::SpawnMenu>(*state.shelf, state.brush->letters());
    state.menu->set_war(state.folder->warfare());
    state.hand = std::make_unique<sandbox::Hand>(*state.box, state.brush->letters());
    state.run = std::make_unique<sandbox::RogueRun>(mod, *state.box, *state.armoury, *state.folder);
    state.menu->set_rogue(state.run->profile());
    state.screen = std::make_unique<sandbox::rogue::RunScreen>(state.brush->letters());
    // Over the scenes too: a planet's title is there while its own begins.
    if (!mod.on_overlay_phases(&draw, nullptr, OPENRAC_OVERLAY_PLAYING | OPENRAC_OVERLAY_SCENE)) mod.on_overlay(&draw);
    mod.on_pad(&on_pad);
    mod.on_tick_boundary([](auto) { frame(); });
    if (mod.has_services()) mod.on_mods_loaded([] { state.creator = state.mod->service<CreatorService>("annihilation-creator/screen"); });
    mod.info("scenes are in " + mod.data_dir());
}

}  // namespace

OPENRAC_MOD_CPP("sandbox", "0.6.0", load)

extern "C" OPENRAC_MOD_EXPORT void openrac_mod_unload(void) {
    if (state.box) state.box->remove(sandbox::Toybox::Which::All);
    if (state.guise) state.guise->leave();
    state.portraits.reset();
}
