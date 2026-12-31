#include "world_airship.hpp"
#include "rom-materials/world_flight_shadow.macros.inc"
#include "rom-materials/airship_transition_falcon_frame.macros.inc"
#include "rom-materials/airship_transition_blackjack_frame.macros.inc"
#include "rom-materials/airship_transition_falcon_rotor.macros.inc"
#include "rom-materials/airship_transition_blackjack_rotor.macros.inc"
#include "rom-materials/airship_transition_rotor_cutoff.macros.inc"
#include "rom-materials/airship_transition_rotor_terminal.macros.inc"
#include "rom-materials/airship_transition_landing_complete.macros.inc"
#include "rom-materials/airship_transition_camera_rotor_period.macros.inc"
#include "rom-materials/airship_transition_lift_period_bound.macros.inc"
#include "rom-materials/airship_transition_acceleration.macros.inc"
#include "rom-materials/airship_transition_sprite_top.macros.inc"
#include "rom-materials/airship_transition_sprite_center.macros.inc"
#include "rom-materials/airship_transition_lift_fade_velocity.macros.inc"
#include "rom-materials/airship_transition_camera_velocity.macros.inc"
#include "rom-materials/airship_transition_landing_velocity_floor.macros.inc"
#include "rom-materials/airship_transition_landing_deceleration.macros.inc"
#include "rom-materials/airship_transition_landing_sprite_limit.macros.inc"
#include "rom-materials/airship_transition_landing_y.macros.inc"
#include "rom-materials/airship_transition_landing_velocity.macros.inc"
#include "rom-materials/airship_transition_camera_center.macros.inc"
#include "rom-materials/airship_transition_camera_frame.macros.inc"
#include "rom-materials/airship_transition_landing_fade_steps.macros.inc"
#include "rom-materials/airship_transition_descent_step.macros.inc"
#include "rom-materials/airship_transition_descent_limit.macros.inc"
#include "rom-materials/airship_transition_camera_words.macros.inc"
#include <algorithm>
#include "rom-materials/world_water_palette_cycle.macros.inc"

