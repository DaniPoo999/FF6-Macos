#include "ff6/advance_battle_dialogue.hpp"
#include "ff6/advance.hpp"
#include "advance_text.hpp"

namespace ff6 {
namespace {
void require(bool valid) {
    if (!valid) throw std::invalid_argument("Invalid Advance monster dialogue");
}
}

Bytes extract_advance_battle_dialogue(ByteView gba) {
    // US monster captions follow the special attack names in field TEXT.
    // F3 callers at 72C6D1 and 72C41B bound the new dialogue range.
    constexpr auto first = AdvanceBattleDialogue::first;
    constexpr auto size = std::tuple_size_v<decltype(AdvanceBattleDialogue::messages)>;
    constexpr std::size_t base = 0xe65;
    require(gba.size() == advance_rom_size &&
            read32(gba, 0x108a88) == 0x08000000U + AdvanceText::text_base &&
            gba[0x72c6d1] == 0xf3 && read16(gba, 0x72c6d2) == first &&
            gba[0x72c41b] == 0xf3 && read16(gba, 0x72c41c) == first + size - 1);
    const AdvanceText table(gba);
    Bytes out;
    for (unsigned id = first; id < first + size; ++id) {
        const auto raw = table.entry(base + id);
        // In every new entry C4 B6 precedes a newline or the end. Shared
        // entries (e.g. 89, 8B, 8C) use it where the SNES font stream waits.
        require(raw.size() > 5 && read32(raw, raw.size() - 5) == 0x8fc4b6c4 && raw.back() == 14);
        out.push_back(wrap8(id));
        const auto length = out.size();
        out.push_back(0);
        for (std::size_t at = 0; at < raw.size() - 5;) {
            if (raw[at] == 0xc4) {
                require(at + 4 < raw.size() - 5 && read32(raw, at) == 0x8ec4b6c4);
                out.push_back('\n');
                at += 4;
            } else {
                out.push_back(static_cast<std::uint8_t>(table.glyph(raw[at++])));
            }
        }
        require(out.size() - length - 1 <= 255);
        out[length] = static_cast<std::uint8_t>(out.size() - length - 1);
    }
    require(hex(sha256(out)) == advance_battle_dialogue_hash);
    return out;
}

AdvanceBattleDialogue decode_advance_battle_dialogue(ByteView resource) {
    AdvanceBattleDialogue result;
    require(hex(sha256(resource)) == advance_battle_dialogue_hash);
    unsigned id = AdvanceBattleDialogue::first;
    for (auto& message : result.messages) {
        require(resource.size() >= 2 && resource[0] == id++ && resource[1]);
        const auto row = slice(resource, 2, resource[1]);
        message.assign(row.begin(), row.end());
        resource = resource.subspan(2 + row.size());
    }
    require(resource.empty());
    return result;
}
} // namespace ff6
