#include "rom-materials/field_dialogue_glyph_alignment.macros.inc"
#include "rom-materials/field_dialogue_clear_visits.macros.inc"
#include "rom-materials/field_dialogue_fixed_pause.macros.inc"
#include "rom-materials/field_dialogue_pause_unit.macros.inc"
#include "rom-materials/field_dialogue_wallpaper_palette.macros.inc"
#include "rom-materials/field_dialogue_title_bands.macros.inc"
#include "rom-materials/field_dialogue_title_blend_span.macros.inc"
#include "rom-materials/field_dialogue_title_shade_origin.macros.inc"
#include "rom-materials/field_dialogue_clear_width.macros.inc"
#include "rom-materials/field_dialogue_glyph_top.macros.inc"
#include "rom-materials/field_dialogue_text_left.macros.inc"
#include "rom-materials/field_dialogue_text_right.macros.inc"
#include "ff6/advance_den.hpp"
#include "ff6/advance_den_treasures.hpp"
#include "ff6/field_dialogue.hpp"
#include "rom-materials/field_dialogue_text_width.macros.inc"
#include "rom-materials/field_dialogue_title_hold.macros.inc"
#include "rom-materials/field_dialogue_window_phases.macros.inc"
#include "rom-materials/field_dialogue_title_window_scroll.macros.inc"
#include "rom-materials/field_dialogue_title_text_scroll.macros.inc"
#include "rom-materials/field_dialogue_top_band.macros.inc"
#include "rom-materials/field_dialogue_bottom_band.macros.inc"
#include "rom-materials/field_dialogue_ending_bands.macros.inc"
#include "rom-materials/field_viewport_bounds.macros.inc"
#include "ff6/fit_text.hpp"
#include "ff6/advance.hpp"
#include "ff6/advance_dialogue.hpp"
#include "ff6/advance_items.hpp"
#include "ff6/optional_mods.hpp"
#include "ff6/pixel_text.hpp"
#include "dialogue_wrap.hpp"
#include <algorithm>
#include <charconv>

namespace ff6 {
namespace {
void require(bool condition, const char* why) {
    if (!condition)
        throw std::invalid_argument(why);
}
template <class T> void copy_bytes(ByteView bytes, T& out) {
    require(bytes.size() == out.size(), "Invalid dialogue resource extent");
    std::copy(bytes.begin(), bytes.end(), out.begin());
}
Bytes name_glyphs(ByteView bytes) {
    Bytes result;
    for (auto value : bytes) {
        if (value == 255)
            break;
        result.push_back(wrap8(unsigned{value} + 256U - 96U));
    }
    return result;
}
Bytes item_glyphs(const FieldDialogueAssets& a, ItemId item) {
    if (item >= native_item_count)
        return a.advance_item_names.at(item - native_item_count);
    return name_glyphs(slice(a.item_names, std::size_t{item} * 13 + 1, 12));
}

unsigned translated_advance(const FieldDialogueAssets& a, std::uint8_t glyph) {
    return glyph < 32 ? a.widths[glyph] : text_advance(a.glyphs[glyph - 32U], glyph, a.widths[glyph]);
}
bool take(std::string_view& text, std::string_view prefix) {
    if (!text.starts_with(prefix)) return false;
    text.remove_prefix(prefix.size());
    return true;
}
std::uint8_t translated_glyph(std::string_view& text, bool& quoted) {
    if (take(text, "...") || take(text, "…")) return 0x67;
    if (take(text, "♪")) return 0x71;
    if (take(text, "—")) return 0x64;
    const char c = text.front();
    text.remove_prefix(1);
    if (c >= 'A' && c <= 'Z') return static_cast<std::uint8_t>(c - 'A' + 0x20);
    if (c >= 'a' && c <= 'z') return static_cast<std::uint8_t>(c - 'a' + 0x3a);
    if (c >= '0' && c <= '9') return static_cast<std::uint8_t>(c - '0' + 0x54);
    switch (c) {
    case ' ': return 127;
    case '!': return 0x5e;
    case '?': return 0x5f;
    case '/': return 0x60;
    case ':': return 0x61;
    case '"': quoted = !quoted; return quoted ? 0x73 : 0x62;
    case '\'': return 0x63;
    case '-': return 0x64;
    case '.': return 0x65;
    case ',': return 0x66;
    case ';': return 0x68;
    case '#': return 0x69;
    case '&': // Use + for combined shop labels. The US font lacks an ampersand.
    case '+': return 0x6a;
    case '(': return 0x6b;
    case ')': return 0x6c;
    case '%': return 0x6d;
    case '~': return 0x6e;
    case '*': return 0x6f;
    case '@': return 0x70;
    case '=': return 0x72;
    default: return 0x5f;
    }
}
Bytes translated_label(std::string_view text) {
    Bytes result;
    bool quoted = false;
    while (!text.empty()) result.push_back(translated_glyph(text, quoted));
    return result;
}

// The original event still decides which branches exist, whether the message
// dismisses itself and how long a timed confirmation remains available.
struct MessageRules {
    unsigned choices = 0;
    bool automatic = false, spell = false;
    Bytes deadlines, final_hold;
    std::vector<unsigned> ending_ticks;
};
MessageRules message_rules(const FieldDialogueAssets& a, std::size_t id) {
    MessageRules result;
    std::uint8_t last = 0;
    for (std::size_t i = a.messages.at(id); i < a.script.size(); ++i) {
        const auto token = a.script[i];
        if (!token) {
            result.automatic = last == 18;
            return result;
        }
        if (token == 21) ++result.choices;
        if (token == 27) result.spell = true;
        if (token == 18) {
            result.final_hold.clear();
            if (last == 16) result.final_hold.push_back(last);
            if (last == 17) result.final_hold = {last, a.script.at(i - 1)};
        }
        if (token == 17 || token == 20 || token == 22) {
            const auto arg = a.script.at(++i);
            if (token == 22) result.deadlines.push_back(arg);
        }
        last = token;
    }
    throw std::invalid_argument("Unterminated field dialogue");
}

struct TextRow {
    Bytes tokens;
    unsigned width = 0;
    bool centered = false, ends_sentence = false;
};
using Rows = std::vector<TextRow>;

class MessageLayout {
    const FieldDialogueAssets& a;
    const FieldDialogueValues& values;
    MessageRules rules;
    bool quoted = false;
    std::size_t deadline = 0;
    Bytes out;

    // Name placeholders use the saved six-byte name, including renames. Item
    // and spell placeholders share one spelling in the remaster resource.
    Bytes substitution(std::string_view& text) const {
        constexpr std::string_view names[] = {
            "(TINA)", "(ROCK)", "(KAIEN)", "(SHADOW)", "(EDGAR)", "(MASH)", "(CELES)",
            "(STRAGUS)", "(RELM)", "(SETZER)", "(MOG)", "(GAU)", "(GOGO)", "(UMARO)"};
        for (std::size_t i = 0; i < values.names.size(); ++i) {
            if (take(text, names[i])) return name_glyphs(values.names[i]);
        }
        if (take(text, "(NUM)")) return translated_label(std::to_string(values.gil));
        if (take(text, "(FULL_SPACE)")) return {127, 127};
        if (take(text, "(ITEM_N)")) {
            if (rules.spell && values.spell < a.translation->spells.size()) {
                const auto& name = a.translation->spells[values.spell];
                if (!name.empty()) return translated_label(name);
                return name_glyphs(slice(a.spell_names, std::size_t{values.spell} * 7 + 1, 6));
            }
            if (!rules.spell && values.item >= native_item_count)
                return item_glyphs(a, values.item);
            if (!rules.spell && values.item < a.translation->items.size()) {
                const auto& name = a.translation->items[values.item];
                if (!name.empty()) return translated_label(name);
                return item_glyphs(a, values.item);
            }
        }
        return {};
    }

    // Keep word boundaries from the parser. In particular a pause operand
    // can look like a space or a newline, and belongs with its word.
    struct Word {
        Bytes tokens;
        unsigned width = 0, spaces = 0;
        std::uint8_t last_glyph = 0;
    };
    struct Line {
        std::size_t first;
        unsigned width = 0;
        bool centered = false, wrapped = false, regular = true;
    };
    static constexpr unsigned centered_limit = unsigned{FF6_ROM_VALUE_FIELD_DIALOGUE_TEXT_WIDTH_0} - 1U;
    static bool sentence_end(std::uint8_t glyph) {
        return glyph == 0x5e || glyph == 0x5f || glyph == 0x65 || glyph == 0x67;
    }

