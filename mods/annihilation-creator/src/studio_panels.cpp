// The panels of the studio: the bar along the top, what is on the course at the left, the ways of what is
// chosen at the right, and at the foot what there is to put down.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "catalogue.hpp"
#include "studio.hpp"
#include "studio_look.hpp"

namespace annihilation {
namespace {

using namespace look;

constexpr float kBar = 36, kFoot = 22, kListWide = 214, kWaysWide = 280, kThings = 172, kTitle = 24;
constexpr float kListLess = 180, kWaysLess = 244, kNarrow = 1100, kLongNames = 1340;  // on a picture as narrow as the first
constexpr float kAllWide = 30;    // of what chooses all of a part of the list
constexpr float kLineHigh = 20, kRow = 24, kPad = 8;
constexpr float kSmall = 13, kPlain = 14, kBig = 15;
constexpr float kNoteHigh = 58;
constexpr float kPadTop = 132;                 // under what the game says of the pad's buttons
constexpr float kTileWide = 88, kTileHigh = 58, kTileGap = 6;
constexpr float kFoundWide = 214, kFoundHigh = 22;
constexpr float kScrub = 6;                    // how far a number is dragged for a step
constexpr int kStillTicks = 110;               // after which the port hides the system's pointer
constexpr int kPopupLines = 14;
// Of scenery, by its longest side.
constexpr const char* kSizes[] = {"All sizes", "Large", "Medium", "Small"};
constexpr float kLarge = 20, kSmallest = 6;

// What there is to put down, in the order of the kinds and with the marks after them.
constexpr PieceKind kKinds[] = {PieceKind::Floor, PieceKind::Round, PieceKind::Falling, PieceKind::Fire, PieceKind::Block, PieceKind::Wall, PieceKind::Gate,
                                PieceKind::Barricade, PieceKind::WoodenCrate, PieceKind::AmmoCrate, PieceKind::NanotechCrate, PieceKind::MetalCrate, PieceKind::ExplosiveCrate};
constexpr int kKindCount = static_cast<int>(std::size(kKinds)), kTileCount = kKindCount + 4;

Thing tile_thing(int tile) {
    Thing thing;
    if (tile < kKindCount) {
        thing.piece.kind = kKinds[tile];
    } else {
        constexpr Thing::What marks[] = {Thing::What::Checkpoint, Thing::What::Start, Thing::What::Finish, Thing::What::Objective};
        thing.what = marks[tile - kKindCount];
    }
    return thing;
}

const char* tile_note(const Thing& thing) {
    switch (thing.what) {
        case Thing::What::Checkpoint: return "Where the player goes on after a fall.";
        case Thing::What::Start: return "Where the player begins. There is one: it goes where you put it.";
        case Thing::What::Finish: return "Where the course ends. There is one: it goes where you put it. A course with objectives ends with the last of them.";
        case Thing::What::Objective: return "Something to do there: reach it, defeat everyone, or hold out. They are done one after another, and enemies can come with each.";
        default: return piece_info(thing.piece.kind).note;
    }
}

std::string number(float value) {
    char text[24];
    std::snprintf(text, sizeof text, "%g", static_cast<double>(std::round(value * 10) / 10) + 0.0);
    return text;
}

int part_of(const Which& which, const Thing& thing) {
    if (which.what == Thing::What::Placed || which.what == Thing::What::Stop) return 1;
    if (which.what != Thing::What::Piece) return 0;
    return thing.floor() ? 4 : thing.what == Thing::What::Piece && thing.piece.kind == PieceKind::Scenery ? 3 : 2;
}

std::string lower(std::string text) {
    for (char& c : text)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return text;
}

}  // namespace

float Studio::list_wide() const { return hands_.width < kNarrow ? kListLess : kListWide; }
float Studio::ways_wide() const { return hands_.width < kNarrow ? kWaysLess : kWaysWide; }
float Studio::things_high() const { return things_ ? kThings : kTitle; }

void Studio::view_area(float (&area)[4]) const {
    const float left = panels_ ? list_wide() : 0, right = panels_ ? ways_wide() : 0, low = panels_ && !by_pad_ ? things_high() : 0;
    area[0] = left;
    area[1] = kBar;
    area[2] = hands_.width - left - right;
    area[3] = kScreenHigh - kBar - kFoot - low;
}

// ---- what they are made of

std::string Studio::fit(const std::string& text, float size, float most, bool bold) const {
    if (width_of(text, size, bold) <= most) return text;
    std::string cut = text;
    while (!cut.empty() && width_of(cut + "...", size, bold) > most) cut.pop_back();
    while (!cut.empty() && cut.back() == ' ') cut.pop_back();
    return cut + "...";
}

void Studio::panel(float x, float y, float w, float h, const std::string& title) {
    canvas_.fill(x, y, w, h, kPanel);
    if (!title.empty()) {
        canvas_.fill(x, y, w, kTitle, kHead);
        canvas_.fill(x, y + kTitle - 1, w, 1, kStrong);
        canvas_.text(x + kPad, y + 5, kPlain, kAmber, fit(title, kPlain, w - 2 * kPad, true), true);
    }
    canvas_.frame(x, y, w, h, kEdge);
}

bool Studio::button(const std::string& label, float x, float y, float w, bool enabled, const std::string& tip, bool strong) {
    constexpr float h = 24;
    const bool here = over(x, y, w, h) && !popup_.open;
    if (here) tip_ = tip;
    canvas_.fill(x, y, w, h, strong ? here ? kStrongOver : kStrong : here && enabled ? kButtonOver : kButton);
    if (!strong) canvas_.frame(x, y, w, h, kEdge);
    canvas_.text(x + (w - width_of(label, kPlain, strong)) / 2, y + 5, kPlain, !enabled ? kOff : strong ? kOnStrong : kText, label, strong);
    return click(x, y, w, h) && enabled;
}

// "Grid  < 2 >": -1 or 1 for the side that was pressed, or for the wheel over it.
int Studio::stepper(const std::string& label, const std::string& value, float x, float y, float label_w, float w, const std::string& tip) {
    constexpr float h = 22, arrow = 18;
    canvas_.text(x, y + 4, kSmall, kDim, label);
    const float at = x + label_w;
    const bool here = over(at, y, w, h) && !popup_.open;
    canvas_.fill(at, y, w, h, here ? kFieldOver : kField);
    canvas_.frame(at, y, w, h, kEdge);
    const float half = at + w / 2, middle = y + h / 2;
    canvas_.quad(at + 6, middle, at + 12, middle - 5, at + 12, middle + 5, at + 6, middle, here && hands_.x < half ? kBright : kDim);
    canvas_.quad(at + w - 6, middle, at + w - 12, middle - 5, at + w - 12, middle + 5, at + w - 6, middle, here && hands_.x >= half ? kBright : kDim);
    const std::string shown = fit(value, kSmall, w - 2 * arrow - 2);
    canvas_.text(at + (w - width_of(shown, kSmall)) / 2, y + 4, kSmall, kText, shown);
    if (!here) return 0;
    if (!tip.empty()) tip_ = tip;
    if (const float wheel = std::exchange(hands_.wheel, 0.0f); wheel != 0) return wheel > 0 ? 1 : -1;
    return click(at, y, w, h) ? (hands_.x < half ? -1 : 1) : 0;
}

void Studio::scroll_bar(float x, float y, float h, int count, int visible, int& first, Doing doing) {
    const int most = std::max(0, count - visible);
    if (doing_ == doing) {
        if (!hands_.left) doing_ = Doing::Nothing;
        else if (h > 1) first = static_cast<int>(std::lround((hands_.y - y) / h * static_cast<float>(count) - static_cast<float>(visible) / 2));
    }
    first = std::clamp(first, 0, most);
    if (most == 0) return;
    if (doing_ == Doing::Nothing && click(x - 3, y, 12, h)) doing_ = doing;
    canvas_.fill(x, y, 6, h, kField);
    const float each = h / static_cast<float>(count);
    canvas_.fill(x, y + each * static_cast<float>(first), 6, std::max(12.0f, each * static_cast<float>(visible)), doing_ == doing ? kStrongOver : kEdge);
}

void Studio::open_popup(float x, float y, float w, std::vector<std::string> lines, int now, std::function<void(int)> choose) {
    // As wide as its longest line, towards the middle of the screen where there is no room.
    float wide = w;
    for (const std::string& each : lines) wide = std::max(wide, width_of(each, kSmall) + 24);
    if (x + wide > hands_.width) x = std::max(0.0f, x + w - wide);
    w = wide;
    // It is drawn before use_popup() sees it.
    const int first = std::clamp(now - kPopupLines / 2, 0, std::max(0, static_cast<int>(lines.size()) - kPopupLines));
    popup_ = {true, x, y, w, std::move(lines), now, first, std::move(choose)};
}

// It is over the rest: it has the mouse before them.
void Studio::use_popup() {
    if (!popup_.open) return;
    const int count = static_cast<int>(popup_.lines.size()), visible = std::min(count, kPopupLines);
    const float h = static_cast<float>(visible) * kLineHigh + 4;
    popup_.y = std::min(popup_.y, kScreenHigh - h - 4);
    if (hands_.wheel != 0) popup_.first -= hands_.wheel > 0 ? 2 : -2;
    hands_.wheel = 0;
    popup_.first = std::clamp(popup_.first, 0, count - visible);
    // A letter goes to the next line that begins with it.
    for (const char typed : hands_.typed)
        for (int i = 1; i <= count; ++i) {
            const int line = (popup_.first + i) % count;
            const std::string& text = popup_.lines[static_cast<std::size_t>(line)];
            if (text.empty() || std::tolower(static_cast<unsigned char>(text[0])) != std::tolower(static_cast<unsigned char>(typed))) continue;
            popup_.first = line;
            break;
        }
    popup_.first = std::clamp(popup_.first, 0, count - visible);
    if (hands_.right_down) popup_.open = hands_.right_down = false;
    if (!hands_.left_down) return;
    hands_.left_down = false;
    popup_.open = false;
    if (!over(popup_.x, popup_.y, popup_.w, h)) return;
    const int line = popup_.first + static_cast<int>((hands_.y - popup_.y - 2) / kLineHigh);
    if (line >= 0 && line < count) popup_.choose(line);
}

void Studio::draw_popup() {
    if (!popup_.open) return;
    const int count = static_cast<int>(popup_.lines.size()), visible = std::min(count, kPopupLines);
    const float h = static_cast<float>(visible) * kLineHigh + 4;
    canvas_.fill(popup_.x, popup_.y, popup_.w, h, kHead | 0xFF);
    for (int i = 0; i < visible; ++i) {
        const int line = popup_.first + i;
        const float y = popup_.y + 2 + static_cast<float>(i) * kLineHigh;
        if (over(popup_.x, y, popup_.w, kLineHigh)) canvas_.fill(popup_.x, y, popup_.w, kLineHigh, kButtonOver);
        canvas_.text(popup_.x + kPad, y + 3, kSmall, line == popup_.now ? kAmber : kText, fit(popup_.lines[static_cast<std::size_t>(line)], kSmall, popup_.w - 18));
    }
    if (count > visible) {
        const float each = h / static_cast<float>(count);
        canvas_.fill(popup_.x + popup_.w - 6, popup_.y + each * static_cast<float>(popup_.first), 5, each * static_cast<float>(visible), kStrong);
    }
    canvas_.frame(popup_.x, popup_.y, popup_.w, h, kStrong);
}

// Small pictures, for what has a shape: each kind as a block seen from above a corner.
void Studio::draw_icon(const Thing& thing, float x, float y, float size) {
    const auto darker = [](std::uint32_t colour, float by) {
        std::uint32_t out = 0xFF;
        for (int shift = 8; shift < 32; shift += 8) out |= static_cast<std::uint32_t>(static_cast<float>(colour >> shift & 0xFF) * by) << shift;
        return out;
    };
    const float unit = size / 20;
    // `wide` and `deep` are half of its sides, `high` how high it is.
    const auto block = [&](float wide, float deep, float high, std::uint32_t colour, float rise = 0) {
        const float cx = x + 10 * unit, cy = y + (11 - rise) * unit - high * unit / 2;
        const float ax = wide * unit, ay = wide * unit / 2, bx = deep * unit, by = deep * unit / 2, h = high * unit;
        const float top[4][2] = {{cx - ax + bx, cy - ay - by}, {cx + ax + bx, cy + ay - by}, {cx + ax - bx, cy + ay + by}, {cx - ax - bx, cy - ay + by}};
        canvas_.quad(top[3][0], top[3][1], top[2][0], top[2][1], top[2][0], top[2][1] + h, top[3][0], top[3][1] + h, darker(colour, 0.55f));
        canvas_.quad(top[2][0], top[2][1], top[1][0], top[1][1], top[1][0], top[1][1] + h, top[2][0], top[2][1] + h, darker(colour, 0.75f));
        canvas_.quad(top[0][0], top[0][1], top[1][0], top[1][1], top[2][0], top[2][1], top[3][0], top[3][1], colour);
    };
    const auto flag = [&](std::uint32_t colour) {
        canvas_.fill(x + 6 * unit, y + 3 * unit, 1.5f * unit, 15 * unit, kText);
        canvas_.quad(x + 7.5f * unit, y + 3 * unit, x + 16 * unit, y + 6 * unit, x + 16 * unit, y + 6.5f * unit, x + 7.5f * unit, y + 10 * unit, colour);
    };
    const auto somebody = [&](std::uint32_t colour) {
        canvas_.quad(x + 10 * unit, y + 2 * unit, x + 14 * unit, y + 6 * unit, x + 10 * unit, y + 10 * unit, x + 6 * unit, y + 6 * unit, colour);
        canvas_.quad(x + 6.5f * unit, y + 10.5f * unit, x + 13.5f * unit, y + 10.5f * unit, x + 16 * unit, y + 18 * unit, x + 4 * unit, y + 18 * unit, darker(colour, 0.8f));
    };
    switch (thing.what) {
        case Thing::What::Placed: return somebody(thing.placed.ally ? kFriend : kEnemy);
        case Thing::What::Start: return flag(0x7CE38BFF);
        case Thing::What::Finish: return flag(kStrongOver);
        case Thing::What::Checkpoint: return flag(0x4FE0D0FF);
        case Thing::What::Objective: return flag(0xF0503CFF);
        case Thing::What::Stop: return flag(kEnemy);
        case Thing::What::Piece: break;
    }
    switch (thing.piece.kind) {
        case PieceKind::Floor: return block(4.5f, 4.5f, 2.5f, 0xA9B7C4FF);
        case PieceKind::Round:
            // Eight sided.
            for (const float part : {1.0f, 0.86f}) {
                const float cx = x + 10 * unit, cy = y + (part == 1.0f ? 11.5f : 10.0f) * unit, r = 9 * unit * part, h = r / 2;
                const std::uint32_t colour = part == 1.0f ? 0x5B6A78FF : 0xA9B7C4FF;
                canvas_.quad(cx - r, cy - h * 0.4f, cx - r * 0.4f, cy - h, cx + r * 0.4f, cy - h, cx + r, cy - h * 0.4f, colour);
                canvas_.quad(cx - r, cy - h * 0.4f, cx + r, cy - h * 0.4f, cx + r, cy + h * 0.4f, cx - r, cy + h * 0.4f, colour);
                canvas_.quad(cx - r, cy + h * 0.4f, cx + r, cy + h * 0.4f, cx + r * 0.4f, cy + h, cx - r * 0.4f, cy + h, colour);
            }
            return;
        case PieceKind::Falling:
            block(4.5f, 4.5f, 2, 0xD8C27AFF, 3);
            canvas_.quad(x + 7 * unit, y + 15 * unit, x + 13 * unit, y + 15 * unit, x + 10 * unit, y + 19 * unit, x + 10 * unit, y + 19 * unit, 0xD8C27AFF);
            return;
        case PieceKind::Fire:
            block(4.5f, 4.5f, 2.5f, 0x8A5A48FF, -2);
            canvas_.quad(x + 10 * unit, y + 1 * unit, x + 13.5f * unit, y + 9 * unit, x + 10 * unit, y + 13 * unit, x + 6.5f * unit, y + 9 * unit, 0xFF7A2EFF);
            canvas_.quad(x + 10 * unit, y + 5 * unit, x + 12 * unit, y + 10 * unit, x + 10 * unit, y + 12.5f * unit, x + 8 * unit, y + 10 * unit, 0xFFD54AFF);
            return;
        case PieceKind::Block: return block(2, 7, 3.5f, 0x93A6C9FF);
        case PieceKind::Wall: return block(5, 1.2f, 9, 0x93A6C9FF);
        case PieceKind::Gate: return block(6.5f, 1.2f, 6, 0xC9A45CFF);
        case PieceKind::Barricade:
            block(1.5f, 5, 4, 0x7C8C62FF, -1);
            return block(5, 1.5f, 4, 0x95A878FF, 3);
        case PieceKind::WoodenCrate: return block(4, 4, 8, 0xB98A4EFF);
        case PieceKind::AmmoCrate: return block(4, 4, 8, 0x6FAE5CFF);
        case PieceKind::NanotechCrate: return block(4, 4, 8, 0x5AA9F0FF);
        case PieceKind::MetalCrate: return block(4, 4, 8, 0x9AA3ADFF);
        case PieceKind::ExplosiveCrate: return block(4, 4, 8, 0xE0523CFF);
        case PieceKind::Scenery:
            // A tower between two houses; or a tree.
            if (thing.piece.sort == ScenerySort::Area) {
                block(5, 5, 1.5f, 0x9C7B52FF);
                return block(2.5f, 2.5f, 2, 0xB8946AFF, 2);
            }
            if (thing.piece.sort == ScenerySort::Detail) {
                canvas_.fill(x + 9 * unit, y + 12 * unit, 2 * unit, 6 * unit, 0x8A6A48FF);
                canvas_.quad(x + 10 * unit, y + 1 * unit, x + 10 * unit, y + 1 * unit, x + 16 * unit, y + 13 * unit, x + 4 * unit, y + 13 * unit, 0x6FBF73FF);
                return;
            }
            canvas_.fill(x + 2 * unit, y + 10 * unit, 16 * unit, 8 * unit, 0x7C8FA3FF);
            canvas_.fill(x + 7 * unit, y + 2 * unit, 6 * unit, 16 * unit, 0xB9C6D2FF);
            return;
        default: return block(3.5f, 3.5f, 6, 0xB59AD6FF);
    }
}

// ---- the bar

void Studio::draw_bar() {
    Builder& it = builder();
    canvas_.fill(0, 0, hands_.width, kBar, kPanel);
    canvas_.fill(0, kBar - 1, hands_.width, 1, kStrong);
    // A narrow one has no room for the name, which the course's own page has too.
    const bool narrow = hands_.width < kNarrow;
    float x = kPad;
    if (!narrow) {
        canvas_.text(x, 10, kBig, kAmber, fit(editor_.challenge().name, kBig, kListWide - 2 * kPad, true), true);
        x = kListWide + kPad;
    }
    const auto next = [&x](float w, float gap = 4) {
        const float at = x;
        x += w + gap;
        return at;
    };
    constexpr float y = 6;
    if (button("Undo", next(50), y, 50, it.can_undo(), "Undo the last change. Ctrl+Z")) it.undo();
    if (button("Redo", next(50, 14), y, 50, it.can_redo(), "Redo it. Ctrl+Y")) it.redo();
    const bool any = !it.chosen().empty();
    if (button("Duplicate", next(72), y, 72, any, "Another of what is selected, beside it. Ctrl+D")) duplicate();
    if (button("Delete", next(56), y, 56, any, "Removes what is selected. Delete")) it.remove_chosen();
    if (button("To camera", next(76, 14), y, 76, any && !placing_, "Moves what is selected to where the camera is. Ctrl+Shift+F")) bring_to_eye();
    if (const int by = stepper("Grid", number(it.step()), next(32 + 76, 14), y + 1, 32, 76, "What things snap to. A floor is 4 wide. G. Hold Alt for no grid")) it.next_step(by);
    if (const int by = stepper("Height", number(level_), next(44 + 76), y + 1, 44, 76, "How high the next floor goes. Page Up and Page Down, or Ctrl and the wheel"))
        level_ = limited((std::round(level_ * 2) + static_cast<float>(by)) / 2, 2);
    // As wide as what is at the right leaves it.
    const bool long_names = hands_.width >= kLongNames;
    const float play_w = long_names ? 140.0f : 48.0f, taken = kPad + 54 + 4 + 48 + 12 + play_w + 4 + 78;
    if (const float w = std::clamp(hands_.width - taken - 14 - (x + 14), 80.0f, 170.0f); draw_filter(x + 14, y + 1, w, place_name(it.course().planet), "Where the course is: in the canyon, or on another planet, with all there is of it.")) {
        std::vector<std::string> names;
        int now = 0;
        for (const int planet : course_planets()) {
            if (planet == it.course().planet) now = static_cast<int>(names.size());
            names.push_back(place_name(planet));
        }
        open_popup(x + 14, y + 26, w, std::move(names), now, [this](int i) { editor_.set_place(course_planets()[static_cast<std::size_t>(i)]); });
    }

    // From the right.
    float right = hands_.width - kPad;
    const auto before = [&right](float w, float gap = 4) {
        right -= w;
        const float at = right;
        right -= gap;
        return at;
    };
    if (button("Leave", before(54), y, 54, true, "Save the course and go back to its page")) {
        end_field(true);
        it.let_go();
        if (editor_.save_now()) host_.leave();
        else say("It could not be saved.");
        return;
    }
    if (button("Save", before(48, 12), y, 48, true, "Ctrl+S")) say(editor_.save_now() ? "Saved." : "It could not be saved.");
    const std::string wrong = problem(editor_.challenge());
    if (button(long_names ? "Play from the start" : "Play", before(play_w), y, play_w, wrong.empty(), wrong.empty() ? "Play the whole course. Shift+F6, and F6 to come back" : wrong, wrong.empty())) host_.test(false);
    if (button("Play here", before(78), y, 78, true, "Play from what is selected, or from where you look. F6, and F6 again to come back")) host_.test(true);
}

// ---- what is on the course

void Studio::draw_list() {
    const float y = by_pad_ ? kPadTop : kBar, h = kScreenHigh - y - kFoot, x = 0, w = list_wide();
    const std::vector<Which> all = builder().all();
    panel(x, y, w, h, "Course");
    struct Line {
        int part;
        Which which;  // none for the part's own line
    };
    std::vector<Line> lines;
    const char* names[] = {"Start, finish and objectives", "Enemies and allies", "Props", "Scenery", "Floors"};
    int counts[5] = {};
    for (int part = 0; part < 5; ++part) {
        lines.push_back({part, {}});
        for (const Which& each : all) {
            if (part_of(each, builder().at(each)) != part) continue;
            ++counts[part];
            if (!shut_[part]) lines.push_back({part, each});
        }
    }
    const float top = y + kTitle + 3, room = h - kTitle - 6;
    const int count = static_cast<int>(lines.size()), visible = static_cast<int>(room / kLineHigh);
    // Brought to what is chosen, once.
    const Which now = builder().chosen().empty() ? Which{} : builder().chosen().back();
    if (!(now == list_shows_)) {
        list_shows_ = now;
        if (now) shut_[part_of(now, builder().at(now))] = false;
        for (int i = 0; now && i < count; ++i)
            if (lines[static_cast<std::size_t>(i)].which == now) list_first_ = std::clamp(list_first_, i - visible + 2, std::max(0, i - 1));
    }
    if (over(x, y, w, h) && !popup_.open) list_first_ -= static_cast<int>(std::lround(std::exchange(hands_.wheel, 0.0f) * 3));
    scroll_bar(x + w - 9, top, room, count, visible, list_first_, Doing::ListBar);
    for (int i = 0; i < visible && list_first_ + i < count; ++i) {
        const Line line = lines[static_cast<std::size_t>(list_first_ + i)];
        const float at = top + static_cast<float>(i) * kLineHigh, wide = w - 14;
        const bool here = over(x + 2, at, wide, kLineHigh) && !popup_.open && doing_ == Doing::Nothing;
        if (!line.which) {
            canvas_.fill(x + 1, at, w - 2, kLineHigh - 1, kHead);
            const float mx = x + 11, my = at + kLineHigh / 2;
            if (shut_[line.part]) canvas_.quad(mx - 3, my - 4, mx + 3, my, mx + 3, my, mx - 3, my + 4, kDim);
            else canvas_.quad(mx - 4, my - 2, mx + 4, my - 2, mx, my + 3, mx, my + 3, kDim);
            canvas_.text(x + 20, at + 3, kSmall, kDim, std::string(names[line.part]) + "  " + std::to_string(counts[line.part]), true);
            // The first of them is mostly what no course is without, and has no room for it.
            if (line.part > 0 && counts[line.part] > 0) {
                const float all_x = x + 2 + wide - kAllWide;
                const bool on_all = here && over(all_x, at, kAllWide, kLineHigh);
                canvas_.text(all_x + (kAllWide - width_of("All", kSmall)) / 2, at + 3, kSmall, on_all ? kBright : kOff, "All");
                if (on_all) tip_ = "Click: select all of these. Ctrl+click: with what is selected.";
                if (click(all_x, at, kAllWide, kLineHigh)) {
                    std::vector<Which> list;
                    for (const Which& each : all)
                        if (part_of(each, builder().at(each)) == line.part) list.push_back(each);
                    choose_all(list, ctrl() || shift());
                    anchor_ = list.front();
                    list_shows_ = list.back();
                    continue;
                }
            }
            if (click(x + 2, at, wide, kLineHigh)) shut_[line.part] = !shut_[line.part];
            continue;
        }
        const Thing thing = builder().at(line.which);
        const bool chosen = builder().is_chosen(line.which);
        if (chosen) canvas_.fill(x + 2, at, wide, kLineHigh, kStrong & 0xFFFFFF00 | 0x58);
        else if (here) canvas_.fill(x + 2, at, wide, kLineHigh, kLineOver);
        if (here && !chosen) draw_box(room_of(line.which), 1.5f, kHover);
        draw_icon(thing, x + 8, at + 1, 18);
        const Spot& spot = thing.spot();
        const std::string place = number(spot.at[0]) + ", " + number(spot.at[1]) + (spot.at[2] != 0 ? ", " + number(spot.at[2]) : "");
        const float place_w = width_of(place, 11);
        canvas_.text(x + wide - place_w - 4, at + 5, 11, kOff, place);
        canvas_.text(x + 30, at + 3, kSmall, chosen ? kBright : thing.what == Thing::What::Placed && thing.placed.ally ? kFriend : kText,
                     fit(builder().name_of(line.which), kSmall, wide - 40 - place_w));
        if (here) tip_ = "Click: select. Shift+click: all from the last one clicked to here. Ctrl+click: add it, or leave it out.";
        if (!click(x + 2, at, wide, kLineHigh)) continue;
        // From what was clicked last, here or on the course, if that is still chosen.
        const Which from = builder().is_chosen(anchor_) ? anchor_ : builder().chosen().empty() ? Which{} : builder().chosen().back();
        const auto start = std::find_if(lines.begin(), lines.end(), [&from](const Line& each) { return from && each.which == from; });
        if (shift() && start != lines.end()) {
            // What is not to be seen, in a part that is shut, stays out of it.
            std::vector<Which> list;
            const int first = static_cast<int>(start - lines.begin()), last = list_first_ + i, by = first <= last ? 1 : -1;
            for (int k = first; k != last + by; k += by)
                if (lines[static_cast<std::size_t>(k)].which) list.push_back(lines[static_cast<std::size_t>(k)].which);
            choose_all(list, ctrl());
            anchor_ = from;
        } else {
            choose(line.which, ctrl() || shift());
        }
        list_shows_ = builder().chosen().empty() ? Which{} : builder().chosen().back();
    }
}

// ---- the ways of what is chosen

std::vector<Studio::Row> Studio::rows() {
    constexpr float kNoGround = 20.0f;
    if (placing_ || by_pad_) return editor_.about(by_pad_ && !builder().chosen().empty() ? builder().chosen().back() : Which{});
    if (builder().chosen().empty()) {
        if (builder().course().planet != 0) {
            // What is in the middle of the picture, or a way before the player.
            float area[4];
            view_area(area);
            const Ray ahead = eye_.through(area[0] + area[2] / 2, area[1] + area[3] / 2, hands_.width);
            const auto on = spot_at(ahead, false, false);
            editor_.looks_at(on ? *on : ahead.at(kNoGround));
        }
        return editor_.about_course();
    }
    return editor_.about(builder().chosen().back());
}

// Does something to a row, of each that is chosen: those of another kind have none of that name.
void Studio::use_row(const std::string& label, const std::function<void(const Row&)>& use) {
    const auto on = [&](const std::vector<Row>& list) {
        for (const Row& row : list)
            if (row.label == label && row.enabled) {
                use(row);
                editor_.did();
                return;
            }
    };
    if (placing_ || builder().chosen().empty()) return on(rows());
    const std::vector<Which> chosen = builder().chosen();
    for (const Which& each : chosen) on(editor_.about(each));
}

void Studio::begin_field(const Row& row) {
    field_ = {Field::On::Row, row.label, row.text ? *row.text : row.number, row.text ? row.most : 9, !row.text, true};
}

void Studio::end_field(bool keep) {
    const Field field = std::exchange(field_, {});
    if (!keep || field.on != Field::On::Row || (field.number && field.text.empty())) return;
    use_row(field.label, [&field](const Row& row) {
        if (row.text) *row.text = field.text;
        else if (row.write && field.text != row.number) row.write(std::strtof(field.text.c_str(), nullptr));
    });
    builder().done();
}

Thing Studio::asked_about() {
    return placing_ || builder().chosen().empty() ? builder().hand() : builder().at(builder().chosen().back());
}

// Another in the place of what is chosen, or of one of its crew, from the panel below.
void Studio::ask_which(bool crew) {
    const Thing thing = asked_about();
    const bool piece = thing.what == Thing::What::Piece;
    if (piece && thing.piece.kind == PieceKind::Scenery) tab_ = thing.piece.sort == ScenerySort::Area ? Tab::Areas : Tab::Scenery;
    else tab_ = thing.what != Thing::What::Placed ? Tab::Objects : thing.placed.ally ? Tab::Allies : Tab::Enemies;
    replacing_ = things_ = true;
    replaces_crew_ = crew;
    tiles_first_ = 0;
}

void Studio::draw_row(const Row& row, float x, float y, float w) {
    const float label_w = 108, at = x + label_w, wide = w - label_w, h = kRow - 3;
    const bool here = over(x, y, w, h) && !popup_.open && doing_ == Doing::Nothing;
    const bool typed = field_.on == Field::On::Row && field_.label == row.label;
    const bool scrubbed = doing_ == Doing::Scrub && scrubbed_ == row.label;
    if (here) tip_ = row.note;
    canvas_.text(x, y + 3, kSmall, row.enabled ? kDim : kOff, fit(row.label, kSmall, label_w - 6));
    const std::uint32_t colour = !row.enabled ? kOff : row.friendly ? kFriend : kText;
    const auto field = [&](bool lit) {
        canvas_.fill(at, y, wide, h, lit ? kFieldOver : kField);
        canvas_.frame(at, y, wide, h, typed || scrubbed ? kStrong : kEdge);
    };
    if (typed) {
        field(true);
        std::string text = field_.text;
        while (width_of(text, kSmall) > wide - 14) text.erase(0, 1);
        const float end = width_of(text, kSmall);
        if (field_.whole && !text.empty()) canvas_.fill(at + 5, y + 3, end + 2, h - 6, kStrong & 0xFFFFFF00 | 0x70);
        canvas_.text(at + 6, y + 3, kSmall, kBright, text);
        if (idle_ / 24 % 2 == 0 || !hands_.typed.empty()) canvas_.fill(at + 7 + end, y + 4, 1.5f, h - 8, kBright);
        return;
    }
    const bool on_field = here && over(at, y, wide, h) && row.enabled;
    if (row.choose && (row.value == "Yes" || row.value == "No")) {
        // A box to tick.
        canvas_.fill(at, y + 1, 18, 18, on_field ? kFieldOver : kField);
        canvas_.frame(at, y + 1, 18, 18, kEdge);
        if (row.value == "Yes") {
            canvas_.line(at + 4, y + 10, at + 8, y + 14, 2.5f, kStrongOver);
            canvas_.line(at + 8, y + 14, at + 14, y + 5, 2.5f, kStrongOver);
        }
        if (on_field && click(at, y, wide, h)) {
            use_row(row.label, [now = row.value](const Row& each) {
                if (each.choose && each.value == now) each.choose();
            });
            builder().done();
        }
        return;
    }
    if (row.text) {
        field(on_field);
        canvas_.text(at + 6, y + 3, kSmall, row.value.empty() ? kOff : colour, fit(row.value.empty() ? "..." : row.value, kSmall, wide - 12));
        if (on_field && click(at, y, wide, h)) begin_field(row);
        return;
    }
    if (row.picks) {
        const bool now = replacing_ && replaces_crew_ == row.crew;
        canvas_.fill(at, y, wide, h, now ? kStrong : on_field ? kButtonOver : kButton);
        canvas_.frame(at, y, wide, h, kEdge);
        canvas_.text(at + 6, y + 3, kSmall, now ? kOnStrong : colour, fit(row.value, kSmall, wide - 12));
        if (on_field && click(at, y, wide, h) && !by_pad_) {
            ask_which(row.crew);
            replacing_ = !now;
        }
        return;
    }
    if (row.write) {
        // Dragged sideways, turned with the wheel, or typed after a click.
        field(on_field || scrubbed);
        canvas_.text(at + 6, y + 3, kSmall, colour, fit(row.value, kSmall, wide - 12));
        if (on_field) tip_ = (row.note.empty() ? "" : row.note + " ") + "Drag it, turn the wheel, or click and type.";
        if (scrubbed) {
            scrub_ += hands_.dx;
            const int by = static_cast<int>(scrub_ / kScrub);
            if (by != 0) {
                scrub_ -= static_cast<float>(by) * kScrub;
                use_row(row.label, [by](const Row& each) {
                    if (each.step) each.step(by);
                });
            }
            if (hands_.left) return;
            doing_ = Doing::Nothing;
            builder().done();
            if (gone_ <= 3) begin_field(row);
            return;
        }
        if (on_field && hands_.wheel != 0) {
            const int by = hands_.wheel > 0 ? 1 : -1;
            hands_.wheel = 0;
            use_row(row.label, [by](const Row& each) {
                if (each.step) each.step(by);
            });
        }
        if (on_field && click(at, y, wide, h)) {
            builder().done();
            doing_ = Doing::Scrub;
            scrubbed_ = row.label;
            scrub_ = gone_ = 0;
            from_x_ = hands_.x;
            from_y_ = hands_.y;
        }
        return;
    }
    if (!row.options.empty() && row.enabled) {
        if (draw_filter(at, y, wide, row.value, row.note))
            open_popup(at, y + h + 2, wide, row.options, row.option, [this, label = row.label](int i) {
                std::size_t kinds = 0;
                use_row(label, [i, &kinds](const Row& each) {
                    if (each.adds) kinds = each.options.size() - 1;
                    if (each.pick) each.pick(i);
                });
                builder().done();
                // One more of them, and which is the next thing to say.
                if (kinds > 0 && !by_pad_ && asked_about().placed.group.crew.size() > kinds) ask_which(true);
            });
        return;
    }
    if (row.step && row.enabled) {
        if (const int by = stepper("", row.value, at, y, 0, wide, row.note)) {
            use_row(row.label, [by](const Row& each) {
                if (each.step) each.step(by);
            });
            builder().done();
        }
        return;
    }
    if (row.choose) {
        canvas_.fill(at, y, wide, h, on_field ? kButtonOver : kButton);
        canvas_.frame(at, y, wide, h, kEdge);
        canvas_.text(at + (wide - width_of(row.value, kSmall)) / 2, y + 3, kSmall, colour, row.value);
        if (on_field && click(at, y, wide, h))
            use_row(row.label, [](const Row& each) { each.choose(); });
        return;
    }
    canvas_.text(at + 6, y + 3, kSmall, colour, fit(row.value, kSmall, wide - 12));
}

void Studio::draw_ways() {
    const float w = ways_wide(), x = hands_.width - w, y = by_pad_ ? kPadTop : kBar, h = kScreenHigh - y - kFoot;
    const std::size_t chosen = builder().chosen().size();
    const std::vector<Row> list = rows();
    std::string title = editor_.challenge().name;
    if (placing_ || (by_pad_ && chosen == 0)) title = "Placing: " + thing_name(builder().hand());
    else if (chosen == 1) title = thing_name(builder().at(builder().chosen().back()));
    else if (chosen > 1) title = std::to_string(chosen) + " things";
    else title = "Course settings";
    panel(x, y, w, h, title);
    float top = y + kTitle + 6;
    if (chosen > 1 && !placing_) {
        canvas_.text(x + kPad, top, kSmall, kDim, fit("A change here is for all of them.", kSmall, w - 2 * kPad));
        top += kLineHigh;
    }
    const float room = y + h - kNoteHigh - top;
    const int count = static_cast<int>(list.size()), visible = static_cast<int>(room / kRow);
    const bool here = over(x, y, w, h) && !popup_.open;
    scroll_bar(x + w - 9, top, room, count, visible, ways_first_, Doing::WaysBar);
    for (int i = 0; i < visible && ways_first_ + i < count; ++i) draw_row(list[static_cast<std::size_t>(ways_first_ + i)], x + kPad, top + static_cast<float>(i) * kRow, w - 2 * kPad - 6);
    if (chosen == 1 && !placing_ && editor_.scenery() && count <= visible) {
        const Thing thing = builder().at(builder().chosen().back());
        const float under = top + static_cast<float>(count) * kRow + 8;
        if (thing.what == Thing::What::Piece && thing.piece.kind == PieceKind::Scenery && thing.piece.sort == ScenerySort::Area && under + 250 < y + h - kNoteHigh) draw_around(x + kPad, under, w - 2 * kPad, thing.piece);
    }
    // What a row did not take.
    if (here) ways_first_ -= static_cast<int>(std::lround(std::exchange(hands_.wheel, 0.0f) * 2));
    // Of the row under the pointer, in lines.
    canvas_.fill(x + 1, y + h - kNoteHigh, w - 2, 1, kEdge);
    const std::string note = here ? tip_ : "";
    std::string line;
    float at = y + h - kNoteHigh + 5;
    for (std::size_t from = 0; from < note.size();) {
        const std::size_t space = std::min(note.find(' ', from), note.size());
        const std::string word = note.substr(from, space - from), longer = line.empty() ? word : line + " " + word;
        if (width_of(longer, kSmall) > w - 2 * kPad && !line.empty()) {
            canvas_.text(x + kPad, at, kSmall, kDim, line);
            at += 16;
            line = word;
        } else {
            line = longer;
        }
        from = space + 1;
    }
    canvas_.text(x + kPad, at, kSmall, kDim, fit(line, kSmall, w - 2 * kPad));
    if (here) tip_.clear();
}

// ---- what there is to put down

void Studio::take_piece(int tile) {
    if (tile < 0 || tile >= kTileCount) return;
    Thing thing = tile_thing(tile);
    if (builder().carrying()) builder().let_go();
    thing.spot().turn = placing_ ? builder().hand().spot().turn : 0;
    builder().take(std::move(thing));
    tab_ = Tab::Pieces;
    put_in_hand();
}

void Studio::take_found(const Found& found) {
    if (replacing_) {
        replacing_ = false;
        if (placing_) {
            editor_.about(Which{});
            editor_.replace(found, replaces_crew_);
            return;
        }
        const std::vector<Which> chosen = builder().chosen();
        const Thing last = chosen.empty() ? Thing{} : builder().at(chosen.back());
        for (const Which& each : chosen) {
            const Thing thing = builder().at(each);
            // Of the same sort only.
            if (thing.what != last.what || (thing.what == Thing::What::Placed && thing.placed.ally != last.placed.ally)) continue;
            if (thing.what == Thing::What::Piece && thing.piece.kind != PieceKind::Object) continue;
            editor_.about(each);
            editor_.replace(found, replaces_crew_);
        }
        builder().done();
        return;
    }
    if (builder().carrying()) builder().let_go();
    editor_.take(looked_for(), found);
    put_in_hand();
}

const std::vector<Found>& Studio::found() {
    Search wanted = search_;
    wanted.what = looked_for();
    // Everything has been tried as an object.
    if (wanted.what == Search::For::Objects && wanted.show == 0) wanted.show = 1;
    if (!searched_ || !(*searched_ == wanted)) found_ = find_mobys(wanted);
    searched_ = wanted;
    return found_;
}

// Where what is looked for is typed.
void Studio::draw_search(float x, float y, float w, const char* empty, const char* tip) {
    const bool typed = field_.on == Field::On::Search, here = over(x, y, w, 22) && !popup_.open;
    canvas_.fill(x, y, w, 22, here || typed ? kFieldOver : kField);
    canvas_.frame(x, y, w, 22, typed ? kStrong : kEdge);
    canvas_.line(x + 13, y + 13, x + 17, y + 17, 2, kDim);
    for (int i = 0; i < 8; ++i) {
        const float a = static_cast<float>(i) * 0.7853982f, b = a + 0.7853982f;
        canvas_.line(x + 10 + 4 * std::cos(a), y + 10 + 4 * std::sin(a), x + 10 + 4 * std::cos(b), y + 10 + 4 * std::sin(b), 1.5f, kDim);
    }
    const std::string& text = search_.text;
    canvas_.text(x + 24, y + 4, kSmall, text.empty() ? kOff : kBright, text.empty() && !typed ? empty : fit(text, kSmall, w - 34));
    if (typed && idle_ / 24 % 2 == 0) canvas_.fill(x + 25 + width_of(text, kSmall), y + 4, 1.5f, 14, kBright);
    if (here) tip_ = tip;
    if (typed && hands_.left_down && !here) field_ = {};
    if (click(x, y, w, 22)) field_ = {Field::On::Search, "", text, 24, false, false};
}

// A button that opens a list to choose from.
bool Studio::draw_filter(float x, float y, float w, const std::string& value, const std::string& tip) {
    const bool on = over(x, y, w, 22) && !popup_.open;
    canvas_.fill(x, y, w, 22, on ? kButtonOver : kButton);
    canvas_.frame(x, y, w, 22, kEdge);
    canvas_.text(x + 7, y + 4, kSmall, kText, fit(value, kSmall, w - 24));
    canvas_.quad(x + w - 14, y + 9, x + w - 6, y + 9, x + w - 10, y + 14, x + w - 10, y + 14, kDim);
    if (on) tip_ = tip;
    return click(x, y, w, 22);
}

// A planet's areas, or its buildings, rocks and plants, by their pictures.
void Studio::draw_scenery(float x, float y, float w, float h, bool here) {
    const float inside = x + kPad, wide = w - 2 * kPad - 8, line = y + kTitle + 5;
    Scenery* scenery = editor_.scenery();
    if (!scenery) {
        canvas_.text(inside, line + 4, kSmall, kDim, "This OpenRAC does not show the levels' files to mods: it needs an update.");
        return;
    }
    const std::vector<int>& levels = campaign_levels();
    if (planet_ == 0) planet_ = levels[0];
    constexpr float filter_w = 190;
    const bool areas = tab_ == Tab::Areas;
    if (draw_filter(inside, line, filter_w, level_name(planet_), areas ? "The planet that the areas are of." : "Whose buildings, rocks and plants there are to choose from.")) {
        std::vector<std::string> names;
        int now = 0;
        for (const int level : levels) {
            if (level == planet_) now = static_cast<int>(names.size());
            names.push_back(level_name(level));
        }
        open_popup(inside, line - 284, filter_w, std::move(names), now, [this](int i) {
            planet_ = campaign_levels()[static_cast<std::size_t>(i)];
            tiles_first_ = 0;
        });
    }
    // The next planet and the one before, without the list.
    if (const int by = stepper("", "Planet", inside + filter_w + 6, line, 0, 84, "The planet before, and the next. The wheel works as well.")) {
        const int count = static_cast<int>(levels.size()), at = static_cast<int>(std::find(levels.begin(), levels.end(), planet_) - levels.begin());
        planet_ = levels[static_cast<std::size_t>(((at + by) % count + count) % count)];
        tiles_first_ = 0;
    }
    if (!areas && draw_filter(inside + filter_w + 96, line, 120, kSizes[sizes_], "Only those of a size: a floor is four wide.")) {
        open_popup(inside + filter_w + 96, line - 110, 120, {std::begin(kSizes), std::end(kSizes)}, sizes_, [this](int i) {
            sizes_ = i;
            tiles_first_ = 0;
        });
    }
    std::vector<const SceneryItem*> list;
    for (const SceneryItem& item : scenery->like(planet_, areas ? ScenerySort::Area : ScenerySort::Structure)) {
        const float big = std::max({item.size[0], item.size[1], item.size[2]});
        if (areas || sizes_ == 0 || (sizes_ == 1 && big >= kLarge) || (sizes_ == 2 && big < kLarge && big >= kSmallest) || (sizes_ == 3 && big < kSmallest)) list.push_back(&item);
    }
    const std::string count_text = replacing_ ? "Choose what goes in its place" : std::to_string(list.size()) + " here";
    canvas_.text(inside + wide - width_of(count_text, 12), line + 5, 12, replacing_ ? kStrongOver : kOff, count_text);

    constexpr float tile_w = 84, tile_h = 54;
    constexpr int visible = 2;
    const int across = std::max(1, static_cast<int>((wide + kTileGap) / (tile_w + kTileGap))), count = static_cast<int>(list.size()), lines = (count + across - 1) / across;
    const float top = line + 28;
    if (here) tiles_first_ -= static_cast<int>(std::lround(std::exchange(hands_.wheel, 0.0f)));
    scroll_bar(x + w - 9, top, y + h - 5 - top, lines, visible, tiles_first_, Doing::TilesBar);
    if (list.empty()) canvas_.text(inside, top + 6, kSmall, kDim, "None of that size here: another size, or another planet.");
    const Piece& hand = builder().hand().piece;
    for (int i = tiles_first_ * across; i < std::min(count, (tiles_first_ + visible) * across); ++i) {
        const SceneryItem& item = *list[static_cast<std::size_t>(i)];
        const float tx = inside + static_cast<float>(i % across) * (tile_w + kTileGap), ty = top + static_cast<float>(i / across - tiles_first_) * (tile_h + 3);
        const bool on = over(tx, ty, tile_w, tile_h) && !popup_.open, now = placing_ && builder().hand().what == Thing::What::Piece && hand.kind == PieceKind::Scenery && scenery_of(hand) == item.key;
        canvas_.fill(tx, ty, tile_w, tile_h, on ? kButtonOver : kButton);
        canvas_.picture(tx + 1, ty + 1, tile_w - 2, tile_h - 2, item.key);
        canvas_.frame(tx, ty, tile_w, tile_h, now ? kStrongOver : kEdge);
        if (now) canvas_.frame(tx + 1, ty + 1, tile_w - 2, tile_h - 2, kStrongOver);
        if (on) {
            Piece piece;
            piece.kind = PieceKind::Scenery;
            piece.sort = item.key.sort;
            piece.oclass = item.key.number;
            const auto whole = [](float value) { return value < 10 ? number(value) : std::to_string(std::lround(value)); };
            if (areas) tip_ = piece_name(piece) + ": " + whole(kAreaSide) + " by " + whole(kAreaSide) + ", with " + std::to_string(item.things) + " buildings and plants. Click, then click in the world; or drag it there.";
            else tip_ = piece_name(piece) + ": " + whole(item.size[0]) + " wide, " + whole(item.size[1]) + " deep, " + whole(item.size[2]) + " high. Click, then click in the world; or drag it there.";
        }
        if (!click(tx, ty, tile_w, tile_h)) continue;
        const bool replaces = replacing_;
        take_scenery(item.key);
        if (replaces) return;
        doing_ = Doing::Tile;
        from_x_ = hands_.x;
        from_y_ = hands_.y;
        gone_ = 0;
        return;
    }
}

// The place of the area beside one, as the planet has them, put together with that one's.
void Studio::add_beside(const Piece& area, int right, int ahead, std::vector<Thing>& to) const {
    const auto next = editor_.scenery()->beside(scenery_of(area), right, ahead);
    if (!next) return;
    Thing thing;
    thing.piece = area;
    thing.piece.oclass = next->key.number;
    const float turn = area.spot.turn * kPi / 180.0f, c = std::cos(turn) * area.scale, s = std::sin(turn) * area.scale;
    const float by[3] = {next->from.x * c - next->from.y * s, next->from.x * s + next->from.y * c, next->from.z * area.scale};
    const Bounds& bounds = builder().bounds();
    for (int i = 0; i < 3; ++i) {
        // To the hundredth, as the file has it.
        thing.piece.spot.at[i] = std::round((area.spot.at[i] + by[i]) * 100) / 100;
        if (thing.piece.spot.at[i] < (i == 2 ? thing.lowest(bounds) : bounds.least[i]) || thing.piece.spot.at[i] > bounds.most[i]) return;
    }
    to.push_back(std::move(thing));
}

bool Studio::has_beside(const Piece& area, int right, int ahead) const {
    std::vector<Thing> there;
    add_beside(area, right, ahead, there);
    if (there.empty()) return false;
    const Piece& wanted = there[0].piece;
    const std::vector<Piece>& pieces = editor_.challenge().course->pieces;
    return std::any_of(pieces.begin(), pieces.end(), [&wanted](const Piece& each) {
        return each.kind == PieceKind::Scenery && scenery_of(each) == scenery_of(wanted) && length(at_spot(each.spot) - at_spot(wanted.spot)) < 1.0f;
    });
}

// The areas round one, on the planet it is of: a click puts one there, where it belongs.
void Studio::draw_around(float x, float y, float w, const Piece& area) {
    canvas_.text(x, y + 3, kSmall, kDim, std::string("What is round it on ") + level_name(area.level));
    const float tile_w = (w - 8) / 3, tile_h = tile_w * 0.64f;
    y += 24;
    std::vector<Thing> all, one;
    for (int i = 0; i < 9; ++i) {
        const int right = i % 3 - 1, ahead = 1 - i / 3;
        const float tx = x + static_cast<float>(i % 3) * (tile_w + 4), ty = y + static_cast<float>(i / 3) * (tile_h + 4);
        const auto next = editor_.scenery()->beside(scenery_of(area), right, ahead);
        canvas_.fill(tx, ty, tile_w, tile_h, kField);
        if (!next) continue;
        const bool here = i == 4 || has_beside(area, right, ahead), on = !here && over(tx, ty, tile_w, tile_h) && !popup_.open && doing_ == Doing::Nothing;
        canvas_.fill(tx, ty, tile_w, tile_h, on ? kButtonOver : kButton);
        canvas_.picture(tx + 1, ty + 1, tile_w - 2, tile_h - 2, next->key);
        canvas_.frame(tx, ty, tile_w, tile_h, i == 4 ? kStrongOver : here ? kStrong : kEdge);
        if (here) continue;
        const std::size_t before = all.size();
        add_beside(area, right, ahead, all);
        if (all.size() == before) {
            if (on) tip_ = "There it would be past the canyon's walls.";
            continue;
        }
        if (on) tip_ = "Click: this area goes beside it, as on the planet.";
        if (click(tx, ty, tile_w, tile_h)) one = {all.back()};
    }
    y += 3 * (tile_h + 4) + 2;
    if (!all.empty() && button("All of them", x, y, w, true, "The areas all round it at once.")) one = all;
    if (one.empty()) return;
    const std::vector<Which> chosen = builder().chosen();
    if (builder().put_down(one)) say(one.size() == 1 ? "Put beside it." : std::to_string(one.size()) + " areas put round it.");
    // It stays chosen, for the next one.
    builder().choose(chosen);
}

void Studio::take_scenery(const SceneryKey& key) {
    if (replacing_) {
        replacing_ = false;
        if (placing_) {
            editor_.about(Which{});
            editor_.replace(key);
            return;
        }
        const std::vector<Which> chosen = builder().chosen();
        for (const Which& each : chosen) {
            editor_.about(each);
            editor_.replace(key);
        }
        builder().done();
        return;
    }
    if (builder().carrying()) builder().let_go();
    editor_.take(key);
    put_in_hand();
    step_back();
}

void Studio::draw_things() {
    const float h = things_high(), x = list_wide(), w = hands_.width - x - ways_wide(), y = kScreenHigh - kFoot - h;
    panel(x, y, w, h, "");
    canvas_.fill(x, y, w, kTitle, kHead);
    canvas_.fill(x, y + kTitle - 1, w, 1, kStrong);
    const bool here = over(x, y, w, h) && !popup_.open;
    const char* names[] = {"Pieces", "Areas", "Scenery", "Enemies", "Allies", "Objects"};
    float at = x + 4;
    for (int i = 0; i < static_cast<int>(std::size(names)); ++i) {
        const float wide = width_of(names[i], kPlain, true) + 20;
        const bool now = static_cast<int>(tab_) == i && things_, on = over(at, y, wide, kTitle) && !popup_.open;
        if (on) tip_ = now ? "Click, or B: put this away, for more of the course. Tab: all the panels." : "Click: what there is of these to put down.";
        if (now) canvas_.fill(at, y + 2, wide, kTitle - 2, kStrong);
        else if (on) canvas_.fill(at, y + 2, wide, kTitle - 2, kButtonOver);
        canvas_.text(at + 10, y + 5, kPlain, now ? kOnStrong : kText, names[i], true);
        if (click(at, y, wide, kTitle)) {
            things_ = !now;
            tab_ = static_cast<Tab>(i);
            tiles_first_ = 0;
            replacing_ = false;
        }
        at += wide + 2;
    }
    // The same at the right end of it.
    const float mx = x + w - 14, my = y + kTitle / 2, open = things_ ? 1.0f : -1.0f;
    canvas_.quad(mx - 5, my - 2.5f * open, mx + 5, my - 2.5f * open, mx, my + 3 * open, mx, my + 3 * open, over(mx - 12, y, 26, kTitle) ? kBright : kDim);
    if (click(mx - 12, y, 26, kTitle)) things_ = !things_;
    // As tall as it was when it began: the rest is from the next tick on.
    if (h == kTitle || !things_) return;
    const float inside = x + kPad, wide = w - 2 * kPad - 8;
    if (tab_ == Tab::Pieces) {
        const int across = std::max(1, static_cast<int>((wide + kTileGap) / (kTileWide + kTileGap))), lines = (kTileCount + across - 1) / across;
        const float top = y + kTitle + 7;
        constexpr int visible = 2;
        if (here) tiles_first_ -= static_cast<int>(std::lround(std::exchange(hands_.wheel, 0.0f)));
        scroll_bar(x + w - 9, top, h - kTitle - 12, lines, visible, tiles_first_, Doing::TilesBar);
        for (int i = tiles_first_ * across; i < std::min(kTileCount, (tiles_first_ + visible) * across); ++i) {
            const float tx = inside + static_cast<float>(i % across) * (kTileWide + kTileGap), ty = top + static_cast<float>(i / across - tiles_first_) * (kTileHigh + kTileGap + 2);
            const Thing thing = tile_thing(i), hand = builder().hand();
            const bool now = placing_ && hand.what == thing.what && (thing.what != Thing::What::Piece || hand.piece.kind == thing.piece.kind);
            const bool on = over(tx, ty, kTileWide, kTileHigh) && !popup_.open;
            canvas_.fill(tx, ty, kTileWide, kTileHigh, on ? kButtonOver : kButton);
            canvas_.frame(tx, ty, kTileWide, kTileHigh, now ? kStrongOver : kEdge);
            if (now) canvas_.frame(tx + 1, ty + 1, kTileWide - 2, kTileHigh - 2, kStrongOver);
            draw_icon(thing, tx + kTileWide / 2 - 16, ty + 4, 32);
            const std::string name = fit(thing.what == Thing::What::Objective ? "Objective" : thing_name(thing), 11.5f, kTileWide - 4);
            canvas_.text(tx + (kTileWide - width_of(name, 11.5f)) / 2, ty + kTileHigh - 17, 11.5f, kText, name);
            if (i < 9) canvas_.text(tx + 5, ty + 4, 11, kOff, std::to_string(i + 1));
            if (on) tip_ = std::string(tile_note(thing)) + " Click, then click in the world; or drag it there.";
            if (!click(tx, ty, kTileWide, kTileHigh)) continue;
            take_piece(i);
            doing_ = Doing::Tile;
            from_x_ = hands_.x;
            from_y_ = hands_.y;
            gone_ = 0;
        }
        return;
    }

    if (tab_ == Tab::Scenery || tab_ == Tab::Areas) return draw_scenery(x, y, w, h, here);
    // Any moby: what is looked for, and what there is.
    const float line = y + kTitle + 5, search_w = std::clamp(wide * 0.36f, 120.0f, 260.0f);
    draw_search(inside, line, search_w, "Search every moby (Ctrl+F)", "A name, a look, a kind or a class: \"tiger\", \"ranger turret\", \"boss\", \"16BD\".");
    const std::string& text = search_.text;
    float fx = inside + search_w + 10;
    const float filter_w = std::min(150.0f, (inside + wide - fx) / 2 - 6);
    const auto filter = [&](const std::string& value, const std::string& tip) {
        const float bx = fx;
        fx += filter_w + 6;
        return draw_filter(bx, line, filter_w, value, tip);
    };
    const bool objects = tab_ == Tab::Objects;
    const int show = objects ? std::max(1, search_.show) : search_.show;
    if (const float bx = fx; filter(show_name(show), "Those that are known to work here, everything there is, or one kind.")) {
        std::vector<std::string> lines;
        const int first = objects ? 1 : 0;
        for (int i = first; i < show_count(); ++i) lines.push_back(show_name(i));
        open_popup(bx, line - 200, filter_w, std::move(lines), show - first, [this, first](int i) {
            search_.show = i + first;
            tiles_first_ = 0;
        });
    }
    if (const float bx = fx; filter(search_.planet ? level_name(search_.planet) : "Any planet", "Only what this level has.")) {
        std::vector<std::string> lines{"Any planet"};
        int now = 0;
        for (const int level : campaign_levels()) {
            if (level == search_.planet) now = static_cast<int>(lines.size());
            lines.push_back(level_name(level));
        }
        open_popup(bx, line - 260, filter_w, std::move(lines), now, [this](int i) {
            search_.planet = i ? campaign_levels()[static_cast<std::size_t>(i) - 1] : 0;
            tiles_first_ = 0;
        });
    }
    const std::vector<Found>& list = found();
    const std::string count_text = replacing_ ? "Choose what goes in its place" : std::to_string(list.size()) + " found";
    if (inside + wide - fx > width_of(count_text, 12)) canvas_.text(inside + wide - width_of(count_text, 12), line + 5, 12, replacing_ ? kStrongOver : kOff, count_text);

    const int across = std::max(1, static_cast<int>(wide / kFoundWide)), count = static_cast<int>(list.size()), lines = (count + across - 1) / across;
    const float cell = wide / static_cast<float>(across), top = line + 28, room = y + h - 5 - top;
    const int visible = static_cast<int>(room / kFoundHigh);
    if (here) tiles_first_ -= static_cast<int>(std::lround(std::exchange(hands_.wheel, 0.0f)));
    scroll_bar(x + w - 9, top, room, lines, visible, tiles_first_, Doing::TilesBar);
    if (list.empty()) canvas_.text(inside + 4, top + 6, kSmall, kDim, text.empty() ? "Nothing here: show everything, or another planet." : "No moby has all of that in its name.");
    const Group& hand = builder().hand().placed.group;
    for (int i = tiles_first_ * across; i < std::min(count, (tiles_first_ + visible) * across); ++i) {
        const Found& each = list[static_cast<std::size_t>(i)];
        const float tx = inside + static_cast<float>(i % across) * cell, ty = top + static_cast<float>(i / across - tiles_first_) * kFoundHigh, tw = cell - 5, th = kFoundHigh - 2;
        const bool on = over(tx, ty, tw, th) && !popup_.open;
        const bool now = placing_ && !objects && builder().hand().what == Thing::What::Placed && hand.oclass == each.oclass && hand.level == each.level;
        canvas_.fill(tx, ty, tw, th, on ? kButtonOver : kButton);
        if (now) canvas_.frame(tx, ty, tw, th, kStrongOver);
        Thing like;
        like.what = objects ? Thing::What::Piece : Thing::What::Placed;
        like.piece.kind = PieceKind::Object;
        like.placed.ally = tab_ == Tab::Allies;
        draw_icon(like, tx + 3, ty + 1, 17);
        const std::string from = fit(each.value, 11, tw * 0.4f);
        const float from_w = width_of(from, 11);
        canvas_.text(tx + tw - from_w - 5, ty + 5, 11, kOff, from);
        canvas_.text(tx + 24, ty + 3, kSmall, each.tried ? kText : kDim, fit(each.name, kSmall, tw - from_w - 34));
        if (on) {
            tip_ = each.name + ", from " + level_name(each.level) + ".";
            if (!each.tried) tip_ += " Not tried here: it may only stand there.";
        }
        if (!click(tx, ty, tw, th)) continue;
        const bool replaces = replacing_;
        const Found chosen = each;  // the list may change with it
        take_found(chosen);
        if (replaces) return;
        doing_ = Doing::Tile;
        from_x_ = hands_.x;
        from_y_ = hands_.y;
        gone_ = 0;
        return;
    }
}

// ---- the line at the foot, the keys and the pointer

void Studio::draw_foot() {
    const float y = kScreenHigh - kFoot;
    canvas_.fill(0, y, hands_.width, kFoot, kHead);
    const Course& course = builder().course();
    const std::string counts = std::to_string(course.pieces.size()) + "/" + std::to_string(kPiecesMax) + " pieces   " + std::to_string(course.placed.size()) + "/" +
                               std::to_string(kPlacedMax) + " enemies and allies";
    const float counts_w = width_of(counts, kSmall);
    canvas_.text(hands_.width - counts_w - kPad, y + 4, kSmall, kDim, counts);
    std::string text;
    std::uint32_t colour = kDim;
    if (!tip_.empty()) {
        text = tip_;
        colour = kText;
    } else if (note_ticks_ > 0) {
        text = note_;
        colour = kStrongOver;
    } else if (by_pad_) {
        text = "Using the pad. Move the mouse to go back to mouse and keyboard.";
    } else if (placing_) {
        text = "Click: place " + lower(thing_name(builder().hand())) + (builder().hand().floor() ? ", hold for a row" : "") + "   R: turn   Page Up, Page Down: height   Right click: stop";
    } else if (!builder().chosen().empty()) {
        text = "Drag it or its arrows: move   R: turn   Ctrl+D: duplicate   Delete: remove   F: look at it   H: all the keys";
    } else {
        text = "Click: select   Right button held: look round   W A S D Q E: fly   Wheel: zoom   H: all the keys";
    }
    canvas_.text(kPad, y + 4, kSmall, colour, fit(text, kSmall, hands_.width - counts_w - 4 * kPad));
}

void Studio::draw_help() {
    if (!help_) return;
    static const char* const lines[][2] = {
        {"Right button held", "look round; with W A S D fly, Q and E down and up, Shift faster"},
        {"Middle button held", "slide sideways and up"},
        {"Wheel", "zoom to the pointer, and away"},
        {"F", "look at what is selected, or at the whole course"},
        {"Click, Shift+click", "select; add one, or leave one out"},
        {"In the list", "Shift+click: all from the last one clicked; Ctrl+click: one more, or less"},
        {"Drag from nothing", "select all in the frame"},
        {"Drag a thing", "move it, over the floors and the grid"},
        {"Drag an arrow, the ring", "one way only; turn it. Alt: off the grid"},
        {"Arrows, Page Up, Page Down", "move it by a step; higher and lower"},
        {"R, Shift+R", "turn it by 45 degrees"},
        {"1 to 9", "place a piece: floor, round floor, falling floor..."},
        {"Right click, Escape", "stop placing; select nothing"},
        {"Ctrl+D, Ctrl+C, Ctrl+V, Ctrl+X", "duplicate; copy, paste at the pointer, cut"},
        {"Ctrl+Z, Ctrl+Y", "undo, redo"},
        {"Ctrl+A, Delete", "select everything; remove it"},
        {"Ctrl+Shift+F", "move what is selected to where the camera is"},
        {"G, Ctrl+F, Ctrl+S", "grid size; search; save"},
        {"F6, Shift+F6", "play from here, from the start; F6 again to come back"},
        {"Tab, B", "hide the panels, or only the one at the foot, and show them"},
    };
    constexpr int count = static_cast<int>(std::size(lines));
    const float w = 660, h = kTitle + 16 + static_cast<float>(count) * kLineHigh + 22, x = (hands_.width - w) / 2, y = (kScreenHigh - h) / 2;
    canvas_.fill(0, 0, hands_.width, kScreenHigh, 0x00000080);
    canvas_.fill(x, y, w, h, kPanel | 0xFF);
    panel(x, y, w, h, "Mouse and keyboard");
    for (int i = 0; i < count; ++i) {
        const float at = y + kTitle + 9 + static_cast<float>(i) * kLineHigh;
        canvas_.text(x + 14, at, kSmall, kAmber, lines[i][0], true);
        canvas_.text(x + 224, at, kSmall, kText, lines[i][1]);
    }
    canvas_.text(x + 14, y + h - 21, kSmall, kDim, "Click, or press H, to go on. A pad works as well: its buttons take over as you press them.");
}

// The port hides the system's pointer when it has not moved for a while: this is where it is.
void Studio::draw_pointer() {
    if (idle_ < kStillTicks || steer_.holds_mouse || by_pad_) return;
    const float x = hands_.x, y = hands_.y;
    canvas_.quad(x, y, x + 11, y + 11, x + 4.5f, y + 12, x, y + 16, 0x000000FF);
    canvas_.quad(x + 1, y + 2.5f, x + 8.5f, y + 10, x + 4, y + 10.8f, x + 1, y + 13.5f, 0xFFFFFFFF);
}

void Studio::draw_panels() {
    if (panels_) {
        draw_list();
        draw_ways();
        if (!by_pad_) draw_things();
    }
    if (!by_pad_) draw_bar();
    draw_foot();
    if (!by_pad_ && placing_ && in_view_ && doing_ != Doing::Paint) {
        // By the pointer, where it would go.
        const Spot& spot = builder().cursor();
        canvas_.text(hands_.x + 16, hands_.y + 14, 12, kBright, number(spot.at[0]) + ", " + number(spot.at[1]) + ", " + number(spot.at[2]));
    } else if (hovered_ && in_view_ && doing_ == Doing::Nothing) {
        canvas_.text(hands_.x + 16, hands_.y + 14, kSmall, kBright, thing_name(builder().at(*hovered_)), true);
    }
    draw_popup();
    draw_help();
    draw_pointer();
    // A bar or a number that is not there any more is not held either.
    if (!hands_.left && (doing_ == Doing::Scrub || doing_ == Doing::Tile || doing_ == Doing::ListBar || doing_ == Doing::WaysBar || doing_ == Doing::TilesBar))
        doing_ = Doing::Nothing;
}

}  // namespace annihilation
