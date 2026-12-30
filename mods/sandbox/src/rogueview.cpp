#include "rogueview.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sandbox::rogue {
namespace {

using annihilation::kScreenHigh;
using annihilation::Vec;

constexpr std::uint32_t kText = 0xFFCC66FF, kDim = 0xC89A52FF, kBright = 0xFFFFFFFF, kEdge = 0xDE9922C0, kThin = 0xDE992260, kOver = 0xDE992270, kOn = 0xDE9922B0, kBack = 0x00000070,
                        kWell = 0x00000058, kGood = 0x8CE08CFF, kBad = 0xFF5A40FF, kShieldBlue = 0x58B8FFFF;
constexpr float kPlain = 0.72f, kSmall = 0.62f, kTiny = 0.54f, kTitle = 0.62f, kLineHigh = 19.0f;
constexpr float kEdgeX = 24.0f;
constexpr float kShowsFrom = 26.0f;            // away: a label's name and price
constexpr int kSureFor = 180;

std::uint32_t with(std::uint32_t colour, float part) { return (colour & 0xFFFFFF00) | static_cast<std::uint32_t>(std::clamp(part, 0.0f, 1.0f) * static_cast<float>(colour & 0xFF)); }

std::string count_text(double value) {
    char text[32];
    if (value >= 1.0e6) std::snprintf(text, sizeof text, "%.1fM", value / 1.0e6);
    else if (value >= 1.0e4) std::snprintf(text, sizeof text, "%.1fK", value / 1.0e3);
    else std::snprintf(text, sizeof text, "%.0f", value);
    return text;
}

std::string percent(float part) { return std::to_string(static_cast<int>(std::lround(part * 100))) + "%"; }

}  // namespace

// ---- pieces ------------------------------------------------------------------------------------------------

bool RunScreen::hot(float x, float y, float w, float h) {
    zones_.push_back({x, y, w, h});
    return hands_->x >= x && hands_->x < x + w && hands_->y >= y && hands_->y < y + h;
}

bool RunScreen::button(float x, float y, float w, const std::string& text, bool on) {
    const bool here = hot(x, y, w, 32);
    slate_->fill(x, y, w, 32, on ? kOn : here ? kOver : kBack);
    for (const float line : {y, y + 31}) slate_->fill(x, line, w, 1, on || here ? kEdge : kThin);
    centred(x + w / 2, y + 8, kPlain, Face::Narrow, on || here ? kBright : kText, text);
    if (!here || !hands_->left_down) return false;
    noise_ = Noise::Choose;
    return true;
}

void RunScreen::centred(float middle, float y, float size, Face face, std::uint32_t colour, const std::string& text) {
    slate_->text(middle - letters_.measure(text, size, face) / 2, y, size, face, colour, text);
}

void RunScreen::right(float edge, float y, float size, Face face, std::uint32_t colour, const std::string& text) { slate_->text(edge - letters_.measure(text, size, face), y, size, face, colour, text); }

float RunScreen::words(float x, float y, float w, float size, std::uint32_t colour, const std::string& text, int most) {
    std::string line, word;
    const float step = 26.0f * size;
    const auto put = [&] {
        if (line.empty() || most-- <= 0) return;
        slate_->text(x, y, size, Face::Narrow, colour, line);
        y += step;
        line.clear();
    };
    for (const char c : text + " ") {
        if (c != ' ') {
            word += c;
            continue;
        }
        if (!line.empty() && letters_.measure(line + " " + word, size, Face::Narrow) > w) put();
        line += (line.empty() ? "" : " ") + word;
        word.clear();
    }
    put();
    return y;
}

