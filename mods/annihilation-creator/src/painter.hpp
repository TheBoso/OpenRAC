// Paints a Canvas over the game, through OpenRAC's overlay. Its letters are a font of the player's own
// system, drawn once into a picture; where there is none they are OpenRAC's.
#pragma once

#include <array>
#include <map>
#include <openrac/mod.hpp>
#include <string>

#include "canvas.hpp"

namespace annihilation {

class Painter {
public:
    Painter(openrac::Mod& mod, Scenery& scenery);

    bool works() const { return line_ != 0; }
    float measure(const std::string& text, float size, bool bold) const;
    // Each tick: makes a few of the portraits that the canvas has and that are not made yet.
    void prepare(const Canvas& canvas);
    // `origin` is where the course's own measure begins in the level.
    void paint(const openrac_overlay* overlay, const Canvas& canvas, const float (&origin)[3]);
    // What the last frame was like: how wide the picture is beside kScreenHigh, and how much of the world an
    // eye there sees.
    float width() const { return width_; }
    void look(const openrac_overlay* overlay, const Eye& eye, const float (&origin)[3]);
    float wide() const { return wide_; }
    float high() const { return high_; }

private:
    static constexpr int kFirst = 32, kLetters = 95;

    void make_letters();
    void quad(const openrac_overlay* overlay, int image, const float (&xy)[8], const float (&uv)[8], std::uint32_t colour) const;
    void line(const openrac_overlay* overlay, float x0, float y0, float x1, float y1, float thick, std::uint32_t colour) const;
    void world(const openrac_overlay* overlay, const Canvas::Mark& mark, const float (&origin)[3]) const;
    void text(const openrac_overlay* overlay, const Canvas::Mark& mark) const;

    openrac::Mod& mod_;
    Scenery& scenery_;
    struct Portrait {
        int image;               // 0 for none to be had
        unsigned used;
    };
    std::map<SceneryKey, Portrait> portraits_;
    unsigned ticks_ = 0;
    int white_ = 0, line_ = 0, letters_ = 0;     // pictures
    std::array<float, kLetters> steps_[2] = {};  // how wide each letter is, at a size of 1: plain and bold
    float width_ = 1280, wide_ = 0.7f, high_ = 0.5f;
};

}  // namespace annihilation
