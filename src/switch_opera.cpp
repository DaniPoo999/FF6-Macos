#include "ff6/switch_package.hpp"
#include "ff6/content.hpp"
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

// The sequenced performance has different timings. Read the source script's
// deadlines, including time spent printing both letters of a DTE pair and
// clearing a page. Stop at the timed-choice command, before any player input.
struct NativeScore {
    std::vector<unsigned> beats;
    unsigned deadline = 0;
    std::uint8_t window = 0;
};
NativeScore native_score(const ContentPack& pack, unsigned id) {
    const auto text = pack.get("text_dlg_bin");
    auto at = std::size_t{read16(pack.get("text_dlg_ptr_bin"), id * 2U)};
    if (id >= read16(pack.get("text_dlg_bank_bin"), 0)) at += 65536;
    const auto next = [&] { return slice(text, at++, 1)[0]; };
    NativeScore result;
    auto& tick = result.deadline;
    for (unsigned n = 0; n < 4096; ++n) {
        const auto token = next();
        if (token == 0) {
            if (!tick || text[at - 2] != 18) break;
            --tick; // append_to supplies the common automatic close.
            return result;
        }
        if (token == 22) {
            result.window = next();
            return result;
        }
        if (token == 16 || token == 17) {
            tick += 1 + (token == 16 ? 60U : 15U * next());
            result.beats.push_back(tick);
        } else if (token == 19)
            tick += 10; // Page opcode and nine FieldDialogue clear steps.
        else if (token >= 32 || token == 1 || token == 18 || token == 21)
            tick += token >= 128 ? 2 : 1;
        else break;
    }
    throw std::runtime_error("Unsupported native Opera prompt");
}

// Match new phrase breaks to the corresponding original rests. The source
// sometimes splits one sung phrase over several syllables or several lines.
void fit_score(Bytes& text, const ContentPack& pack, unsigned id) {
    const auto score = native_score(pack, id);
    // Replace the separating blank at a soft line break. Letting the field
    // box insert an extra newline would delay the prompt by one tick per wrap.
    const auto widths = pack.get("font_tables_widths");
    unsigned x = 4;
    for (std::size_t i = 0; i < text.size(); ++i) {
        auto& token = text[i];
        if (token == 127) {
            unsigned end = x + widths[token];
            for (auto j = i + 1; j < text.size() && text[j] >= 32 && text[j] != 127; ++j)
                end += widths[text[j]];
            if (end >= 224) token = 1;
        }
        if (token == 1 || token == 19) x = 4;
        else if (token >= 32 || token == 21) x += widths[token == 21 ? 255 : token];
    }
    auto beat = [&](std::size_t n) {
        if (id == 1210) n += n < 2 ? 2 : 3;
        if ((id == 1213 || id == 1215 || id == 1218) && n >= 2) ++n;
        if (id == 1219 && n >= 2) n += 2;
        if (id == 1234 && n >= 2) ++n;
        return score.beats.at(n);
    };
    unsigned fixed = 0;
    std::size_t rests = 0;
    for (const auto token : text) {
        if (token == 17) ++rests;
        else fixed += token == 19 ? 10 : 1;
    }
    if (fixed > score.deadline || !rests)
        throw std::runtime_error("Translated Opera text exceeds the native deadline");
    unsigned tick = 0, remaining = score.deadline - fixed;
    Bytes fitted;
    std::size_t phrase = 0;
    for (const auto token : text) {
        if (token != 17) {
            fitted.push_back(token);
            tick += token == 19 ? 10 : 1;
            continue;
        }
        const bool last = ++phrase == rests;
        const auto end = last ? tick + remaining : std::min(tick + remaining, beat(phrase - 1));
        // A zero-quarter pause consumes one update. Use these only for the
        // final remainder so the native answer window opens on the same tick.
        while (tick < end) {
            const auto quarters = std::min(255U, (end - tick - 1U) / 15U);
            if (!quarters && !last) break;
            fitted.insert(fitted.end(), {17, static_cast<std::uint8_t>(quarters)});
            tick += 1 + quarters * 15;
            remaining -= 1 + quarters * 15;
        }
    }
    if (score.window) fitted.insert(fitted.end(), {22, score.window});
    text = std::move(fitted);
}

