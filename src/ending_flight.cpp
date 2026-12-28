#include "ff6/ending_flight.hpp"
#include "rom-materials/ending_flight_add_arithmetic.macros.inc"
#include "rom-materials/ending_credit_word_speed.macros.inc"
#include "rom-materials/ending_flight_cloud_scale_mask.macros.inc"
#include "rom-materials/ending_flight_sea_scroll_mask.macros.inc"
#include "rom-materials/ending_flight_land_scroll_mask.macros.inc"
#include "rom-materials/ending_flight_airship_scroll_mask.macros.inc"
#include "rom-materials/ending_flight_jet_tiles_mask.macros.inc"
#include "rom-materials/ending_flight_cloud_tiles_mask.macros.inc"
#include "rom-materials/ending_flight_actor_priorities.macros.inc"
#include "rom-materials/ending_flight_text_palette_banks.macros.inc"
#include "rom-materials/ending_flight_white_palette_bank.macros.inc"
#include "rom-materials/ending_flight_jet_palette_banks.macros.inc"
#include "rom-materials/ending_flight_white_fade_period.macros.inc"
#include "rom-materials/ending_flight_exit_fade_wait.macros.inc"
#include "rom-materials/ending_flight_splash_bound.macros.inc"
#include "rom-materials/ending_flight_splash_period_mask.macros.inc"
#include "rom-materials/ending_flight_sea_sky_origin.macros.inc"
#include "rom-materials/ending_flight_land_sky_origin.macros.inc"
#include "rom-materials/ending_flight_sky_period_mask.macros.inc"
#include "rom-materials/ending_flight_jet_period_mask.macros.inc"
#include "rom-materials/ending_flight_secondary_view.macros.inc"
#include "rom-materials/ending_flight_projection_origins.macros.inc"
#include "rom-materials/ending_flight_projection_boundary.macros.inc"
#include "rom-materials/ending_flight_initial_objects.macros.inc"
#include "rom-materials/ending_flight_spawn_bytes.macros.inc"
#include "rom-materials/ending_flight_spawn_words.macros.inc"
#include "rom-materials/ending_flight_spawn_deadlines.macros.inc"
#include "rom-materials/ending_flight_animated_tiles.macros.inc"
#include "rom-materials/ending_flight_animation_cells.macros.inc"
#include "rom-materials/ending_flight_angles.macros.inc"
#include "rom-materials/ending_flight_above_view.macros.inc"
#include "rom-materials/ending_flight_jet_view.macros.inc"
#include "rom-materials/ending_credit_horizon.macros.inc"
#include <algorithm>
#include <cstdlib>
#include "rom-materials/ending_credit_word_duration.macros.inc"
#include "rom-materials/ending_credit_word_deadlines.macros.inc"
#include "rom-materials/ending_credit_word_offset.macros.inc"
#include <set>

namespace ff6 {
namespace {
using Kind = EndingFlightScene;
using ObjectId = EndingFlightObject;
// Original palette addresses identify banks; origin/stride are format metadata.
constexpr unsigned text_palette_first = (FF6_ROM_VALUE_ENDING_FLIGHT_TEXT_PALETTE_BANKS_0 - 0x3149U) / 32U;
constexpr unsigned text_palette_second = (FF6_ROM_VALUE_ENDING_FLIGHT_TEXT_PALETTE_BANKS_1 - 0x3149U) / 32U;
// Initialization, loading and both fade directions must select the same pair.
static_assert([] {
    constexpr std::array<unsigned, 10> banks{
#include "rom-materials/ending_flight_text_palette_banks.inc"
    };
    for (unsigned i = 2; i < banks.size(); ++i)
        if (banks[i] != banks[i % 2]) return false;
    return true;
}());
// Default scenery priority is shared by four source task creators.
static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_DEFAULT_PRIORITIES_0 ==
              FF6_ROM_VALUE_ENDING_FLIGHT_DEFAULT_PRIORITIES_1);
static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_DEFAULT_PRIORITIES_0 ==
              FF6_ROM_VALUE_ENDING_FLIGHT_DEFAULT_PRIORITIES_2);
static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_DEFAULT_PRIORITIES_0 ==
              FF6_ROM_VALUE_ENDING_FLIGHT_DEFAULT_PRIORITIES_3);
// Coalesced text/jet palette periods must agree across all original callers.
static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_0 ==
              FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_9);
static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_0 ==
              FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_10);
static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_0 ==
              FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_11);
static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_0 ==
              FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_12);
static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_0 ==
              FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_1);
static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_0 ==
              FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_2);
static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_0 ==
              FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_3);
static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_0 ==
              FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_4);
static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_0 ==
              FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_5);
static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_0 ==
              FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_6);
static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_0 ==
              FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_7);
static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_0 ==
              FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_8);
unsigned index(ObjectId id) { return static_cast<unsigned>(id); }
void require(bool value, const char* why) { if (!value) throw std::invalid_argument(why); }
std::int16_t coordinate(int value) {
    const unsigned bits = static_cast<unsigned>(value) & 8191U;
    return static_cast<std::int16_t>(bits < 4096 ? int(bits) : int(bits) - 8192);
}
std::int16_t signed_word(unsigned value) {
    const auto word = value & 65535U;
    return static_cast<std::int16_t>(word < 32768 ? int(word) : int(word) - 65536);
}
// Assemble signed coordinates from generated data bytes without packed reads.
constexpr int camera_coordinate(int low, int high) {
    return low + (high < 128 ? high : high - 256) * 256;
}
Rgb555 gray(unsigned value) { return static_cast<Rgb555>(value * 1057); }
// C3/DDD2 builds two equal sampling rows per depth. Division uses the unsigned
// magnitude before restoring the sine's sign, including the zero-depth case.
std::int16_t coefficient(int sine, unsigned divisor) {
    unsigned quotient = divisor ? unsigned(std::abs(sine)) / 2 / divisor : 65535;
    return signed_word(sine < 0 ? 65536U - quotient : quotient);
}
} // namespace

