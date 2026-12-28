#include "track.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "catalogue.hpp"
#include "shared.hpp"

namespace annihilation {
namespace {

using openrac::gaddr;

constexpr gaddr kFireStart = 0x003A6C90;         // fire_hazard_activate(moby, position, ?, delay, burn, period, controller, key)
constexpr gaddr kFallingPlace = 0x003BA000;      // collapsing_platform_place(moby, position, how long it shakes, controller, key)
constexpr gaddr kFallingReturn = 0x003BA098;     // collapsing_platform_return(moby)

// A moby's fields.
constexpr gaddr kBall = 0x00, kPosition = 0x10, kState = 0x20, kUpdateFrom = 0x30, kDrawn = 0x31, kDrawFrom = 0x32, kMode = 0x34, kUpdate = 0x64,
                kVars = 0x68, kClass = 0xAA, kRotation = 0xF0, kOpacity = 0x23;
constexpr std::uint16_t kHasRecords = 0x20;      // its variables begin with pointers: its damage, ..., how it moves
constexpr std::uint16_t kUnseen = 0x41;
constexpr int kReady = 1;                        // the state of a tile that waits to be used
// The tiles' own variables: how it moves, who asks for it, and a fire's nine flames.
constexpr gaddr kMoves = 8, kMotion = 0x30, kMotionFlags = 0x6C, kKey = 0x70, kController = 0x74, kFlames = 0x130;
constexpr int kFlameCount = 9;
constexpr std::uint32_t kVarsSize = 0x200;
constexpr gaddr kWave = 0x150;  // of a barricade's: which mission it is of
constexpr gaddr kParts = 0x7C;  // which of its parts a moby has: those that break off
constexpr std::uint32_t kWallParts = 0x3FF;
// The marks as well, and what is in hand. Those that only stand there have none of their own: the first is for all of them.
constexpr std::size_t kRoomsMax = 1 + kPiecesMax + kCheckpointsMax + 3;
constexpr int kAnyKey = 1;
constexpr std::uint32_t kCarries = 0x10;          // as the arena's sliding blocks have it

constexpr float kRoundLower = 0.06f;              // how much lower one stands on a round floor than on a tile

// Scenery. A moby's own size, its class and the shape the game's collision has of it; and of a class.
constexpr gaddr kScale = 0x2C, kClassAt = 0x24, kShape = 0x98, kClassShape = 0x10, kClassBall = 0x30;
constexpr std::uint32_t kClassSize = 0x100, kSceneryMemory = 0x34000;
// How near the hero scenery is solid, and until how far; so much nearer for anyone else. And for how many
// shells at once, each a moby.
constexpr float kSolidFrom = 48.0f, kSolidUntil = 60.0f, kOthersLess = 34.0f;
constexpr int kHullsMost = 100;

constexpr int kSeenFrom = 200, kRunsFrom = 100;  // units

// Where the arena's own courses start: the edge of the pad in the canyon lies six units ahead of it, and
// their first tiles eight.
constexpr float kOrigin[3] = {462.0f, 245.3f, 426.0f};
// One of the two for all there is: there is one course at a time.
float course_origin[3] = {kOrigin[0], kOrigin[1], kOrigin[2]};
constexpr float kAhead = 1.5707964f, kDegree = 0.017453293f;

// Between two parts of all there is to see of a moby, to and fro.
std::uint8_t breath(int ticks, float least, float most) {
    const float part = 0.5f + 0.5f * std::sin(static_cast<float>(ticks) * 0.12f);
    return static_cast<std::uint8_t>(128.0f * (least + (most - least) * part));
}

int ticks_of(float seconds) { return static_cast<int>(std::lround(seconds * 60.0f)); }

}  // namespace

void Track::place(const Spot& spot, float (&position)[3]) {
    for (int i = 0; i < 3; ++i) position[i] = course_origin[i] + spot.at[i];
}

Spot Track::spot_at(const float (&position)[3]) {
    Spot spot;
    for (int i = 0; i < 3; ++i) spot.at[i] = position[i] - course_origin[i];
    return spot;
}

void Track::set_origin(const Vec* origin) {
    const float to[3] = {origin ? origin->x : kOrigin[0], origin ? origin->y : kOrigin[1], origin ? origin->z : kOrigin[2]};
    std::copy(to, to + 3, course_origin);
}

float Track::yaw(const Spot& spot) { return std::remainder(kAhead + spot.turn * kDegree, 6.2831853f); }

Track::Store Track::own_store(openrac::Mod& mod) {
    return {[&mod] { return mod.guest_block("scenery", kSceneryMemory); }, [&mod] { return mod.guest_block("pieces", rooms_size(kRoomsMax)); }, kSceneryMemory, kRoomsMax};
}

std::uint32_t Track::rooms_size(std::size_t rooms) { return static_cast<std::uint32_t>(rooms) * kVarsSize; }

gaddr Track::moby(int slot) const { return moby_in(mod_, slot); }

bool Track::gone(const Made& made) const {
    const auto& memory = mod_.memory();
    const gaddr at = moby(made.slot);
    return memory.read<std::uint8_t>(at + kState) >= 0x80 || memory.read<std::uint16_t>(at + kClass) != piece_class(made.piece);
}

bool Track::build(const Course& course) {
    clear();
    ticks_ = 0;
    for (const Piece& piece : course.pieces)
        if (!make(piece)) return false;
    for (std::size_t i = 0; i < course.checkpoints.size(); ++i) {
        if (!make(mark_of(course.checkpoints[i], false))) return false;
        made_.back().checkpoint = static_cast<int>(i);
    }
    // Objectives have no mark: the line at the foot says what there is to do.
    return !course.objectives.empty() || make(mark_of(course.finish, true));
}

std::size_t Track::free_room() const {
    std::vector<bool> used(store_.rooms);
    used[0] = true;
    for (const std::vector<Made>* each : {&made_, &hand_})
        for (const Made& made : *each)
            if (made.room < used.size()) used[made.room] = true;
    return static_cast<std::size_t>(std::find(used.begin(), used.end(), false) - used.begin());
}

bool Track::show(const std::vector<Piece>& pieces) {
    const int pointed = pointed_;
    point_at(-1);
    std::vector<bool> stays(made_.size());
    std::vector<const Piece*> wanted, elsewhere;
    for (const Piece& piece : pieces) {
        std::size_t i = 0;
        while (i < made_.size() && (stays[i] || !(made_[i].piece == piece) || gone(made_[i]))) ++i;
        if (i < made_.size()) stays[i] = true;
        else elsewhere.push_back(&piece);
    }
    // One that is only in another place now goes there, but for those whose own code knows where it was.
    for (const Piece* piece : elsewhere) {
        const auto same = [piece](Piece there) {
            std::copy(piece->spot.at, piece->spot.at + 3, there.spot.at);
            return there == *piece && piece->kind != PieceKind::Falling && piece->kind != PieceKind::Fire;
        };
        std::size_t i = 0;
        while (i < made_.size() && (stays[i] || !same(made_[i].piece) || gone(made_[i]))) ++i;
        if (i == made_.size()) {
            wanted.push_back(piece);
            continue;
        }
        stays[i] = true;
        made_[i].piece = *piece;
        place(piece->spot, made_[i].home);
        made_[i].home[2] += piece_info(piece->kind).lift;
        put_at(made_[i], made_[i].home);
    }
    for (std::size_t i = made_.size(); i-- > 0;)
        if (!stays[i]) {
            kill(made_[i]);
            made_.erase(made_.begin() + static_cast<std::ptrdiff_t>(i));
        }
    bool all = true;
    for (const Piece* piece : wanted) all = make(*piece, true) && all;
    shown_ = pieces;
    if (pointed < static_cast<int>(pieces.size())) point_at(pointed);
    return all;
}

const Track::Made* Track::own(int id) const {
    const auto at = std::find_if(made_.begin(), made_.end(), [id](const Made& each) { return each.id == id; });
    return id < 0 || at == made_.end() || gone(*at) ? nullptr : &*at;
}

int Track::add(const Piece& piece) {
    const std::size_t first = made_.size();
    const bool all = make(piece);
    ++last_id_;
    for (std::size_t i = first; i < made_.size(); ++i) made_[i].id = last_id_;
    if (!all) drop(last_id_);
    return all ? last_id_ : -1;
}

int Track::slot(int id) const {
    const Made* made = own(id);
    return made ? made->slot : -1;
}

std::vector<int> Track::slots(int id) const {
    std::vector<int> list;
    const Made* made = own(id);
    if (!made) return list;
    for (const Made& each : made_)
        if (each.id == id && !gone(each)) list.push_back(each.slot);
    for (const Hull& hull : made->hulls)
        if (hull.block && hull.slot != made->slot) list.push_back(hull.slot);
    return list;
}

bool Track::shift(int id, const Spot& spot) {
    if (!own(id)) return false;
    const auto& memory = mod_.memory();
    const Made* first = nullptr;
    for (Made& made : made_) {
        if (made.id != id || gone(made)) continue;
        const PieceInfo& info = piece_info(made.piece.kind);
        Spot to = spot;
        // What fills it is a little lower.
        if (first) to.at[2] -= kRoundLower;
        else first = &made;
        if (made.piece.spot.turn != to.turn) {
            const float facing = std::remainder(yaw(to) + info.turn * kDegree, 6.2831853f);
            memory.write<float>(moby(made.slot) + kRotation + 8, facing);
            for (std::size_t i = 1; i < made.hulls.size(); ++i)
                if (made.hulls[i].block) memory.write<float>(moby(made.hulls[i].slot) + kRotation + 8, facing);
        }
        made.piece.spot = to;
        place(to, made.home);
        made.home[2] += info.lift;
        put_at(made, made.home);
    }
    return true;
}

void Track::drop(int id) {
    for (std::size_t i = made_.size(); id >= 0 && i-- > 0;)
        if (made_[i].id == id) {
            kill(made_[i]);
            made_.erase(made_.begin() + static_cast<std::ptrdiff_t>(i));
        }
}

void Track::show_hand(const Piece* piece) {
    if (!hand_.empty()) {
        Piece here = hand_[0].piece;
        if (piece) here.spot = piece->spot;
        if (!piece || !(here == *piece) || hand_[0].piece.spot.turn != piece->spot.turn || gone(hand_[0])) {
            kill(hand_[0]);
            hand_.clear();
        }
    }
    if (!piece) return;
    if (hand_.empty()) {
        if (!make(*piece, true)) return;
        hand_.push_back(made_.back());
        made_.pop_back();
    }
    Made& made = hand_[0];
    made.piece.spot = piece->spot;
    place(piece->spot, made.home);
    made.home[2] += piece_info(piece->kind).lift;
    put_at(made, made.home);
    fade(made, breath(++pointed_ticks_, 0.25f, 0.65f));
}

const Track::Made* Track::made_of(int index) const {
    if (index < 0 || index >= static_cast<int>(shown_.size())) return nullptr;
    for (const Made& made : made_)
        if (made.piece == shown_[static_cast<std::size_t>(index)]) return &made;
    return nullptr;
}

bool Track::ball(int index, float (&middle)[3], float& radius) const {
    const Made* made = made_of(index);
    if (!made || gone(*made) || made->prop >= 0) return false;
    const auto& memory = mod_.memory();
    const auto read = [&](int slot, float (&at)[3]) {
        for (gaddr i = 0; i < 3; ++i) at[i] = memory.read<float>(moby(slot) + kBall + i * 4);
        float size = memory.read<float>(moby(slot) + kBall + 12);
        if (size > 100.0f) {
            // One that has not been drawn yet, as a boss asleep, has it in the units of its model.
            for (float& each : at) each /= 1024.0f;
            size /= 1024.0f;
        }
        return size;
    };
    radius = read(made->slot, middle);
    if (has_upper(*made)) {
        float upper[3];
        radius = std::max(radius, read(made->upper, upper));
        for (int i = 0; i < 3; ++i) middle[i] = (middle[i] + upper[i]) / 2;
    }
    return radius > 0.05f && radius < 100.0f;
}

void Track::point_at(int index) {
    const auto& memory = mod_.memory();
    if (index != pointed_) {
        if (const Made* before = made_of(pointed_); before && !gone(*before)) {
            fade(*before, before->opacity);
            if (before->piece.moving()) put_at(*before, before->home);
        }
        pointed_ = index;
        pointed_ticks_ = 0;
    }
    const Made* here = made_of(index);
    if (!here || gone(*here)) return;
    fade(*here, breath(++pointed_ticks_, 0.55f, 1.0f));
    if (here->piece.moving()) carry(*here, pointed_ticks_);
}

void Track::put_at(const Made& made, const float (&position)[3]) const {
    each_moby(made, position);
    show_prop(made, position, 1.0f);
    join(made);
}

// The upper half is on the legs' first joint, as the game holds it there.
void Track::join(const Made& made) const {
    if (!has_upper(made)) return;
    if (const auto attach = shared<void (*)(gaddr, gaddr, int, int)>(mod_, Shared::Attach)) attach(moby(made.slot), moby(made.upper), 0, 0);
}

bool Track::has_upper(const Made& made) const {
    if (made.upper < 0) return false;
    const auto& memory = mod_.memory();
    const gaddr at = moby(made.upper);
    return memory.read<std::uint8_t>(at + kState) < 0x80 && memory.read<std::uint16_t>(at + kClass) == upper_of(made.piece.oclass);
}

void Track::fade(const Made& made, std::uint8_t opacity) const {
    if (made.prop >= 0) {
        // It is not seen through: less bright.
        float at[3];
        for (gaddr i = 0; i < 3; ++i) at[i] = mod_.memory().read<float>(moby(made.slot) + kPosition + i * 4);
        return show_prop(made, at, 0.5f + 0.5f * static_cast<float>(opacity) / 128.0f);
    }
    mod_.memory().write<std::uint8_t>(moby(made.slot) + kOpacity, opacity);
    if (has_upper(made)) mod_.memory().write<std::uint8_t>(moby(made.upper) + kOpacity, opacity);
}

void Track::complete(Made& made) const {
    const auto& memory = mod_.memory();
    const int upper = made.piece.kind == PieceKind::Object ? upper_of(made.piece.oclass) : 0;
    if (!upper) return;
    openrac_spawn_from from{};
    from.oclass = upper;
    from.level = made.piece.level;
    from.scale = made.piece.scale == 1.0f ? 0.0f : made.piece.scale;
    from.yaw = yaw(made.piece.spot);
    std::copy(made.home, made.home + 3, from.position);
    std::copy(made.home, made.home + 3, from.centre);
    std::fill(from.extent, from.extent + 3, 8.0f);
    if ((made.upper = mod_.moby_spawn_from(from)) < 0) return;
    const gaddr at = moby(made.upper);
    memory.write<gaddr>(at + kUpdate, 0);
    memory.write<std::uint16_t>(at + kMode, static_cast<std::uint16_t>(memory.read<std::uint16_t>(at + kMode) & ~(kHasRecords | kUnseen)));
    memory.write<std::uint8_t>(at + kDrawn, 1);
    memory.write<std::uint16_t>(at + kDrawFrom, kSeenFrom);
}

// On its side, if it is to lie: the game turns a moby round its front, its right and then the vertical.
void Track::lay(const Made& made) const {
    if (made.piece.kind != PieceKind::Object || (made.piece.tilt == 0 && made.piece.lean == 0)) return;
    const auto& memory = mod_.memory();
    for (const int slot : {made.slot, made.upper}) {
        if (slot < 0) continue;
        memory.write<float>(moby(slot) + kRotation, made.piece.tilt * kDegree);
        memory.write<float>(moby(slot) + kRotation + 4, made.piece.lean * kDegree);
    }
}

void Track::kill(Made& made) {
    if (has_upper(made)) mod_.moby_kill(made.upper);
    if (made.prop >= 0) mod_.prop_remove(made.prop);
    for (std::size_t i = 0; i < made.hulls.size(); ++i) soften(made, i);
    if (gone(made)) return;
    if (made.piece.kind == PieceKind::Fire) quench(made);
    mod_.moby_kill(made.slot);
}

bool Track::make(const Piece& piece, bool still) {
    const auto& memory = mod_.memory();
    const PieceInfo& info = piece_info(piece.kind);
    openrac_spawn_from from{};
    from.oclass = piece_class(piece);
    from.level = piece_level(piece);
    const bool scenery = piece.kind == PieceKind::Scenery;
    from.scale = piece.scale == 1.0f || scenery ? 0.0f : piece.scale;
    from.look = piece.look;
    from.look_level = look_level(piece.look, piece.level);
    place(piece.spot, from.position);
    from.position[2] += info.lift;
    from.yaw = std::remainder(yaw(piece.spot) + info.turn * kDegree, 6.2831853f);
    std::copy(from.position, from.position + 3, from.centre);
    std::fill(from.extent, from.extent + 3, 8.0f);
    const int slot = mod_.moby_spawn_from(from);
    if (slot < 0) return false;
    const gaddr at = moby(slot);
    // A crate is as the game has it, and so is an object that runs.
    const bool object = piece.kind == PieceKind::Object, works = piece.kind == PieceKind::Falling || piece.kind == PieceKind::Fire;
    Made made{slot, piece, object && !piece.moving() ? 0 : free_room()};
    std::copy(from.position, from.position + 3, made.home);
    if (still || (object && !piece.runs) || (!object && info.moves) || works) {
        if (!(made.vars = own_vars(at, made.room, !object && (info.moves || works)))) {
            mod_.moby_kill(slot);
            return false;
        }
        if (piece.moving()) memory.write<std::uint32_t>(made.vars + kMotionFlags, memory.read<std::uint32_t>(made.vars + kMotionFlags) | kCarries);
        if (!works) memory.write<gaddr>(at + kUpdate, 0);
    } else if ((piece_info(piece.kind).level == kArenaLevel || piece.kind == PieceKind::Barricade) && !move_vars(at, made.room, true)) {
        mod_.moby_kill(slot);
        return false;
    }
    if (piece.kind == PieceKind::Barricade) {
        // Its level keeps it out of sight until a mission of its own wants it, and it is a frame alone until it runs.
        memory.write<std::uint32_t>(at + kParts, kWallParts);
        memory.write<std::int32_t>(memory.read<gaddr>(at + kVars) + kWave, 0);
        memory.write<std::uint16_t>(at + kMode, static_cast<std::uint16_t>(memory.read<std::uint16_t>(at + kMode) & ~kUnseen));
    }
    set_going(made);
    made.opacity = memory.read<std::uint8_t>(at + kOpacity);
    if (still || (object && !piece.runs)) complete(made);
    lay(made);
    made_.push_back(made);
    if (const auto bounds = shared<void (*)(gaddr)>(mod_, Shared::UpdateBounds)) bounds(at);
    join(made);
    if (scenery) dress(made_.back(), !still && piece.solid);
    return still || piece.kind != PieceKind::Round || fill(piece);
}

// Its class, and with it its shape, once for all that are alike: 0 for no room.
gaddr Track::take_block(const SceneryKey& key, std::size_t shell, gaddr base) {
    const auto same = std::find_if(blocks_.begin(), blocks_.end(), [&](const Block& each) { return each.key == key && each.shell == shell; });
    if (same != blocks_.end()) {
        ++same->uses;
        return same->at;
    }
    const auto& memory = mod_.memory();
    const Shell& from = scenery_.shells(key)[shell];
    const gaddr all = store_.scenery();
    const auto size = kClassSize + static_cast<std::uint32_t>(from.bytes.size());
    if (!all) return 0;
    // The first gap it goes in. One that nobody uses stays until its room is wanted.
    for (const bool sweep : {false, true}) {
        if (sweep) blocks_.erase(std::remove_if(blocks_.begin(), blocks_.end(), [](const Block& each) { return each.uses == 0; }), blocks_.end());
        gaddr at = all;
        auto next = blocks_.begin();
        while (next != blocks_.end() && next->at - at < size) at = next->at + next->size, ++next;
        if (next == blocks_.end() && at + size > all + store_.scenery_size) continue;
        std::memcpy(memory.pointer(at), memory.pointer(base), kClassSize);
        std::memcpy(memory.pointer(at + kClassSize), from.bytes.data(), from.bytes.size());
        memory.write<gaddr>(at + kClassShape, at + kClassSize);
        for (gaddr i = 0; i < 4; ++i) memory.write<float>(at + kClassBall + i * 4, from.ball[i]);
        blocks_.insert(next, {at, size, key, shell, 1});
        return at;
    }
    return 0;
}

void Track::dress(Made& made, bool solid) {
    const auto& memory = mod_.memory();
    const SceneryKey key = scenery_of(made.piece);
    if (!scenery_.shape(key)) return;
    const gaddr at = moby(made.slot);
    made.prop = mod_.prop_create(scenery_.prop(key));
    made.base = memory.read<gaddr>(at + kClassAt);
    memory.write<std::uint16_t>(at + kDrawFrom, 0);
    memory.write<gaddr>(at + kShape, 0);
    if (solid) made.hulls.resize(scenery_.shells(key).size());
    if (!made.hulls.empty()) made.hulls[0].slot = made.slot;
    put_at(made, made.home);
}

bool Track::harden(Made& made, std::size_t shell) {
    const auto& memory = mod_.memory();
    Hull& hull = made.hulls[shell];
    const SceneryKey key = scenery_of(made.piece);
    const gaddr block = take_block(key, shell, made.base);
    if (!block) return false;
    hull.block = block;
    float here[3];
    for (gaddr i = 0; i < 3; ++i) here[i] = memory.read<float>(moby(made.slot) + kPosition + i * 4);
    if (shell > 0) {
        openrac_spawn_from from{};
        from.oclass = piece_class(made.piece);
        from.level = piece_level(made.piece);
        from.yaw = yaw(made.piece.spot);
        std::copy(here, here + 3, from.position);
        std::copy(here, here + 3, from.centre);
        std::fill(from.extent, from.extent + 3, 8.0f);
        if ((hull.slot = mod_.moby_spawn_from(from)) < 0) {
            soften(made, shell);
            return false;
        }
        // It has the first one's variables, and so how that one moves.
        const gaddr at = moby(hull.slot);
        memory.write<gaddr>(at + kUpdate, 0);
        memory.write<gaddr>(at + kVars, made.vars);
        memory.write<std::uint16_t>(at + kMode, memory.read<std::uint16_t>(moby(made.slot) + kMode));
        memory.write<std::uint8_t>(at + kDrawn, 1);
        memory.write<std::uint16_t>(at + kDrawFrom, 0);
    }
    const gaddr at = moby(hull.slot);
    memory.write<gaddr>(at + kClassAt, block);
    memory.write<gaddr>(at + kShape, block + kClassSize);
    memory.write<float>(at + kScale, scenery_.shells(key)[shell].scale * made.piece.scale);
    if (const auto bounds = shared<void (*)(gaddr)>(mod_, Shared::UpdateBounds)) bounds(at);
    return true;
}

void Track::soften(Made& made, std::size_t shell) {
    const auto& memory = mod_.memory();
    Hull& hull = made.hulls[shell];
    if (!hull.block) return;
    for (Block& each : blocks_)
        if (each.at == hull.block) --each.uses;
    hull.block = 0;
    if (hull.slot < 0 || (shell == 0 && gone(made))) return;
    // The game looks at a moby once more after it is told to go.
    memory.write<gaddr>(moby(hull.slot) + kShape, 0);
    memory.write<gaddr>(moby(hull.slot) + kClassAt, made.base);
    if (shell == 0) return;
    mod_.moby_kill(hull.slot);
    hull.slot = -1;
}

float Track::away(const Made& made, const Shell& shell, const std::vector<Vec>& about) const {
    const float turn = yaw(made.piece.spot), c = std::cos(turn), s = std::sin(turn), k = made.piece.scale;
    const Vec middle = (shell.least + shell.most) * (0.5f * k), half = (shell.most - shell.least) * (0.5f * k);
    float best = 1.0e9f;
    for (std::size_t i = 0; i < about.size(); ++i) {
        const Vec d = about[i] - Vec{made.home[0], made.home[1], made.home[2]};
        const Vec out{std::max(0.0f, std::fabs(d.x * c + d.y * s - middle.x) - half.x), std::max(0.0f, std::fabs(d.y * c - d.x * s - middle.y) - half.y),
                      std::max(0.0f, std::fabs(d.z - middle.z) - half.z)};
        best = std::min(best, length(out) + (i > 0 ? kOthersLess : 0.0f));
    }
    const float* move = made.piece.move;
    return best - (made.piece.moving() ? length({move[0], move[1], move[2]}) : 0.0f);
}

void Track::tend(const std::vector<Vec>& about) {
    struct Near {
        float away;
        std::size_t made, shell;
    };
    std::vector<Near> near;
    for (std::size_t i = 0; i < made_.size(); ++i) {
        const Made& made = made_[i];
        if (made.hulls.empty()) continue;
        const std::vector<Shell>& shells = scenery_.shells(scenery_of(made.piece));
        for (std::size_t j = 0; j < shells.size(); ++j) near.push_back({away(made, shells[j], about), i, j});
    }
    std::sort(near.begin(), near.end(), [](const Near& a, const Near& b) { return a.away < b.away; });
    // The nearest have the room there is; those that lose theirs go first.
    std::vector<bool> stays(near.size());
    std::uint32_t filled = 0;
    int hulls = 0;
    for (std::size_t i = 0; i < near.size(); ++i) {
        const Made& made = made_[near[i].made];
        if (near[i].away > (made.hulls[near[i].shell].block ? kSolidUntil : kSolidFrom)) continue;
        filled += kClassSize + static_cast<std::uint32_t>(scenery_.shells(scenery_of(made.piece))[near[i].shell].bytes.size());
        stays[i] = filled <= store_.scenery_size && ++hulls <= kHullsMost;
    }
    for (std::size_t i = 0; i < near.size(); ++i)
        if (!stays[i]) soften(made_[near[i].made], near[i].shell);
    for (std::size_t i = 0; i < near.size(); ++i)
        if (Made& made = made_[near[i].made]; stays[i] && !made.hulls[near[i].shell].block && !harden(made, near[i].shell)) return;
}

void Track::show_prop(const Made& made, const float (&position)[3], float bright) const {
    const Shape* shape = made.prop >= 0 ? scenery_.shape(scenery_of(made.piece)) : nullptr;
    if (!shape) return;
    const float turn = yaw(made.piece.spot), c = std::cos(turn), s = std::sin(turn), k = made.piece.scale;
    const Vec& foot = shape->foot;
    const float matrix[16] = {c * k, s * k, 0, 0, -s * k, c * k, 0, 0, 0, 0, k, 0,
                              position[0] - (foot.x * c - foot.y * s) * k, position[1] - (foot.x * s + foot.y * c) * k, position[2] - foot.z * k, 1};
    const float tint[4] = {bright, bright, bright, 1};
    // An area has the light of its level in it.
    if (scenery_of(made.piece).sort == ScenerySort::Area) mod_.prop_pose_baked(made.prop, matrix, tint);
    else mod_.prop_pose(made.prop, matrix, tint, OPENRAC_PROP_OPAQUE);
}

// All that it is made of goes to a place.
void Track::each_moby(const Made& made, const float (&position)[3]) const {
    const auto bounds = shared<void (*)(gaddr)>(mod_, Shared::UpdateBounds);
    const auto place_one = [&](int slot) {
        for (gaddr i = 0; i < 3; ++i) mod_.memory().write<float>(moby(slot) + kPosition + i * 4, position[i]);
        if (bounds) bounds(moby(slot));
    };
    place_one(made.slot);
    for (std::size_t i = 1; i < made.hulls.size(); ++i)
        if (made.hulls[i].block) place_one(made.hulls[i].slot);
}

bool Track::fill(const Piece& round) {
    Piece tile = round;
    tile.kind = PieceKind::Floor;
    tile.spot.at[2] -= kRoundLower;
    if (!make(tile)) return false;
    mod_.memory().write<std::uint16_t>(moby(made_.back().slot) + kDrawFrom, 0);
    return true;
}

// OpenRAC has settings for a few mobys at once: the pieces have theirs here. `kept`: as they were.
gaddr Track::own_vars(gaddr at, std::size_t index, bool kept) const {
    const auto& memory = mod_.memory();
    const gaddr ours = move_vars(at, index, kept);
    if (!ours) return 0;
    memory.write<gaddr>(ours + kMoves, ours + kMotion);
    memory.write<std::uint16_t>(at + kMode, static_cast<std::uint16_t>((memory.read<std::uint16_t>(at + kMode) | kHasRecords) & ~kUnseen));
    return ours;
}

// What it keeps of itself goes to a place of the mod's: OpenRAC has room for that of so few that enemies need it.
gaddr Track::move_vars(gaddr at, std::size_t index, bool kept) const {
    const auto& memory = mod_.memory();
    const gaddr blocks = index < store_.rooms ? store_.pieces() : 0;
    if (!blocks) return 0;
    const gaddr ours = blocks + static_cast<gaddr>(index) * kVarsSize, theirs = memory.read<gaddr>(at + kVars);
    std::memset(memory.pointer(ours), 0, kVarsSize);
    if (theirs && kept) {
        std::memcpy(memory.pointer(ours), memory.pointer(theirs), kVarsSize);
        // The pointers in it are to itself.
        for (gaddr i = 0; i < kVarsSize; i += 4)
            if (const gaddr word = memory.read<gaddr>(ours + i); word >= theirs && word < theirs + kVarsSize)
                memory.write<gaddr>(ours + i, word - theirs + ours);
    }
    memory.write<gaddr>(at + kVars, ours);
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
            kill(made_[i]);
            made_.erase(made_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        if (made_[i].piece.moving()) carry(made_[i], ticks_);
        ++i;
    }
}

// To and fro, gently, and whoever stands on it along: the game moves them by what is recorded here.
void Track::carry(const Made& made, int ticks) const {
    const auto& memory = mod_.memory();
    const Piece& piece = made.piece;
    const float takes = std::max(1.0f, piece.takes * 60.0f), waits = piece.waits * 60.0f;
    const auto away = [&](int when) {
        float t = std::fmod(static_cast<float>(when), 2.0f * (takes + waits));
        if (t < waits) return 0.0f;
        if ((t -= waits) < takes) return 0.5f - 0.5f * std::cos(t / takes * 3.1415927f);
        if ((t -= takes) < waits) return 1.0f;
        return 0.5f + 0.5f * std::cos((t - waits) / takes * 3.1415927f);
    };
    const float now = away(ticks), before = away(ticks - 1);
    const gaddr at = moby(made.slot), step = mod_.guest_block("step", 16);
    if (!step) return;
    float there[3];
    for (gaddr i = 0; i < 3; ++i) {
        there[i] = made.home[i] + piece.move[i] * now;
        memory.write<float>(at + kPosition + i * 4, there[i]);
        memory.write<float>(step + i * 4, piece.move[i] * (now - before));
    }
    memory.write<float>(step + 12, 0.0f);
    if (made.vars)
        if (const auto record = shared<void (*)(gaddr, gaddr, gaddr, gaddr)>(mod_, Shared::RecordMotion)) record(made.vars + kMotion, step, at + kRotation, at + kRotation);
    if (now == before) return;
    each_moby(made, there);
    show_prop(made, there, 1.0f);
    join(made);
}

void Track::put_back() {
    const auto& memory = mod_.memory();
    const auto take = mod_.function_at<void (*)(gaddr)>(kFallingReturn);
    const auto bounds = shared<void (*)(gaddr)>(mod_, Shared::UpdateBounds);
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
    if (const auto stop = shared<void (*)(int, gaddr)>(mod_, Shared::SoundsStop)) stop(0, moby(made.slot));
    const auto put_out = shared<void (*)(gaddr)>(mod_, Shared::ParticleFree);
    for (gaddr i = 0; i < kFlameCount; ++i) {
        const gaddr flame = memory.read<gaddr>(made.vars + kFlames + i * 4);
        if (flame && put_out) put_out(flame);
        memory.write<gaddr>(made.vars + kFlames + i * 4, 0);
    }
}

void Track::remove() {
    for (std::vector<Made>* each : {&made_, &hand_})
        for (Made& made : *each) kill(made);
    clear();
}

}  // namespace annihilation
