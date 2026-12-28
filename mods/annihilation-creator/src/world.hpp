// Another planet where the canyon is: all that is to be seen of it, its sky and its air, and its ground to
// stand on. It is where it is on its own level, and the course starts where its hero does. What the canyon
// has is out of the way for as long, and there again after it.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <openrac/mod.hpp>
#include <string>
#include <vector>

#include "area.hpp"
#include "scenery.hpp"

namespace annihilation {

class World {
public:
    World(openrac::Mod& mod, Scenery& scenery) : mod_(mod), scenery_(scenery) {}

    // Whether this OpenRAC can do it.
    bool works() const { return mod_.has_level_hide(); }
    // Gets a planet ready, 0 for the canyon, a part of it each time: true once it is, or problem() says why not.
    bool prepare(int planet);
    const std::string& problem() const { return problem_; }
    // How much of it is ready, of 100.
    int ready() const;
    // What is ready is there from now on, and the course starts on it. False when it cannot be.
    bool enter();
    // Each tick that it is there.
    void tick();
    // The canyon is back.
    void leave();
    // The level is gone, and all this with it.
    void forget();

    int planet() const { return there_ ? planet_ : 0; }
    // Too low for anybody to come back.
    float lowest() const;
    // From where the course starts, null for the canyon's.
    const Shape* ground() const { return there_ && !ground_.faces.empty() ? &ground_ : nullptr; }

private:
    // A moby of the canyon's: its flags, and the shape it is hit by.
    struct Hidden {
        openrac::gaddr at;
        std::uint16_t mode;
        openrac::gaddr hits;
        std::uint32_t light, colour;
    };
    // A word of the game's that is another for now.
    struct Changed {
        openrac::gaddr at;
        std::uint32_t was;
    };

    void read_ground();
    bool lay_ground();
    void seat_ground();
    void change(openrac::gaddr at, std::uint32_t to);
    void hide_canyon();
    void light();

    openrac::Mod& mod_;
    Scenery& scenery_;
    int planet_ = 0;                       // the one that is ready or gets ready
    std::shared_ptr<Level> level_;         // until it is
    std::vector<int> blocks_;
    std::vector<std::string> files_;       // of those that are written
    std::size_t next_ = 0;
    bool read_ = false;                    // its ground is
    std::string problem_;
    Vec arrival_;
    std::optional<Air> air_;
    float low_ = 0;
    Shape ground_;
    std::vector<std::uint8_t> tree_;       // what the game's collision reads

    bool there_ = false;
    std::vector<int> props_;
    std::vector<Changed> changed_;
    openrac::gaddr ground_at_ = 0;
    std::vector<Hidden> hidden_;
    std::uint32_t parts_ = 0;            // how many the arena's level is cut into, besides the first
    std::vector<std::array<float, 16>> lights_;  // the canyon's, that the planet's are in the place of
};

}  // namespace annihilation
