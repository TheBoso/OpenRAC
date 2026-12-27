#include "track.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace annihilation {
namespace {

using openrac::gaddr;

constexpr gaddr kMobys = 0x001DF41C;             // annihilation_moby_base
constexpr gaddr kUpdateBounds = 0x0043CC00;      // moby_update_bounds(moby)
constexpr gaddr kRecordMotion = 0x0044D4C8;      // moby_record_motion(record, movement, old angles, new angles)
constexpr gaddr kFireStart = 0x003A6C90;         // fire_hazard_activate(moby, position, ?, delay, burn, period, controller, key)
constexpr gaddr kFallingPlace = 0x003BA000;      // collapsing_platform_place(moby, position, how long it shakes, controller, key)
constexpr gaddr kFallingReturn = 0x003BA098;     // collapsing_platform_return(moby)
constexpr gaddr kParticleFree = 0x004609C0;      // particle_free(particle)
constexpr gaddr kSoundsStop = 0x004A95C0;        // class_sounds_stop(sound, moby)

// A moby's fields.
constexpr gaddr kPosition = 0x10, kState = 0x20, kUpdateFrom = 0x30, kDrawn = 0x31, kDrawFrom = 0x32, kMode = 0x34, kUpdate = 0x64,
                kVars = 0x68, kClass = 0xAA, kRotation = 0xF0;
constexpr std::uint16_t kHasRecords = 0x20;      // its variables begin with pointers: its damage, ..., how it moves
constexpr std::uint16_t kUnseen = 0x41;
constexpr int kReady = 1;                        // the state of a tile that waits to be used
// The tiles' own variables: how it moves, who asks for it, and a fire's nine flames.
constexpr gaddr kMoves = 8, kMotion = 0x30, kMotionFlags = 0x6C, kKey = 0x70, kController = 0x74, kFlames = 0x130;
constexpr int kFlameCount = 9;
constexpr std::uint32_t kVarsSize = 0x200;
constexpr std::size_t kMadeMax = kPiecesMax + kCheckpointsMax + 1;  // the marks as well
constexpr int kAnyKey = 1;
constexpr std::uint32_t kCarries = 0x10;          // as the arena's sliding blocks have it

constexpr int kSeenFrom = 200, kRunsFrom = 100;  // units

// Where the arena's own courses start: the edge of the pad in the canyon lies six units ahead of it, and
// their first tiles eight.
constexpr float kOrigin[3] = {462.0f, 245.3f, 426.0f};
constexpr float kAhead = 1.5707964f, kDegree = 0.017453293f;

int ticks_of(float seconds) { return static_cast<int>(std::lround(seconds * 60.0f)); }

}  // namespace

void Track::place(const Spot& spot, float (&position)[3]) {
    for (int i = 0; i < 3; ++i) position[i] = kOrigin[i] + spot.at[i];
}

float Track::yaw(const Spot& spot) { return std::remainder(kAhead + spot.turn * kDegree, 6.2831853f); }

gaddr Track::moby(int slot) const { return mod_.memory().read<gaddr>(kMobys) + (static_cast<gaddr>(slot) << 8); }

bool Track::gone(const Made& made) const {
    const auto& memory = mod_.memory();
    const gaddr at = moby(made.slot);
    return memory.read<std::uint8_t>(at + kState) >= 0x80 || memory.read<std::uint16_t>(at + kClass) != piece_class(made.piece);
}

bool Track::build(const Course& course) {
    made_.clear();
    ticks_ = 0;
    for (std::size_t i = 0; i < course.pieces.size(); ++i)
        if (!make(course.pieces[i], i)) return false;
    for (std::size_t i = 0; i < course.checkpoints.size(); ++i) {
        if (!make(mark_of(course.checkpoints[i], false), kPiecesMax + i)) return false;
        made_.back().checkpoint = static_cast<int>(i);
    }
    return make(mark_of(course.finish, true), kMadeMax - 1);
}

