#include "screen.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace annihilation {
namespace {

using openrac::gaddr;

constexpr int kFunctions = 26;
struct Places {
    int level;
    gaddr at[kFunctions];
};
constexpr Places kPlaces[] = {
#include "gui_data.inc"
};

// Everything is placed in parts of the screen, by its middle unless it is aligned.
constexpr float kPixelX = 1.0f / 512.0f, kPixelY = 1.0f / 416.0f;
constexpr float kLeft = 0.128f, kRight = 0.858f, kMiddle = 0.5f;
constexpr int kVisible = 10;
constexpr float kRowStep = 0.0525f, kListTop = 0.1500f, kFirstRow = kListTop + kRowStep / 2;
constexpr float kListHeight = kRowStep * kVisible, kBoxWidth = 0.795f;
constexpr float kListEdge = 5 * kPixelY;       // between the lines and their box
constexpr float kNoteTop = 0.697f, kNoteHeight = 0.170f;
constexpr float kTrackX = 0.880f;
constexpr int kColumns = 13, kLetterLines = 6;
constexpr float kLetterStep = 0.056f;
constexpr float kFootTop = 0.890f, kFootHeight = 0.075f, kFootPart = 0.18f;    // the buttons at the foot

// The game's colours, as its own pages use them.
constexpr std::uint32_t kText = 0x8066CCFF, kDim = 0x80808080, kCursorDim = 0x66D6EEFA, kCursorBright = 0x80FFFFFF,
                        kFriend = 0x80FFB04C, kFriendDim = 0x66FFC070, kFriendBright = 0x80FFECC8, kEdge = 0x332299DE, kThin = 0x202299DE;
constexpr int kWide = 0, kNarrow = 1;       // its fonts: of the lists, and of the descriptions
constexpr float kLabelScale = 0.80f, kValueScale = 0.95f, kNoteScale = 0.95f;

// The page's slots are drawn after the level's own menus (13 to 17).
constexpr int kShadeSlot = 27, kFrameSlot = 28, kPageSlot = 29, kMessageSlot = 30;
constexpr int kPageSlots[] = {kPageSlot, kFrameSlot, kShadeSlot};

// The elements: ours are of a page the game has not.
constexpr std::uint32_t kOurs = 0x7A0000;
constexpr std::uint32_t kFrame = kOurs + 0x01, kFrameParts = kOurs + 0x02, kTitle = kOurs + 0x07, kBorder = kOurs + 0x08,
                        kFootLeft = kOurs + 0x09, kFootRight = kOurs + 0x0A, kFootMiddle = kOurs + 0x0B,
                        kShadeRoot = kOurs + 0x0C, kShade = kOurs + 0x0D;
constexpr std::uint32_t kPage = kOurs + 0x10, kListBox = kOurs + 0x11, kNoteBox = kOurs + 0x12, kBar = kOurs + 0x13,
                        kThumb = kOurs + 0x14, kNote = kOurs + 0x15, kHint = kOurs + 0x16, kPlace = kOurs + 0x17,
                        kRows = kOurs + 0x18, kGrid = kOurs + 0x19, kField = kOurs + 0x1A, kFieldLine = kOurs + 0x1B, kQuestion = kOurs + 0x1C;
// Of each line.
constexpr std::uint32_t kRow = kOurs + 0x100, kLabel = kOurs + 0x120, kValue = kOurs + 0x140, kRule = kOurs + 0x160;
constexpr std::uint32_t kGridLine = kOurs + 0x200, kLetter = kOurs + 0x210;    // and a letter of it, by line and column
constexpr std::uint32_t kMessage = kOurs + 0x300, kMessagePanel = kOurs + 0x301, kMessageEdge = kOurs + 0x302,
                        kMessageLine = kOurs + 0x303;
constexpr int kMessageLines = 2;
// The roots of the arena's Challenges menu.
constexpr std::uint32_t kTerminalFrame = 0x470001, kTerminalPage = 0x470000;

// Its flags of an element and of a text box.
constexpr int kShown = 1, kShadow = 0x40, kCentred = 1, kFromTop = 2;
constexpr int kStart = 1, kEnd = 2, kCentre = 3;

// The texts' places in the game's memory.
constexpr std::uint32_t kPlaceSize = 128, kNoteSize = 1024;
constexpr int kTitleAt = 0, kLeftAt = 1, kMiddleAt = 2, kRightAt = 3, kHintAt = 4, kPlaceAt = 5, kFieldAt = 6, kQuestionAt = 7, kMessageAt = 8,
              kLabelAt = kMessageAt + kMessageLines, kValueAt = kLabelAt + kVisible, kLetterAt = kValueAt + kVisible,
              kNoteAt = kLetterAt + kLetterLines * kColumns;
constexpr std::uint32_t kTextBytes = static_cast<std::uint32_t>(kNoteAt) * kPlaceSize + kNoteSize;

// In the game's own characters.
std::string plain(const std::string& text, std::size_t most) {
    std::string out;
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if ((byte >= 0x20 && byte < 0x7F) || (byte >= 0x10 && byte <= 0x15)) out += c;
        else if (byte >= 0xC0) out += '?';  // the first byte of a longer character
    }
    return out.substr(0, most);
}

