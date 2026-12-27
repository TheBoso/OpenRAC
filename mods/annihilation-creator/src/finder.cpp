#include "finder.hpp"

#include <cctype>
#include <sstream>

#include "catalogue.hpp"
#include "group.hpp"

namespace annihilation {
namespace {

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

std::string found_name(int oclass, int look) {
    Group group;
    group.oclass = oclass;
    group.look = look;
    return group_name(group);
}

std::string show_name(int show) { return show == 0 ? "Tried here" : show == 1 ? "Everything" : class_kinds()[static_cast<std::size_t>(show) - 2]; }

int show_count() { return static_cast<int>(class_kinds().size()) + 2; }

std::vector<Found> find_mobys(const Search& search) {
    const bool object = search.what == Search::For::Objects, ally = search.what == Search::For::Allies;
    std::vector<Found> found;
    std::vector<std::string> words;
    std::istringstream text(plain(search.text));
    for (std::string word; text >> word;) words.push_back(word);
    const std::string kind = search.show > 1 ? class_kinds()[static_cast<std::size_t>(search.show) - 2] : "";
    std::vector<Found> begins, has;
    // `value` is what the line says of it, "" for the level it is taken from.
    const auto offer = [&](int oclass, int level, bool tried, const std::string& value) {
        if (!kind.empty() && kind != class_kind(oclass)) return;
        if (search.planet) {
            if (!has_class(oclass, search.planet)) return;
            level = search.planet;
        }
        const auto look_at = [&](int look) {
            const std::string name = found_name(oclass, look);
            const int good = answers(words, name + " " + class_kind(oclass), plain(class_number(look ? look : oclass)));
            if (good) (tried ? found : good == 2 ? begins : has).push_back({oclass, level, look, tried, name, value.empty() ? level_name(level) : value});
        };
        look_at(0);
        // A look is on the enemy's own page, unless it is looked for.
        if (!words.empty())
            for (const Look& look : looks_of(oclass)) look_at(look.oclass);
    };
    if (object) {
        for (int oclass : classes()) offer(oclass, levels_with(oclass).front(), true, class_kind(oclass));
    } else if (ally) {
        for (const Ally& each : allies()) offer(each.oclass, each.level, true, each.fights ? "Fights" : "Company");
        for (const Enemy& enemy : enemies())
            if (fights_beside(enemy.oclass)) offer(enemy.oclass, enemy.level, true, "");
    } else
        for (const Enemy& enemy : enemies()) offer(enemy.oclass, enemy.level, true, enemy.boss ? "Boss" : "");
    // A search goes through everything, whatever is shown without one.
    if (!object && (search.show > 0 || !words.empty()))
        for (int oclass : classes())
            if (find_enemy(oclass) == nullptr && !(ally && (find_ally(oclass) != nullptr || sides_with_nobody(oclass))))
                offer(oclass, levels_with(oclass).front(), false, class_kind(oclass));
    found.insert(found.end(), begins.begin(), begins.end());
    found.insert(found.end(), has.begin(), has.end());
    return found;
}

}  // namespace annihilation