// Resolve credit motion once, independently of the rendering width. C3/1173
// assigns the first free position. When a word reuses a fade-to-black
// position, C3/DC14 replaces only the whole pixels, leaving the other half
// of the two-update rise. Only that phase matters, not the original pointer.
void EndingFlight::prepare_credit_pages() {
    // Words, palette changes and spray compete for the same foreground
    // positions. Only positions 9..15 can delay spray ahead of the ship.
    const auto reserve = [&](unsigned position, unsigned begin, unsigned duration) {
        if (assets_.kind == Kind::sea_airship && position >= 9 && position < 16)
            reservations_.push_back({position, begin, begin + duration});
    };
    using Positions = std::set<unsigned>;
    Positions previous, half_step;
    unsigned previous_end = 0;
    for (auto& page : assets_.pages) {
        if (page.words.empty()) continue;
        if (page.start != previous_end) previous.clear();
        const auto take = [&](Positions& occupied, unsigned time) {
            // The camera occupies the first position and its motion the
            // first position of priority one. The boat adds its stern there.
            unsigned i = 1;
            while (occupied.contains(i) || (time < 16 && i == 1) ||
                   (!assets_.camera.empty() && i == 8) ||
                   (assets_.kind == Kind::boat && time >= FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_DEADLINES_2 && i == 9)) ++i;
            occupied.insert(i);
            return i;
        };
        Positions occupied = previous, current;
        for (auto& word : page.words) {
            const auto position = take(occupied, page.start);
            word.half_step = half_step.contains(position);
            // Priority two starts at 16. Once both foreground groups
            // fill, the remaining words run after the page creator, so
            // their first movement and palette request are immediate.
            word.first_pass = position >= 16;
            reserve(position, page.start, FF6_ROM_VALUE_ENDING_CREDIT_WORD_DURATION_0 + 1U);
            current.insert(position);
        }
        // The previous page retires in draw order. A fade assigned before
        // the first word has already missed its turn this update (C3/11B0).
        const auto entry = page.start + (page.words.back().first_pass ? 0U : 1U);
        const auto first = *current.begin();
        for (unsigned i : previous) if (i < first) occupied.erase(i);
        Positions fading = current;
        for (unsigned p = 0; p < 2; ++p) {
            const auto in = take(occupied, entry);
            page.fade_in[p] = entry + (in < first);
            // C3/0FF6 updates once, then every four visits for 31 steps.
            reserve(in, entry, 1 + 30 * FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_0 + (in < first));
            half_step.erase(in);
        }
        for (unsigned p = 0; p < 2; ++p) {
            const auto out = take(fading, page.start + FF6_ROM_VALUE_ENDING_CREDIT_WORD_DEADLINES_1 + 1U);
            page.fade_out[p] = page.start + FF6_ROM_VALUE_ENDING_CREDIT_WORD_DEADLINES_1 + 1U + (out < first);
            reserve(out, page.start + FF6_ROM_VALUE_ENDING_CREDIT_WORD_DEADLINES_1 + 1U, 1 + 30 * FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_0 + (out < first));
            half_step.insert(out);
        }
        previous = std::move(current);
        previous_end = page.start + FF6_ROM_VALUE_ENDING_CREDIT_WORD_DURATION_0;
    }
}
void EndingFlight::Palette::to(const CutscenePalette& next, std::uint8_t period) {
    target = next; fade = CutscenePaletteFade{period};
}
unsigned EndingFlight::last_full_brightness() const {
    constexpr std::array<unsigned, 10> frames{
#include "rom-materials/ending_flight_durations.inc"
};
    // C3/C917 and C3/D096 go directly to FADE_OUT. The others first
    // visit FADE_ENDING (C3/C8A6). The fade itself starts at 15 (C3/D205).
    const bool direct = assets_.kind == Kind::boat || assets_.kind == Kind::jet;
    return frames[static_cast<unsigned>(assets_.kind)] + (direct ? 1U : 2U);
}
bool EndingFlight::complete() const { return updates_ >= last_full_brightness() + FF6_ROM_VALUE_ENDING_FLIGHT_EXIT_FADE_WAIT_0; }
EndingFlight::EndingFlight(EndingFlightAssets assets) : assets_(std::move(assets)) {
    const auto kind = assets_.kind;
    require(static_cast<unsigned>(kind) <= static_cast<unsigned>(Kind::jet), "Invalid flight scene");
    require(assets_.terrain.cells.size() == 128 * 128 && assets_.terrain.lines.size() == 224,
            "Flight terrain is incomplete");
    prepare_credit_pages();
    for (const auto& stream : assets_.animations) {
        for (const auto& frame : stream.frames)
            require(frame.resource < stream.groups.size(), "Invalid flight image identity");
        if (!stream.frames.empty()) require(stream.frames.back().duration >= 254, "Unterminated flight image stream");
    }
    for (unsigned p = 0; p < 8; ++p) {
        background_[p].colors = background_[p].target = assets_.colors[p];
        objects_[p].colors = objects_[p].target = p == text_palette_first || p == text_palette_second ? CutscenePalette{} : assets_.object_colors[p];
        background_[p].fade.finished = objects_[p].fade.finished = true;
    }
    for (const auto& step : assets_.camera)
        camera_timing_.push_back({camera_timing_.size(), step.duration});
    if (!camera_timing_.empty()) camera_cursor_.wait = camera_timing_.front().duration;
    switch (kind) {
    case Kind::clouds: slope_ = FF6_ROM_VALUE_ENDING_FLIGHT_PLANES_0; depth_ = FF6_ROM_VALUE_ENDING_FLIGHT_PLANES_1; break;
    case Kind::spiral:
        static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_PLANES_2 == FF6_ROM_VALUE_ENDING_FLIGHT_PLANES_3);
        slope_ = depth_ = FF6_ROM_VALUE_ENDING_FLIGHT_PLANES_2; break;
    case Kind::above_clouds:
        slope_ = FF6_ROM_VALUE_ENDING_FLIGHT_PLANES_4; depth_ = FF6_ROM_VALUE_ENDING_FLIGHT_PLANES_5;
        camera_ = {
            camera_coordinate(FF6_ROM_VALUE_ENDING_FLIGHT_ABOVE_VIEW_0, FF6_ROM_VALUE_ENDING_FLIGHT_ABOVE_VIEW_1),
            camera_coordinate(FF6_ROM_VALUE_ENDING_FLIGHT_ABOVE_VIEW_2, FF6_ROM_VALUE_ENDING_FLIGHT_ABOVE_VIEW_3),
            camera_coordinate(FF6_ROM_VALUE_ENDING_FLIGHT_ABOVE_VIEW_4, FF6_ROM_VALUE_ENDING_FLIGHT_ABOVE_VIEW_5),
            camera_coordinate(FF6_ROM_VALUE_ENDING_FLIGHT_ABOVE_VIEW_6, FF6_ROM_VALUE_ENDING_FLIGHT_ABOVE_VIEW_7)};
        break;
    case Kind::boat: depth_ = FF6_ROM_VALUE_ENDING_FLIGHT_PLANES_6; break;
    case Kind::sea_airship:
        slope_ = FF6_ROM_VALUE_ENDING_FLIGHT_PLANES_7; depth_ = FF6_ROM_VALUE_ENDING_FLIGHT_PLANES_8;
        rotation_ = FF6_ROM_VALUE_ENDING_FLIGHT_ANGLES_0; break;
    case Kind::land_birds:
        slope_ = FF6_ROM_VALUE_ENDING_FLIGHT_PLANES_9; depth_ = FF6_ROM_VALUE_ENDING_FLIGHT_PLANES_10;
        rotation_ = FF6_ROM_VALUE_ENDING_FLIGHT_ANGLES_1; break;
    case Kind::landscape: depth_ = FF6_ROM_VALUE_ENDING_FLIGHT_PLANES_11; break;
    case Kind::big_airship:
        static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_PLANES_12 == FF6_ROM_VALUE_ENDING_FLIGHT_PLANES_14);
        slope_ = FF6_ROM_VALUE_ENDING_FLIGHT_PLANES_13; break;
    case Kind::jet:
        camera_ = {
            camera_coordinate(FF6_ROM_VALUE_ENDING_FLIGHT_JET_VIEW_0, FF6_ROM_VALUE_ENDING_FLIGHT_JET_VIEW_1),
            camera_coordinate(FF6_ROM_VALUE_ENDING_FLIGHT_JET_VIEW_2, FF6_ROM_VALUE_ENDING_FLIGHT_JET_VIEW_3),
            camera_coordinate(FF6_ROM_VALUE_ENDING_FLIGHT_JET_VIEW_4, FF6_ROM_VALUE_ENDING_FLIGHT_JET_VIEW_5),
            camera_coordinate(FF6_ROM_VALUE_ENDING_FLIGHT_JET_VIEW_6, FF6_ROM_VALUE_ENDING_FLIGHT_JET_VIEW_7)};
        break;
    default: break;
    }
    picture_camera_ = camera_;
    if (kind == Kind::boat || kind == Kind::sea_airship || kind == Kind::land_birds) {
        for (unsigned i = 0; i < 6; ++i) {
            spawn(static_cast<ObjectId>(index(ObjectId::bird0) + i), 0, int(assets_.birds[i].y), Motion::oscillate);
            actors_.back().base = int(assets_.birds[i].x) * 256;
            actors_.back().scroll = kind == Kind::boat;
            // C3/CB70's unusual initial-phase read is deterministic here: the
            // six priority-two birds occupy slots $20..$2A in all three callers.
            // Extract those six data values during the user's build. Playback
            // consumes phase angles without reading or executing original code.
            constexpr std::array<unsigned, 6> initial_phase{
#include "rom-materials/ending_bird_initial_phases.inc"
};
            actors_.back().phase = initial_phase[i];
        }
    }
    // C3/C802 and C3/C94E set the whole pixels of reused credit tasks.
    // The hull and boat retain a fractional start, the shadow starts
    // on a whole pixel. Express the phases in whole movement steps so
    // both presentations round alike, including before the entry cue.
    auto crossing = [&](ObjectId image, int x, int y, int vx, int vy, unsigned start, unsigned life, unsigned priority) {
        spawn(image, x, y, Motion::crossing, vx, vy, life, priority);
        auto& actor = actors_.back();
        actor.start = start;
        if (image != ObjectId::tiny_shadow) {
            actor.x -= 3 * actor.vx;
            actor.y -= actor.vy;
        }
    };
    if (kind == Kind::distant_airship) {
        crossing(ObjectId::tiny_airship, FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_BYTES_0, FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_BYTES_1,
                 signed_word(FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_WORDS_0), signed_word(FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_WORDS_1),
                 FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_DEADLINES_0, FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_WORDS_2, FF6_ROM_VALUE_ENDING_FLIGHT_ACTOR_PRIORITIES_0);
        crossing(ObjectId::tiny_shadow, FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_BYTES_2, FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_BYTES_3,
                 signed_word(FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_WORDS_0), signed_word(FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_WORDS_1),
                 FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_DEADLINES_0, FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_WORDS_2, FF6_ROM_VALUE_ENDING_FLIGHT_ACTOR_PRIORITIES_1);
    }
    if (kind == Kind::boat) {
        crossing(ObjectId::boat_left, FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_BYTES_4, FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_BYTES_5,
                 signed_word(FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_WORDS_3), 0, FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_DEADLINES_2, 0, FF6_ROM_VALUE_ENDING_FLIGHT_ACTOR_PRIORITIES_2);
        crossing(ObjectId::boat_right, FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_BYTES_6, FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_BYTES_7,
                 signed_word(FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_WORDS_4), 0,
                 FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_WORDS_8 + FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_WORDS_5, 0, FF6_ROM_VALUE_ENDING_FLIGHT_ACTOR_PRIORITIES_3);
    }
    if (kind == Kind::sea_airship) {
        // The task's horizontal reset agrees with the scene initializer.
        static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_INITIAL_OBJECTS_0 == FF6_ROM_VALUE_ENDING_FLIGHT_INITIAL_OBJECTS_1);
        spawn(ObjectId::left_airship, FF6_ROM_VALUE_ENDING_FLIGHT_INITIAL_OBJECTS_0,
              2 * FF6_ROM_VALUE_ENDING_FLIGHT_INITIAL_OBJECTS_2, Motion::splash_bob);
        actors_.back().base = FF6_ROM_VALUE_ENDING_FLIGHT_INITIAL_OBJECTS_2 * 256;
        spawn(ObjectId::shadow, FF6_ROM_VALUE_ENDING_FLIGHT_INITIAL_OBJECTS_3, FF6_ROM_VALUE_ENDING_FLIGHT_INITIAL_OBJECTS_4, Motion::linear, 0, 0, 0, FF6_ROM_VALUE_ENDING_FLIGHT_ACTOR_PRIORITIES_2);
    }
    if (kind == Kind::land_birds) spawn(ObjectId::right_airship, FF6_ROM_VALUE_ENDING_FLIGHT_INITIAL_OBJECTS_5, FF6_ROM_VALUE_ENDING_FLIGHT_INITIAL_OBJECTS_6, Motion::bob);
    if (kind == Kind::big_airship) {
        spawn(ObjectId::propeller_left, FF6_ROM_VALUE_ENDING_FLIGHT_INITIAL_OBJECTS_7, FF6_ROM_VALUE_ENDING_FLIGHT_INITIAL_OBJECTS_8, Motion::bob);
        spawn(ObjectId::propeller_right, FF6_ROM_VALUE_ENDING_FLIGHT_INITIAL_OBJECTS_9, FF6_ROM_VALUE_ENDING_FLIGHT_INITIAL_OBJECTS_10, Motion::bob);
        spawn(ObjectId::propeller_left, FF6_ROM_VALUE_ENDING_FLIGHT_INITIAL_OBJECTS_11, FF6_ROM_VALUE_ENDING_FLIGHT_INITIAL_OBJECTS_12, Motion::bob);
        spawn(ObjectId::propeller_right, FF6_ROM_VALUE_ENDING_FLIGHT_INITIAL_OBJECTS_13, FF6_ROM_VALUE_ENDING_FLIGHT_INITIAL_OBJECTS_14, Motion::bob);
        spawn(ObjectId::big_airship, FF6_ROM_VALUE_ENDING_FLIGHT_INITIAL_OBJECTS_15, FF6_ROM_VALUE_ENDING_FLIGHT_INITIAL_OBJECTS_16, Motion::bob);
    }
}
void EndingFlight::spawn(ObjectId animation, int x, int y, Motion motion,
                          int vx, int vy, unsigned life, unsigned priority) {
    const auto& stream = assets_.animations[index(animation)];
    require(!stream.frames.empty(), "Flight actor has no animation");
    Object object{}; object.animation = animation; object.motion = motion;
    object.cursor = {0, stream.frames[0].duration};
    object.x = x * 256; object.y = y * 256;
    object.base = y * 256; object.vx = vx; object.vy = vy; object.life = life; object.priority = priority;
    actors_.push_back(object);
}
void EndingFlight::emit_spray() {
    // C3/CC38, C3/118B. The scroll owns the first priority-one position.
    // If all seven others are busy, a splash runs behind the airship on
    // this pass. Earlier positions move on the next pass instead.
    std::erase_if(actors_, [](const Object& actor) {
        return actor.animation == ObjectId::splash && actor.age > actor.life;
    });
    unsigned order = 9;
    for (; order < 16; ++order) {
        if (std::any_of(reservations_.begin(), reservations_.end(), [&](auto r) {
            return r.position == order && updates_ >= r.begin && updates_ < r.end;
        })) continue;
        if (std::none_of(actors_.begin(), actors_.end(), [&](const Object& a) {
            return a.spray_order == order;
        })) break;
    }
    const bool behind = order == 16;
    spawn(ObjectId::splash, FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_BYTES_16, FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_BYTES_17, Motion::linear,
          FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_WORDS_6, signed_word(FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_WORDS_7), FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_BYTES_18,
          behind ? FF6_ROM_VALUE_ENDING_FLIGHT_ACTOR_PRIORITIES_1 : FF6_ROM_VALUE_ENDING_FLIGHT_ACTOR_PRIORITIES_0);
    actors_.back().spray_order = order;
    if (behind) advance_object(actors_.back());
    // Keep live spray in first-free order, preserving emission order on ties.
    auto last = actors_.end() - 1;
    auto before = std::find_if(actors_.begin(), last, [&](const Object& a) {
        return a.spray_order > order;
    });
    std::rotate(before, last, actors_.end());
}
void EndingFlight::advance_camera() {
    if (!assets_.camera.empty()) {
        // Mode7ScrollTask (C3/D24F) shares UpdateAnimData with sprites:
        // a zero counter selects the next step on this same visit.
        advance_cutscene_animation(camera_cursor_, camera_timing_);
        const auto& motion = assets_.camera[camera_cursor_.frame];
        camera_.center_x = coordinate(camera_.center_x + motion.x);
        camera_.center_y = coordinate(camera_.center_y + motion.y);
        camera_.scroll_x = coordinate(camera_.scroll_x + motion.x);
        camera_.scroll_y = coordinate(camera_.scroll_y + motion.y);
        rotation_ = static_cast<std::uint8_t>(int(rotation_) + motion.rotation);
        slope_ = static_cast<std::uint16_t>(int(slope_) + motion.slope);
        depth_ = static_cast<std::uint16_t>(int(depth_) + motion.depth);
    }
    if (assets_.kind == Kind::above_clouds) {
        camera_.center_x = coordinate(camera_.center_x - 1);
        camera_.scroll_x = coordinate(camera_.scroll_x - 1);
    }
    if (assets_.kind == Kind::big_airship && updates_ % (FF6_ROM_VALUE_ENDING_FLIGHT_AIRSHIP_SCROLL_MASK_0 + 1) == 0) {
        camera_.center_y = coordinate(camera_.center_y - 1);
        camera_.scroll_y = coordinate(camera_.scroll_y - 1);
    }
    if (assets_.kind == Kind::jet && updates_ % (FF6_ROM_VALUE_ENDING_FLIGHT_JET_PERIOD_MASK_0 + 1) == 0) {
        camera_.center_x = coordinate(camera_.center_x + 1);
        camera_.center_y = coordinate(camera_.center_y - 1);
    }
}
void EndingFlight::advance_object(Object& object) {
    if (updates_ < object.start) return;
    if (object.life && object.age >= object.life) {
        object.age = object.life + 1;
        return;
    }
    const int sine = assets_.sine[object.phase & 255U];
    switch (object.motion) {
    case Motion::bob: object.y = object.base + sine / 16; break;
    case Motion::splash_bob:
        // This owner calls the moving-animation helper after assigning the bob
        // center; SpeedY is added a second time. The other airship owner doesn't.
        object.y = 2 * object.base + sine / 16; break;
    case Motion::oscillate:
        object.x = static_cast<std::uint16_t>(2 * object.base + assets_.sine[(object.phase + 64) & 255U] / 16);
        break;
    case Motion::arc:
        // C3/CC81 takes over the retired spray's half-pixel Y velocity.
        // C3/CCB3 uses it as an offset, without a second movement step.
        object.x = 2 * assets_.sine[(object.phase + 64) & 255U];
        object.y = sine + 128;
        break;
    case Motion::flying: {
        // C3/CE33 tests the left edge throughout the last leg. Its
        // nominal count is never used to enter another movement phase.
        constexpr std::array<unsigned, 6> ends{
#include "rom-materials/ending_bird_deadlines.inc"
};
        constexpr std::array<int, 7> x{
#include "rom-materials/ending_bird_velocity_x.inc"
};
        constexpr std::array<int, 7> y{
#include "rom-materials/ending_bird_velocity_y.inc"
};
        const auto found = std::upper_bound(ends.begin(), ends.end(), object.age);
        const auto part = static_cast<std::size_t>(found - ends.begin());
        object.vx = x[part]; object.vy = y[part];
        break;
    }
    default: break;
    }
    if (object.motion != Motion::crossing) {
        object.x += object.vx;
        object.y += object.vy;
    }
    ++object.phase; ++object.age;
    advance_cutscene_animation(object.cursor, assets_.animations[index(object.animation)].frames);
}
bool EndingFlight::advance() {
    if (complete()) return false;
    const auto kind = assets_.kind;
    for (const auto& page : assets_.pages) {
        if (page.words.empty()) continue;
        for (unsigned p : {text_palette_first, text_palette_second}) {
            if (updates_ == page.fade_in[p - text_palette_first])
                objects_[p].to(assets_.object_colors[p], FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_0);
            if (updates_ == page.fade_out[p - text_palette_first])
                objects_[p].to({}, FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_0);
        }
    }
    if (kind == Kind::distant_airship && updates_ == FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_DEADLINES_1) {
        CutscenePalette white; white.fill(0x7fff); white[0] = 0;
        background_[(FF6_ROM_VALUE_ENDING_FLIGHT_WHITE_PALETTE_BANK_0 - 0x3049U) / 32U].to(white, FF6_ROM_VALUE_ENDING_FLIGHT_WHITE_FADE_PERIOD_0);
    }
    if (kind == Kind::land_birds && updates_ == FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_DEADLINES_3)
        for (const auto [x, y] : {std::pair{FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_BYTES_8, FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_BYTES_9},
                                {FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_BYTES_10, FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_BYTES_11},
                                {FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_BYTES_12, FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_BYTES_13},
                                {FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_BYTES_14, FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_BYTES_15}})
            spawn(ObjectId::flying_bird, x, y, Motion::flying);
    if (kind == Kind::sea_airship && updates_ == FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_DEADLINES_3) {
        // C3/CA8C. Continue the arc into the left wing until it reaches
        // its leftmost point, without looping back across the screen.
        spawn(ObjectId::flying_bird, 0, 0, Motion::arc, 0, 0, 128 - 16, 1);
        actors_.back().phase = 16;
    }
    if (kind == Kind::jet && updates_ == FF6_ROM_VALUE_ENDING_FLIGHT_SPAWN_DEADLINES_4)
        for (unsigned p : {(FF6_ROM_VALUE_ENDING_FLIGHT_JET_PALETTE_BANKS_0 - 0x3049U) / 32U,
                           (FF6_ROM_VALUE_ENDING_FLIGHT_JET_PALETTE_BANKS_1 - 0x3049U) / 32U,
                           (FF6_ROM_VALUE_ENDING_FLIGHT_JET_PALETTE_BANKS_2 - 0x3049U) / 32U}) background_[p].to({}, FF6_ROM_VALUE_ENDING_FLIGHT_SHARED_FADE_PERIODS_0);
    // Scroll origins are published before the motion task. Its new
    // depth and angle already drive the same picture's projected rows.
    picture_camera_ = camera_;
    advance_camera();
    if (assets_.camera.empty()) picture_camera_ = camera_;
    for (auto& object : actors_) advance_object(object);
    if (kind == Kind::sea_airship && (updates_ + 1) % 256 < FF6_ROM_VALUE_ENDING_FLIGHT_SPLASH_BOUND_0 &&
        updates_ % (FF6_ROM_VALUE_ENDING_FLIGHT_SPLASH_PERIOD_MASK_0 + 1) == 0)
        emit_spray();
    for (auto& palette : background_) palette.fade.advance(palette.colors, palette.target);
    for (auto& palette : objects_) palette.fade.advance(palette.colors, palette.target);
    ++updates_;
    return true;
}
RasterScene EndingFlight::scene(bool smooth) const {
    RasterScene out;
    out.cinematic_inset = 8;
    const auto kind = assets_.kind;
    auto terrain = assets_.terrain;
    for (unsigned p = 0; p < 8; ++p)
        std::copy(background_[p].colors.begin(), background_[p].colors.end(), terrain.colors.begin() + p * 16);
    if(smooth)for(unsigned p=0;p<8;++p)terrain.presentation_palettes[p]=background_[p].fade.tween(background_[p].colors,background_[p].target);
    if (kind == Kind::above_clouds) terrain.cells[FF6_ROM_VALUE_ENDING_FLIGHT_ANIMATION_CELLS_0] = updates_ % (FF6_ROM_VALUE_ENDING_FLIGHT_CLOUD_TILES_MASK_0 + 1)
        ? FF6_ROM_VALUE_ENDING_FLIGHT_ANIMATED_TILES_1 : FF6_ROM_VALUE_ENDING_FLIGHT_ANIMATED_TILES_0;
    if (kind == Kind::jet) {
        // The last close-up has a finite map. Its exterior reveals the
        // fading sky backdrop, never a repeated copy of the Falcon.
        out.backdrop = background_[0].colors[0];
        const auto& sky = terrain.presentation_palettes[0];
        out.presentation_backdrop = {sky.next[0], sky.weight};
        terrain.cells[FF6_ROM_VALUE_ENDING_FLIGHT_ANIMATION_CELLS_1] = updates_ % (FF6_ROM_VALUE_ENDING_FLIGHT_JET_TILES_MASK_0 + 1)
            ? FF6_ROM_VALUE_ENDING_FLIGHT_ANIMATED_TILES_3 : FF6_ROM_VALUE_ENDING_FLIGHT_ANIMATED_TILES_2;
        terrain.cells[FF6_ROM_VALUE_ENDING_FLIGHT_ANIMATION_CELLS_2] = updates_ % (FF6_ROM_VALUE_ENDING_FLIGHT_JET_TILES_MASK_0 + 1)
            ? FF6_ROM_VALUE_ENDING_FLIGHT_ANIMATED_TILES_5 : FF6_ROM_VALUE_ENDING_FLIGHT_ANIMATED_TILES_4;
    }
    const int sine = assets_.sine[rotation_], cosine = assets_.sine[(rotation_ + 64U) & 255U];
    for (unsigned y = 0; y < 224; ++y) {
        // C3/DDD2 produces paired depths. The second span in D4/CBE7
        // starts at sample 122 after 123 rows, repeating the join once.
        // D4/CD25 uses the same lower span after 124 rows of airship.
        const unsigned split = FF6_ROM_VALUE_ENDING_FLIGHT_PROJECTION_BOUNDARY_0 - (kind != Kind::above_clouds);
        const unsigned sample = y >= split ? FF6_ROM_VALUE_ENDING_FLIGHT_PROJECTION_BOUNDARY_0 - 2 + (y - split) : y;
        const auto depth = static_cast<std::uint16_t>(unsigned{depth_} - unsigned{slope_} * (111 - sample / 2));
        const auto a = coefficient(cosine, depth >> 8), b = coefficient(sine, depth >> 8);
        auto row = make_affine_perspective_line(picture_camera_, a, b, signed_word(65536U - unsigned(std::uint16_t(b))), a,
                                                static_cast<std::uint16_t>(y + 1));
        // All five original display bands share this projection boundary.
        static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_PROJECTION_BOUNDARY_0 == FF6_ROM_VALUE_ENDING_FLIGHT_PROJECTION_BOUNDARY_1);
        static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_PROJECTION_BOUNDARY_0 == FF6_ROM_VALUE_ENDING_FLIGHT_PROJECTION_BOUNDARY_2);
        static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_PROJECTION_BOUNDARY_0 == FF6_ROM_VALUE_ENDING_FLIGHT_PROJECTION_BOUNDARY_3);
        static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_PROJECTION_BOUNDARY_0 == FF6_ROM_VALUE_ENDING_FLIGHT_PROJECTION_BOUNDARY_4);
        if (kind == Kind::above_clouds && y < FF6_ROM_VALUE_ENDING_FLIGHT_PROJECTION_BOUNDARY_0)
            row = make_perspective_line({
                camera_coordinate(FF6_ROM_VALUE_ENDING_FLIGHT_SECONDARY_VIEW_0, FF6_ROM_VALUE_ENDING_FLIGHT_SECONDARY_VIEW_1),
                camera_coordinate(FF6_ROM_VALUE_ENDING_FLIGHT_SECONDARY_VIEW_2, FF6_ROM_VALUE_ENDING_FLIGHT_SECONDARY_VIEW_3),
                camera_coordinate(FF6_ROM_VALUE_ENDING_FLIGHT_SECONDARY_VIEW_4, FF6_ROM_VALUE_ENDING_FLIGHT_SECONDARY_VIEW_5),
                camera_coordinate(FF6_ROM_VALUE_ENDING_FLIGHT_SECONDARY_VIEW_6, FF6_ROM_VALUE_ENDING_FLIGHT_SECONDARY_VIEW_7)}, static_cast<std::int16_t>(FF6_ROM_VALUE_ENDING_FLIGHT_PROJECTION_ORIGINS_0 + 1 + updates_ / (FF6_ROM_VALUE_ENDING_FLIGHT_CLOUD_SCALE_MASK_0 + 1)),
                                        static_cast<std::uint16_t>(y + 1));
        if (kind == Kind::jet)
            row = make_perspective_line(camera_, static_cast<std::int16_t>(FF6_ROM_VALUE_ENDING_FLIGHT_PROJECTION_ORIGINS_1 + updates_ * 2),
                                        static_cast<std::uint16_t>(y + 1));
        if (assets_.sky && y < FF6_ROM_VALUE_ENDING_CREDIT_HORIZON_0) row.enabled = false;
        terrain.lines[y] = row;
    }
    // Big-airship moves both center and scroll together: the projection's
    // relative anchor is unchanged, and the next sample is exactly -1 texel.
    if(smooth&&kind==Kind::big_airship){terrain.presentation_y=static_cast<std::uint8_t>((updates_+1U)%(FF6_ROM_VALUE_ENDING_FLIGHT_AIRSHIP_SCROLL_MASK_0+1U)*256U/(FF6_ROM_VALUE_ENDING_FLIGHT_AIRSHIP_SCROLL_MASK_0+1U));terrain.presentation_dy=-1;}
    out.affine_layers.push_back(std::move(terrain));
    if (assets_.sky) {
        auto sky = *assets_.sky;
        for (unsigned p = 0; p < 8; ++p) sky.palettes[p] = background_[p].colors;
        // Both original sky owners choose the same vertical origin.
        static_assert(FF6_ROM_VALUE_ENDING_FLIGHT_SEA_SKY_ORIGIN_0 == FF6_ROM_VALUE_ENDING_FLIGHT_LAND_SKY_ORIGIN_0);
        if(smooth){sky.presentation_palettes.resize(8);for(unsigned p=0;p<8;++p)sky.presentation_palettes[p]=background_[p].fade.tween(background_[p].colors,background_[p].target);}
        for (auto& line : sky.lines) {
            line.offset_x = kind == Kind::sea_airship ? -int((updates_ + FF6_ROM_VALUE_ENDING_FLIGHT_SEA_SCROLL_MASK_0) / (FF6_ROM_VALUE_ENDING_FLIGHT_SEA_SCROLL_MASK_0 + 1)) :
                            kind == Kind::land_birds ? int((updates_ + FF6_ROM_VALUE_ENDING_FLIGHT_LAND_SCROLL_MASK_0) / (FF6_ROM_VALUE_ENDING_FLIGHT_LAND_SCROLL_MASK_0 + 1)) : 0;
            line.offset_y = kind == Kind::big_airship ? FF6_ROM_VALUE_ENDING_FLIGHT_PROJECTION_ORIGINS_2 + 1 + int((updates_ + FF6_ROM_VALUE_ENDING_FLIGHT_SKY_PERIOD_MASK_0) / (FF6_ROM_VALUE_ENDING_FLIGHT_SKY_PERIOD_MASK_0 + 1)) : FF6_ROM_VALUE_ENDING_FLIGHT_SEA_SKY_ORIGIN_0 + 1;
        }
        if(smooth&&(kind==Kind::sea_airship||kind==Kind::land_birds)){
            sky.presentation_x=static_cast<std::uint8_t>((updates_+1U)%((kind==Kind::sea_airship?FF6_ROM_VALUE_ENDING_FLIGHT_SEA_SCROLL_MASK_0:FF6_ROM_VALUE_ENDING_FLIGHT_LAND_SCROLL_MASK_0)+1U)*256U/((kind==Kind::sea_airship?FF6_ROM_VALUE_ENDING_FLIGHT_SEA_SCROLL_MASK_0:FF6_ROM_VALUE_ENDING_FLIGHT_LAND_SCROLL_MASK_0)+1U));sky.presentation_dx=kind==Kind::sea_airship?-1:1;
        }
        out.layers.push_back(std::move(sky));
        out.operand_fallback_rows.resize(224);
        constexpr std::array<unsigned, 15> counts{
#include "rom-materials/credits_gray_lengths.inc"
};
        constexpr std::array<unsigned, 15> values{
#include "rom-materials/credits_gray_shades.inc"
};
        unsigned row = 0;
        for (unsigned i = 0; i < counts.size(); ++i)
            for (unsigned n = 0; n < counts[i] && row < 224; ++n) out.operand_fallback_rows[row++] = gray(values[i]);
    }
    if (kind == Kind::above_clouds) {
        // Resolve the authored fixed-color bands into semantic row effects;
        // the bottom region resumes subtraction against the lettering plane.
        out.color_effect_rows.resize(224);
        constexpr std::array<unsigned, 27> counts{
#include "rom-materials/ending_fog_lengths.inc"
};
        constexpr std::array<unsigned, 27> values{
#include "rom-materials/ending_fog_colors.inc"
};
        unsigned row = 0;
        for (unsigned i = 0; i < 27; ++i)
            for (unsigned n = 0; n < counts[i]; ++n)
                out.color_effect_rows[row++] = RasterColorEffect{gray(values[i]),
                    static_cast<ColorBlend>(FF6_ROM_VALUE_ENDING_FLIGHT_ADD_ARITHMETIC_0), false};
    }
    out.objects.emplace(); out.objects->lines.resize(224); out.objects->operand = true;
    auto draw = [&](const std::vector<CutsceneSprite>& group, int x, int y,
                    std::vector<RasterSprite>* wide = nullptr, bool crossing = false) {
        for (const auto& piece : group) {
            auto image = piece.image;
            image.x = wide ? image.x + x : wrap8(static_cast<unsigned>(image.x + x));
            image.y = crossing ? image.y + y : wrap8(static_cast<unsigned>(image.y + y));
            if (wide && (image.x >= 384 || image.x + image.width <= -128 ||
                         (crossing && (image.y >= 224 || image.y + image.height <= 0)))) continue;
            if (image.y >= 224) image.y -= 256;
            image.colors = objects_[piece.palette].colors;
            if(smooth)image.presentation_palette=objects_[piece.palette].fade.tween(objects_[piece.palette].colors,objects_[piece.palette].target);
            (wide ? *wide : out.objects->sprites).push_back(std::move(image));
        }
    };
    // Keep the finite lettering together. Background depth hides the opaque
    // plane, but the lettering still supplies color math.
    for (const auto& page : assets_.pages)
        if (updates_ > page.start && updates_ <= page.start + (FF6_ROM_VALUE_ENDING_CREDIT_WORD_DURATION_0 + 1U)) {
            for (const auto& word : page.words) {
                const unsigned age = updates_ - page.start + word.first_pass;
                if (age < 2 || age > (FF6_ROM_VALUE_ENDING_CREDIT_WORD_DURATION_0 + 1U)) continue;
                const auto before = out.objects->sprites.size();
                const auto rise = std::min(age - word.half_step, unsigned{FF6_ROM_VALUE_ENDING_CREDIT_WORD_DEADLINES_0});
                draw(word.lettering, 0, FF6_ROM_VALUE_ENDING_CREDIT_WORD_OFFSET_0 - int(rise / (256U / (65536U - FF6_ROM_VALUE_ENDING_CREDIT_WORD_SPEED_0))));
                if (smooth && kind != Kind::big_airship && rise % 2)
                    for (auto i = before; i < out.objects->sprites.size(); ++i) {
                        auto& sprite = out.objects->sprites[i];
                        sprite.presentation_y = 128;
                        sprite.presentation_dy = -1;
                    }
            }
        }
    // Lettering stays finite. Only scenery actors may enter the wings.
    const bool extend = kind == Kind::boat || kind == Kind::distant_airship ||
                        kind == Kind::land_birds || kind == Kind::sea_airship;
    if (extend) out.objects->extended_cast.emplace().first = out.objects->sprites.size();
    for (unsigned priority : {1U, 2U, 3U})
        for (const auto& actor : actors_) {
            if (actor.priority != priority) continue;
            const auto& animation = assets_.animations[index(actor.animation)];
            const auto& group = animation.groups.at(animation.frames.at(actor.cursor.frame).resource);
            if (actor.motion == Motion::crossing) {
                const int elapsed = int(updates_) - int(actor.start);
                const int x = (actor.x + elapsed * actor.vx) >> 8;
                const int y = (actor.y + elapsed * actor.vy) >> 8;
                if (actor.age && (!actor.life || actor.age <= actor.life)) draw(group, x, y);
                draw(group, x, y, &out.objects->extended_cast->sprites, true);
                continue;
            }
            if (!actor.age || (actor.life && actor.age > actor.life)) continue;
            const int x = (actor.x >> 8) - (actor.scroll ? picture_camera_.scroll_x : 0);
            const int y = actor.y >> 8;
            if (actor.motion == Motion::flying || actor.motion == Motion::arc) {
                // Classic draws the first position on the exit boundary.
                // Keep moving through the Adaptive margin without wrapping.
                const bool visible = actor.motion == Motion::arc ? actor.phase <= 64
                    : actor.vx >= 0 || actor.x - actor.vx >= 256;
                if (visible) draw(group, x, y);
                draw(group, x, y, &out.objects->extended_cast->sprites, true);
                continue;
            }
            draw(group, x, y);
            if (!extend) continue;
            auto& wide = out.objects->extended_cast->sprites;
            if (actor.scroll) {
                // The boat's scrolling flock is a periodic background. Wrap
                // its anchor, never the individual pieces of a gull.
                const int anchor = wrap8(static_cast<unsigned>(x));
                for (int origin : {anchor - 256, anchor, anchor + 256})
                    draw(group, origin, y, &wide);
            } else {
                draw(group, x, y, &wide);
            }
        }
    const unsigned intensity = complete() ? 0 : std::min({15U, updates_, last_full_brightness() + FF6_ROM_VALUE_ENDING_FLIGHT_EXIT_FADE_WAIT_0 - updates_});
    out.intensity.assign(224, static_cast<std::uint8_t>(intensity));
    return out;
}
} // namespace ff6
