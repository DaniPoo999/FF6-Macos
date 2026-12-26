#include "rom-materials/battle_mask_blob_phase_small.macros.inc"
#include "rom-materials/battle_mask_blob_phase_other.macros.inc"
#include "rom-materials/battle_mask_blob_wave_rates.macros.inc"
#include "rom-materials/battle_mask_blob_amplitude_big.macros.inc"
#include "rom-materials/battle_mask_blob_amplitude_small.macros.inc"
#include "rom-materials/battle_mask_blob_amplitude_slimer.macros.inc"
#include "rom-materials/battle_mask_bio_phase_step.macros.inc"
#include "rom-materials/battle_mask_bio_row_step.macros.inc"
#include "rom-materials/battle_mask_left_move_guard.macros.inc"
#include "rom-materials/battle_mask_left_edge.macros.inc"
#include "rom-materials/battle_mask_right_edge.macros.inc"
#include "rom-materials/battle_mask_aperture_half_rows.macros.inc"
#include "ff6/battle_effects.hpp"
#include <algorithm>
#include <cstdlib>
#include <stdexcept>
#include "rom-materials/battle_triangle_flat_phases.macros.inc"
#include "rom-materials/battle_triangle_spatial_phases.macros.inc"

namespace ff6 {
namespace {
struct CircleOutline {
    std::vector<std::uint8_t> octant, rows;
    unsigned contractions = 0, extensions = 0;
};
CircleOutline circle_outline(std::uint8_t radius) {
    CircleOutline result;
    std::uint8_t error = radius, previous = 255, extent = radius, row = 0;
    while (extent >= row) {
        result.octant.push_back(extent);
        const auto delta = wrap8(unsigned{row} * 2U - 1U);
        ++row;
        error = wrap8(unsigned{error} - delta);
        if (error >= previous) {
            --extent;
            error = wrap8(unsigned{error} + unsigned{extent} * 2U);
            ++result.contractions;
        }
        previous = error;
    }
    result.rows = result.octant;
    extent = wrap8(unsigned{result.octant.back()} - 1U);
    for (std::size_t i = result.octant.size() - 1; i > 0; --i) {
        if (result.octant[i] != result.octant[i - 1]) {
            result.rows.push_back(extent);
            ++result.extensions;
        }
        extent = wrap8(unsigned{extent} - 1U);
    }
    return result;
}
bool pulsing_mask(std::uint8_t shape) {
    return shape == 2 || shape == 5 || shape == 8;
}
std::uint8_t outline_radius(const BattleEffectLibrary& library, const BattleEffectMask& mask) {
    const auto radius = static_cast<std::uint8_t>(mask.radius & 127U);
    if (!pulsing_mask(mask.shape))
        return radius;
    return wrap8(static_cast<unsigned>(int{radius} +
        scale_battle_effect_sine8(library, mask.phase, radius)));
}
}
unsigned BattleAttackAnimation::character_refresh_work(DisplayUse use) const {
    const auto slots = context_.actor_work.refreshed_slots;
    // Keep fractional rows for sampling. A normal C1/369F refresh
    // adds about 11.5 rows, rounded up in the wave scheduling budget.
    const unsigned per_pose = context_.magitek ? 9U * wave_line :
        use == DisplayUse::direct_band ? 23U * wave_line / 2U : 12U * wave_line;
    unsigned work = 0;
    for (unsigned i = 0; i < context_.characters.size(); ++i) {
        const bool refresh = slots ? (*slots & (1U << i)) != 0 :
            !context_.hide_characters && (context_.characters[i].counter & 7U) == 0;
        if (context_.control.visible[i] && refresh)
            work += per_pose;
    }
    return work;
}
unsigned BattleAttackAnimation::wave_display_work(bool copy_mask, DisplayUse use) const {
    const bool pending = use == DisplayUse::preview;
    const bool direct = use == DisplayUse::direct_band;
    // C1/0A16..0D40 includes scroll publication, transfers and preparing
    // actors. A wave writer can resume only after that work. Rounded line
    // equivalents from the Rev 1 display intervals (BATTLE_EFFECT_RASTER.md).
    // C1/26A7 sets up each draw, then C1/26E5 visits every piece.
    // Count the same selections as compose(), including the summon slots.
    unsigned visits = 0;
    for (unsigned i = 0; images_[0] && i < tasks_.size(); ++i) {
        const auto cells = sprite_pieces(i);
        if (!cells.empty())
            visits += 1U + static_cast<unsigned>(cells.size());
    }
    const bool foreground = scrolling_[0].pattern == BattleScrollPattern::wave32;
    const auto& clock = context_.effect_clock;
    // C1/05A1 transfers a plane only if there is a new image and its
    // upload is enabled. A gradient preview sees the next publication.
    unsigned uploads = 0;
    if (pending) {
        for (unsigned i = 0; i < pending_backgrounds_.size(); ++i)
            uploads += pending_backgrounds_[i].has_value() && !hold_image_[i + 1];
    } else {
        for (const auto& transfer : effect_image_transfers_)
            uploads += transfer.bytes;
        uploads /= 512U;
    }
    // C1/28F5 visits the four character groups and admitted monsters.
    // Each group checks its configured slots twice (front and back),
    // even for an empty slot. Round the paired scan to whole lines.
    unsigned slots = 4U * sprite_task_count(false);
    for (unsigned i = 0; i < context_.shown_monsters.size(); ++i)
        if (context_.shown_monsters[i] && context_.control.monster_visible[i])
            slots += sprite_task_count(true);
    // Preparing a visible party and copying the foreground scroll table
    // are independent. Overlay masks can still have a visible party.
    const unsigned base = context_.hide_characters ? 47U : 65U;
    unsigned work = wave_line * (base + (foreground ? 6U : 0U) +
        (copy_mask ? 13U : 0U) + (foreground ? 8U : 7U) * uploads +
        (slots + 1U) / 3U) + visits * (wave_line * 3U / 4U);
    // C1/0CBC..0D03 services input and menu text even on a display
    // interrupt inside a writer. C1/B53D can also draw the active marker.
    if (clock.menu_open) {
        const bool marker = !context_.hide_characters && !context_.hide_character_indicator;
        work += wave_line * (marker ? 4U : 3U);
    }
    // C1/0A16 rotates the character upload. The separate armor strips
    // come from the preceding preparation. C1/369F refreshes changed
    // poses as well as a periodic slot, with fewer tiles in Magitek.
    if (!context_.hide_characters) {
        // C1/0A16 transfers the current slot and C1/2DD0 prepares
        // its successor before the display counter rotates. Only a
        // prediction for a resumed writer needs the following display.
        const auto slot = (pending ? clock.transfer : picture_transfer_) & 3U;
        const bool armor = context_.actor_work.refreshed_slots ? context_.actor_work.armor_upload :
            context_.magitek && context_.control.visible[slot];
        work += wave_line * (armor ? 10U : 6U);
        // C1/2DD0 copies the next palette unconditionally. Do not
        // apply the sparse wave budget to a visible color boundary.
        if (!direct && !context_.control.visible[(slot + 1U) & 3U])
            work -= wave_line;
        work += character_refresh_work(use);
    }
    // C2/AD65 transfers the last formatted HP row once, even when the
    // display arrives partway through a writer. Previewing is non-consuming.
    // Static passes have no wave to carry the transfer flag. C1/44BB
    // has advanced twice since the preceding row was prepared, so
    // an odd current phase includes that transfer on this display.
    const bool prior_hp = direct && after_task_wait_ && !clock.hold_hp && (clock.readout & 1U);
    if (hp_transfer_pending_ || prior_hp)
        work += wave_line * 5U / 4U;
    return work;
}
void BattleAttackAnimation::begin_wave_picture() {
    // C1/C6A1 enters directly on the first pass. Only the loop back via
    // C1/022A visits the party readout. A display interruption can also
    // resume the same pass, without another wait.
    picture_transfer_ = context_.effect_clock.transfer;
    after_task_wait_ = frames_ != 0 && !pass_started_;
    // Once a heavy writer joins the pass, keep sampling display work
    // before rotating the upload and character counters. A new picture
    // carries only interrupted work, never the previous picture's total.
    const bool active = wave_work_ != 0;
    wave_work_ = 0;
    if (presentation_timing_ && !picture_work_ && !raster_timing_ &&
        (active || wave_remaining_ || palette_build_pending_ || copied_mask_ ||
         mask_build_pending_ != MaskBuild::none ||
         (scrolling_[0].pattern == BattleScrollPattern::wave32 && mask_.configured) ||
         scrolling_[2].pattern == BattleScrollPattern::wave32)) {
        wave_work_ = wave_display_work(copied_mask_) + wave_remaining_;
        hp_transfer_pending_ = false;
        // Only a new task pass pays the post-WaitFrame work (C1/0232).
        if (!pass_started_)
            charge_post_wait_work();
    } else {
        hp_transfer_pending_ = false;
    }
    if (presentation_timing_ && (frames_ || pass_started_)) {
        auto& clock = context_.effect_clock;
        ++clock.transfer;
        if (!context_.hide_characters)
            for (unsigned i = 0; i < context_.characters.size(); ++i)
                if (context_.control.visible[i])
                    ++context_.characters[i].counter;
    }
    copied_mask_ = false;
    wave_remaining_ = 0;
}
BattleAttackAnimation::PostWaitWork BattleAttackAnimation::post_wait_work(DisplayUse use) const {
    PostWaitWork work;
    // C1/44BB samples the HP row before increment, but draws
    // the next gauge. Empty rows do not format a number or gauge.
    const auto phase = (context_.effect_clock.readout + 7U) & 7U;
    const auto& visible = context_.control.visible;
    // The readout retains temporarily hidden party members.
    // Isolated presentations may supply only a visibility mask.
    const auto& party = context_.character_identities;
    const auto members = std::count_if(party.begin(), party.end(),
        [](const auto& actor) { return actor.has_value(); });
    const auto rows = static_cast<unsigned>(members ? members :
        std::count(visible.begin(), visible.end(), true));
    const bool gauge = context_.effect_clock.gauge < rows;
    const bool menu = context_.effect_clock.menu_open;
    // For a direct band keep the observed WaitFrame intervals separate
    // from the rounded upper estimates used to schedule wave publication.
    const bool direct = use == DisplayUse::direct_band;
    unsigned lines = (direct ? 16U : 17U) + (menu ? 0U : 1U) + (gauge ? 1U : 0U);
    // The branch before C1/C77B skips sorting for static draw order.
    // Use the same ties, passes and exchanges as actor publication, but
    // leave the live ordering and monster masks to the scene owner.
    if (!context_.control.fixed_draw_order) {
        BattleDrawOrder order;
        stage_battle_draw_order(order, context_.anchors);
        work.clocks += order.preparation_work.fast_rom_clocks;
    }
    // C2/BF53 clears or redraws a countdown on every fourth
    // WaitFrame. Its pre-increment phase zero accompanies gauge 1.
    if (context_.effect_clock.gauge == 1)
        lines += 4U;
    if (!context_.effect_clock.hold_hp) {
        if (!(phase & 1U)) {
            if (phase / 2U < rows)
                work.clocks += direct ? 19U * wave_line / 2U : 10U * wave_line;
            else
                lines += 7U;
        } else {
            work.hp_transfer = true;
            if (phase == 7)
                lines += 13U;
        }
    }
    // The same or adjacent battle clock skips the expensive
    // counter visit at C2/111B. A long pause admits only one visit.
    // This estimate never advances the actual combat state.
    const auto previous = context_.effect_clock.previous_time;
    const auto now = wrap8(context_.presentation_tick);
    if (wrap8(unsigned{now} - previous) > 1U) {
        work.counter_visit = true;
        work.clocks += direct ? 7U * wave_line / 2U : 4U * wave_line;
    }
    work.clocks += lines * wave_line;
    return work;
}
void BattleAttackAnimation::charge_post_wait_work() {
    const auto work = post_wait_work();
    if (work.hp_transfer)
        hp_transfer_pending_ = true;
    if (work.counter_visit)
        context_.effect_clock.previous_time = wrap8(context_.presentation_tick);
    charge_wave_work(work.clocks);
}
void BattleAttackAnimation::begin_display_work() {
    if (wave_work_ || !presentation_timing_ || picture_work_ || raster_timing_)
        return;
    // A large bank or moving outline may be the first expensive writer
    // on a previously static plane. Include work already done in this
    // picture. A barrier is an absolute floor, not another delay.
    wave_work_ = wave_display_work(false);
    if (!raster_floor_) {
        charge_post_wait_work();
        charge_wave_work(update_work_floor_);
    } else {
        wave_work_ = std::max(wave_work_, update_work_floor_ / 1364U * wave_line);
    }
}
void BattleAttackAnimation::charge_wave_work(unsigned clocks) {
    if (wave_work_)
        wave_work_ = std::max(wave_work_, unsigned{raster_floor_} * wave_line) + clocks;
}
bool BattleAttackAnimation::interrupt_wave_work() {
    if (wave_work_ < wave_boundary)
        return false;
    wave_remaining_ = wave_work_ - wave_boundary;
    return true;
}
void BattleAttackAnimation::accrue_update_work(unsigned cycles, unsigned slow_bytes) {
    if (!presentation_timing_ || picture_work_ || raster_timing_)
        return;
    constexpr unsigned line_clocks = 1364, boundary = 225 * line_clocks;
    const unsigned start = std::max(update_work_floor_, unsigned{raster_floor_} * line_clocks);
    auto end = std::uint64_t{start} + 6U * std::uint64_t{cycles} + 2U * slow_bytes;
    charge_wave_work(6U * cycles + 2U * slow_bytes);
    // Exclude display interruptions, transfers and sampling. Even this
    // optimistic bound can require a presentation boundary; a shorter bound
    // never proves that the original work actually fitted in one picture.
    update_work_floor_ = static_cast<unsigned>(std::min(end, std::uint64_t{boundary + 1}));
}
bool BattleAttackAnimation::update_crosses_picture(unsigned cycles, unsigned slow_bytes) {
    accrue_update_work(cycles, slow_bytes);
    return interrupt_wave_work() || (presentation_timing_ && !picture_work_ && !raster_timing_ &&
                                    update_work_floor_ > 225U * 1364U);
}
bool BattleAttackAnimation::mask_crosses_picture() {
    if (!presentation_timing_ || picture_work_ || raster_timing_)
        return false;
    const auto radius = static_cast<std::uint8_t>(mask_.radius & 127U);
    if (!radius)
        return false;
    // A standalone operation after a scanline barrier has a known start.
    // Keep its minimum bound unless another writer shares this picture.
    if (!raster_floor_)
        begin_display_work();
    const unsigned copied = std::min(256U, 279U - unsigned{mask_.y});
    const unsigned padding = mask_.y > 128 ? unsigned{mask_.y} - 128U : 0U;
    unsigned cycles = 32U * 57U - 1U + (copied - 1U) * 35U +
                      (padding ? (padding - 1U) * 20U : 0U);
    unsigned slow = 512U + (copied - 1U) * 4U;
    if (mask_.shape == 0 || mask_.shape == 1) {
        // C2/D925 constructs the first octant; C2/D777/D7AD generate paired
        // edges; D879 completes the outline. Count semantic loop iterations,
        // using the shortest clipping/sine paths and omitting setup/tails.
        const auto outline = circle_outline(radius);
        const auto count = static_cast<unsigned>(outline.octant.size());
        cycles += count * 53U + outline.contractions * 20U +
                  count * (mask_.shape == 1 ? 158U : 60U) +
                  (count - 1U) * 21U + outline.extensions * 49U;
        slow += count * (mask_.shape == 1 ? 30U : 10U) + outline.extensions * 8U;
        // Include setup, clipping branches and the variable signed-sine
        // path in the estimate only. They are omitted from the proof above.
        charge_wave_work(3150U + count * (mask_.shape == 1 ? 36U : 12U));
    } else if (mask_.shape == 6 || mask_.shape == 7) {
        // C2/D6ED skips odd rows on both edges. C2/D559 skips only
        // the lower odd rows. Both still construct the whole octant.
        const auto outline = circle_outline(radius);
        const auto count = static_cast<unsigned>(outline.octant.size());
        const bool upper = mask_.shape == 7;
        const auto extra = 53U * count + 20U * outline.contractions + 21U * (count - 1U) +
            (upper ? 69U : 44U) * count + (upper ? 54U : 37U) * outline.extensions;
        charge_wave_work(4U * wave_line + 6U * extra);
    } else if (pulsing_mask(mask_.shape) || mask_.shape == 4) {
        // Keep this estimate separate from the minimum clear and copy work.
        // Resuming an interrupted build commits the geometry and phase once.
        const auto outline = circle_outline(outline_radius(*library_, mask_));
        const auto count = static_cast<unsigned>(outline.octant.size());
        const auto extensions = outline.extensions;
        unsigned extra = 53U * count + 20U * outline.contractions + 21U * (count - 1U);
        unsigned buffers = 0;
        if (mask_.shape == 4) {
            // C2/D627 duplicates both edges of each vertical oval row.
            extra += 104U * count + 88U * extensions;
            buffers = 16U * count + 12U * extensions;
            charge_wave_work(4U * wave_line);
        } else {
            // C2/D81E constructs widths before C2/DA2D visits all 256
            // rows. Only rows with a width pay for the sine and clipping.
            // The upper index wraps at 128 and only the first 128 lower
            // rows reach the projection buffer, as in update_mask().
            const auto rows = std::min<std::size_t>(128, outline.rows.size());
            unsigned occupied = 0;
            for (std::size_t i = 0; i < rows; ++i) {
                const auto upper = i + 128 < outline.rows.size() ? i + 128 : i;
                occupied += outline.rows[upper] != 0 ? 1U : 0U;
                occupied += outline.rows[i] != 0 ? 1U : 0U;
            }
            extra += 45U * count + 35U * extensions + 28U * 256U + 104U * occupied;
            buffers = 7U * count + 6U * extensions + 6U * 256U + 20U * occupied;
            charge_wave_work(5U * wave_line);
        }
        charge_wave_work(6U * extra + 2U * buffers);
    }
    return update_crosses_picture(cycles, slow);
}
void BattleAttackAnimation::update_triangle(bool spatial, bool resumed) {
    if (!triangle_.configured)
        throw std::invalid_argument("Triangle mask requires initialized geometry");
    // The spatial variant follows three unequal orbits, including an elliptical
    // third vertex. Both variants use the same integer edge rasterizer.
    constexpr std::array<std::array<unsigned, 2>, 3> flat{{
        {0, FF6_ROM_VALUE_BATTLE_TRIANGLE_FLAT_PHASES_0},
        {FF6_ROM_VALUE_BATTLE_TRIANGLE_FLAT_PHASES_1, FF6_ROM_VALUE_BATTLE_TRIANGLE_FLAT_PHASES_2},
        {FF6_ROM_VALUE_BATTLE_TRIANGLE_FLAT_PHASES_3, FF6_ROM_VALUE_BATTLE_TRIANGLE_FLAT_PHASES_4}
    }};
    constexpr std::array<std::array<unsigned, 2>, 3> tilted{{
        {0, FF6_ROM_VALUE_BATTLE_TRIANGLE_SPATIAL_PHASES_0},
        {FF6_ROM_VALUE_BATTLE_TRIANGLE_SPATIAL_PHASES_1, FF6_ROM_VALUE_BATTLE_TRIANGLE_SPATIAL_PHASES_2},
        {FF6_ROM_VALUE_BATTLE_TRIANGLE_SPATIAL_PHASES_3, FF6_ROM_VALUE_BATTLE_TRIANGLE_SPATIAL_PHASES_4}
    }};
    const auto& offsets = spatial ? tilted : flat;
    const auto phase = spatial ? wrap8(unsigned{triangle_.phase} ^ 255U) : triangle_.phase;
    struct Vertex {
        std::uint8_t x, y;
    };
    std::array<Vertex, 3> vertices{};
    for (unsigned i = 0; i < vertices.size(); ++i) {
        const auto coordinate = [&](unsigned offset) {
            return wrap8(static_cast<unsigned>(128 + scale_battle_effect_sine8(
                *library_, wrap8(unsigned{phase} + offset), triangle_.size)));
        };
        vertices[i] = {coordinate(offsets[i][0]), coordinate(offsets[i][1])};
    }
    // Preserve tie selection before ordering the two remaining vertices by X.
    // A generic polygon sort changes the one-pixel edges of small triangles.
    unsigned first = 2;
    if (vertices[0].y <= vertices[1].y && vertices[0].y <= vertices[2].y)
        first = 0;
    else if (vertices[0].y > vertices[1].y && vertices[1].y < vertices[2].y)
        first = 1;
    const auto top = vertices[first];
    auto left = vertices[(first + 1) % 3], right = vertices[(first + 2) % 3];
    if (left.x > right.x)
        std::swap(left, right);
    std::array<BattleMaskSpan, 256> outline;
    outline.fill({255, 0}); // Encoded inclusive edges, initially closed.
    unsigned rows = 0, increments = 0;
    const auto edge = [&](Vertex from, Vertex to, bool left_edge) {
        const unsigned height = unsigned{to.y} - from.y;
        if (!height)
            return;
        rows += height;
        const int direction = to.x < from.x ? -1 : 1;
        const unsigned width = static_cast<unsigned>(std::abs(int{to.x} - from.x));
        auto x = from.x;
        auto remainder = static_cast<std::uint8_t>(width);
        for (unsigned row = from.y; row < to.y; ++row) {
            // Sample after the first horizontal increment. The retained
            // remainder is a byte; widening its accumulation changes steep
            // clipped outlines at large sizes.
            increments += remainder / height;
            x = wrap8(static_cast<unsigned>(int{x} + direction * int(remainder / height)));
            remainder = wrap8(remainder % height + width);
            const int translated = int{x} + triangle_.x - 128;
            auto value = static_cast<std::uint8_t>(
                translated >= FF6_ROM_VALUE_BATTLE_MASK_LEFT_EDGE_0 + 1 && translated < FF6_ROM_VALUE_BATTLE_MASK_RIGHT_EDGE_0 + 1 ? translated : triangle_.x < 128 ? FF6_ROM_VALUE_BATTLE_MASK_LEFT_EDGE_0 : FF6_ROM_VALUE_BATTLE_MASK_RIGHT_EDGE_0);
            auto& span = outline[row];
            if (left_edge) {
                if (value == span.right)
                    value = wrap8(unsigned{value} + 1U);
                span.left = value;
            } else {
                if (value == span.left)
                    value = wrap8(unsigned{value} - 1U);
                span.right = value;
            }
        }
    };
    edge(top, left, true);
    edge(top, right, false);
    if (left.y > right.y)
        edge(right, left, false);
    else
        edge(left, right, true);

    if (!resumed) {
        // C2/DA71..DC19 uses the same clear and projection as a circle,
        // plus three vertex transforms and a variable walk along each edge.
        // Defer all visible changes until the entire outline is ready.
        begin_display_work();
        charge_wave_work(60U * wave_line + 450U * rows + 105U * increments);
        if (interrupt_wave_work()) {
            mask_build_pending_ = spatial ? MaskBuild::spatial : MaskBuild::flat;
            return;
        }
    }
    raster_event(BattleEffectRasterOperation::mask);
    mask_.y = triangle_.y;
    mask_.published = true;
    mask_pending_ = true;
    for (unsigned row = 0; row < mask_.rows.size(); ++row) {
        const int source = int(row) + 128 - triangle_.y;
        auto span = BattleMaskSpan{255, 0};
        if (source >= 0 && source < int(outline.size()))
            span = outline[static_cast<unsigned>(source)];
        else if (source < 0 && mask_.shape == 3)
            span = outline.front();
        // Rendering uses an exclusive right edge; timed publication retains
        // even the closed edge values. A zero-size triangle publishes empty,
        // unlike a zero-radius circle, which leaves the old mask visible.
        ++span.right;
        mask_publication_rows_[row] = span;
        mask_.rows[row] = span.left < span.right ? span : BattleMaskSpan{};
    }
}
void BattleAttackAnimation::select_mask_shape(std::uint8_t shape) {
    if (shape > 8)
        throw std::invalid_argument("Unimplemented animation mask shape " + std::to_string(shape));
    mask_.shape = shape;
}
void BattleAttackAnimation::move_mask(std::uint8_t x, std::uint8_t y, std::uint8_t radius) {
    // A6/A9 use byte wrapping followed by unsigned upper limits. Only X has
    // the special negative-step guard; a mathematical clamp would differ.
    if (x < 128 || mask_.x >= FF6_ROM_VALUE_BATTLE_MASK_LEFT_MOVE_GUARD_0)
        mask_.x = std::min(wrap8(unsigned{mask_.x} + x), mask_.final_x);
    mask_.y = std::min(wrap8(unsigned{mask_.y} + y), mask_.final_y);
    mask_.radius = std::min(wrap8(unsigned{mask_.radius} + radius), mask_.final_radius);
}
void BattleAttackAnimation::update_mask() {
    auto radius = static_cast<std::uint8_t>(mask_.radius & 127U);
    // UpdateCircle clears its scratch outline but returns before publication
    // at zero. The previously displayed mask survives this particular update.
    if (!radius)
        return;
    select_mask_shape(mask_.shape);
    const bool blob = pulsing_mask(mask_.shape);
    if (blob) {
        // Blob size pulses before outline construction; its horizontal wave
        // advances separately afterward and traverses even the empty rows.
        radius = outline_radius(*library_, mask_);
        mask_.phase = wrap8(unsigned{mask_.phase} + (mask_.shape == 5 ? FF6_ROM_VALUE_BATTLE_MASK_BLOB_PHASE_SMALL_0 : FF6_ROM_VALUE_BATTLE_MASK_BLOB_PHASE_OTHER_0));
    }
    // Keep geometry and its work bound on the same integer outline algorithm.
    // Byte wrapping is observable in the original edges at small radii.
    const auto construction = circle_outline(radius);
    const auto& octant = construction.octant;
    const auto& outline = construction.rows;
    struct OutlineRow {
        std::uint8_t width, center;
    };
    std::vector<OutlineRow> half;
    auto center = mask_.x;
    auto phase = mask_.phase;
    if (mask_.shape == 1) {
        mask_.phase = wrap8(unsigned{mask_.phase} + FF6_ROM_VALUE_BATTLE_MASK_BIO_PHASE_STEP_0);
        phase = mask_.phase;
    }
    for (std::size_t i = 0; i < outline.size(); ++i) {
        if (mask_.shape == 6 && i % 2 != 0)
            continue;
        // Bio Blast samples its wave only along the first octant. The outer
        // completion keeps the last center; it does not continue the sine.
        // Centers wrap as bytes before the edges saturate to the battlefield.
        if (mask_.shape == 1 && i < octant.size()) {
            phase = wrap8(unsigned{phase} + FF6_ROM_VALUE_BATTLE_MASK_BIO_ROW_STEP_0);
            center = wrap8(static_cast<std::uint32_t>(
                int{mask_.x} + scale_battle_effect_sine8(*library_, phase, mask_.speed)));
        }
        half.push_back({outline[i], center});
        if (mask_.shape == 4)
            half.push_back({outline[i], center});
    }
    // Vertical ovals can exceed 128 rows per half (Kirin). Their upward
    // outline uses a byte index: outer rows replace earlier inner rows after
    // wrapping. Only the first 128 downward rows reach the published outline.
    // Preserve that asymmetric shape rather than extending an ideal ellipse.
    std::array<std::optional<OutlineRow>, 128> above{}, below{};
    for (std::size_t i = 0; i < half.size(); ++i) {
        above[i & 127U] = half[i];
        // Ultima keeps every upper row but publishes only even outline rows
        // below the center. It is deliberately not a symmetric ellipse.
        const auto lower = mask_.shape == 7 ? i / 2 : i;
        if (lower < below.size() && (mask_.shape != 7 || i % 2 == 0))
            below[lower] = half[i];
    }
    raster_event(BattleEffectRasterOperation::mask);
    mask_.rows.fill({});
    mask_.published = true;
    mask_pending_ = true;
    const auto span = [&](OutlineRow row, unsigned y) -> BattleMaskSpan {
        if (blob) {
            if (!row.width)
                return {0, 1}; // The source skips horizontal translation for an empty width.
            const auto source_row = wrap8(y + 128U - mask_.y);
            const auto wave_phase = wrap8(unsigned{mask_.phase} +
                (unsigned{source_row} + 1U) * (mask_.shape == 5 ? FF6_ROM_VALUE_BATTLE_MASK_BLOB_WAVE_RATES_2 : FF6_ROM_VALUE_BATTLE_MASK_BLOB_WAVE_RATES_0));
            const std::uint8_t amplitude = mask_.shape == 2 ? FF6_ROM_VALUE_BATTLE_MASK_BLOB_AMPLITUDE_BIG_0 : mask_.shape == 5 ? FF6_ROM_VALUE_BATTLE_MASK_BLOB_AMPLITUDE_SMALL_0 : FF6_ROM_VALUE_BATTLE_MASK_BLOB_AMPLITUDE_SLIMER_0;
            row.center = wrap8(static_cast<unsigned>(int{mask_.x} +
                scale_battle_effect_sine8(*library_, wave_phase, amplitude)));
        }
        const int left=int{row.center}-int{row.width},right=int{row.center}+int{row.width}+1;
        return {static_cast<std::uint16_t>(std::max(FF6_ROM_VALUE_BATTLE_MASK_LEFT_EDGE_0,left)),
                static_cast<std::uint16_t>(std::min(FF6_ROM_VALUE_BATTLE_MASK_RIGHT_EDGE_0+1,right)),
                static_cast<std::int16_t>(left),static_cast<std::int16_t>(right)};
    };
    for (unsigned y = 0; y < mask_.rows.size(); ++y) {
        // Paired middle rows are y-1 and y, as in the original outline.
        const unsigned distance = y < mask_.y ? unsigned{mask_.y} - y - 1 : y - mask_.y;
        if (mask_.shape == 3 && y < mask_.y)
            mask_.rows[y] = span(half.front(), y);
        else if (distance < above.size()) {
            const auto width = (y < mask_.y ? above : below)[distance];
            if (width)
                mask_.rows[y] = span(*width, y);
        }
        auto& edge = mask_.rows[y];
        // Keep real stored edges for timed publication even when the complete
        // span is empty. A new left edge can expose the retained old right edge.
        mask_publication_rows_[y] = edge == BattleMaskSpan{} ? BattleMaskSpan{255, 1} : edge;
        if (edge.left > edge.right) {
            edge.left=0;edge.right=0; // keep the separate signed aperture geometry
        }
    }
}
void BattleAttackAnimation::open_mask(std::uint8_t inset) {
    // 80/59 writes symmetric rows about the boundary between rows 75/76.
    // Zero deliberately means fully open. Values beyond 76 do not describe
    // the bounded loop used by the game and are rejected.
    if (inset > FF6_ROM_VALUE_BATTLE_MASK_APERTURE_HALF_ROWS_0)
        throw std::invalid_argument("Animation mask inset exceeds battlefield height");
    raster_event(BattleEffectRasterOperation::mask);
    mask_.published = true;
    mask_pending_ = true;
    for (unsigned y = 0; y < mask_.rows.size(); ++y) {
        mask_.rows[y] = y >= inset && y <= FF6_ROM_VALUE_BATTLE_MASK_APERTURE_HALF_ROWS_0 * 2U - 1U - inset ? BattleMaskSpan{FF6_ROM_VALUE_BATTLE_MASK_LEFT_EDGE_0,FF6_ROM_VALUE_BATTLE_MASK_RIGHT_EDGE_0+1U,std::int16_t{-512},std::int16_t{768}} : BattleMaskSpan{};
        mask_publication_rows_[y] =
            mask_.rows[y] == BattleMaskSpan{} ? BattleMaskSpan{255, 1} : mask_.rows[y];
    }
}
} // namespace ff6
