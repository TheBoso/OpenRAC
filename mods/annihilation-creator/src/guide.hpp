// Shows the way to something over the picture: a mark at it, or at the picture's edge on the side it is.
#pragma once

#include <openrac/mod.hpp>

#include "canvas.hpp"

namespace annihilation {

// `width` is how wide the picture is beside kScreenHigh.
void draw_guide(Canvas& canvas, const openrac_overlay* overlay, const openrac_camera& camera, const Vec& at, float width, std::uint32_t colour);

}  // namespace annihilation
