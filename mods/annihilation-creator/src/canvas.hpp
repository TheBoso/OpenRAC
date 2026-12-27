// What is drawn over the game while a course is built, as a list: studio.cpp makes it and painter.cpp paints
// it. Places are on a picture kScreenHigh high and as wide as the game's own, and colours 0xRRGGBBAA.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "geometry.hpp"
#include "scenery.hpp"

namespace annihilation {

class Canvas {
public:
    enum class What { Fill, Quad, Line, Text, World, Picture };
    struct Mark {
        What what;
        float xy[8];             // Fill, Picture: left, top, width, height. Quad: its corners, round it. Line: its ends. Text: left, top
        float size;              // Text: its height. Line, World: how thick
        std::uint32_t colour;
        std::string text;
        Vec from, to;            // World: a line on the course
        bool bold;
        SceneryKey of = {};      // Picture: a portrait of it
    };

    void clear() { marks_.clear(); }
    const std::vector<Mark>& marks() const { return marks_; }

    void fill(float x, float y, float w, float h, std::uint32_t colour) { marks_.push_back({What::Fill, {x, y, w, h}, 0, colour, {}, {}, {}, false}); }
    void frame(float x, float y, float w, float h, std::uint32_t colour) {
        fill(x, y, w, 1, colour);
        fill(x, y + h - 1, w, 1, colour);
        fill(x, y + 1, 1, h - 2, colour);
        fill(x + w - 1, y + 1, 1, h - 2, colour);
    }
    void quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, std::uint32_t colour) {
        marks_.push_back({What::Quad, {x0, y0, x1, y1, x2, y2, x3, y3}, 0, colour, {}, {}, {}, false});
    }
    void line(float x0, float y0, float x1, float y1, float thick, std::uint32_t colour) {
        marks_.push_back({What::Line, {x0, y0, x1, y1}, thick, colour, {}, {}, {}, false});
    }
    void text(float x, float y, float size, std::uint32_t colour, std::string text, bool bold = false) {
        if (!text.empty()) marks_.push_back({What::Text, {x, y}, size, colour, std::move(text), {}, {}, bold});
    }
    void picture(float x, float y, float w, float h, const SceneryKey& of) { marks_.push_back({What::Picture, {x, y, w, h}, 0, 0xFFFFFFFF, {}, {}, {}, false, of}); }
    void world(const Vec& from, const Vec& to, float thick, std::uint32_t colour) {
        marks_.push_back({What::World, {}, thick, colour, {}, from, to, false});
    }

private:
    std::vector<Mark> marks_;
};

// How wide a text is.
using Measure = std::function<float(const std::string& text, float size, bool bold)>;

}  // namespace annihilation
