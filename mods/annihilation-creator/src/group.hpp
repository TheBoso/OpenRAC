// Some of one class of moby, taken from a level, and how strong they are: what a round sends in and what
// waits on a course.
#pragma once

#include <string>
#include <vector>

namespace annihilation {

inline constexpr int kCrewKindsMax = 6;      // that a dropship brings,
inline constexpr int kCrewMax = 20;          // and all of them, at a time
inline constexpr int kLoadsMax = 20;         // how often it brings them
inline constexpr int kLoads = 3;             // when nobody says

// Some of one class, taken from a level.
struct Group {
    int oclass = 0x16BD;
    int level = 4;
    int count = 1;
    int delay = 0;          // seconds after the round starts; on a course after it could come, each time
    float scale = 1.0f;     // times its own size
    int health = 0;         // 0: its own (catalogue.hpp, default_health)
    float damage = 1.0f;    // times what its attacks do
    int look = 0;           // the class whose look it has (catalogue.hpp, Look), 0 as the game has it
    bool required = true;   // the round waits for them to die
    // Of a dropship: whom it lets down, by kind, and with none its usual crew; how often; and whether it leaves
    // when that is done.
    std::vector<Group> crew;
    int loads = kLoads;
    bool leaves = false;

    bool operator==(const Group& o) const {
        return oclass == o.oclass && level == o.level && count == o.count && delay == o.delay && scale == o.scale && health == o.health &&
               damage == o.damage && look == o.look && required == o.required && crew == o.crew && loads == o.loads && leaves == o.leaves;
    }
};

// "Tiger One-Eyed Tyhrranoid"
std::string group_name(const Group& group);

// Whether it lets others down (catalogue.hpp: 0x1A90), and whether this one can be let down: no boss, and nothing that flies in itself.
bool brings_crew(int oclass);
bool rides_along(int oclass);
// Who comes with a dropship: its own crew or the usual one, each kind once or, with `each`, one by one, and a different kind each time.
std::vector<Group> crew_of(const Group& ship);
std::vector<Group> crew_one_by_one(const Group& ship);
// How many have to be defeated for one that has to be: itself, unless it leaves, and all whom it brings.
int heads_of(const Group& group);

}  // namespace annihilation
