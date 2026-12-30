#include "roguerun.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <ctime>
#include <openrac/games/rac3.hpp>
#include <random>

#include "arena_memory.hpp"
#include "catalogue.hpp"
#include "online.hpp"
#include "shared.hpp"

namespace sandbox {
namespace {

using namespace rogue;
using openrac::gaddr;

constexpr float kTicks = 60.0f;                  // a second
constexpr gaddr kHeroMoby = 0x001A71A0, kHeroState = 0x001A71A4, kHeroHealth = 0x001A7430, kHerosMost = 0x00142668;
constexpr gaddr kWalkSpeed = 0x001DBE18;         // Veldin's hero_walk_speed_factor
constexpr int kFalls = 121;                      // his state on the way out of the level
constexpr std::uint32_t kHerosHit = 0x10000;     // of a hit's kinds
constexpr std::uint32_t kEnemysHit = 1;
constexpr int kLastHitEach = 15, kLastHitWaits = 5 * 60;

constexpr int kHudStays = 60;
constexpr std::uint32_t kMostText = 0x90006, kMostTextSize = 16;  // of the health bar: "/100"
constexpr gaddr kHeroXp = 0x00142694, kXpFrom = 0x001A7498, kXpTo = 0x001A7494;  // in parts of 32, and between which two it is
constexpr int kSettles = 40;                     // ticks until the level has put its own in
constexpr int kTravelsMost = 1800;                // ticks the game may go on refusing to travel
constexpr int kScripted = 100, kWaitsMost = 900;  // the hero's states from here on are a scene's; ticks to wait for one to be over
constexpr std::size_t kStartsMost = 30, kPlacesWell = 450, kPlacesLeast = 90;
constexpr float kFarWell = 70.0f;
constexpr int kStepsEach = 2;                    // of the survey, a tick
constexpr float kUseFrom = 3.6f;
constexpr float kNear = 13.0f, kFar = 30.0f;     // from him, where they come
constexpr float kCloser = 9.0f, kCloseBy = 20.0f; // and come again who were astray
constexpr float kAstray = 23.0f;                 // from here on most of them neither see him nor reach him
constexpr int kAstrayFor = 7 * 60;
constexpr float kLeft = 95.0f;                   // and are taken away again
constexpr int kNextEach = 6, kTriesMost = 24;
constexpr int kHitAgain = 8;                     // ticks: a hit of the same moby before that is not one
// What they fire at the ground: a boss every so often, and others only once they have not hit him for a time.
constexpr int kBarrage = 330, kBarrageAngry = 230, kPatience = 6 * 60, kLobEach = 260, kAfterShell = 22;
constexpr std::ptrdiff_t kLobsAtOnce = 3;
constexpr std::size_t kShellsMost = 40;
constexpr float kLobs = 34.0f;
constexpr float kAllyHealth = 90.0f;
constexpr int kRanger = 0x1A92, kRangerLevel = 4;
constexpr int kBeaconFor = 30 * 60;
constexpr std::uint32_t kWhite = 0xFFFFFFFF, kGold = 0xFFD040FF, kGreen = 0x7CE86CFF, kOrange = 0xFF9040FF, kBlue = 0x70C0FFFF, kPoison = 0xB4E040FF, kRed = 0xFF5040FF;

// Whose shot each class is, from what they have hit with.
constexpr std::pair<int, int> kShots[] = {{0x47, kWrench}, {0x1863, 39}, {0x18BE, 47}, {0x1843, 127}, {0x1858, 119}, {0x1E05, 55}, {0x0CF7, 111}, {0x1867, 79}, {0x1894, 63},
                                          {0x186B, 95}, {0x1873, 151}, {0x0A9B, 16}, {0x05C9, 17}, {0x0E64, 19}, {0x0ECE, 19}, {0x1366, 21}, {0x184E, 71}};

// For what has its own row of chances (Run::dice): the planet, its deck and its sites have the first.
enum Purpose { kStartDice = 4, kPlaceDice, kSendDice, kLootDice, kBossDice, kArmDice, kChanceDice };

float flat(const Vec& a, const Vec& b) { return std::hypot(a.x - b.x, a.y - b.y); }

std::string now_text(const char* format) {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char text[32] = "";
    std::strftime(text, sizeof text, format, &local);
    return text;
}

std::uint64_t new_seed(const Setup& setup) {
    if (setup.seeded == Setup::Seed::Fixed) return setup.seed % kSeeds;
    if (setup.seeded == Setup::Seed::Daily) return Dice(static_cast<std::uint64_t>(std::stoi(now_text("%Y%m%d"))), 99).next() % kSeeds;
    std::random_device any;
    return (static_cast<std::uint64_t>(any()) << 32 | any()) % kSeeds;
}

}  // namespace

RogueRun::RogueRun(openrac::Mod& mod, Toybox& box, Armoury& armoury, const Folder& folder) : mod_(mod), box_(box), armoury_(armoury), folder_(folder), loadout_(mod), profile_(folder.rogue()) {
    for (const auto& [oclass, item] : kShots) shots_[oclass] = item;
    box_.blows().on_hero_hurt([this](int native) { return hurt(native); });
    mod_.on_moby_hit([](void* self, const openrac_hit* hit) { return static_cast<RogueRun*>(self)->hit(*hit); }, this);
    // An enemy's bolts and experience are the run's, and so are the weapons' levels.
    mod_.hook<openrac::rac3::Moby_RecordDeath>([this](auto original, std::uint32_t moby, std::int32_t a, std::int32_t b) {
        if (!on()) original(moby, a, b);
    });
    mod_.hook<openrac::rac3::Weapon_LevelUp>([this](auto original, std::int32_t item) {
        if (!on()) original(item);
    });
    mod_.hook<openrac::rac3::Weapon_TakeAmmo>([this](auto original, std::int32_t item, std::int32_t rounds) {
        if (on() && run_ && run_->stats().spare > 0 && run_->lucky(run_->stats().spare, chance_)) return 1;
        return original(item, rounds);
    });
    mod_.hook<openrac::rac3::Level_GiveItems>([this](auto original) {
        original();
        if (on() && phase_ != Phase::Returning) give_arms();
    });
    // The hero does not get up again while the player reads how it went.
    mod_.hook<openrac::rac3::Hero_DeathDone>([this](auto original) {
        if (on() && phase_ != Phase::Returning) kept_out_ = true;
        else original();
    });
}

void RogueRun::set_setup(const Setup& setup) {
    profile_.setup = setup;
    save();
}

void RogueRun::save() {
    try {
        folder_.set_rogue(profile_);
    } catch (const std::exception& wrong) {
        mod_.warn(std::string("roguelike.json: ") + wrong.what());
    }
}

// ---- coming and going --------------------------------------------------------------------------------------

std::string RogueRun::start(int level) {
    if (on()) return "A run is already in progress.";
    if (armoury_.all().empty()) return "Roguelike Mode cannot start here.";
    known_.clear();
    for (const Planet& each : planets()) known_.push_back(each.level);
    home_ = level;
    run_.emplace(profile_.setup, new_seed(profile_.setup), profile_);
    run_->next_planet(known_);
    // The player's own game is not to be saved over with what he has in here.
    mod_.card_filter(OPENRAC_CARD_DISCARD);
    loadout_.keep();
    loadout_.strip();
    loadout_.skip_scenes();
    unlocked_.clear();
    ended_.clear();
    toasts_.clear();
    won_asked_ = false;
    health_ = most_health();
    dying_ = dead_ = kept_out_ = false;
    Dice own = run_->dice(kArmDice);
    if (const int first = run_->first_weapon(own)) run_->arm(first, 1);
    go(run_->level);
    return "";
}

void RogueRun::go(int level) {
    clear_things();
    if (phase_ != Phase::Returning) phase_ = Phase::Departing;
    phase_ticks_ = 0;
    goal_ = level;
    planet_ = annihilation::level_name(level);
    title_ = 1;
    mod_.play_travel(level);
}

void RogueRun::clear_things() {
    units_.clear();
    coming_.clear();
    stands_.clear();
    choices_.clear();
    later_.clear();
    shells_.clear();
    seen_.clear();
    to_place_.clear();
    starts_.clear();
    safe_.clear();
    running_ = false;
}

void RogueRun::arrive(int level) {
    if (!on()) return;
    if (phase_ == Phase::Returning) {
        if (level != home_) {
            const auto& levels = annihilation::campaign_levels();
            if (std::find(levels.begin(), levels.end(), level) == levels.end()) return drop("");
            return go(home_);
        }
        loadout_.give_back(level);
        return drop("");
    }
    const auto& levels = annihilation::campaign_levels();
    if (std::find(levels.begin(), levels.end(), level) == levels.end()) return drop("Left the game");
    if (over()) return;
    if (level != run_->level) return go(run_->level);
    begin_planet();
}

// All over at once: the level is another game's by now, or his own things are back.
void RogueRun::drop(const std::string& ended) {
    if (!ended.empty() && run_ && !over()) {
        finish(*run_, now_text("%Y-%m-%d %H:%M"), ended, profile_);
        save();
    }
    clear_things();
    loadout_.forget();
    mod_.card_filter(OPENRAC_CARD_PASS);
    run_.reset();
    view_ = {};
    phase_ = Phase::Off;
}

void RogueRun::end(const std::string& ended) {
    if (over()) return;
    look_at_challenges(false);
    finish(*run_, now_text("%Y-%m-%d %H:%M"), ended, profile_);
    save();
    ended_ = ended;
    choices_.clear();
    phase_ = Phase::Over;
    phase_ticks_ = 0;
}

void RogueRun::abandon() {
    if (on() && !over() && phase_ != Phase::Returning) end("Abandoned on " + planet_);
}

void RogueRun::leave() {
    if (!over()) return;
    phase_ = Phase::Returning;
    phase_ticks_ = 0;
    loadout_.give_back(-1);
    go(home_);
}

void RogueRun::pause(int phase) {
    if (!on()) return;
    // Back at the title, from where a game is loaded anew.
    if (phase == OPENRAC_PLAY_FRONT_END) return drop(phase_ == Phase::Returning || over() ? "" : "Left the game");
    if (phase_ == Phase::Surveying && phase_ticks_ <= kSettles) phase_ticks_ = 0;
    show();
}

// ---- a planet ----------------------------------------------------------------------------------------------

void RogueRun::begin_planet() {
    clear_things();
    phase_ = Phase::Surveying;
    phase_ticks_ = waited_ = 0;
    title_ = 1;
    planet_ = annihilation::level_name(run_->level);
    chance_ = run_->dice(kChanceDice);
    send_ = run_->dice(kSendDice);
    loot_ = run_->dice(kLootDice);
    survey_ = best_ = {};
    next_start_ = 0;
    mountains_ = bosses_left_ = rewards_ = 0;
    charge_ = 0;
    untouched_ = true;
    dying_ = dead_ = kept_out_ = false;
    frozen_for_ = slowed_ = burns_ = medkit_ = 0;
    uplink_ = orbital_ = autoload_ = 0;
    walks_ = mod_.memory().read<float>(mod_.relocate_level(1, kWalkSpeed));
    give_arms();
}

// The weapons of the run and no others, whatever the level has given him.
void RogueRun::give_arms() {
    if (!run_) return;
    std::vector<int> own;
    for (const Run::Arm& each : run_->arms) own.push_back(each.item);
    loadout_.take_gadgets(own);
}

void RogueRun::survey() {
    if (phase_ticks_ < kSettles) return;
    const auto from = hero();
    if (!from) return;
    if (phase_ticks_ == kSettles) {
        starts_ = box_.placed();
        box_.clear_level();
        // Where the level begins, and where it has somebody: any of them will do, so that no two runs of a planet need begin at the same place.
        Dice own = run_->dice(kStartDice);
        for (std::size_t i = starts_.size(); i > 1; --i) std::swap(starts_[i - 1], starts_[static_cast<std::size_t>(own.below(static_cast<int>(i)))]);
        if (starts_.size() > kStartsMost) starts_.resize(kStartsMost);
        // Its own beginning is sure to lead somewhere.
        starts_.push_back({from->position[0], from->position[1], from->position[2]});
    }
    if (!running_ && !try_start()) return;
    const auto floor = [this](const Vec& at, float up, float down) { return box_.foothold(at, up, down); };
    const auto clear = [this](const Vec& a, const Vec& b) { return box_.clear_between(a, b); };
    for (int i = 0; i < kStepsEach && running_; ++i) running_ = survey_.tick(floor, clear);
    if (running_) return;
    const auto worth = [](const Survey& one) { return std::min(1.0f, static_cast<float>(one.places().size()) / kPlacesWell) + std::min(1.0f, one.farthest() / kFarWell); };
    if (best_.places().empty() || worth(survey_) > worth(best_)) {
        best_ = survey_;
        best_start_ = start_;
    }
    if (worth(best_) >= 2.0f) settle_in();
}

// The next of the places to begin at. False when there is none this tick.
bool RogueRun::try_start() {
    while (next_start_ < starts_.size()) {
        const auto at = box_.foothold(starts_[next_start_++], 2.0f, 8.0f);
        if (!at || !box_.room_at(*at, 0.8f)) continue;
        // One it has been to already is as good as that one was.
        if (std::any_of(best_.places().begin(), best_.places().end(), [&at](const Survey::Place& each) { return length(each.at - *at) < 3.0f; })) continue;
        start_ = *at;
        survey_.start(start_, [this](const Vec& from, float up, float down) { return box_.foothold(from, up, down); });
        return running_ = true;
    }
    if (best_.places().size() >= kPlacesLeast) {
        settle_in();
        return false;
    }
    // Nothing to be done here: another planet, as if this had not been.
    mod_.warn(planet_ + " has no room for a run (" + std::to_string(best_.places().size()) + " places from " + std::to_string(starts_.size()) + " starts): another planet instead");
    known_.erase(std::remove(known_.begin(), known_.end(), run_->level), known_.end());
    if (known_.empty()) {
        end("There was no planet to go to");
        return false;
    }
    --run_->stage;
    run_->been.pop_back();
    run_->next_planet(known_);
    go(run_->level);
    return false;
}

void RogueRun::settle_in() {
    survey_ = std::move(best_);
    best_ = {};
    start_ = best_start_;
    running_ = false;
    middle_ = {};
    for (const Survey::Place& each : survey_.places()) middle_ = middle_ + each.at;
    middle_ = middle_ * (1.0f / static_cast<float>(survey_.places().size()));
    // Somewhere there with room for him, and for the camera behind him: without that it sees nothing.
    float yaw = std::atan2(middle_.y - start_.y, middle_.x - start_.x);
    for (const Survey::Place& each : survey_.places()) {
        if (each.way > 30.0f) break;
        const Vec& at = each.at;
        if (each.open < 4 || !box_.room_at(at, 1.2f)) continue;
        const float ahead = std::atan2(middle_.y - at.y, middle_.x - at.x);
        int turn = 0;
        const auto seen = [&](float way) { return box_.clear_between(at + Vec{0, 0, 1.6f}, at + Vec{-std::cos(way) * 5.2f, -std::sin(way) * 5.2f, 2.0f}); };
        while (turn < 8 && !seen(ahead + static_cast<float>(turn) * 0.7854f)) ++turn;
        if (turn == 8) continue;
        start_ = at;
        yaw = ahead + static_cast<float>(turn) * 0.7854f;
        break;
    }
    box_.place_hero(start_, yaw);
    safe_ = {start_};
    to_place_ = run_->sites();
    // The way out first: it needs the most room.
    to_place_.insert(to_place_.begin(), Site::Teleporter);
    loot_ = run_->dice(kPlaceDice);
    mod_.debug(planet_ + ": " + std::to_string(survey_.places().size()) + " places, " + std::to_string(static_cast<int>(survey_.farthest())) + " m, " + std::to_string(next_start_) + " starts");
}

void RogueRun::place_next() {
    const Site site = to_place_.front();
    to_place_.erase(to_place_.begin());
    const bool out = site == Site::Teleporter;
    const bool first = site == Site::WeaponCrate && std::none_of(stands_.begin(), stands_.end(), [](const Stand& each) { return each.site == Site::WeaponCrate; });
    std::vector<Vec> others{start_};
    for (const Stand& each : stands_) others.push_back(each.at);
    const float round = out ? 2.2f : 1.3f;
    const auto room = [this, round](const Vec& at) { return box_.room_at(at, round); };
    const float least = out ? 0.6f : first ? 0.03f : 0.06f, most = out ? 1.0f : first ? 0.3f : 1.0f;
    auto at = survey_.pick(loot_, least, most, first ? 6.0f : 11.0f, others, room);
    if (!at && out) at = survey_.places().back().at;
    if (at) {
        Stand one;
        one.site = site;
        one.at = *at;
        one.price = run_->stage == 1 && first ? 0 : run_->price(site);
        const SiteInfo& how = info(site);
        if (const auto toy = toy_of(how.code)) {
            Stood stood;
            stood.toy = *toy;
            stood.at = one.at;
            stood.yaw = loot_.between(0, 6.283f);
            stood.how.scale = how.scale;
            one.thing = box_.summon(stood, false);
            for (const int slot : box_.bodies(one.thing)) mod_.moby_material(annihilation::moby_in(mod_, slot), OPENRAC_MOBY_MATERIAL_ENERGY_AT(3), how.colour >> 8);
        }
        one.there = one.thing >= 0;
        stands_.push_back(one);
    }
    if (!to_place_.empty()) return;
    loot_ = run_->dice(kLootDice);
    // He is ready: off with the title.
    phase_ = Phase::Exploring;
    phase_ticks_ = 0;
    director_.begin(*run_);
    health_ = most_health();
    show_health();
    for (const Run::Arm& each : run_->arms) arm(each.item, each.level);
    refill(1);
    const int allies = run_->count(Gear::Uplink) + (run_->setup.kit == Kit::Commander ? 2 : 0);
    for (int i = 0; i < allies; ++i) call_ally(0);
}

void RogueRun::next_planet() {
    run_->next_planet(known_);
    if (run_->setup.kit == Kit::Gambler && !run_->arms.empty()) {
        Dice own = run_->dice(kArmDice);
        const int level = run_->arms[0].level;
        const int next = run_->first_weapon(own);
        run_->arms.erase(run_->arms.begin());
        run_->arm(next, std::max(level, 1 + run_->stage / 2));
    }
    loadout_.skip_scenes();
    noise_ = Noise::Choose;
    go(run_->level);
}

// ---- the player --------------------------------------------------------------------------------------------

std::optional<openrac_pose> RogueRun::hero() const {
    openrac_pose pose{};
    pose.size = sizeof pose;
    return mod_.hero_pose(pose) ? std::optional<openrac_pose>(pose) : std::nullopt;
}

int RogueRun::hero_slot() const { return static_cast<int>((mod_.memory().read<gaddr>(kHeroMoby) - annihilation::moby_in(mod_, 0)) / annihilation::kMobySize); }
float RogueRun::most_health() const { return static_cast<float>(run_->stats().health); }

void RogueRun::heal(float amount, bool says) {
    if (amount <= 0 || dying_) return;
    const float before = health_;
    health_ = std::min(most_health(), health_ + amount);
    if (says && health_ - before >= 1)
        if (const auto at = hero()) say({at->position[0], at->position[1], at->position[2] + 2.0f}, "+" + std::to_string(static_cast<int>(std::lround(health_ - before))), kGreen);
}

// The game has its own number for it, which its dangers and its nanotech change.
void RogueRun::show_health() {
    const auto& memory = mod_.memory();
    shown_ = std::max(1, static_cast<int>(std::ceil(health_)));
    memory.write<std::int32_t>(kHeroHealth, shown_);
    memory.write<std::int32_t>(kHerosMost, run_->stats().health);
    // The game puts its health bar and its bolts away after a while. In a run they stay.
    for (const auto which : {annihilation::Shared::HealthShow, annihilation::Shared::BoltsShow})
        if (const auto keep = annihilation::shared<void (*)(int)>(mod_, which)) keep(kHudStays);
    // Of the most he can have the bar has room for two digits, as it comes. It shows the run's own text instead.
    if (const auto text = annihilation::shared<int (*)(std::uint32_t, gaddr)>(mod_, annihilation::Shared::SetText); text && mod_.has_guest_block()) {
        const gaddr at = mod_.guest_block("rogue-health", kMostTextSize);
        const std::string most = "/" + std::to_string(run_->stats().health);
        std::memcpy(memory.pointer(at), most.c_str(), std::min<std::size_t>(most.size() + 1, kMostTextSize));
        text(kMostText, at);
    }
    // His experience is the run's, on the bar that has the game's.
    const auto from = memory.read<std::int32_t>(kXpFrom), to = memory.read<std::int32_t>(kXpTo);
    if (to > from) memory.write<std::int32_t>(kHeroXp, static_cast<std::int32_t>((from + (to - from) * std::clamp(run_->hero_xp / run_->xp_wanted(), 0.0, 0.99)) * 32));
}

// Asked as the game is about to take some of it. What an enemy's hit takes is known from the hit.
bool RogueRun::hurt(int native) {
    if (!on() || !run_ || phase_ == Phase::Returning) return false;
    if (over() || dead_) return !dying_ && !dead_;
    if (unhurt() || busy()) return true;
    if (ticks_ - blow_.tick <= 2) {
        blow_.tick = -1000;
        take(blow_.amount, unit(blow_.id));
    } else {
        take(run_->stats().health * 0.08f * static_cast<float>(std::clamp(native, 1, 4)), nullptr);
    }
    return !dying_;
}

void RogueRun::take(float amount, const Unit* by) {
    if (dying_ || amount <= 0) return;
    const Vec at = [this] {
        const auto pose = hero();
        return pose ? Vec{pose->position[0], pose->position[1], pose->position[2] + 2.0f} : Vec{};
    }();
    if (by) untouched_ = false;
    const float shield = run_->shield;
    const float left = run_->hurt(amount, chance_);
    if (left <= 0 && run_->shield == shield) return say(at, "Blocked", kBlue);
    health_ -= left;
    red_ = std::min(1.0f, red_ + 0.35f + left / most_health());
    if (medkit_ == 0 && run_->count(Gear::Medkit)) medkit_ = 120;
    if (const int greed = run_->count(Gear::Greed)) spend(static_cast<int>(static_cast<float>(loadout_.bolts()) * std::min(0.5f, 0.1f * static_cast<float>(greed))));
    if (const int spikes = run_->count(Gear::Spikes); spikes && by) burst(at - Vec{0, 0, 1}, run_->base_damage() * static_cast<float>(spikes), 10.0f, 0.4f, -1);
    if (by) {
        if (by->elite == Elite::Blazing || by->elite == Elite::Omega) {
            burns_ = 180;
            burn_ = amount * 0.35f / 180.0f;
        }
        if (by->elite == Elite::Frozen || by->elite == Elite::Omega) slowed_ = 120;
    }
    if (health_ > 0 && health_ < most_health() * 0.25f && run_->count(Gear::Emergency)) {
        run_->add(Gear::Emergency, -1);
        heal(most_health() * 0.6f, true);
        tell(info(Gear::Emergency).icon, info(Gear::Emergency).name, "Used up.", tier_colour(Tier::Uncommon));
    }
    if (health_ > 0) return;
    if (run_->count(Gear::Backup)) {
        run_->add(Gear::Backup, -1);
        health_ = most_health();
        safe_for_ = 180;
        burst(at - Vec{0, 0, 1}, run_->base_damage() * 10, 12.0f, 2.0f, -1);
        tell(info(Gear::Backup).icon, info(Gear::Backup).name, "Restored to full health. Used up.", tier_colour(Tier::Legendary));
        return;
    }
    health_ = 0;
    dying_ = true;
    dying_for_ = 0;
    killer_ = by ? by->foe.name : "";
    if (by && by->elite != Elite::None) killer_ = std::string(info(by->elite).name) + " " + killer_;
    // Any hit is his last now.
    mod_.memory().write<std::int32_t>(kHeroHealth, 1);
}

void RogueRun::keep_safe(const Vec& at) {
    if (ticks_ % 20 != 0) return;
    const auto floor = box_.foothold(at, 0.8f, 0.8f);
    if (!floor || !box_.room_at(*floor, 0.9f) || (!safe_.empty() && length(safe_.back() - *floor) < 2.5f)) return;
    safe_.push_back(*floor);
    if (safe_.size() > 4) safe_.erase(safe_.begin());
}

// Out of the level: that is not the end of a run.
void RogueRun::fall_back() {
    const Vec to = safe_.empty() ? start_ : safe_.front();
    box_.place_hero(to, std::atan2(middle_.y - to.y, middle_.x - to.x));
    safe_ = {to};
    if (safe_for_ == 0) {
        health_ = std::max(1.0f, health_ - most_health() * 0.2f);
        red_ = 1;
    }
    safe_for_ = std::max(safe_for_, 90);
    show_health();
}

void RogueRun::refill(float part, int only) {
    for (const Run::Arm& each : run_->arms) {
        const Arm* const arm = armoury_.find(each.item);
        if (!arm || !armoury_.has(*arm) || (only && each.item != only)) continue;
        const int most = armoury_.most_ammo(*arm), now = armoury_.ammo(*arm);
        if (most == 0 || now >= most) continue;
        float& owed = owed_[each.item];
        owed += part * static_cast<float>(most);
        const int whole = static_cast<int>(owed);
        owed -= static_cast<float>(whole);
        if (whole > 0) armoury_.set_ammo(*arm, std::min(most, now + whole));
    }
}

void RogueRun::arm(int item, int level) {
    const Arm* const one = armoury_.find(item);
    if (!one) return;
    run_->arm(item, level);
    armoury_.set_level(*one, run_->arm_level(item));
    armoury_.give(*one);
}

void RogueRun::gain(Gear gear) {
    const float before = most_health();
    const GearInfo& what = info(gear);
    const bool fresh = profile_.found.insert(what.id).second;
    run_->add(gear);
    health_ = std::clamp(health_ + std::max(0.0f, most_health() - before), 1.0f, most_health());
    tell(what.icon, what.name + (run_->count(gear) > 1 ? " x" + std::to_string(run_->count(gear)) : std::string()) + (fresh ? "  (new)" : ""), what.text, tier_colour(what.tier), 5.5f);
    if (gear == Gear::Uplink) call_ally(0);
    noise_ = Noise::Choose;
}

void RogueRun::spend(int bolts) { loadout_.set_bolts(std::max(0, loadout_.bolts() - std::max(0, bolts))); }

// ---- those who fight ---------------------------------------------------------------------------------------

RogueRun::Unit* RogueRun::unit(int id) {
    const auto at = std::find_if(units_.begin(), units_.end(), [id](const Unit& each) { return each.id == id; });
    return id < 0 || at == units_.end() ? nullptr : &*at;
}

int RogueRun::alive() const {
    return static_cast<int>(std::count_if(units_.begin(), units_.end(), [](const Unit& each) { return !each.ally && !each.dead; }) +
                            std::count_if(coming_.begin(), coming_.end(), [](const Coming& each) { return !each.ally; }));
}

// By the class of what hit, or else what is in his hand: that is learnt, for a shot may still be on its way when he has
// another.
int RogueRun::item_of(const openrac_hit& hit) {
    const int held = armoury_.held();
    if (hit.attacker < 0) return held;
    const int oclass = mod_.memory().read<std::uint16_t>(annihilation::moby_in(mod_, hit.attacker) + annihilation::level7::kClass);
    if (const auto known = shots_.find(oclass); known != shots_.end()) return known->second;
    if (run_->arm_level(held)) shots_[oclass] = held;
    return held;
}

void RogueRun::post(const openrac_hit& from, Unit& to, float damage) {
    openrac_hit hit = from;
    hit.damage = damage;
    box_.feel_next(to.id);
    mod_.moby_hit(hit);
}

// The game is about to hurt somebody. 1: that hit is not to be, for what comes of it here has taken its place.
int RogueRun::hit(const openrac_hit& hit) {
    if (!on() || !run_ || busy() || (hit.attacker < 0 && hit.damage > 1000)) return 0;
    Unit* const by = hit.attacker < 0 ? nullptr : unit(box_.whose(hit.attacker));
    if (hit.victim == hero_slot()) {
        if (!by) return (hit.mask & kHerosHit) ? 1 : 0;
        if (by->ally) return 1;
        by->hit = ticks_;
        blow_ = {ticks_, run_->damage_of(by->foe, by->elite), by->id};
        return 0;
    }
    Unit* const to = unit(box_.whose(hit.victim));
    if (!to || !to->ready) return to ? 1 : 0;
    if (to->dead) return 0;
    // Of the same one that has just hit: a fire, or a blast that goes on.
    if (hit.attacker == to->by && ticks_ - to->by_tick < kHitAgain) return 1;
    if (by) {
        if (by->ally == to->ally) return 1;
        by->hit = ticks_;
        if (by->ally) to->hurt = ticks_;
        else by->hurt = std::max(by->hurt, ticks_ - 600);
        to->by = hit.attacker;
        to->by_tick = ticks_;
        post(hit, *to, by->ally ? run_->base_damage() * 0.6f : run_->damage_of(by->foe, by->elite));
        return 1;
    }
    if (to->ally) return 1;
    const int item = item_of(hit);
    const WeaponInfo* const weapon = find_weapon(item);
    const int level = std::max(1, run_->arm_level(item));
    float damage = weapon ? weapon->damage * weapon_growth(level) : kWrenchDamage * (run_->setup.kit == Kit::Brawler ? 3.0f : 1.0f);
    // A near miss does less than the shot itself, and a charged one more.
    if (weapon && hit.damage > 0) {
        float& full = strongest_[item * 16 + level];
        full = std::max(full, hit.damage);
        damage *= std::clamp(hit.damage / full, 0.25f, 1.0f);
    }
    if (weapon) run_->only_wrench = false;
    const auto from = hero();
    Target target;
    target.health = box_.health(to->id);
    target.most = to->most;
    target.away = from ? length(Vec{from->position[0], from->position[1], from->position[2]} - to->at) : 0;
    target.big = to->boss || to->elite != Elite::None;
    const Strike strike = run_->strike(damage, target, chance_);
    to->by = hit.attacker;
    to->by_tick = to->hurt = ticks_;
    to->item = item;
    if (strike.crit) to->crit = ticks_;
    post(hit, *to, strike.damage);
    heal(strike.heal);
    if (strike.poison) to->poison += strike.damage * 2.0f * static_cast<float>(run_->count(Gear::Stinger));
    if (strike.rocket) later_.push_back({24, to->at, strike.damage * 2.5f * static_cast<float>(run_->count(Gear::Rocket)), 4.0f, 0.7f, to->id});
    const int hurt = to->id;
    const Vec at = to->at;
    if (strike.splash > 0) {
        const float round = 3.0f + 2.0f * static_cast<float>(run_->count(Gear::Thermobaric));
        for (Unit& each : units_)
            if (each.id != hurt && !each.ally && !each.dead && each.ready && length(each.at - at) < round) wound(each, strike.damage * strike.splash, kOrange);
    }
    std::vector<int> struck{hurt};
    for (int i = 0; i < strike.chain; ++i) {
        Unit* best = nullptr;
        for (Unit& each : units_)
            if (!each.ally && !each.dead && each.ready && std::find(struck.begin(), struck.end(), each.id) == struck.end() && length(each.at - at) < 14.0f && (!best || length(each.at - at) < length(best->at - at))) best = &each;
        if (!best) break;
        struck.push_back(best->id);
        wound(*best, strike.damage * 0.6f, kBlue);
    }
    return 1;
}

// Without a hit of the game's: what the items do by themselves.
void RogueRun::wound(Unit& to, float damage, std::uint32_t colour) {
    const float health = box_.health(to.id);
    if (health <= 0 || to.dead || damage <= 0) return;
    to.hurt = ticks_;
    if (!to.item) to.item = armoury_.held();
    run_->dealt += std::min(damage, health);
    say(to.at + Vec{0, 0, 1.6f}, std::to_string(std::max(1, static_cast<int>(std::lround(damage)))), colour, 0.72f);
    to.last = std::max(0.0f, health - damage);
    if (health > damage) return box_.set_health(to.id, health - damage);
    finish_off(to);
}

// Its own code has it die, of one more hit.
void RogueRun::finish_off(Unit& to) {
    const int slot = box_.slot_of(to.id);
    if (slot < 0) return;
    box_.set_health(to.id, 0.1f);
    to.last = 0.1f;
    openrac_hit last{};
    last.victim = slot;
    last.attacker = hero_slot();
    last.mask = kHerosHit;
    last.damage = to.most * 2 + 100;
    last.position[0] = to.at.x;
    last.position[1] = to.at.y;
    last.position[2] = to.at.z + 1;
    box_.feel_next(to.id);
    mod_.moby_hit(last);
}

void RogueRun::burst(const Vec& at, float damage, float round, float size, int but) {
    annihilation::explode(mod_, at + Vec{0, 0, 0.8f}, size);
    for (Unit& each : units_)
        if (each.id != but && !each.ally && !each.dead && each.ready && length(each.at - at) < round) wound(each, damage, kOrange);
}

void RogueRun::call_ally(int life) {
    Coming one;
    one.foe = {kRanger, kRangerLevel, "Galactic Ranger", Rank::Medium, Family::Mercenaries, 0, kAllyHealth, 5};
    one.ally = true;
    one.life = life;
    coming_.push_back(one);
}

void RogueRun::send_next() {
    if (coming_.empty() || ticks_ % kNextEach != 0) return;
    Coming one = coming_.front();
    coming_.pop_front();
    if (send(one)) return;
    if (++one.tries < kTriesMost || one.boss) coming_.push_back(one);
    else if (!one.ally) director_.give(one.foe.cost * info(one.elite).cost);
}

bool RogueRun::send(const Coming& one) {
    const auto pose = hero();
    if (!pose) return false;
    const Vec me{pose->position[0], pose->position[1], pose->position[2]};
    const Stand* const out = teleporter();
    const bool at_stand = one.stand >= 0 && one.stand < static_cast<int>(stands_.size());
    const Vec round = at_stand ? stands_[static_cast<std::size_t>(one.stand)].at : one.boss && out && !one.close ? out->at : me;
    const float wide = std::max(1.0f, one.foe.scale) * (one.elite == Elite::None ? 1.0f : 1.2f);
    float least = one.ally ? 2.5f : at_stand ? 5.0f : one.close ? kCloser : one.boss ? 8.0f : kNear, most = one.ally ? 9.0f : at_stand ? 16.0f : one.close ? kCloseBy : one.boss ? 26.0f : kFar;
    // Where there is no room so near, farther off.
    most += static_cast<float>(one.tries) * 2.0f;
    const auto room = [this, wide, &one](const Vec& at) { return box_.room_at(at, one.tries > 12 ? 0.8f : 0.8f * wide); };
    const auto at = survey_.round(send_, round, least, most, room);
    if (!at) return false;
    Unit unit;
    unit.foe = one.foe;
    unit.elite = one.elite;
    unit.boss = one.boss;
    unit.ally = one.ally;
    unit.stand = one.stand;
    unit.life = one.life;
    unit.most = one.ally ? one.foe.health * (1.0f + 0.3f * static_cast<float>(run_->enemy_level() - 1)) : run_->health_of(one.foe, one.elite);
    unit.last = one.health > 0 ? one.health : unit.most;
    unit.at = *at;
    unit.hurt = unit.hit = ticks_;
    unit.hurt -= 100000;
    Stood stood;
    stood.toy = somebody(one.foe.oclass, one.foe.level);
    stood.toy.look = one.foe.look;
    stood.how.side = one.ally ? Side::Friend : Side::Enemy;
    stood.how.follow = one.ally;
    stood.how.health = std::max(1, static_cast<int>(std::lround(unit.last)));
    stood.how.scale = wide;
    stood.at = *at;
    stood.yaw = std::atan2(me.y - at->y, me.x - at->x);
    unit.id = box_.summon(stood, true);
    if (unit.id < 0) return false;
    units_.push_back(unit);
    return true;
}

void RogueRun::died(Unit& one) {
    one.dead = true;
    if (one.ally) {
        if (one.life == 0) tell("", "An ally has fallen", "", kRed, 2.5f);
        return;
    }
    const Vec at = one.at;
    const int id = one.id, item = one.item;
    const Foe foe = one.foe;
    const Elite elite = one.elite;
    const bool boss = one.boss;
    const Run::Reward reward = run_->killed(foe, elite, chance_);
    mod_.bolts(reward.bolts);
    say(at + Vec{0, 0, 1.0f}, "+" + std::to_string(reward.bolts), kGold, 0.66f, 70);
    if (reward.levels > 0) {
        tell("", "Level " + std::to_string(run_->hero_level), "More damage and health. Fully healed.", kGreen, 3.0f);
        health_ = most_health();
        noise_ = Noise::Choose;
    }
    // Nobody leaves ammo behind here: a kill brings some of it back.
    refill(0.07f);
    if (const int more = run_->count(Gear::Recycler)) refill(0.06f * static_cast<float>(more), armoury_.held());
    if (run_->train(item, foe, elite) > 0) {
        const int now = run_->arm_level(item);
        if (const Arm* const arm = armoury_.find(item)) {
            armoury_.set_level(*arm, now);
            armoury_.set_ammo(*arm, armoury_.most_ammo(*arm));
            tell("arm" + std::to_string(arm->oclass), arm->name + ": level " + std::to_string(now), "It deals more damage. Ammo refilled.", kBlue, 3.5f);
        }
    }
    if (boss) --bosses_left_;
    if (const int more = run_->count(Gear::Blast)) burst(at, run_->base_damage() * (0.7f + 0.8f * static_cast<float>(more)), 5.0f + static_cast<float>(more), 0.9f, id);
    if (run_->has(Twist::Volatile)) {
        burst(at, run_->base_damage() * 0.8f, 4.5f, 0.9f, id);
        if (const auto pose = hero(); pose && length(Vec{pose->position[0], pose->position[1], pose->position[2]} - at) < 4.0f && !unhurt()) {
            take(most_health() * 0.08f, nullptr);
        }
    }
}

// What an elite does beside its hits.
void RogueRun::powers(Unit& one, const Vec& hero) {
    if (one.elite == Elite::None || still()) return;
    const bool all = one.elite == Elite::Omega;
    if ((one.elite == Elite::Vampiric || all) && one.ticks % 30 == 0) {
        const float health = box_.health(one.id);
        if (health > 0 && health < one.most) {
            const float to = std::min(one.most, health + one.most * 0.0125f);
            box_.set_health(one.id, to);
            one.last = to;
        }
    }
    if ((one.elite == Elite::Charged || all) && one.ticks % 270 == 0 && length(hero - one.at) < 11.0f && !unhurt()) {
        annihilation::explode(mod_, hero + Vec{0, 0, 0.6f}, 0.4f);
        take(run_->damage_of(one.foe, one.elite) * 0.4f, &one);
    }
}

// ---- what comes down ----------------------------------------------------------------------------------------

void RogueRun::shell(const Unit& by, const Vec& at, float round, int in, float part) {
    const auto floor = box_.ground(at, 4.0f, 12.0f);
    if (!floor || shells_.size() >= kShellsMost) return;
    shells_.push_back({by.at + Vec{0, 0, 1.5f}, *floor, in, in, round, run_->damage_of(by.foe, by.elite) * part, by.id});
}

// A boss fires at the ground beside all that it does by itself. How is a matter of its kind, one after the other, and it
// is at it more often once it has lost half of its health.
void RogueRun::barrage(Unit& boss, const Vec& hero) {
    const bool angry = boss.last < boss.most * 0.5f;
    const float pace = 1.0f - 0.05f * static_cast<float>(std::min(6, run_->stage - 1));
    boss.next = static_cast<int>(static_cast<float>(angry ? kBarrageAngry : kBarrage) * pace);
    const float kind = chance_.between(0.0f, 6.2831853f);
    const Vec way = hero - boss.at;
    const float far = std::max(1.0f, std::hypot(way.x, way.y));
    const Vec ahead{way.x / far, way.y / far, 0}, aside{-ahead.y, ahead.x, 0};
    switch ((static_cast<int>(boss.foe.family) + boss.rounds++) % 4) {
        case 0:                              // where he is going
            for (int i = 0; i < (angry ? 5 : 3); ++i) shell(boss, hero + goes_ * static_cast<float>(40 + i * 24), 3.2f, 62 + i * 24, 0.8f);
            break;
        case 1:                              // all round him, and the way out is the middle
            for (int i = 0; i < 8; ++i) shell(boss, hero + Vec{std::cos(kind + static_cast<float>(i) * 0.7854f), std::sin(kind + static_cast<float>(i) * 0.7854f), 0} * 7.0f, 3.0f, 80 + (angry ? 0 : i * 3), 0.8f);
            if (angry) shell(boss, hero, 3.4f, 125, 0.8f);
            break;
        case 2:                              // a line from it to him and beyond
            for (int i = 0; i < 8; ++i) {
                const float out = 4.0f + static_cast<float>(i) * std::max(3.5f, (far + 6) / 8);
                const Vec on = Vec{boss.at.x, boss.at.y, boss.at.z + (hero.z - boss.at.z) * std::min(1.0f, out / far)} + ahead * out;
                for (int side = angry ? -1 : 0; side <= (angry ? 1 : 0); ++side) shell(boss, on + aside * (static_cast<float>(side) * (2.0f + static_cast<float>(i))), 2.6f, 50 + i * 7, 0.8f);
            }
            break;
        default:                             // wherever
            for (int i = 0; i < (angry ? 14 : 9); ++i) {
                const float turn = chance_.between(0.0f, 6.2831853f), out = chance_.between(1.5f, 12.5f);
                shell(boss, hero + Vec{std::cos(turn) * out, std::sin(turn) * out, 0}, 2.8f, 60 + i * 9, 0.7f);
            }
    }
}

// Who has not got to hurt him for some time, for want of a way to him or of a clear shot, lobs one over.
void RogueRun::threaten(Unit& one, const Vec& hero) {
    if (still() || one.ally || !one.ready || one.last <= 0.2f) return;
    const float far = length(hero - one.at);
    if (one.boss) {
        if (one.next == 0) one.next = kBarrage / 2;
        if (--one.next <= 0) barrage(one, hero);
        return;
    }
    if (ticks_ - one.hit < kPatience || far > kLobs) {
        one.next = 0;
        return;
    }
    if (one.next == 0) one.next = 1 + chance_.below(kLobEach);
    if (--one.next > 0) return;
    one.next = kLobEach;
    const auto theirs = std::count_if(shells_.begin(), shells_.end(), [this](const Shell& each) { const Unit* const by = unit(each.by); return !by || !by->boss; });
    if (theirs >= kLobsAtOnce) return;
    const float turn = chance_.between(0.0f, 6.2831853f);
    shell(one, hero + goes_ * 30.0f + Vec{std::cos(turn), std::sin(turn), 0} * 0.8f, one.foe.rank == Rank::Small ? 1.9f : one.foe.rank == Rank::Medium ? 2.4f : 3.2f, 70, 0.8f);
}

void RogueRun::land(const Vec& hero) {
    const Vec step = hero - last_seen_;
    last_seen_ = hero;
    // Not a teleport of his.
    goes_ = length(step) < 1.5f ? goes_ * 0.9f + Vec{step.x, step.y, 0} * 0.1f : Vec{};
    for (std::size_t i = 0; i < shells_.size();) {
        if (--shells_[i].in > 0) {
            ++i;
            continue;
        }
        const Shell one = shells_[i];
        shells_.erase(shells_.begin() + static_cast<std::ptrdiff_t>(i));
        annihilation::explode(mod_, one.at + Vec{0, 0, 0.5f}, std::clamp(one.round * 0.28f, 0.5f, 1.4f));
        if (std::hypot(hero.x - one.at.x, hero.y - one.at.y) < one.round && std::fabs(hero.z - one.at.z) < 2.2f && !unhurt()) {
            safe_for_ = std::max(safe_for_, kAfterShell);
            take(one.damage, unit(one.by));
        }
    }
}

void RogueRun::watch() {
    const auto pose = hero();
    if (!pose) return;
    const Vec me{pose->position[0], pose->position[1], pose->position[2]};
    // They die of one another: by number.
    for (std::size_t i = 0; i < units_.size(); ++i) {
        Unit& one = units_[i];
        const Toybox::Pick pick{one.id, -1};
        const bool there = box_.there(pick);
        if (one.dead) continue;
        ++one.ticks;
        if (there) one.at = box_.place(pick);
        if (!one.ready) {
            if (there && box_.ready(one.id)) {
                one.ready = true;
                if (one.elite != Elite::None)
                    for (const int slot : box_.bodies(one.id)) mod_.moby_material(annihilation::moby_in(mod_, slot), OPENRAC_MOBY_MATERIAL_ENERGY_AT(7), info(one.elite).colour);
            } else if (there) {
                continue;
            }
        }
        const float health = there ? box_.health(one.id) : -1.0f;
        if (there && health > 0) {
            if (const float less = one.last - health; less >= 0.5f) {
                const bool crit = ticks_ - one.crit < 6;
                if (!one.ally) run_->dealt += less;
                say(one.at + Vec{0, 0, 1.8f}, std::to_string(static_cast<int>(std::lround(less))), one.ally ? 0xC0C0C0FF : crit ? kGold : kWhite, crit ? 1.15f : 0.8f);
            }
            one.last = health;
            if (one.poison > 0 && one.ticks % 15 == 0) {
                const float now = std::max(1.0f, std::min(one.poison, one.poison / 12.0f + 0.5f));
                one.poison -= now;
                if (one.poison < 1) one.poison = 0;
                wound(one, now, kPoison);
            }
            powers(one, me);
            threaten(one, me);
            // It has been told to die, and does not.
            if (one.last <= 0.2f && ++one.lost > 90) {
                annihilation::explode(mod_, one.at, 1.0f);
                died(one);
                box_.remove(pick);
                continue;
            }
            if (one.life > 0 && one.ticks > one.life) {
                one.dead = true;
                annihilation::explode(mod_, one.at, 0.4f);
                box_.remove(pick);
                continue;
            }
            // Who does not get to him by himself comes again closer by, and who is left far behind goes.
            const float far = length(one.at - me);
            const bool busy = far < kAstray || ticks_ - std::max(one.hit, one.hurt) < 4 * 60;
            one.astray = busy ? std::max(0, one.astray - 4) : one.astray + 1;
            if (one.ally || one.stand >= 0) continue;
            if (!one.boss && one.ticks % 30 == 0 && far > kLeft) {
                director_.give(one.foe.cost * info(one.elite).cost);
                one.dead = true;
                box_.remove(pick);
            } else if (one.astray > kAstrayFor * (one.boss ? 2 : 1)) {
                Coming again;
                again.foe = one.foe;
                again.elite = one.elite;
                again.boss = one.boss;
                again.close = true;
                again.health = health;
                coming_.push_back(again);
                one.dead = true;
                box_.remove(pick);
            }
            continue;
        }
        if (there && health < 0 && one.ticks < 600) continue;      // it cannot be hurt yet
        // Dead, or gone: a hole or a rift may have it, and that is a kill where he had a part in it.
        if (there || ticks_ - one.hurt < 600) {
            if (!one.ally && one.last > 0.5f) {
                run_->dealt += one.last;
                say(one.at + Vec{0, 0, 1.8f}, std::to_string(static_cast<int>(std::lround(one.last))), ticks_ - one.crit < 6 ? kGold : kWhite, ticks_ - one.crit < 6 ? 1.15f : 0.8f);
            }
            died(one);
        } else if (one.boss || one.stand >= 0 || (one.ally && one.life == 0)) {
            Coming again;
            again.foe = one.foe;
            again.elite = one.elite;
            again.boss = one.boss;
            again.ally = one.ally;
            again.stand = one.stand;
            again.health = one.last;
            coming_.push_back(again);
            one.dead = true;
        } else {
            if (!one.ally) director_.give(one.foe.cost * info(one.elite).cost);
            one.dead = true;
        }
    }
    units_.erase(std::remove_if(units_.begin(), units_.end(), [](const Unit& each) { return each.dead; }), units_.end());
}

// ---- what stands about -------------------------------------------------------------------------------------

const RogueRun::Stand* RogueRun::teleporter() const {
    const auto at = std::find_if(stands_.begin(), stands_.end(), [](const Stand& each) { return each.site == Site::Teleporter; });
    return at == stands_.end() ? nullptr : &*at;
}

RogueRun::Stand* RogueRun::nearest(const Vec& hero) {
    Stand* best = nullptr;
    for (Stand& each : stands_) {
        if (each.used || each.fighting || (each.site == Site::Teleporter && phase_ == Phase::Charging)) continue;
        const float far = length(each.at - hero);
        if (far < kUseFrom + info(each.site).scale * 0.6f && (!best || far < length(best->at - hero))) best = &each;
    }
    return best;
}

std::string RogueRun::prompt(const Stand& stand, bool& can) const {
    can = loadout_.bolts() >= stand.price;
    if (stand.site == Site::Teleporter) return phase_ == Phase::Cleared ? run_->won && run_->stage % kPlanetsToWin == 0 ? "Travel onward" : "Travel to the next planet" : info(stand.site).use;
    if (stand.site == Site::Blood) can = health_ > most_health() * 0.4f + 1;
    std::string text = info(stand.site).use;
    if (stand.price > 0) text += "  (" + std::to_string(stand.price) + " bolts)";
    return text;
}

void RogueRun::close(Stand& stand) {
    stand.used = true;
    annihilation::explode(mod_, stand.at + Vec{0, 0, 0.6f}, 0.5f);
    if (stand.thing >= 0) box_.remove({stand.thing, -1});
    stand.there = false;
}

void RogueRun::use(Stand& stand) {
    bool can = true;
    prompt(stand, can);
    if (!can) {
        noise_ = Noise::Back;
        if (stand.price > 0) tell("", "Not enough bolts", "", kRed, 1.5f);
        return;
    }
    if (stand.site != Site::Teleporter) spend(stand.price);
    noise_ = Noise::Choose;
    const auto opened = [&] {
        ++run_->chests;
        ++run_->chests_here;
        close(stand);
    };
    switch (stand.site) {
        case Site::Chest:
        case Site::LargeChest:
        case Site::LegendaryChest:
        case Site::CursedChest: {
            const Tier tier = roll_tier(stand.site, *run_, loot_);
            opened();
            gain(roll(tier, *run_, loot_));
            break;
        }
        case Site::WeaponCrate:
            opened();
            offer_weapons();
            break;
        case Site::GadgetCrate: {
            opened();
            run_->gadget = roll_gadget(*run_, loot_);
            run_->gadget_wait = 0;
            const GadgetInfo& what = info(run_->gadget);
            profile_.found.insert(what.id);
            tell(what.icon, std::string("Gadget: ") + what.name, what.text, 0x60C0FFFF, 6);
            break;
        }
        case Site::Ally:
            close(stand);
            ++run_->allies;
            call_ally(0);
            break;
        case Site::Chance:
            ++stand.uses;
            if (run_->lucky(0.42f, loot_)) {
                ++run_->chances;
                gain(roll(roll_tier(Site::Chest, *run_, loot_), *run_, loot_));
                if (++stand.wins >= 2) close(stand);
            } else {
                tell("", "Nothing", "The next one costs more.", 0xC0C0C0FF, 2.0f);
            }
            stand.price = static_cast<int>(std::lround(static_cast<double>(stand.price) * 1.4 / 10.0)) * 10;
            break;
        case Site::Blood: {
            ++run_->bloods;
            health_ -= most_health() * 0.4f;
            red_ = 0.8f;
            const int bolts = run_->price(Site::Chest) * 4 / 5;
            mod_.bolts(bolts);
            tell("", "+" + std::to_string(bolts) + " bolts", "", kGold, 2.5f);
            if (++stand.uses >= 3) close(stand);
            break;
        }
        case Site::Combat: {
            stand.fighting = true;
            const int number = static_cast<int>(&stand - stands_.data());
            // As much as the planet would send in half a minute, at once.
            double credits = 60.0 * run_->coeff() + 20.0;
            for (int i = 0; i < 9 && credits > 0; ++i) {
                Coming one;
                one.foe = run_->deck[static_cast<std::size_t>(send_.below(static_cast<int>(run_->deck.size())))];
                if (one.foe.cost > credits && i > 1) continue;
                credits -= one.foe.cost;
                if (i == 0 && run_->stage > 1) one.elite = roll_elite(*run_, send_);
                one.stand = number;
                coming_.push_back(one);
            }
            tell("", "Combat challenge", "Defeat them all for an item.", kOrange, 3);
            break;
        }
        case Site::Mountain:
            close(stand);
            ++mountains_;
            tell(info(Site::Mountain).code, "The teleporter's challenge has grown", "One more boss, and one more item.", kGold, 5);
            break;
        case Site::Teleporter:
            if (phase_ == Phase::Cleared) next_planet();
            else start_teleporter();
            break;
        default: break;
    }
}

void RogueRun::offer_weapons() {
    std::vector<std::pair<int, int>> own;
    for (const Run::Arm& each : run_->arms) own.push_back({each.item, each.level});
    Choice one;
    one.of = Choice::Of::Weapon;
    one.title = "Choose a weapon";
    one.weapons = roll_weapons(own, 3, *run_, loot_);
    if (!one.weapons.empty()) choices_.push_back(std::move(one));
}

void RogueRun::offer_gear() {
    Choice one;
    one.title = "Choose an item";
    const bool boss = loot_.chance(0.3f);
    for (int i = 0; i < 40 && one.gear.size() < 3; ++i) {
        const Gear gear = roll(boss && one.gear.empty() ? Tier::Boss : roll_tier(Site::Teleporter, *run_, loot_), *run_, loot_);
        if (std::find(one.gear.begin(), one.gear.end(), gear) == one.gear.end()) one.gear.push_back(gear);
    }
    choices_.push_back(std::move(one));
}

void RogueRun::choose(int card) {
    if (choices_.empty() || card < 0) return;
    const Choice one = choices_.front();
    const auto at = static_cast<std::size_t>(card);
    if (one.of == Choice::Of::Weapon) {
        if (at >= one.weapons.size()) return;
        choices_.pop_front();
        const Offer& offer = one.weapons[at];
        arm(offer.item, offer.level);
        if (const Arm* const what = armoury_.find(offer.item)) tell("arm" + std::to_string(what->oclass), what->name, offer.fresh ? "" : "Level " + std::to_string(offer.level), kBlue, 3);
    } else if (one.of == Choice::Of::Gear) {
        if (at >= one.gear.size()) return;
        choices_.pop_front();
        gain(one.gear[at]);
    } else {
        if (at > 1) return;
        choices_.pop_front();
        if (at == 0) return end("Doctor Nefarious has been defeated");
    }
    // What he was hit by meanwhile did not count.
    safe_for_ = std::max(safe_for_, 40);
}

void RogueRun::skip() {
    if (!choices_.empty() && choices_.front().of == Choice::Of::Weapon) choices_.pop_front();
}

void RogueRun::start_teleporter() {
    phase_ = Phase::Charging;
    phase_ticks_ = 0;
    charge_ = 0;
    untouched_ = true;
    Dice own = run_->dice(kBossDice);
    const int count = 1 + (run_->has(Twist::TwinBosses) ? 1 : 0) + mountains_;
    const std::vector<Foe> all = roll_bosses(*run_, count, own);
    for (const Foe& each : all) {
        Coming one;
        one.foe = each;
        one.boss = true;
        if (run_->stage > kPlanetsToWin && own.chance(0.35f)) one.elite = roll_elite(*run_, own);
        coming_.push_back(one);
    }
    bosses_left_ = static_cast<int>(all.size());
    rewards_ = 1 + mountains_ + (run_->has(Twist::TwinBosses) ? 1 : 0) + run_->count(Gear::Beacon);
    if (const Stand* const out = teleporter()) annihilation::explode(mod_, out->at, 2.0f);
}

void RogueRun::clear_planet() {
    phase_ = Phase::Cleared;
    phase_ticks_ = 0;
    coming_.erase(std::remove_if(coming_.begin(), coming_.end(), [](const Coming& each) { return !each.ally; }), coming_.end());
    // The rest of them go with it.
    for (Unit& each : units_)
        if (!each.ally && each.stand < 0) {
            annihilation::explode(mod_, each.at, 0.8f);
            box_.remove({each.id, -1});
            each.dead = true;
        }
    const bool last = run_->stage % kPlanetsToWin == 0;
    if (last) run_->won = true;
    look_at_challenges(true);
    for (int i = 0; i < rewards_; ++i) offer_gear();
    if (last) {
        Choice one;
        one.of = Choice::Of::End;
        one.title = "Doctor Nefarious has been defeated";
        choices_.push_back(std::move(one));
    }
    tell("", "Planet cleared", "The teleporter is ready.", kGreen, 5);
    noise_ = Noise::Choose;
}

void RogueRun::look_at_challenges(bool cleared) {
    Moment moment;
    moment.cleared = cleared;
    moment.boss_untouched = cleared && untouched_;
    moment.close_call = cleared && health_ < most_health() * 0.15f;
    moment.allies = static_cast<int>(std::count_if(units_.begin(), units_.end(), [](const Unit& each) { return each.ally && !each.dead; }));
    moment.weapons = static_cast<int>(run_->arms.size());
    moment.topped = std::any_of(run_->arms.begin(), run_->arms.end(), [](const Run::Arm& each) { return each.level >= 5; });
    const std::vector<const Unlock*> done = check(*run_, moment, profile_);
    for (const Unlock* const each : done) {
        tell("", std::string("Challenge complete: ") + each->name, "Unlocked for your next runs. " + reward_name(*each), kGold, 7);
        unlocked_.push_back(reward_name(*each));
    }
    if (!done.empty()) save();
}

// ---- what he has -------------------------------------------------------------------------------------------

void RogueRun::use_gadget() {
    if (run_->gadget == Gadget::None || run_->gadget_wait > 0) {
        if (run_->gadget != Gadget::None) noise_ = Noise::Back;
        return;
    }
    const auto pose = hero();
    if (!pose) return;
    const Vec me{pose->position[0], pose->position[1], pose->position[2]};
    switch (run_->gadget) {
        case Gadget::Flask: heal(most_health() * 0.5f * run_->stats().heals, true); break;
        case Gadget::Rangers:
            call_ally(kBeaconFor);
            call_ally(kBeaconFor);
            break;
        case Gadget::Dilator: frozen_for_ = 6 * 60; break;
        case Gadget::AirStrike: {
            int in = 10;
            for (const Unit& each : units_)
                if (!each.ally && !each.dead && length(each.at - me) < 25.0f) {
                    later_.push_back({in, each.at, run_->base_damage() * 8, 4.0f, 1.3f, each.id});
                    in += 7;
                }
            break;
        }
        case Gadget::ForceField:
            safe_for_ = 6 * 60;
            mod_.moby_material(mod_.memory().read<gaddr>(kHeroMoby), OPENRAC_MOBY_MATERIAL_ENERGY_AT(8), 0x50A0FF);
            break;
        case Gadget::Fabricator: refill(1); break;
        default: break;
    }
    run_->gadget_wait = info(run_->gadget).every * run_->stats().cooldown;
    noise_ = Noise::Choose;
}

void RogueRun::gear_ticks(const Vec& hero) {
    const Stats now = run_->stats();
    heal(now.regen * now.heals / kTicks);
    if (medkit_ > 0 && --medkit_ == 0) heal(12.0f * static_cast<float>(run_->count(Gear::Medkit)) * now.heals, true);
    if (burns_ > 0 && --burns_ >= 0 && safe_for_ == 0 && health_ > 1) health_ = std::max(1.0f, health_ - burn_);
    // Ammo comes back by itself, slowly.
    if (++autoload_ >= 240) {
        autoload_ = 0;
        refill(0.015f + 0.02f * static_cast<float>(run_->count(Gear::AutoLoad)));
    }
    if (run_->count(Gear::Orbital) && ++orbital_ >= 600) {
        const Unit* best = nullptr;
        for (const Unit& each : units_)
            if (!each.ally && each.ready && !each.dead && length(each.at - hero) < 40.0f && (!best || each.last > best->last)) best = &each;
        if (best) {
            orbital_ = 0;
            later_.push_back({1, best->at, run_->base_damage() * 6.0f * static_cast<float>(run_->count(Gear::Orbital)), 4.5f, 1.6f, best->id});
        }
    }
    for (std::size_t i = 0; i < later_.size();) {
        if (--later_[i].in > 0) {
            ++i;
            continue;
        }
        const Later one = later_[i];
        later_.erase(later_.begin() + static_cast<std::ptrdiff_t>(i));
        const Unit* const goal = unit(one.id);
        burst(goal ? goal->at : one.at, one.damage, one.round, one.size, -1);
    }
    if (slowed_ > 0) --slowed_;
    if (walks_ > 0.0f && walks_ < 1000.0f) mod_.memory().write<float>(mod_.relocate_level(1, kWalkSpeed), walks_ * now.speed * (slowed_ > 0 ? 0.55f : 1.0f));
    if (safe_for_ > 0 && --safe_for_ == 0) mod_.moby_material(mod_.memory().read<gaddr>(kHeroMoby), OPENRAC_MOBY_MATERIAL_NONE);
}

// ---- each tick ---------------------------------------------------------------------------------------------

bool RogueRun::still() const { return on() && (frozen_for_ > 0 || !choices_.empty() || busy() || over()); }
bool RogueRun::unhurt() const { return on() && !dying_ && !dead_ && (safe_for_ > 0 || !choices_.empty() || busy() || over()); }

void RogueRun::say(const Vec& at, std::string text, std::uint32_t colour, float size, int ticks) {
    if (seen_.size() > 60) seen_.erase(seen_.begin());
    Seen one;
    // Not all of them at the same place.
    const float off = static_cast<float>((seen_.size() * 7) % 5) * 0.16f - 0.32f;
    one.number.at = at + Vec{off, -off, off * 0.5f};
    one.number.text = std::move(text);
    one.number.colour = colour;
    one.number.size = size;
    one.most = ticks;
    seen_.push_back(std::move(one));
}

void RogueRun::tell(std::string icon, std::string name, std::string text, std::uint32_t colour, float seconds) {
    if (toasts_.size() > 4) toasts_.erase(toasts_.begin());
    toasts_.push_back({std::move(icon), std::move(name), std::move(text), colour, 0, seconds});
}

void RogueRun::tick(const Keys& keys) {
    if (!on()) return;
    ++ticks_;
    ++phase_ticks_;
    gadget_name_ = keys.gadget_name;
    if (phase_ == Phase::Departing || phase_ == Phase::Returning) {
        // It may not have been able to go at once.
        if (phase_ticks_ % 60 == 0) mod_.play_travel(goal_);
        if (phase_ticks_ > kTravelsMost) {
            if (phase_ == Phase::Departing) end("Could not travel to " + planet_);
            else return drop("");
        }
        return show();
    }
    if (phase_ == Phase::Surveying) {
        if (phase_ticks_ == 1) box_.clear_level(true);
        // A level may begin with a scene of its own, and the camera is not the hero's until that is over.
        if (phase_ticks_ <= kSettles && mod_.memory().read<std::int32_t>(kHeroState) >= kScripted && ++waited_ < kWaitsMost) phase_ticks_ = 0;
        if (to_place_.empty()) survey();
        else if (phase_ == Phase::Surveying && phase_ticks_ % 2 == 0) place_next();
        return show();
    }
    if (over()) return show();
    loadout_.close_ship();
    title_ = std::max(0.0f, title_ - 1.0f / 50.0f);

    const auto pose = hero();
    if (!pose) return show();
    const Vec me{pose->position[0], pose->position[1], pose->position[2]};
    const auto& memory = mod_.memory();
    const int state = memory.read<std::int32_t>(kHeroState), health = memory.read<std::int32_t>(kHeroHealth);
    if (!dead_ && (health <= 0 || state == 57) && (dying_ || health <= 0)) dead_ = true;
    if (dead_) {
        // Time for him to fall.
        if (phase_ticks_ > 0) phase_ticks_ = -140;
        if (phase_ticks_ == -1) end(killer_.empty() ? "Died on " + planet_ : "Defeated by " + killer_ + " on " + planet_);
        return show();
    }
    if (state == kFalls || me.z < box_.lowest() + 0.5f) {
        fall_back();
        return show();
    }
    // What the game itself gave or took.
    if (health > shown_) heal(static_cast<float>(health - shown_) * most_health() / 100.0f * run_->stats().heals * 3.0f, true);
    if (frozen_for_ > 0) --frozen_for_;
    if (dying_) {
        // What took the last of it was not always a hit of the game's own, and only one of those has him fall.
        if (++dying_for_ % kLastHitEach == 1) {
            openrac_hit last{};
            last.victim = hero_slot();
            last.attacker = -1;
            last.mask = kEnemysHit;
            last.damage = 2;
            last.position[0] = me.x;
            last.position[1] = me.y;
            last.position[2] = me.z + 1;
            mod_.moby_hit(last);
        }
        if (dying_for_ > kLastHitWaits) dead_ = true;
        return show();
    }

    const bool waits = !choices_.empty();
    if (!waits) {
        run_->tick(1.0f / kTicks);
        keep_safe(me);
        gear_ticks(me);
    }
    watch();
    if (!waits) {
        land(me);
        send_next();
        if (phase_ != Phase::Cleared)
            if (const auto next = director_.tick(*run_, 1.0f / kTicks, alive(), phase_ == Phase::Charging, send_); next && frozen_for_ == 0)
                for (int i = 0; i < next->count; ++i) {
                    Coming one;
                    one.foe = next->foe;
                    one.elite = next->elite;
                    coming_.push_back(one);
                }
        for (std::size_t i = 0; i < stands_.size(); ++i) {
            Stand& each = stands_[i];
            const auto its = [i](const auto& one) { return one.stand == static_cast<int>(i); };
            if (!each.fighting || std::any_of(units_.begin(), units_.end(), its) || std::any_of(coming_.begin(), coming_.end(), its)) continue;
            each.fighting = false;
            close(each);
            gain(roll(roll_tier(Site::Combat, *run_, loot_), *run_, loot_));
        }
        if (phase_ == Phase::Charging) {
            const Stand* const out = teleporter();
            if (out && flat(out->at, me) < run_->charge_radius() && std::fabs(out->at.z - me.z) < 14.0f) charge_ = std::min(1.0f, charge_ + 1.0f / (run_->charge_seconds() * kTicks));
            if (charge_ >= 1.0f && bosses_left_ <= 0) clear_planet();
        }
        if (keys.gadget && !keys.page) use_gadget();
        if (Stand* const stand = nearest(me); stand && keys.use && !keys.page) {
            use(*stand);
            if (busy()) return show();
        }
        if (ticks_ % 60 == 0) box_.clear_level();
        if (ticks_ % 30 == 0) look_at_challenges(false);
    }
    if (!dying_) show_health();
    show();
}

// ---- what there is to see ----------------------------------------------------------------------------------

void RogueRun::show() {
    view_ = {};
    if (!run_) return;
    view_.run = &*run_;
    view_.planet = planet_;
    view_.title = title_;
    view_.waits = busy();
    view_.gadget_key = gadget_name_;
    red_ = std::max(0.0f, red_ - 0.025f);
    view_.hurt = std::max(red_, health_ < most_health() * 0.25f ? 0.45f + 0.15f * std::sin(static_cast<float>(ticks_) * 0.12f) : 0.0f);
    if (phase_ == Phase::Returning) {
        view_.title = 0;
        view_.run = nullptr;
        return;
    }
    if (over()) {
        view_.over = true;
        view_.won = run_->won;
        view_.ended = ended_;
        view_.unlocked = unlocked_;
        view_.over_for = static_cast<float>(phase_ticks_) / kTicks;
        view_.title = 0;
        return;
    }
    if (busy()) return;

    const auto pose = hero();
    const Vec me = pose ? Vec{pose->position[0], pose->position[1], pose->position[2]} : Vec{};
    const Stand* const out = teleporter();
    if (phase_ == Phase::Exploring) {
        view_.objective = "Find the teleporter";
        view_.detail = "Collect items and weapons first.";
    } else if (phase_ == Phase::Charging) {
        view_.charge = charge_;
        view_.outside = charge_ < 1 && out && flat(out->at, me) >= run_->charge_radius();
        view_.objective = bosses_left_ > 1 ? "Defeat the bosses" : bosses_left_ == 1 ? "Defeat the boss" : "Charge the teleporter";
        view_.detail = view_.outside ? "Return to the teleporter to charge it" : "Teleporter: " + std::to_string(static_cast<int>(charge_ * 100)) + "%";
        if (out) {
            view_.circle = out->at;
            view_.circle_round = run_->charge_radius();
        }
    } else {
        view_.objective = "Planet cleared";
        view_.detail = "Open what is left, then use the teleporter.";
    }
    const int held = armoury_.held();
    if (const Arm* const arm = armoury_.find(held)) {
        for (const Run::Arm& each : run_->arms)
            if (each.item == held) {
                armoury_.show_progress(*arm, each.level >= kWeaponLevels ? 1.0f : static_cast<float>(each.xp / Run::arm_wants(each.level)));
            }
    }
    for (const Unit& each : units_) {
        if (each.dead || !each.ready) continue;
        const float part = each.last / std::max(1.0f, each.most), far = length(each.at - me);
        const std::uint32_t colour = each.elite == Elite::None ? 0u : info(each.elite).colour << 8 | 0xFF;
        const std::string name = (each.elite == Elite::None ? std::string() : std::string(info(each.elite).name) + " ") + each.foe.name;
        if (each.boss) {
            view_.bosses.push_back({name, part, colour});
            continue;
        }
        if (far > 45 || (!each.ally && each.elite == Elite::None && ticks_ - each.hurt > 240)) continue;
        Vec middle;
        float radius = 1;
        if (!box_.ball({each.id, -1}, middle, radius)) middle = each.at + Vec{0, 0, 1};
        view_.bars.push_back({middle + Vec{0, 0, std::min(radius, 4.0f) + 0.2f}, part, each.ally ? "Ally" : each.elite != Elite::None ? name : "", each.ally ? kBlue : colour});
    }
    for (const Stand& each : stands_) {
        if (each.used) continue;
        // Its circle and the boss's bar say it by then.
        if (each.site == Site::Teleporter && phase_ == Phase::Charging && !view_.outside) continue;
        const SiteInfo& what = info(each.site);
        bool can = true;
        prompt(each, can);
        RunView::Label label;
        label.at = each.at + Vec{0, 0, 1.2f + what.scale * 0.9f};
        label.name = each.fighting ? "Defeat them all" : what.name;
        label.price = each.fighting || each.site == Site::Teleporter ? "" : each.price > 0 ? std::to_string(each.price) + " bolts" : each.site == Site::Blood ? "40% health" : "Free";
        label.colour = what.colour;
        label.away = length(each.at - me);
        label.always = each.site == Site::Teleporter;
        label.can = can;
        view_.labels.push_back(std::move(label));
    }
    for (const Shell& each : shells_) view_.marks.push_back({each.at, each.from, each.round, 1.0f - static_cast<float>(each.in) / static_cast<float>(each.of)});
    for (std::size_t i = 0; i < seen_.size();) {
        Seen& each = seen_[i];
        if (++each.ticks >= each.most) {
            seen_.erase(seen_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        each.number.age = static_cast<float>(each.ticks) / static_cast<float>(each.most);
        view_.numbers.push_back(each.number);
        ++i;
    }
    for (RunView::Toast& each : toasts_) {
        // They wait while he has something to choose.
        if (!choices_.empty()) break;
        each.age += 1.0f / kTicks;
        each.left -= 1.0f / kTicks;
    }
    toasts_.erase(std::remove_if(toasts_.begin(), toasts_.end(), [](const RunView::Toast& each) { return each.left <= 0; }), toasts_.end());
    view_.toasts = toasts_;
    if (choices_.empty() && !dying_ && !dead_)
        if (const Stand* const stand = nearest(me)) view_.prompt = prompt(*stand, view_.prompt_can);
    if (choices_.empty()) return;
    const Choice& one = choices_.front();
    view_.choice = one.title;
    view_.can_skip = one.of == Choice::Of::Weapon;
    for (const Offer& each : one.weapons) {
        const WeaponInfo* const weapon = find_weapon(each.item);
        const Arm* const arm = armoury_.find(each.item);
        if (!weapon || !arm) continue;
        char text[160];
        if (each.fresh) std::snprintf(text, sizeof text, "New weapon. %.4g damage a hit.", static_cast<double>(weapon->damage * weapon_growth(each.level)));
        else std::snprintf(text, sizeof text, "Upgrade: %.4g to %.4g damage a hit. Ammo refilled.", static_cast<double>(weapon->damage * weapon_growth(each.level - 1)), static_cast<double>(weapon->damage * weapon_growth(each.level)));
        view_.cards.push_back({"arm" + std::to_string(arm->oclass), arm->name, std::string(tier_name(weapon->tier)) + ", level " + std::to_string(each.level), text, tier_colour(weapon->tier)});
    }
    for (const Gear each : one.gear) {
        const GearInfo& what = info(each);
        const int have = run_->count(each);
        view_.cards.push_back({what.icon, what.name, std::string(tier_name(what.tier)) + (have ? ", you have " + std::to_string(have) : ""), have && *what.more ? std::string(what.text) + " Another one: " + what.more + "." : what.text, tier_colour(what.tier)});
    }
    if (one.of == Choice::Of::End) {
        view_.cards.push_back({"obj7515:3", "Finish the run", "Victory", "End here and take the win.", kGreen});
        view_.cards.push_back({info(Site::Teleporter).code, "Continue", "The win is yours already", "Travel on to harder planets, with two twists each, and see how far you get.", kOrange});
    }
}

}  // namespace sandbox