std::pair<float, float> RunScreen::next(float x, float y, int step_x, int step_y) const {
    float best = 1.0e9f;
    std::pair<float, float> to{x, y};
    for (const Lines::Zone& zone : zones_) {
        const float mx = zone.x + zone.w / 2, my = zone.y + zone.h / 2, dx = mx - x, dy = my - y;
        const float along = dx * static_cast<float>(step_x) + dy * static_cast<float>(step_y), aside = std::fabs(dx * static_cast<float>(step_y)) + std::fabs(dy * static_cast<float>(step_x));
        if (along < 8.0f || (x >= zone.x && x < zone.x + zone.w && y >= zone.y && y < zone.y + zone.h)) continue;
        if (const float far = along + aside * 2; far < best) {
            best = far;
            to = {mx, my};
        }
    }
    return to;
}

// ---- in the level ------------------------------------------------------------------------------------------

// A red edge of the size of the blast, the ground within it filling from the middle, and the shot on its way there.
void RunScreen::marks(const annihilation::Eye& eye, const RunView& view) {
    constexpr int kParts = 28, kTail = 7;
    const float width = hands_->width;
    for (const RunView::Mark& each : view.marks) {
        const auto on = [&each](int i, float round) {
            const float turn = static_cast<float>(i) * 6.2831853f / kParts;
            return each.at + Vec{std::cos(turn) * round, std::sin(turn) * round, 0.12f};
        };
        float mx, my, x, y, x1, y1, x2, y2, x3, y3;
        const bool middle = eye.shows(each.at + Vec{0, 0, 0.12f}, width, mx, my);
        for (int i = 0; i < kParts; ++i) {
            if (eye.shows(on(i, each.round), width, x, y) && eye.shows(on(i + 1, each.round), width, x1, y1) && eye.shows(on(i, each.round * 0.9f), width, x2, y2) && eye.shows(on(i + 1, each.round * 0.9f), width, x3, y3))
                slate_->quad(x, y, x1, y1, x2, y2, x3, y3, 0xFF3820D8);
            if (middle && eye.shows(on(i, each.round * each.part * 0.9f), width, x, y) && eye.shows(on(i + 1, each.round * each.part * 0.9f), width, x1, y1)) slate_->quad(x, y, x1, y1, mx, my, mx, my, 0xFF50203C);
        }
        const float high = std::max(5.0f, length(each.at - each.from) * 0.35f);
        for (int i = 0; i < kTail; ++i) {
            const float part = each.part - static_cast<float>(i) * 0.02f;
            if (part < 0) break;
            const Vec at = each.from + (each.at - each.from) * part + Vec{0, 0, 1.0f - part + high * 4 * part * (1 - part)};
            if (!eye.shows(at, width, x, y)) continue;
            const float wide = std::clamp(300.0f / std::max(4.0f, length(at - eye.at)), 2.0f, 22.0f) * (1 - static_cast<float>(i) / (kTail + 1));
            slate_->quad(x, y - wide, x + wide, y, x - wide, y, x, y + wide, i == 0 ? 0xFFF0B0FF : with(0xFF7028FF, 0.85f - 0.11f * static_cast<float>(i)));
        }
    }
}

