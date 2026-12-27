// Numbers in text. The game has every sum rounded towards 0, as its console did: 7.98 was written as
// 7.9799999999999995. While one of these is there, they are rounded to the nearest.
#pragma once

#include <cfenv>

namespace annihilation {

class Exact {
public:
    Exact() { std::fesetround(FE_TONEAREST); }
    ~Exact() { std::fesetround(before_); }
    Exact(const Exact&) = delete;
    Exact& operator=(const Exact&) = delete;

private:
    int before_ = std::fegetround();
};

}  // namespace annihilation
