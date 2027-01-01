#include "letters.hpp"

#include <algorithm>
#include <cstring>

namespace sandbox {
namespace {

// The fonts' table (font_texture_banks, and font_glyph_tables after it), and a font's header: its pictures and palettes, and which of them each of its
// pages is.
constexpr std::uint32_t kTable = 0x0021DE98, kTables = 0x10;
constexpr std::uint32_t kPages = 0x10, kPaletteSort = 0x30, kPictureSort = 0x40, kSides = 0x50, kPalettes = 0x90, kPictures = 0xD0;
constexpr std::uint8_t kFourBits = 0x14;
constexpr int kSideMost = 10, kPagesMost = 16;

// The game's picture is 512 by 448, shown 960 by 720.
constexpr float kAcross = 960.0f / 512.0f, kDown = 720.0f / 448.0f;
constexpr int kSheet = 512;
// The letters of its pages, which are the second font, for both of the menu's faces, each as big as it is laid out for.
constexpr std::uint32_t kFont = 1;
constexpr float kScales[] = {0.62f, 0.53f};
constexpr float kRaised = 4.0f;     // its lines have that much over their capitals
constexpr float kPlainStep = 11.0f, kPlainHigh = 20.0f;   // of OpenRAC's letters

struct Ram {
    const std::uint8_t* at;
    std::size_t size;
    bool ok = true;
    template <class T>
    T get(std::uint64_t address) {
        T value{};
        if (address + sizeof value > size) ok = false;
        else std::memcpy(&value, at + address, sizeof value);
        return value;
    }
};

struct Page {
    std::uint32_t texels = 0, palette = 0;
    int width = 0, height = 0;
    bool four = true, few = true;
};

bool page_of(Ram& ram, std::uint32_t header, int number, Page& out) {
    const auto n = static_cast<std::uint32_t>(number);
    const std::uint32_t picture = ram.get<std::uint8_t>(header + kPages + n * 2), palette = ram.get<std::uint8_t>(header + kPages + n * 2 + 1);
    if (picture >= ram.get<std::uint8_t>(header + 1) || palette >= ram.get<std::uint8_t>(header) || picture >= kPagesMost || palette >= kPagesMost) return false;
    const int across = ram.get<std::int16_t>(header + kSides + picture * 4), down = ram.get<std::int16_t>(header + kSides + picture * 4 + 2);
    if (across < 0 || across > kSideMost || down < 0 || down > kSideMost) return false;
    out.width = 1 << across;
    out.height = 1 << down;
    out.texels = header + ram.get<std::uint32_t>(header + kPictures + picture * 4);
    out.palette = header + ram.get<std::uint32_t>(header + kPalettes + palette * 4);
    out.four = ram.get<std::uint8_t>(header + kPictureSort + picture) == kFourBits;
    out.few = ram.get<std::uint8_t>(header + kPaletteSort + palette) == kFourBits;
    return ram.ok;
}

// Where the pixel at x, y is kept: the pictures lie as the console's own memory has them (the port's extractor says the
// same in Python: unswizzle4 in extractor/pictures.py, and unswizzle in extractor/level.py).
std::uint32_t nibble_at(const Page& page, int x, int y) {
    static constexpr int kNibbles[4][8] = {{0, 8, 32, 40, 64, 72, 96, 104}, {16, 24, 48, 56, 80, 88, 112, 120}, {65, 73, 97, 105, 1, 9, 33, 41}, {81, 89, 113, 121, 17, 25, 49, 57}};
    const int column = y % 16 / 4, nibble = kNibbles[y % 4][(x % 32 + 4 * (column % 2)) % 8] + 2 * (x % 32 / 8);
    // The halfword it is in, of a picture of 16 bits with half the sides.
    const int half = nibble / 4, across = half % 2 * 8 + half / 8 * 2 + half / 2 % 2, down = half / 4 % 2;
    return static_cast<std::uint32_t>(((y / 16 * 8 + column * 2 + down) * (page.width / 2) + x / 32 * 16 + across) * 4 + nibble % 4);
}

std::uint32_t byte_at(const Page& page, int x, int y) {
    const int pair = y / 4 * 2 + y % 2, odd = y / 2 % 2, quad = x % 4;
    // Of each run of 32 bytes: which four it is in comes from x, and which of the four from the block of columns.
    for (int half = 0; half < 2; ++half) {
        const int way = pair / 2 % 2 ? 1 - half : half;
        for (int lane = odd; lane < 4; lane += 2) {
            const int turned = (odd ? lane - way + 4 : lane + way) % 4;
            if (turned == x / 4 % 4) return static_cast<std::uint32_t>(pair * page.width * 2 + x / 16 * 32 + half * 16 + quad * 4 + lane);
        }
    }
    return 0;
}

std::uint32_t texel(Ram& ram, const Page& page, int x, int y) {
    std::uint32_t colour = 0;
    if (page.four) {
        const std::uint32_t at = nibble_at(page, x, y);
        const std::uint8_t two = ram.get<std::uint8_t>(page.texels + at / 2);
        colour = at & 1 ? two >> 4 : two & 15u;
    } else {
        colour = ram.get<std::uint8_t>(page.texels + byte_at(page, x, y));
    }
    // The console keeps a palette of 256 in blocks of 8 by 2.
    if (!page.few) colour = (colour & ~0x18u) | (colour & 8u) << 1 | (colour & 16u) >> 1;
    return ram.get<std::uint32_t>(page.palette + colour * 4);
}

}  // namespace

bool Letters::read(const std::uint8_t* bytes, std::size_t size) {
    Ram ram{bytes, size};
    std::array<Font, 2> faces{};
    Picture sheet{kSheet, kSheet, std::vector<std::uint8_t>(static_cast<std::size_t>(kSheet) * kSheet * 4)};
    int x = 1, y = 1, row = 0;
    for (std::uint32_t f = 0; f < faces.size(); ++f) {
        const auto header = ram.get<std::uint32_t>(kTable + kFont * 4), glyphs = ram.get<std::uint32_t>(kTable + kTables + kFont * 4);
        if (!ram.ok || header < 0x1000 || glyphs < 0x1000 || ram.get<std::int32_t>(glyphs - 4) < kFirst + kCount || !ram.ok) return false;
        for (int i = 0; i < kCount; ++i) {
            const auto a = ram.get<std::uint32_t>(glyphs + static_cast<std::uint32_t>(kFirst + i) * 8), b = ram.get<std::uint32_t>(glyphs + static_cast<std::uint32_t>(kFirst + i) * 8 + 4);
            const int u = a >> 16 & 0x1FF, v = b & 0x1FF, wide = b >> 23 & 0x3F, high = b >> 17 & 0x3F;
            Letter& letter = faces[f].letters[static_cast<std::size_t>(i)];
            letter.left = static_cast<float>(((a >> 25) + 2) & 0xFC) / 4 * kAcross;
            letter.step = (static_cast<float>(((b >> 29) + 2) & 0xFC) / 4 + static_cast<float>(wide)) * kAcross;
            letter.down = static_cast<float>(static_cast<std::int8_t>(b >> 9 & 0xFF)) / 4 * kDown;
            letter.wide = static_cast<float>(wide) * kAcross;
            letter.high = static_cast<float>(high) * kDown;
            for (float* const each : {&letter.left, &letter.step, &letter.down, &letter.wide, &letter.high}) *each *= kScales[f];
            letter.down -= kRaised;
            Page page;
            if (wide == 0 || high == 0 || !page_of(ram, header, static_cast<int>(a & 0xF), page) || u + wide > page.width || v + high > page.height) {
                if (!ram.ok) return false;
                letter.wide = letter.high = 0;
                continue;
            }
            if (x + wide + 2 > kSheet) x = 1, y += row + 2, row = 0;
            if (y + high + 2 > kSheet) return false;
            for (int down = 0; down < high; ++down)
                for (int across = 0; across < wide; ++across) {
                    const std::uint32_t colour = texel(ram, page, u + across, v + down);
                    std::uint8_t* const to = &sheet.rgba[(static_cast<std::size_t>(y + down) * kSheet + static_cast<std::size_t>(x + across)) * 4];
                    for (int c = 0; c < 4; ++c) to[c] = static_cast<std::uint8_t>(std::min(255u, (colour >> c * 8 & 0xFF) * 2));  // the console's whole is 128
                }
            if (!ram.ok) return false;
            letter.u0 = static_cast<float>(x) / kSheet;
            letter.v0 = static_cast<float>(y) / kSheet;
            letter.u1 = static_cast<float>(x + wide) / kSheet;
            letter.v1 = static_cast<float>(y + high) / kSheet;
            if (i > 0) faces[f].high = std::max(faces[f].high, letter.down + letter.high);
            x += wide + 2;
            row = std::max(row, high);
        }
        if (faces[f].high <= 0) return false;
    }
    faces_ = faces;
    picture_ = std::move(sheet);
    return true;
}

float Letters::measure(std::string_view text, float size, Face face) const {
    if (!any()) return static_cast<float>(text.size()) * size * kPlainStep;
    float wide = 0;
    set(text, size, face, [&](const Letter& letter, float x) { wide = x + letter.step * size; });
    return wide;
}

float Letters::height(float size, Face face) const { return (any() ? faces_[static_cast<std::size_t>(face)].high : kPlainHigh) * size; }

std::string Letters::fit(const std::string& text, float width, float size, Face face) const {
    if (measure(text, size, face) <= width) return text;
    std::string cut = text;
    while (!cut.empty() && measure(cut + "..", size, face) > width) cut.pop_back();
    while (!cut.empty() && cut.back() == ' ') cut.pop_back();
    return cut + "..";
}

}  // namespace sandbox