void RunScreen::world(const annihilation::Eye& eye, const RunView& view) {
    marks(eye, view);
    const float width = hands_->width;
    // Where the run's own panels are: a name of something in the level is not to be read through one.
    const auto covered = [width](float x, float y) { return (x > width - kEdgeX - 250 && y > 70 && y < 400) || (x < 330 && y < 270) || (x < 480 && y > kScreenHigh - 100); };
    float x, y;
    for (int i = 0; view.circle_round > 0 && i < 72; ++i) {
        float x1, y1, x2, y2, x3, y3;
        const auto edge = [&view](float part, float up) { return view.circle + Vec{std::cos(part) * view.circle_round, std::sin(part) * view.circle_round, up}; };
        const float from = static_cast<float>(i) * 0.0872665f, to = from + 0.05f;
        if (eye.shows(edge(from, 0.55f), width, x, y) && eye.shows(edge(to, 0.55f), width, x1, y1) && eye.shows(edge(from, 0.2f), width, x2, y2) && eye.shows(edge(to, 0.2f), width, x3, y3))
            slate_->quad(x, y, x1, y1, x2, y2, x3, y3, view.outside ? 0xFF5040B0 : 0xFF803090);
    }
    // The nearest first, and what one of those covers is not worth a second label over it.
    std::vector<const RunView::Label*> labels;
    for (const RunView::Label& label : view.labels) labels.push_back(&label);
    std::sort(labels.begin(), labels.end(), [](const auto* a, const auto* b) { return a->away < b->away; });
    std::vector<Lines::Zone> taken;
    for (const RunView::Label* const one : labels) {
        const RunView::Label& label = *one;
        const bool seen = eye.shows(label.at, width, x, y) && x > 30 && x < width - 30 && y > 30 && y < kScreenHigh - 90;
        if (!seen) {
            if (!label.always) continue;
            // At the side it is on.
            const Vec way = label.at - eye.at;
            const float side = dot(way, eye.right()), ahead = dot(way, {std::cos(eye.yaw), std::sin(eye.yaw), 0});
            const float turn = std::atan2(side, ahead);
            x = std::clamp(width / 2 + turn / 0.7f * width / 2, 46.0f, width - 46.0f);
            y = std::clamp(kScreenHigh / 2 - (label.at.z - eye.at.z) * 4.0f, 240.0f, 460.0f);
        }
        const bool near = label.away < kShowsFrom;
        if (covered(x, y)) {
            if (!label.always) continue;
            x = std::clamp(x, 340.0f, width - kEdgeX - 262.0f);
        }
        const float strong = label.always ? 1.0f : std::clamp((kShowsFrom + 14.0f - label.away) / 14.0f, 0.0f, 1.0f);
        if (strong <= 0) continue;
        if (label.always && (!near || !seen)) {
            slate_->quad(x, y - 9, x + 9, y, x - 9, y, x, y + 9, with(0x000000A0, strong));
            slate_->quad(x, y - 7, x + 7, y, x - 7, y, x, y + 7, with(label.colour, strong));
            centred(x, y + 12, kTiny, Face::Narrow, with(label.colour, strong), std::to_string(static_cast<int>(label.away)) + " m");
            continue;
        }
        const float w = std::max(letters_.measure(label.name, kSmall, Face::Narrow), letters_.measure(label.price, kSmall, Face::Narrow)) + 16, h = label.price.empty() ? 21.0f : 37.0f;
        const Lines::Zone here{x - w / 2, y - h, w, h};
        const auto over = [&here](const Lines::Zone& each) { return here.x < each.x + each.w && each.x < here.x + here.w && here.y < each.y + each.h && each.y < here.y + here.h; };
        if (!label.always && std::any_of(taken.begin(), taken.end(), over)) continue;
        taken.push_back(here);
        slate_->fill(x - w / 2, y - h, w, h, with(0x0000008C, strong));
        slate_->fill(x - w / 2, y - 2, w, 2, with(label.colour, strong));
        centred(x, y - h + 3, kSmall, Face::Narrow, with(label.colour, strong), label.name);
        if (!label.price.empty()) centred(x, y - 18, kSmall, Face::Narrow, with(label.can ? kText : kBad, strong), label.price);
    }
    for (const RunView::Bar& bar : view.bars) {
        if (!eye.shows(bar.at, width, x, y)) continue;
        const float w = std::clamp(1500.0f / std::max(1.0f, eye.depth(bar.at)), 34.0f, 96.0f);
        if (!bar.name.empty()) centred(x, y - 17, kTiny, Face::Narrow, bar.colour, bar.name);
        slate_->fill(x - w / 2 - 1, y - 1, w + 2, 7, 0x000000A0);
        slate_->fill(x - w / 2, y, w * std::clamp(bar.part, 0.0f, 1.0f), 5, bar.name.empty() ? 0xF0402CFF : bar.colour);
    }
    for (const RunView::Number& number : view.numbers) {
        if (!eye.shows(number.at, width, x, y)) continue;
        const float strong = std::min(1.0f, (1.0f - number.age) * 2.5f);
        centred(x, y - 46.0f * number.age, number.size, Face::Narrow, with(number.colour, strong), number.text);
    }
}

