#include "editor.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <exception>
#include <sstream>

#include "catalogue.hpp"
#include "exact.hpp"

namespace annihilation {
namespace {

const std::string kLetters[] = {"ABCDEFGHIJKLM", "NOPQRSTUVWXYZ", "abcdefghijklm", "nopqrstuvwxyz", "0123456789", " -'!?.,"};
constexpr int kLetterRows = static_cast<int>(std::size(kLetters));

std::string yes_no(bool value) { return value ? "Yes" : "No"; }

std::string clock(int seconds) {
    if (seconds == 0) return "None";
    char text[16];
    std::snprintf(text, sizeof text, "%d:%02d", seconds / 60, seconds % 60);
    return text;
}

int clamp(int value, int least, int most) { return std::max(least, std::min(most, value)); }

// The next health up or down: by ones when it is low, by hundreds when it is high, and never past the
// enemy's own without stopping there.
int step_health(int health, int by, int own) {
    for (int i = 0; i < std::abs(by); ++i) {
        const int from = by < 0 ? health - 1 : health;
        const int step = from < 20 ? 1 : from < 100 ? 5 : from < 300 ? 10 : from < 1000 ? 50 : from < 5000 ? 100 : 500;
        const int next = clamp(by < 0 ? from / step * step : (from / step + 1) * step, 1, kHealthMax);
        health = (health < own && own < next) || (next < own && own < health) ? own : next;
    }
    return health;
}

// The next damage up or down, by quarters when it is low.
float step_damage(float damage, int by) {
    for (int i = 0; i < std::abs(by); ++i) {
        const float from = by < 0 ? damage - 0.01f : damage;
        const float step = from < 2.0f ? 0.25f : from < 5.0f ? 0.5f : 1.0f;
        const float next = (std::floor(from / step + 0.001f) + (by < 0 ? 0.0f : 1.0f)) * step;
        damage = std::max(0.0f, std::min(kDamageMax, next));
    }
    return damage;
}

// The next of `count` values, round the ends.
int turn(int value, int by, int count) { return ((value + by) % count + count) % count; }

const char* items_name(Items items) {
    return items == Items::None ? "None" : items == Items::Crates ? "Crates" : "Special";
}

const char* mode_name(ObstacleMode mode) {
    switch (mode) {
        case ObstacleMode::Rounds: return "Set each round";
        case ObstacleMode::Fixed: return "Stay as round 1";
        case ObstacleMode::Shuffle: return "Random each round";
        default: return "None";
    }
}

const char* centre_name(int centre) { return centre == 0 ? "Shut" : centre == 1 ? "Pedestal" : "Gun turret"; }

const char* turret_name(TurretMode mode) {
    return mode == TurretMode::Rounds ? "Set each round" : mode == TurretMode::Always ? "Every round" : "Never";
}

const char* hero_name(Hero hero) {
    switch (hero) {
        case Hero::Ratchet: return "Ratchet";
        case Hero::Clank: return "Clank";
        case Hero::GiantClank: return "Giant Clank";
        default: return "None (watch)";
    }
}

std::string plural(int count, const char* one) {
    return std::to_string(count) + " " + one + (count == 1 ? "" : "s");
}

// "4 One-Eyed Tyhrranoid, 2 Ninjabot"
std::string summary(const Round& round) {
    std::string text;
    for (const Group& group : round.groups)
        text += (text.empty() ? "" : ", ") + std::to_string(group.count) + " " + group_name(group);
    for (const Group& group : round.allies)
        text += (text.empty() ? "" : ", ") + std::to_string(group.count) + " " + group_name(group) + " on your side";
    if (text.empty()) return "Empty";
    // The planets, each once.
    std::vector<std::string> from;
    for (const Group& group : round.groups)
        if (std::find(from.begin(), from.end(), level_name(group.level)) == from.end()) from.push_back(level_name(group.level));
    for (std::size_t i = 0; i < from.size(); ++i) text += (i ? ", " : ". From ") + from[i];
    return text + ".";
}

template <class T>
void swap_to(std::vector<T>& list, int from, int by, int& cursor) {
    const int to = from + by;
    if (to < 0 || to >= static_cast<int>(list.size())) return;
    std::swap(list[static_cast<std::size_t>(from)], list[static_cast<std::size_t>(to)]);
    cursor += by;
}

// The list's first line of what was found; above it are the search and the filters.
constexpr int kFirstFound = 3;
constexpr int kSearchMax = 24;

// A name as it is searched: small letters, no apostrophes, and "tyhrranoid" the same as "tyranoid",
// which is how most will write it.
std::string plain(const std::string& text) {
    std::string out;
    for (char each : text) {
        const char c = static_cast<char>(std::tolower(static_cast<unsigned char>(each)));
        if (c == '\'') continue;
        if (!std::isalnum(static_cast<unsigned char>(c))) {
            if (!out.empty() && out.back() != ' ') out += ' ';
            continue;
        }
        if (c == 'r' && !out.empty() && out.back() == 'h') out.pop_back();
        if (c == 'h' && !out.empty() && out.back() == 'y') continue;
        if (!std::isdigit(static_cast<unsigned char>(c)) && !out.empty() && out.back() == c) continue;
        out += c;
    }
    return out;
}

// "Tiger One-Eyed Tyhrranoid"
std::string found_name(int oclass, int look) {
    Group group;
    group.oclass = oclass;
    group.look = look;
    return group_name(group);
}

// Takes the last character away, all the bytes of it.
void take_last(std::string& text) {
    while (!text.empty() && (text.back() & 0xC0) == 0x80) text.pop_back();
    if (!text.empty()) text.pop_back();
}

// How well `name` answers the words: 0 not at all, 1 has them all, 2 and each begins a word of it.
int answers(const std::vector<std::string>& words, const std::string& name, const std::string& number) {
    int best = 2;
    const std::string spaced = " " + plain(name);
    for (const std::string& word : words) {
        if (word == number || spaced.find(" " + word) != std::string::npos) continue;
        if (spaced.find(word) == std::string::npos) return 0;
        best = 1;
    }
    return best;
}

}  // namespace

Editor::Editor(Library& library, EditorHost host) : library_(library), host_(std::move(host)) {}

void Editor::open() {
    open_ = true;
    if (building_) {
        stack_.back().cursor = 0;
        return;
    }
    library_.refresh();
    if (stack_.empty()) go(Page::Library);
}

void Editor::open_on(const Entry& entry) {
    stack_.clear();
    open();
    edit(entry.challenge, entry.path);
}

void Editor::open_new() {
    stack_.clear();
    open();
    add();
}

void Editor::close() {
    if (unsaved()) save();
    open_ = false;
}

void Editor::back() {
    const Page left = stack_.back().page;
    if (left == Page::Challenge && unsaved() && !save()) return;
    if (left == Page::Library || left == Page::Build) {
        open_ = false;
        return;
    }
    stack_.pop_back();
    if (left == Page::Thing) on_thing_ = false;
    if (left == Page::Pick && new_thing_) {
        // Nobody was chosen after all.
        new_thing_ = on_thing_ = false;
        stack_.pop_back();
    }
    if (left == Page::Text && challenge_.name.empty()) challenge_.name = new_challenge().name;
    if (stack_.back().page == Page::Library) library_.refresh();
}

bool Editor::save() {
    if (challenge_.name.empty()) challenge_.name = new_challenge().name;
    try {
        path_ = library_.save(challenge_, path_);
        changed_ = false;
        saved_ = builder_.changes();
        return true;
    } catch (const std::exception& error) {
        message_ = error.what();
        return false;
    }
}

void Editor::edit(const Challenge& challenge, const std::filesystem::path& path) {
    challenge_ = challenge;
    path_ = path;
    changed_ = false;
    if (challenge_.course) builder_.begin(*challenge_.course);
    else builder_.end();
    saved_ = builder_.changes();
    go(Page::Challenge);
}

void Editor::write_text(std::string* text, int most, std::string name) {
    text_name_ = std::move(name);
    text_ = text;
    text_most_ = most;
    column_ = 0;
    go(Page::Text);
}

void Editor::ask(std::string question, std::function<void()> yes) {
    question_ = std::move(question);
    yes_ = std::move(yes);
    go(Page::Confirm);
}

void Editor::type(char c) {
    if (!typing()) return;
    if (!writing()) {
        text_ = &search_;
        text_most_ = kSearchMax;
    }
    if (c == '\b') {
        take_last(*text_);
    } else if (c >= 32 && c < 127 && static_cast<int>(text_->size()) < text_most_) {
        *text_ += c;
    } else {
        return;
    }
    if (text_ != &search_ && writing()) {
        changed_ = true;
        return;
    }
    // The search: from the first of what it finds now.
    Place& list = stack_[stack_.size() - (writing() ? 2 : 1)];
    list.cursor = found().empty() ? 0 : kFirstFound;
}

void Editor::pick(int oclass, int level, int look) {
    Group& changed = group();
    if (changed.oclass != oclass || look) changed.look = look;
    if (changed.oclass != oclass) changed.health = 0;
    changed.oclass = oclass;
    changed.level = level;
    changed.required = !ally_ && find_enemy(oclass) != nullptr && (!on_thing_ || changed.required);
    if (!on_thing_) changed_ = true;
    if (!on_thing_ && !ally_ && find_native(oclass, level)) changed.scale = 1.0f;
    changed.count = clamp(changed.count, 1, most(changed));
    // It may be the same as the new level's own, or not to be set there.
    const int health = default_health(oclass, level, ally_);
    if (health == 0 || changed.health == health) changed.health = 0;
    if (stack_.back().page == Page::Pick) stack_.pop_back();
    if (on_thing_) picked();
}

// How many of it there may be.
int Editor::most(const Group& group) {
    return on_thing_ ? 1 : ally_ ? kAllyCountMax : std::max(1, std::min(kCountMax, native_room(round(), group)));
}

void Editor::add_group(bool ally) {
    ally_ = ally;
    const int kinds = ally ? kAllyKindsMax : kGroupsMax;
    if (static_cast<int>(side().size()) >= kinds) {
        message_ = "A round has at most " + std::to_string(kinds) + (ally ? " kinds of ally." : " kinds of enemy.");
        return;
    }
    Group made;
    if (ally) {
        made.oclass = allies()[0].oclass;
        made.level = allies()[0].level;
        made.required = false;
    }
    side().push_back(made);
    group_ = static_cast<int>(side().size()) - 1;
    changed_ = true;
    go(Page::Group);
    open_list();
}

// Square: a new one of what the page lists; on the list to choose from, the search.
void Editor::add() {
    Place& place = stack_.back();
    if (place.page == Page::Library) {
        edit(new_challenge(), {});
        changed_ = true;
    } else if (place.page == Page::Rounds) {
        if (static_cast<int>(challenge_.rounds.size()) >= kRoundsMax) {
            message_ = "A challenge has at most " + std::to_string(kRoundsMax) + " rounds.";
            return;
        }
        // A copy of the round under the cursor, after it: the quick way to a longer challenge.
        const int at = clamp(place.cursor, 0, static_cast<int>(challenge_.rounds.size()));
        const Round made = at < static_cast<int>(challenge_.rounds.size())
                               ? challenge_.rounds[static_cast<std::size_t>(at)] : new_challenge().rounds[0];
        const int to = std::min(at + 1, static_cast<int>(challenge_.rounds.size()));
        challenge_.rounds.insert(challenge_.rounds.begin() + to, made);
        place.cursor = to;
        changed_ = true;
    } else if (place.page == Page::Round) {
        add_group(false);
    } else if (place.page == Page::Pick) {
        write_text(&search_, kSearchMax, "Search");
    }
}

void Editor::press(Key key) {
    if (!open_ || stack_.empty()) return;
    message_.clear();
    std::vector<Row> list = rows();
    Place& place = stack_.back();
    const int count = static_cast<int>(list.size());
    place.cursor = clamp(place.cursor, 0, std::max(0, count - 1));
    // Copied: what a row does can build the page again.
    const Row row = count ? list[static_cast<std::size_t>(place.cursor)] : Row{};
    Sound sound = Sound::None;
    switch (key) {
        case Key::Up:
        case Key::Down:
            if (count) place.cursor = turn(place.cursor, key == Key::Up ? -1 : 1, count);
            sound = Sound::Move;
            break;
        case Key::Left:
        case Key::Right:
            if (row.step) row.step(key == Key::Left ? -1 : 1);
            if (row.step) sound = row.enabled ? Sound::Move : Sound::Refuse;
            break;
        case Key::Less:
        case Key::More:
            if (row.move) row.move(key == Key::Less ? -1 : 1);
            else if (row.step) row.step(key == Key::Less ? -10 : 10);
            else if (count) place.cursor = clamp(place.cursor + (key == Key::Less ? -10 : 10), 0, count - 1);
            sound = Sound::Move;
            break;
        case Key::Choose:
            if (row.choose && row.enabled) row.choose();
            sound = row.choose && row.enabled ? Sound::Choose : Sound::Refuse;
            break;
        case Key::Add:
            add();
            sound = Sound::Choose;
            break;
        case Key::Remove:
            if (typing()) type('\b');
            else if (row.remove) row.remove();
            sound = typing() || row.remove ? Sound::Choose : Sound::Refuse;
            break;
        case Key::Back:
            back();
            sound = Sound::Choose;
            break;
    }
    if (on_thing_) commit_thing();
    if (sound != Sound::None) sound_ = sound;
}

Sound Editor::take_sound() {
    const Sound sound = sound_;
    sound_ = Sound::None;
    return sound;
}

std::vector<Editor::Row> Editor::rows() {
    switch (stack_.back().page) {
        case Page::Library: return library_rows();
        case Page::Challenge: return challenge_rows();
        case Page::Rules: return rules_rows();
        case Page::Rounds: return rounds_rows();
        case Page::Round: return round_rows();
        case Page::Group: return group_rows();
        case Page::Pick: return pick_rows();
        case Page::Text: return text_rows();
        case Page::Confirm: return confirm_rows();
        case Page::Build: return build_rows();
        case Page::Things: return things_rows();
        case Page::Thing: return thing_rows();
    }
    return {};
}

std::vector<Editor::Row> Editor::library_rows() {
    std::vector<Row> list;
    list.push_back({"New challenge", "", true, "Start one of your own.", [this] { add(); }, {}, {}, {}});
    list.push_back({"New course", "", true, "A way to go over the lava instead of rounds to win, built where it is played.",
                    [this] {
                        edit(new_course_challenge(), {});
                        changed_ = true;
                    },
                    {}, {}, {}});
    if (host_.originals && host_.original) {
        const std::vector<std::string> names = host_.originals();
        const int count = static_cast<int>(names.size());
        original_ = count ? original_ % count : 0;
        list.push_back({"Copy an arena course", count ? names[static_cast<std::size_t>(original_)] : "", count > 0,
                        count ? "One of Annihilation Nation's own, to build on: its floors, and the robots on the way." : "Only at Annihilation Nation, where they are.",
                        [this] {
                            edit(host_.original(original_), {});
                            changed_ = true;
                        },
                        [this, count](int by) {
                            if (count) original_ = ((original_ + (by > 0 ? 1 : -1)) % count + count) % count;
                        },
                        {}, {}});
    }
    list.push_back({"Import from the clipboard", "", true,
                    "Paste a challenge someone sent you as text. A file goes in the challenges folder.",
                    [this] {
                        try {
                            const Challenge pasted = parse_challenge(host_.paste ? host_.paste() : "");
                            const auto path = library_.save(pasted, {});
                            library_.refresh();
                            edit(pasted, path);
                        } catch (const std::exception& error) {
                            message_ = error.what();
                        }
                    },
                    {}, {}, {}});
    for (const Entry& entry : library_.entries()) {
        Row row;
        if (!entry.error.empty()) {
            row.label = shown(entry.path.filename());
            row.value = "Cannot be read";
            row.enabled = false;
            row.note = entry.error;
        } else {
            row.label = entry.challenge.name;
            row.value = entry.path.empty() ? "Example" : entry.challenge.course ? "Course" : plural(static_cast<int>(entry.challenge.rounds.size()), "round");
            row.note = entry.challenge.author.empty() ? entry.challenge.description
                                                      : "By " + entry.challenge.author + ". " + entry.challenge.description;
            const Entry chosen = entry;
            row.choose = [this, chosen] { edit(chosen.challenge, chosen.path); };
        }
        if (!entry.path.empty()) {
            const auto path = entry.path;
            const std::string name = row.label;
            row.remove = [this, path, name] {
                ask("Delete " + name + "?", [this, path] {
                    if (!library_.remove(path)) message_ = "The file could not be deleted.";
                    library_.refresh();
                });
            };
        }
        list.push_back(row);
    }
    return list;
}

std::vector<Editor::Row> Editor::challenge_rows() {
    const std::string wrong = problem(challenge_);
    std::vector<Row> list;
    list.push_back({"Play", "", wrong.empty(), !wrong.empty() ? wrong : challenge_.description.empty() ? "Starts the challenge." : challenge_.description,
                    [this] {
                        if (unsaved() && !save()) return;
                        const std::string refused = host_.play ? host_.play(challenge_) : "";
                        if (refused.empty()) open_ = false;
                        else message_ = refused;
                    },
                    {}, {}, {}});
    if (challenge_.course) {
        list.push_back({"Build", "", true, "In the arena's canyon, where it is played: pieces of floor, crates, and enemies and allies from any planet.",
                        [this] {
                            if (unsaved() && !save()) return;
                            message_ = host_.build ? host_.build(challenge_) : "";
                            if (!message_.empty()) return;
                            building_ = true;
                            go(Page::Build);
                            open_ = false;
                        },
                        {}, {}, {}});
        const Course& course = *challenge_.course;
        list.push_back({"What is on it", plural(static_cast<int>(course.pieces.size() + course.placed.size() + course.checkpoints.size() + 2), "thing"), true,
                        "All of it, as a list.", [this] { go(Page::Things); }, {}, {}, {}});
    } else {
        list.push_back({"Rounds", std::to_string(challenge_.rounds.size()), true, "What comes in, round by round.",
                        [this] { go(Page::Rounds); }, {}, {}, {}});
    }
    list.push_back({"Rules", "", true, challenge_.course ? "Who you are, time, lives, damage and the weapon." : "Who you are, time, damage, weapons and the obstacles.",
                    [this] { go(Page::Rules); }, {}, {}, {}});
    list.push_back({"Name", challenge_.name, true, "", [this] { write_text(&challenge_.name, kNameMax, "Name"); }, {}, {}, {}});
    list.push_back({"Author", challenge_.author, true, "", [this] { write_text(&challenge_.author, kNameMax, "Author"); }, {}, {}, {}});
    list.push_back({"Description", challenge_.description, true, challenge_.description,
                    [this] { write_text(&challenge_.description, kTextMax, "Description"); }, {}, {}, {}});
    list.push_back({"Export", "", true,
                    path_.empty() ? "Writes the challenge's file and copies it as text."
                                  : "Copies the challenge as text. Its file: " + shown(path_.filename()),
                    [this] {
                        if ((unsaved() || path_.empty()) && !save()) return;
                        const bool copied = host_.copy && host_.copy(format_challenge(challenge_));
                        message_ = (copied ? "Copied to the clipboard. File: " : "File: ") + shown(path_);
                    },
                    {}, {}, {}});
    list.push_back({"Make a copy", "", true, "A new challenge that starts as this one.",
                    [this] {
                        if (unsaved() && !save()) return;
                        path_.clear();
                        while (static_cast<int>(challenge_.name.size()) > kNameMax - 5) take_last(challenge_.name);
                        challenge_.name += " copy";
                        if (save()) message_ = "This is the copy now.";
                    },
                    {}, {}, {}});
    return list;
}

std::vector<Editor::Row> Editor::rules_rows() {
    if (challenge_.course) return course_rules_rows();
    Rules& rules = challenge_.rules;
    std::vector<Row> list;
    const bool ratchet = rules.hero == Hero::Ratchet, watched = rules.hero == Hero::None;
    // A line that switches between yes and no, whichever button it is.
    const auto flag = [&](const char* label, bool& value, const char* note, bool open = true) {
        bool* at = &value;
        const auto flip = [this, at] {
            *at = !*at;
            changed_ = true;
        };
        list.push_back({label, open ? yes_no(value) : watched ? "No hero" : "Ratchet only", open, note, flip, [flip](int) { flip(); }, {}, {}});
    };
    list.push_back({"Hero", hero_name(rules.hero), true,
                    ratchet ? "Who you play as."
                    : watched ? "Nobody: you watch the allies fight the enemies, and move the camera."
                    : rules.hero == Hero::Clank ? "Clank fights with his hands, and has four health. No weapons, no turret."
                                                : "Giant Clank has his fists and his missiles. No weapons, no turret.",
                    {},
                    [this](int by) {
                        challenge_.rules.hero = static_cast<Hero>(turn(static_cast<int>(challenge_.rules.hero), by, 4));
                        changed_ = true;
                    },
                    {}, {}});
    list.push_back({"Time limit", clock(rules.time_limit), true, "For the whole challenge. L1 and R1 step by minutes.", {},
                    [this](int by) {
                        // Ten seconds a step, a minute for the shoulder buttons.
                        const int seconds = by == -10 || by == 10 ? by * 6 : by * 10;
                        challenge_.rules.time_limit = clamp(challenge_.rules.time_limit + seconds, 0, kTimeMax);
                        changed_ = true;
                    },
                    {}, {}});
    flag("No damage", rules.no_damage, "One hit and the challenge is over.", !watched);
    flag("Health drains", rules.health_drain, "Your health runs down through the rounds.", !watched);
    flag("Weapon roulette", rules.weapon_roulette, "The arena picks your weapon, and changes it.", ratchet);
    list.push_back({"Weapon", watched ? "No hero" : !ratchet ? "Ratchet only" : rules.weapon_roulette ? "Roulette" : weapon_name(rules.weapon),
                    ratchet && !rules.weapon_roulette,
                    "The only weapon allowed. When its ammo runs out the challenge is lost.", {},
                    [this](int by) {
                        const auto& all = weapons();
                        int at = 0;
                        for (std::size_t i = 0; i < all.size(); ++i)
                            if (all[i].item == challenge_.rules.weapon) at = static_cast<int>(i);
                        challenge_.rules.weapon = all[static_cast<std::size_t>(turn(at, by, static_cast<int>(all.size())))].item;
                        changed_ = true;
                    },
                    {}, {}});
    list.push_back({"Machine gun turret", ratchet ? turret_name(rules.turret) : watched ? "No hero" : "Ratchet only", ratchet, "The turret the arena's middle raises.", {},
                    [this](int by) {
                        challenge_.rules.turret = static_cast<TurretMode>(turn(static_cast<int>(challenge_.rules.turret), by, 3));
                        changed_ = true;
                    },
                    {}, {}});
    list.push_back({"Obstacles", mode_name(rules.obstacles), true, "Whether the arena's hazards change between rounds.", {},
                    [this](int by) {
                        challenge_.rules.obstacles =
                            static_cast<ObstacleMode>(turn(static_cast<int>(challenge_.rules.obstacles), by, 4));
                        changed_ = true;
                    },
                    {}, {}});
    list.push_back({"Enemies at once", std::to_string(rules.max_alive), true,
                    watched ? "And as many allies: the rest of a round wait their turn."
                            : "Of other levels' enemies: the rest of a round wait their turn. The arena's own are not counted.", {},
                    [this](int by) {
                        challenge_.rules.max_alive = clamp(challenge_.rules.max_alive + by, 1, kAliveMax);
                        changed_ = true;
                    },
                    {}, {}});
    return list;
}

std::vector<Editor::Row> Editor::rounds_rows() {
    std::vector<Row> list;
    for (int i = 0; i < static_cast<int>(challenge_.rounds.size()); ++i) {
        Row row;
        row.label = "Round " + std::to_string(i + 1);
        const int enemies = enemy_count(challenge_.rounds[static_cast<std::size_t>(i)]);
        row.value = std::to_string(enemies) + (enemies == 1 ? " enemy" : " enemies");
        row.note = summary(challenge_.rounds[static_cast<std::size_t>(i)]);
        row.choose = [this, i] {
            round_ = i;
            go(Page::Round);
        };
        row.remove = [this, i] {
            ask("Delete round " + std::to_string(i + 1) + "?", [this, i] {
                challenge_.rounds.erase(challenge_.rounds.begin() + i);
                changed_ = true;
            });
        };
        row.move = [this, i](int by) {
            swap_to(challenge_.rounds, i, by, stack_.back().cursor);
            changed_ = true;
        };
        list.push_back(row);
    }
    if (list.empty())
        list.push_back({"Add a round", "", true, "", [this] { add(); }, {}, {}, {}});
    return list;
}

// The groups of one side of the round.
void Editor::add_groups(std::vector<Row>& list, bool ally) {
    const std::vector<Group>& groups = ally ? round().allies : round().groups;
    for (int i = 0; i < static_cast<int>(groups.size()); ++i) {
        const Group& each = groups[static_cast<std::size_t>(i)];
        Row row;
        row.label = group_name(each);
        row.friendly = ally;
        row.value = "x" + std::to_string(each.count);
        row.note = std::string(ally ? "On your side. From " : "From ") + level_name(each.level) +
                   (each.delay ? ", after " + plural(each.delay, "second") : std::string()) + ".";
        row.choose = [this, i, ally] {
            ally_ = ally;
            group_ = i;
            go(Page::Group);
        };
        row.step = [this, i, ally](int by) {
            ally_ = ally;
            Group& changed = side()[static_cast<std::size_t>(i)];
            changed.count = clamp(changed.count + by, 1, most(changed));
            changed_ = true;
        };
        row.remove = [this, i, ally] {
            ally_ = ally;
            side().erase(side().begin() + i);
            changed_ = true;
        };
        list.push_back(row);
    }
}

std::vector<Editor::Row> Editor::round_rows() {
    std::vector<Row> list;
    Round& here = round();
    add_groups(list, false);
    list.push_back({"Add an enemy", "", true, "From any planet: a round can mix as many as you like.", [this] { add_group(false); }, {}, {}, {}});
    add_groups(list, true);
    list.push_back({"Add an ally", "", true, "Someone on your side. They come in beside you and stay for the rest of the challenge.",
                    [this] { add_group(true); }, {}, {}, {}, true});
    list.push_back({"Items", items_name(here.items), true, "What the arena's machines throw in at the start of the round.", {},
                    [this](int by) {
                        round().items = static_cast<Items>(turn(static_cast<int>(round().items), by, 3));
                        changed_ = true;
                    },
                    {}, {}});
    // The obstacles are the round's own only when the rules say so.
    const ObstacleMode mode = challenge_.rules.obstacles;
    const bool own = mode == ObstacleMode::Rounds || (mode == ObstacleMode::Fixed && round_ == 0);
    const std::string note = own ? "" : std::string("The rules say: ") + mode_name(mode) + ".";
    const auto changes = [this, own](auto change) {
        return [this, own, change](int by) {
            if (!own) return;
            change(round().obstacles, by);
            changed_ = true;
        };
    };
    list.push_back({"Middle", centre_name(here.obstacles.centre), own, note, {},
                    changes([](Obstacles& o, int by) { o.centre = turn(o.centre, by, 3); }), {}, {}});
    list.push_back({"Spinning traps", here.obstacles.inner ? "Up" : "Down", own, note, {},
                    changes([](Obstacles& o, int) { o.inner = !o.inner; }), {}, {}});
    list.push_back({"Shock traps", here.obstacles.outer ? "Up" : "Down", own, note, {},
                    changes([](Obstacles& o, int) { o.outer = !o.outer; }), {}, {}});
    return list;
}

std::vector<Editor::Row> Editor::group_rows() {
    Group& here = group();
    const bool native = !on_thing_ && !ally_ && find_native(here.oclass, here.level) != nullptr;
    std::vector<Row> list;
    list.push_back({ally_ ? "Ally" : "Enemy", class_name(here.oclass), true, std::string(class_kind(here.oclass)) + ", class " + class_number(here.oclass) + ".",
                    [this] { open_list(); }, {}, {}, {}});
    const auto levels = levels_with(here.oclass);
    list.push_back({"From", level_name(here.level), true,
                    levels.size() > 1 ? "The level it is taken from: its strength and looks are that level's." : "", {},
                    [this, levels](int by) {
                        const auto at = std::find(levels.begin(), levels.end(), group().level) - levels.begin();
                        pick(group().oclass, levels[static_cast<std::size_t>(
                                                 turn(static_cast<int>(at), by, static_cast<int>(levels.size())))]);
                    },
                    {}, {}});
    const auto looks = looks_of(here.oclass);
    if (!looks.empty()) {
        const Look* look = find_look(here.oclass, here.look);
        list.push_back({"Look", look ? look->name : "As the game has it", true,
                        native ? "The arena's fighters come in two colours." : "The game changes some enemies with the planet and the story: here you choose.",
                        {},
                        [this, looks](int by) {
                            // Before the first: the game's choice.
                            int at = 0;
                            for (std::size_t i = 0; i < looks.size(); ++i)
                                if (looks[i].oclass == group().look) at = static_cast<int>(i) + 1;
                            at = turn(at, by, static_cast<int>(looks.size()) + 1);
                            group().look = at == 0 ? 0 : looks[static_cast<std::size_t>(at) - 1].oclass;
                            changed_ = true;
                        },
                        {}, {}});
    }
    if (!on_thing_)
        list.push_back({"How many", std::to_string(here.count), true,
                    native ? "The arena has room for " + std::to_string(native_room(round(), here)) + " of them this round." : "", {},
                    [this](int by) {
                        Group& changed = group();
                        changed.count = clamp(changed.count + by, 1, most(changed));
                        changed_ = true;
                    },
                    {}, {}});
    if (const int health = default_health(here.oclass, here.level, ally_); health != 0)
        list.push_back({"Health", std::to_string(here.health ? here.health : health), true,
                        here.health ? "The game gives it " + std::to_string(health) + ": choose this to put that back."
                                    : "As the game has it.",
                        [this] {
                            group().health = 0;
                            changed_ = true;
                        },
                        [this, health](int by) {
                            const int now = step_health(group().health ? group().health : health, by, health);
                            group().health = now == health ? 0 : now;
                            changed_ = true;
                        },
                        {}, {}});
    // Company does not fight.
    if (const Ally* known = ally_ ? find_ally(here.oclass) : nullptr; !known || known->fights) {
        char damage[16];
        std::snprintf(damage, sizeof damage, "x%.2f", static_cast<double>(here.damage));
        list.push_back({"Damage", here.damage == 0.0f ? "None" : damage, true,
                        here.damage == 1.0f ? "Of all its attacks, near and far, against what the game has."
                                            : "Of all its attacks, against what the game has: choose this to put that back.",
                        [this] {
                            group().damage = 1.0f;
                            changed_ = true;
                        },
                        [this](int by) {
                            group().damage = step_damage(group().damage, by);
                            changed_ = true;
                        },
                        {}, {}});
    }
    const std::string own = native ? "The arena's own fighters come as the arena sends them." : "";
    if (!on_thing_)
        list.push_back({"Comes after", here.delay && !native ? plural(here.delay, "second") : "At once", !native, own, {},
                    [this, native](int by) {
                        if (native) return;
                        group().delay = clamp(group().delay + by, 0, kDelayMax);
                        changed_ = true;
                    },
                    {}, {}});
    char scale[16];
    std::snprintf(scale, sizeof scale, "x%.2f", static_cast<double>(here.scale));
    list.push_back({"Size", scale, !native, own, {},
                    [this, native](int by) {
                        if (native) return;
                        const int quarters = clamp(static_cast<int>(std::lround(group().scale * 20.0f)) + by, 5, 80);
                        group().scale = static_cast<float>(quarters) / 20.0f;
                        changed_ = true;
                    },
                    {}, {}});
    if (ally_) return list;
    const auto flip = [this, native] {
        if (native) return;
        group().required = !group().required;
        changed_ = true;
    };
    list.push_back({"Must be defeated", yes_no(here.required || native), !native,
                    native ? own : on_thing_ ? "Whether the finish waits until it is." : "No for scenery, or anything that cannot be destroyed: the round would never end.", flip,
                    [flip](int) { flip(); }, {}, {}});
    return list;
}

// The list, on the one the group has now.
void Editor::open_list() {
    search_.clear();
    const Group& here = group();
    int cursor = 0;
    for (std::size_t i = 0; i < found().size() && !cursor; ++i)
        if (found()[i].oclass == here.oclass) cursor = static_cast<int>(i) + kFirstFound;
    go(Page::Pick, cursor);
}

// What the search and the filters leave: the tried ones first, then by how well they answer.
const std::vector<Editor::Found>& Editor::found() {
    const bool object = on_thing_ && thing_.what == Thing::What::Piece;
    const std::string wanted = std::to_string(object) + std::to_string(ally_) + ' ' + std::to_string(show_) + ' ' + std::to_string(planet_) + ' ' + search_;
    if (wanted == found_for_) return found_;
    found_for_ = wanted;
    found_.clear();

    std::vector<std::string> words;
    std::istringstream text(plain(search_));
    for (std::string word; text >> word;) words.push_back(word);
    const std::string kind = show_ > 1 ? class_kinds()[static_cast<std::size_t>(show_) - 2] : "";
    std::vector<Found> begins, has;
    // `value` is what the line says of it, "" for the level it is taken from.
    const auto offer = [&](int oclass, int level, bool tried, const std::string& value) {
        if (!kind.empty() && kind != class_kind(oclass)) return;
        if (planet_) {
            if (!has_class(oclass, planet_)) return;
            level = planet_;
        }
        const auto look_at = [&](int look) {
            const std::string name = found_name(oclass, look);
            const int good = answers(words, name + " " + class_kind(oclass), plain(class_number(look ? look : oclass)));
            if (good) (tried ? found_ : good == 2 ? begins : has).push_back({oclass, level, look, tried, name, value.empty() ? level_name(level) : value});
        };
        look_at(0);
        // A look is on the enemy's own page, unless it is looked for.
        if (!words.empty())
            for (const Look& look : looks_of(oclass)) look_at(look.oclass);
    };
    if (object) {
        for (int oclass : classes()) offer(oclass, levels_with(oclass).front(), true, class_kind(oclass));
    } else if (ally_) {
        for (const Ally& ally : allies()) offer(ally.oclass, ally.level, true, ally.fights ? "Fights" : "Company");
        for (const Enemy& enemy : enemies())
            if (fights_beside(enemy.oclass)) offer(enemy.oclass, enemy.level, true, "");
    } else
        for (const Enemy& enemy : enemies()) offer(enemy.oclass, enemy.level, true, enemy.boss ? "Boss" : "");
    // A search goes through everything, whatever is shown without one.
    if (!object && (show_ > 0 || !words.empty()))
        for (int oclass : classes())
            if (find_enemy(oclass) == nullptr && !(ally_ && (find_ally(oclass) != nullptr || sides_with_nobody(oclass))))
                offer(oclass, levels_with(oclass).front(), false, class_kind(oclass));
    found_.insert(found_.end(), begins.begin(), begins.end());
    found_.insert(found_.end(), has.begin(), has.end());
    return found_;
}

std::vector<Editor::Row> Editor::pick_rows() {
    std::vector<Row> list;
    list.reserve(found().size() + kFirstFound + 1);
    list.push_back({"Search", search_.empty() ? "Type a name" : search_, true,
                    "Type on the keyboard, or press \x10 for the letters. It looks through every moby, by name, look, kind or class.",
                    [this] { write_text(&search_, kSearchMax, "Search"); }, {}, {}, {}});
    const std::string shown = show_ == 0 ? "Tried here" : show_ == 1 ? "Everything" : class_kinds()[static_cast<std::size_t>(show_) - 2];
    list.push_back({"Show", shown, true, "Those that are known to work here, everything there is, or one kind.", {},
                    [this](int by) {
                        show_ = turn(show_, by > 0 ? 1 : -1, static_cast<int>(class_kinds().size()) + 2);
                    },
                    {}, {}});
    list.push_back({"Planet", planet_ ? level_name(planet_) : "Any", true, "Only what this level has.", {},
                    [this](int by) {
                        const auto& all = campaign_levels();
                        int at = 0;
                        for (std::size_t i = 0; i < all.size(); ++i)
                            if (all[i] == planet_) at = static_cast<int>(i) + 1;
                        at = turn(at, by > 0 ? 1 : -1, static_cast<int>(all.size()) + 1);
                        planet_ = at ? all[static_cast<std::size_t>(at) - 1] : 0;
                    },
                    {}, {}});
    for (const Found& each : found()) {
        Row row;
        row.label = each.name;
        row.value = each.value;
        row.choose = [this, oclass = each.oclass, level = each.level, look = each.look] { pick(oclass, level, look); };
        list.push_back(std::move(row));
    }
    // Only the line under the cursor shows its note.
    const std::size_t at = static_cast<std::size_t>(std::max(0, stack_.back().cursor));
    if (at >= kFirstFound && at < list.size()) {
        const Found& each = found()[at - kFirstFound];
        std::string& note = list[at].note;
        note = !each.tried ? "Not tried here: it may only stand there. " : each.level == kArenaLevel ? "The arena's own. " : "";
        note += std::string("From ") + level_name(each.level);
        const std::size_t others = levels_with(each.oclass).size() - 1;
        if (others) note += " and " + plural(static_cast<int>(others), "other level");
        note += ".";
        const std::vector<Look> looks = each.look ? std::vector<Look>{} : looks_of(each.oclass);
        for (std::size_t i = 0; i < looks.size(); ++i) note += (i ? ", " : " Looks: ") + std::string(looks[i].name);
    }
    if (found().empty())
        list.push_back({"Nothing found", "", false, search_.empty() ? "Show everything, or another planet." : "No moby has all of that in its name.", {}, {}, {}, {}});
    return list;
}

std::vector<Editor::Row> Editor::text_rows() {
    std::vector<Row> list;
    for (int i = 0; i < kLetterRows; ++i) {
        const std::string& letters = kLetters[i];
        const int column = std::min(column_, static_cast<int>(letters.size()) - 1);
        Row row;
        row.label = letters;
        const char letter = letters[static_cast<std::size_t>(column)];
        row.choose = [this, letter] { type(letter); };
        const int size = static_cast<int>(letters.size());
        row.step = [this, column, size](int by) { column_ = turn(column, by > 0 ? 1 : -1, size); };
        list.push_back(row);
    }
    list.push_back({"Done", "", true, "", [this] { back(); }, {}, {}, {}});
    if (text_ == &search_) {
        // What it finds, while it is written.
        const std::size_t count = found().size();
        std::string note = search_.empty() ? "A name, a look, a kind or a class." : count ? std::to_string(count) + " found: " : "Nothing found.";
        for (std::size_t i = 0; !search_.empty() && i < std::min<std::size_t>(count, 5); ++i) note += (i ? ", " : "") + found()[i].name;
        for (Row& row : list) row.note = note;
    }
    return list;
}

std::vector<Editor::Row> Editor::confirm_rows() {
    return {{"No", "", true, "", [this] { back(); }, {}, {}, {}},
            {"Yes", "", true, "",
             [this] {
                 // Off the page first: what is asked for may open another.
                 const auto yes = yes_;
                 stack_.pop_back();
                 yes();
             },
             {}, {}, {}}};
}

std::string Editor::title() {
    switch (stack_.back().page) {
        case Page::Library: return "Annihilation Creator";
        case Page::Challenge: return challenge_.name;
        case Page::Rules: return "Rules";
        case Page::Rounds: return "Rounds";
        case Page::Round: return "Round " + std::to_string(round_ + 1);
        case Page::Build: return "Building";
        case Page::Things: return "What is on it";
        case Page::Thing: return thing_name(thing_);
        case Page::Group: return "Round " + std::to_string(round_ + 1) + (ally_ ? ": ally" : ": enemy");
        case Page::Pick: return on_thing_ && thing_.what == Thing::What::Piece ? "Choose an object" : ally_ ? "Choose an ally" : "Choose an enemy";
        case Page::Text: return text_name_;
        case Page::Confirm: return "Are you sure?";
    }
    return "";
}

View Editor::view() {
    const Exact exact;
    View view;
    if (!open_ || stack_.empty()) return view;
    std::vector<Row> list = rows();
    Place& place = stack_.back();
    place.cursor = clamp(place.cursor, 0, std::max(0, static_cast<int>(list.size()) - 1));
    view.title = title();
    view.cursor = place.cursor;
    if (!list.empty()) view.note = list[static_cast<std::size_t>(place.cursor)].note;
    if (!message_.empty()) view.note = message_;

    const Row row = list.empty() ? Row{} : list[static_cast<std::size_t>(place.cursor)];
    const bool choose = row.choose && row.enabled, step = row.step && row.enabled;
    if (place.page == Page::Confirm) view.question = question_;
    if (place.page == Page::Pick && place.cursor >= kFirstFound && !found().empty())
        view.place = std::to_string(place.cursor - kFirstFound + 1) + " of " + std::to_string(found().size());
    if (place.page == Page::Text) {
        view.written = *text_;
        view.letters.assign(std::begin(kLetters), std::end(kLetters));
        view.column = column_;
    }
    // The buttons as the game draws them (OPENRAC_UI_CROSS ... OPENRAC_UI_R1).
    const auto hint = [&view](const char* text) { view.hint += (view.hint.empty() ? "" : "   ") + std::string(text); };
    if (keyboard_ && typing()) {
        // The letters are the text's here, whatever button they are elsewhere.
        if (writing()) {
            hint("Backspace: delete");
            view.right = "Enter: Done";
        } else {
            if (choose) view.left = "Enter: OK";
            view.right = "Esc: Back";
            hint("Type to search");
            if (step) hint("Left/Right: change");
        }
    } else {
        if (choose) view.left = place.page == Page::Text ? "\x10 Type" : "\x10 Select";
        if (place.page == Page::Library) view.middle = "\x13 New";
        if (place.page == Page::Rounds || place.page == Page::Round) view.middle = "\x13 " "Add";
        if (place.page == Page::Pick) view.middle = "\x13 Search";
        view.right = place.page == Page::Text ? "\x12 " "Done" : "\x12 " "Back";
        if (step && place.page != Page::Text) hint("Left/Right: change");
        if (row.move) hint("\x14 \x15 move");
        if (place.page == Page::Pick && !row.step && search_.empty()) hint("\x14 \x15 page");
        if (row.remove || place.page == Page::Text || (place.page == Page::Pick && !search_.empty())) hint("\x11 " "delete");
    }
    view.lines.reserve(list.size());
    for (Row& each : list) view.lines.push_back({std::move(each.label), std::move(each.value), each.enabled, each.friendly});
    return view;
}

}  // namespace annihilation