std::string capitals(std::string text) {
    for (char& c : text)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    return text;
}

std::uint32_t between(std::uint32_t from, std::uint32_t to, float part) {
    std::uint32_t out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        const float a = static_cast<float>(from >> shift & 0xFF), b = static_cast<float>(to >> shift & 0xFF);
        out |= static_cast<std::uint32_t>(a + (b - a) * part) << shift;
    }
    return out;
}

}  // namespace

// In the order of gui_data.inc.
struct Screen::Functions {
    int (*frame_build)(int slot, std::uint32_t root, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t panel,
                       std::uint32_t title, float angle, std::uint32_t border, gaddr text, std::uint32_t left, int left_text,
                       std::uint32_t right, int right_text);
    int (*container_create)(std::uint32_t element);
    int (*container_add)(std::uint32_t container, std::uint32_t element);    // at most 16 in one
    int (*text_create)(std::uint32_t element, gaddr text, std::uint32_t colour, float x, float y, float scale_x, float scale_y);
    int (*text_box_create)(std::uint32_t element, gaddr text, std::uint32_t colour, float x, float y, float w, float h, float scale);
    int (*sprite_create)(std::uint32_t element, std::uint32_t colour, int sprite, float x, float y, float w, float h);
    int (*outline_create)(std::uint32_t element, std::uint32_t colour, float x, float y, float w, float h, float edge_x, float edge_y);
    int (*slot_assign)(int slot, std::uint32_t element);
    int (*slot_release)(int slot);
    int (*set_text)(std::uint32_t element, gaddr text);
    int (*set_colour)(std::uint32_t element, std::uint32_t colour);
    int (*set_position)(std::uint32_t element, float x, float y);
    int (*set_size)(std::uint32_t element, float w, float h);
    int (*set_flags)(std::uint32_t element, int flags, int on);
    int (*set_alignment)(std::uint32_t element, int x, int y);
    int (*set_font)(std::uint32_t element, int font);
    int (*set_text_box_flags)(std::uint32_t element, int flags, int on);
    void (*font_select)(int font);
    int (*string_width)(gaddr text, int length, float scale);
    int (*sound)(int sound, int flags, gaddr moby);
    // Of the bolts, the weapon and the health: away and asleep, and awake again.
    int (*hud_dismiss[3])();
    int (*hud_resume[3])();
};

// Those of the level that is loaded; null where there are none.
const Screen::Functions* Screen::functions() const {
    static Functions made;
    static int made_for = -1;
    const auto play = mod_.play_status();
    if (play.phase < OPENRAC_PLAY_PLAYING) return nullptr;
    if (made_for == play.level) return &made;
    for (const Places& each : kPlaces) {
        if (each.level != play.level) continue;
        void* found[kFunctions];
        static_assert(sizeof found == sizeof made);
        for (int i = 0; i < kFunctions; ++i)
            if (!(found[i] = mod_.function_at<void*>(each.at[i]))) return nullptr;
        std::memcpy(&made, found, sizeof made);
        made_for = play.level;
        return &made;
    }
    return nullptr;
}

bool Screen::available() const { return mod_.has_guest_block() && functions() != nullptr; }

void Screen::set_text(const Functions& gui, std::uint32_t element, int place, const std::string& text) {
    std::string& there = written_[static_cast<std::size_t>(place)];
    if (there == text) return;
    there = text;
    const gaddr at = mod_.guest_block("screen", kTextBytes) + static_cast<gaddr>(place) * kPlaceSize;
    const std::string shown = plain(text, (place == kNoteAt ? kNoteSize : kPlaceSize) - 1);
    std::memcpy(mod_.memory().pointer(at), shown.c_str(), shown.size() + 1);
    gui.set_text(element, at);
}