// The planet, the clock and how bad it is by now, with all that he has found under it.
void RunScreen::corner(const RunView& view) {
    const Run& run = *view.run;
    constexpr float w = 224.0f;
    const float x = hands_->width - kEdgeX - w;
    float y = 84.0f;
    const Stats now = run.stats();
    const bool shielded = now.shield > 0;
    draw_panel(*slate_, x, y, w, shielded ? 150 : 128, 0.8f);
    slate_->text(x + 14, y + 8, kSmall, Face::Wide, kText, letters_.fit(view.planet, w - 26, kSmall, Face::Wide));
    slate_->text(x + 14, y + 27, kSmall, Face::Narrow, kDim, "Planet " + std::to_string(run.stage));
    right(x + w - 12, y + 26, kSmall, Face::Wide, kBright, clock_text(run.seconds));
    slate_->text(x + 14, y + 46, kSmall, Face::Narrow, kDim, "Enemy level");
    right(x + w - 12, y + 46, kSmall, Face::Narrow, kDim, std::to_string(run.enemy_level()));
    const double coeff = run.coeff();
    const float bar = w - 26;
    slate_->fill(x + 13, y + 67, bar, 7, kBack);
    slate_->fill(x + 13, y + 67, bar * threat_part(coeff), 7, threat_colour(coeff));
    centred(x + w / 2, y + 80, kSmall, Face::Wide, threat_colour(coeff), threat_name(coeff));
    slate_->text(x + 14, y + 103, kSmall, Face::Narrow, kDim, "Your level");
    right(x + w - 12, y + 103, kSmall, Face::Narrow, kDim, std::to_string(run.hero_level));
    if (shielded) {
        slate_->text(x + 14, y + 123, kSmall, Face::Narrow, kDim, "Shield");
        right(x + w - 12, y + 123, kSmall, Face::Narrow, kShieldBlue, count_text(run.shield) + " / " + count_text(static_cast<float>(now.shield)));
    }
    y += shielded ? 158 : 136;
    if (!view.objective.empty()) {
        const float next = words(x + 4, y, w - 8, kPlain, kBright, view.objective, 2);
        y = next;
    }
    if (!view.detail.empty()) y = words(x + 4, y, w - 8, kSmall, view.outside ? kBad : kText, view.detail, 2);
    if (view.charge >= 0) {
        slate_->fill(x + 4, y + 2, w - 8, 9, kBack);
        slate_->fill(x + 5, y + 3, (w - 10) * std::clamp(view.charge, 0.0f, 1.0f), 7, view.outside ? kBad : 0xFF8030FF);
        y += 18;
    }
    items(run, x, y + 6, w, 36, 6, false);
}

void RunScreen::items(const Run& run, float x, float y, float w, float size, int rows, bool tips) {
    const int across = std::max(1, static_cast<int>((w + 4) / (size + 4)));
    int at = 0;
    const GearInfo* pointed = nullptr;
    // The rarest first.
    for (const Tier tier : {Tier::Legendary, Tier::Boss, Tier::Cursed, Tier::Uncommon, Tier::Common})
        for (int i = 0; i < kGears; ++i) {
            const auto one = static_cast<Gear>(i);
            if (info(one).tier != tier || run.count(one) == 0 || at >= across * rows) continue;
            const float left = x + static_cast<float>(at % across) * (size + 4), top = y + static_cast<float>(at / across) * (size + 4);
            ++at;
            slate_->fill(left, top, size, size, kWell);
            slate_->fill(left, top + size - 2, size, 2, tier_colour(tier));
            slate_->icon(left + 1, top + 1, size - 2, size - 4, info(one).icon);
            if (run.count(one) > 1) right(left + size - 2, top + size - 16, kSmall, Face::Narrow, kBright, "x" + std::to_string(run.count(one)));
            if (tips && hot(left, top, size, size)) pointed = &info(one);
        }
    if (at == 0 && tips) slate_->text(x + 4, y + 6, kPlain, Face::Narrow, kDim, "No items yet.");
    if (!pointed) return;
    const float wide = 330, left = std::min(hands_->x + 16, hands_->width - wide - 8), top = std::min(hands_->y + 20, kScreenHigh - 110);
    slate_->fill(left, top, wide, 92, 0x1A0C02F4);
    slate_->fill(left, top, wide, 2, tier_colour(pointed->tier));
    slate_->text(left + 12, top + 9, kPlain, Face::Narrow, tier_colour(pointed->tier), pointed->name);
    const float under = words(left + 12, top + 31, wide - 24, kSmall, kText, pointed->text, 2);
    if (*pointed->more) slate_->text(left + 12, under + 2, kSmall, Face::Narrow, kDim, std::string("Each further one: ") + pointed->more);
}

