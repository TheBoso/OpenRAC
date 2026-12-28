// A level cut into areas: squares of its ground with all that stands on them, as its makers put it there. One
// is put on a course as a single piece. No game in here.
#pragma once

#include <array>
#include <filesystem>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "model.hpp"
#include "scenery.hpp"

namespace annihilation {

// What the air of a level is like, and how low is too low there, from the file of its settings.
struct Air {
    float background[3] = {}, fog[3] = {};  // 0 to 1
    float near = 50, far = 300;             // units
    float thick = 0;                        // the fog at its thickest: 1 hides everything
    float low = -1e9f;
    // The lights on whoever is there, as the game keeps them: sets of two, a colour and a direction each.
    std::vector<std::array<float, 16>> lights;
    std::uint32_t colour = 0;               // and all round them, red in the lowest byte
};

// One of a level's buildings: from where its hero starts, and turned by so many radians.
struct Building {
    int number;
    Vec at;
    float turn, scale;
};

class Level {
public:
    Level(std::filesystem::path folder, int number);

    int number() const { return number_; }
    // Those there is something to see in, the fullest first.
    std::vector<SceneryItem> areas() const;
    bool has(int area) const {
        const auto cell = cells_.find(area);
        return cell != cells_.end() && fills(cell->second);
    }
    // Around the middle of the area, at the height of most of its floor.
    std::optional<Mesh> mesh(int area);
    Shape shape(int area);
    // The area that is so many to the right and ahead, -1 past the edge; and how much higher one's floor is.
    static int beside(int area, int right, int ahead);
    float higher(int area, int than) { return foot(area).z - foot(than).z; }

    // All of it at once: where its hero stands at the start, blocks of its areas to draw, each in the
    // level's own measure, and every face there is to stand on.
    Vec arrival();
    // How high its faces are at a place, of those that are nearly level.
    std::vector<float> floors(float x, float y);
    // Its mobys, from there.
    std::vector<Resident> residents();
    // Its buildings that have their own middle within so much of a place, from there.
    std::vector<Building> buildings_near(const Vec& place, float within);
    std::optional<Air> air() const;
    std::vector<int> blocks() const;
    std::optional<Mesh> block(int number);
    template <typename Take>
    void faces(Take&& take) {
        read_faces();
        for (std::size_t i = 0; i < surfaces_.size(); ++i) take(corners_[i * 3], corners_[i * 3 + 1], corners_[i * 3 + 2], surfaces_[i]);
    }

private:
    struct Stands {             // a building or a plant, where the level has it
        bool plant;
        int number;
        int row;                // of its light's picture
        float matrix[16];       // by columns
    };
    struct Cell {
        std::vector<std::size_t> grounds, stands;
        std::vector<std::uint32_t> faces;  // of its collision, by their first corners
        float low = 1e9f, high = -1e9f;
    };

    static bool fills(const Cell& cell);
    // What is in some of the cells, from a place in the level.
    std::optional<Mesh> gather(const std::vector<const Cell*>& cells, const Vec& from);
    void read_ground();
    void read_stands();
    void read_faces();
    const Mesh* model(bool plant, int number);
    Vec foot(int area);
    static int area_at(float x, float y);

    std::filesystem::path folder_;
    int number_;
    Vec arrival_;
    std::vector<Resident> residents_;          // where the level has them
    Glb ground_;
    std::vector<Stands> stands_;
    Picture lights_[2];                        // the buildings' and the plants': a row for each, by its corners' slots
    std::map<int, Cell> cells_;
    std::map<std::pair<bool, int>, std::optional<Mesh>> models_;
    std::map<int, float> floors_;
    // Its collision: three corners a face, and what each face is made of.
    bool faces_read_ = false;
    std::vector<Vec> corners_;
    std::vector<std::uint8_t> surfaces_;
};

}  // namespace annihilation
