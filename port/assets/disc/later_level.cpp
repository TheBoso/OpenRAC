// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Finds and reads a level's files on Up Your Arsenal's and Deadlocked's discs (later_level.h).

#include "assets/disc/later_level.h"

#include <algorithm>
#include <array>
#include <utility>

#include "assets/disc/wad.h"

namespace openrac::assets::disc {
namespace {

// The table of contents: its first sector and how much of it is read (wads.TOC_LIMIT).
constexpr u32 kTocSector = 1001;
constexpr u64 kTocLimit = 0x200000;

// An entry of the level table, three pairs of words, and the most entries (wads.MAX_LEVELS).
constexpr std::size_t kPair = 8;
constexpr std::size_t kEntry = 3 * kPair;
constexpr std::size_t kMostLevels = 100;

// A level header's size and its fields.
constexpr u32 kLevelHeader = 0x60;
constexpr std::size_t kFile = 0x04;
constexpr std::size_t kNumber = 0x08;
constexpr std::size_t kData = 0x10;
constexpr std::size_t kGameplay = 0x20;
constexpr std::size_t kSoundBank = 0x18;
constexpr std::size_t kChunkSoundBanks = 0x48;

// Deadlocked's: the header's size, its fields and the missions it has room for (wads.MISSIONS).
constexpr u32 kDeadlockedHeader = 0xC68;
constexpr std::size_t kDeadlockedData = 0x18;
constexpr std::size_t kDeadlockedSoundBank = 0x20;
constexpr std::size_t kDeadlockedChunkSoundBanks = 0x40;
constexpr std::size_t kMissions = 128;
constexpr std::size_t kMissionData = 0x460;
constexpr std::size_t kMissionSoundBanks = 0x860;

// Returns the word at `at` of `toc`, 0 past its end.
s32 word(ByteView toc, std::size_t at) {
    return at + sizeof(s32) <= toc.size() ? toc.read<s32>(at) : 0;
}

// Returns where the header at sector `sector` starts in the table of contents.
std::size_t header_at(s32 sector) {
    return (static_cast<std::size_t>(sector) - kTocSector) * kSectorSize;
}

// Returns the size of the header at sector `sector`, 0 when there is none.
u32 header_size(ByteView toc, s32 sector) {
    // The sizes a header can have (wads.HEADER_KINDS).
    constexpr std::array<u32, 7> kSizes{0x60, 0xC68, 0x1018, 0x1818, 0x2A0, 0x137C, 0x26F0};

    // A header lies after the table's first sector.
    if (sector <= static_cast<s32>(kTocSector)) {
        return 0;
    }

    const auto size = static_cast<u32>(word(toc, header_at(sector)));

    return std::find(kSizes.begin(), kSizes.end(), size) != kSizes.end() ? size : 0;
}

// Returns where the level table starts: the first entry whose first two pairs point at headers and
// whose third does too or is empty.
// For Deadlocked's front end stop instead at the global header with the menu program.
std::optional<std::size_t> level_table(ByteView toc, bool frontend = false) {
    // The largest global header; a larger first word is none.
    constexpr s32 kLargestHeader = 0x10000;

    std::size_t at = 0;

    // Over the global headers, until the table or the end.
    while (at + kEntry <= toc.size()) {
        const s32 third = word(toc, at + 2 * kPair);

        // This is the table.
        if (header_size(toc, word(toc, at)) != 0 && header_size(toc, word(toc, at + kPair)) != 0
            && (third == 0 || header_size(toc, third) != 0)) {
            return frontend ? std::nullopt : std::optional{at};
        }

        const s32 size = word(toc, at);

        // Not zeros behind the last header, and no header either.
        if (size != 0 && (size < 8 || size > kLargestHeader || size % 4 != 0)) {
            return std::nullopt;
        }

        if (frontend && size == 0x50 && at + 0x50 <= toc.size()) {
            return at;
        }

        // Zeros go a word at a time.
        at += size == 0 ? sizeof(s32) : static_cast<std::size_t>(size);
    }

    return std::nullopt;
}

// Returns the run of sectors at `at` of the table of contents, in the level file that starts at
// sector `file`.
LaterRange range_at(ByteView toc, std::size_t at, u32 file) {
    const s32 first = word(toc, at);
    const s32 count = word(toc, at + sizeof(s32));

    // The level has none.
    if (first <= 0 || count <= 0) {
        return {};
    }

    return {file + static_cast<u32>(first), static_cast<u32>(count)};
}

// Returns where a level's sound banks are: its own at `own` of the table of contents, its chunks'
// from `chunks`, in the level file that starts at sector `file`.
std::array<LaterRange, 4> sound_banks_at(
    ByteView toc, std::size_t own, std::size_t chunks, u32 file
) {
    std::array<LaterRange, 4> banks{};

    banks[0] = range_at(toc, own, file);

    // A level with fewer chunks names no bank for the rest.
    for (std::size_t chunk = 1; chunk < banks.size(); ++chunk) {
        banks[chunk] = range_at(toc, chunks + (chunk - 1) * kPair, file);
    }

    return banks;
}

// Returns where the files of the Deadlocked level whose header is at `header` of the table of
// contents start.
LaterLevelPlace deadlocked_place(ByteView toc, std::size_t header, u32 file) {
    LaterLevelPlace place;

    place.file = file;
    place.data = file + static_cast<u32>(word(toc, header + kDeadlockedData));
    place.deadlocked = true;
    place.sound_banks = sound_banks_at(
        toc, header + kDeadlockedSoundBank, header + kDeadlockedChunkSoundBanks, file
    );

    // A level has fewer missions than the header has room for.
    for (std::size_t mission = 0; mission < kMissions; ++mission) {
        place.missions.push_back(range_at(toc, header + kMissionData + mission * kPair, file));
        place.mission_sound_banks.push_back(
            range_at(toc, header + kMissionSoundBanks + mission * kPair, file)
        );
    }

    return place;
}

// Returns `bytes` unpacked when they are a WAD stream, else as they are.
std::vector<u8> unpacked(std::vector<u8> bytes) {
    return is_wad(bytes) ? wad_decompress(bytes) : std::move(bytes);
}

}  // namespace

std::vector<u8> read_later_toc(const IsoImage& iso) {
    const u64 sectors = iso.sector_count();
    const u64 size = sectors > kTocSector ? (sectors - kTocSector) * kSectorSize : 0;

    return iso.read_bytes(u64{kTocSector} * kSectorSize, std::min(kTocLimit, size));
}

std::vector<u8> read_frontend_program(const IsoImage& iso, ByteView toc) {
    const auto header = level_table(toc, true);

    if (!header) {
        return {};
    }

    // The file's first sector and the (sector, count) of its menu program.
    const s32 file = word(toc, *header + kFile);
    const s32 start = word(toc, *header + 0x20);
    const s32 count = word(toc, *header + 0x24);

    if (file < 0 || start < 0 || count <= 0) {
        return {};
    }

    return iso
        .read_sectors(static_cast<u32>(file) + static_cast<u32>(start), static_cast<u32>(count));
}

std::optional<LaterLevelPlace> find_later_level(ByteView toc, int level, bool deadlocked) {
    const std::optional<std::size_t> table = level_table(toc);

    // Not a later game's disc.
    if (!table) {
        return std::nullopt;
    }

    const std::size_t end = std::min(toc.size(), *table + kMostLevels * kEntry);

    // Any of an entry's three pairs may be the level's.
    for (std::size_t at = *table; at + kPair <= end; at += kPair) {
        const s32 sector = word(toc, at);

        // The level's sound or scenes, or nothing.
        if (header_size(toc, sector) != (deadlocked ? kDeadlockedHeader : kLevelHeader)) {
            continue;
        }

        const std::size_t header = header_at(sector);

        // Another level's.
        if (word(toc, header + kNumber) != level) {
            continue;
        }

        const auto file = static_cast<u32>(word(toc, header + kFile));

        if (deadlocked) {
            return deadlocked_place(toc, header, file);
        }

        LaterLevelPlace place;

        place.file = file;
        place.data = file + static_cast<u32>(word(toc, header + kData));
        place.gameplay = file + static_cast<u32>(word(toc, header + kGameplay));
        place.gameplay_sectors =
            static_cast<u32>(word(toc, header + kGameplay + sizeof(s32)));
        place.sound_banks =
            sound_banks_at(toc, header + kSoundBank, header + kChunkSoundBanks, file);

        return place;
    }

    return std::nullopt;
}

std::vector<u8> read_later_part(
    const IsoImage& iso, const LaterLevelPlace& place, LaterLevelPart part
) {
    const u64 data = u64{place.data} * kSectorSize;
    const u64 index = static_cast<u64>(part) + (place.deadlocked ? 1u : 0u);
    const std::vector<u8> slot = iso.read_bytes(data + index * kPair, kPair);
    const s32 offset = word(slot, 0);
    const s32 size = word(slot, sizeof(s32));

    // The level has no such part.
    if (size <= 0) {
        return {};
    }

    return unpacked(iso.read_bytes(data + static_cast<u64>(offset), static_cast<u64>(size)));
}

std::vector<u8> read_later_gameplay(const IsoImage& iso, const LaterLevelPlace& place) {
    // Deadlocked's is among the level data's parts.
    if (place.deadlocked) {
        return read_later_part(iso, place, LaterLevelPart::Gameplay);
    }

    return unpacked(iso.read_sectors(place.gameplay, place.gameplay_sectors));
}

std::vector<u8> read_later_sound_bank(
    const IsoImage& iso, const LaterLevelPlace& place, std::size_t bank
) {
    // The level has no such bank.
    if (bank >= place.sound_banks.size() || place.sound_banks[bank].count == 0) {
        return {};
    }

    return unpacked(iso.read_sectors(place.sound_banks[bank].first, place.sound_banks[bank].count));
}

std::vector<u8> read_later_mission(
    const IsoImage& iso, const LaterLevelPlace& place, std::size_t mission, LaterMissionPart part
) {
    // The level has no such mission.
    if (mission >= place.missions.size() || place.missions[mission].count == 0) {
        return {};
    }

    const LaterRange range = place.missions[mission];
    const u64 file = u64{place.file} * kSectorSize;
    const std::vector<u8> pair =
        iso.read_bytes(u64{range.first} * kSectorSize + static_cast<u64>(part) * kPair, kPair);
    const s32 offset = word(pair, 0);
    const s32 size = word(pair, sizeof(s32));

    // The mission brings none.
    if (offset <= 0 || size <= 0) {
        return {};
    }

    return unpacked(iso.read_bytes(file + static_cast<u64>(offset), static_cast<u64>(size)));
}

std::vector<u8> read_later_mission_sound_bank(
    const IsoImage& iso, const LaterLevelPlace& place, std::size_t mission
) {
    // The level has no such bank.
    if (mission >= place.mission_sound_banks.size()
        || place.mission_sound_banks[mission].count == 0) {
        return {};
    }

    const LaterRange range = place.mission_sound_banks[mission];

    return unpacked(iso.read_sectors(range.first, range.count));
}

}  // namespace openrac::assets::disc
