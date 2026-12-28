// Paints a slate over the game, through OpenRAC's overlay.
#pragma once

#include <openrac/mod.hpp>

#include "geometry.hpp"
#include "letters.hpp"
#include "portraits.hpp"
#include "slate.hpp"

namespace sandbox {

class Brush {
public:
    explicit Brush(openrac::Mod& mod);

    bool works() const { return white_ != 0; }
    const Letters& letters() const { return letters_; }
    // Reads the game's letters if they are not known yet. In a level: they are the same in all of them.
    void learn();
    void paint(const openrac_overlay* overlay, const Slate& slate, const Portraits& portraits);
    // What the last frame was like: how wide the picture is, beside a height of 720.
    float width() const { return width_; }
    // How much of the world an eye there sees.
    void look(const openrac_overlay* overlay, const annihilation::Eye& eye);
    float wide() const { return wide_; }
    float high() const { return high_; }

private:
    void quad(const openrac_overlay* overlay, int image, const float (&xy)[8], const float (&uv)[8], std::uint32_t colour) const;
    void block(const openrac_overlay* overlay, int image, const Slate::Mark& mark, float x, float y, float w, float h, float u0, float v0, float u1, float v1, std::uint32_t colour) const;
    void ring(const openrac_overlay* overlay, const Slate::Mark& mark) const;

    openrac::Mod& mod_;
    Letters letters_;
    int white_ = 0, soft_ = 0, sheet_ = 0;        // pictures
    float width_ = 1280, wide_ = 0.7f, high_ = 0.5f;
};

}  // namespace sandbox
