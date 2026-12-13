#pragma once
#include "ff6/bytes.hpp"
#include <array>
#include <optional>
#include <string_view>

namespace ff6 {
inline constexpr std::string_view advance_credit_resource = "mod_gba_credit_v1";
inline constexpr std::string_view advance_credit_hash =
    "4b8f45aa8bd27d2a662d20f66752d281e96437285b27edfefbd1913923f763cd";

// Formation rules are operands decoded from the supplied cartridge, never
// executable bytes. Monsters retain their full catalog IDs, including bosses.
struct AdvanceCredit {
    struct Rule {
        std::uint16_t formation;
        std::uint8_t forced_slots; // Six bits, most significant slot first.
        std::optional<std::uint16_t> first_monster;
    };
    std::array<Rule, 14> victory{};
    std::array<Rule, 2> special{};
    std::uint16_t final_formation = 0;
    std::array<std::uint16_t, 9> prior_tiers{};
};
Bytes extract_advance_credit(ByteView gba);
AdvanceCredit decode_advance_credit(ByteView resource);
} // namespace ff6
