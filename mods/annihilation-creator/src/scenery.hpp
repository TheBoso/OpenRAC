// The scenery of every level: its buildings, rocks, pipes and plants, read from the levels that OpenRAC made
// of the player's own disc. What there is, what shape each has, a picture of it for the list, and the blocks
// of memory the game's own collision reads, for something to stand on. None of it is the mod's: what is put
// together of it for the game to draw goes to the player's own folder, and no challenge file has any of it.
// No game in here (track.cpp puts it into the level).
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "geometry.hpp"
#include "pixels.hpp"

namespace annihilation {

// Which: a level's own number of it, each sort numbered by itself.
struct SceneryKey {
    int level = 0;
    ScenerySort sort = ScenerySort::Structure;
    int number = 0;
    bool operator==(const SceneryKey& o) const { return level == o.level && sort == o.sort && number == o.number; }
    bool operator<(const SceneryKey& o) const { return level != o.level ? level < o.level : sort != o.sort ? sort < o.sort : number < o.number; }
};
SceneryKey scenery_of(const Piece& piece);

// One in a list of them.
struct SceneryItem {
    SceneryKey key;
    float size[3];          // units
    int things = 0;         // that stand in an area
};

struct Mesh;
class Level;

// What a mesh looks like from over its right shoulder, or for one that is `above` as on a map; nothing is behind it.
// `yaw`: the way it is looked at from, in radians.
Picture portrait_of(const Mesh& mesh, int width, int height, float yaw = 2.2f, bool above = false);

inline constexpr float kAreaSide = 32.0f;  // units

// One area beside another.
struct Area {
    SceneryKey key;
    Vec from;               // from the other's place to its own
};

// The shape of one, in units, from the middle of its foot.
struct Shape {
    struct Face {
        std::uint32_t at[3];
        bool both;          // seen from both sides
        std::uint8_t surface = 0x1F;  // the game's own number for what it is made of: nothing special
    };
    Vec foot;               // where that is in the file's own measure
    float size[3] = {};
    float under = 0;        // how much of its height is below its foot
    std::vector<Vec> corners;
    std::vector<Face> faces;
    // Blocks round so many of the faces each, for one of very many: a ray that misses a block misses all in it.
    static constexpr std::size_t kBundle = 48;
    std::vector<std::pair<Vec, Vec>> bundles;

    void bundle();
    // How far along the ray it meets one of size `scale` that stands at `at`, turned by so many radians;
    // `level`: whether one could stand there.
    std::optional<float> meets(const Ray& ray, const Vec& at, float turn, float scale, bool* level = nullptr) const;
};

// A part of a shape as the game's collision has it, for one moby.
struct Shell {
    std::vector<std::uint8_t> bytes;
    float scale;            // the moby's own, for a piece of size 1
    float ball[4];          // round it, in the measure of its corners there
    Vec least, most;        // and the block it is in, in units
};
std::vector<Shell> shells_of(const Shape& shape, std::size_t most_corners);

// One of a level's mobys, where the level puts it: from where the level's hero starts, turned by so many degrees from
// straight ahead.
struct Resident {
    int oclass = 0;
    Vec at;
    float turn = 0;
    float tilt = 0, lean = 0;
    float scale = 1;     // times its class's own
    std::uint32_t colour = 0;  // of the light all round it, red in the lowest byte
    bool spare = false;  // it waits out of the way until the level's own code wants one more (residents.hpp)
};

class Scenery {
public:
    // The player's extracted levels, and a folder of the mod's own.
    Scenery(std::filesystem::path levels, std::filesystem::path own) : levels_(std::move(levels)), own_(std::move(own)) {}

    bool any() const { return !levels_.empty(); }
    // Those of a level, the biggest first. Read once.
    const std::vector<SceneryItem>& of(int level);
    // The areas it is cut into, the fullest first (area.hpp).
    const std::vector<SceneryItem>& areas(int level);
    // The area beside one, so many to the right and ahead.
    std::optional<Area> beside(const SceneryKey& key, int right, int ahead);
    // The list that one of this sort is in.
    const std::vector<SceneryItem>& like(int level, ScenerySort sort) { return sort == ScenerySort::Area ? areas(level) : of(level); }
    bool has(const SceneryKey& key);
    // Null where it is not to be read.
    const Shape* shape(const SceneryKey& key);
    const std::vector<Shell>& shells(const SceneryKey& key);
    // From over its right shoulder, with nothing behind it.
    Picture portrait(const SceneryKey& key, int width, int height);
    // What to make a prop of: a path that OpenRAC reads, "" for none. An area is put together for it.
    std::string prop(const SceneryKey& key);
    // The same for a block of a whole level (Level::blocks), where the level has it.
    std::string block(int level, int number);
    // A whole level: null where there is none.
    std::shared_ptr<Level> whole(int number);
    // The mobys a level has, from where its hero starts. Read once.
    const std::vector<Resident>& residents(int level);
    // A building's or a plant's file in the levels' folder.
    static std::string file(const SceneryKey& key);

private:
    struct Known {
        Shape shape;
        std::optional<std::vector<Shell>> shells;
    };

    Level& level(int number);
    std::optional<Mesh> mesh(const SceneryKey& key);
    bool write(const std::string& name, Mesh& mesh) const;

    std::filesystem::path levels_, own_;
    std::map<int, std::vector<SceneryItem>> lists_, areas_;
    std::map<int, std::vector<Resident>> residents_;
    std::shared_ptr<Level> level_;             // the last one asked for
    std::map<SceneryKey, std::string> written_;
    std::set<std::pair<int, int>> blocks_;     // and those of whole levels
    std::map<SceneryKey, Known> known_;
};

}  // namespace annihilation
