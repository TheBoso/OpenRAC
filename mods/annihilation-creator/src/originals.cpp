#include "originals.hpp"

#include <algorithm>
#include <cmath>

#include "arena_memory.hpp"
#include "catalogue.hpp"
#include "track.hpp"

namespace annihilation {
namespace {

using namespace level7;

constexpr int kCount = 8;

// arena_challenge_menu_table: a line of the arena's menu each, with its kind, which of that kind it is and
// the number of its name's text.
constexpr gaddr kTable = 0x002BC920, kRow = 0x24, kRowKind = 0, kRowIndex = 2, kRowName = 0x14;
constexpr int kRows = 31, kIsCourse = 1;
constexpr gaddr kTextGet = 0x0041B118;                   // text_get(number)

// A placer's variables (arena_object_placer_start): for each course what it puts down, and with what times.
constexpr gaddr kTile = 0, kShakes = 8, kDelays = 0x10, kBurns = 0x20, kPeriods = 0x30, kOffsets = 0x40;
constexpr int kPlacer = 0x1A4A;
enum { kFloorTile = 1, kFallingTile = 2, kFireTile = 3 };
constexpr float kTileUp = 0.5446f;                       // from the middle of a tile to where one stands on it

// Whom the arena brings in for a course (arena_l07_challenge_start): where among their variables the
// courses are that they are in, where they stand, and which moby lets them out, -1 for none.
struct Guard {
    int oclass, as;                                      // as: the one of the catalogue
    gaddr in, home, from;
};
constexpr Guard kGuards[] = {
    {0x19D2, 0x19D2, 0x270, 0x240, 0x298}, {0x1A85, 0x19D2, 0x270, 0x240, 0x298}, {0x1D88, 0x19D2, 0x270, 0x240, 0x298},
    {0x19BD, 0x19BD, 0x480, 0x440, 0x4C0}, {0x1ADB, 0x19BD, 0x480, 0x440, 0x4C0}, {0x1D8A, 0x19BD, 0x480, 0x440, 0x4C0},
    {0x19BE, 0x19BE, 0x370, 0x340, 0x3AC}, {0x1A9B, 0x19BE, 0x370, 0x340, 0x3AC}, {0x1D89, 0x19BE, 0x370, 0x340, 0x3AC},
    {0x1769, 0x1769, 0x2A0, 0x280, 0x428}, {0x1B36, 0x1769, 0x2A0, 0x280, 0x428}, {0x1D8B, 0x1769, 0x2A0, 0x280, 0x428},
};
constexpr int kRoams = 10;

// Where a course ends (arena_announcer_track_areas' seventh and fifteenth): on the lift at the end of the
// left way, or of the right one. Its last tiles say which way it goes.
constexpr Spot kLeftEnd{{-10.5f, 244.9f, 9.0f}, 0}, kRightEnd{{10.3f, 244.3f, 6.0f}, 0};
constexpr float kLastStretch = 210.0f;

constexpr float kApart = 1.5f, kOut = 3.0f, kLava = 420.5f;

std::string text(openrac::Mod& mod, int number) {
    const auto get = mod.function_at<gaddr (*)(int)>(kTextGet);
    std::string name;
    gaddr at = get ? get(number) : 0;
    if (!at) return name;
    for (; name.size() < static_cast<std::size_t>(kNameMax); ++at) {
        const auto c = mod.memory().read<std::uint8_t>(at);
        if (c == 0) break;
        if (c >= 0x20 && c < 0x7F) name += static_cast<char>(c);
    }
    return name;
}

Spot spot_of(const float (&position)[3], float yaw = 1.5707964f) {
    Spot spot;
    float start[3];
    Track::place(Spot{}, start);
    // To the hundredth: no digits in the file that mean nothing.
    for (int i = 0; i < 3; ++i) spot.at[i] = std::round((position[i] - start[i]) * 100.0f) / 100.0f + 0.0f;
    spot.turn = turned((yaw - Track::yaw(Spot{})) * 57.29578f);
    return spot;
}

float seconds(int ticks) { return std::round(static_cast<float>(ticks) / 6.0f) / 10.0f; }

struct Reader {
    openrac::Mod& mod;
    const openrac::Memory& memory;
    int index;

    void point(gaddr at, float (&to)[3]) const {
        for (gaddr i = 0; i < 3; ++i) to[i] = memory.read<float>(at + i * 4);
    }

    // What a placer puts down for the course; false for nothing.
    bool tile(gaddr moby, Piece& piece) const {
        const gaddr vars = memory.read<gaddr>(moby + kVars), one = static_cast<gaddr>(index);
        const int kind = memory.read<std::uint8_t>(vars + kTile + one);
        if (kind != kFloorTile && kind != kFallingTile && kind != kFireTile) return false;
        const auto ticks = [&](gaddr list) { return static_cast<int>(memory.read<std::int16_t>(vars + list + one * 2)); };
        piece.kind = kind == kFloorTile ? PieceKind::Floor : kind == kFallingTile ? PieceKind::Falling : PieceKind::Fire;
        if (kind == kFallingTile) piece.holds = std::max(0.1f, seconds(memory.read<std::uint8_t>(vars + kShakes + one)));
        if (kind == kFireTile) {
            piece.burns = std::clamp(seconds(ticks(kBurns)), 0.1f, 20.0f);
            piece.rests = std::clamp(seconds(ticks(kPeriods) - ticks(kBurns)), 0.5f, 20.0f);
            piece.late = std::fmod(std::max(0.0f, seconds(ticks(kOffsets))), piece.rests);
            piece.late = std::round(piece.late * 10.0f) / 10.0f;
        }
        float at[3];
        point(moby + kPosition, at);
        at[2] += kTileUp;
        piece.spot = spot_of(at);
        return true;
    }

