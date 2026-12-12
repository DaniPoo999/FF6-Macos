#include "ff6/switch_package.hpp"
#include <algorithm>
#include <charconv>
#include <map>
#include <stdexcept>

namespace ff6 {
namespace {
using Messages = std::map<std::string_view, std::string_view>;

// Use the US dialogue font and field controls. Never put a full localized
// script, Unity asset, or string from another scene in the generated game.
Messages english_messages(ByteView data) {
    std::string_view table(reinterpret_cast<const char*>(data.data()), data.size());
    Messages result;
    while (!table.empty()) {
        const auto end = table.find('\n');
        auto row = table.substr(0, end);
        table.remove_prefix(end == table.npos ? table.size() : end + 1);
        if (row.ends_with('\r')) row.remove_suffix(1);
        const auto tab = row.find('\t');
        if (tab == row.npos || !row.starts_with('E')) continue;
        const auto key = row.substr(0, tab);
        if (key.starts_with("E0315_") || key.starts_with("E0137_") ||
            key.starts_with("E0318_") || key.starts_with("E0320_") || key.starts_with("E0330_")) {
            if (!result.emplace(key, row.substr(tab + 1)).second)
                throw std::runtime_error("Duplicate English Opera message");
        }
    }
    return result;
}

bool consume(std::string_view& text, std::string_view prefix) {
    if (!text.starts_with(prefix)) return false;
    text.remove_prefix(prefix.size());
    return true;
}
std::uint8_t glyph(std::string_view& text) {
    if (consume(text, "(FULL_SPACE)")) return 0x7f;
    if (consume(text, "♪")) return 0x71;
    if (consume(text, "...")) return 0x67;
    const auto c = text.front();
    text.remove_prefix(1);
    if (c >= 'A' && c <= 'Z') return static_cast<std::uint8_t>(0x20 + c - 'A');
    if (c >= 'a' && c <= 'z') return static_cast<std::uint8_t>(0x3a + c - 'a');
    if (c >= '0' && c <= '9') return static_cast<std::uint8_t>(0x54 + c - '0');
    switch (c) {
    case ' ': return 0x7f;
    case '!': return 0x5e;
    case '?': return 0x5f;
    case '\'': return 0x63;
    case '.': return 0x65;
    case ',': return 0x66;
    case '(': return 0x6b;
    case ')': return 0x6c;
    default: throw std::runtime_error("Unsupported character in English Opera lyrics");
    }
}

// Compile absolute phrase deadlines into native quarter-second pauses. Pay
// for type-on and page clears once, rather than adding them to every WAIT.
// Timed choices use the controller's actual selection windows. The score is
// the only manually paged text.
class Caption {
    Bytes tokens_;
    unsigned elapsed_ = 0, target_ = 0;
    void until(unsigned ticks) {
        if (ticks <= elapsed_ + 1) return;
        const auto quarters = (ticks - elapsed_ - 1) / 15;
        if (!quarters) return;
        if (quarters > 255) throw std::runtime_error("Opera caption exceeds time limit");
        tokens_.insert(tokens_.end(), {17, static_cast<std::uint8_t>(quarters)});
        elapsed_ += 1 + quarters * 15;
    }
    void page(bool timed) {
        if (timed) tokens_.push_back(18);
        tokens_.push_back(19);
        elapsed_ += 12;
    }
  public:
    void text(std::string_view line, unsigned end_ms = 0, bool option = false) {
        if (line.empty() || line.size() > 4096)
            throw std::runtime_error("Invalid English Opera message length");
        while (!line.empty()) {
            if (consume(line, "<WAIT")) {
                unsigned value = 0;
                if (line.size() < 3 || line[2] != '>')
                    throw std::runtime_error("Malformed Opera pause");
                const auto parsed = std::from_chars(line.data(), line.data() + 2, value, 16);
                if (parsed.ec != std::errc{} || parsed.ptr != line.data() + 2)
                    throw std::runtime_error("Invalid Opera pause");
                line.remove_prefix(3);
                if (option && line.empty()) continue;
                target_ += 15 * value;
                // Close before the next asynchronous line can reuse the box.
                until(end_ms ? std::min(target_, end_ms * 60 / 1000 - 24) : target_);
            } else if (consume(line, "<AUTO_P>")) {
                if (!line.empty()) page(true);
                consume(line, "\\n");
            } else if (consume(line, "<P>")) {
                page(false);
                consume(line, "\\n");
            } else {
                tokens_.push_back(consume(line, "\\n") ? 1 : glyph(line));
                ++elapsed_;
            }
        }
    }
    void choices(const Messages& messages, std::string_view stem, std::uint8_t quarters,
                 unsigned prompt_ms) {
        if (prompt_ms) {
            until(prompt_ms * 60 / 1000);
            page(true);
        }
        for (auto suffix : {"1", "2"}) {
            if (!prompt_ms || suffix[0] == '2') tokens_.push_back(1);
            tokens_.insert(tokens_.end(), {127, 127, 127, 21});
            text(messages.at(std::string(stem) + suffix), 0, true);
        }
        tokens_.insert(tokens_.end(), {22, quarters});
    }
    void append_to(Bytes& out, std::uint16_t message) {
        if (message != 1206) tokens_.push_back(18);
        tokens_.push_back(0);
        append16(out, message);
        append16(out, static_cast<std::uint16_t>(tokens_.size()));
        append(out, tokens_);
    }
};
} // namespace

Bytes extract_switch_opera(SwitchMusicPackage& package) {
    const auto timing = package.opera_timing();
    const auto assets = extract_unity_text_assets(package.read_message_bundle());
    const auto story = std::ranges::find(assets, "story_mes_en", &UnityTextAsset::name);
    if (story == assets.end() || story->data.size() > 1024U * 1024U)
        throw std::runtime_error("Missing or unsupported English Opera messages");
    const auto messages = english_messages(story->data);
    Bytes out;
    for (const auto& sequence : {timing.aria_ms, timing.duet_ms}) {
        for (auto time : sequence) append32(out, time);
    }
    auto line = [&](std::uint16_t id, std::string_view key, unsigned limit = 0) {
        Caption caption;
        caption.text(messages.at(key), limit);
        caption.append_to(out, id);
    };
    auto verse = [&](std::uint16_t id, std::string_view key, std::string_view stem,
                     unsigned choice, unsigned prompt_ms) {
        Caption caption;
        caption.text(messages.at(key));
        caption.choices(messages, stem, timing.choice_quarters[choice], prompt_ms);
        caption.append_to(out, id);
    };
    line(1190, "E0315_02_114_a_02");
    line(1206, "E0137_00_113_a_02");
    verse(1209, "E0318_00_118_a_02", "E0318_00_118_c_0", 0, 0);
    verse(1210, "E0318_01_118_a_01", "E0318_01_118_c_0", 1, timing.second_prompt_ms);
    line(1211, "E0318_03_118_a_02");
    // Reserve the choice window plus native cursor, type-on and close time.
    verse(1213, "E0318_02_118_a_01", "E0318_02_118_c_0", 2,
          timing.aria_ms[2] - timing.aria_ms[1] - timing.choice_quarters[2] * 250U - 1250U);
    line(1214, "E0318_01_118_a_02");
    line(1215, "E0318_03_118_a_01");
    line(1216, "E0318_02_118_a_02");
    line(1218, "E0320_00_118_a_01");
    line(1219, "E0320_00_118_a_02");
    const auto& cues = timing.duet_ms;
    line(1231, "E0330_00_114_a_06", cues[1] - cues[0]);
    line(1232, "E0330_00_114_a_07", cues[2] - cues[1]);
    line(1233, "E0330_00_114_a_08", cues[3] - cues[2]);
    line(1234, "E0330_00_114_a_09", cues[4] - cues[3]);
    line(1235, "E0330_00_114_a_10");
    return out;
}
} // namespace ff6
