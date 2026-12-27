// Annihilation Creator: custom Annihilation Nation challenges, made in the game (editor.cpp), shared as
// JSON (challenge.cpp, library.cpp) and run by the arena itself (arena.cpp). This file joins them to
// OpenRAC: the buttons, the keyboard and the frame.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <openrac/mod.hpp>
#include <string>

#include "arena.hpp"
#include "catalogue.hpp"
#include "clipboard.hpp"
#include "editor.hpp"
#include "library.hpp"
#include "menu.hpp"
#include "originals.hpp"
#include "records.hpp"
#include "screen.hpp"

namespace {

using annihilation::Key;

// The pad's buttons that move the editor. The report's bits are 0 when down.
struct PadKey {
    std::uint32_t button;
    Key key;
    bool repeats;
};
const PadKey kPadKeys[] = {
    {OPENRAC_PAD_UP, Key::Up, true},          {OPENRAC_PAD_DOWN, Key::Down, true},
    {OPENRAC_PAD_LEFT, Key::Left, true},      {OPENRAC_PAD_RIGHT, Key::Right, true},
    {OPENRAC_PAD_L1, Key::Less, true},        {OPENRAC_PAD_R1, Key::More, true},
    {OPENRAC_PAD_CROSS, Key::Choose, false},  {OPENRAC_PAD_SQUARE, Key::Add, false},
    {OPENRAC_PAD_CIRCLE, Key::Remove, false}, {OPENRAC_PAD_TRIANGLE, Key::Back, false},
};
constexpr int kRepeatAfter = 20, kRepeatEach = 4;  // reports
constexpr int kNoticeTicks = 5 * 60;
constexpr int kClicked = 4;

// HID usages (openrac/keys.h).
constexpr int kKeyA = 0x04, kKeyOne = 0x1E, kKeyEnter = 0x28, kKeyEscape = 0x29, kKeyBackspace = 0x2A,
              kKeySpace = 0x2C, kKeyMinus = 0x2D, kKeyQuote = 0x34, kKeyComma = 0x36, kKeyPeriod = 0x37,
              kKeySlash = 0x38, kKeyLeftShift = 0xE1, kKeyRightShift = 0xE5;

struct State {
    openrac::Mod* mod = nullptr;
    std::unique_ptr<annihilation::Library> library;
    std::unique_ptr<annihilation::Editor> editor;
    std::unique_ptr<annihilation::Arena> arena;
    std::unique_ptr<annihilation::Menu> menu;
    std::unique_ptr<annihilation::Screen> screen;
    annihilation::Records records;
    std::uint32_t open_button = 0;
    int open_key = 0;
    std::string open_name;       // of the two, for the player: "R3 or F6"
    bool prompt = true;

