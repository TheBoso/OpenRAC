#include "menu.hpp"

#include <algorithm>
#include <cstring>

#include "catalogue.hpp"

namespace annihilation {
namespace {

using openrac::gaddr;

// The PAL level's globals and functions.
constexpr gaddr kTerminal = 0x001DE550;        // arena_terminal_moby
constexpr gaddr kCursor = 0x001DE554;          // arena_menu_cursor, a byte: the line under it
constexpr gaddr kScroll = 0x001DE555;          // arena_menu_scroll, a byte: the first line shown
constexpr gaddr kWinCount = 0x001E1708;        // arena_menu_win_count_text, 8 bytes
constexpr gaddr kPrize = 0x001E1710;           // arena_menu_prize_text, 8 bytes
constexpr gaddr kRefresh = 0x003C17C0;         // arena_menu_refresh(terminal)
constexpr gaddr kSetText = 0x00515CE0;         // gui_element_set_text(element, text)
constexpr gaddr kSetColour = 0x00515DC0;       // gui_element_set_colour(element, colour)
constexpr gaddr kSetSprite = 0x00515E98;       // gui_element_set_sprite(element, sprite)
constexpr gaddr kSetFlags = 0x005157A8;        // gui_element_set_flags(element, flags, on)

// The terminal's fields: its state, its own block, and in that the masks of the challenges won and open
// and how many of each the menu lists.
constexpr gaddr kState = 0x20, kVars = 0x68, kDoneMask = 0x20, kOpenMask = 0x24, kDoneCount = 0x39, kOpenCount = 0x3A;
constexpr int kMenuState = 4;

// The menu's elements.
constexpr std::uint32_t kTitle = 0x47000F, kDescription = 0x470012, kIcons = 0x470014, kPicture = 0x47001C, kLines = 0x470024;
constexpr int kVisible = 5;
constexpr int kMostLines = 200;                // the counts are bytes
// Its pictures are numbered from 10 by challenge: one of the arena full of enemies, and one of a course.
constexpr int kPictureShown = 10 + 10, kCoursePicture = 10 + 30;
// The icons of the rules (arena_challenge_rule_icons).
constexpr int kNoDamage = 0xEC56, kDrain = 0xEC57, kOneWeapon = 0xEC58, kRoulette = 0xEC59, kTimed = 0xEC5A;

constexpr std::uint32_t kColour = 0x80FFD080;  // ours, apart from the open and the won
constexpr std::uint32_t kCreateColour = 0x8080FFA0;

// Our texts: the five lines, the title and the description, each in its place.
constexpr std::uint32_t kPlace = 256;
constexpr int kTitlePlace = kVisible, kDescriptionPlace = kVisible + 1, kPlaces = kVisible + 2;

int bits(std::uint32_t mask) {
    int count = 0;
    for (; mask; mask &= mask - 1) ++count;
    return count;
}

// In the game's own characters: its other bytes are colours and pictures of buttons.
std::string plain(const std::string& text) {
    std::string out;
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte >= 0x20 && byte < 0x7F) out += c;
        else if (byte >= 0xC0) out += '?';     // the first byte of a longer character
    }
    return out.substr(0, kPlace - 1);
}

// As the game writes the lines of the list.
std::string capitals(std::string text) {
    for (char& c : text)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    return text;
}

std::string description(const Entry& entry) {
    const Challenge& challenge = entry.challenge;
    const auto rounds = challenge.rounds.size();
    std::string text = challenge.course ? "A course. " : std::to_string(rounds) + (rounds == 1 ? " round. " : " rounds. ");
    if (!challenge.author.empty()) text += "By " + challenge.author + ". ";
    return text + challenge.description;
}

}  // namespace

bool Menu::open() const {
    const auto play = mod_.play_status();
    if (play.level != kArenaLevel || play.phase < OPENRAC_PLAY_PLAYING) return false;
    const gaddr terminal = mod_.memory().read<gaddr>(kTerminal);
    return terminal && mod_.memory().read<std::uint8_t>(terminal + kState) == kMenuState;
}

int Menu::games_own() const {
    const auto& memory = mod_.memory();
    const gaddr vars = memory.read<gaddr>(memory.read<gaddr>(kTerminal) + kVars);
    return bits(memory.read<std::uint32_t>(vars + kDoneMask)) + bits(memory.read<std::uint32_t>(vars + kOpenMask));
}

int Menu::selected() const {
    if (!loaded_ || !open()) return -1;
    return std::max(-1, mod_.memory().read<std::uint8_t>(kCursor) - games_own());
}

const Entry* Menu::challenge() const {
    const int line = selected();
    return line > 0 && line <= static_cast<int>(entries_.size()) ? &entries_[static_cast<std::size_t>(line) - 1] : nullptr;
}

void Menu::load() {
    library_.refresh();
    entries_.clear();
    const auto room = static_cast<std::size_t>(kMostLines - games_own() - 1);
    for (const Entry& entry : library_.entries())
        if (entry.error.empty() && entries_.size() < room) entries_.push_back(entry);
    loaded_ = true;
    drawn_cursor_ = drawn_scroll_ = -1;
}

void Menu::tick() {
    if (!open()) {
        loaded_ = false;
        said_.clear();
        return;
    }
    if (!loaded_) load();
    const auto& memory = mod_.memory();
    const gaddr vars = memory.read<gaddr>(memory.read<gaddr>(kTerminal) + kVars);
    const int lines = games_own() + 1 + static_cast<int>(entries_.size());
    memory.write<std::uint8_t>(vars + kOpenCount, static_cast<std::uint8_t>(lines - memory.read<std::uint8_t>(vars + kDoneCount)));
    // The folder lost some since.
    if (memory.read<std::uint8_t>(kCursor) >= lines) move_to(lines - 1);
    // What was said goes: the game writes its description again, or we ours.
    if (message_.empty() && !said_.empty()) move_to(memory.read<std::uint8_t>(kCursor));
    const bool wrote = write_lines();
    if (!message_.empty() && (wrote || message_ != said_)) set_text(kDescription, kDescriptionPlace, message_);
    said_ = message_;
}