    Rows arrange(std::span<const Word> words, std::span<Line> lines, unsigned limit,
                 bool timed) const {
        Rows result;
        const auto space = translated_advance(a, 127);
        for (std::size_t i = 0, end; i < lines.size(); i = end) {
            const bool centered = lines[i].centered;
            end = i + 1;
            // Keep authored speech breaks, blank rows and special spacing.
            // Centered captions can share space across lines when the SNES
            // font overflows. Keep automatic page turns and their word counts.
            const auto stop = timed ? std::min(lines.size(), i + 4 - i % 4) : lines.size();
            if (lines[i].width && lines[i].regular) {
                while (end < stop && lines[end].width && lines[end].regular &&
                       lines[end].centered == centered && (centered || lines[end].wrapped))
                    ++end;
            }
            auto group = lines.subspan(i, end - i);
            const auto last = end == lines.size() ? words.size() : lines[end].first;
            const auto first = lines[i].first;
            const auto added = static_cast<std::size_t>(std::ranges::count_if(group, &Line::wrapped));
            // Bound the search to two pages. Longer blocks keep greedy breaks.
            if (group.size() > 1 && group.size() <= 8 && added) {
                const auto minimum = centered && !timed ? group.size() - added : group.size();
                balance_dialogue(words.subspan(first, last - first), group,
                                 centered ? centered_limit : limit, space, minimum, centered,
                                 [](auto c) { return sentence_end(c) || c == 0x66; });
            }
            for (auto n = i; n < end; ++n) {
                const auto from = lines[n].first;
                if (n != i && from == last) break;
                const auto to = n + 1 < end ? lines[n + 1].first : last;
                auto& row = result.emplace_back();
                row.centered = centered;
                for (auto j = from; j < to; ++j) {
                    const auto& w = words[j];
                    // Inside a regular group a space and a line break each
                    // cost one reveal visit. Keep fixed spacing elsewhere.
                    auto gap = w.spaces;
                    if (group.size() > 1) gap = j == from ? 0U : 1U;
                    else if (j == from && lines[n].wrapped) gap = 0;
                    row.tokens.insert(row.tokens.end(), gap, 127);
                    append(row.tokens, w.tokens);
                    row.width += gap * space + w.width;
                    row.ends_sentence = sentence_end(w.last_glyph);
                }
            }
        }
        return result;
    }

    // Break only between words, except when one run is longer than an
    // entire line. Keep pauses inside words, including their operand bytes.
    Rows wrap(std::string_view text, unsigned limit, bool timed = false) {
        std::vector<Line> lines(1);
        std::vector<Word> words;
        Word word;
        std::size_t soft_break = 0;
        unsigned soft_width = 0;
        unsigned spaces = 0;
        const auto flush = [&]() {
            if (word.tokens.empty()) return;
            const auto centered = lines.back().centered;
            const auto available = centered ? centered_limit : limit;
            const bool regular = word.width && spaces == (lines.back().width ? 1U : 0U);
            const auto gap = spaces * translated_advance(a, 127);
            if (lines.back().width + gap + word.width > available) {
                if (lines.back().width) lines.push_back({words.size(), 0, centered, true});
                else spaces = 0;
            } else {
                lines.back().width += gap;
            }
            lines.back().regular &= regular;
            lines.back().width += word.width;
            word.spaces = spaces;
            words.push_back(std::move(word));
            word = {};
            soft_break = 0;
            spaces = 0;
        };
        const auto letter = [&](std::uint8_t glyph) {
            if (glyph == 127) {
                flush();
                ++spaces;
            } else {
                const auto width = translated_advance(a, glyph);
                // In long unspaced runs, break after an ellipsis or hyphen
                // instead of sending just the closing punctuation to a new row.
                if (word.last_glyph == 0x67 || word.last_glyph == 0x64) {
                    soft_break = word.tokens.size();
                    soft_width = word.width;
                }
                if (word.width + width > limit) {
                    if (soft_break && word.width - soft_width + width <= limit) {
                        Word tail;
                        append(tail.tokens, ByteView(word.tokens).subspan(soft_break));
                        tail.width = word.width - soft_width;
                        word.tokens.resize(soft_break);
                        word.width = soft_width;
                        flush();
                        word = std::move(tail);
                    } else {
                        flush();
                    }
                }
                word.last_glyph = glyph;
                word.tokens.push_back(glyph);
                word.width += width;
            }
        };
        while (!text.empty()) {
            if (take(text, "\\n") || take(text, "\n")) {
                flush();
                spaces = 0;
                // A blank line in a centered caption separates its stanzas.
                // Continue centering the same caption until the page ends.
                const bool centered = lines.back().centered;
                lines.push_back({words.size(), 0, centered});
            } else if (take(text, "<CT>")) {
                lines.back().centered = true;
            } else if (take(text, "<WAIT")) {
                std::uint8_t delay = 0;
                require(text.size() >= 3 && text[2] == '>', "Malformed field pause");
                const auto end = text.data() + 2;
                const auto value = std::from_chars(text.data(), end, delay, 16);
                require(value.ec == std::errc{} && value.ptr == end, "Invalid field pause");
                text.remove_prefix(3);
                if (delay) word.tokens.insert(word.tokens.end(), {17, delay});
                else word.tokens.push_back(16);
            } else {
                const auto size = text.size();
                if (text.front() == '(') {
                    for (auto glyph : substitution(text)) letter(glyph);
                }
                if (size == text.size()) letter(translated_glyph(text, quoted));
            }
        }
        flush();
        while (lines.size() > 1 && lines.back().first == words.size()) lines.pop_back();

        return arrange(words, lines, limit, timed);
    }

    Rows choices(std::string_view text) {
        Rows result;
        const auto columns = rules.choices > 4 ? 2U : 1U;
        const auto cursor = translated_advance(a, 255);
        const auto space = translated_advance(a, 127);
        if (!space || cursor >= 102) return {};
        for (unsigned index = 0; index < rules.choices; ++index) {
            if (!take(text, "<CHOICE>")) return {};
            const auto end = text.find("<CHOICE>");
            auto option = wrap(text.substr(0, end), (columns == 2 ? 102U : 219U) - cursor);
            text.remove_prefix(end == text.npos ? text.size() : end);
            for (auto& line : option) {
                if (line.centered || line.tokens.empty()) return {};
                // Only the first row is selectable. A blank pointer glyph
                // aligns the rest of the answer under its first letter.
                line.tokens.insert(line.tokens.begin(), &line == &option.front() ? 21 : 255);
                line.width += cursor;
            }
            // The six-entry clock prompts occupy two columns in row order.
            // Align each hand to an empty eight-pixel half of a 16px block.
            if (index % columns == 1) {
                if (option.size() != 1) return {};
                auto& row = result.back();
                while (row.width < 111) {
                    row.tokens.push_back(127);
                    row.width += space;
                }
                append(row.tokens, option.front().tokens);
                row.width += option.front().width;
            } else {
                if (columns == 2 && option.size() != 1) return {};
                result.insert(result.end(), option.begin(), option.end());
            }
        }
        if (!text.empty() || result.size() > 4) return {};
        return result;
    }

    // Ending events resume on the automatic close. Budget the translated
    // reveal against the original page, changing only the trailing hold.
    // A translated line break and a centered origin each take one visit.
    struct CaptionHold {
        std::size_t offset;
        unsigned visits;
    };
    static std::optional<CaptionHold> caption_hold(ByteView tokens) {
        unsigned visits = 0;
        for (std::size_t i = 0; i < tokens.size(); ++i) {
            const auto at = i;
            const auto token = tokens[i];
            ++visits;
            if (token == 28) ++i;
            else if (token == 16 || token == 17) {
                const auto wait = token == 16 ? unsigned{FF6_ROM_VALUE_FIELD_DIALOGUE_FIXED_PAUSE_0} : unsigned{FF6_ROM_VALUE_FIELD_DIALOGUE_PAUSE_UNIT_0} * slice(tokens, ++i, 1)[0];
                if (i + 1 == tokens.size()) return CaptionHold{at, visits};
                visits += wait;
            }
        }
        return {};
    }

