// A level cut into areas: squares of its ground with all that stands on them, as its makers put it there. One
// is put on a course as a single piece. No game in here.
#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "model.hpp"
#include "scenery.hpp"

namespace annihilation {

class Level {
public:
    Level(std::filesystem::path folder, int number);

    int number() const { return number_; }
    // Those there is something to see in, the fullest first.
    std::vector<SceneryItem> areas() const;
    bool has(int area) const { return cells_.count(area) != 0; }
    // Around the middle of the area, at the height of most of its floor.
    std::optional<Mesh> mesh(int area);
    Shape shape(int area);
    // The area that is so many to the right and ahead, -1 past the edge; and how much higher one's floor is.
    static int beside(int area, int right, int ahead);
    float higher(int area, int than) { return foot(area).z - foot(than).z; }

private:
    struct Stands {             // a building or a plant, where the level has it
        bool plant;
        int number;
        float matrix[16];       // by columns
    };
    struct Cell {
        std::vector<std::size_t> grounds, stands;
        std::vector<std::uint32_t> faces;  // of its collision, by their first corners
        float low = 1e9f, high = -1e9f;
    };

    void read_ground();
    void read_stands();
    void read_faces();
    const Mesh* model(bool plant, int number);
    Vec foot(int area);
    static int area_at(float x, float y);

    std::filesystem::path folder_;
    int number_;
    Glb ground_;
    std::vector<Stands> stands_;
    std::map<int, Cell> cells_;
    std::map<std::pair<bool, int>, std::optional<Mesh>> models_;
    std::map<int, float> floors_;
    // Its collision: three corners a face, and what each face is made of.
    bool faces_read_ = false;
    std::vector<Vec> corners_;
    std::vector<std::uint8_t> surfaces_;
};

}  // namespace annihilation
