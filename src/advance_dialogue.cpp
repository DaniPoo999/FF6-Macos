#include "ff6/advance_dialogue.hpp"
#include "ff6/advance.hpp"
#include "advance_text.hpp"
#include <array>

namespace ff6 {
namespace {
// US field scripts at 7A0000. Follow one call per supplemental key. The
// hunter and auction have repeated calls, including a common closing line.
constexpr std::array<std::size_t, 160> calls{
    // Port rumor, crossing, desert hunter and desert pickup.
    0x32865, 0x32a55, 0x32a7d, 0x32b24, 0x32b3c, 0x32b4f,
    0x32b9b, 0x32b9e, 0x32ba1, 0x32bb3, 0x32bc0, 0x32bd8,
    // Escaped espers, Jidoor auction hint, bids and closing.
    0x327c3, 0x327c6, 0x31401, 0x31407, 0x3140a, 0x31c17,
    0x31c2e, 0x31c35, 0x31c40, 0x31c43, 0x31c57, 0x31c5a,
    0x31c69, 0x31c80, 0x31c83, 0x31c8e, 0x31ca5, 0x31cb4,
    0x31ccb, 0x31ce2, 0x31cf4, 0x31d28, 0x31d3b, 0x31de7,
    // Coliseum challenger and reward.
    0x32743, 0x32746, 0x32749, 0x3275a, 0x327a7,
    // Stone Tablet, Den puzzles, seals, dragons and rewards.
    0x2ea62, 0x2ea66, 0x2ea69, 0x2ea6c, 0x2ea6f, 0x2edad, 0x2f0fe,
    0x2f108, 0x2f112, 0x2f11c, 0x2f126, 0x2f130, 0x2f13a, 0x2f144,
    0x2f5cc, 0x2f62c, 0x2f64d, 0x2f6c1, 0x2f701, 0x2fac1, 0x2fb54,
    0x2fb61, 0x2fc91, 0x2fd15, 0x2fd29, 0x2fd72, 0x2fd89, 0x3018a,
    0x301dc, 0x301df, 0x3020e, 0x30211, 0x30214, 0x30245, 0x3026b,
    0x3028b, 0x3032f, 0x30350, 0x303e4, 0x30485, 0x304ac, 0x304bb,
    0x304bf, 0x304d0, 0x304de, 0x304ec, 0x304fa, 0x30508, 0x30513,
    0x3051e, 0x30529, 0x30534, 0x3053f, 0x3054a, 0x30555, 0x30560,
    0x3056b, 0x30576, 0x30581, 0x3058c, 0x305ac, 0x305b3, 0x305ba,
    0x305c1, 0x305c8, 0x305cf, 0x305d6, 0x305dd, 0x305e4, 0x305eb,
    0x305f2, 0x305f9, 0x30600, 0x30607, 0x3060e, 0x30615, 0x3061c,
    0x30623, 0x3062a, 0x30631, 0x30638, 0x3063f, 0x30646, 0x30649,
    0x30655, 0x30665, 0x30675, 0x30685, 0x30881, 0x308fa, 0x30f62,
    0x3111b, 0x3111e, 0x31121, 0x31161, 0x31164, 0x31167, 0x3116a,
    0x3116d, 0x31171, 0x31174, 0x31177, 0x3117a, 0x311d5, 0x311ea,
    0x312af, 0x31352,
    // Shrine entrance, invitation, rules, withdrawal and first clear.
    0x2ef7b, 0x32e0e, 0x32e11, 0x32e14, 0x32e22, 0x32e25,
    0x32e28, 0x32e3d, 0x32e40, 0x32e43, 0x32e46, 0x32fb9};
constexpr std::size_t event_base = 0x7a0000;

void require(bool valid) {
    if (!valid) throw std::invalid_argument("Invalid Advance field dialogue");
}

std::string field_text(const AdvanceText& table, std::uint16_t id) {
    auto raw = table.entry(id);
    require(raw.size() > 3 && read16(raw, raw.size() - 3) == 0x8fc4 && raw.back() == 0x0e);
    raw = raw.first(raw.size() - 3);
    std::string text;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const auto code = raw[i];
        if (code == 0xc9 && i + 1 < raw.size() && raw[i + 1] == 0x9f) {
            text.push_back('"');
            ++i;
            continue;
        }
        if (code != 0xc4 && code != 0xc5) {
            text.push_back(table.glyph(code));
            continue;
        }
        require(i + 1 < raw.size());
        const auto command = read16(raw, i++);
        if (command == 0x8ec4) {
            // Reflow GBA-width lines on the narrower SNES canvas. Retain
            // the leading reward inset, centered rows and sentence breaks.
            // The menu compiler places each choice on a fresh line.
            const auto next = i + 2 < raw.size() ? read16(raw, i + 1) : 0;
            if (next == 0xb9c4) continue;
            const bool hard = next == 0x80c5 || text.empty() || text.back() == '!' ||
                              text.back() == '?';
            text.push_back(hard ? '\n' : ' ');
        } else if (command == 0xb5c4) {
            // Same short pause as native dialogue 0xAA7 (token 0x10).
            text += "<WAIT00>";
        } else if (command == 0xb8c4) {
            text += "<P>";
        } else if (command == 0xb9c4) {
            text += "<CHOICE>";
        } else if (command == 0x82c5 && text.empty() && id == 0xc4a) {
            // Four stone choices fill a single native four-line window.
            continue;
        } else if (command == 0x80c5) {
            text += "<CT>";
        } else {
            throw std::invalid_argument("Unsupported Advance dialogue control");
        }
    }
    return text;
}

bool letter(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
           std::string_view("!?-.,' \"").find(c) != std::string_view::npos;
}

// The three bid prompts are stand-alone pairs of parenthesized choices.
// Each B6 dispatch has exactly two destinations, in display order.
unsigned validate(std::string_view text) {
    const auto at = text.find("<CHOICE>");
    // The attendant's three answers occupy a new page after the question.
    // Keep the page break so the native cursor cannot land on the question.
    const bool separate = at != text.npos && text.substr(0, at).ends_with("<P>") &&
                          text.substr(at).starts_with("<CHOICE> (");
    if (separate) {
        require(validate(text.substr(0, at - 3)) == 0);
        text.remove_prefix(at);
    }
    if (!separate && at != text.npos && !text.substr(at).starts_with("<CHOICE> (")) {
        if (at) validate(text.substr(0, at));
        text.remove_prefix(at);
        unsigned choices = 0;
        while (text.starts_with("<CHOICE> ")) {
            text.remove_prefix(9);
            const auto option = text.substr(0, text.find("<CHOICE>"));
            require(!option.empty());
            for (const auto c : option) require(letter(c));
            text.remove_prefix(option.size());
            ++choices;
        }
        require(text.empty() && choices >= 2 && choices <= 4);
        return choices;
    }
    if (text.starts_with("<CHOICE>")) {
        unsigned choices = 0;
        constexpr std::string_view prefix = "<CHOICE> (";
        while (text.starts_with(prefix)) {
            text.remove_prefix(prefix.size());
            const auto end = text.find(')');
            require(end != text.npos && end > 0);
            for (const auto c : text.substr(0, end)) require(letter(c));
            text.remove_prefix(end + 1);
            ++choices;
        }
        require(choices == (separate ? 3U : 2U) && text.empty());
        return choices;
    }
    bool first = true;
    while (!text.empty()) {
        if (text.starts_with("<P>")) {
            require(!first);
            first = true;
            text.remove_prefix(3);
        } else if (text.starts_with("<WAIT00>")) {
            require(!first && text.size() > 8);
            text.remove_prefix(8);
        } else if (first && text.starts_with("<CT>")) {
            text.remove_prefix(4);
        } else if (text.starts_with("\n<CT>")) {
            first = true;
            text.remove_prefix(5);
        } else {
            const auto c = text.front();
            require(letter(c) || (c == '\n' && !first));
            first = c == '\n';
            text.remove_prefix(1);
        }
    }
    require(!first);
    return 0;
}
} // namespace

