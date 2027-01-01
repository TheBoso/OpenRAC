// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// A level's files on Up Your Arsenal's disc, and on Deadlocked's, as extractor/wads.py (WadDisc, level_ranges and
// DATA_SECTIONS) reads them. The table of contents starts at sector 1001: global headers, each
// sized by its first word (the last padded with zeros), then the level table, three (header sector,
// sector count) pairs a level. A level's header is 0x60 bytes: +4 the file's first sector, +8 the
// level's number, +0x10 and +0x20 the (sector, sector count) of the level data and of the gameplay
// file, +0x18 and from +0x48 those of the sound banks. The level data opens with an (offset, size) pair for each of its parts.
//
// Deadlocked's header is 0xC68 bytes: the level data is at +0x18, its sound bank at +0x20 and those
// of its chunks from +0x40; its gameplay file is a part of the level data. From +0x460 it has the
// ranges of 128 missions' data and from +0x860 those of their sound banks. A mission's data opens
// with two (offset, size) pairs, from the level file's start: its mobys and its moby classes
// (docs/engine/formats/LATER_GAMES.md, section 2.11).

#pragma once

#include <array>
#include <optional>
#include <vector>

#include "assets/bytes.h"
#include "assets/disc/iso9660.h"

namespace openrac::assets::disc {

// A run of sectors of the disc; none when `count` is 0.
struct LaterRange {
    u32 first = 0;
    u32 count = 0;
};

// Where the files of a level start, in sectors of the disc.
struct LaterLevelPlace {
    u32 file = 0;              // The level's file.
    u32 data = 0;              // The level data.
    u32 gameplay = 0;          // The gameplay file; on Deadlocked a part of the level data.
    u32 gameplay_sectors = 0;  // How long the gameplay file is.
    bool deadlocked = false;   // One extra range before the program.
    // The level's own sound bank, and those of its chunks.
    std::array<LaterRange, 4> sound_banks{};
    // Deadlocked's missions: each one's data and sound bank; empty on Up Your Arsenal's disc.
    std::vector<LaterRange> missions;
    std::vector<LaterRange> mission_sound_banks;
};

// What a mission's data holds, by its place in the two pairs it opens with.
enum class LaterMissionPart : u8 {
    Instances = 0,  // Its mobys, their settings and their groups.
    Classes = 1     // The moby classes it brings.
};

// The parts of the level data, by their place in its list.
enum class LaterLevelPart : u8 {
    Program = 0,    // The level's own code and data.
    CoreIndex = 1,  // The core header and its tables.
    CoreData = 9,   // What the tables point at.
    Gameplay = 11   // Deadlocked's gameplay file.
};

// Reads the table of contents of the disc `iso`. Throws IoError as its reads do.
[[nodiscard]] std::vector<u8> read_later_toc(const IsoImage& iso);

// Returns where level `level` is, or nothing when the table of contents `toc` does not list it.
[[nodiscard]] std::optional<LaterLevelPlace> find_later_level(
    ByteView toc, int level, bool deadlocked = false
);

// Deadlocked's menu program is in a global header, outside the level table.
[[nodiscard]] std::vector<u8> read_frontend_program(const IsoImage& iso, ByteView toc);

// Reads part `part` of the level at `place`, unpacked; empty when the level has none. Throws
// AssetError or IoError.
[[nodiscard]] std::vector<u8> read_later_part(
    const IsoImage& iso, const LaterLevelPlace& place, LaterLevelPart part
);

// Reads the gameplay file of the level at `place`, unpacked. Throws AssetError or IoError.
[[nodiscard]] std::vector<u8> read_later_gameplay(
    const IsoImage& iso, const LaterLevelPlace& place
);

// Reads sound bank `bank` of the level at `place`: 0 its own, 1 to 3 its chunks', unpacked; empty
// when it has none. Throws AssetError or IoError.
[[nodiscard]] std::vector<u8> read_later_sound_bank(
    const IsoImage& iso, const LaterLevelPlace& place, std::size_t bank
);

// Reads part `part` of mission `mission` of the Deadlocked level at `place`, unpacked; empty when it
// has none. Throws AssetError or IoError.
[[nodiscard]] std::vector<u8> read_later_mission(
    const IsoImage& iso, const LaterLevelPlace& place, std::size_t mission, LaterMissionPart part
);

// Reads the sound bank of mission `mission` of the Deadlocked level at `place`, unpacked; empty when
// it has none. Throws AssetError or IoError.
[[nodiscard]] std::vector<u8> read_later_mission_sound_bank(
    const IsoImage& iso, const LaterLevelPlace& place, std::size_t mission
);

}  // namespace openrac::assets::disc