bool Track::make(const Piece& piece, std::size_t index) {
    const auto& memory = mod_.memory();
    const PieceInfo& info = piece_info(piece.kind);
    openrac_spawn_from from{};
    from.oclass = piece_class(piece);
    from.level = piece_level(piece);
    from.scale = piece.scale == 1.0f ? 0.0f : piece.scale;
    place(piece.spot, from.position);
    from.position[2] += info.lift;
    from.yaw = std::remainder(yaw(piece.spot) + info.turn * kDegree, 6.2831853f);
    std::copy(from.position, from.position + 3, from.centre);
    std::fill(from.extent, from.extent + 3, 8.0f);
    const int slot = mod_.moby_spawn_from(from);
    if (slot < 0) return false;
    Made made{slot, piece};
    std::copy(from.position, from.position + 3, made.home);
    const gaddr at = moby(slot);
    // A crate is as the game has it, and so is an object that runs.
    const bool object = piece.kind == PieceKind::Object, works = piece.kind == PieceKind::Falling || piece.kind == PieceKind::Fire;
    if ((object && !piece.runs) || (!object && info.moves) || works) {
        if (!(made.vars = own_vars(at, index, !object))) return false;
        if (piece.moving()) memory.write<std::uint32_t>(made.vars + kMotionFlags, memory.read<std::uint32_t>(made.vars + kMotionFlags) | kCarries);
        if (!works) memory.write<gaddr>(at + kUpdate, 0);
    }
    made_.push_back(made);
    set_going(made);
    if (const auto bounds = mod_.function_at<void (*)(gaddr)>(kUpdateBounds)) bounds(at);
    return true;
}

// OpenRAC has settings for a few mobys at once: the pieces have theirs here. `kept`: as they were.
gaddr Track::own_vars(gaddr at, std::size_t index, bool kept) const {
    const auto& memory = mod_.memory();
    const gaddr blocks = mod_.guest_block("pieces", kMadeMax * kVarsSize);
    if (!blocks || index >= kMadeMax) return 0;
    const gaddr ours = blocks + static_cast<gaddr>(index) * kVarsSize, theirs = memory.read<gaddr>(at + kVars);
    std::memset(memory.pointer(ours), 0, kVarsSize);
    if (theirs && kept) {
        std::memcpy(memory.pointer(ours), memory.pointer(theirs), kVarsSize);
        // The pointers in it are to itself.
        for (gaddr i = 0; i < kVarsSize; i += 4)
            if (const gaddr word = memory.read<gaddr>(ours + i); word >= theirs && word < theirs + kVarsSize)
                memory.write<gaddr>(ours + i, word - theirs + ours);
    }
    memory.write<gaddr>(ours + kMoves, ours + kMotion);
    memory.write<gaddr>(at + kVars, ours);
    memory.write<std::uint16_t>(at + kMode, static_cast<std::uint16_t>((memory.read<std::uint16_t>(at + kMode) | kHasRecords) & ~kUnseen));
    return ours;
}

// A tile that does something is taken into use, as the arena's courses take those of their pools.
void Track::set_going(const Made& made) const {
    const auto& memory = mod_.memory();
    const gaddr at = moby(made.slot);
    if (made.piece.kind == PieceKind::Falling || made.piece.kind == PieceKind::Fire) {
        memory.write<std::uint8_t>(at + kState, kReady);
        memory.write<std::int32_t>(made.vars + kKey, -1);
        memory.write<gaddr>(made.vars + kController, 0);
        if (made.piece.kind == PieceKind::Falling) {
            const auto start = mod_.function_at<int (*)(gaddr, gaddr, int, int, int)>(kFallingPlace);
            if (start) start(at, at + kPosition, std::clamp(ticks_of(made.piece.holds), 1, 255), 0, kAnyKey);
        } else {
            // It waits, burns, and rests for what is left of the period.
            const auto start = mod_.function_at<int (*)(gaddr, gaddr, int, int, int, int, int, int)>(kFireStart);
            const int late = ticks_of(made.piece.late), burns = ticks_of(made.piece.burns), rests = ticks_of(made.piece.rests);
            if (start) start(at, at + kPosition, 0, late, burns, burns + rests, 0, kAnyKey);
        }
    }
    memory.write<std::uint8_t>(at + kDrawn, 1);
    memory.write<std::uint16_t>(at + kDrawFrom, kSeenFrom);
    memory.write<std::uint8_t>(at + kUpdateFrom, kRunsFrom);
}

