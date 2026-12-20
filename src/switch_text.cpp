#include "ff6/switch_text.hpp"
#include "ff6/switch_package.hpp"
#include <algorithm>
#include <charconv>
#include <map>
#include <stdexcept>

namespace ff6 {
namespace {
using View = std::string_view;
using Dictionary = std::map<View, View>;
using Tables = std::map<std::string, std::vector<std::string>, std::less<>>;

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
View checked(const std::vector<UnityTextAsset>& assets, View name, View hash) {
    const auto it = std::ranges::find(assets, name, &UnityTextAsset::name);
    require(it != assets.end() && hex(sha256(it->data)) == hash,
            "Unsupported Pixel Remaster English text revision");
    View data(reinterpret_cast<const char*>(it->data.data()), it->data.size());
    if (data.starts_with("\xef\xbb\xbf")) data.remove_prefix(3);
    return data;
}
View take(View& source, char separator) {
    const auto end = source.find(separator);
    const auto field = source.substr(0, end);
    source.remove_prefix(end == source.npos ? source.size() : end + 1);
    return field;
}
// A remaster entry can cover more than one SNES message. Keep the event's
// waits and branches between them, including the two possible continuations
// of the same question. Split before converting the remaster's page markers.
std::string dialogue_segment(unsigned id, std::string message) {
    // The party switch is Y on the SNES. The Switch also describes a
    // different formation screen and a quick-save facility the port lacks.
    if (id == 55 || id == 878 || id == 2615 || id == 2963) {
        const auto button = id == 55 ? 54U : id == 878 ? 52U : 14U;
        require(message.at(button) == 'L', "Unexpected party-switch instruction");
        message[button] = 'Y';
        if (id == 878) message.erase(message.rfind("<P>"));
    }
    // Keep instructions relevant to the base game's input and command model.
    // Spans refer to the authenticated English sheet, in descending order.
    if (id == 602 || id == 611 || id == 616 || id == 629 || id == 933 || id == 1748)
        return message.substr(0, message.find("<P>"));
    if (id == 607) {
        message.erase(145);
        message.replace(133, 4, "X").replace(70, 6, "B").replace(44, 7, "A");
    }
    if (id == 934) {
        message.replace(308, 6, "B").erase(178, 271 - 178).replace(54, 7, "A");
        message.erase(0, message.find("<P>") + 5);
    }
    if (id == 1315)
        message.replace(341, 7, "A").replace(310, 6, "B").replace(173, 4, "X").replace(10, 7, "A");
    const bool speech = id == 1644 || id == 1645;
    if (!speech && id != 2331 && id != 2699 && id != 2920 && id != 2921 && id != 2922)
        return message;
    const View marker = speech ? "<PRESS>\\n" : "<P>\\n";
    const auto at = message.find(marker);
    require(at != message.npos, "Missing shared dialogue page boundary");
    if (id == 1644 || id == 2920) return message.substr(0, at);
    message.erase(0, at + marker.size());
    return message.substr(0, message.find(marker));
}
template<class F> void lines(View source, F visit) {
    while (!source.empty()) {
        auto row = take(source, '\n');
        if (row.ends_with('\r')) row.remove_suffix(1);
        if (!row.empty()) visit(row);
    }
}
unsigned number(View s) {
    unsigned result = 0;
    auto parsed = std::from_chars(s.data(), s.data() + s.size(), result);
    require(parsed.ec == std::errc{} && parsed.ptr == s.end(), "Invalid Switch text identifier");
    return result;
}
// These four authenticated master sheets use plain comma-separated columns.
// Join via the ability selected by the command, not the ordinal of its name.
template<class F> void records(View csv, F visit) {
    take(csv, '\n');
    lines(csv, [&](View row) {
        std::vector<View> fields;
        while (!row.empty()) fields.push_back(take(row, ','));
        visit(fields);
    });
}
template<class F> void monster_labels(SwitchMusicPackage& package, F add) {
    const auto master = extract_unity_text_assets(package.read_music_catalog_bundle());
    std::map<unsigned, View> special;
    std::map<unsigned, unsigned> commands;
    std::map<unsigned, View> groups;
    records(checked(master, "content", "1d74b5e3ffbc78f64f4aff707d464b23405845998023afae836c3ba9d0fd06b9"),
            [&](const auto& f) {
        if (f.at(5) == "4" && f.at(1).starts_with("MSG_MON_ATK_"))
            special[number(f.at(6))] = f.at(1);
    });
    records(checked(master, "command", "803c165edfb5a1fc4d370bde4c336936c4ea53e36970a7f82260fe2f979c15ab"),
            [&](const auto& f) { commands[number(f.at(0))] = number(f.at(11)); });
    records(checked(master, "command_group", "97b35e9b8fddd4d3e27160f799b1e6235de139f854e7257e9a9a586c47281cd5"),
            [&](const auto& f) {
        const auto cmd = commands.find(number(f.at(2)));
        if (cmd == commands.end()) return;
        const auto name = special.find(cmd->second);
        if (name != special.end()) groups[number(f.at(1))] = name->second;
    });
    records(checked(master, "monster", "99695f2e0a5bdf44b07cce551aea253ec1c4320d8b8edf2056412258f6951c69"),
            [&](const auto& f) {
        const auto id = number(f.at(0));
        if (id == 0 || id > 384 || id == 311 || id == 312 || f.at(1) == "None") return;
        add("monster", id - 1, f.at(1));
        const auto group = groups.find(number(f.at(f.size() - 3)));
        if (group != groups.end() && group->second != "MSG_MON_ATK_52") add("special", id - 1, group->second);
    });
}
std::string plain(View input) {
    std::string out;
    while (!input.empty()) {
        if (input.starts_with("<IC_")) {
            take(input, '>');
        } else if (input.starts_with("\\n")) {
            out += ' ';
            input.remove_prefix(2);
        } else if (input.starts_with("ñ")) {
            out += 'n';
            input.remove_prefix(2);
        } else {
            out += input.front();
            input.remove_prefix(1);
        }
    }
    return out;
}
Bytes serialize(const Tables& tables) {
    Bytes out;
    append16(out, static_cast<std::uint16_t>(tables.size()));
    Bytes body;
    auto offset = [&] { return static_cast<std::uint32_t>(2 + tables.size() * 12 + body.size()); };
    for (const auto& [name, rows] : tables) {
        append32(out, offset());
        append16(out, static_cast<std::uint16_t>(name.size()));
        append16(out, static_cast<std::uint16_t>(rows.size()));
        body.insert(body.end(), name.begin(), name.end());
        append32(out, offset());
        auto end = static_cast<std::uint32_t>(offset() + 4 * (rows.size() + 1));
        append32(body, end);
        for (const auto& text : rows) {
            end += static_cast<std::uint32_t>(text.size());
            append32(body, end);
        }
        for (const auto& text : rows) body.insert(body.end(), text.begin(), text.end());
    }
    append(out, body);
    verify_pixel_text(out);
    return out;
}
} // namespace

void add_switch_text(ContentPack& pack, SwitchMusicPackage& package,
                     const std::function<void()>& checkpoint) {
    require(!has_pixel_text(pack), "Duplicate English translation");
    const auto assets = extract_unity_text_assets(package.read_message_bundle());
    Dictionary messages, speakers;
    std::vector<View> story;
    const auto read = [&](Dictionary& dict, View table, bool index) {
        lines(table, [&](View row) {
            const auto code = take(row, '\t');
            require(dict.emplace(code, row).second, "Duplicate English message ID");
            if (index && !code.starts_with("SPEAKER_")) story.push_back(code);
        });
    };
    read(messages, checked(assets, "system_en", "22b13533175a9d7849dd67f96547a8245c671e1db8481b499e52672df2b38fdf"), false);
    read(messages, checked(assets, "story_mes_en", "e5dec8ac2f62692cf0b971e45601b4f4b4ad7eb3f1b0364e987b189c1dde445b"), true);
    read(speakers, checked(assets, "story_cha_en", "4a59182b8135dc5078c5db271649e68910c78834caad96c37b17efd8c09af74b"), false);
    const auto lookup = [&](View key) {
        auto row = messages.find(key);
        if (row == messages.end()) throw std::runtime_error("Missing English text ID " + std::string(key));
        return std::string(row->second);
    };
    const auto speaker = [&](View key) { return std::string(speakers.at(key)); };
    Tables tables;
    const auto add_value = [&](View table, std::size_t id, std::string text) {
        auto& rows = tables[std::string(table)];
        if (rows.size() <= id) rows.resize(id + 1);
        if (!rows[id].empty() && rows[id] != text)
            throw std::runtime_error("Conflicting translation IDs in " + std::string(table) + " " + std::to_string(id));
        rows[id] = std::move(text);
    };
    const auto add = [&](View table, std::size_t id, View key) { add_value(table, id, lookup(key)); };
    const auto word = [&](View prefix, unsigned id) {
        auto text = plain(lookup(std::string(prefix) + (id < 10 ? "0" : "") + std::to_string(id)));
        if (const auto pos = text.find("(MOG)"); pos != text.npos)
            text.replace(pos, 5, lookup("MSG_CHAR_NAME_11"));
        return text;
    };
    monster_labels(package, add);
    if (checkpoint) checkpoint();
#include "pixel_name_ids.hpp"
#include "pixel_menu_ids.hpp"
#include "pixel_battle_ids.hpp"
    add_value("opera", 0, switch_opera_captions(pack, assets));
    // Expand DTE pairs for native speech, tutorial pages and prices. Stop before any
    // answers. Control arguments are never part of a word or amount.
    const auto native_prompt = [&](unsigned id, auto consume, bool speech = false) {
        const auto text = pack.get("text_dlg_bin");
        std::size_t at = read16(pack.get("text_dlg_ptr_bin"), id * 2U);
        if (id >= read16(pack.get("text_dlg_bank_bin"), 0)) at += 65536;
        const auto pairs = pack.get("data_c0dfa0_dte_character_pairs");
        while (at < text.size() && text[at] && text[at] != 21) {
            const auto code = text[at++];
            if (code >= 128) {
                consume(pairs[(code - 128U) * 2]);
                consume(pairs[(code - 128U) * 2 + 1]);
            } else if (code == 17 || code == 20 || code == 22) {
                require(!speech, "Unexpected operand in native speech");
                ++at;
            } else consume(code);
        }
        require(at < text.size() && (!speech || !text[at]), "Incomplete native dialogue");
    };
    const auto price = [&](unsigned id) {
        std::string digits;
        native_prompt(id, [&](unsigned code) {
            if (code >= 0x54 && code <= 0x5d) digits.push_back(static_cast<char>('0' + code - 0x54));
        });
        require(!digits.empty() && digits.size() <= 5, "Invalid native dialogue price");
        return digits;
    };
    const auto caption = [&](unsigned id, const std::vector<unsigned>& parts) {
        std::string row;
        for (auto index : parts) {
            auto key = story.at(index);
            if (key.find("_c_") != View::npos) row += "<CHOICE>";
            else {
                // Both interjections share one asynchronous SNES window.
                // Its caller changes scenes without waiting for page input.
                if (!row.empty() && !row.ends_with("<AUTO_P>"))
                    row += (id == 343 || id == 2322) ? "\\n" : "<P>";
                auto actor = speaker(key);
                if (!actor.empty()) row += actor + ": ";
            }
            auto message = dialogue_segment(id, lookup(key));
            // These fixed chest prompts don't receive the dynamic item ID.
            if (id == 287 || id == 288)
                message.replace(message.find("(ITEM_N)"), 8, tables.at("item").at(id == 287 ? 232 : 235));
            if (const auto pos = message.find("(KINGAKU)"); pos != message.npos)
                message.replace(pos, 9, price(id));
            row += message;
        }
        add_value("dialogue", id, std::move(row));
    };
#include "pixel_story_ids.hpp"

    // The SNES name operands and Switch speaker keys are ordered differently.
    // Keep the symbolic references so a later rename still affects the line.
    const auto pages = [&](unsigned id, bool speech = false) {
        std::vector<std::string> result(1);
        native_prompt(id, [&](unsigned c) {
            auto& line = result.back();
            if (c == 19) result.emplace_back();
            else if (c == 1) line += speech ? "\\n" : " ";
            else if (c == 127) line += ' ';
            else if (speech && c >= 2 && c < 16) {
                constexpr std::uint8_t speakers_by_actor[]{1, 2, 7, 5, 3, 4, 6, 12, 13, 9, 10, 8, 14, 11};
                const auto key = speakers_by_actor[c - 2];
                line += lookup(std::string(key < 10 ? "SPEAKER_0" : "SPEAKER_") + std::to_string(key));
            } else if (speech && c == 16) line += "<WAIT00>";
            else if (c >= 32 && c < 58) line += static_cast<char>('A' + c - 32);
            else if (c >= 58 && c < 84) line += static_cast<char>('a' + c - 58);
            else if (c == 0x5e) line += '!';
            else if (c == 0x5f) line += '?';
            else if (c == 0x61) line += ':';
            else if (c == 0x62 || c == 0x73) line += '"';
            else if (c == 0x63) line += '\'';
            else if (c == 0x65) line += '.';
            else if (c == 0x66) line += ',';
            else if (c == 0x67) line += "...";
            else throw std::runtime_error("Unexpected glyph in native dialogue");
        }, speech);
        return result;
    };
    auto& dialogue = tables.at("dialogue");
    // These SNES event branches have no matching remaster caption. Route
    // the original English through the same proportional layout. Leave the
    // timed blank (1749) and the three post-return records untouched.
    for (auto id : {646U, 1311U, 1336U, 1346U, 1661U, 1662U, 1668U, 1670U,
                    1672U, 1900U, 2206U, 2366U, 2367U}) {
        std::string text;
        for (const auto& page : pages(id, true)) {
            if (!text.empty()) text += "<P>";
            text += page;
        }
        add_value("dialogue", id, std::move(text));
    }

    // CA/A744 still teaches Start for the map. The corresponding Switch
    // flight lesson describes the same strafe and quick turns, with ZL for Y.
    // Both authenticated directions share a phrase at the join. Keep the
    // shorter native button clause so the landing tip fits on the same page.
    const auto flight = story.at(2527);
    const auto native_controls = pages(1318);
    auto controls = lookup(flight);
    const auto& strafe = native_controls.at(1);
    constexpr std::size_t native_prefix = 46, remaster_prefix = 64, common_length = 8;
    require(strafe.compare(native_prefix, common_length, controls, remaster_prefix, common_length) == 0,
            "Incompatible airship directions");
    controls.replace(0, remaster_prefix, strafe, 0, native_prefix);
    add_value("dialogue", 1318, speaker(flight) + ": " + native_controls.at(0) + "<P>" + controls);

    // Preserve the relevant US instructions and use the selected terminology.
    for (auto id : {611U, 616U}) dialogue.at(id) += "<P>" + pages(id).at(1);
    auto commands = pages(613).at(0);
    commands.replace(commands.rfind('"', commands.size() - 2) + 1, 7, tables.at("command").at(21));
    dialogue.at(613) = commands + "<P>" + dialogue.at(613);
    auto saving = pages(1748);
    auto currency = tables.at("menu").at(30);
    currency.at(0) = static_cast<char>(currency.at(0) + ('a' - 'A'));
    saving.at(2).replace(11, 2, currency);
    for (unsigned i = 1; i < saving.size(); ++i) dialogue.at(1748) += "<P>" + saving[i];

    // The title and sign restoration options are independent. Keep both
    // spellings in this pack so selecting artwork never changes the text hash.
    const auto original = pages(1062).at(0).substr(42, 4);
    auto friends = dialogue.at(1346);
    const auto lower = friends.substr(friends.size() - 5, 4);
    const auto restored = dialogue.at(1062).substr(49, 3);
    add_value("sign", 0, std::string(dialogue.at(1062)).replace(49, 3, original));
    add_value("sign", 1, std::string(dialogue.at(1606)).replace(5, 3, lower));
    add_value("sign", 2, std::string(dialogue.at(2326)).replace(46, 3, lower));
    add_value("sign", 3, friends.replace(friends.size() - 5, 4, restored));
    if (checkpoint) checkpoint();
    pack.resources.push_back({std::string(pixel_text_resource), serialize(tables)});
}
} // namespace ff6
