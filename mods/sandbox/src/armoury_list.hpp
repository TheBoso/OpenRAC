// A weapon or a gadget the hero can have. No game in here.
#pragma once

#include <string>

namespace sandbox {

struct Arm {
    int item = 0;
    int oclass = 0;        // the moby it is in the hero's hand
    bool weapon = false;   // or a gadget
    int levels = 1;        // how many a weapon goes up through
    std::string name, note;
};

}  // namespace sandbox