void Screen::show_element(const Functions& gui, std::uint32_t element, bool shown) { gui.set_flags(element, kShown, shown); }

int Screen::width(const Functions& gui, int font, float scale, const std::string& text) {
    // Measured in a place of its own, the note's end.
    const gaddr at = mod_.guest_block("screen", kTextBytes) + kTextBytes - kPlaceSize;
    const std::string shown = plain(text, kPlaceSize - 1);
    std::memcpy(mod_.memory().pointer(at), shown.c_str(), shown.size() + 1);
    gui.font_select(font);
    return gui.string_width(at, -1, scale);
}

// `text` cut to `most` of the screen's 512, with dots when something is.
std::string Screen::fit(const Functions& gui, int font, float scale, std::string text, int most) {
    text = plain(text, kPlaceSize - 4);
    if (width(gui, font, scale, text) <= most) return text;
    while (!text.empty() && width(gui, font, scale, text + "...") > most) text.pop_back();
    return text + "...";
}

void Screen::build_page(const Functions& gui) {
    const auto text = [&](std::uint32_t parent, std::uint32_t element, int font, float x, float y, float scale, int align) {
        gui.text_create(element, 0, kText, x, y, scale, scale);
        gui.set_flags(element, kShadow, 1);
        gui.set_font(element, font);
        gui.set_alignment(element, align, kCentre);
        gui.container_add(parent, element);
    };
    const auto sprite = [&](std::uint32_t parent, std::uint32_t element, std::uint32_t colour, float x, float y, float w, float h) {
        gui.sprite_create(element, colour, 0, x, y, w, h);
        gui.container_add(parent, element);
    };
    const auto box = [&](std::uint32_t parent, std::uint32_t element, float top, float height) {
        gui.outline_create(element, kEdge, kMiddle, top + height / 2, kBoxWidth, height, 3 * kPixelX, 3 * kPixelY);
        gui.container_add(parent, element);
    };
    for (const int slot : kPageSlots) gui.slot_release(slot);
    written_.assign(static_cast<std::size_t>(kNoteAt) + 1, "\n");  // unlike any
    // The world is dark behind it, as behind the arena's own menu.
    gui.container_create(kShadeRoot);
    sprite(kShadeRoot, kShade, 0x70000000, kMiddle, kMiddle, 3.0f, 1.2f);
    gui.slot_assign(kShadeSlot, kShadeRoot);
    gui.frame_build(kFrameSlot, kFrame, kFrameParts, kFrameParts + 1, kFrameParts + 2, kFrameParts + 3, kFrameParts + 4, kTitle, 9.5f,
                    kBorder, 0, kFootLeft, 0, kFootRight, 0);
    text(kFrame, kFootMiddle, kWide, kMiddle, 0.932f, 0.9f, kCentre);

    gui.container_create(kPage);
    box(kPage, kListBox, kListTop - kListEdge, kListHeight + 2 * kListEdge);
    box(kPage, kNoteBox, kNoteTop, kNoteHeight);
    sprite(kPage, kBar, kEdge, kMiddle, kFirstRow, kBoxWidth - 8 * kPixelX, kRowStep - 3 * kPixelY);
    sprite(kPage, kThumb, kEdge, kTrackX, kFirstRow, 5 * kPixelX, kRowStep);
    gui.text_box_create(kNote, 0, kText, kMiddle, kNoteTop + 0.063f, kBoxWidth - 24 * kPixelX, 0.100f, kNoteScale);
    gui.set_flags(kNote, kShadow, 1);
    gui.set_font(kNote, kNarrow);
    gui.set_text_box_flags(kNote, kFromTop, 1);
    gui.container_add(kPage, kNote);
    gui.text_box_create(kQuestion, 0, kText, kMiddle, kFirstRow + kRowStep * 1.5f, kBoxWidth - 60 * kPixelX, kRowStep * 3, 1.1f);
    gui.set_flags(kQuestion, kShadow, 1);
    gui.set_font(kQuestion, kNarrow);
    gui.set_text_box_flags(kQuestion, kCentred, 1);
    gui.container_add(kPage, kQuestion);
    text(kPage, kHint, kNarrow, kLeft, kNoteTop + kNoteHeight - 0.024f, 0.85f, kStart);
    text(kPage, kPlace, kNarrow, kRight, kNoteTop + kNoteHeight - 0.024f, 0.85f, kEnd);

    gui.container_create(kRows);
    gui.container_add(kPage, kRows);
    for (int i = 0; i < kVisible; ++i) {
        const auto at = static_cast<std::uint32_t>(i);
        const float y = kFirstRow + kRowStep * static_cast<float>(i);
        gui.container_create(kRow + at);
        gui.container_add(kRows, kRow + at);
        text(kRow + at, kLabel + at, kWide, kLeft, y, kLabelScale, kStart);
        text(kRow + at, kValue + at, kNarrow, kRight, y, kValueScale, kEnd);
        sprite(kRow + at, kRule + at, kThin, kMiddle, y - kRowStep / 2, kBoxWidth - 16 * kPixelX, 1.5f * kPixelY);
    }

    gui.container_create(kGrid);
    gui.container_add(kPage, kGrid);
    text(kGrid, kField, kWide, kMiddle, kFirstRow + kRowStep * 0.4f, 1.0f, kCentre);
    sprite(kGrid, kFieldLine, kEdge, kMiddle, kFirstRow + kRowStep * 1.1f, kBoxWidth - 60 * kPixelX, 2 * kPixelY);
    for (int i = 0; i < kLetterLines; ++i) {
        const std::uint32_t line = kGridLine + static_cast<std::uint32_t>(i);
        gui.container_create(line);
        gui.container_add(kGrid, line);
        for (int j = 0; j < kColumns; ++j)
            text(line, kLetter + static_cast<std::uint32_t>(i * 16 + j), kWide, kMiddle + kLetterStep * static_cast<float>(j - kColumns / 2),
                 kFirstRow + kRowStep * (2.0f + static_cast<float>(i) * 1.05f), 0.95f, kCentre);
    }
    gui.slot_assign(kPageSlot, kPage);
    page_ = true;
    first_ = 0;
}