    void fit_ending_page(std::size_t start, unsigned budget) {
        const auto hold = caption_hold(ByteView(out).subspan(start));
        // Keep at least a second of reading time. If the page cannot
        // fit, leave the original translated hold and all text intact.
        if (!hold || budget < hold->visits + 60 || budget - hold->visits > 65535) return;
        out.resize(start + hold->offset);
        out.push_back(29); // Internal exact-tick pause, not a ROM control.
        append16(out, static_cast<std::uint16_t>(budget - hold->visits));
    }

    void page(std::span<const TextRow> lines, bool timed, bool final, bool spill,
              unsigned ending_ticks = 0) {
        const auto start = out.size();
        for (std::size_t i = 0; i < lines.size(); ++i) {
            if (i) out.push_back(1);
            if (lines[i].centered)
                out.insert(out.end(), {28, static_cast<std::uint8_t>((unsigned{FF6_ROM_VALUE_FIELD_DIALOGUE_TEXT_WIDTH_0} - lines[i].width) / 2)});
            append(out, lines[i].tokens);
        }
        if (timed) {
            if (ending_ticks) fit_ending_page(start, ending_ticks);
            if (spill) out.insert(out.end(), {22, 8});
            else if (!rules.deadlines.empty()) {
                // Additional pages in a skippable speech must also accept A.
                const auto index = std::min(deadline++, rules.deadlines.size() - 1);
                out.insert(out.end(), {22, rules.deadlines[index]});
            }
            out.push_back(18);
        }
        out.push_back(final ? 0 : 19);
    }

  public:
    MessageLayout(const FieldDialogueAssets& assets, const FieldDialogueValues& live,
                  MessageRules controls)
        : a(assets), values(live), rules(std::move(controls)) {}

    Bytes den_item_notice() {
        // The remastered template is already centered. Restore the leading
        // blank row of the Advance item notice before expanding its name.
        if (a.translation) {
            const auto& text = a.translation->messages.at(advance_den_item_notice);
            if (!text.empty()) return compile("\n" + text);
        }
        // The SNES template uses a fixed tab. Expand its compressed pairs
        // and item token once, then center the complete line with the same
        // advances used to publish each letter of supplemental dialogue.
        const auto start = a.messages.at(advance_den_item_notice);
        auto source = ByteView(a.script).subspan(start);
        require(source.size() >= 4 && source[0] == 1 && source[1] == 20,
                "Invalid item notice prefix");
        TextRow row;
        row.centered = true;
        for (auto token : source.subspan(3)) {
            if (!token) {
                for (auto glyph : row.tokens) row.width += translated_advance(a, glyph);
                require(row.width <= centered_limit, "Item notice exceeds one row");
                out.push_back(1);
                page(std::span(&row, 1), false, true, false);
                return std::move(out);
            }
            if (token >= 128)
                append(row.tokens, slice(a.pairs, (token & 127U) * 2U, 2));
            else if (token >= 32)
                row.tokens.push_back(token);
            else if (token == 26)
                append(row.tokens, item_glyphs(a, values.item));
            else
                throw std::invalid_argument("Invalid item notice control");
        }
        throw std::invalid_argument("Unterminated item notice");
    }

