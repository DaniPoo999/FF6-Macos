#include "ff6/battle_effects.hpp"
#include <algorithm>
#include <stdexcept>

namespace ff6 {
const std::array<Rgb555, 16>& BattleAttackAnimation::effect_colors(BattleEffectLayer layer,
                                                                 bool base) const {
    const auto owner = static_cast<unsigned>(layer);
    if (owner >= 3)
        throw std::invalid_argument("Effect colors require a sprite, foreground or overlay plane");
    if (const auto& image = images_[owner])
        return base ? image->base_colors : image->colors;
    return base ? imageless_base_colors_[owner] : imageless_colors_[owner];
}
void BattleEffectColorOffset::update(std::uint8_t parameter, bool relative, bool subtraction) {
    unsigned value = parameter & 31U;
    if (relative) {
        // The original takes ONE previous component (red, then green, then
        // blue), adjusts it, and assigns that value to every selected channel.
        // This differs from independently incrementing all selected channels.
        if (!(parameter & 224U))
            throw std::invalid_argument("Relative palette offset needs a selected color channel");
        const auto first = parameter & 128U ? 0U : parameter & 64U ? 1U : 2U;
        const int delta = int(parameter & 15U) * ((parameter & 16U) ? -1 : 1);
        value = static_cast<unsigned>(std::clamp(int(channels[first]) + delta, 0, 31));
    } else
        channels = {};
    for (unsigned i = 0; i < 3; ++i)
        if (parameter & (128U >> i))
            channels[i] = static_cast<std::uint8_t>(value);
    subtract = subtraction;
}
Rgb555 BattleEffectColorOffset::apply(Rgb555 color) const {
    unsigned out = 0;
    for (unsigned i = 0; i < 3; ++i) {
        const int base = (color >> (i * 5U)) & 31U;
        const int value = std::clamp(base + int(channels[i]) * (subtract ? -1 : 1), 0, 31);
        out |= static_cast<unsigned>(value) << (i * 5U);
    }
    return static_cast<Rgb555>(out);
}
bool BattleAttackAnimation::palette_command(std::uint8_t command, std::uint8_t parameter,
                                            bool resuming) {
    unsigned owner = 0;
    bool relative = false, subtract = false;
    switch (command) {
    case 0xb1:
        subtract = true;
        break;
    case 0xb2:
        break;
    case 0xb7:
        relative = true;
        break;
    case 0xb8:
        relative = subtract = true;
        break;
    case 0xcc:
        owner = 1;
        subtract = true;
        break;
    case 0xcd:
        owner = 1;
        break;
    // Follow the code's IncPal/DecPal destinations, not the reversed CE comment.
    case 0xce:
        owner = 1;
        relative = true;
        break;
    case 0xcf:
        owner = 1;
        relative = subtract = true;
        break;
    case 0xaa:
        owner = 2;
        subtract = true;
        break;
    case 0xab:
        owner = 2;
        break;
    case 0xb3:
        owner = 2;
        relative = true;
        break;
    case 0xb4:
        owner = 2;
        relative = subtract = true;
        break;
    case 0xaf:
        owner = 3;
        subtract = true;
        break;
    case 0xb0:
        owner = 3;
        break;
    case 0xb5:
        owner = 3;
        relative = true;
        break;
    case 0xb6:
        owner = 3;
        relative = subtract = true;
        break;
    case 0x80: // Extended 80/80, relative subtraction in three DecPal calls.
        owner = 5;
        relative = subtract = true;
        break;
    case 0xb9:
    case 0xba:
    case 0xbb:
    case 0xbc:
        owner = 5;
        relative = command == 0xbb || command == 0xbc;
        subtract = command == 0xb9 || command == 0xbc;
        break;
    case 0xfb:
    case 0xfc:
    case 0xfd:
    case 0xfe:
        owner = 4;
        relative = command == 0xfd || command == 0xfe;
        subtract = command == 0xfb || command == 0xfe;
        break;
    default:
        return false;
    }
    auto& offset = color_offsets_[owner];
    // IncPal/DecPal both visit every selected color, even when its resulting
    // components stay unchanged. Keep this preceding work for a later mask,
    // gradient or wave; do not turn a palette command into a fitted delay.
    // C1/EB48/EB66 + FCAC/FD13, shortest per-component clamp paths only.
    // BG1 also updates eight colors in the following background bank. Those
    // writes still cost work even when no current image uses that second bank.
    constexpr std::array<unsigned, 6> color_counts{16, 24, 4, 48, 64, 48};
    const unsigned colors = owner == 4 && subtract ? 48U : color_counts[owner];
    const bool separate_monster_banks = command == 0x80;
    const unsigned batches = owner == 1 ? 2U : owner == 4 ? 4U : separate_monster_banks ? 3U : 1U;
    const auto write_monsters = [&](const BattleEffectColorOffset& change, unsigned banks) {
        for (unsigned bank = 0; bank < banks; ++bank)
            for (unsigned i = 0; i < 16; ++i)
                context_.monster_colors[bank][i] = change.apply(base_monster_colors_[bank][i]);
    };
    if (!resuming) {
        if (colors >= 48)
            begin_display_work();
        const auto start = std::max(wave_work_, unsigned{raster_floor_} * wave_line);
        accrue_update_work(colors * 142U - batches, colors * 34U);
        if (wave_work_) {
            // C1/FCAC and FD13 take a shorter path when a channel
            // saturates. Evaluate the requested offset against the same
            // base banks as rendering, without committing it on a wait.
            auto next = offset;
            next.update(parameter, relative, subtract);
            unsigned clipped = 0;
            const auto count_clips = [&](const auto& bank, unsigned count) {
                for (unsigned i = 0; i < count; ++i)
                    for (unsigned c = 0; c < 3; ++c) {
                        const unsigned value = (bank[i] >> (5U * c)) & 31U;
                        clipped += subtract ? value < next.channels[c] : value + next.channels[c] > 31;
                    }
            };
            if (owner < 3) {
                const auto& base = effect_colors(static_cast<BattleEffectLayer>(owner), true);
                count_clips(base, owner == 1 ? 16U : colors);
                if (owner == 1)
                    count_clips(secondary_base_colors_, 8);
            } else if (owner == 3) {
                // A blank scene can omit banks. Keep the full cost for unknown colors.
                for (unsigned i = 0; i < 3 && i < base_battlefield_colors_.size(); ++i)
                    count_clips(base_battlefield_colors_[i], 16);
            } else if (owner == 4) {
                for (unsigned i = 0; i < 4; ++i)
                    count_clips(base_character_colors_[i], colors / 4);
            } else {
                for (unsigned i = 0; i < 3; ++i)
                    count_clips(base_monster_colors_[i], 16);
            }
            // Relative commands find the first selected channel, clamp
            // and merge the offset once before any bank visits (C1/EABB).
            const unsigned setup = (relative ? 1200U : 0U) + 660U * batches;
            charge_wave_work(126U * colors - 42U * clipped + setup);
        }
        // A bank can still be in preparation at the
        // next display. Do not apply a relative adjustment twice on resume.
        if (interrupt_wave_work()) {
            // C1/CA62 (Rev 1) calls DecPal separately for banks 8, 9 and
            // 10. Show each bank as a unit once its write starts. The ROM
            // can display a partially updated bank mid-fade. Keep the
            // retained relative offset unchanged until the command resumes.
            if (separate_monster_banks && start < wave_boundary) {
                const auto elapsed = wave_boundary - start;
                const auto started = 1U + (elapsed - 1U) * batches / (wave_work_ - start);
                auto next = offset;
                next.update(parameter, relative, subtract);
                write_monsters(next, started);
            }
            palette_build_pending_ = std::array{command, parameter};
            return true;
        }
    }
    offset.update(parameter, relative, subtract);
    if (owner == 1 && copied_background_base_)
        for (unsigned i = 0; i < 16; ++i)
            (*copied_background_colors_)[i] = offset.apply((*copied_background_base_)[i]);
    if (owner < 3) {
        auto& colors = images_[owner] ? images_[owner]->colors : imageless_colors_[owner];
        const auto& base = effect_colors(static_cast<BattleEffectLayer>(owner), true);
        // US Advance 080ADE2A and 080ADE92 process a full overlay palette,
        // including the supplemental four-bit summon transfers.
        for (unsigned i = 0; i < (owner == 2 && !definition_.advance_kind ? 4U : 16U); ++i)
            colors[i] = offset.apply(base[i]);
    }
    if (owner == 1)
        for (unsigned i = 0; i < 8; ++i)
            secondary_colors_[i] = offset.apply(secondary_base_colors_[i]);
    if (owner == 3)
        for (unsigned bank = 0; bank < base_battlefield_colors_.size(); ++bank)
            for (unsigned i = 0; i < 16; ++i)
                context_.battlefield_colors[bank][i] = offset.apply(base_battlefield_colors_[bank][i]);
    if (owner == 4) {
        // FB/FC/FD/FE operate on all four character banks, regardless of actor
        // visibility. DecPal writes only twelve colors; IncPal writes sixteen.
        // Both read CopyPal's animation-start snapshot, not the previous fade.
        for (unsigned bank = 0; bank < 4; ++bank)
            for (unsigned i = 0; i < (subtract ? 12U : 16U); ++i)
                context_.character_colors[bank][i] = offset.apply(base_character_colors_[bank][i]);
    }
    if (owner == 5) {
        // All three banks use CopyPal's snapshot. Palette
        // aliases follow each monster's selected bank, independently of targets
        // and of the temporary effect-palette substitution (bank 11).
        write_monsters(offset, 3);
    }
    return true;
}
BattleActorPaletteOverrides BattleAttackAnimation::actor_palettes(
    const BattleAttackAnimation* published_selection) const {
    BattleActorPaletteOverrides out;
    const auto& selection = published_selection ? *published_selection : *this;
    if (!selection.complete_ && selection.monster_palette_shift_)
        for (unsigned i = 0; i < 6; ++i) {
            const auto bank = (selection.context_.monster_styles[i].palette + selection.monster_palette_shift_) & 7U;
            if (bank < 4)
                throw std::invalid_argument("Shifted monster palette has no character bank owner");
            out[i + 4] = context_.character_colors[bank - 4];
        }
    if (!selection.complete_ && images_[0])
        for (unsigned i = 0; i < 10; ++i)
            if (selection.recolored_targets_[i])
                out[i] = images_[0]->colors;
    return out;
}
} // namespace ff6