void Screen::write(const Functions& gui, const View& view) {
    set_text(gui, kTitle, kTitleAt, capitals(fit(gui, kWide, 1.0f, view.title, 260)));
    set_text(gui, kFootLeft, kLeftAt, capitals(view.left));
    set_text(gui, kFootMiddle, kMiddleAt, capitals(view.middle));
    set_text(gui, kFootRight, kRightAt, capitals(view.right));
    set_text(gui, kNote, kNoteAt, view.note);
    set_text(gui, kQuestion, kQuestionAt, view.question);
    set_text(gui, kHint, kHintAt, view.hint);
    set_text(gui, kPlace, kPlaceAt, view.place);

    pulse_ = pulse_ >= 2.0f ? 0.0f : pulse_ + 0.06f;    // as arena_menu_input
    const float glow = std::min(1.0f, pulse_ <= 1.0f ? pulse_ : 2.0f - pulse_);
    const bool letters = !view.letters.empty();
    show_element(gui, kGrid, letters);
    const int count = static_cast<int>(view.lines.size());
    // On the page of letters only the lines after them are lines.
    const int skipped = letters ? static_cast<int>(view.letters.size()) : 0, top = letters ? kVisible - 1 : view.question.empty() ? 0 : 4;
    if (letters) first_ = 0;
    else first_ = std::clamp(first_, std::max(0, view.cursor - kVisible + 1), std::max(0, std::min(view.cursor, count - kVisible)));
    const bool centred = std::none_of(view.lines.begin(), view.lines.end(), [](const Line& line) { return !line.value.empty(); });
    for (int i = 0; i < kVisible; ++i) {
        const auto at = static_cast<std::uint32_t>(i);
        const int number = i - top + skipped + first_;
        const bool used = i >= top && number < count;
        show_element(gui, kRow + at, used);
        if (!used) continue;
        const Line& line = view.lines[static_cast<std::size_t>(number)];
        const std::string value = fit(gui, kNarrow, kValueScale, line.value, 200);
        const int room = 372 - (value.empty() ? 0 : width(gui, kNarrow, kValueScale, value) + 12);
        set_text(gui, kValue + at, kValueAt + i, value);
        set_text(gui, kLabel + at, kLabelAt + i, fit(gui, kWide, kLabelScale, capitals(line.label), room));
        gui.set_alignment(kLabel + at, centred ? kCentre : kStart, kCentre);
        gui.set_position(kLabel + at, centred ? kMiddle : kLeft, kFirstRow + kRowStep * static_cast<float>(i));
        const std::uint32_t bright = line.friendly ? between(kFriendDim, kFriendBright, glow) : between(kCursorDim, kCursorBright, glow);
        const std::uint32_t colour = number == view.cursor ? bright : !line.enabled ? kDim : line.friendly ? kFriend : kText;
        gui.set_colour(kLabel + at, colour);
        gui.set_colour(kValue + at, colour);
        show_element(gui, kRule + at, i > top);
    }
    const bool on_letters = letters && view.cursor < skipped;
    show_element(gui, kBar, count > 0 && !on_letters);
    gui.set_position(kBar, kMiddle, kFirstRow + kRowStep * static_cast<float>(view.cursor - skipped - first_ + top));
    show_element(gui, kThumb, !letters && count > kVisible);
    if (count > kVisible) {
        const float part = kListHeight / static_cast<float>(count), length = std::max(part * kVisible, 0.02f);
        const float reach = (kListHeight - length) / static_cast<float>(count - kVisible);
        gui.set_size(kThumb, 5 * kPixelX, length);
        gui.set_position(kThumb, kTrackX, kListTop + length / 2 + reach * static_cast<float>(first_));
    }
    if (!letters) return;
    // The end of what is written, where the next letter goes.
    std::string written = plain(view.written, kPlaceSize * 4);
    while (width(gui, kWide, 1.0f, written + "_") > 340) written.erase(0, 1);
    set_text(gui, kField, kFieldAt, written + (pulse_ < 1.0f ? "_" : " "));
    for (int i = 0; i < kLetterLines; ++i) {
        const std::string& line = view.letters[static_cast<std::size_t>(i)];
        const int column = std::min(view.column, static_cast<int>(line.size()) - 1);
        for (int j = 0; j < kColumns; ++j) {
            const std::uint32_t element = kLetter + static_cast<std::uint32_t>(i * 16 + j);
            const char c = j < static_cast<int>(line.size()) ? line[static_cast<std::size_t>(j)] : 0;
            set_text(gui, element, kLetterAt + i * kColumns + j, c == 0 ? "" : c == ' ' ? "_" : std::string(1, c));
            const bool here = i == view.cursor && j == column;
            gui.set_colour(element, here ? kCursorBright : kText);
            gui.set_size(element, here ? 1.25f : 0.95f, here ? 1.25f : 0.95f);
        }
    }
}

