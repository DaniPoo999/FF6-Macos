#pragma once
#include "ff6/bytes.hpp"
#include <array>
#include <string>
#include <string_view>

namespace ff6 {
inline constexpr std::string_view advance_battle_dialogue_resource = "mod_gba_battle_dialogue_v1";
inline constexpr std::string_view advance_battle_dialogue_hash =
    "5e1d20526d1ca59b83c6c9badbd25904ae00656efe486455c632383ff05fd9cb";

// Each line break, including the end of the last line, is a timed pause.
// The native message owner reflows long lines against the selected font.
struct AdvanceBattleDialogue {
    static constexpr unsigned first = 0x8d;
    std::array<std::string, 19> messages;
};
Bytes extract_advance_battle_dialogue(ByteView gba);
AdvanceBattleDialogue decode_advance_battle_dialogue(ByteView resource);
} // namespace ff6
