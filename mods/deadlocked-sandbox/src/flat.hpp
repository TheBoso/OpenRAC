// The flat map in the running game: the level's ground, buildings and everybody in it are put away, and the field is
// where the hero stands (field.hpp). The sky stays. The level is as it was when it is left.
#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <openrac/mod.hpp>
#include <string>
#include <utility>
#include <vector>

#include "geometry.hpp"

namespace sandbox {

class Flat {
public:
    // `own`: a folder of the mod's. `theirs`: whether a moby is the level's own.
    Flat(openrac::Mod& mod, std::filesystem::path own, std::function<bool(int)> theirs) : mod_(mod), own_(std::move(own)), theirs_(std::move(theirs)) {}

    bool on() const { return on_; }
    // The field with its middle there. What was wrong, "" for nothing.
    std::string enter(const Vec& middle);
    void leave();
    void tick();
    // The level is gone, and all of this with it.
    void forget();

private:
    struct Away {
        int oclass;
        std::uint16_t mode;
        openrac::gaddr hits, update;
        bool stopped;
    };
    void put_away(int slot);
    void seat();

    openrac::Mod& mod_;
    std::filesystem::path own_;
    std::function<bool(int)> theirs_;
    bool on_ = false;
    int prop_ = -1;
    openrac::gaddr ground_ = 0;
    std::vector<std::pair<openrac::gaddr, std::uint32_t>> changed_;   // where, and what was there
    std::map<int, Away> away_;
};

}  // namespace sandbox
