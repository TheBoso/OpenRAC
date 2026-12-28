// What is drawn over the game, as a list: spawnmenu.cpp makes it and brush.cpp paints it. Places are on a picture 720
// high and as wide as the game's own, and colours 0xRRGGBBAA.
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "geometry.hpp"
#include "letters.hpp"

namespace sandbox {

class Slate {
public:
    enum class What { Fill, Quad, Text, Icon, Ring };
    struct Mark {
        What what;
        float xy[8];              // Fill, Icon: left, top, width, height. Quad: top left, top right, bottom left, bottom right. Text: left, top
        std::uint32_t colour, under;  // Fill: at its top and at its foot
        float size;               // Text: against the game's own. Ring: in units
        Face face;
        float top, foot;          // nothing over or under these is seen
        std::string text;         // or what the icon is of
        annihilation::Vec at;     // Ring: round this, in the level
    };

    void clear() {
        marks_.clear();
        top_ = 0;
        foot_ = annihilation::kScreenHigh;
    }
    const std::vector<Mark>& marks() const { return marks_; }
    // Only what is between the two is seen, until all of it is again.
    void within(float top, float foot) {
        top_ = top;
        foot_ = foot;
    }
    void anywhere() { within(0, annihilation::kScreenHigh); }

    void fill(float x, float y, float w, float h, std::uint32_t colour) { fade(x, y, w, h, colour, colour); }
    void fade(float x, float y, float w, float h, std::uint32_t colour, std::uint32_t under) { add(What::Fill, {x, y, w, h}, colour, under, {}, 0, Face::Narrow); }
    void quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, std::uint32_t colour) {
        add(What::Quad, {x0, y0, x1, y1, x2, y2, x3, y3}, colour, colour, {}, 0, Face::Narrow);
    }
    void text(float x, float y, float size, Face face, std::uint32_t colour, std::string text) {
        if (!text.empty()) add(What::Text, {x, y}, colour, colour, std::move(text), size, face);
    }
    void icon(float x, float y, float w, float h, std::string of, std::uint32_t colour = 0xFFFFFFFF) { add(What::Icon, {x, y, w, h}, colour, colour, std::move(of), 0, Face::Narrow); }
    void ring(const annihilation::Vec& at, float size, std::uint32_t colour) {
        add(What::Ring, {}, colour, colour, {}, size, Face::Narrow);
        marks_.back().at = at;
    }

private:
    void add(What what, const float (&xy)[8], std::uint32_t colour, std::uint32_t under, std::string text, float size, Face face) {
        Mark mark{what, {}, colour, under, size, face, top_, foot_, std::move(text), {}};
        for (int i = 0; i < 8; ++i) mark.xy[i] = xy[i];
        marks_.push_back(std::move(mark));
    }
    std::vector<Mark> marks_;
    float top_ = 0, foot_ = annihilation::kScreenHigh;
};

}  // namespace sandbox
