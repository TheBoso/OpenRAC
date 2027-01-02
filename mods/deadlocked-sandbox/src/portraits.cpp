#include "portraits.hpp"

#include <algorithm>
#include <cstdlib>
#include <exception>

#include "catalogue.hpp"
#include "field.hpp"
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
    std::vector<std::pair<std::string, Picture>> made;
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
        Picture picture;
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

Picture Portraits::draw(const std::string& of) {
    // A planet is what the fullest part of it is.
    if (of == "lvl" + std::to_string(kFlatMap)) return portrait_of(field_mesh(), kWide, kHigh);
    if (of.rfind("lvl", 0) == 0) {
        const int number = std::atoi(of.c_str() + 3);
        const Mount* game = nullptr;
        if (const Map* const map = find_map(number, game)) {
            Scenery theirs(game->folder, {});
            const auto& areas = theirs.areas(map->own_level);
            return areas.empty() ? Picture{} : theirs.portrait(areas.front().key, kWide, kHigh);
        }
        const auto& areas = scenery_.areas(number);
        return areas.empty() ? Picture{} : scenery_.portrait(areas.front().key, kWide, kHigh);
    }
    int oclass = 0, level = 0;
    if (of.rfind("arm", 0) == 0) {
        oclass = std::atoi(of.c_str() + 3);
        const std::vector<int> levels = levels_with(oclass);
        level = levels.empty() ? 1 : levels.front();
    } else if (const auto toy = toy_of(of)) {
        if (toy->scenery()) return scenery_.portrait({toy->level, toy->sort, toy->oclass}, kWide, kHigh);
        oclass = toy->oclass;
        level = toy->level;
    }
    const Mount* game = nullptr;
    if (const Mounted* const known = find_mounted(oclass, game)) return mounted_portrait(game->folder, known->own, known->own_level, kWide, kHigh);
    return oclass ? figure_portrait(levels_, oclass, level, kWide, kHigh) : Picture{};
}

}  // namespace sandbox
