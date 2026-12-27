// Finding a moby to put in, among all that the campaign has: by name, look, kind, number and planet.
#pragma once

#include <string>
#include <vector>

namespace annihilation {

struct Search {
    enum class For { Enemies, Allies, Objects };
    For what = For::Enemies;
    std::string text;
    int show = 0;    // 0 the tried ones, 1 everything, then the kinds of catalogue.hpp's class_kinds
    int planet = 0;  // a level, 0 for any

    bool operator==(const Search& o) const { return what == o.what && text == o.text && show == o.show && planet == o.planet; }
};

struct Found {
    int oclass;
    int level;
    int look;                 // 0: none asked for
    bool tried;               // known to fight here, or to stand by the hero
    std::string name, value;  // and what the line says of it
};

// The tried ones first, then by how well they answer. A search with a text goes through everything.
std::vector<Found> find_mobys(const Search& search);
// "Tried here", "Everything", or a kind.
std::string show_name(int show);
int show_count();
// "Tiger One-Eyed Tyhrranoid"
std::string found_name(int oclass, int look);

}  // namespace annihilation
