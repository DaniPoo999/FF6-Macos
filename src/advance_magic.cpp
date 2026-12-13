#include "ff6/advance_magic.hpp"
#include "ff6/advance.hpp"
#include <bitset>

namespace ff6 {
AdvanceMagicOrder advance_magic_order(const std::array<std::uint8_t, 54>& native,
                                      const std::array<std::uint8_t, 3>& categories) {
    // Keep the player's configured family order. The extra entries follow
    // the last common spell of their category, preserving catalog order.
    constexpr std::array<unsigned, 3> last{23, 44, 53};
    std::array<std::uint8_t, 54> ids{};
    std::bitset<54> used;
    for (std::uint8_t id = 0; id < native.size(); ++id) {
        const auto pos = native[id];
        if (pos >= ids.size() || used.test(pos))
            throw std::invalid_argument("Invalid native magic order");
        used.set(pos);
        ids[pos] = id;
    }
    AdvanceMagicOrder result{};
    std::uint8_t next = 0;
    for (const auto id : ids) {
        result[id] = next++;
        for (std::size_t extra = 0; extra < categories.size(); ++extra) {
            if (categories[extra] >= last.size())
                throw std::invalid_argument("Invalid Advance spell category");
            if (last[categories[extra]] == id)
                result[native.size() + extra] = next++;
        }
    }
    return result;
}

namespace {
// US Thumb F53E4 selects separate 14-byte summon and 11-byte learning
// records by the same ID. F5508 uses a different 14-byte bank for spells.
// Those base addresses are the literals at F5404, F5408 and F551C.
constexpr std::size_t teaching = 0x62a480, spell_bank = 0x62bc34, summon_bank = 0x62ca34;
constexpr std::size_t teaching_stride = 11, effect_stride = 14;
constexpr auto esper_count = std::tuple_size_v<decltype(AdvanceMagic::espers)>;
constexpr auto spell_count = std::tuple_size_v<decltype(AdvanceMagic::spells)>;
constexpr auto summon_count = std::tuple_size_v<decltype(AdvanceMagic::summons)>;
constexpr auto variant_count = std::tuple_size_v<decltype(AdvanceMagic::variants)>;
constexpr auto resource_size = esper_count * teaching_stride +
                               (spell_count + summon_count) * effect_stride + variant_count * 3;
static_assert(esper_count + variant_count == summon_count);
static_assert(teaching + (AdvanceMagic::first_esper + esper_count) * teaching_stride == 0x62a5d5);
static_assert(summon_bank + (AdvanceMagic::first_esper + summon_count) * effect_stride == 0x62cc1e);

BattleMagicEffect effect(ByteView row) {
    // Keep the entire status mask, including high bits. A GBA special index
    // must still be dispatched in the context of its own attack bank.
    if (row[7] > 1 || (row[9] != 255 && row[9] > 91))
        throw std::invalid_argument("Invalid Advance magic effect");
    return {row[0], row[1], row[2], row[3], row[4], row[6], row[7], row[8],
            row[9], read32(row, 10), row[5]};
}
std::uint8_t local_action(std::uint32_t id) {
    if (id < AdvanceMagic::first_esper || id >= AdvanceMagic::first_esper + summon_count)
        throw std::invalid_argument("Invalid Advance summon action");
    return static_cast<std::uint8_t>(id - AdvanceMagic::first_esper);
}
} // namespace

std::size_t AdvanceMagic::choose_summon(std::size_t owner,
                                        const std::function<std::uint8_t()>& draw) const {
    if (owner >= espers.size()) throw std::invalid_argument("Invalid Advance summon owner");
    auto action = owner;
    std::optional<std::uint8_t> roll;
    for (const auto& variant : variants) {
        if (variant.owner != owner) continue;
        if (!roll) roll = draw();
        if (*roll < variant.threshold) break;
        action = variant.action;
    }
    return action;
}

AdvanceMagic decode_advance_magic(ByteView resource) {
    if (resource.size() != resource_size)
        throw std::invalid_argument("Invalid Advance magic resource size");
    AdvanceMagic out{};
    std::array<bool, spell_count> taught{};
    for (auto& esper : out.espers) {
        bool ended = false;
        for (std::size_t i = 0; i < esper.rates.size(); ++i) {
            const auto rate = resource[2 * i], id = resource[2 * i + 1];
            if (id == 255) {
                ended = true;
                if (rate) throw std::invalid_argument("Invalid empty Advance teaching slot");
            } else {
                if (ended || !rate || id >= AdvanceMagic::first_spell + spell_count)
                    throw std::invalid_argument("Invalid Advance teaching spell");
                if (id >= AdvanceMagic::first_spell)
                    taught[id - AdvanceMagic::first_spell] = true;
            }
            esper.rates[i] = rate;
            esper.spells[i] = id;
        }
        esper.bonus = resource[10];
        if (esper.bonus != 255 && esper.bonus > 16)
            throw std::invalid_argument("Invalid Advance Esper level bonus");
        resource = resource.subspan(teaching_stride);
    }
    for (bool known : taught)
        if (!known) throw std::invalid_argument("Unreachable Advance magic spell");
    auto decode_bank = [&](auto& bank) {
        for (auto& entry : bank) {
            entry = effect(resource.first(effect_stride));
            resource = resource.subspan(effect_stride);
        }
    };
    decode_bank(out.spells);
    decode_bank(out.summons);
    std::array<std::uint8_t, esper_count> last{};
    std::array<bool, summon_count> assigned{};
    for (auto& variant : out.variants) {
        variant = {resource[0], resource[1], resource[2]};
        if (variant.owner >= esper_count || variant.threshold <= last[variant.owner] ||
            variant.action < esper_count || variant.action >= summon_count || assigned[variant.action])
            throw std::invalid_argument("Invalid Advance summon variant");
        last[variant.owner] = variant.threshold;
        assigned[variant.action] = true;
        resource = resource.subspan(3);
    }
    return out;
}

Bytes extract_advance_magic(ByteView gba) {
    if (gba.size() != advance_rom_size)
        throw std::invalid_argument("Invalid Advance ROM size");
    Bytes resource;
    resource.reserve(resource_size);
    append(resource, slice(gba, teaching + teaching_stride * AdvanceMagic::first_esper,
                           teaching_stride * esper_count));
    append(resource, slice(gba, spell_bank + effect_stride * AdvanceMagic::first_spell,
                           effect_stride * spell_count));
    append(resource, slice(gba, summon_bank + effect_stride * AdvanceMagic::first_esper,
                           effect_stride * summon_count));
    // US Thumb 90A3A..90B78 compares a single draw with literal thresholds.
    // Convert the selected MOVS r0,#imm operands to local IDs. The pack
    // contains only semantic triples, with no code or addresses.
    constexpr std::array<std::size_t, variant_count> choices{0x90aa6, 0x90b1e, 0x90b62, 0x90b56};
    for (std::size_t i = 0; i < choices.size(); ++i) {
        const auto choice = read16(gba, choices[i]);
        const auto threshold = read32(gba, 0x90b40 + 4 * i);
        if ((choice & 0xff00U) != 0x2000U || threshold > 255)
            throw std::invalid_argument("Invalid Advance summon selector");
        resource.push_back(local_action(read32(gba, i ? 0x90b3c : 0x90b38)));
        resource.push_back(static_cast<std::uint8_t>(threshold));
        resource.push_back(local_action(choice & 0xffU));
    }
    if (hex(sha256(resource)) != advance_magic_hash)
        throw std::invalid_argument("Unexpected Advance magic data");
    decode_advance_magic(resource);
    return resource;
}
const BattleMagicEffect& advance_magic_effect(const AdvanceMagic& data, const BattleQueuedCommand& cast) {
    const auto id = std::size_t{cast.attack};
    if (cast.bank == BattleAttackBank::advance_magic && (cast.command == 2 || cast.command == 23) &&
        id >= AdvanceMagic::first_spell && id - AdvanceMagic::first_spell < data.spells.size())
        return data.spells[id - AdvanceMagic::first_spell];
    if (cast.bank == BattleAttackBank::advance_summon && cast.command == 25 &&
        id >= AdvanceMagic::first_esper && id - AdvanceMagic::first_esper < data.summons.size())
        return data.summons[id - AdvanceMagic::first_esper];
    throw std::invalid_argument("Invalid Advance magic command, attack or bank");
}
} // namespace ff6