void Track::reached(int checkpoint) {
    for (std::size_t i = 0; i < made_.size(); ++i)
        if (made_[i].checkpoint == checkpoint) {
            if (!gone(made_[i])) mod_.moby_kill(made_[i].slot);
            made_.erase(made_.begin() + static_cast<std::ptrdiff_t>(i));
            return;
        }
}

void Track::tick() {
    ++ticks_;
    for (std::size_t i = 0; i < made_.size();) {
        if (gone(made_[i])) {
            made_.erase(made_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        if (made_[i].piece.moving()) carry(made_[i]);
        ++i;
    }
}

// To and fro, gently, and whoever stands on it along: the game moves them by what is recorded here.
void Track::carry(const Made& made) const {
    const auto& memory = mod_.memory();
    const Piece& piece = made.piece;
    const float takes = std::max(1.0f, piece.takes * 60.0f), waits = piece.waits * 60.0f;
    const auto away = [&](int ticks) {
        float t = std::fmod(static_cast<float>(ticks), 2.0f * (takes + waits));
        if (t < waits) return 0.0f;
        if ((t -= waits) < takes) return 0.5f - 0.5f * std::cos(t / takes * 3.1415927f);
        if ((t -= takes) < waits) return 1.0f;
        return 0.5f + 0.5f * std::cos((t - waits) / takes * 3.1415927f);
    };
    const float now = away(ticks_), before = away(ticks_ - 1);
    const gaddr at = moby(made.slot), step = mod_.guest_block("step", 16);
    if (!step) return;
    for (gaddr i = 0; i < 3; ++i) {
        memory.write<float>(at + kPosition + i * 4, made.home[i] + piece.move[i] * now);
        memory.write<float>(step + i * 4, piece.move[i] * (now - before));
    }
    memory.write<float>(step + 12, 0.0f);
    if (made.vars)
        if (const auto record = mod_.function_at<void (*)(gaddr, gaddr, gaddr, gaddr)>(kRecordMotion)) record(made.vars + kMotion, step, at + kRotation, at + kRotation);
    if (now == before) return;
    if (const auto bounds = mod_.function_at<void (*)(gaddr)>(kUpdateBounds)) bounds(at);
}

void Track::put_back() {
    const auto& memory = mod_.memory();
    const auto take = mod_.function_at<void (*)(gaddr)>(kFallingReturn);
    const auto bounds = mod_.function_at<void (*)(gaddr)>(kUpdateBounds);
    for (const Made& made : made_) {
        if (made.piece.kind != PieceKind::Falling || gone(made)) continue;
        const gaddr at = moby(made.slot);
        if (take) take(at);
        for (gaddr i = 0; i < 3; ++i) memory.write<float>(at + kPosition + i * 4, made.home[i]);
        set_going(made);
        if (bounds) bounds(at);
    }
}

// A fire's flames and its sound are not its moby's: they would stay.
void Track::quench(const Made& made) const {
    const auto& memory = mod_.memory();
    if (const auto stop = mod_.function_at<void (*)(int, gaddr)>(kSoundsStop)) stop(0, moby(made.slot));
    const auto put_out = mod_.function_at<void (*)(gaddr)>(kParticleFree);
    for (gaddr i = 0; i < kFlameCount; ++i) {
        const gaddr flame = memory.read<gaddr>(made.vars + kFlames + i * 4);
        if (flame && put_out) put_out(flame);
        memory.write<gaddr>(made.vars + kFlames + i * 4, 0);
    }
}

void Track::remove() {
    for (const Made& made : made_) {
        if (gone(made)) continue;
        if (made.piece.kind == PieceKind::Fire) quench(made);
        mod_.moby_kill(made.slot);
    }
    made_.clear();
}

}  // namespace annihilation