Bytes extract_advance_dialogue(ByteView gba) {
    require(gba.size() == advance_rom_size &&
            read32(gba, 0x108ac) == 0x08000000U + event_base &&
            read32(gba, 0x108a88) == 0x08000000U + AdvanceText::text_base);
    const AdvanceText table(gba);
    const auto script = gba.subspan(event_base);
    Bytes out;
    for (const auto offset : calls) {
        require(script[offset] == 0x4b);
        // US Thumb 8D00-8D0A masks off the window bits at dispatch.
        const auto id = static_cast<std::uint16_t>(read16(script, offset + 1) & 0x1fffU);
        const auto text = field_text(table, id);
        require(!text.empty() && text.size() <= 512);
        require((script[offset + 3] == 0xb6) == (validate(text) != 0));
        append16(out, id);
        append16(out, static_cast<std::uint16_t>(text.size()));
        for (const auto c : text) out.push_back(static_cast<std::uint8_t>(c));
    }
    require(hex(sha256(out)) == advance_dialogue_hash);
    return out;
}

AdvanceDialogue decode_advance_dialogue(ByteView resource) {
    AdvanceDialogue result;
    for (std::size_t i = 0; i < calls.size(); ++i) {
        require(resource.size() >= 4);
        const auto id = read16(resource, 0), length = read16(resource, 2);
        require(id >= 3084 && id < AdvanceText::count && length && length <= 512 && length <= resource.size() - 4);
        const auto bytes = resource.subspan(4, length);
        std::string text(bytes.begin(), bytes.end());
        const auto choices = validate(text);
        require(result.emplace(id, AdvanceFieldMessage{std::move(text), choices}).second);
        resource = resource.subspan(4U + length);
    }
    require(resource.empty());
    return result;
}
} // namespace ff6
