// The canyon while a course is built in it: everything on the course stands there as the builder has it,
// nobody moves, and the hero is out of the way until the player tries what there is.
#include <algorithm>

#include "arena.hpp"
#include "arena_memory.hpp"
#include "catalogue.hpp"
#include "studio.hpp"

namespace annihilation {
namespace {

using namespace level7;

constexpr gaddr kHealth = 0x001A7430, kMostHealth = 0x00142668;  // the hero's, and hero_max_health
constexpr float kInBall = 0.6f, kInLimbs = 0.2f;  // how much of the ball the game has round it: one that moves has room there for its limbs
constexpr float kOffGround = 2;
constexpr int kEmptied = 6;                                      // ticks after which the game has made room of what was taken away
constexpr int kStartClass = 0x1ACF;                              // the arena's floor button, for the start

// Somebody on the course, as they stand there while it is built.
Piece figure(const Placed& placed) {
    Piece piece;
    piece.kind = PieceKind::Object;
    piece.spot = placed.spot;
    piece.oclass = placed.group.oclass;
    piece.level = Bosses::home(placed.group.oclass, placed.group.level);
    piece.scale = placed.group.scale;
    // As it hangs there to let its crew down.
    if (Bosses::lands_crew(placed.group.oclass)) piece.spot.at[2] += Bosses::hangs(placed.group.scale);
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
        default: return mark_of(thing.spot(), thing.what != Thing::What::Checkpoint && thing.what != Thing::What::Stop);
    }
}

}  // namespace

std::string Arena::start_building(const Challenge& challenge, Builder& builder) {
    if (busy()) return "A challenge is on already.";
    builder_ = &builder;
    built_ = builder.changes() - 1;
    brought_.clear();
    refused_.clear();
    unshown_ = -1;
    std::string wrong = start(challenge);
    if (!wrong.empty()) builder_ = nullptr;
    return wrong;
}

// Its class, read in the first time it is wanted. False when there is no room for it.
bool Arena::bring(const Piece& piece) {
    if (piece_class(piece) == 0) return false;
    if (piece.kind == PieceKind::Scenery && !scenery_.shape(scenery_of(piece))) {
        builder_->say(piece_name(piece) + " of " + level_name(piece.level) + " is not among this player's levels: it is left out.");
        return false;
    }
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

// The course was given another place: it is taken there, and all that is on it with it. False until it is there.
bool Arena::go_to_planet() {
    const int planet = builder_->course().planet;
    if (planet == unshown_) return true;
    if (!shown_.empty()) {
        // What is on the course is made again there.
        track_.remove();
        shown_.clear();
        built_ = builder_->changes() - 1;
    }
    if (!world_.prepare(planet)) {
        builder_->say("Bringing " + std::string(place_name(planet)) + " here: " + std::to_string(world_.ready()) + "%");
        return false;
    }
    world_.leave();
    unshown_ = -1;
    if (!world_.enter()) {
        unshown_ = planet;
        builder_->say(world_.problem());
    }
    else if (planet == 0) builder_->say("Back in the canyon");
    else {
        const std::size_t there = builder_->course().placed.size();
        builder_->say("This is " + std::string(place_name(planet)) + (there == 0 ? ". Nobody to fight stands around here." : ", with " + std::to_string(there) + (there == 1 ? " enemy" : " enemies") + " to change, move or remove."));
    }
    built_ = builder_->changes() - 1;
    builder_->go(builder_->course().start);
    workshop_.start_over(*builder_, world_.ground());
    return true;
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
    world_.tick();
    if (builder_->course().planet != world_.planet() && !go_to_planet()) return;
    if (emptying_ > 0) {
        --emptying_;
        return;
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
        if (!track_.show(all)) builder_->say("There is no room here to show all of it at once. What is missing in the picture is still on the course.");
    }
    // What a press of the pad is about stands out; what is in hand is seen where it would go.
    const auto at = workshop_.desk() ? shown_.end() : std::find(shown_.begin(), shown_.end(), builder_->under());
    track_.point_at(at == shown_.end() ? -1 : static_cast<int>(at - shown_.begin()));
    const Piece hand = shape_of(builder_->hand());
    track_.show_hand(workshop_.shows_hand(*builder_) && bring(hand) ? &hand : nullptr);
}

std::vector<Solid> Arena::solids() const {
    std::vector<Solid> list;
    if (!building()) return list;
    if (const Shape* ground = world_.ground()) list.push_back({{}, {}, ground, {}, 1});
    float origin[3];
    Track::place({}, origin);
    const bool current = built_ == builder_->changes();
    for (const Which& which : builder_->all()) {
        const Thing thing = builder_->at(which);
        Solid solid{which, box_of(thing)};
        if (thing.what == Thing::What::Piece && thing.piece.kind == PieceKind::Scenery) {
            if (const Shape* shape = scenery_.shape(scenery_of(thing.piece))) solid = solid_of(which, thing.piece, *shape);
            list.push_back(solid);
            continue;
        }
        const bool shaped = thing.what != Thing::What::Piece || thing.piece.kind == PieceKind::Object || thing.piece.kind == PieceKind::Barricade;
        const auto at = shaped && current ? std::find(shown_.begin(), shown_.end(), which) : shown_.end();
        const bool placed = thing.what == Thing::What::Placed, boss = placed && class_kind(thing.placed.group.oclass) == std::string("Boss"), fighter = placed && !boss;
        float middle[3]{}, radius = 0;
        if (at != shown_.end() && track_.ball(static_cast<int>(at - shown_.begin()), middle, radius)) {
            // A block in the ball the game has round it, from where it stands unless it is high over that.
            const float reach = std::max(0.4f, radius * (fighter ? kInLimbs : kInBall)), top = middle[2] - origin[2] + reach, ground = thing.spot().at[2];
            const float foot = top - 2 * reach < ground + kOffGround ? ground : top - 2 * reach;
            solid.box.half = {reach, reach, std::max(0.3f, (top - foot) / 2)};
            solid.box.middle = {middle[0] - origin[0], middle[1] - origin[1], (top + foot) / 2};
        }
        list.push_back(solid);
    }
    return list;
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
    // All that is shown goes first: what is played has no room beside it.
    if (!shown_.empty()) {
        track_.remove();
        shown_.clear();
        emptying_ = kEmptied;
        return;
    }
    const std::optional<Spot> from = run_.from;
    run_ = {};
    run_.on = run_.trying = true;
    run_.from = from;
    workshop_.end();
    track_.remove();
    if (!track_.build(*challenge_.course)) return stop_trying("The level has no room for all of this course: take some of it out.");
    begin_orders();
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
    memory.write<float>(here(mod_, kFade), 0.0f);
    memory.write<std::int32_t>(kHealth, memory.read<std::int32_t>(kMostHealth));
    release_weapon();
    run_ = {};
    run_.on = true;
    built_ = builder_->changes() - 1;
    emptying_ = kEmptied;
    workshop_.begin(*builder_, true);
    if (!note.empty()) builder_->say(std::move(note));
}

void Arena::stop_building() {
    if (!building()) return;
    leave_canyon(kFadeOut, kLost);
    finish("", false, false);
}

}  // namespace annihilation
