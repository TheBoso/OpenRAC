// The canyon while a course is built in it: everything on the course stands there as the builder has it,
// nobody moves, and the hero is out of the way until the player tries what there is.
#include <algorithm>

#include "arena.hpp"
#include "arena_memory.hpp"
#include "catalogue.hpp"

namespace annihilation {
namespace {

using namespace level7;

constexpr gaddr kHealth = 0x001A7430, kMostHealth = 0x00142668;  // the hero's, and hero_max_health
constexpr int kStartClass = 0x1ACF;                              // the arena's floor button, for the start

// Somebody on the course, as they stand there while it is built.
Piece figure(const Placed& placed) {
    Piece piece;
    piece.kind = PieceKind::Object;
    piece.spot = placed.spot;
    piece.oclass = placed.group.oclass;
    piece.level = Bosses::home(placed.group.oclass, placed.group.level);
    piece.scale = placed.group.scale * Bosses::size(placed.group.oclass);
    piece.look = placed.group.look;
    return piece;
}

Piece shape_of(const Thing& thing) {
    switch (thing.what) {
        case Thing::What::Piece: return thing.piece;
        case Thing::What::Placed: return figure(thing.placed);
        case Thing::What::Start: {
            Piece button;
            button.kind = PieceKind::Object;
            button.spot = thing.mark;
            button.oclass = kStartClass;
            button.level = kArenaLevel;
            return button;
        }
        default: return mark_of(thing.mark, thing.what == Thing::What::Finish);
    }
}

}  // namespace

std::string Arena::start_building(const Challenge& challenge, Builder& builder) {
    if (busy()) return "A challenge is on already.";
    builder_ = &builder;
    built_ = builder.changes() - 1;
    brought_.clear();
    refused_.clear();
    std::string wrong = start(challenge);
    if (!wrong.empty()) builder_ = nullptr;
    return wrong;
}

// Its class, read in the first time it is wanted. False when there is no room for it.
bool Arena::bring(const Piece& piece) {
    if (piece_class(piece) == 0) return false;
    const Wanted wanted{piece_class(piece), piece_level(piece), piece.look};
    const auto has = [&wanted](const std::vector<Wanted>& list) { return std::find(list.begin(), list.end(), wanted) != list.end(); };
    if (has(brought_)) return true;
    if (has(refused_)) return false;
    if (mod_.moby_prepare_from(wanted.oclass, wanted.level, wanted.look, look_level(wanted.look, wanted.level))) {
        brought_.push_back(wanted);
        return true;
    }
    refused_.push_back(wanted);
    builder_->say(piece_name(piece) + " cannot come here, or there is no room for another kind.");
    return false;
}

void Arena::run_building() {
    const int state = state_of(course_controller());
    if (state != kCourseFading && state != kCourseRunning) return finish("Building was stopped.", false, true);
    float cursor[3];
    Track::place(builder_->cursor(), cursor);
    put_away(cursor);
    if (!workshop_.tick(*builder_)) {
        leave_canyon(kFadeOut, kLost);
        return finish("This OpenRAC cannot show a course being built: it needs an update.", false, false);
    }
    if (run_.starting) return go_and_try();
    if (built_ != builder_->changes()) {
        built_ = builder_->changes();
        shown_.clear();
        std::vector<Piece> all;
        for (const Which& which : builder_->all()) {
            Piece piece = shape_of(builder_->at(which));
            if (!bring(piece)) continue;
            shown_.push_back(which);
            all.push_back(std::move(piece));
        }
        track_.show(all);
    }
    // What a press is about stands out; what is in hand is seen where it would go.
    const bool lifts = builder_->lifts();
    const auto at = std::find(shown_.begin(), shown_.end(), builder_->under());
    track_.point_at(at == shown_.end() ? -1 : static_cast<int>(at - shown_.begin()));
    const Piece hand = shape_of(builder_->hand());
    track_.show_hand(!lifts && bring(hand) ? &hand : nullptr);
}

void Arena::try_course(const Challenge& challenge, bool from_cursor) {
    if (!building() || run_.starting) return;
    challenge_ = challenge;
    challenge_.rules = rules_in_force(challenge.rules);
    run_.from.reset();
    if (from_cursor) {
        run_.from = builder_->cursor();
        run_.from->at[2] += 0.5f;
        run_.from->turn = 0;
    }
    gather(challenge_);
    prepared_ = 0;
    run_.starting = true;
}

// Once what everybody holds and fires is here as well, they wake and the hero is among them.
void Arena::go_and_try() {
    if (prepared_ < classes_.size()) {
        const auto [oclass, level, look] = classes_[prepared_++];
        if (mod_.moby_prepare_from(oclass, level, look, look_level(look, level))) return;
        builder_->say(class_name(oclass) + " cannot come here, or there is no room for it: take it out.");
        run_.starting = false;
        return;
    }
    const std::optional<Spot> from = run_.from;
    run_ = {};
    run_.on = run_.trying = true;
    run_.from = from;
    workshop_.end();
    track_.remove();
    if (!track_.build(*challenge_.course)) return stop_trying("The level has no room for all of this course: take some of it out.");
    place_fighters();
    blows_.spare_hero(false);
    if (!enter_body()) return stop_trying("This game has only Ratchet to play as.");
    stand_at(last_spot());
}

// Back to building, where the cursor was.
void Arena::stop_trying(std::string note) {
    if (!builder_ || !run_.trying) return;
    const auto& memory = mod_.memory();
    leave_body();
    remove_fighters();
    track_.remove();
    memory.write<float>(kFade, 0.0f);
    memory.write<std::int32_t>(kHealth, memory.read<std::int32_t>(kMostHealth));
    release_weapon();
    run_ = {};
    run_.on = true;
    built_ = builder_->changes() - 1;
    workshop_.begin(*builder_);
    if (!note.empty()) builder_->say(std::move(note));
}

void Arena::stop_building() {
    if (!building()) return;
    leave_canyon(kFadeOut, kLost);
    finish("", false, false);
}

}  // namespace annihilation