void Screen::build_message(const Functions& gui) {
    gui.slot_release(kMessageSlot);
    gui.container_create(kMessage);
    gui.sprite_create(kMessagePanel, 0x601465B7, 0, kMiddle, 0.86f, 0.5f, 0.06f);
    gui.outline_create(kMessageEdge, 0x802299DE, kMiddle, 0.86f, 0.5f, 0.06f, 2 * kPixelX, 2 * kPixelY);
    gui.container_add(kMessage, kMessagePanel);
    gui.container_add(kMessage, kMessageEdge);
    for (std::uint32_t i = 0; i < kMessageLines; ++i) {
        gui.text_create(kMessageLine + i, 0, kText, kMiddle, 0.86f, 1.0f, 1.0f);
        gui.set_flags(kMessageLine + i, kShadow, 1);
        gui.set_font(kMessageLine + i, kNarrow);
        gui.container_add(kMessage, kMessageLine + i);
    }
    gui.slot_assign(kMessageSlot, kMessage);
    if (written_.empty()) written_.resize(static_cast<std::size_t>(kNoteAt) + 1);
    for (int i = 0; i < kMessageLines; ++i) written_[static_cast<std::size_t>(kMessageAt + i)] = "\n";
    message_ = true;
}

void Screen::write_message(const Functions& gui, const std::string& message) {
    // In lines, broken at spaces.
    std::string lines[kMessageLines];
    int count = 0;
    for (std::size_t at = 0; at < message.size();) {
        const std::size_t space = std::min(message.find(' ', at), message.size());
        const std::string word = message.substr(at, space - at), longer = lines[count].empty() ? word : lines[count] + " " + word;
        if (!lines[count].empty() && count + 1 < kMessageLines && width(gui, kNarrow, 1.0f, longer) > 380) lines[++count] = word;
        else lines[count] = longer;
        at = space + 1;
    }
    int widest = 0;
    for (int i = 0; i <= count; ++i) {
        lines[i] = fit(gui, kNarrow, 1.0f, lines[i], 400);
        widest = std::max(widest, width(gui, kNarrow, 1.0f, lines[i]));
    }
    // The rounds are at the foot of a fight that is watched.
    constexpr float step = 0.045f;
    const float y = hidden_ ? 0.12f : 0.86f;
    const float w = static_cast<float>(widest + 28) * kPixelX, h = step * static_cast<float>(count + 1) + 0.022f;
    gui.set_size(kMessagePanel, w, h);
    gui.set_size(kMessageEdge, w, h);
    for (const std::uint32_t each : {kMessagePanel, kMessageEdge}) gui.set_position(each, kMiddle, y);
    for (int i = 0; i < kMessageLines; ++i) {
        const std::uint32_t element = kMessageLine + static_cast<std::uint32_t>(i);
        set_text(gui, element, kMessageAt + i, lines[i]);
        gui.set_position(element, kMiddle, y + step * (static_cast<float>(i) - static_cast<float>(count) / 2));
    }
}