// His gadget. His health, his bolts and what he holds are the game's own to show.
void RunScreen::foot(const RunView& view, bool pad) {
    const Run& run = *view.run;
    if (run.gadget == Gadget::None) return;
    const float x = kEdgeX, y = kScreenHigh - 74;
    const GadgetInfo& one = info(run.gadget);
    const float wait = run.gadget_wait / std::max(0.1f, one.every * run.stats().cooldown);
    slate_->fill(x, y, 50, 50, kBack);
    slate_->icon(x + 2, y + 2, 46, 46, one.icon, wait > 0 ? 0xFFFFFF60 : kBright);
    if (wait > 0) {
        slate_->fill(x, y + 50 * (1 - std::min(1.0f, wait)), 50, 50 * std::min(1.0f, wait), 0x00000090);
        centred(x + 25, y + 16, 0.9f, Face::Narrow, kBright, std::to_string(static_cast<int>(std::ceil(run.gadget_wait))));
    } else {
        slate_->fill(x, y + 48, 50, 2, kGood);
    }
    if (!pad && !view.gadget_key.empty()) slate_->text(x + 3, y + 2, kSmall, Face::Narrow, kText, view.gadget_key);
}

void RunScreen::bosses(const RunView& view) {
    float y = 128;
    const float w = std::min(460.0f, hands_->width * 0.4f), x = (hands_->width - w) / 2;
    for (const RunView::Boss& boss : view.bosses) {
        centred(hands_->width / 2, y, kPlain, Face::Wide, boss.colour ? boss.colour : kText, boss.name);
        slate_->fill(x - 1, y + 21, w + 2, 11, 0x000000A0);
        slate_->fade(x, y + 22, w * std::clamp(boss.part, 0.0f, 1.0f), 9, 0xFF5A30FF, 0xB0200CFF);
        y += 40;
    }
}

void RunScreen::toasts(const RunView& view) {
    // Over the gadget, and not over the hero.
    float y = kScreenHigh - 82;
    for (std::size_t i = view.toasts.size(); i-- > 0;) {
        const RunView::Toast& toast = view.toasts[i];
        const float strong = std::min({1.0f, toast.age * 5, toast.left * 2});
        const float text = std::max(letters_.measure(toast.name, 0.85f, Face::Narrow), letters_.measure(toast.text, kSmall, Face::Narrow));
        const float w = std::min(text, 440.0f) + (toast.icon.empty() ? 28.0f : 82.0f), x = kEdgeX, h = toast.text.empty() && toast.icon.empty() ? 30.0f : 58.0f;
        y -= h + 6;
        slate_->fill(x, y, w, h, with(0x140900D0, strong));
        slate_->fill(x, y, 3, h, with(toast.colour, strong));
        if (!toast.icon.empty()) slate_->icon(x + 8, y + 3, 52, 52, toast.icon, with(0xFFFFFFFF, strong));
        const float left = x + (toast.icon.empty() ? 14.0f : 68.0f);
        slate_->text(left, y + (toast.text.empty() && !toast.icon.empty() ? 19.0f : 7.0f), 0.85f, Face::Narrow, with(toast.colour, strong), toast.name);
        if (!toast.text.empty()) slate_->text(left, y + 34, kSmall, Face::Narrow, with(kText, strong), letters_.fit(toast.text, 440, kSmall, Face::Narrow));
        if (y < 340) break;
    }
}