    // Whom it is, and where they stand. One that comes out of a hatch or a machine stands beside it.
    bool guard(gaddr moby, const std::vector<Placed>& others, Placed& placed) const {
        const int oclass = memory.read<std::uint16_t>(moby + kClass);
        const auto it = std::find_if(std::begin(kGuards), std::end(kGuards), [&](const Guard& each) { return each.oclass == oclass; });
        if (it == std::end(kGuards)) return false;
        const gaddr vars = memory.read<gaddr>(moby + kVars);
        if (memory.read<std::uint8_t>(vars + it->in + static_cast<gaddr>(index)) == 0) return false;
        placed.group.oclass = it->as;
        placed.group.level = kArenaLevel;
        placed.group.count = 1;
        placed.group.required = false;
        placed.roams = kRoams;
        float at[3];
        point(vars + it->home, at);
        placed.spot = spot_of(at, memory.read<float>(vars + it->home + 0x18));
        const int from = memory.read<std::int32_t>(vars + it->from);
        const auto taken = [&](const Spot& spot) {
            return std::any_of(others.begin(), others.end(), [&](const Placed& each) {
                return std::hypot(each.spot.at[0] - spot.at[0], each.spot.at[1] - spot.at[1]) < kApart && std::fabs(each.spot.at[2] - spot.at[2]) < kApart;
            });
        };
        if (from < 0) return !taken(placed.spot);
        point(memory.read<gaddr>(kMobys) + (static_cast<gaddr>(from) << 8) + kPosition, at);
        for (int i = 0; i < 8; ++i) {
            const float way = static_cast<float>(i) * 0.7853982f;
            const float above[3] = {at[0] + kOut * std::cos(way), at[1] + kOut * std::sin(way), at[2] + 2.0f};
            const float below[3] = {above[0], above[1], at[2] - 4.0f}, over[3] = {at[0], at[1], at[2] + 2.0f};
            float hit[3];
            if (first_hit(mod, over, above, kSolid, 0, hit) || !first_hit(mod, above, below, kSolid, 0, hit) || hit[2] < kLava) continue;
            const Spot there = spot_of(hit, memory.read<float>(vars + it->home + 0x18));
            if (taken(there)) continue;
            placed.spot = there;
            return true;
        }
        return false;
    }
};

// So many of them, from all along the course.
template <class T>
void thin(std::vector<T>& list, std::size_t most) {
    if (list.size() <= most) return;
    std::vector<T> kept;
    for (std::size_t i = 0; i < most; ++i) kept.push_back(list[i * list.size() / most]);
    list = std::move(kept);
}

}  // namespace

std::vector<std::string> original_names(openrac::Mod& mod) {
    std::vector<std::string> names;
    if (mod.play_status().level != kArenaLevel) return names;
    const auto& memory = mod.memory();
    names.resize(kCount);
    for (int i = 0; i < kRows; ++i) {
        const gaddr row = kTable + static_cast<gaddr>(i) * kRow;
        const int index = memory.read<std::int16_t>(row + kRowIndex);
        if (memory.read<std::uint8_t>(row + kRowKind) != kIsCourse || index < 0 || index >= kCount) continue;
        names[static_cast<std::size_t>(index)] = text(mod, memory.read<std::int32_t>(row + kRowName));
    }
    for (int i = 0; i < kCount; ++i)
        if (names[static_cast<std::size_t>(i)].empty()) names[static_cast<std::size_t>(i)] = "Course " + std::to_string(i + 1);
    return names;
}

Challenge original(openrac::Mod& mod, int index) {
    const auto& memory = mod.memory();
    const Reader reader{mod, memory, index};
    Challenge challenge = new_challenge();
    challenge.rounds.clear();
    challenge.name = original_names(mod).at(static_cast<std::size_t>(index));
    challenge.course.emplace();
    Course& course = *challenge.course;
    course.finish = kLeftEnd;
    for (gaddr at = memory.read<gaddr>(kMobys), end = memory.read<gaddr>(kMobysEnd); at < end; at += 0x100) {
        if (memory.read<std::uint8_t>(at + kState) >= 0x80 || memory.read<gaddr>(at + kVars) == 0) continue;
        Piece piece;
        Placed placed;
        if (memory.read<std::uint16_t>(at + kClass) == kPlacer) {
            if (!reader.tile(at, piece)) continue;
            if (piece.spot.at[1] > kLastStretch && piece.spot.at[0] > 0) course.finish = kRightEnd;
            course.pieces.push_back(piece);
        } else if (reader.guard(at, course.placed, placed)) {
            course.placed.push_back(placed);
        }
    }
    const auto before = [](const auto& a, const auto& b) { return a.spot.at[1] < b.spot.at[1]; };
    std::stable_sort(course.pieces.begin(), course.pieces.end(), before);
    std::stable_sort(course.placed.begin(), course.placed.end(), before);
    thin(course.pieces, static_cast<std::size_t>(kPiecesMax));
    thin(course.placed, static_cast<std::size_t>(kPlacedMax));
    return challenge;
}

}  // namespace annihilation
