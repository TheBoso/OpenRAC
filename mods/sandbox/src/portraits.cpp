#include "portraits.hpp"

#include <algorithm>
#include <cstdlib>
#include <exception>

#include "catalogue.hpp"
#include "figure.hpp"
#include "scenery.hpp"
#include "shelf.hpp"
#include "toy.hpp"

namespace sandbox {
namespace {

constexpr int kWide = 208, kHigh = 168;
constexpr std::size_t kMost = 180;        // of the pictures OpenRAC keeps for a mod
constexpr int kEach = 2;                  // a tick, for the game goes on meanwhile

}  // namespace

Portraits::Portraits(openrac::Mod& mod, std::filesystem::path levels, std::filesystem::path own) : mod_(mod), levels_(levels), scenery_(std::move(levels), std::move(own)) {
    thread_ = std::thread([this] { work(); });
}

Portraits::~Portraits() {
    {
        const std::lock_guard<std::mutex> hold(lock_);
        over_ = true;
    }
    more_.notify_one();
    thread_.join();
}

void Portraits::prepare(const Slate& slate) {
    ++ticks_;
    std::vector<std::string> wanted;
    for (const Slate::Mark& mark : slate.marks()) {
        if (mark.what != Slate::What::Icon) continue;
        const auto known = known_.find(mark.text);
        if (known != known_.end()) known->second.used = ticks_;
        else if (std::find(wanted.begin(), wanted.end(), mark.text) == wanted.end()) wanted.push_back(mark.text);
    }
    std::vector<std::pair<std::string, annihilation::Picture>> made;
    {
        const std::lock_guard<std::mutex> hold(lock_);
        wanted.erase(std::remove_if(wanted.begin(), wanted.end(), [this](const std::string& each) { return each == busy_ || std::any_of(made_.begin(), made_.end(), [&](const auto& one) { return one.first == each; }); }),
                     wanted.end());
        std::reverse(wanted.begin(), wanted.end());
        wanted_ = std::move(wanted);
        const auto count = static_cast<std::ptrdiff_t>(std::min<std::size_t>(kEach, made_.size()));
        made.assign(std::make_move_iterator(made_.begin()), std::make_move_iterator(made_.begin() + count));
        made_.erase(made_.begin(), made_.begin() + count);
        // What is seen is not made twice.
        for (const std::string& each : wanted_) ahead_.erase(std::remove(ahead_.begin(), ahead_.end(), each), ahead_.end());
        if (wanted_.empty() && made.empty()) return;
    }
    more_.notify_one();
    for (auto& [of, picture] : made) {
        while (known_.size() >= kMost) {
            const auto oldest = std::min_element(known_.begin(), known_.end(), [](const auto& a, const auto& b) { return a.second.used < b.second.used; });
            if (oldest->second.used == ticks_) break;
            if (oldest->second.image) mod_.overlay_image_destroy(oldest->second.image);
            known_.erase(oldest);
        }
        known_[of] = {picture ? mod_.overlay_image_create(picture.width, picture.height, picture.rgba.data()) : 0, ticks_};
    }
}

void Portraits::ahead(std::vector<std::string> list) {
    list.erase(std::remove_if(list.begin(), list.end(), [this](const std::string& each) { return known_.count(each) != 0; }), list.end());
    std::reverse(list.begin(), list.end());
    {
        const std::lock_guard<std::mutex> hold(lock_);
        ahead_ = std::move(list);
    }
    more_.notify_one();
}

int Portraits::image(const std::string& of) const {
    const auto known = known_.find(of);
    return known == known_.end() ? 0 : known->second.image;
}

void Portraits::work() {
    std::unique_lock<std::mutex> hold(lock_);
    while (true) {
        more_.wait(hold, [this] { return over_ || !wanted_.empty() || !ahead_.empty(); });
        if (over_) return;
        std::vector<std::string>& from = wanted_.empty() ? ahead_ : wanted_;
        busy_ = std::move(from.back());
        from.pop_back();
        const std::string of = busy_;
        hold.unlock();
        annihilation::Picture picture;
        try {
            picture = draw(of);
        } catch (const std::exception&) {
            // It has no picture then.
        }
        hold.lock();
        made_.emplace_back(of, std::move(picture));
        busy_.clear();
    }
}

annihilation::Picture Portraits::draw(const std::string& of) {
    // A planet is what the fullest part of it is.
    if (of.rfind("lvl", 0) == 0) {
        const auto& areas = scenery_.areas(std::atoi(of.c_str() + 3));
        return areas.empty() ? annihilation::Picture{} : scenery_.portrait(areas.front().key, kWide, kHigh);
    }
    // Who the player can be: Ratchet is in every level, and the others are in one.
    if (of.rfind("her", 0) == 0) {
        constexpr int classes[kHeroes] = {0, 87, 637}, levels[kHeroes] = {1, 23, 23};
        const int body = std::atoi(of.c_str() + 3);
        return body >= 0 && body < kHeroes ? figure_portrait(levels_, classes[body], levels[body], kWide, kHigh) : annihilation::Picture{};
    }
    int oclass = 0, level = 0, palette = 0;
    if (of.rfind("arm", 0) == 0) {
        oclass = std::atoi(of.c_str() + 3);
        const std::vector<int> levels = annihilation::levels_with(oclass);
        level = levels.empty() ? 1 : levels.front();
    } else if (const auto toy = toy_of(of)) {
        if (!toy->lives && toy->piece.kind == PieceKind::Scenery) return scenery_.portrait(annihilation::scenery_of(toy->piece), kWide, kHigh);
        oclass = toy->lives ? toy->look ? toy->look : toy->oclass : annihilation::piece_class(toy->piece);
        if (annihilation::is_online(toy->oclass)) {
            oclass = toy->oclass;
            palette = std::max(0, toy->look - 1);   // its team
        }
        level = toy->lives ? annihilation::look_level(oclass, toy->level) : annihilation::piece_level(toy->piece);
    }
    return oclass ? figure_portrait(levels_, oclass, level, kWide, kHigh, palette) : annihilation::Picture{};
}

}  // namespace sandbox
