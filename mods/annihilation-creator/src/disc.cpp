#include "disc.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>

#include "model.hpp"

namespace annihilation {
namespace {

constexpr std::size_t kSector = 2048;
constexpr std::size_t kContents = 1001, kContentsMost = 0x200000;  // where the disc says what is where, and how much is read of it
constexpr std::size_t kLevelsMost = 100, kLevelEntry = 24;         // three places and sizes in sectors each: its sound, itself, its scenes
constexpr std::uint32_t kLevelHead = 0x60, kHeads[] = {kLevelHead, 0x1018, 0x1818, 0x2A0, 0x137C, 0x26F0};  // by how long they are
constexpr std::size_t kDataAt = 0x20;                              // in a level's head: where its data is, and how many sectors
constexpr std::size_t kPackedHead = 16, kPackedBlock = 0x2000;
constexpr std::size_t kUnpackedMost = 32u << 20, kPackedMost = 16u << 20;

std::vector<std::uint8_t> read(std::ifstream& file, std::size_t sector, std::size_t bytes) {
    std::vector<std::uint8_t> data(bytes);
    file.clear();
    file.seekg(static_cast<std::streamoff>(sector) * static_cast<std::streamoff>(kSector));
    file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(bytes));
    data.resize(static_cast<std::size_t>(std::max<std::streamsize>(0, file.gcount())));
    return data;
}

// Where a head of the contents is among what was read of them, by its sector: 0 for none.
std::size_t head_at(const std::vector<std::uint8_t>& contents, std::uint32_t sector) {
    if (sector <= kContents) return 0;
    const std::size_t at = (sector - kContents) * kSector;
    if (at + kLevelHead > contents.size()) return 0;
    const std::uint32_t size = word(&contents[at]);
    return std::find(std::begin(kHeads), std::end(kHeads), size) != std::end(kHeads) ? at : 0;
}

// The list of levels comes after the heads of what all levels share, each as long as it says.
std::size_t levels_at(const std::vector<std::uint8_t>& contents) {
    for (std::size_t at = 0; at + kLevelEntry <= contents.size();) {
        const std::uint32_t third = word(&contents[at + 16]);
        if (head_at(contents, word(&contents[at])) && head_at(contents, word(&contents[at + 8])) && (third == 0 || head_at(contents, third))) return at;
        const std::uint32_t size = word(&contents[at]);
        if (size != 0 && (size < 8 || size > 0x10000 || size % 4 != 0)) break;
        at += size == 0 ? 4 : size;
    }
    return 0;
}

}  // namespace

std::vector<std::uint8_t> unpacked(const std::vector<std::uint8_t>& packed) {
    std::vector<std::uint8_t> out;
    if (packed.size() < kPackedHead || std::memcmp(packed.data(), "WAD", 3) != 0) return out;
    const std::size_t end = word(&packed[3]);
    if (end < kPackedHead || end > packed.size()) return out;
    std::size_t at = kPackedHead;
    const auto take = [&](std::size_t count) {
        if (at + count > end || out.size() + count > kUnpackedMost) throw Broken{};
        out.insert(out.end(), packed.begin() + static_cast<std::ptrdiff_t>(at), packed.begin() + static_cast<std::ptrdiff_t>(at + count));
        at += count;
    };
    const auto next = [&]() -> std::size_t {
        if (at >= end) throw Broken{};
        return packed[at++];
    };
    try {
        if (at < end && packed[at] > 0x11) take(next() - 0x11);
        while (at < end) {
            const std::size_t tag = next();
            if (tag < 0x10) {
                take(tag ? tag + 3 : next() + 18);
                continue;
            }
            std::size_t count, back;
            if (tag >= 0x40) {
                back = 1 + ((tag >> 2) & 7) + next() * 8;
                count = (tag >> 5) + 1;
            } else {
                const bool near = tag >= 0x20;
                count = tag & (near ? 31 : 7);
                if (count == 0) count = next() + (near ? 31 : 7);
                const std::size_t low = next(), high = next();
                back = (low >> 2) + high * 64;
                if (near) {
                    count += 2;
                    ++back;
                } else if (back += (tag & 8) * 2048; back != 0) {
                    back += 0x4000;
                    count += 2;
                } else if (count == 1) {
                    count = 0;
                } else {
                    // The rest of the block is empty.
                    at = kPackedHead + (at - kPackedHead + kPackedBlock - 1) / kPackedBlock * kPackedBlock;
                    continue;
                }
            }
            if (back > out.size() || out.size() + count > kUnpackedMost) throw Broken{};
            const std::size_t more = packed[at - 2] & 3u;
            for (; count > 0; --count) out.push_back(out[out.size() - back]);
            take(more);
        }
    } catch (const Broken&) {
        out.clear();
    }
    return out;
}

std::vector<std::uint8_t> level_data(const std::filesystem::path& disc, int number) {
    std::ifstream file(disc, std::ios::binary);
    if (!file) return {};
    const std::vector<std::uint8_t> contents = read(file, kContents, kContentsMost);
    std::size_t at = levels_at(contents);
    if (at == 0) return {};
    for (std::size_t slot = 0; slot < kLevelsMost && at + kLevelEntry <= contents.size(); ++slot, at += kLevelEntry)
        for (std::size_t i = 0; i < kLevelEntry; i += 8) {
            const std::uint32_t sector = word(&contents[at + i]);
            const std::size_t head = head_at(contents, sector);
            if (head == 0 || word(&contents[head]) != kLevelHead || word(&contents[head + 8]) != static_cast<std::uint32_t>(number)) continue;
            const std::size_t bytes = std::size_t{word(&contents[head + kDataAt + 4])} * kSector;
            if (bytes > kPackedMost) return {};
            std::vector<std::uint8_t> data = read(file, std::size_t{word(&contents[head + 4])} + word(&contents[head + kDataAt]), bytes);
            return data.size() > 3 && std::memcmp(data.data(), "WAD", 3) == 0 ? unpacked(data) : data;
        }
    return {};
}

}  // namespace annihilation