// Compile absolute phrase deadlines into native quarter-second pauses. Pay
// for type-on and page clears once, rather than adding them to every WAIT.
// Timed choices use the controller's actual selection windows. The score is
// the only manually paged text.
class Caption {
    Bytes tokens_;
    const ContentPack* native_;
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
    explicit Caption(const ContentPack* native) : native_(native) {}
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
                if (native_) {
                    tokens_.push_back(17); // A phrase anchor until fit_score.
                    continue;
                }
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
                 unsigned prompt_ms, bool separate_page) {
        if (native_) tokens_.push_back(17);
        else if (prompt_ms) until(prompt_ms * 60 / 1000);
        if (separate_page) page(true);
        for (auto suffix : {"1", "2"}) {
            if (!separate_page || suffix[0] == '2') tokens_.push_back(1);
            tokens_.insert(tokens_.end(), {127, 127, 127, 21});
            text(messages.at(std::string(stem) + suffix), 0, true);
        }
        if (!native_) tokens_.insert(tokens_.end(), {22, quarters});
    }
    void append_to(Bytes& out, std::uint16_t message) {
        if (native_ && message != 1206) fit_score(tokens_, *native_, message);
        if (message != 1206) tokens_.push_back(18);
        tokens_.push_back(0);
        append16(out, message);
        append16(out, static_cast<std::uint16_t>(tokens_.size()));
        append(out, tokens_);
    }
};
Bytes captions(const std::vector<UnityTextAsset>& assets, const SwitchOperaTiming& timing,
               const ContentPack* native) {
    const auto story = std::ranges::find(assets, "story_mes_en", &UnityTextAsset::name);
    if (story == assets.end() || story->data.size() > 1024U * 1024U)
        throw std::runtime_error("Missing or unsupported English Opera messages");
    const auto messages = english_messages(story->data);
    Bytes out;
    if (!native)
        for (const auto& sequence : {timing.aria_ms, timing.duet_ms})
            for (auto time : sequence) append32(out, time);
    auto line = [&](std::uint16_t id, std::string_view key, unsigned limit = 0) {
        Caption caption(native);
        caption.text(messages.at(key), limit);
        caption.append_to(out, id);
    };
    auto verse = [&](std::uint16_t id, std::string_view key, std::string_view stem,
                     unsigned choice, unsigned prompt_ms) {
        Caption caption(native);
        caption.text(messages.at(key));
        caption.choices(messages, stem, timing.choice_quarters[choice], prompt_ms, choice != 0);
        caption.append_to(out, id);
    };
    line(1190, "E0315_02_114_a_02");
    line(1206, "E0137_00_113_a_02");
    verse(1209, "E0318_00_118_a_02", "E0318_00_118_c_0", 0, 0);
    verse(1210, "E0318_01_118_a_01", "E0318_01_118_c_0", 1, timing.second_prompt_ms);
    line(1211, "E0318_03_118_a_02");
    // Reserve the choice window plus native cursor, type-on and close time.
    verse(1213, "E0318_02_118_a_01", "E0318_02_118_c_0", 2,
          native ? 0 : timing.aria_ms[2] - timing.aria_ms[1] - timing.choice_quarters[2] * 250U - 1250U);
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
} // namespace

Bytes extract_switch_opera(SwitchMusicPackage& package) {
    const auto timing = package.opera_timing();
    return captions(extract_unity_text_assets(package.read_message_bundle()), timing, nullptr);
}
std::string switch_opera_captions(const ContentPack& pack, const std::vector<UnityTextAsset>& assets) {
    const auto bytes = captions(assets, {}, &pack);
    return {bytes.begin(), bytes.end()};
}
} // namespace ff6