// The arena's own menu, while the editor is over it.
void Screen::hide_terminal(const Functions& gui, bool hidden) {
    show_element(gui, kTerminalFrame, !hidden);
    show_element(gui, kTerminalPage, !hidden);
}

void Screen::show(const View* view, const std::string& message) {
    const auto play = mod_.play_status();
    // The elements went with their level.
    if (play.loads != loads_) {
        loads_ = play.loads;
        page_ = message_ = false;
        // Before a course has taken all the room there is.
        if (mod_.has_guest_block()) mod_.guest_block("screen", kTextBytes);
    }
    if (!view && !page_ && message.empty() && !message_) return;
    const Functions* gui = available() ? functions() : nullptr;
    if (!gui) return;
    if (view) {
        if (!page_) build_page(*gui);
        hide_terminal(*gui, true);
        write(*gui, *view);
    } else if (page_) {
        for (const int slot : kPageSlots) gui->slot_release(slot);
        hide_terminal(*gui, false);
        page_ = false;
    }
    if (!message.empty()) {
        if (!message_) build_message(*gui);
        write_message(*gui, message);
    } else if (message_) {
        gui->slot_release(kMessageSlot);
        message_ = false;
    }
}

Screen::Under Screen::under(const View& view, float x, float y) const {
    Under found;
    if (y > kNoteTop + kNoteHeight) {
        if (y > kFootTop && y < kFootTop + kFootHeight && std::fabs(x - kMiddle) < kBoxWidth / 2) {
            if (x < kMiddle - kFootPart) found.button = Key::Choose;
            else if (x > kMiddle + kFootPart) found.button = Key::Back;
            else if (!view.middle.empty()) found.button = Key::Add;
        }
        return found;
    }
    const int row = static_cast<int>(std::floor((y - kListTop) / kRowStep)), count = static_cast<int>(view.lines.size());
    if (std::fabs(x - kMiddle) > kBoxWidth / 2 || row < 0 || row >= kVisible) return found;
    const bool letters = !view.letters.empty();
    const int skipped = static_cast<int>(view.letters.size()), top = letters ? kVisible - 1 : view.question.empty() ? 0 : 4;
    if (letters && row < top) {
        // Those lines are a little further apart.
        const int line = static_cast<int>(std::lround(((y - kFirstRow) / kRowStep - 2.0f) / 1.05f)), column = static_cast<int>(std::lround((x - kMiddle) / kLetterStep)) + kColumns / 2;
        if (line < 0 || line >= skipped || column < 0 || column >= static_cast<int>(view.letters[static_cast<std::size_t>(line)].size())) return found;
        found.line = line;
        found.column = column;
        return found;
    }
    const int line = row - top + skipped + first_;
    if (row >= top && line < count) found.line = line;
    return found;
}

// As the pause menu does it. Only not to be shown is not enough: with a weapon in hand the game shows that one
// again in every frame. Whatever else wakes them, they are put to sleep again.
void Screen::hide_hud(bool hidden) {
    const bool changed = std::exchange(hidden_, hidden) != hidden;
    const Functions* gui = (hidden || changed) && available() ? functions() : nullptr;
    if (!gui) return;
    for (const auto each : hidden ? gui->hud_dismiss : gui->hud_resume) each();
}

void Screen::play(Sound sound) {
    const Functions* gui = sound == Sound::None ? nullptr : functions();
    if (gui) gui->sound(sound == Sound::Move ? 3 : sound == Sound::Choose ? 4 : 5, 0, 0);
}

}  // namespace annihilation
