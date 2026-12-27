// Some of one class of moby, taken from a level, and how strong they are: what a round sends in and what
// waits on a course.
#pragma once

#include <string>

namespace annihilation {

// Some of one class, taken from a level.
struct Group {
    int oclass = 0x16BD;
    int level = 4;
    int count = 1;
    int delay = 0;          // seconds after the round starts
    float scale = 1.0f;     // times its own size
    int health = 0;         // 0: its own (catalogue.hpp, default_health)
    float damage = 1.0f;    // times what its attacks do
    int look = 0;           // the class whose look it has (catalogue.hpp, Look), 0 as the game has it
    bool required = true;   // the round waits for them to die

    bool operator==(const Group& o) const {
        return oclass == o.oclass && level == o.level && count == o.count && delay == o.delay && scale == o.scale && health == o.health &&
               damage == o.damage && look == o.look && required == o.required;
    }
};

// "Tiger One-Eyed Tyhrranoid"
std::string group_name(const Group& group);

}  // namespace annihilation
