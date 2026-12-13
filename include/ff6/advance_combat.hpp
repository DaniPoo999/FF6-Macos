#pragma once
#include "ff6/content.hpp"

namespace ff6 {
// Only these columns differ between the shared BZ6E and US Rev 1 rows.
// Keep the original identities, presentation and spell/summon bank boundary.
inline constexpr std::string_view advance_combat_resource = "mod_gba_combat_v1";
inline constexpr std::string_view advance_combat_hash =
    "bc579ea42201497ea12625fc29be95327d2da28434d7c6379ac49faacb2602fb";
struct AdvanceCombat {
    static constexpr std::size_t monsters = 384, spells = 54;
    static constexpr std::size_t spell_offset = monsters * 3;
    static constexpr std::size_t size = spell_offset + spells * 2;
    explicit AdvanceCombat(const ContentPack& pack) : bytes(pack.get(advance_combat_resource)) {
        if (bytes.size() != size)
            throw std::invalid_argument("Invalid Advance combat properties");
    }
    ByteView monster(std::size_t id) const { return slice(bytes.first(spell_offset), id * 3, 3); }
    ByteView spell(std::size_t id) const { return slice(bytes.subspan(spell_offset), id * 2, 2); }
private:
    ByteView bytes;
};
} // namespace ff6