// ---- pages -------------------------------------------------------------------------------------------------

void RunScreen::title(const RunView& view) {
    const Run& run = *view.run;
    const float middle = hands_->width / 2, a = std::clamp(view.title, 0.0f, 1.0f);
    slate_->fade(0, 0, hands_->width, kScreenHigh, with(0x1A0C02FF, a), with(0x000000FF, a));
    centred(middle, 236, 0.9f, Face::Wide, with(kDim, a), "Planet " + std::to_string(run.stage) + (run.stage > kPlanetsToWin ? "" : " of " + std::to_string(kPlanetsToWin)));
    centred(middle, 268, 2.0f, Face::Wide, with(kText, a), view.planet);
    float y = 344;
    for (const Twist twist : run.twists) {
        centred(middle, y, 0.9f, Face::Wide, with(0xFF8040FF, a), info(twist).name);
        centred(middle, y + 26, kPlain, Face::Narrow, with(kBright, a), info(twist).text);
        y += 62;
    }
    if (run.twists.empty()) {
        centred(middle, y, kPlain, Face::Narrow, with(kBright, a), run.stage == 1 ? "Find weapons and items, then start the teleporter." : "The enemies are getting stronger.");
        y += 40;
    }
    centred(middle, 560, kPlain, Face::Narrow, with(threat_colour(run.coeff()), a), std::string("Threat: ") + threat_name(run.coeff()));
    if (view.waits) centred(middle, 610, kSmall, Face::Narrow, with(kDim, a), "Scanning the planet...");
}

void RunScreen::choice(const RunView& view, Answer& answer) {
    const auto count = static_cast<float>(view.cards.size());
    slate_->fill(0, 0, hands_->width, kScreenHigh, 0x00000090);
    centred(hands_->width / 2, 128, 1.1f, Face::Wide, kText, view.choice);
    const float gap = 18, w = std::min(250.0f, (hands_->width - 80 - gap * (count - 1)) / count), h = 330, y = 178;
    float x = (hands_->width - w * count - gap * (count - 1)) / 2;
    for (std::size_t i = 0; i < view.cards.size(); ++i, x += w + gap) {
        const Card& card = view.cards[i];
        const bool here = hot(x, y, w, h);
        draw_panel(*slate_, x, y, w, h, here ? 1.2f : 1.0f);
        if (here) slate_->fill(x + 14, y + 14, w - 28, h - 28, 0xDE992228);
        slate_->icon(x + (w - 128) / 2, y + 18, 128, 128, card.icon);
        centred(x + w / 2, y + 152, 0.85f, Face::Narrow, here ? kBright : card.colour, letters_.fit(card.name, w - 20, 0.85f, Face::Narrow));
        centred(x + w / 2, y + 176, kSmall, Face::Narrow, card.colour, card.kind);
        slate_->fill(x + 24, y + 198, w - 48, 1, kThin);
        words(x + 18, y + 208, w - 36, kPlain, kText, card.text, 5);
        centred(x + w / 2, y + h - 24, kSmall, Face::Narrow, kDim, std::to_string(i + 1));
        if (here && hands_->left_down) {
            answer.card = static_cast<int>(i);
            noise_ = Noise::Choose;
        }
    }
    for (std::size_t i = 0; i < hands_->typed.size(); ++i)
        if (const int number = hands_->typed[i] - '1'; number >= 0 && number < static_cast<int>(view.cards.size())) {
            answer.card = number;
            noise_ = Noise::Choose;
        }
    if (view.can_skip && button(hands_->width / 2 - 80, y + h + 22, 160, "Skip")) answer.skip = true;
}