    std::uint32_t held = 0;      // the pad's buttons at its last report
    int held_for = 0;            // reports the held direction has been down
    bool swallow = false;        // until every button is up: the press that closed the editor is not the game's
    bool reopen = false;         // the editor, once the arena's menu is back
    std::string reopen_says;
    bool from_editor = false;    // the challenge was started there, and it opens again after it
    std::string notice;          // how a challenge from the menu ended, for a while
    int notice_ticks = 0;
    bool notice_seen = false;    // it was over the fight already: the menu's alone
    bool key_down = false;       // some key of the keyboard is, which may be a letter being typed
    bool any_key = false;        // any key at all is: what the pad reports may be the keyboard's
    bool typed = false;          // it was taken as typing: not the button it is to the game too, until it is up
    bool may_type = false;       // the keys were up since typing began: the one that began it is not a letter
    bool was_open = false;       // the editor, at the last frame
    int clicked = 0;             // ticks for which a button is the mouse's, to the game
} state;

bool can_open() {
    const auto play = state.mod->play_status();
    return (play.phase == OPENRAC_PLAY_PLAYING || state.menu->open()) && !state.arena->busy() && state.screen->available();
}

// `challenge` begins; why not, or "".
std::string play(const annihilation::Challenge& challenge, bool from_editor) {
    std::string wrong = state.arena->start(challenge);
    if (wrong.empty()) state.from_editor = from_editor;
    return wrong;
}

void notify(std::string text) {
    state.notice = std::move(text);
    state.notice_ticks = kNoticeTicks;
    state.notice_seen = false;
}

void try_course(bool here) {
    if (state.editor->builder().carrying()) state.editor->builder().say("Put it down first.");
    else state.arena->try_course(state.editor->challenge(), here);
}

void toggle() {
    // While a course is built it is for going to it and back.
    if (state.arena->trying()) state.arena->stop_trying("");
    else if (state.arena->building() && !state.editor->is_open()) try_course(true);
    else if (state.editor->is_open()) state.editor->close();
    else if (const auto* entry = can_open() ? state.menu->challenge() : nullptr) state.editor->open_on(*entry);
    else if (can_open()) state.editor->open();
}

// ---- the pad --------------------------------------------------------------------------------------------

// The left stick as the arrows: the keyboard's walking keys are the stick to the game.
std::uint32_t stick(const std::uint8_t* report, int size) {
    if (size < 6) return 0;
    const int x = report[4] - 0x80, y = report[5] - 0x80;
    if (std::max(std::abs(x), std::abs(y)) < 0x50) return 0;
    if (std::abs(x) > std::abs(y)) return x < 0 ? OPENRAC_PAD_LEFT : OPENRAC_PAD_RIGHT;
    return y < 0 ? OPENRAC_PAD_UP : OPENRAC_PAD_DOWN;
}

void clear(std::uint8_t* report, int size) {
    report[0] = report[1] = 0xFF;
    for (int i = 2; i < size; ++i) report[i] = i < 6 ? 0x80 : 0;
}

void on_pad(int port, std::uint8_t* report, int size) {
    if (port != 0 || size < 2) return;
    // A fight without a hero: all but the pause menu's button is the camera's.
    if (state.arena->watching() && state.mod->play_status().phase == OPENRAC_PLAY_PLAYING) {
        state.arena->spectator().pad(report, size);
        state.held = ~0u;
        state.swallow = true;
        return;
    }
    // A course is built: the cursor's, but for the button that lets the player try it.
    if (state.arena->building() && !state.editor->is_open() && state.mod->play_status().phase == OPENRAC_PLAY_PLAYING) {
        const std::uint32_t down = static_cast<std::uint16_t>(~(report[0] | report[1] << 8));
        if (down & ~state.held & state.open_button) try_course(true);
        state.held = down;
        state.swallow = true;
        state.arena->workshop().pad(report, size);
        return;
    }
    const std::uint32_t buttons = static_cast<std::uint16_t>(~(report[0] | report[1] << 8));
    const bool open = state.editor->is_open();
    if (open && state.mod->has_input() && (state.mod->input().raw().mouse_held | state.mod->input().raw().mouse_pressed)) state.clicked = kClicked;
    state.arena->workshop().hold(buttons);
    const std::uint32_t down = open ? buttons | stick(report, size) : buttons;
    const std::uint32_t pressed = down & ~state.held;
    state.held_for = down == state.held ? state.held_for + 1 : 0;
    state.held = down;
    if (pressed && !state.any_key) state.editor->at_keyboard(false);

    if (state.open_button && (pressed & state.open_button)) {
        toggle();
        // The button may do something in the game too: not this time.
        if (open || state.editor->is_open() || state.arena->building()) state.swallow = true;
    } else if (open && !state.typed && !state.clicked && !(state.editor->typing() && state.key_down)) {
        for (const PadKey& each : kPadKeys) {
            const bool again = each.repeats && (down & each.button) && state.held_for >= kRepeatAfter &&
                               (state.held_for - kRepeatAfter) % kRepeatEach == 0;
            if (!(pressed & each.button) && !again) continue;
            state.editor->press(each.key);
            break;
        }
        state.swallow = true;
    } else if (!open && state.menu->open()) {
        // The terminal's menu: some presses are for our lines, and while a challenge gets ready none count.
        if (state.arena->busy() || state.menu->press(pressed) != 0) state.swallow = true;
    }
    if (state.swallow || state.editor->is_open()) {
        if (!state.editor->is_open() && buttons == 0) state.swallow = false;
        clear(report, size);
    }
    if (state.arena->wants_start() && state.menu->open()) report[1] &= static_cast<std::uint8_t>(~(OPENRAC_PAD_CROSS >> 8));
}

// ---- the keyboard --------------------------------------------------------------------------------------

char letter(int usage, bool shift) {
    if (usage >= kKeyA && usage < kKeyA + 26) return static_cast<char>((shift ? 'A' : 'a') + usage - kKeyA);
    if (usage >= kKeyOne && usage < kKeyOne + 10) return shift && usage == kKeyOne ? '!' : "1234567890"[usage - kKeyOne];
    switch (usage) {
        case kKeySpace: return ' ';
        case kKeyMinus: return shift ? '_' : '-';
        case kKeyQuote: return shift ? '"' : '\'';
        case kKeyComma: return ',';
        case kKeyPeriod: return '.';
        case kKeySlash: return shift ? '?' : '/';
        case kKeyBackspace: return '\b';
        default: return 0;
    }
}

void read_keyboard() {
    if (!state.mod->has_input()) return;
    const auto input = state.mod->input();
    // A tap's button comes a tick after its key at the latest.
    if (!state.any_key) state.typed = false;
    state.key_down = state.any_key = false;
    if (!input.focused() || input.overlay()) return;
    for (int usage = kKeyA; usage < OPENRAC_KEY_COUNT; ++usage)
        if (input.held(usage) || input.pressed(usage)) state.any_key = true;
    if (state.any_key) state.editor->at_keyboard(true);
    if (!state.editor->typing()) state.may_type = false;
    else {
        const bool shift = input.held(kKeyLeftShift) || input.held(kKeyRightShift);
        for (int usage = kKeyA; usage <= kKeySlash; ++usage) {
            if (input.held(usage) || input.pressed(usage)) state.key_down = true;
            if (!state.may_type || !input.pressed(usage)) continue;
            state.typed = true;
            if (usage == kKeyEnter || usage == kKeyEscape) {
                // Enter ends a text, and takes what a search found.
                state.editor->press(usage == kKeyEnter && !state.editor->writing() ? Key::Choose : Key::Back);
                return;
            }
            if (const char c = letter(usage, shift)) state.editor->type(c);
        }
        if (!state.key_down) state.may_type = true;
        // A key that is no letter still closes the editor.
        if (state.open_key <= kKeySlash) return;
    }
    if (state.open_key && input.pressed(state.open_key)) toggle();
}

// The editor's own pages, with the mouse. In menus OpenRAC gives the game buttons for it too.
void point_at_page() {
    if (!state.mod->has_input()) return;
    const auto input = state.mod->input();
    if (state.clicked > 0) --state.clicked;
    if (!state.editor->is_open() || !input.focused() || input.overlay()) return;
    const openrac_input& raw = input.raw();
    if (raw.mouse_held || raw.mouse_pressed || raw.wheel_y != 0) state.clicked = kClicked;
    const auto under = state.screen->under(state.editor->view(), input.pointer_x(), input.pointer_y());
    if (raw.mouse_dx != 0 || raw.mouse_dy != 0 || raw.mouse_pressed) state.editor->point(under.line, under.column);
    if (raw.wheel_y != 0) state.editor->press(raw.wheel_y > 0 ? Key::Up : Key::Down);
    if (raw.mouse_pressed & OPENRAC_MOUSE_RIGHT) state.editor->press(Key::Back);
    if (!(raw.mouse_pressed & OPENRAC_MOUSE_LEFT)) return;
    if (under.button) state.editor->press(*under.button);
    else if (under.line >= 0) state.editor->click(input.held(kKeyLeftShift) || input.held(kKeyRightShift));
}

// ---- the frame -----------------------------------------------------------------------------------------

// Near the arena's terminal, waiting, the player hears of the editor.
bool at_the_terminal() {
    const auto play = state.mod->play_status();
    if (!state.prompt || play.level != annihilation::kArenaLevel || play.phase != OPENRAC_PLAY_PLAYING) return false;
    return state.arena->beside_terminal();
}

void frame() {
    // Opened in the pause menu's place, a level's end or a death: not over those.
    if (state.editor->is_open() && state.mod->play_status().phase != OPENRAC_PLAY_PLAYING && !state.menu->open())
        state.editor->close();
    read_keyboard();
    point_at_page();
    state.arena->tick();
    if (state.editor->building() && !state.arena->builds()) state.editor->stop_building();
    if (const auto result = state.arena->take_result()) {
        if (result->won) state.records.add_win(*state.mod, state.arena->challenge());
        if (state.from_editor && state.arena->challenge().course) {
            state.reopen = true;
            state.reopen_says = result->text;
        } else if (state.from_editor && can_open()) {
            state.editor->open();
            state.editor->announce(result->text);
        } else if (!result->shown) {
            notify(result->text);
            state.notice_seen = result->seen;
        }
        state.from_editor = false;
        state.menu->reload();
    }
    // The arena shows how a course ended, and goes back to its menu, first.
    if (state.reopen && (state.arena->busy() || state.mod->play_status().level != annihilation::kArenaLevel)) state.reopen = false;
    if (state.reopen && state.menu->open() && can_open()) {
        state.reopen = false;
        state.editor->open();
        state.editor->announce(state.reopen_says);
    }
    if (state.arena->building() && state.arena->workshop().take_menu()) state.editor->open();
    if (const auto ask = state.menu->take_ask()) {
        if (ask->kind == annihilation::Menu::Ask::Create) state.editor->open_new();
        else if (const std::string wrong = play(ask->entry.challenge, false); !wrong.empty()) notify(wrong);
    }
    if (state.notice_ticks > 0 && --state.notice_ticks == 0) state.notice.clear();
    const bool open = state.editor->is_open();
    // What the editor wrote is in the menu's list once it closes.
    if (state.was_open && !open) state.menu->reload();
    state.was_open = open;
    state.screen->play(state.editor->take_sound());
    std::string message = state.arena->status();
    if (message.empty()) message = state.notice;
    if (open && state.arena->building()) message.clear();
    // The arena's menu says it in its own description.
    const bool menu = !open && state.menu->open();
    state.menu->say(menu ? message : "");
    state.menu->tick();
    if (menu || (state.notice_seen && message == state.notice)) message.clear();
    if (message.empty() && !open && !state.arena->busy() && !state.open_name.empty() && at_the_terminal())
        message = state.open_name + ": Challenge Editor";
    const annihilation::View view = open ? state.editor->view() : annihilation::View{};
    state.screen->hide_hud(state.arena->watching() || state.arena->building());
    state.screen->show(open ? &view : nullptr, message);
}

std::uint32_t button_named(const std::string& name) {
    if (name == "l3") return OPENRAC_PAD_L3;
    if (name == "r3") return OPENRAC_PAD_R3;
    if (name == "select") return OPENRAC_PAD_SELECT;
    return 0;
}

void load(openrac::Mod& mod) {
    if (mod.game() != "rac3" || mod.version() != "pal")
        throw openrac::Error("this mod is for the PAL disc of Ratchet & Clank: Up Your Arsenal");
    state.mod = &mod;
    state.open_button = button_named(mod.setting<std::string>("open_pad"));
    state.open_key = openrac::bind_from_name(mod.setting<std::string>("open_key"));
    const std::string button = mod.setting<std::string>("open_pad"), key = mod.setting<std::string>("open_key");
    if (state.open_button) state.open_name = button == "select" ? "Select" : button == "l3" ? "L3" : "R3";
    if (state.open_key) state.open_name += (state.open_name.empty() ? "" : " or ") + key;
    state.prompt = mod.setting<bool>("prompt");
    state.library = std::make_unique<annihilation::Library>(std::filesystem::u8path(mod.data_dir()) / "challenges");
    state.arena = std::make_unique<annihilation::Arena>(mod);
    state.editor = std::make_unique<annihilation::Editor>(
        *state.library,
        annihilation::EditorHost{
            [](const annihilation::Challenge& challenge) { return play(challenge, true); },
            [](const std::string& text) { return state.mod->clipboard_set(text); },
            [] { return annihilation::clipboard_text(); },
            [](const annihilation::Challenge& challenge) {
                std::string wrong = state.arena->start_building(challenge, state.editor->builder());
                if (wrong.empty()) state.from_editor = true;
                return wrong;
            },
            &try_course,
            [] { state.arena->stop_building(); },
            [] { return annihilation::original_names(*state.mod); },
            [](int index) { return annihilation::original(*state.mod, index); },
        });
    state.menu = std::make_unique<annihilation::Menu>(
        mod, *state.library, [](const annihilation::Challenge& challenge) { return state.records.wins(challenge); });
    state.menu->set_edit_button(state.open_name);
    state.records.follow(mod);
    state.screen = std::make_unique<annihilation::Screen>(mod);
    if (!mod.has_guest_block()) throw openrac::Error("this OpenRAC cannot show the editor");
    mod.on_pad(&on_pad);
    mod.on_tick_boundary([](auto) { frame(); });
    mod.on_frame([] { state.arena->before_drawing(); });
    mod.info("challenges are in " + annihilation::shown(state.library->folder()));
}

}  // namespace

OPENRAC_MOD_CPP("annihilation-creator", "0.2.0", load)

extern "C" OPENRAC_MOD_EXPORT void openrac_mod_unload(void) {
    if (state.arena) state.arena->stop();
}