void Menu::set_text(std::uint32_t element, int place, const std::string& text) {
    const gaddr at = mod_.guest_block("menu", kPlace * kPlaces) + static_cast<gaddr>(place) * kPlace;
    const std::string shown = plain(text);
    std::memcpy(mod_.memory().pointer(at), shown.c_str(), shown.size() + 1);
    if (const auto set = mod_.function_at<int (*)(std::uint32_t, gaddr)>(kSetText)) set(element, at);
}

// The lines of ours in sight, and what the menu says of the one under the cursor. The game writes its own
// each time the cursor moves; this follows it.
bool Menu::write_lines() {
    const auto& memory = mod_.memory();
    const int cursor = memory.read<std::uint8_t>(kCursor), scroll = memory.read<std::uint8_t>(kScroll);
    if (cursor == drawn_cursor_ && scroll == drawn_scroll_) return false;
    drawn_cursor_ = cursor;
    drawn_scroll_ = scroll;
    if (!mod_.guest_block("menu", kPlace * kPlaces)) return false;
    const auto colour = mod_.function_at<int (*)(std::uint32_t, std::uint32_t)>(kSetColour);
    const auto sprite = mod_.function_at<int (*)(std::uint32_t, int)>(kSetSprite);
    const auto flags = mod_.function_at<int (*)(std::uint32_t, int, int)>(kSetFlags);
    if (!colour || !sprite || !flags) return false;

    const int own = games_own();
    for (int i = 0; i < kVisible; ++i) {
        const int line = scroll + i - own;
        if (line < 0) continue;
        const std::uint32_t element = kLines + static_cast<std::uint32_t>(i);
        if (line == 0) set_text(element, i, "CREATE A CHALLENGE");
        else if (line <= static_cast<int>(entries_.size())) set_text(element, i, capitals(entries_[static_cast<std::size_t>(line) - 1].challenge.name));
        else set_text(element, i, "");
        colour(element, line == 0 ? kCreateColour : kColour);
    }

    const int line = cursor - own;
    if (line < 0) return true;
    int icons[3] = {0, 0, 0}, picture = kPictureShown;
    std::string count = "-";
    if (line == 0) {
        set_text(kTitle, kTitlePlace, "Create a challenge");
        set_text(kDescription, kDescriptionPlace,
                 "Choose the enemies from any level, the rounds, the obstacles and the rules.");
    } else {
        const Entry& entry = entries_[static_cast<std::size_t>(line) - 1];
        const Rules& rules = entry.challenge.rules;
        if (entry.challenge.course) picture = kCoursePicture;
        set_text(kTitle, kTitlePlace, entry.challenge.name);
        set_text(kDescription, kDescriptionPlace, description(entry) + (edit_button_.empty() ? "" : " " + edit_button_ + ": edit."));
        count = std::to_string(std::min(wins_(entry.challenge), 9999));
        icons[1] = rules.no_damage ? kNoDamage : rules.health_drain ? kDrain : rules.time_limit ? kTimed : 0;
        icons[2] = rules.weapon_roulette ? kRoulette : rules.weapon >= 0 ? kOneWeapon : 0;
    }
    std::memcpy(memory.pointer(kWinCount), count.c_str(), count.size() + 1);
    std::memcpy(memory.pointer(kPrize), "-", 2);
    for (std::uint32_t i = 0; i < 3; ++i) {
        flags(kIcons + i, 1, icons[i] ? 1 : 0);
        if (icons[i]) sprite(kIcons + i, icons[i]);
    }
    sprite(kPicture, picture);
    return true;
}

// The cursor to `line`, in sight, as the game's own steps leave it.
void Menu::move_to(int line) {
    const auto& memory = mod_.memory();
    const int scroll = memory.read<std::uint8_t>(kScroll);
    memory.write<std::uint8_t>(kCursor, static_cast<std::uint8_t>(line));
    memory.write<std::uint8_t>(kScroll, static_cast<std::uint8_t>(std::max(std::min(scroll, line), line - kVisible + 1)));
    if (const auto refresh = mod_.function_at<void (*)(gaddr)>(kRefresh)) refresh(memory.read<gaddr>(kTerminal));
    drawn_cursor_ = drawn_scroll_ = -1;
}

std::uint32_t Menu::press(std::uint32_t pressed) {
    if (!loaded_ || !open()) return 0;
    const auto& memory = mod_.memory();
    const int cursor = memory.read<std::uint8_t>(kCursor), own = games_own(), line = cursor - own;
    const int last = own + static_cast<int>(entries_.size());
    // Round the ends: ours are at the bottom of a list that may be long.
    if ((pressed & OPENRAC_PAD_UP) && cursor == 0) {
        move_to(last);
        return OPENRAC_PAD_UP;
    }
    if ((pressed & OPENRAC_PAD_DOWN) && cursor >= last) {
        move_to(0);
        return OPENRAC_PAD_DOWN;
    }
    if ((pressed & OPENRAC_PAD_CROSS) && line >= 0) {
        ask_ = line == 0 ? Ask{Ask::Create, {}} : Ask{Ask::Play, entries_[static_cast<std::size_t>(line) - 1]};
        return OPENRAC_PAD_CROSS;
    }
    return 0;
}

std::optional<Menu::Ask> Menu::take_ask() {
    auto ask = std::move(ask_);
    ask_.reset();
    return ask;
}

}  // namespace annihilation