void RunScreen::sheet(const RunView& view, Answer& answer) {
    const Run& run = *view.run;
    const Stats now = run.stats();
    const float w = std::min(980.0f, hands_->width - 40), x = (hands_->width - w) / 2, y = 60, h = 600;
    slate_->fill(0, 0, hands_->width, kScreenHigh, 0x00000080);
    slate_->fill(x + 8, y + 8, w - 16, h - 16, 0x140900C0);
    draw_panel(*slate_, x, y, w, h);
    slate_->text(x + 22, y + 14, 0.95f, Face::Wide, kText, "Roguelike");
    right(x + w - 20, y + 16, kPlain, Face::Narrow, kDim, std::string(difficulty_name(run.setup.difficulty)) + (run.setup.overcharge ? ", overcharge " + std::to_string(run.setup.overcharge) : "") + "   " + info(run.setup.kit).name + "   Seed " + seed_text(run.seed));
    slate_->fill(x + 20, y + 42, w - 40, 1, kThin);
    const float left = x + 22, wide = w * 0.62f, edge = x + w - 22, col = left + wide + 24;
    float at = y + 54;
    slate_->text(left, at, kTitle, Face::Wide, kText, "Items: " + std::to_string(run.items()));
    const float items_at = at + 24;
    at = y + 54;
    const auto line = [&](const char* name, const std::string& value) {
        slate_->text(col, at, kPlain, Face::Narrow, kDim, name);
        right(edge, at, kPlain, Face::Narrow, kBright, value);
        at += kLineHigh;
    };
    slate_->text(col, at, kTitle, Face::Wide, kText, "Stats");
    at += 24;
    line("Level", std::to_string(run.hero_level));
    line("Damage", percent(now.damage));
    line("Critical chance", percent(std::min(1.0f, now.crit)));
    line("Max health", std::to_string(now.health));
    line("Damage taken", percent(now.armour));
    line("Regeneration", std::to_string(static_cast<int>(std::lround(now.regen * now.heals * 10)) / 10) + "." + std::to_string(static_cast<int>(std::lround(now.regen * now.heals * 10)) % 10) + " /s");
    line("Speed", percent(now.speed));
    line("Enemies defeated", std::to_string(run.kills));
    line("Damage dealt", count_text(run.dealt));
    line("Highest hit", count_text(run.best_hit));
    at += 10;
    slate_->text(col, at, kTitle, Face::Wide, kText, "Weapons");
    at += 24;
    if (run.arms.empty()) line("OmniWrench only", "");
    for (const Run::Arm& each : run.arms)
        if (const WeaponInfo* weapon = find_weapon(each.item); weapon && at < y + h - 70) line(weapon->name, each.level >= kWeaponLevels ? "Level " + std::to_string(each.level) + " (max)" : "Level " + std::to_string(each.level));
    const float foot = y + h - 48;
    const bool asked = sure_ > 0;
    if (button(x + 22, foot, 170, asked ? "Confirm?" : "Abandon run", asked)) {
        sure_ = asked ? 0 : kSureFor;
        answer.abandon = asked;
    }
    if (button(x + w - 192, foot, 170, "Back")) answer.close = true;
    // Last, for what it says of one is over all the rest.
    items(run, left, items_at, wide, 60, 7, true);
}