namespace ff6 {
namespace {
// InitAirship and InitWorld reload the palette even when the map graphics
// survive (EE/84D4, 860E, 8A6F, 8B67). Keep the fractional wave positions
// and the countdown to the next color change. One complete 16-pixel wave
// lasts 256 updates, advancing the three-color cycle by 16 steps, i.e. one.
void reload_water_palette(WorldState& w) {
    if (w.map != 0) return;
    constexpr unsigned colors = FF6_ROM_VALUE_WORLD_WATER_PALETTE_CYCLE_1,
                       interval = FF6_ROM_VALUE_WORLD_WATER_PALETTE_CYCLE_2;
    constexpr unsigned wave_period = 256;
    static_assert(wave_period % interval == 0 && (wave_period / interval) % colors == 1);
    const unsigned phase = (w.clock / interval) % colors;
    if (phase) w.clock += (colors - phase) * wave_period;
}

// During liftoff the visible horizon trails the shrinking perspective curve.
// In the newly exposed gap, each line samples one point along the map's
// center row. Its lateral slope is the last scale at the corresponding far
// end of the curve (EE/3A80..3BFA, 95A3..9609). Recover just those few
// samples from the camera steps, without retaining previous frame buffers.
int lift_haze_slope(const WorldAssets& a, const WorldAirshipTransition& t,
                    unsigned depth, int cosine) {
    const unsigned row = 224 - depth;
    unsigned height = t.ground_rows, numerator = t.numerator, base = t.denominator, end = t.end_scale;
    for (unsigned step = t.frame; step && height <= row; --step) {
        const auto at = (step - 1) * 7;
        height += a.airship_transition_steps.at(at + 5);
        numerator += read16(a.airship_transition_steps, at);
        base += read16(a.airship_transition_steps, at + 2);
        end += a.airship_transition_steps[at + 4];
    }
    if (!height || base < 256 || end < base)
        throw std::invalid_argument("Invalid airship haze projection");
    const unsigned stride = (end - base) / std::min(height, 224U);
    return int(numerator / ((base + row * stride) >> 8U)) * cosine / 256;
}

} // namespace

void apply_lift_haze(const WorldAssets& a, const WorldState& w, AffineLayer& layer, bool absolute) {
    if (!w.vehicle) return;
    const auto& t = *w.airship_transition;
    const auto& picture = w.vehicle->picture;
    if (!picture || t.ground_rows >= picture->ground_rows) return;
    // Liftoff always faces north and the camera stays over the parked tile.
    const int center = int(layer.columns / 2) * 8;
    const auto anchor = [](int v) { return v - int(static_cast<unsigned>(v) & 63U); };
    const unsigned start = 224U - t.ground_rows;
    // The haze repeats one sample along a whole line. Its last sample
    // cannot be interpolated into the first ordinary perspective ray.
    const auto offset = (layer.lines.size() - 224) / 2;
    if (start + offset < layer.lines.size())
        layer.lines[start + offset].projection_break_before = true;
    for (unsigned y = 224U - picture->ground_rows; y < start; ++y) {
        auto& line = layer.lines[y + offset];
        const int slope = lift_haze_slope(a, t, start - y, a.sine.at(90));
        line.step_x = line.step_y = 0;
        line.source_x = (absolute ? int(picture->x) : center + picture->x % 16) * 256 + anchor(-t.center_y * slope) +
                        anchor((int(y) + 1) * slope);
        line.source_y = (absolute ? int(picture->y) : center + picture->y % 16) * 256;
    }
}

// EE/4C5B keeps animation 07 in charge of the entire hull until it
// reaches the center, even when the pilot has already started turning.
void settle_airship(WorldVehicle& v) {
    if (!--v.lift_wait) {
        v.lift_phase ^= 1U;
        v.lift_wait = FF6_ROM_VALUE_AIRSHIP_TRANSITION_CAMERA_ROTOR_PERIOD_0;
    }
    --v.lift_speed;
    v.lift_offset = static_cast<std::uint8_t>(std::max(0, int(v.lift_offset) - v.lift_speed / 8));
    v.sprite_frame = static_cast<std::uint8_t>(1 + v.lift_phase);
}

void draw_flight_shadow(const WorldAssets& a, const WorldState& w, const WorldPresentation& p,
                        RasterScene& scene) {
    const auto& v = *w.vehicle;
    const auto& picture = v.picture;
    if (p.smoke || p.judgment || p.ship ||
        (picture ? picture->settling : v.lift_speed != 0)) return;
    // EE/44AF combines the saved surface with the displayed altitude.
    const auto tile_x = p.approach ? p.approach->shadow_tile.x : picture ? picture->previous_tile.x : w.x / 16U;
    const auto tile_y = p.approach ? p.approach->shadow_tile.y : picture ? picture->previous_tile.y : w.y / 16U;
    const auto altitude = picture ? picture->altitude : v.altitude;
    const unsigned terrain = a.properties[a.terrain.at(tile_y * 256U + tile_x)];
    const unsigned tile = FF6_ROM_VALUE_WORLD_FLIGHT_SHADOW_0 + ((altitude / 4096U) & ~1U) - ((terrain & 12U) >> 1U);
    RasterSprite half;
    half.x = FF6_ROM_VALUE_WORLD_FLIGHT_SHADOW_2;
    half.y = FF6_ROM_VALUE_WORLD_FLIGHT_SHADOW_3;
    half.width = half.height = 16;
    half.depth = 4;
    half.colors = p.falcon_graphics ? a.falcon_colors : a.object_colors[0];
    half.pixels.resize(16 * 16);
    for (unsigned row = 0; row < 2; ++row)
        for (unsigned col = 0; col < 2; ++col) {
            const auto& part = a.animation.at(tile + row * 16 + col);
            for (unsigned line = 0; line < 8; ++line)
                std::copy_n(part.begin() + line * 8, 8,
                            half.pixels.begin() + (row * 8 + line) * 16 + col * 8);
        }
    scene.objects->sprites.push_back(half);
    half.x += FF6_ROM_VALUE_WORLD_FLIGHT_SHADOW_1 - FF6_ROM_VALUE_WORLD_FLIGHT_SHADOW_2;
    half.flip_x = true;
    scene.objects->sprites.push_back(std::move(half));
}

void begin_airship_liftoff(WorldState& w, std::uint8_t brightness) {
    if (w.vehicle || w.chocobo || w.airship_transition || w.map > 1 || w.remaining)
        throw std::logic_error("Airship liftoff requires a stopped party on the world map");
    w.dx = w.dy = 0;
    w.airship_transition.emplace();
    w.airship_transition->brightness = brightness;
    w.airship_transition->sprite_frame = w.map
        ? FF6_ROM_VALUE_AIRSHIP_TRANSITION_FALCON_FRAME_0
        : FF6_ROM_VALUE_AIRSHIP_TRANSITION_BLACKJACK_FRAME_0;
}
void begin_airship_landing(WorldState& w, std::uint8_t brightness) {
    if (!w.vehicle || w.airship_transition || w.map > 1)
        throw std::logic_error("Airship landing requires free flight");
    auto& v = *w.vehicle;
    prepare_world_vehicle_picture(w);
    v.speed = 0;
    v.turn = v.climb = 0;
    v.controls = 0;
    w.airship_transition.emplace();
    w.airship_transition->brightness = brightness;
    w.airship_transition->phase = WorldAirshipTransition::Phase::descend;
}
bool advance_airship_transition(const WorldAssets& a, WorldState& w) {
    constexpr int step_count =
        static_cast<int>(std::tuple_size_v<decltype(a.airship_transition_steps)> / 7);
    constexpr unsigned last_step = step_count - 1U;
    auto& t = w.airship_transition.value();
    using Phase = WorldAirshipTransition::Phase;
    ++w.clock;
    // These are the source's visible rotor/camera phases (EE/94D4..97FE),
    // expressed as a native animation rather than a hardware transfer schedule.
    if (t.phase == Phase::descend) {
        t.brightness = advance_world_brightness(w, t.brightness);
        auto& v = *w.vehicle;
        // MoveVehicle and UpdateSpriteAnim still run before the automatic
        // descent tests the next height (EE/1B61, 01CB, 1C56). As in
        // free flight, publish the hull before moving the terrain camera.
        advance_airship_sprite(a, v);
        if (int(v.altitude) + v.climb < 0) {
            v.altitude = 0;
            v.climb = 0;
            t.phase = Phase::land_camera;
            // EE/9653 resets the trajectory, but 08 resumes the suspended 07 rotor.
            t.timer = v.lift_wait;
            t.propeller = v.lift_phase;
            t.sprite_y = FF6_ROM_VALUE_AIRSHIP_TRANSITION_SPRITE_CENTER_0 - v.lift_offset;
            t.sprite_frame = v.sprite_frame;
            t.numerator = FF6_ROM_VALUE_AIRSHIP_TRANSITION_CAMERA_WORDS_0 |
                          (FF6_ROM_VALUE_AIRSHIP_TRANSITION_CAMERA_WORDS_1 << 8U);
            t.denominator = FF6_ROM_VALUE_AIRSHIP_TRANSITION_CAMERA_WORDS_2 |
                            (FF6_ROM_VALUE_AIRSHIP_TRANSITION_CAMERA_WORDS_3 << 8U);
            t.end_scale = FF6_ROM_VALUE_AIRSHIP_TRANSITION_CAMERA_WORDS_4 |
                          (FF6_ROM_VALUE_AIRSHIP_TRANSITION_CAMERA_WORDS_5 << 8U);
            t.ground_rows = FF6_ROM_VALUE_AIRSHIP_TRANSITION_CAMERA_WORDS_6 |
                            (FF6_ROM_VALUE_AIRSHIP_TRANSITION_CAMERA_WORDS_7 << 8U);
            t.center_y = FF6_ROM_VALUE_AIRSHIP_TRANSITION_CAMERA_CENTER_0;
            t.period = 1;
            prepare_world_vehicle_picture(w);
        } else {
            prepare_world_vehicle_picture(w);
            // The private sum preserves the compiler-folded clamp operand;
            // subtract the shared step and decode its signed source word here.
            v.climb = static_cast<std::int16_t>(std::max(
                int{FF6_ROM_VALUE_AIRSHIP_TRANSITION_DESCENT_LIMIT_0} -
                    FF6_ROM_VALUE_AIRSHIP_TRANSITION_DESCENT_STEP_0 - 65536,
                int(v.climb) - FF6_ROM_VALUE_AIRSHIP_TRANSITION_DESCENT_STEP_0));
            const int height = int(v.altitude) + v.climb;
            if (height >= 0) v.altitude = static_cast<std::uint16_t>(height);
        }
        return false;
    }
    // Animation 08 can resume 07, but never starts it (EE/4CC2).
    // With no suspended rotor the landing sweep holds its first pose.
    if (t.timer && !--t.timer) {
        t.propeller ^= 1U;
        if (t.phase == Phase::lift_ground)
            t.period = std::max<std::uint16_t>(
                FF6_ROM_VALUE_AIRSHIP_TRANSITION_LIFT_PERIOD_BOUND_0 - 1, t.period - 1);
        else if (t.phase == Phase::land_ground)
            t.period = std::min<std::uint16_t>(
                FF6_ROM_VALUE_AIRSHIP_TRANSITION_ROTOR_TERMINAL_0, t.period + 1);
        t.timer = t.phase == Phase::lift_camera || t.phase == Phase::land_camera
            ? FF6_ROM_VALUE_AIRSHIP_TRANSITION_CAMERA_ROTOR_PERIOD_0 : t.period;
    }
    if (t.phase == Phase::lift_ground || t.phase == Phase::land_ground) {
        // EE/4D65 tests the rotor cutoff before increasing the period.
        // Keep the last moving frame throughout the resulting interval.
        t.sprite_frame = static_cast<std::uint8_t>(
            (w.map ? FF6_ROM_VALUE_AIRSHIP_TRANSITION_FALCON_FRAME_0
                   : FF6_ROM_VALUE_AIRSHIP_TRANSITION_BLACKJACK_FRAME_0) +
            (t.propeller && t.period <= FF6_ROM_VALUE_AIRSHIP_TRANSITION_ROTOR_CUTOFF_0
                ? (w.map ? FF6_ROM_VALUE_AIRSHIP_TRANSITION_FALCON_ROTOR_0
                         : FF6_ROM_VALUE_AIRSHIP_TRANSITION_BLACKJACK_ROTOR_0) : 0));
        if (t.phase == Phase::lift_ground) {
            if (t.period < FF6_ROM_VALUE_AIRSHIP_TRANSITION_LIFT_PERIOD_BOUND_0) {
                t.sprite_y = std::max(int{FF6_ROM_VALUE_AIRSHIP_TRANSITION_SPRITE_TOP_0} - 65536,
                                      int(t.sprite_y) - t.velocity / 256);
                t.velocity += FF6_ROM_VALUE_AIRSHIP_TRANSITION_ACCELERATION_0;
            }
            // EE/951D continues the current reveal until the rotor sets
            // the target to black. Boarding is possible during that reveal.
            t.brightness = advance_world_brightness(w, t.brightness,
                t.velocity >= FF6_ROM_VALUE_AIRSHIP_TRANSITION_LIFT_FADE_VELOCITY_0 ? 0 : 15);
            if (!t.brightness) {
                t.phase = Phase::lift_camera;
                // InitAirship clears the grounded sprite. Animation 07
                // enters from above the screen with a fresh rotor.
                t.sprite_y = 0;
                t.propeller = 0;
                t.velocity = FF6_ROM_VALUE_AIRSHIP_TRANSITION_CAMERA_VELOCITY_0;
                t.timer = 1;
                t.frame = 0;
                w.vehicle.emplace();
                reload_water_palette(w);
                prepare_world_vehicle_picture(w);
            }
        } else {
            if (t.velocity >= FF6_ROM_VALUE_AIRSHIP_TRANSITION_LANDING_VELOCITY_FLOOR_0) {
                t.velocity -= FF6_ROM_VALUE_AIRSHIP_TRANSITION_LANDING_DECELERATION_0;
                t.sprite_y = std::min(FF6_ROM_VALUE_AIRSHIP_TRANSITION_LANDING_SPRITE_LIMIT_0,
                                      int(t.sprite_y) + t.velocity);
            }
            t.brightness = advance_world_brightness(w, t.brightness);
            if (t.period == FF6_ROM_VALUE_AIRSHIP_TRANSITION_LANDING_COMPLETE_0) return true;
        }
        return false;
    }
    // Publish the sky boundary before advancing the terrain scale and
    // vertical anchor for this step (EE/95A3, EE/96C2, EE/A5A4).
    prepare_world_vehicle_picture(w);
    const bool lift = t.phase == Phase::lift_camera;
    // EE/9756 changes the landing target after the opening camera steps.
    const auto fade_start = FF6_ROM_VALUE_AIRSHIP_TRANSITION_LANDING_FADE_STEPS_0 -
                            FF6_ROM_VALUE_AIRSHIP_TRANSITION_LANDING_FADE_STEPS_1;
    t.brightness = advance_world_brightness(w, t.brightness, !lift && t.frame >= fade_start ? 0 : 15);
    if (lift) {
        t.velocity -= FF6_ROM_VALUE_AIRSHIP_TRANSITION_ACCELERATION_0;
        t.sprite_y = std::min(FF6_ROM_VALUE_AIRSHIP_TRANSITION_SPRITE_CENTER_0,
                             int(t.sprite_y) + t.velocity / 256);
    } else {
        // Animation 08 starts centered even if B interrupted the final lift.
        if (!t.frame) t.sprite_y = FF6_ROM_VALUE_AIRSHIP_TRANSITION_SPRITE_CENTER_0;
        t.sprite_y = std::max(int{FF6_ROM_VALUE_AIRSHIP_TRANSITION_SPRITE_TOP_0} - 65536,
                             int(t.sprite_y) - t.velocity / 256);
        t.velocity += FF6_ROM_VALUE_AIRSHIP_TRANSITION_ACCELERATION_0;
    }
    t.sprite_frame = static_cast<std::uint8_t>(FF6_ROM_VALUE_AIRSHIP_TRANSITION_CAMERA_FRAME_0 + t.propeller);
    // The count belongs to the extracted seven-byte record format. Retain the
    // prior expression types so private data regeneration preserves native code.
    const auto at = (lift ? std::size_t{t.frame} : last_step - std::size_t{t.frame}) * 7;
    const int sign = lift ? -1 : 1;
    t.numerator = static_cast<std::uint16_t>(t.numerator + sign * read16(a.airship_transition_steps, at));
    t.denominator = static_cast<std::uint16_t>(t.denominator + sign * read16(a.airship_transition_steps, at + 2));
    t.end_scale = static_cast<std::uint16_t>(t.end_scale + sign * a.airship_transition_steps[at + 4]);
    t.ground_rows = static_cast<std::uint16_t>(t.ground_rows + sign * a.airship_transition_steps[at + 5]);
    t.center_y = static_cast<std::uint16_t>(int(t.center_y) - sign * a.airship_transition_steps[at + (lift ? 5 : 6)]);
    ++t.frame;
    // EE/976C ends the return sweep as soon as the screen goes dark.
    // Consuming the remaining entry would advance the waves once too often.
    if (lift ? t.frame == step_count : !t.brightness) {
        if (lift) {
            // EE/95A3..9652 leaves the final projection endpoint in place.
            // MoveVehicle updates the start of the curve and the zoom only.
            w.vehicle->camera_end_scale = t.end_scale;
            w.vehicle->picture.reset();
            w.vehicle->sprite_frame = t.sprite_frame;
            w.vehicle->lift_offset = static_cast<std::uint8_t>(FF6_ROM_VALUE_AIRSHIP_TRANSITION_SPRITE_CENTER_0 - t.sprite_y);
            w.vehicle->lift_speed = static_cast<std::uint8_t>(t.velocity / FF6_ROM_VALUE_AIRSHIP_TRANSITION_ACCELERATION_0);
            w.vehicle->lift_wait = static_cast<std::uint8_t>(t.timer);
            w.vehicle->lift_phase = t.propeller;
            return true;
        }
        // The on-foot camera owns the second half of landing. Preserve the
        // parked tile independently of the old subpixel flight position.
        w.vehicle.reset();
        reload_water_palette(w);
        w.x &= 4080U;
        w.y &= 4080U;
        w.boarding_ready = false;
        w.walk_clock = w.walk_phase = w.poison_flash = 0;
        w.forest = (world_tile_properties(a, w) & 32U) != 0;
        w.encounter_origin = {wrap8(w.x / 16), wrap8(w.y / 16)};
        t.phase = Phase::land_ground;
        t.sprite_y = int{FF6_ROM_VALUE_AIRSHIP_TRANSITION_LANDING_Y_0} - 65536;
        t.velocity = FF6_ROM_VALUE_AIRSHIP_TRANSITION_LANDING_VELOCITY_0;
        t.timer = 1;
        t.propeller = 0;
        t.period = 0;
        t.brightness = 0;
        t.sprite_frame = w.map ? FF6_ROM_VALUE_AIRSHIP_TRANSITION_FALCON_FRAME_0
                              : FF6_ROM_VALUE_AIRSHIP_TRANSITION_BLACKJACK_FRAME_0;
    }
    return false;
}
} // namespace ff6
