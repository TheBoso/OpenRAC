// The music a challenge has: any of the disc's levels', by the level it is from.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace annihilation {

// What a challenge asks for. With no planet it is what the arena plays by itself.
struct Music {
    int planet = 0;
    int track = 1;      // of that planet's, from 1

    bool operator==(const Music& other) const { return planet == other.planet && (planet == 0 || track == other.track); }
    bool operator!=(const Music& other) const { return !(*this == other); }
};

// Where the PAL disc has a piece of music: its opening for the left ear from `sector` on and then for the
// right, and after them what is repeated, as it is left and right.
struct Tune {
    int planet, track;
    const char* name;                   // where on the planet it plays, "" for all over
    std::int32_t sector;
    std::int32_t opening, repeated;     // the bytes of one ear's
};

// All of them, by level. Music that several levels share is with the first.
const std::vector<Tune>& tunes();
// Null for the arena's own, and for what there is none of.
const Tune* find_tune(const Music& music);
// "Marcadia, interior"
std::string music_name(const Music& music);
// The arena's own first, then tunes(): the lists to choose from.
std::vector<std::string> music_names();
int music_index(const Music& music);
Music music_at(int index);

}  // namespace annihilation
