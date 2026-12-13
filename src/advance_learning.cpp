#include "ff6/advance_learning.hpp"
#include <algorithm>
#include "rom-materials/battle_reward_attribute_cap.macros.inc"

namespace ff6 {
namespace {
constexpr auto base_count = std::tuple_size_v<EsperData>;
constexpr auto total = base_count + std::tuple_size_v<AdvanceEspers>;
} // namespace

bool grant_advance_esper(AdvanceProgress& progress, std::uint8_t local_id) {
    if (!progress.requires_adventures || local_id >= progress.espers_owned.size() ||
        progress.espers_owned[local_id]) return false;
    progress.espers_owned.set(local_id);
    return true;
}

bool owns_esper(const Roster& roster, const AdvanceProgress* extra, std::uint8_t id) {
    if (id < base_count) return roster.espers_owned & (1U << id);
    return id < total && extra && extra->requires_adventures && extra->espers_owned[id - base_count];
}

std::optional<std::uint8_t> equipped_esper(const Roster& roster, const AdvanceProgress* extra,
                                           std::uint8_t slot) {
    const auto base = roster.characters.at(slot).esper;
    if (extra && extra->requires_adventures && extra->equipped_espers[slot]) {
        const auto id = *extra->equipped_espers[slot];
        if (base || id >= extra->espers_owned.size() || !extra->espers_owned[id])
            throw std::invalid_argument("Invalid Advance Esper equipment");
        return static_cast<std::uint8_t>(base_count + id);
    }
    return base;
}

bool equip_esper(Roster& roster, AdvanceProgress* extra, std::uint8_t slot,
                  std::optional<std::uint8_t> id) {
    auto& c = roster.characters.at(slot);
    if (!c.properties || *c.properties >= roster.abilities.magic.size()) return false;
    if (id) {
        if (!owns_esper(roster, extra, *id)) return false;
        for (std::uint8_t i = 0; i < roster.characters.size(); ++i)
            if (i != slot && equipped_esper(roster, extra, i) == id) return false;
    }
    c.esper = id && *id < base_count ? id : std::nullopt;
    if (extra && extra->requires_adventures) {
        auto& current = extra->equipped_espers[slot];
        if (id && *id >= base_count) current = static_cast<std::uint8_t>(*id - base_count);
        else current.reset();
    }
    return true;
}

const Esper* active_esper(const Roster& roster, const AdvanceProgress* extra, std::uint8_t slot,
                          const EsperData& base, const std::optional<AdvanceEspers>& added) {
    const auto id = equipped_esper(roster, extra, slot);
    if (!id) return nullptr;
    if (*id < base_count) return &base[*id];
    if (!added) throw std::invalid_argument("Missing Advance Esper data");
    return &added->at(*id - base_count);
}

bool learn_magic_points(std::uint8_t& value, std::uint8_t rate, std::uint8_t ap) {
    if (!rate || value == 255) return false;
    // C2/604B and US Advance 08097050 retain the low byte. Victory consumes the
    // pending mastery marker once, after item, Esper and natural learning.
    const auto sum = unsigned{value} + wrap8(unsigned{rate} * ap);
    value = sum >= 100 ? 128 : static_cast<std::uint8_t>(sum);
    return true;
}

bool learn_esper_magic(const Esper& esper, std::uint8_t ap, std::array<std::uint8_t, 54>& magic,
                       std::array<std::uint8_t, 3>* extra) {
    bool active = false;
    for (std::size_t i = 0; i < esper.spells.size(); ++i) {
        const auto id = esper.spells[i];
        if (id == 255 || !esper.rates[i]) continue;
        if (id >= magic.size() && (!extra || id - magic.size() >= extra->size()))
            throw std::invalid_argument("Invalid Esper teaching spell");
        auto& value = id < magic.size() ? magic[id] : (*extra)[id - magic.size()];
        active |= learn_magic_points(value, esper.rates[i], ap);
    }
    return active;
}

void apply_esper_bonus(Character& character, std::uint8_t bonus, unsigned& hp, unsigned& mp) {
    // C2/6170: bonuses multiply this level's growth, never the accumulated stat.
    if (bonus < 6) {
        auto& growth = bonus < 3 ? hp : mp;
        constexpr unsigned fraction[] = {
#include "rom-materials/esper_growth_fractions.inc"
        };
        growth += std::max(1U, (growth * fraction[bonus % 3]) >> 8U);
    } else if (bonus == 6) hp *= 2;
    else if (bonus >= 9 && bonus <= 16) {
        auto& stat = character.attributes[(bonus - 9) / 2];
        stat = static_cast<std::uint8_t>(std::min(unsigned{FF6_ROM_VALUE_BATTLE_REWARD_ATTRIBUTE_CAP_0},
                                               unsigned{stat} + 1U + ((bonus - 9U) & 1U)));
    } else if (bonus != 7 && bonus != 8 && bonus != 255)
        throw std::invalid_argument("Invalid Esper level bonus");
}
} // namespace ff6
