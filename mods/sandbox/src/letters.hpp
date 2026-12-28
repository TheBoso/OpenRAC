// The game's own two fonts, read out of its memory: a picture of their letters, and how to set a line in them. Where
// they are not to be had, lines are as wide as OpenRAC's letters. No game in here, only a look at its memory.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include "pixels.hpp"

namespace sandbox {

// The wide capitals of its menus' lists, and the narrow letters of its descriptions.
enum class Face { Wide, Narrow };

class Letters {
public:
    struct Letter {
        float u0 = 0, v0 = 0, u1 = 0, v1 = 0;   // on the picture
        float wide = 0, high = 0;               // of it, on a screen 720 high
        float left = 0, down = 0;               // back from where the line has got to, and from its top
        float step = 0;                         // to the next
    };

    // `ram`: the console's memory. False when the fonts are not there, and nothing has changed.
    bool read(const std::uint8_t* ram, std::size_t size);
    bool any() const { return static_cast<bool>(picture_); }
    const annihilation::Picture& picture() const { return picture_; }

    // How wide a line is on a screen 720 high, `size` times as big as the game has it.
    float measure(std::string_view text, float size, Face face) const;
    float height(float size, Face face) const;
    // Cut to that width, with dots.
    std::string fit(const std::string& text, float width, float size, Face face) const;
    // Each letter in turn: take(letter, x), with x from the line's start.
    template <class Take>
    void set(std::string_view text, float size, Face face, Take&& take) const {
        const auto& all = faces_[static_cast<std::size_t>(face)];
        float x = 0;
        for (std::size_t i = 0; i < text.size(); ++i) {
            const Letter& letter = all.letters[index(text[i])];
            // The left side of a letter goes under the one before it.
            if (i > 0) x -= letter.left * size;
            take(letter, x);
            x += letter.step * size;
        }
    }

private:
    static constexpr int kFirst = 32, kCount = 95;
    static std::size_t index(char c) {
        const int at = static_cast<unsigned char>(c) - kFirst;
        return static_cast<std::size_t>(at >= 0 && at < kCount ? at : '?' - kFirst);
    }
    struct Font {
        std::array<Letter, kCount> letters{};
        float high = 0;
    };
    std::array<Font, 2> faces_{};
    annihilation::Picture picture_;
};

}  // namespace sandbox