    Bytes compile(std::string_view text) {
        std::vector<Rows> captions;
        const auto first = text.find("<CHOICE>");
        auto options = choices(first == text.npos ? std::string_view{} : text.substr(first));
        if ((rules.choices && options.empty()) || (!rules.choices && first != text.npos)) return {};
        text = text.substr(0, first);
        do {
            const auto end = std::min({text.find("<P>"), text.find("<PRESS>"),
                                       text.find("<AUTO_P>")});
            auto body = text.substr(0, end);
            text.remove_prefix(end == text.npos ? text.size() : end);
            const bool automatic = take(text, "<AUTO_P>");
            if (!automatic && !take(text, "<P>")) take(text, "<PRESS>");
            if (!take(text, "\\n")) take(text, "\n");
            const bool final = text.empty();
            const bool timed = final ? rules.automatic : automatic;
            // Do not wait twice when an SNES skippable deadline replaces
            // the remaster's trailing non-interactive pause.
            const bool hold = body.size() >= 8 && body.substr(body.size() - 8).starts_with("<WAIT")
                              && body.ends_with('>');
            if (timed && !rules.deadlines.empty() && hold) body.remove_suffix(8);
            auto rows = wrap(body, unsigned{FF6_ROM_VALUE_FIELD_DIALOGUE_TEXT_WIDTH_0} - FF6_ROM_VALUE_FIELD_DIALOGUE_INITIAL_X_0 - 1U, timed);
            // Drop a decorative blank only when it strands an indented
            // signature on its own page. Keep stanza breaks and timed holds.
            if (a.translation && !timed && rows.size() == 5 && rows[3].tokens.empty() &&
                !rows[4].tokens.empty() && rows[4].tokens.front() == 127)
                rows.erase(rows.begin() + 3);
            // Some automatic captions rely entirely on the scene to keep
            // them visible in the remaster. Retain the SNES reading time.
            if (timed && final && !hold && rules.deadlines.empty())
                append(rows.back().tokens, rules.final_hold);
            if (final && !options.empty()) {
                if (rows.size() == 1 && rows.front().tokens.empty()) rows.clear();
                if (rows.size() % 4 + options.size() > 4) {
                    // If the answers need a fresh page, bring the last full
                    // sentence along when it fits. Never split the answers.
                    auto split = rows.size();
                    if (a.translation && !timed) {
                        for (auto k = rows.size() - 1; k && rows.size() - k + options.size() <= 4; --k) {
                            if (rows[k - 1].ends_sentence) {
                                split = k;
                                break;
                            }
                        }
                    }
                    for (std::size_t i = 0; i < split; i += 4)
                        page(std::span(rows).subspan(i, std::min<std::size_t>(4, split - i)),
                             false, false, false);
                    rows.erase(rows.begin(), rows.begin() + static_cast<Rows::difference_type>(split));
                }
                rows.insert(rows.end(), options.begin(), options.end());
            }
            if (!rules.ending_ticks.empty() && timed && rows.size() <= 4) {
                captions.push_back(std::move(rows));
                continue;
            }
            if (!rules.ending_ticks.empty()) {
                // A manual or overflowing page has its own confirmation.
                rules.ending_ticks.clear();
                for (const auto& caption : captions) page(caption, true, false, false);
                captions.clear();
            }
            for (std::size_t i = 0; i < rows.size(); i += 4) {
                const bool spill = i + 4 < rows.size();
                page(std::span(rows).subspan(i, std::min<std::size_t>(4, rows.size() - i)),
                     timed, final && !spill, spill);
            }
        } while (!text.empty());
        // A translated conversation can split a single source page between
        // speakers. Join only when both speakers fit on separate lines.
        if (rules.ending_ticks.size() == 1 && captions.size() == 2 &&
            captions[0].size() + captions[1].size() <= 4) {
            auto& tail = captions[0].back().tokens;
            if (const auto hold = caption_hold(tail)) {
                tail.resize(hold->offset);
                captions[0].insert(captions[0].end(), captions[1].begin(), captions[1].end());
                captions.pop_back();
            }
        }
        for (std::size_t i = 0; i < captions.size(); ++i)
            page(captions[i], true, i + 1 == captions.size(), false,
                 captions.size() == rules.ending_ticks.size() ? rules.ending_ticks[i] : 0);
        return out;
    }
};
} // namespace

FieldDialogueAssets load_field_dialogue(const ContentPack& pack) {
    FieldDialogueAssets a;
    const auto own = [&](const char* id) {
        const auto bytes = pack.get(id);
        return Bytes(bytes.begin(), bytes.end());
    };
    a.script = own("text_dlg_bin");
    a.item_names = own("text_item_name_bin");
    a.spell_names = own("text_magic_name_bin");
    const auto titles = pack.get("text_map_title_bin");
    const auto title_pointers = pack.get("text_map_title_ptr_bin");
    require(title_pointers.size() == 73 * 2, "Invalid map-title pointers");
    for (std::size_t i = 0; i < 73; ++i) {
        auto at = std::size_t{read16(title_pointers, i * 2)};
        Bytes title;
        while (at < titles.size() && titles[at] != 0) {
            require(titles[at] >= 32 && titles[at] < 128, "Invalid map-title glyph");
            title.push_back(titles[at++]);
        }
        require(at < titles.size(), "Unterminated map title");
        a.titles.push_back(std::move(title));
    }
    const auto pointers = pack.get("text_dlg_ptr_bin"), bank = pack.get("text_dlg_bank_bin");
    require(bank.size() == 2 && pointers.size() == 3084 * 2 && read16(bank, 0) <= 3084 &&
                a.item_names.size() == 256 * 13 && a.spell_names.size() == 54 * 7,
            "Invalid dialogue tables");
    for (std::size_t i = 0; i < pointers.size() / 2; ++i) {
        const auto offset =
            std::uint32_t{read16(pointers, i * 2)} + (i >= read16(bank, 0) ? 65536U : 0U);
        require(offset < a.script.size(), "Dialogue pointer outside text resource");
        a.messages.push_back(offset);
    }
    std::shared_ptr<FieldDialogueTranslation> translation;
    if (has_pixel_text(pack)) {
        translation = std::make_shared<FieldDialogueTranslation>();
        translation->messages.resize(a.messages.size());
        for (std::size_t id = 0; id < a.messages.size(); ++id)
            translation->messages[id] = pixel_text(pack, "dialogue", id);
        // Match directions and venue names to the actual signage, including
        // the Vector hint that exists only in the original script.
        if (has_japanese_restoration_mod(pack)) {
            translation->messages[1346] = pixel_text(pack, "sign", 3);
        } else {
            translation->messages[1062] = pixel_text(pack, "sign", 0);
            translation->messages[1606] = pixel_text(pack, "sign", 1);
            translation->messages[2326] = pixel_text(pack, "sign", 2);
        }
        for (std::size_t id = 0; id < translation->items.size(); ++id)
            translation->items[id] = pixel_text(pack, "item", id);
        for (std::size_t id = 0; id < translation->spells.size(); ++id)
            translation->spells[id] = pixel_text(pack, "attack", id);
        // Keep the score, lyrics and timed answers tied to their performance.
        // The music option installs its synchronized captions below.
        for (auto id : {1190U, 1206U, 1209U, 1210U, 1211U, 1213U, 1214U, 1215U, 1216U,
                        1218U, 1219U, 1231U, 1232U, 1233U, 1234U, 1235U})
            translation->messages[id].clear();
    }
    auto opera = pixel_opera(pack);
    a.recorded_opera = !opera.empty();
    if (a.recorded_opera) {
        // WAIT tags time the pages, but can finish during a sustained note.
        // Leave a short gap before the next singer. For the last line of
        // each passage use the measured English vocal release, excluding
        // the instrumental tail. Never extend a timed response.
        const auto cue = [&](unsigned index) { return read32(opera, index * 4); };
        const auto lyric = [&](std::uint16_t id, unsigned index, std::uint32_t end_ms,
                               unsigned gap = 0) {
            const auto start = cue(index);
            require(end_ms > start && end_ms - start <= 60000, "Invalid lyric interval");
            const auto ticks = (end_ms - start) * 60 / 1000;
            require(ticks > gap, "Invalid lyric release");
            a.lyric_ticks.emplace(id, static_cast<std::uint16_t>(ticks - gap));
        };
        lyric(1215, 2, 108000);
        lyric(1218, 3, cue(4), 10); // Allow for the balcony entrance after the cue.
        lyric(1219, 4, 207000);
        for (unsigned i = 0; i < 4; ++i)
            lyric(static_cast<std::uint16_t>(1231 + i), 5 + i, cue(6 + i), 6);
        lyric(1235, 9, 40250);
    }
    Bytes captions;
    if (!a.recorded_opera && translation) {
        const auto lines = pixel_text(pack, "opera", 0);
        captions.assign(lines.begin(), lines.end());
        opera = captions;
    }
    for (std::size_t at = a.recorded_opera ? pixel_opera_cue_bytes : 0; at < opera.size();) {
        const auto id = read16(opera, at), length = read16(opera, at + 2);
        const auto line = slice(opera, at + 4, length);
        require(!line.empty() && line.back() == 0, "Invalid Opera caption");
        a.messages.at(id) = static_cast<std::uint32_t>(a.script.size());
        append(a.script, line);
        if (translation) translation->messages.at(id).clear();
        at += 4 + length;
    }
    const auto glyphs = decode_glyphs(pack.get("large_font_large_font_rows_1bpp"));
    require(glyphs.size() == a.glyphs.size(), "Invalid dialogue font");
    std::copy(glyphs.begin(), glyphs.end(), a.glyphs.begin());
    copy_bytes(pack.get("font_tables_widths"), a.widths);
    if (translation) {
        for (std::size_t i = 0; i < a.titles.size(); ++i) {
            if (a.titles[i].empty()) continue;
            const auto title = translated_label(pixel_text(pack, "map", i));
            unsigned width = 0;
            for (auto glyph : title) width += translated_advance(a, glyph);
            if (!title.empty() && width < FF6_ROM_VALUE_FIELD_DIALOGUE_TEXT_WIDTH_0) a.titles[i] = title;
        }
        a.translation = std::move(translation);
    }
    if (has_advance_feature(pack, AdvanceFeature::adventures)) {
        const auto den = std::ranges::find(pack.resources, advance_den_resource, &Resource::id);
        if (den != pack.resources.end()) {
            const auto areas = decode_advance_den(den->bytes);
            a.titles.push_back(translated_label(areas.title));
            a.titles.push_back(translated_label(areas.shrine_title));
        }
        const auto items = std::ranges::find(pack.resources, advance_items_resource, &Resource::id);
        if (items != pack.resources.end())
            for (const auto& item : decode_advance_items(items->bytes))
                a.advance_item_names.push_back(translated_label(item.name));
        // These field calls wait for confirmation and contain no live
        // substitutions. Use the same native-width compiler as translated
        // captions, independently of the selected base-game localization.
        const auto messages = decode_advance_dialogue(pack.get(advance_dialogue_resource));
        for (const auto& [id, message] : messages) {
            MessageRules rules;
            rules.choices = message.choices;
            auto script = MessageLayout(a, {}, std::move(rules)).compile(message.text);
            require(id >= a.messages.size() && !script.empty() && script.back() == 0,
                    "Invalid supplemental dialogue");
            a.advance_messages.emplace(id, std::make_shared<const Bytes>(std::move(script)));
        }
    }
    copy_bytes(pack.get("data_c0dfa0_dte_character_pairs"), a.pairs);
    const auto tiles = decode_tiles(pack.get("menu_graphics_window_gfx_4bpp"), 4);
    const auto colors = pack.get("menu_graphics_window_pal_pal");
    require(tiles.size() == 8 * 28 && colors.size() == 8 * 32, "Invalid dialogue window skins");
    for (std::size_t s = 0; s < 8; ++s) {
        for (std::size_t t = 0; t < 28; ++t) {
            a.skins[s][t] = tiles[s * 28 + t];
            for (auto& pixel : a.skins[s][t])
                pixel |= 8U; // Original makes every wallpaper pixel opaque.
        }
        for (std::size_t c = 0; c < 7; ++c)
            a.colors[s][c] = read16(colors, s * 32 + (c + 1) * 2) & 0x7fffU;
    }
    const auto formation = pack.get("data_c036c1_vram_tilemap_pattern_tables");
    require(formation.size() == 352, "Invalid dialogue formation extent");
    for (std::size_t i = 0; i < a.window_tiles.size(); ++i) {
        const auto tile = formation[64 + i];
        require(tile >= 0xe0 && tile <= 0xfb, "Invalid dialogue wallpaper tile");
        a.window_tiles[i] = static_cast<std::uint8_t>(tile - 0xe0U);
    }
    copy_bytes(pack.get("data_c03cd7_wmdata_wave_fill_table"), a.shades);
    for (auto& shade : a.shades) {
        require((shade & 0xe0U) == 0xe0U, "Invalid dialogue shade");
        shade &= 31U;
    }
    copy_bytes(pack.get("data_c03cc7_wmdata_reverse_ramp_table"), a.ending_shades);
    for (auto& shade : a.ending_shades) {
        require((shade & 0xe0U) == 0xe0U, "Invalid ending fade shade");
        shade &= 31U;
    }
    copy_bytes(pack.get("field_dialogue_window_scroll"), a.window_scroll);
    copy_bytes(pack.get("field_dialogue_cursor"), a.cursor);
    const auto text_scroll = pack.get("field_dialogue_text_scroll");
    require(text_scroll.size() == 144, "Invalid dialogue text scroll extent");
    // Initialization keeps the low byte of each signed source word, then clears
    // its high byte. Text coordinates therefore wrap in a 256-pixel canvas.
    for (std::size_t i = 0; i < 72; ++i)
        a.text_scroll[i] = text_scroll[i * 2];
    return a;
}

void compose_field_ending_bars(RasterScene& scene, const FieldDialogueAssets& a) {
    require(scene.width == 256 && scene.height == 224, "Invalid ending field viewport");
    scene.color_effect_rows.resize(scene.height);
    static_assert(FF6_ROM_VALUE_FIELD_VIEWPORT_BOUNDS_3 + 1U == 8U);
    // C0/39A8: the first strip has seven lines; strips 1/2 and 17/18
    // subtract the authored gradient in opposite directions. This replaces
    // map lighting, including fixed-color flashes, for these rows only.
    for (unsigned i = 0; i < 16; ++i) {
        require(a.ending_shades[i] < 32, "Invalid ending fade shade");
        const RasterColorEffect effect{static_cast<Rgb555>(a.ending_shades[i] * 1057U),
                                       ColorBlend::subtract, false};
        scene.color_effect_rows[FF6_ROM_VALUE_FIELD_DIALOGUE_ENDING_BANDS_0 * 8U - 1U + i] = effect;
        scene.color_effect_rows[FF6_ROM_VALUE_FIELD_DIALOGUE_ENDING_BANDS_1 * 8U + 14U - i] = effect;
    }
    // Strips 19..26 select only the blank middle of the dialogue tilemap.
    // Opening a caption replaces these rows using its ordinary text canvas.
    for (unsigned y = FF6_ROM_VALUE_FIELD_DIALOGUE_ENDING_BANDS_2 * 8U - 1U;
         y < (FF6_ROM_VALUE_FIELD_DIALOGUE_ENDING_BANDS_2 + FF6_ROM_VALUE_FIELD_DIALOGUE_ENDING_BANDS_3) * 8U - 1U; ++y) {
        for (auto& layer : scene.layers)
            layer.lines.at(y).enabled = false;
        if (scene.objects)
            scene.objects->lines.at(y).enabled = false;
    }
}

void FieldDialogue::show(const FieldDialogueAssets& a, EventDialogue message, bool ending_bars) {
    require(title_remaining_ == 0,
            "Dialogue overlapping a map title requires retained overlapping window ownership");
    const bool native = message.message < a.messages.size();
    require(native ? a.messages[message.message] < a.script.size()
                   : a.advance_messages.contains(message.message),
            "Dialogue message outside resource");
    require(
        !open() || state_.bottom == message.bottom,
        "Moving an already open dialogue window requires retained overlapping window ownership");
    require(!open() || state_.text_only == message.text_only,
            "Changing an open dialogue presentation requires retained mixed window ownership");
    // GetDlgPtr and event 48/4B do not reset the text cursor, page, buffer, waits
    // or choice result. Those are cleared by their actual consumers.
    release_lyric();
    if (message.text_only && !ending_bars && !a.lyric_ticks.empty()) {
        const auto it = a.lyric_ticks.find(message.message);
        if (it != a.lyric_ticks.end()) lyric_remaining_ = it->second;
    }
    translation_script_ = native ? nullptr : a.advance_messages.at(message.message);
    translation_id_.reset();
    if (native && a.translation && !a.translation->messages.at(message.message).empty())
        translation_id_ = message.message;
    state_.position = native ? a.messages[message.message] : 0U;
    state_.message = message.message;
    state_.text_active = true;
    state_.end_pending = false;
    state_.bottom = message.bottom;
    state_.text_only = message.text_only;
    state_.ending_bars = ending_bars;
    state_.window = DialogueWindow::opening;
}
void FieldDialogue::show_map_title(const FieldDialogueAssets& a, std::uint8_t title) {
    require(title < a.titles.size(), "Map title outside resource");
    require(state_ == FieldDialogueStatus{} && title_remaining_ == 0,
            "Map-title initialization requires fresh map dialogue state");
    unsigned width = 0;
    for (const auto glyph : a.titles[title]) {
        require(glyph >= 32 && glyph < 128, "Invalid map-title glyph");
        width += a.translation ? translated_advance(a, glyph) : a.widths[glyph];
        require(width < FF6_ROM_VALUE_FIELD_DIALOGUE_TEXT_WIDTH_0, "Map title exceeds supported single-line width");
    }
    auto next = *this;
    next.state_.x = static_cast<std::uint8_t>((unsigned{FF6_ROM_VALUE_FIELD_DIALOGUE_TEXT_WIDTH_0} - width) / 2U);
    next.state_.block = next.state_.x / 16U;
    // ShowMapTitle publishes each glyph synchronously using the ordinary text
    // canvas, including the blank-glyph overhang flush at the terminator.
    for (const auto glyph : a.titles[title]) {
        next.draw(a, glyph, bool(a.translation));
        next.publish();
        ++next.state_.position;
    }
    next.newline(a, true);
    next.publish();
    next.state_.key_wait = next.state_.clear_region = 0;
    next.state_.text_active = next.state_.end_pending = true;
    next.title_remaining_ = FF6_ROM_VALUE_FIELD_DIALOGUE_TITLE_HOLD_0;
    *this = std::move(next);
}
void FieldDialogue::close_map_title() {
    if (title_remaining_ == 0)
        return;
    title_remaining_ = 0;
    state_.text_active = state_.end_pending = false;
    state_.clear_region = FF6_ROM_VALUE_FIELD_DIALOGUE_CLEAR_VISITS_0;
}
std::uint8_t FieldDialogue::word_width(const FieldDialogueAssets& a,
                                       const FieldDialogueValues& values) const {
    auto at = std::size_t{state_.position};
    bool buffered = !buffer_.empty();
    std::uint8_t width = 0;
    const auto add = [&](std::uint8_t glyph) { width = wrap8(unsigned{width} + a.widths[glyph]); };
    while (at < a.script.size()) {
        const auto token = a.script[at++];
        if (token >= 128) {
            const auto pair = std::size_t{token & 127U} * 2;
            if (!buffered) {
                if (a.pairs[pair] == 127)
                    return width;
                add(a.pairs[pair]);
            } else
                buffered = false;
            if (a.pairs[pair + 1] == 127)
                return width;
            add(a.pairs[pair + 1]);
        } else if (token >= 32) {
            if (token == 127)
                return width;
            add(token);
        } else {
            if (!buffered) {
                if (token >= 2 && token < 16) {
                    for (auto glyph : name_glyphs(values.names[token - 2U]))
                        add(glyph);
                } else if (token == 26) {
                    for (auto glyph : item_glyphs(a, values.item))
                        add(glyph);
                }
            }
            return width;
        }
    }
    throw std::invalid_argument("Unterminated dialogue word");
}
void FieldDialogue::paint(const FieldDialogueAssets& a, std::uint8_t glyph) {
    require(glyph >= 32, "Dialogue substitution selected an unavailable font glyph");
    const unsigned shift = state_.x & 7U;
    for (std::size_t row = 0; row < 11; ++row) {
        const std::uint32_t raw = a.glyphs[glyph - 32U][row];
        std::uint32_t ink = raw << 16U, shadow = 0;
        if (shift < FF6_ROM_VALUE_FIELD_DIALOGUE_GLYPH_ALIGNMENT_0) {
            ink = std::uint32_t{wrap16(raw << (FF6_ROM_VALUE_FIELD_DIALOGUE_GLYPH_ALIGNMENT_0 - shift))} << 16U;
            shadow = (ink >> 1U) & 0xffff0000U;
        } else if (shift == FF6_ROM_VALUE_FIELD_DIALOGUE_GLYPH_ALIGNMENT_0)
            shadow = (ink >> 1U) & 0xffff0000U;
        else {
            ink >>= shift - FF6_ROM_VALUE_FIELD_DIALOGUE_GLYPH_ALIGNMENT_0;
            shadow = ink >> 1U;
        }
        // DrawLetter copies only the high byte of the overflow word. With the
        // supported 16-pixel source glyphs the omitted low byte is always zero.
        if ((state_.x & 8U) != 0) {
            ink >>= 8U;
            shadow >>= 8U;
        }
        ink_[row] |= ink;
        shadow_[row + 1] |= shadow;
    }
}
void FieldDialogue::stage() {
    require(state_.line < 4 && state_.block < 16, "Dialogue text exceeds native page");
    pending_.fill(0);
    for (std::size_t y = 0; y < 12; ++y)
        for (unsigned x = 0; x < 16; ++x)
            pending_[(y + FF6_ROM_VALUE_FIELD_DIALOGUE_GLYPH_TOP_0) * 16 + x] = static_cast<std::uint8_t>(
                ((ink_[y] >> (31U - x)) & 1U) | (((shadow_[y] >> (31U - x)) & 1U) << 1U));
    destination_ = {state_.line, state_.block};
    text_pending_ = true;
}
void FieldDialogue::draw(const FieldDialogueAssets& a, std::uint8_t glyph, bool title) {
    const auto width = (translation_script_ || title) ? translated_advance(a, glyph) : a.widths[glyph];
    const auto next_x = wrap8(unsigned{state_.x} + width);
    if (next_x >= FF6_ROM_VALUE_FIELD_DIALOGUE_TEXT_WIDTH_0) {
        newline(a, false);
        return;
    }
    paint(a, glyph);
    stage();
    if (((state_.x & 15U) + width) >= 16) {
        for (auto& row : ink_)
            row <<= 16U;
        for (auto& row : shadow_)
            row <<= 16U;
        ++state_.block;
    }
    state_.x = next_x;
}
void FieldDialogue::newline(const FieldDialogueAssets& a, bool page) {
    paint(a, 255); // Flush the retained overhang with the original blank glyph.
    stage();
    state_.x = FF6_ROM_VALUE_FIELD_DIALOGUE_INITIAL_X_0;
    state_.block = 0;
    state_.line = page ? 0 : static_cast<std::uint8_t>((state_.line + 1U) & 3U);
    ink_.fill(0);
    shadow_.fill(0);
    if (state_.line == 0) {
        state_.clear_region = FF6_ROM_VALUE_FIELD_DIALOGUE_CLEAR_VISITS_0;
        state_.key_wait = 2;
    }
}
void FieldDialogue::draw_buffer(const FieldDialogueAssets& a) {
    require(buffer_at_ < buffer_.size(), "Empty dialogue substitution");
    const auto glyph = buffer_[buffer_at_++];
    if (buffer_at_ == buffer_.size()) {
        buffer_.clear();
        buffer_at_ = 0;
        ++state_.position;
    }
    draw(a, glyph);
}
void FieldDialogue::draw_cursor(const FieldDialogueAssets& a, Buttons buttons) {
    require(state_.selection < state_.choices, "Dialogue selection outside choices");
    destination_ = choices_[state_.selection];
    const bool previous = held(buttons, Button::up) || held(buttons, Button::left);
    const bool next = held(buttons, Button::down) || held(buttons, Button::right);
    if (!previous && !next)
        choice_latched_ = false;
    else {
        if (choice_latched_)
            return;
        if (previous && state_.selection > 0) {
            --state_.selection;
            choice_latched_ = true;
        } else if (!previous && state_.selection + 1U < state_.choices) {
            ++state_.selection;
            choice_latched_ = true;
        }
    }
    pending_.fill(0);
    for (std::size_t row = 0; row < 12; ++row)
        for (unsigned x = 0; x < 8; ++x)
            pending_[(row + FF6_ROM_VALUE_FIELD_DIALOGUE_GLYPH_TOP_0) * 16 + x] =
                static_cast<std::uint8_t>(((a.cursor[row] >> (7U - x)) & 1U) |
                                          ((((a.cursor[row] >> 1U) >> (7U - x)) & 1U) << 1U));
    cursor_destination_ = choices_[state_.selection];
    cursor_pending_ = true;
}
void FieldDialogue::update_text(const FieldDialogueAssets& a, const FieldDialogueValues& values,
                                Buttons buttons) {
    if (!state_.text_active)
        return;
    if (state_.pause) {
        --state_.pause;
        return;
    }
    if (state_.key_timer) {
        if ((state_.key_timer & 0x7fffU) == 0) {
            state_.key_timer = 0;
            state_.key_wait = 0;
            state_.choices = 0;
        } else
            --state_.key_timer;
    }
    if (state_.key_wait) {
        if (state_.choices >= 2)
            draw_cursor(a, buttons);
        const bool confirm = held(buttons, Button::a);
        if (state_.key_wait == 1 && confirm) {
            state_.key_wait = 0;
            state_.choices = 0;
            state_.key_timer &= 255U; // The original clears only the timer's high byte.
        } else if (state_.key_wait != 1 && !confirm)
            --state_.key_wait;
        return;
    }
    if (state_.clear_region) {
        --state_.clear_region;
        return;
    }
    if (state_.end_pending) {
        state_.window = DialogueWindow::closing;
        state_.text_active = false;
        return;
    }
    if (values.in_advance_den && state_.message == advance_den_item_notice && !translation_script_) {
        auto script = MessageLayout(a, values, {}).den_item_notice();
        require(!script.empty(), "Empty Advance item notice");
        translation_id_ = state_.message;
        translation_script_ = std::make_shared<const Bytes>(std::move(script));
    } else if (translation_id_ && !translation_script_) {
        const auto id = *translation_id_;
        auto rules = message_rules(a, id);
        if (state_.ending_bars && state_.text_only && rules.automatic && !rules.choices &&
            rules.deadlines.empty())
            rules.ending_ticks = ending_page_ticks(a, values);
        auto script = MessageLayout(a, values, std::move(rules)).compile(a.translation->messages.at(id));
        if (script.empty()) translation_id_.reset(); // Never change a branch list's arity.
        else translation_script_ = std::make_shared<const Bytes>(std::move(script));
    }
    reveal_next(a, values);
}

std::vector<unsigned> FieldDialogue::ending_page_ticks(const FieldDialogueAssets& a,
                                                        const FieldDialogueValues& values) const {
    // Use the ordinary US reader once at layout time. Compressed pairs,
    // live names and implicit wraps all affect the number of visits before
    // C0/832A. Skip pause countdowns and the common window/clear phases.
    FieldDialogue source;
    source.state_.position = a.messages.at(state_.message);
    std::vector<unsigned> pages;
    unsigned ticks = 0;
    while (source.state_.position < a.script.size()) {
        source.reveal_next(a, values);
        if (source.state_.key_wait) return {}; // Input or an implicit page turn.
        if (source.state_.key_timer) {
            if (source.state_.key_timer != 0x8001) return {};
            pages.push_back(ticks);
            const auto end = a.script.at(source.state_.position++);
            if (end == 0) return pages;
            if (end != 19) return {};
            source.newline(a, true);
            source.state_.key_timer = 0;
            source.state_.key_wait = source.state_.clear_region = 0;
            ticks = 0;
        } else {
            ticks += 1U + source.state_.pause;
            source.state_.pause = 0;
        }
    }
    return {};
}

void FieldDialogue::reveal_next(const FieldDialogueAssets& a, const FieldDialogueValues& values) {
    if (!translation_script_ && unsigned{state_.x} + word_width(a, values) >= FF6_ROM_VALUE_FIELD_DIALOGUE_TEXT_WIDTH_0) {
        newline(a, false);
        return;
    }
    if (!buffer_.empty()) {
        draw_buffer(a);
        return;
    }
    const ByteView script = translation_script_ ? *translation_script_ : a.script;
    const auto at = state_.position - (translation_id_ ? a.messages.at(*translation_id_) : 0U);
    const auto token = slice(script, at, 1)[0];
    if (token >= 128 && !translation_script_) {
        const auto at = std::size_t{token & 127U} * 2;
        buffer_ = {a.pairs[at], a.pairs[at + 1]};
        draw_buffer(a);
        return;
    }
    if (token >= 32) {
        draw(a, token);
        ++state_.position;
        return;
    }
    if (token >= 2 && token < 16) {
        buffer_ = name_glyphs(values.names[token - 2U]);
        draw_buffer(a);
        return;
    }
    // A glyph crossing a 16-pixel block normally publishes its right edge
    // with the next letter or newline. Translated pauses can intervene there.
    // Use the wait's own visit to publish it without changing cue timing.
    if ((translation_script_ || a.translation || a.recorded_opera) &&
        (token == 16 || token == 17 || token == 22 || token == 29) &&
        state_.line == destination_.line && state_.block == destination_.block + 1U)
        stage();
    switch (token) {
    case 0:
        newline(a, true);
        state_.end_pending = true;
        break;
    case 1:
        newline(a, false);
        ++state_.position;
        break;
    case 16:
        state_.pause = FF6_ROM_VALUE_FIELD_DIALOGUE_FIXED_PAUSE_0;
        ++state_.position;
        break;
    case 17:
        state_.pause =
            static_cast<std::uint16_t>(unsigned{slice(script, at + 1U, 1)[0]} * FF6_ROM_VALUE_FIELD_DIALOGUE_PAUSE_UNIT_0);
        state_.position += 2;
        break;
    case 18:
        state_.key_timer = 0x8001;
        ++state_.position;
        break;
    case 19:
        newline(a, true);
        ++state_.position;
        break;
    case 20: {
        const auto count = slice(script, at + 1U, 1)[0];
        require(count > 0 && count < 128, "Dialogue tab exceeds supported buffer");
        buffer_.assign(count, 127);
        ++state_.position;
        break;
    }
    case 21:
        require(state_.choices < choices_.size(), "Too many dialogue choices");
        choices_[state_.choices++] = {state_.line, state_.block};
        // Proportional padding reaches the right block to within a couple
        // of pixels. Give both columns the same inset from the hand.
        if (translation_id_ && state_.block)
            state_.x = static_cast<std::uint8_t>(state_.block * 16U + FieldDialogueStatus{}.x);
        draw(a, 255);
        ++state_.position;
        break;
    case 22:
        state_.key_timer = static_cast<std::uint16_t>(
            0x8000U | (unsigned{slice(script, at + 1U, 1)[0]} * FF6_ROM_VALUE_FIELD_DIALOGUE_PAUSE_UNIT_0));
        state_.key_wait = 1;
        state_.position += 2;
        break;
    case 25: {
        require(values.gil > 0 && values.gil <= 9999999,
                "Dialogue quantity has no supported decimal representation");
        auto number = values.gil;
        do {
            buffer_.push_back(static_cast<std::uint8_t>(number % 10U + 0x54U));
            number /= 10U;
        } while (number);
        std::reverse(buffer_.begin(), buffer_.end());
        draw_buffer(a);
        break;
    }
    case 26:
        buffer_ = item_glyphs(a, values.item);
        draw_buffer(a);
        break;
    case 27:
        // USA code retains the Japanese four-byte stride and length. Do not
        // silently replace it with the nominal seven-byte English name record.
        buffer_ = name_glyphs(slice(a.spell_names, std::size_t{values.spell} * 4 + 1, 4));
        draw_buffer(a);
        break;
    case 28: // Synthetic centered-line origin. No glyph publication or extra pause.
        require(translation_script_ && state_.x == FF6_ROM_VALUE_FIELD_DIALOGUE_INITIAL_X_0, "Invalid centered field line");
        state_.x = slice(script, at + 1U, 1)[0];
        state_.block = state_.x / 16;
        state_.position += 2;
        break;
    case 29:
        require(translation_script_ && state_.ending_bars, "Invalid ending caption pause");
        state_.pause = read16(script, at + 1U);
        state_.position += 3;
        break;
    default:
        throw std::invalid_argument("Unsupported extended dialogue font command");
    }
}
// Retain only the painted last page. The logical close must still release
// the event runner on its original tick, including the final balcony walk.
void FieldDialogue::release_lyric() {
    if (holding_lyric()) {
        pixels_.fill(0);
        bands_.fill(0);
    }
    lyric_remaining_ = 0;
}
void FieldDialogue::update_window() {
    if (state_.window == DialogueWindow::opening && state_.phase < FF6_ROM_VALUE_FIELD_DIALOGUE_WINDOW_PHASES_0) {
        const unsigned inset = (unsigned{FF6_ROM_VALUE_FIELD_DIALOGUE_WINDOW_PHASES_0} - 1U) - state_.phase;
        ++state_.phase;
        for (unsigned strip = inset; strip < (unsigned{FF6_ROM_VALUE_FIELD_DIALOGUE_WINDOW_PHASES_0} * 2U - 1U) - inset; ++strip)
            bands_[strip] = state_.phase;
    } else if (state_.window == DialogueWindow::closing) {
        if (state_.phase == 0)
            state_.window = DialogueWindow::closed;
        else {
            --state_.phase;
            const unsigned inset = (unsigned{FF6_ROM_VALUE_FIELD_DIALOGUE_WINDOW_PHASES_0} - 1U) - state_.phase;
            if (!holding_lyric())
                bands_[inset] = bands_[(unsigned{FF6_ROM_VALUE_FIELD_DIALOGUE_WINDOW_PHASES_0} * 2U - 2U) - inset] = 0;
        }
    }
}
void FieldDialogue::advance(const FieldDialogueAssets& a, const FieldDialogueValues& values,
                            Buttons buttons, std::optional<std::uint8_t> music_cue) {
    auto next = *this;
    // The five bottom captions are asynchronous. The SNES choreography can
    // still be moving an actor when the recording changes singers. Publish
    // on the heard cue, once, without accelerating movement or event timers.
    if (next.next_duet_cue_ && next.next_duet_cue_ <= 5 && music_cue &&
        *music_cue >= next.next_duet_cue_ && *music_cue <= 5) {
        next.show(a, {static_cast<std::uint16_t>(1230 + *music_cue), true, true});
        next.next_duet_cue_ = static_cast<std::uint8_t>(*music_cue + 1);
    }
    if (next.lyric_remaining_ == 1)
        next.release_lyric();
    else if (next.lyric_remaining_)
        --next.lyric_remaining_;
    if (next.title_remaining_ == 1)
        next.close_map_title();
    else if (next.title_remaining_ != 0)
        --next.title_remaining_;
    next.update_text(a, values, buttons);
    next.update_window();
    *this = std::move(next);
}
void FieldDialogue::publish() {
    const auto transfer = [&](Position at, unsigned width, unsigned source_x) {
        require(at.line < 4 && at.block < 16, "Dialogue publication outside page");
        for (std::size_t y = 0; y < 16; ++y)
            for (unsigned x = 0; x < width; ++x)
                pixels_[(std::size_t{at.line} * 16 + y) * 256 + at.block * 16 + x] =
                    pending_[y * 16 + source_x + x];
    };
    if (cursor_pending_) {
        transfer(destination_, 8, 8);
        transfer(cursor_destination_, 8, 0);
        cursor_pending_ = false;
    }
    if (text_pending_) {
        transfer(destination_, 16, 0);
        text_pending_ = false;
    }
    if (!holding_lyric() && state_.clear_region > 0 && state_.clear_region < FF6_ROM_VALUE_FIELD_DIALOGUE_CLEAR_VISITS_0) {
        const unsigned region = unsigned{FF6_ROM_VALUE_FIELD_DIALOGUE_CLEAR_VISITS_0} - 1U - state_.clear_region;
        // Tile numbering interleaves top/bottom tiles. A 28-tile clear removes
        // 112x16 pixels, not a 224x8 horizontal strip. The unused tail survives.
        for (unsigned y = (region / 2U) * 16; y < (region / 2U + 1U) * 16; ++y)
            std::fill_n(pixels_.begin() + y * 256 + (region % 2U) * FF6_ROM_VALUE_FIELD_DIALOGUE_CLEAR_WIDTH_0, FF6_ROM_VALUE_FIELD_DIALOGUE_CLEAR_WIDTH_0, 0);
    }
}
bool FieldDialogue::consume(const FieldDialogueAssets& a, FieldEventRunner& events,
                            EventFlagAccess& flags) {
    const auto& request = events.pending_request();
    if (!request)
        return false;
    if (const auto* message = std::get_if<EventDialogue>(&request->operation)) {
        auto next = *this;
        if (a.recorded_opera && message->message >= 1231 && message->message <= 1235 &&
            message->bottom && message->text_only) {
            // The first request arms the sequence. Later requests still
            // complete normally but cannot replay an already published cue.
            if (message->message == 1231) next.next_duet_cue_ = 1;
        } else {
            next.next_duet_cue_ = 0;
            next.show(a, *message, flags.test(0x2c0));
        }
        events.complete_request(request->identity, flags);
        *this = std::move(next);
        return true;
    }
    if (std::holds_alternative<EventDialogueSelection>(request->operation)) {
        events.complete_request(request->identity, flags, {}, {}, state_.selection);
        state_.selection = 0;
        return true;
    }
    return false;
}

void FieldDialogue::compose(RasterScene& scene, const FieldDialogueAssets& a, std::uint8_t skin,
                            const std::array<Rgb555, 128>& colors,
                            std::optional<std::array<std::size_t, 2>> underlay) const {
    require(scene.width == 256 && scene.height == 224 && skin < 8,
            "Invalid dialogue viewport/skin");
    const bool title = title_remaining_ != 0;
    if (!title && std::all_of(bands_.begin(), bands_.end(), [](auto phase) { return phase == 0; }))
        return;
    if (state_.text_only && !state_.ending_bars) {
        require(underlay && (*underlay)[0] < scene.layers.size() &&
                    (*underlay)[1] < scene.layers.size() && (*underlay)[0] != (*underlay)[1],
                "Text-only dialogue requires both field backgrounds, including hidden ones");
        require(scene.blend_rows.empty() || scene.blend_rows.size() == scene.height,
                "Invalid dialogue row blend extent");
        scene.blend_rows.resize(scene.height);
    }
    TileLayer window;
    window.columns = 32;
    window.rows = 9;
    window.wrap_y = false;
    window.tiles.assign(a.skins[skin].begin(), a.skins[skin].end());
    std::array<Rgb555, 16> wallpaper{};
    std::copy_n(colors.begin() + FF6_ROM_VALUE_FIELD_DIALOGUE_WALLPAPER_PALETTE_0 * 16, 16, wallpaper.begin());
    window.palettes.push_back(wallpaper);
    for (auto tile : a.window_tiles)
        window.cells.push_back({tile, 0, 11});
    window.lines.resize(224);
    for (auto& line : window.lines)
        line.enabled = false;
    TileLayer text;
    text.columns = 32;
    text.rows = 8;
    text.wrap_x = text.wrap_y = false;
    text.palettes.push_back({});
    std::copy_n(colors.begin(), 4, text.palettes[0].begin());
    text.lines.resize(224);
    for (auto& line : text.lines)
        line.enabled = false;
    for (unsigned ty = 0; ty < 8; ++ty)
        for (unsigned tx = 0; tx < 32; ++tx) {
            Tile tile{};
            for (unsigned y = 0; y < 8; ++y)
                for (unsigned x = 0; x < 8; ++x)
                    tile[y * 8 + x] = pixels_[(ty * 8 + y) * 256 + tx * 8 + x];
            text.cells.push_back({static_cast<std::uint32_t>(text.tiles.size()), 0, 12});
            text.tiles.push_back(tile);
        }
    // The field's first band is seven scanlines; tile row 1 starts at y=7.
    const unsigned top = !title && state_.bottom
        ? FF6_ROM_VALUE_FIELD_DIALOGUE_BOTTOM_BAND_0 * 8U - 1U
        : FF6_ROM_VALUE_FIELD_DIALOGUE_TOP_BAND_0 * 8U - 1U;
    constexpr std::array<unsigned, 5> shade_starts{
#include "rom-materials/field_dialogue_shade_starts.inc"
    };
    constexpr std::array<unsigned, 4> scroll_starts{
#include "rom-materials/field_dialogue_scroll_starts.inc"
    };
    unsigned map_resume = top;
    for (unsigned strip = 0; strip < (title ? FF6_ROM_VALUE_FIELD_DIALOGUE_TITLE_BANDS_0 + 1U : unsigned{FF6_ROM_VALUE_FIELD_DIALOGUE_WINDOW_PHASES_0} * 2U - 1U); ++strip) {
        const unsigned phase = title ? unsigned{FF6_ROM_VALUE_FIELD_DIALOGUE_WINDOW_PHASES_0} : bands_[strip];
        if (!phase)
            continue;
        map_resume = top + (strip + 1U) * 8U;
        const unsigned inset = unsigned{FF6_ROM_VALUE_FIELD_DIALOGUE_WINDOW_PHASES_0} - phase;
        for (unsigned row = 0; row < 8; ++row) {
            const unsigned y = top + strip * 8 + row;
            const unsigned local = (strip - inset) * 8 + row;
            if (!scene.blend_spans.empty())
                scene.blend_spans.at(y) = {FF6_ROM_VALUE_FIELD_VIEWPORT_BOUNDS_0,
                                         FF6_ROM_VALUE_FIELD_VIEWPORT_BOUNDS_1 + 1U};
            // UpdateOpenText preserves the ending's row color settings.
            // Ordinary text-only and wallpaper windows replace them.
            if (!(state_.text_only && state_.ending_bars) && !scene.color_effect_rows.empty())
                scene.color_effect_rows.at(y).reset();
            for (std::size_t i = 0; i < scene.layers.size(); ++i) {
                auto& line = scene.layers[i].lines.at(y);
                if (state_.text_only && !state_.ending_bars &&
                    (i == (*underlay)[0] || i == (*underlay)[1])) {
                    line.enabled = true;
                    line.coverage = RasterCoverage{true, false};
                    // DlgTextOpenBGLocTbl selects $81D3. These strips expose
                    // the field at full resolution even during BattleMosaic.
                    line.sample_width = 1;
                    line.sample_row.reset();
                    // Text-only strips select color math off, including an
                    // active field fixed-color ramp below the dialogue.
                    line.blend = ColorBlend::none;
                } else
                    line.enabled = false;
            }
            if (scene.objects) {
                auto& line = scene.objects->lines.at(y);
                if (state_.text_only && !state_.ending_bars) {
                    line.enabled = true;
                    line.coverage = RasterCoverage{true, false};
                } else
                    line.enabled = false;
            }
            if (state_.text_only && !state_.ending_bars)
                scene.blend_rows[y] = CompositeBlend{};
            auto& background = window.lines[y];
            background.enabled = !state_.text_only;
            background.left = FF6_ROM_VALUE_FIELD_VIEWPORT_BOUNDS_0;
            background.right = FF6_ROM_VALUE_FIELD_VIEWPORT_BOUNDS_1 + 1U;
            background.offset_y =
                -static_cast<std::int32_t>(top) +
                (title        ? (strip == FF6_ROM_VALUE_FIELD_DIALOGUE_TITLE_BANDS_0 ? FF6_ROM_VALUE_FIELD_DIALOGUE_TITLE_WINDOW_SCROLL_0 : 0)
                 : phase == FF6_ROM_VALUE_FIELD_DIALOGUE_WINDOW_PHASES_0 ? 0
                              : signed8(a.window_scroll[scroll_starts[phase - 1] + local]));
            background.operand = static_cast<Rgb555>(
                unsigned{a.shades[(title ? FF6_ROM_VALUE_FIELD_DIALOGUE_TITLE_SHADE_ORIGIN_0 : shade_starts[phase - 1]) + local]} * 1057U);
            background.blend = local < (title ? FF6_ROM_VALUE_FIELD_DIALOGUE_TITLE_BLEND_SPAN_0 : (phase * 16U - 8U) / 2)
                                   ? ColorBlend::add
                                   : ColorBlend::subtract;
            // Title source sections overlap: every displayed row selects -6.
            const unsigned scroll =
                title ? unsigned{FF6_ROM_VALUE_FIELD_DIALOGUE_TITLE_TEXT_SCROLL_0} : a.text_scroll[phase == FF6_ROM_VALUE_FIELD_DIALOGUE_WINDOW_PHASES_0 ? strip * 8 + row : row];
            // Text formation starts on tile row 1/18, at x=16. Discard its
            // blank surrounding rows instead of wrapping the 64-pixel page.
            const unsigned text_y = (y + 1U + scroll) & 255U;
            const unsigned origin = top + 1U;
            if (text_y >= origin && text_y < origin + 64U) {
                auto& line = text.lines[y];
                line.enabled = true;
                line.left = FF6_ROM_VALUE_FIELD_DIALOGUE_TEXT_LEFT_0;
                line.right = FF6_ROM_VALUE_FIELD_DIALOGUE_TEXT_RIGHT_0;
                line.offset_x = -FF6_ROM_VALUE_FIELD_DIALOGUE_TEXT_LEFT_0;
                line.offset_y =
                    static_cast<std::int32_t>(text_y - origin) - static_cast<std::int32_t>(y);
            }
        }
    }
    // Title and dialogue strips disable mosaic ($81B3/$81D3). When the
    // contiguous window ends, the first map row ($8233) starts a new block.
    // The top and side clipping masks alone never reset the sampling origin.
    for (auto& layer : scene.layers) {
        const auto width = layer.lines.at(map_resume).sample_width;
        if (width <= 1)
            continue;
        for (unsigned y = map_resume; y < scene.height; ++y)
            layer.lines[y].sample_row = static_cast<std::int32_t>(y - (y - map_resume) % width);
    }
    if (!state_.text_only)
        scene.layers.push_back(std::move(window));
    scene.layers.push_back(std::move(text));
}
} // namespace ff6
