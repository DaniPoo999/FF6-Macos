#include "world_airship.hpp"
#include "world_spotlight.hpp"
#include "rom-materials/world_judgment_blue_light.macros.inc"
#include "rom-materials/world_judgment_intensity_mask.macros.inc"
#include "rom-materials/world_judgment_start_x_step.macros.inc"
#include "rom-materials/world_judgment_start_y_forward.macros.inc"
#include "rom-materials/world_judgment_start_y_reverse.macros.inc"
#include "rom-materials/world_judgment_end_x_forward.macros.inc"
#include "rom-materials/world_judgment_end_x_reverse.macros.inc"
#include "rom-materials/world_judgment_duration.macros.inc"
#include "rom-materials/world_judgment_fade_remaining.macros.inc"
#include "rom-materials/world_judgment_width_mask.macros.inc"
#include "rom-materials/world_judgment_width_rejected.macros.inc"
#include "rom-materials/world_judgment_particle_phases.macros.inc"
#include "rom-materials/world_judgment_particle_y_forward.macros.inc"
#include "rom-materials/world_judgment_particle_y_reverse.macros.inc"
#include "rom-materials/world_judgment_drift_mask.macros.inc"
#include "rom-materials/world_judgment_drift_base.macros.inc"
#include "rom-materials/world_judgment_period_mask.macros.inc"
#include "rom-materials/world_judgment_spawn_y_mask.macros.inc"
#include "rom-materials/world_judgment_spawn_y_base.macros.inc"
#include "rom-materials/world_judgment_spawn_x.macros.inc"
#include "rom-materials/world_judgment_frame_base.macros.inc"
#include <algorithm>

namespace ff6 {
bool advance_world_judgment(const WorldAssets& assets, WorldJudgment& shot) {
    // EE/1594 advances the fade after publication. The beam window updates
    // immediately, over the previous sprite list and its prepared light.
    if (shot.finished) {
        shot.picture_brightness = 0;
        return false;
    }
    shot.picture_brightness = shot.pending_brightness;
    shot.pending_brightness = shot.brightness;
    shot.picture = shot.pending;
    const bool cue = shot.frame == 0;
    // EE/1378: each variant sweeps a narrow illuminated stripe while the
    // camera flies forward. Fixed-point endpoints retain their fractional drift.
    const unsigned intensity = assets.battles.random[shot.random] &
        FF6_ROM_VALUE_WORLD_JUDGMENT_INTENSITY_MASK_0;
    shot.light = static_cast<Rgb555>(intensity | (intensity << 5) |
        FF6_ROM_VALUE_WORLD_JUDGMENT_BLUE_LIGHT_0);
    shot.start_x = static_cast<std::uint16_t>(shot.start_x +
        (shot.reverse ? -FF6_ROM_VALUE_WORLD_JUDGMENT_START_X_STEP_0
                      : FF6_ROM_VALUE_WORLD_JUDGMENT_START_X_STEP_0));
    shot.start_y = static_cast<std::uint16_t>(shot.start_y -
        (shot.reverse ? FF6_ROM_VALUE_WORLD_JUDGMENT_START_Y_REVERSE_0
                      : FF6_ROM_VALUE_WORLD_JUDGMENT_START_Y_FORWARD_0));
    shot.end_x = static_cast<std::uint16_t>(shot.end_x +
        (shot.reverse ? -FF6_ROM_VALUE_WORLD_JUDGMENT_END_X_REVERSE_0
                      : FF6_ROM_VALUE_WORLD_JUDGMENT_END_X_FORWARD_0));
    ++shot.frame;
    unsigned width = assets.battles.random[shot.frame & 255U] & FF6_ROM_VALUE_WORLD_JUDGMENT_WIDTH_MASK_0;
    if (width == FF6_ROM_VALUE_WORLD_JUDGMENT_WIDTH_REJECTED_0) width = 0;
    spotlight_edge(shot.edges, 0, wrap8(shot.start_x / 256U - width),
                   wrap8(shot.end_x / 256U - width - 1), shot.start_y / 256U, 224);
    spotlight_edge(shot.edges, 1, wrap8(shot.start_x / 256U + width),
                   wrap8(shot.end_x / 256U + width + 1), shot.start_y / 256U, 224);

    // UpdateSpriteAnim_15/16 alternates five-particle banks. The latest spawn
    // supplies the shared horizontal drift, including for older particles.
    for (unsigned i = 0; i < shot.picture.size(); ++i) {
        auto& p = shot.particles[shot.first + i];
        if (p.phase && !--p.wait) {
            p.phase = static_cast<std::uint8_t>((p.phase + 1U) %
                FF6_ROM_VALUE_WORLD_JUDGMENT_PARTICLE_PHASES_0);
            p.wait = p.period;
        }
        p.frame = assets.falcon_splash_frames.at(FF6_ROM_VALUE_WORLD_JUDGMENT_FRAME_BASE_0 + p.phase);
        p.y = wrap8(p.y + (shot.reverse ? FF6_ROM_VALUE_WORLD_JUDGMENT_PARTICLE_Y_REVERSE_0
                                          : FF6_ROM_VALUE_WORLD_JUDGMENT_PARTICLE_Y_FORWARD_0));
        p.x = static_cast<std::uint16_t>(p.x + (shot.reverse ? int(shot.drift) : -int(shot.drift)));
        shot.pending[i] = p;
    }
    shot.random = wrap8(unsigned(shot.random) - 1);
    const auto noise = [&](unsigned back) {
        return assets.battles.random[wrap8(unsigned(shot.random) - back)];
    };
    if (auto* slot = emit_world_splash(shot.particles, shot.first, shot.spare_emissions,
                                       shot.drift, static_cast<std::uint8_t>((noise(1) & FF6_ROM_VALUE_WORLD_JUDGMENT_DRIFT_MASK_0) + FF6_ROM_VALUE_WORLD_JUDGMENT_DRIFT_BASE_0))) {
        auto& p = *slot;
        p.period = p.wait = static_cast<std::uint8_t>((noise(2) & FF6_ROM_VALUE_WORLD_JUDGMENT_PERIOD_MASK_0) + 1);
        // The source's cleared carry subtracts one additional pixel here.
        p.y = wrap8(shot.start_y / 256U - (noise(3) & FF6_ROM_VALUE_WORLD_JUDGMENT_SPAWN_Y_MASK_0) -
                    (FF6_ROM_VALUE_WORLD_JUDGMENT_SPAWN_Y_BASE_0 + 1U));
        p.x = static_cast<std::uint16_t>(int(shot.start_x / 256U) +
            (shot.reverse ? -FF6_ROM_VALUE_WORLD_JUDGMENT_SPAWN_X_0 : FF6_ROM_VALUE_WORLD_JUDGMENT_SPAWN_X_0));
        p.phase = 1;
    }
    shot.first = static_cast<std::uint8_t>(shot.picture.size() - shot.first);
    const unsigned remaining = FF6_ROM_VALUE_WORLD_JUDGMENT_DURATION_0 - shot.frame,
                   target = remaining < FF6_ROM_VALUE_WORLD_JUDGMENT_FADE_REMAINING_0 ? remaining * 2 : 15;
    for (unsigned i = 0; i < 2; ++i) {
        if (shot.brightness < target) ++shot.brightness;
        else if (shot.brightness > target) --shot.brightness;
    }
    shot.finished = remaining == 0;
    return cue;
}
} // namespace ff6
