#include "music.hpp"

#include <algorithm>

#include "catalogue.hpp"

namespace annihilation {

const std::vector<Tune>& tunes() {
    // From each level's own table, which the game reads with the level (from 0x7A04 of its header on), and named
    // as the disc names them. "!" is the silence that Marcadia has as a piece of music.
    static const std::vector<Tune> all{
        {4, 4, "!", 832295, 104240, 504080},
        {1, 1, "", 767403, 121056, 2975712},
        {1, 2, "battlefield", 770429, 387776, 2733312},
        {2, 1, "", 778749, 196784, 3147024},
        {2, 2, "2", 782017, 161376, 2983760},
        {3, 1, "", 788635, 250368, 3003232},
        {3, 2, "combat", 791815, 179280, 3046480},
        {3, 3, "VR arena", 794967, 190576, 3047888},
        {3, 4, "infiltrator", 798133, 220688, 1206672},
        {4, 1, "", 822931, 179280, 2956880},
        {4, 2, "interior", 825995, 189104, 3213088},
        {4, 3, "2", 829319, 166928, 2878096},
        {5, 1, "", 838757, 183360, 2932448},
        {5, 2, "interior", 841801, 172896, 3110480},
        {6, 1, "", 854132, 229184, 3207360},
        {7, 1, "the menu", 858507, 103488, 1757248},
        {7, 2, "the canyon", 860327, 176672, 3084768},
        {7, 3, "the arena", 863515, 171664, 2916848},
        {7, 4, "bosses", 866533, 171664, 3088432},
        {8, 1, "", 897126, 179296, 3315280},
        {9, 1, "interior", 902694, 186176, 2977568},
        {9, 2, "exterior", 907180, 179296, 3046480},
        {9, 3, "miniboss", 910332, 170448, 3066672},
        {10, 1, "", 913694, 264080, 3072080},
        {11, 1, "", 928814, 230480, 2995280},
        {11, 2, "small moons", 931966, 205104, 2870320},
        {12, 1, "", 938212, 171664, 2916848},
        {13, 1, "backlot", 946017, 179280, 3046464},
        {13, 2, "gravity boots", 949169, 179280, 3046464},
        {14, 1, "", 954063, 161360, 3064400},
        {14, 2, "interior", 957215, 159248, 2864912},
        {16, 1, "", 960441, 179280, 3673680},
        {17, 1, "", 964562, 121040, 3024080},
        {18, 1, "", 967760, 172880, 3110480},
        {19, 1, "", 980621, 179280, 2867280},
        {20, 1, "", 991449, 125216, 2940672},
        {21, 1, "gravity boots", 999666, 168080, 3192080},
        {21, 2, "Courtney Gears", 1002950, 83520, 2709968},
        {22, 1, "", 1008653, 87744, 3111744},
        {23, 1, "", 1013373, 230480, 2880080},
        {24, 1, "", 1026728, 179280, 3046480},
        {26, 1, "", 1031474, 182944, 2925808},
        {27, 1, "", 1043503, 220016, 3079056},
        {28, 1, "", 1046851, 201680, 3225680},
        {29, 1, "", 1050325, 159248, 3024080},
        {30, 1, "victory", 1065501, 90656, 277296},
        {31, 1, "", 1065987, 179280, 1792080},
        {31, 2, "boss", 1067915, 86496, 2678496},
        {32, 1, "", 1076639, 172880, 1728080},
        {32, 2, "boss", 1078859, 138320, 1658960},
        {33, 1, "", 1081770, 134480, 1478480},
        {34, 1, "", 1084234, 179280, 1971280},
        {35, 1, "", 1089710, 179280, 1523280},
        {36, 1, "", 1095333, 171664, 2916848},
        {36, 2, "boss", 1098351, 151280, 1814480},
    };
    return all;
}

const Tune* find_tune(const Music& music) {
    const int index = music_index(music);
    return index > 0 ? &tunes()[static_cast<std::size_t>(index - 1)] : nullptr;
}

std::string music_name(const Music& music) {
    const Tune* tune = find_tune(music);
    if (!tune) return "The arena's own";
    if (*tune->name == '!') return "No music";
    const bool numbered = *tune->name >= '0' && *tune->name <= '9';
    return level_name(tune->planet) + std::string(*tune->name ? numbered ? " " : ", " : "") + tune->name;
}

std::vector<std::string> music_names() {
    std::vector<std::string> names;
    for (int i = 0; i <= static_cast<int>(tunes().size()); ++i) names.push_back(music_name(music_at(i)));
    return names;
}

int music_index(const Music& music) {
    const auto at = std::find_if(tunes().begin(), tunes().end(), [&](const Tune& each) { return each.planet == music.planet && each.track == music.track; });
    return at == tunes().end() ? 0 : static_cast<int>(at - tunes().begin()) + 1;
}

Music music_at(int index) {
    if (index <= 0 || index > static_cast<int>(tunes().size())) return {};
    const Tune& tune = tunes()[static_cast<std::size_t>(index - 1)];
    return {tune.planet, tune.track};
}

}  // namespace annihilation
