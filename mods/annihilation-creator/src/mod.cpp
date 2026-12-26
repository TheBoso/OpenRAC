// Annihilation Creator: custom Annihilation Nation challenges, made in the game (editor.cpp), shared as
// JSON (challenge.cpp, library.cpp) and run by the arena itself (arena.cpp). This file joins them to
// OpenRAC: the buttons, the keyboard, the drawing and the frame.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <mutex>
#include <openrac/mod.hpp>
#include <string>

#include "arena.hpp"
#include "catalogue.hpp"
#include "clipboard.hpp"
#include "editor.hpp"
#include "library.hpp"
#include "menu.hpp"
#include "records.hpp"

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
    annihilation::Records records;
    std::uint32_t open_button = 0;
    int open_key = 0;
    std::string open_name;       // of the two, for the player: "R3 or F6"
    bool prompt = true;

    std::uint32_t held = 0;      // the pad's buttons at its last report
    int held_for = 0;            // reports the held direction has been down
    bool swallow = false;        // until every button is up: the press that closed the editor is not the game's
    bool from_editor = false;    // the challenge was started there, and it opens again after it
    std::string notice;          // how a challenge from the menu ended, for a while
    int notice_ticks = 0;
    bool key_down = false;       // some key of the keyboard is, which may be a letter being typed
    bool any_key = false;        // any key at all is: what the pad reports may be the keyboard's
    bool typed = false;          // it was taken as typing: not the button it is to the game too, until it is up
    bool may_type = false;       // the keys were up since typing began: the one that began it is not a letter

    std::mutex drawn;            // the overlay is drawn on another thread
    annihilation::View view;
    bool view_open = false;
    std::string status;
    std::string hint;
} state;

bool can_open() {
    const auto play = state.mod->play_status();
    return (play.phase == OPENRAC_PLAY_PLAYING || state.menu->open()) && !state.arena->busy();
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
}

