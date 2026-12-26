#include "rom-materials/effect_spiral_bounds.macros.inc"
#include "rom-materials/effect_arrival_padding.macros.inc"
#include "rom-materials/effect_homing_cadence.macros.inc"
#include "rom-materials/effect_spiral_cadence.macros.inc"
#include "rom-materials/effect_steering_limit.macros.inc"
#include "ff6/battle_effects.hpp"
#include "rom-materials/battle_boomerang_lift.macros.inc"
#include "rom-materials/battle_boomerang_phase.macros.inc"
#include "rom-materials/battle_character_jump_height.macros.inc"
#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace ff6 {
BattleSineSample sample_battle_sine8(const BattleEffectLibrary& library, std::uint8_t phase,
                                      std::uint8_t radius) {
    const unsigned value = library.sine[phase];
    const unsigned product = (value & 128U ? value ^ 255U : value) * radius;
    const int sign = value & 128U ? -1 : 1;
    return {sign * static_cast<int>(product >> 8U),
            static_cast<std::int16_t>(sign * static_cast<int>(product & 255U))};
}
int scale_battle_effect_sine8(const BattleEffectLibrary& library, std::uint8_t phase,
                              std::uint8_t radius) {
    return sample_battle_sine8(library, phase, radius).pixels;
}
BattleEffectVector measure_battle_effect_vector(const BattleEffectLibrary& library, std::uint8_t x0,
                                                std::uint8_t y0, std::uint8_t x1, std::uint8_t y1) {
    const int dx = int{x1} - x0, dy = int{y1} - y0;
    const auto width = static_cast<unsigned>(std::abs(dx));
    const auto height = static_cast<unsigned>(std::abs(dy));
    const auto cell = (height / 8) * 32 + width / 8;
    return {battle_vector_angle(library.angles, {x0, y0}, {x1, y1}), static_cast<std::uint8_t>(width),
            library.distances[cell]};
}
int scale_battle_effect_sine(const BattleEffectLibrary& library, std::uint8_t phase,
                             std::uint16_t radius) {
    return battle_sine16(library.sine16, phase, radius);
}
std::optional<BattleSteeringStep> BattleSteering::advance(const BattleEffectLibrary& library,
    BattleAnimationPoint from, BattleAnimationPoint target, std::uint8_t& angle,
    std::uint8_t speed, bool character) {
    // Linked C1/DBA2 and C1/E843 turn before testing for arrival. The next
    // turn is always measured from the integer endpoint of this step.
    const auto coordinate = [](std::uint16_t value) {
        return value & 256U ? std::uint8_t{255} : wrap8(value);
    };
    const auto aim = [&](BattleAnimationPoint point, std::uint8_t& heading) {
        const auto vector = measure_battle_effect_vector(library, coordinate(point.x),
            coordinate(point.y), wrap8(target.x), wrap8(target.y));
        const auto difference = wrap8(unsigned{vector.angle} - heading);
        const bool negative = difference >= 128;
        const auto turn = std::min(negative ? wrap8(0U - difference) : difference, limit);
        heading = wrap8(unsigned{heading} + (negative ? 256U - turn : turn));
        return vector.length >= wrap8(unsigned{speed} + FF6_ROM_VALUE_EFFECT_ARRIVAL_PADDING_0);
    };
    const auto velocity = [&](std::uint8_t heading) {
        return BattleSteeringStep{
            scale_battle_effect_sine(library, wrap8(unsigned{heading} + 64U), speed),
            scale_battle_effect_sine(library, heading, speed)};
    };
    const bool moving = aim(from, angle);
    if (limit < FF6_ROM_VALUE_EFFECT_STEERING_LIMIT_0 && !(++ticks & (character ? FF6_ROM_VALUE_EFFECT_SPIRAL_CADENCE_0 : FF6_ROM_VALUE_EFFECT_HOMING_CADENCE_0))) ++limit;
    if (!moving) return std::nullopt;
    auto step = velocity(angle);
    const auto translate = [](std::uint16_t p, int delta) {
        return wrap16(static_cast<std::uint32_t>(int{p} + delta));
    };
    const BattleAnimationPoint end{translate(from.x, step.dx), translate(from.y, step.dy)};
    const auto outside = [](std::uint16_t p) { return (p & 511U) < FF6_ROM_VALUE_EFFECT_SPIRAL_BOUNDS_1 || (p & 511U) >= FF6_ROM_VALUE_EFFECT_SPIRAL_BOUNDS_0; };
    if (character && (outside(end.x) || outside(end.y))) limit = 255;

    // Only round a bend between two continuing steps. Sample the outgoing
    // tangent with a local heading, without advancing the clock or script.
    // The correction is a quarter of the change in velocity, bounded to
    // half a pixel per axis. Straight runs, stops and reversals stay sharp.
    auto heading = angle;
    if (aim(end, heading)) {
        const auto next = velocity(heading);
        if (step.dx * next.dx + step.dy * next.dy > 0) {
            const auto corner = [](int change) {
                return static_cast<std::int16_t>(std::clamp(change, -2, 2) * 64);
            };
            step.motion = {corner(next.dx - step.dx), corner(next.dy - step.dy)};
        }
    }
    return step;
}
void BattleAttackAnimation::set_vector(BattleEffectTask& task, std::uint8_t x0, std::uint8_t y0,
                                       std::uint8_t x1, std::uint8_t y1) {
    if (task.character_line)
        throw std::invalid_argument("Character-line to projectile motion remains unowned");
    const auto vector = measure_battle_effect_vector(*library_, x0, y0, x1, y1);
    task.vector_angle = vector.angle;
    task.vector_dx = vector.horizontal_distance;
    task.vector_length = vector.length;
    task.radius = 0;
}
void BattleAttackAnimation::move_vector(BattleEffectTask& task) const {
    if (task.character_line)
        throw std::invalid_argument("Character-line projection reuse remains unowned");
    const auto x = sample_battle_sine(library_->sine16, wrap8(unsigned{task.vector_angle} + 64U), task.radius);
    const auto y = sample_battle_sine(library_->sine16, task.vector_angle, task.radius);
    task.script.offset = {wrap16(static_cast<std::uint32_t>(x.pixels)),
                          wrap16(static_cast<std::uint32_t>(y.pixels))};
    task.offset_motion = {x.fraction, y.fraction};
}
void BattleAttackAnimation::move_boomerang(BattleEffectTask& task) const {
    // C1/FB30 rounds twice, first when selecting the radius and again
    // when projecting it. Project the discarded radius in 1/256-pixel
    // units too, leaving the integer radius and offsets intact.
    const auto radius = sample_battle_sine(library_->sine16, task.motion_phase, task.vector_length);
    task.radius = wrap16(static_cast<std::uint32_t>(radius.pixels));
    move_vector(task);
    const auto radial = [&](std::uint8_t direction) {
        const auto magnitude = static_cast<std::uint16_t>(std::abs(radius.fraction));
        const int projected = scale_battle_effect_sine(*library_, direction, magnitude);
        return radius.fraction < 0 ? -projected : projected;
    };
    const auto phase = wrap8((unsigned{task.motion_phase} + 64U) * 2U + unsigned{FF6_ROM_VALUE_BATTLE_BOOMERANG_PHASE_0});
    const auto arc = sample_battle_sine(library_->sine16, phase, FF6_ROM_VALUE_BATTLE_BOOMERANG_LIFT_0);
    task.script.offset.y = wrap16(static_cast<std::uint32_t>(int{task.script.offset.y} + arc.pixels));
    task.offset_motion.x = static_cast<std::int16_t>(
        task.offset_motion.x + radial(wrap8(unsigned{task.vector_angle} + 64U)));
    task.offset_motion.y = static_cast<std::int16_t>(
        task.offset_motion.y + radial(task.vector_angle) + arc.fraction);
}
bool BattleAttackAnimation::move_character_jump(BattleEffectTask& task, std::uint8_t speed,
                                                bool backwards) {
    if (task.script.attacker >= 4 || speed == 0)
        throw std::invalid_argument("Character jump needs a character and nonzero speed");
    move_vector(task);
    auto& pose = context_.characters[task.script.attacker];
    pose.offset_x = task.script.offset.x;
    pose.offset_y = task.script.offset.y;
    // CalcThreadVecPos samples before advancing. Its reciprocal is truncated
    // first, then the LOW product word supplies the phase's high byte. The
    // original divide-by-zero result is FFFF, including coincident endpoints.
    const unsigned divisor = std::min<unsigned>(task.vector_length, 255);
    const unsigned reciprocal = divisor ? 65535U / divisor : 65535U;
    const auto phase = static_cast<std::uint8_t>(
        128U + (((unsigned{wrap8(task.radius)} * reciprocal) >> 8U) & 255U) / 2U);
    const auto arc = sample_battle_sine(library_->sine16, phase, FF6_ROM_VALUE_BATTLE_CHARACTER_JUMP_HEIGHT_0);
    pose.jump_y = wrap16(static_cast<std::uint32_t>(arc.pixels));
    const auto return_radius = wrap16(unsigned{task.radius} + 65536U - speed);
    const bool finished =
        backwards ? (return_radius & 32768U) != 0 : task.radius >= task.vector_length;
    if (backwards || !finished)
        task.radius = backwards ? return_radius : wrap16(unsigned{task.radius} + speed);
    if (finished) {
        pose.jump_y = 0;
        if (backwards)
            pose.offset_x = pose.offset_y = 0;
        // The thread retains its last projected offset on both completion
        // paths, independently of the character's reset return position.
    } else {
        task.script.offset.y = wrap16(unsigned{task.script.offset.y} + pose.jump_y);
        task.offset_motion.y = static_cast<std::int16_t>(task.offset_motion.y + arc.fraction);
    }
    pose.motion = finished && backwards ? SpriteMotion{} : task.offset_motion;
    return finished;
}
} // namespace ff6
