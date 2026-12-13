#pragma once
#include "ff6/bytes.hpp"
#include <map>
#include <string_view>

namespace ff6 {
inline constexpr std::string_view advance_dialogue_resource = "mod_gba_dialogue_v1";
inline constexpr std::string_view advance_dialogue_hash =
    "08e071354bb70d68ff9f21d4395c8a155f1e25b6e9ec56a5167d6e1d129518ae";

// Field message keys retain their 13-bit cartridge identity. Window flags
// remain with the event. The field layout compiler supplies native glyphs.
struct AdvanceFieldMessage {
    std::string text;
    unsigned choices = 0;
};
using AdvanceDialogue = std::map<std::uint16_t, AdvanceFieldMessage>;
Bytes extract_advance_dialogue(ByteView gba);
AdvanceDialogue decode_advance_dialogue(ByteView resource);
} // namespace ff6