void toggle() {
    if (state.editor->is_open()) state.editor->close();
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
    const std::uint32_t buttons = static_cast<std::uint16_t>(~(report[0] | report[1] << 8));
    const bool open = state.editor->is_open();
    const std::uint32_t down = open ? buttons | stick(report, size) : buttons;
    const std::uint32_t pressed = down & ~state.held;
    state.held_for = down == state.held ? state.held_for + 1 : 0;
    state.held = down;
    if (pressed && !state.any_key) state.editor->at_keyboard(false);

    if (state.open_button && (pressed & state.open_button)) {
        toggle();
        // The button may do something in the game too: not this time.
        if (open || state.editor->is_open()) state.swallow = true;
    } else if (open && !state.typed && !(state.editor->typing() && state.key_down)) {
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

// ---- the picture ---------------------------------------------------------------------------------------

constexpr std::uint32_t kPanel = 0x0A1626E8u, kEdge = 0x66CCFFFFu, kTitle = 0xFFD040FFu, kText = 0xE8F4FFFFu,
                        kDim = 0x7890A0FFu, kValue = 0x80D8FFFFu, kBar = 0x2C78B090u;

// `text` cut to `width`, with dots when something is.
std::string fit(const openrac_overlay* overlay, float height, std::string text, float width) {
    if (overlay->text_width(overlay->context, height, text.c_str()) <= width) return text;
    while (!text.empty() && overlay->text_width(overlay->context, height, (text + "...").c_str()) > width) {
        // Whole UTF-8 characters.
        do {
            const unsigned char last = static_cast<unsigned char>(text.back());
            text.pop_back();
            if ((last & 0xC0) != 0x80) break;
        } while (!text.empty());
    }
    return text + "...";
}

// `text` in lines no wider than `width`, broken at spaces, at most `most` of them.
std::vector<std::string> wrap(const openrac_overlay* overlay, float height, const std::string& text, float width, int most) {
    std::vector<std::string> lines;
    std::string line;
    std::size_t at = 0;
    while (at < text.size()) {
        std::size_t space = text.find(' ', at);
        if (space == std::string::npos) space = text.size();
        const std::string word = text.substr(at, space - at);
        const std::string longer = line.empty() ? word : line + " " + word;
        if (!line.empty() && overlay->text_width(overlay->context, height, longer.c_str()) > width) {
            lines.push_back(line);
            line = word;
        } else {
            line = longer;
        }
        at = space + 1;
    }
    if (!line.empty()) lines.push_back(line);
    if (static_cast<int>(lines.size()) > most) {
        std::string rest = lines[static_cast<std::size_t>(most) - 1];
        for (std::size_t i = static_cast<std::size_t>(most); i < lines.size(); ++i) rest += " " + lines[i];
        lines.resize(static_cast<std::size_t>(most));
        lines.back() = rest;
    }
    for (std::string& each : lines) each = fit(overlay, height, each, width);
    return lines;
}

void centred(const openrac_overlay* overlay, float y, float height, std::uint32_t colour, const std::string& text) {
    const float width = overlay->text_width(overlay->context, height, text.c_str());
    overlay->rect(overlay->context, 256 - width / 2 - 10, y - 5, width + 20, height + 10, kPanel);
    overlay->text(overlay->context, 256 - width / 2, y, height, colour, text.c_str());
}

void draw(void*, const openrac_overlay* overlay) {
    if (!overlay) return;
    const std::lock_guard<std::mutex> lock(state.drawn);
    if (!state.view_open) {
        if (!state.status.empty()) {
            float y = 60;
            for (const std::string& line : wrap(overlay, 15, state.status, 440, 2)) {
                centred(overlay, y, 15, kTitle, line);
                y += 25;
            }
        }
        else if (!state.hint.empty()) centred(overlay, 372, 12, kText, state.hint);
        return;
    }
    constexpr float x = 76, y = 44, w = 360, h = 352, pad = 14, row = 17, size = 12;
    constexpr int visible = 14;
    const annihilation::View& view = state.view;
    const auto rect = [&](float rx, float ry, float rw, float rh, std::uint32_t colour) {
        overlay->rect(overlay->context, rx, ry, rw, rh, colour);
    };
    const auto text = [&](float tx, float ty, float height, std::uint32_t colour, const std::string& line) {
        overlay->text(overlay->context, tx, ty, height, colour, line.c_str());
    };
    rect(x, y, w, h, kPanel);
    rect(x, y, w, 2, kEdge);
    rect(x, y + h - 2, w, 2, kEdge);
    text(x + pad, y + 10, 16, kTitle, fit(overlay, 16, view.title, w - pad * 2));

    const int count = static_cast<int>(view.lines.size());
    const int first = std::max(0, std::min(view.cursor - visible / 2, count - visible));
    const float top = y + 38;
    for (int i = first; i < std::min(count, first + visible); ++i) {
        const annihilation::Line& line = view.lines[static_cast<std::size_t>(i)];
        const float ly = top + static_cast<float>(i - first) * row;
        if (i == view.cursor) rect(x + 6, ly - 3, w - 12, row, kBar);
        const float value_width = std::min(w * 0.55f, line.value.empty() ? 0 : overlay->text_width(overlay->context, size, line.value.c_str()));
        text(x + pad, ly, size, line.enabled ? kText : kDim, fit(overlay, size, line.label, w - pad * 3 - value_width));
        if (!line.value.empty())
            text(x + w - pad - value_width, ly, size, line.enabled ? kValue : kDim, fit(overlay, size, line.value, w * 0.55f));
    }
    // How far down a long list is.
    if (count > visible) {
        const float track = row * visible;
        rect(x + w - 5, top + track * static_cast<float>(first) / static_cast<float>(count), 2,
             track * visible / static_cast<float>(count), kEdge);
    }
    float ny = y + h - 62;
    rect(x + pad, ny - 5, w - pad * 2, 1, kBar);
    for (const std::string& line : wrap(overlay, 11, view.note, w - pad * 2, 3)) {
        text(x + pad, ny, 11, kText, line);
        ny += 13;
    }
    text(x + pad, y + h - 17, 11, kDim, fit(overlay, 11, view.hint, w - pad * 2));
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
    state.arena->tick();
    if (const auto result = state.arena->take_result()) {
        if (result->won) state.records.add_win(*state.mod, state.arena->challenge());
        if (state.from_editor && can_open()) {
            state.editor->open();
            state.editor->announce(result->text);
        } else if (!result->shown) {
            notify(result->text);
        }
        state.from_editor = false;
        state.menu->reload();
    }
    state.menu->tick();
    if (const auto ask = state.menu->take_ask()) {
        if (ask->kind == annihilation::Menu::Ask::Create) state.editor->open_new();
        else if (const std::string wrong = play(ask->entry.challenge, false); !wrong.empty()) notify(wrong);
    }
    if (state.notice_ticks > 0 && --state.notice_ticks == 0) state.notice.clear();
    const bool open = state.editor->is_open();
    // What the editor wrote is in the menu's list once it closes.
    if (state.view_open && !open) state.menu->reload();
    const bool near = !open && !state.arena->busy() && at_the_terminal();
    annihilation::View view = open ? state.editor->view() : annihilation::View{};
    std::string hint;
    if (near && !state.open_name.empty()) hint = state.open_name + ": challenge editor";
    const std::lock_guard<std::mutex> lock(state.drawn);
    state.view = std::move(view);
    state.view_open = open;
    state.status = state.arena->status();
    if (state.status.empty()) state.status = state.notice;
    state.hint = std::move(hint);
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
        });
    state.menu = std::make_unique<annihilation::Menu>(
        mod, *state.library, [](const annihilation::Challenge& challenge) { return state.records.wins(challenge); });
    state.menu->set_edit_button(state.open_name);
    state.records.follow(mod);
    // Over the game's menus too: the terminal's is one.
    if (!mod.on_overlay_phases(&draw, nullptr, OPENRAC_OVERLAY_PLAYING | OPENRAC_OVERLAY_MENU))
        throw openrac::Error("this OpenRAC cannot draw the editor");
    mod.on_pad(&on_pad);
    mod.on_tick_boundary([](auto) { frame(); });
    mod.info("challenges are in " + annihilation::shown(state.library->folder()));
}

}  // namespace

OPENRAC_MOD_CPP("annihilation-creator", "0.1.0", load)

extern "C" OPENRAC_MOD_EXPORT void openrac_mod_unload(void) {
    if (state.arena) state.arena->stop();
}