void RunScreen::over(const RunView& view, Answer& answer) {
    const Run& run = *view.run;
    const float strong = std::clamp(view.over_for / 1.2f, 0.0f, 1.0f), w = std::min(760.0f, hands_->width - 40), x = (hands_->width - w) / 2, y = 70, h = 580;
    slate_->fill(0, 0, hands_->width, kScreenHigh, with(0x000000B0, strong));
    if (strong < 1) return;
    draw_panel(*slate_, x, y, w, h);
    centred(hands_->width / 2, y + 22, 1.6f, Face::Wide, view.won ? kGood : kBad, view.won ? "Victory" : "Run over");
    centred(hands_->width / 2, y + 66, kPlain, Face::Narrow, kText, view.ended);
    float at = y + 98;
    const float left = x + 40, edge = x + w / 2 - 24;
    const auto line = [&](float from, float to, const char* name, const std::string& value) {
        slate_->text(from, at, kPlain, Face::Narrow, kDim, name);
        right(to, at, kPlain, Face::Narrow, kBright, value);
    };
    const float second = x + w / 2 + 24, end = x + w - 40;
    const std::pair<const char*, std::string> lines[][2] = {
        {{"Time", clock_text(run.seconds)}, {"Damage dealt", count_text(run.dealt)}},
        {{"Planets", std::to_string(run.stage)}, {"Highest hit", count_text(run.best_hit)}},
        {{"Enemies defeated", std::to_string(run.kills)}, {"Damage taken", count_text(run.taken)}},
        {{"Elites", std::to_string(run.elites)}, {"Critical hits", std::to_string(run.crits)}},
        {{"Bosses", std::to_string(run.bosses)}, {"Bolts collected", count_text(run.earned)}},
        {{"Chests opened", std::to_string(run.chests)}, {"Level", std::to_string(run.hero_level)}},
    };
    for (const auto& pair : lines) {
        line(left, edge, pair[0].first, pair[0].second);
        line(second, end, pair[1].first, pair[1].second);
        at += kLineHigh + 2;
    }
    at += 10;
    slate_->text(left, at, kTitle, Face::Wide, kText, "Items: " + std::to_string(run.items()));
    const float items_at = at + 22;
    at = items_at + 3 * 44 + 6;
    for (const std::string& each : view.unlocked) {
        if (at > y + h - 100) break;
        slate_->text(left, at, kPlain, Face::Narrow, kGood, "Unlocked: " + each);
        at += kLineHigh;
    }
    centred(hands_->width / 2, y + h - 82, kSmall, Face::Narrow, kDim, std::string(difficulty_name(run.setup.difficulty)) + (run.setup.overcharge ? ", overcharge " + std::to_string(run.setup.overcharge) : "") + "   " + info(run.setup.kit).name + "   Seed " + seed_text(run.seed));
    if (button(hands_->width / 2 - 110, y + h - 54, 220, "Continue") || hands_->enter) answer.leave = true;
    items(run, left, items_at, end - left, 40, 3, true);
}

// ---- all of it ---------------------------------------------------------------------------------------------

RunScreen::Answer RunScreen::tick(const Hands& hands, bool pad, const annihilation::Eye& eye, const RunView& view, bool sheet, Slate& slate) {
    Answer answer;
    hands_ = &hands;
    slate_ = &slate;
    zones_.clear();
    button_ = {};
    sure_ = sheet && sure_ > 0 ? sure_ - 1 : 0;
    if (!view.run) return answer;
    if (view.title >= 1.0f) {
        title(view);
        return answer;
    }
    if (view.over) {
        over(view, answer);
        return answer;
    }
    if (view.hurt > 0)
        for (const bool top : {true, false}) slate.fade(0, top ? 0 : kScreenHigh - 150, hands.width, 150, top ? with(0xD0100080, view.hurt) : 0xD0100000, top ? 0xD0100000 : with(0xD0100080, view.hurt));
    const bool page = sheet || !view.choice.empty();
    if (!page) world(eye, view);
    corner(view);
    foot(view, pad);
    if (!page) {
        bosses(view);
        toasts(view);
    }
    if (!page && !view.prompt.empty()) {
        constexpr float size = 0.9f, high = 26, gap = 10, icon = 30;
        const float w = icon + gap + letters_.measure(view.prompt, size, Face::Narrow), x = (hands.width - w) / 2, y = kScreenHigh * 0.76f;
        slate.fill(x - 14, y - 5, w + 28, high + 10, 0x000000A8);
        slate.text(x + icon + gap, y + 2, size, Face::Narrow, view.prompt_can ? 0xFFFFFFFF : kBad, view.prompt);
        button_ = {x, y, high};
    }
    if (!view.choice.empty()) choice(view, answer);
    else if (sheet) this->sheet(view, answer);
    if (view.title > 0) title(view);
    return answer;
}

}  // namespace sandbox::rogue
