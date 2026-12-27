#include "pixels.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

namespace annihilation {
namespace {

constexpr int kSideMost = 4096;

// The bits of a deflated stream (RFC 1951). Past its end they are all 0, and `out` says so.
class Bits {
public:
    Bits(const std::uint8_t* from, std::size_t size) : at_(from), end_(from + size) {}
    std::uint32_t take(int count) {
        while (held_ < count) {
            if (at_ == end_) out = true;
            bits_ |= static_cast<std::uint64_t>(at_ < end_ ? *at_++ : 0) << held_;
            held_ += 8;
        }
        const auto value = static_cast<std::uint32_t>(bits_ & ((std::uint64_t{1} << count) - 1));
        bits_ >>= count;
        held_ -= count;
        return value;
    }
    void to_byte() {
        bits_ >>= held_ % 8;
        held_ -= held_ % 8;
    }
    bool out = false;

private:
    const std::uint8_t* at_;
    const std::uint8_t* end_;
    std::uint64_t bits_ = 0;
    int held_ = 0;
};

// The letters of a code by how long each is written.
class Code {
public:
    void make(const std::uint8_t* lengths, int count) {
        count_.fill(0);
        for (int i = 0; i < count; ++i) ++count_[lengths[i]];
        count_[0] = 0;
        std::array<int, 16> first{};
        for (int i = 1; i < 16; ++i) first[static_cast<std::size_t>(i)] = first[static_cast<std::size_t>(i - 1)] + count_[static_cast<std::size_t>(i - 1)];
        for (int i = 0; i < count; ++i)
            if (lengths[i]) letters_[static_cast<std::size_t>(first[lengths[i]]++)] = static_cast<std::uint16_t>(i);
    }
    // -1 for one that is none.
    int read(Bits& bits) const {
        int code = 0, first = 0, index = 0;
        for (std::size_t length = 1; length < 16; ++length) {
            code |= static_cast<int>(bits.take(1));
            const int count = count_[length];
            if (code - first < count) return letters_[static_cast<std::size_t>(index + code - first)];
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        return -1;
    }

private:
    std::array<int, 16> count_{};
    std::array<std::uint16_t, 288> letters_{};
};

// False for a stream that is broken, or longer than `most`.
bool inflate(const std::vector<std::uint8_t>& from, std::size_t most, std::vector<std::uint8_t>& to) {
    constexpr std::uint16_t kLength[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    constexpr std::uint8_t kLengthMore[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    constexpr std::uint16_t kBack[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    constexpr std::uint8_t kBackMore[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    if (from.size() < 6) return false;
    Bits bits(from.data() + 2, from.size() - 2);  // after zlib's two bytes
    Code letters, backs;
    for (bool last = false; !last;) {
        last = bits.take(1) != 0;
        const std::uint32_t kind = bits.take(2);
        if (kind == 0) {
            bits.to_byte();
            const std::uint32_t count = bits.take(16);
            bits.take(16);
            if (to.size() + count > most) return false;
            for (std::uint32_t i = 0; i < count; ++i) to.push_back(static_cast<std::uint8_t>(bits.take(8)));
            if (bits.out) return false;
            continue;
        }
        std::array<std::uint8_t, 320> lengths{};
        if (kind == 1) {
            for (std::size_t i = 0; i < 288; ++i) lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            letters.make(lengths.data(), 288);
            lengths.fill(5);
            backs.make(lengths.data(), 30);
        } else if (kind == 2) {
            constexpr std::uint8_t kOrder[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            const int letter_count = static_cast<int>(bits.take(5)) + 257, back_count = static_cast<int>(bits.take(5)) + 1, count = static_cast<int>(bits.take(4)) + 4;
            if (letter_count > 286 || back_count > 30) return false;
            for (int i = 0; i < count; ++i) lengths[kOrder[i]] = static_cast<std::uint8_t>(bits.take(3));
            Code of_lengths;
            of_lengths.make(lengths.data(), 19);
            lengths.fill(0);
            for (int i = 0; i < letter_count + back_count;) {
                const int letter = of_lengths.read(bits);
                if (letter < 0 || bits.out) return false;
                if (letter < 16) {
                    lengths[static_cast<std::size_t>(i++)] = static_cast<std::uint8_t>(letter);
                    continue;
                }
                if (letter == 16 && i == 0) return false;
                const std::uint8_t again = letter == 16 ? lengths[static_cast<std::size_t>(i - 1)] : 0;
                int times = letter == 16 ? 3 + static_cast<int>(bits.take(2)) : letter == 17 ? 3 + static_cast<int>(bits.take(3)) : 11 + static_cast<int>(bits.take(7));
                if (i + times > letter_count + back_count) return false;
                while (times-- > 0) lengths[static_cast<std::size_t>(i++)] = again;
            }
            letters.make(lengths.data(), letter_count);
            backs.make(lengths.data() + letter_count, back_count);
        } else {
            return false;
        }
        for (;;) {
            const int letter = letters.read(bits);
            if (letter < 0 || bits.out) return false;
            if (letter == 256) break;
            if (letter < 256) {
                if (to.size() >= most) return false;
                to.push_back(static_cast<std::uint8_t>(letter));
                continue;
            }
            if (letter > 285) return false;
            std::size_t length = kLength[letter - 257] + bits.take(kLengthMore[letter - 257]);
            const int far = backs.read(bits);
            if (far < 0 || far > 29) return false;
            const std::size_t back = kBack[far] + bits.take(kBackMore[far]);
            if (back > to.size() || to.size() + length > most) return false;
            for (; length > 0; --length) to.push_back(to[to.size() - back]);
        }
    }
    return true;
}

std::uint32_t word(const std::uint8_t* at) { return static_cast<std::uint32_t>(at[0]) << 24 | static_cast<std::uint32_t>(at[1]) << 16 | static_cast<std::uint32_t>(at[2]) << 8 | at[3]; }

}  // namespace

Picture read_png(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    constexpr std::uint8_t kSign[] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (bytes.size() < 33 || !std::equal(std::begin(kSign), std::end(kSign), bytes.begin())) return {};
    Picture picture;
    int width = 0, height = 0, kind = -1;
    std::vector<std::uint8_t> packed, colours, clear;
    for (std::size_t at = 8; at + 12 <= bytes.size();) {
        const std::size_t size = word(&bytes[at]);
        if (size > bytes.size() - at - 12) return {};
        const std::uint8_t *name = &bytes[at + 4], *data = name + 4;
        const auto is = [name](const char* what) { return std::memcmp(name, what, 4) == 0; };
        if (is("IHDR") && size >= 13) {
            width = static_cast<int>(word(data));
            height = static_cast<int>(word(data + 4));
            kind = data[9];
            if (data[8] != 8 || data[12] != 0) return {};
        } else if (is("PLTE")) {
            colours.assign(data, data + size);
        } else if (is("tRNS")) {
            clear.assign(data, data + size);
        } else if (is("IDAT")) {
            packed.insert(packed.end(), data, data + size);
        } else if (is("IEND")) {
            break;
        }
        at += size + 12;
    }
    const int each = kind == 0 || kind == 3 ? 1 : kind == 4 ? 2 : kind == 2 ? 3 : kind == 6 ? 4 : 0;
    if (each == 0 || width < 1 || height < 1 || width > kSideMost || height > kSideMost) return {};
    const std::size_t row = static_cast<std::size_t>(width) * static_cast<std::size_t>(each), rows = static_cast<std::size_t>(height);
    std::vector<std::uint8_t> raw;
    raw.reserve((row + 1) * rows);
    if (!inflate(packed, (row + 1) * rows, raw) || raw.size() != (row + 1) * rows) return {};
    // Each row says how it was written by what is beside and over it.
    std::vector<std::uint8_t> pixels(row * rows);
    for (std::size_t y = 0; y < rows; ++y) {
        const std::uint8_t how = raw[y * (row + 1)], *from = &raw[y * (row + 1) + 1];
        std::uint8_t* to = &pixels[y * row];
        for (std::size_t x = 0; x < row; ++x) {
            const std::size_t step = static_cast<std::size_t>(each);
            const int left = x >= step ? to[x - step] : 0, over = y ? to[x - row] : 0, corner = y && x >= step ? to[x - row - step] : 0;
            int by = 0;
            if (how == 1) by = left;
            else if (how == 2) by = over;
            else if (how == 3) by = (left + over) / 2;
            else if (how == 4) {
                const int guess = left + over - corner, a = std::abs(guess - left), b = std::abs(guess - over), c = std::abs(guess - corner);
                by = a <= b && a <= c ? left : b <= c ? over : corner;
            }
            to[x] = static_cast<std::uint8_t>(from[x] + by);
        }
    }
    picture.rgba.resize(static_cast<std::size_t>(width) * rows * 4);
    for (std::size_t i = 0; i < picture.rgba.size() / 4; ++i) {
        const std::uint8_t* from = &pixels[i * static_cast<std::size_t>(each)];
        std::uint8_t* to = &picture.rgba[i * 4];
        if (kind == 3) {
            const std::size_t colour = from[0];
            if (colour * 3 + 2 >= colours.size()) return {};
            std::copy_n(&colours[colour * 3], 3, to);
            to[3] = colour < clear.size() ? clear[colour] : 255;
        } else {
            const bool grey = kind == 0 || kind == 4;
            for (int c = 0; c < 3; ++c) to[c] = from[grey ? 0 : c];
            to[3] = kind == 4 ? from[1] : kind == 6 ? from[3] : 255;
        }
    }
    picture.width = width;
    picture.height = height;
    return picture;
}

}  // namespace annihilation
