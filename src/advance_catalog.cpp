#include "ff6/advance_items.hpp"
#include "ff6/advance_den.hpp"
#include "ff6/advance_catalog.hpp"
#include <algorithm>
#include <array>
#include <bitset>

namespace ff6 {
namespace {
constexpr std::size_t book = 0x15ccc0, player = 0x160b0c;
constexpr std::size_t book_pages = 384, base_pages = 349, tracks = 75;
constexpr std::uint16_t first_spell = 0xa58, first_monster = 0x40f, first_song = 0x9d4;
// US TEXT keeps the eight cast labels in summon action order, separate from
// the four owners and their menu descriptions, including alternate outcomes.
constexpr std::size_t magic_labels = 14 + 8;
constexpr std::uint16_t magic_label_id(std::size_t index) {
    return static_cast<std::uint16_t>(index < 14 ? first_spell + index : 0x3be + index - 14);
}

void check(bool valid) {
    if (!valid) throw std::invalid_argument("Invalid Advance catalog");
}

// The US menu TEXT directory uses offsets relative to the language header
// immediately before the signature. Entry zero supplies the glyph alphabet.
// The dialogue bank has a different dictionary and cannot use this one.
class MenuStrings {
    static constexpr std::size_t base = 0x1654f8;
    ByteView data_;
    std::array<char, 256> characters_{};
    std::size_t count_;
    ByteView entry(std::size_t index) const {
        check(index < count_);
        const auto first = read32(data_, 16 + index * 4);
        const auto last = read32(data_, index + 1 == count_ ? 12 : 20 + index * 4);
        check(first >= 16 + 4 * count_ && last > first);
        return slice(data_, first, last - first);
    }
  public:
    explicit MenuStrings(ByteView rom)
        : data_(slice(rom, base, read32(rom, base + 12))), count_(read16(data_, 9)) {
        check(read32(data_, 4) == 0x54584554 && data_[8] == 1 && count_ == 2694);
        const auto alphabet = entry(0);
        check(alphabet.size() == 73);
        for (std::size_t i = 0; i < 62; ++i) {
            const auto code = alphabet[i];
            check(code && !characters_[code]);
            characters_[code] = static_cast<char>(i < 26 ? 'A' + i :
                                                  i < 52 ? 'a' + i - 26 : '0' + i - 52);
        }
        characters_[0] = ' ';
        characters_[alphabet[62]] = '!';
        characters_[alphabet[63]] = '?';
        characters_[alphabet[64]] = '-';
        characters_[alphabet[66]] = '/';
        characters_[alphabet[68]] = '&';
        characters_[alphabet[71]] = '.';
        characters_[0x2b] = '\'';
        characters_[0x36] = ':';
        characters_[0x37] = ',';
    }
    std::uint8_t icon_item(std::size_t index) const {
        const auto key = entry(index);
        check(key.size() >= 3 && key[0] == 0xc2);
        // Match the corresponding SNES icon by shared item identity.
        for (std::uint8_t i = 0; i < 255; ++i) {
            const auto native = entry(0x17a + i);
            if (native.size() >= 3 && native[0] == 0xc2 && native[1] == key[1]) return i;
        }
        throw std::invalid_argument("Unknown Advance equipment icon");
    }
    std::string get(std::size_t index, bool item = false) const {
        auto word = entry(index);
        check(word.back() == 4);
        word = word.first(word.size() - 1);
        std::string out;
        for (std::size_t i = 0; i < word.size(); ++i) {
            const auto code = word[i];
            if (code == 0xc2) {
                check(++i < word.size());
                if (index == 0x762 && i == 1 && word[i] == 0xa1) {
                    out.push_back('"');
                } else if (word[i] == 0x9d) {
                    if (!out.empty() && out.back() != ' ') out.push_back(' ');
                } else {
                    // Magic category icons are selected by the native menu.
                    check(i == 1 && (item || word[i] == 0xb4 || word[i] == 0xb5));
                }
            } else if (index == 0x762 && code == 0x49 && i + 1 == word.size()) {
                out.push_back('"');
            } else if (code == 0x67 && index == first_monster + 333 && i + 1 == word.size()) {
                // The small font has no equivalent for this final name suffix.
                continue;
            } else {
                check(characters_[code] != 0);
                out.push_back(characters_[code]);
            }
        }
        return out;
    }
    std::uint8_t category(std::size_t index) const {
        // US F54D8 selects the native and extra magic dictionaries. Match
        // their category prefixes rather than classifying an attack by name.
        const auto key = entry(index);
        check(key.size() >= 3 && key[0] == 0xc2);
        constexpr std::array<unsigned, 3> starts{0, 24, 45};
        for (std::uint8_t i = 0; i < starts.size(); ++i) {
            const auto group = entry(0x29b + starts[i]);
            check(group.size() >= 3 && group[0] == 0xc2);
            if (group[1] == key[1]) return i;
        }
        throw std::invalid_argument("Unknown Advance magic category");
    }
};

std::size_t entries(AdvanceFeature feature, bool adventures) {
    switch (feature) {
    case AdvanceFeature::adventures: return magic_labels;
    case AdvanceFeature::bestiary: return adventures ? book_pages : base_pages;
    case AdvanceFeature::music_player: return tracks;
    }
    throw std::invalid_argument("Unknown Advance catalog");
}
} // namespace

std::array<AdvanceDen::RareItem, 2> extract_advance_rare_items(ByteView gba) {
    // Menu TEXT names and descriptions follow the twenty shared rare
    // items in story-bit order. The tablet's quotation uses the menu alphabet.
    const MenuStrings menu(gba);
    return {{{menu.get(0x5c7), menu.get(0x762)},
             {menu.get(0x5c8), menu.get(0x763)}}};
}

Bytes extract_advance_items(ByteView rom) {
    const MenuStrings menu(rom);
    Bytes out;
    for (std::size_t i = native_item_count; i < item_count; ++i) {
        // US Advance 080F5254, 080F5658, 080D3CA4. The extra weapon
        // animation rows precede the native table and use local indices.
        append(out, slice(rom, 0x62a618 + i * 4, 4));
        append(out, slice(rom, 0x62cc64 + i * 30, 30));
        append(out, slice(rom, 0xbf7b8 + (i - native_item_count) * 8, 8));
        out.push_back(slice(rom, 0x629cab + i, 1)[0]); // 0809C42A, 0809C61E
        out.push_back(menu.icon_item(0x17a + i));
        for (const auto& text : {menu.get(0x17a + i, true), menu.get(0x5f9 + i)}) {
            check(!text.empty() && text.size() < 256);
            out.push_back(static_cast<std::uint8_t>(text.size()));
            out.insert(out.end(), text.begin(), text.end());
        }
    }
    return out;
}

std::array<std::string, 39> extract_advance_monster_names(ByteView rom) {
    const MenuStrings menu(rom);
    std::array<std::string, 39> names;
    for (std::size_t i = 0; i < names.size(); ++i)
        names[i] = menu.get(first_monster + 384 + i);
    return names;
}

Bytes extract_advance_captions(ByteView rom) {
    const MenuStrings menu(rom);
    Bytes bytes;
    for (unsigned index = 0; index < 48; ++index) {
        const auto text = menu.get(index == 0 ? 0xe2 : 0x9a4 + index);
        check(text.size() <= 255 && !text.empty());
        bytes.push_back(static_cast<std::uint8_t>(text.size()));
        for (const char c : text) bytes.push_back(static_cast<std::uint8_t>(c));
    }
    return bytes;
}

std::string_view advance_caption(const ContentPack& pack, std::uint16_t id) {
    check(id == 0xe2 || (id >= 0x9a5 && id <= 0x9d3));
    auto rest = pack.get(advance_captions_resource);
    const auto index = id == 0xe2 ? 0 : id - 0x9a4;
    for (int i = 0; ; ++i) {
        const auto word = slice(rest, 1, slice(rest, 0, 1).front());
        if (i == index)
            return {reinterpret_cast<const char*>(word.data()), word.size()};
        rest = rest.subspan(1 + word.size());
    }
}

Bytes extract_advance_catalog(ByteView rom, AdvanceFeature feature, bool adventures) {
    const MenuStrings menu(rom);
    Bytes out;
    const auto put = [&](std::uint16_t id, std::size_t index) {
        const auto text = menu.get(index);
        check(!text.empty() && text.size() <= 255);
        append16(out, id);
        out.push_back(static_cast<std::uint8_t>(text.size()));
        for (const char c : text) out.push_back(static_cast<std::uint8_t>(c));
    };
    switch (feature) {
    case AdvanceFeature::adventures:
        for (std::uint16_t i = 0; i < magic_labels; ++i)
            put(magic_label_id(i), magic_label_id(i));
        for (unsigned i = 0; i < 3; ++i)
            out.push_back(menu.category(first_spell + i));
        break;
    case AdvanceFeature::bestiary:
        // The monster data bank includes bosses' parts and non-listed enemies.
        // Follow the 8-byte display records in menu order, keeping stable IDs.
        for (std::size_t i = 0; i < book_pages; ++i) {
            const auto id = read16(rom, book + 8 * i);
            check(id < 423);
            if (adventures || id < 384) put(id, first_monster + id);
        }
        // This revision has one combined kill counter. Keep the two
        // identities from the group descriptor, never a hard-coded alias.
        {
            constexpr std::size_t group = 0x15d978;
            const auto address = read32(rom, group);
            check(address >= 0x08000000 && read32(rom, group + 4) == 2);
            const auto members = slice(rom, address - 0x08000000, 16);
            append16(out, read16(members, 0));
            append16(out, read16(members, 8));
        }
        break;
    case AdvanceFeature::music_player:
        // Use the playlist rather than assuming every string in its numeric
        // range is a track. The GBA audio pointer never enters the game.
        for (std::size_t i = 0; i < tracks; ++i) {
            const auto slot = player + 12 * i;
            const auto address = read32(rom, slot + 4);
            check(address >= 0x08000000 && address - 0x08000000 < rom.size());
            const auto id = read16(rom, slot + 8);
            put(id, id);
        }
        break;
    }
    decode_advance_catalog(out, feature, adventures);
    return out;
}

AdvanceCatalog decode_advance_catalog(ByteView bytes, AdvanceFeature feature, bool adventures) {
    const auto count = entries(feature, adventures);
    AdvanceCatalog result;
    result.reserve(count);
    std::bitset<423> listed;
    for (std::size_t i = 0; i < count; ++i) {
        const auto header = slice(bytes, 0, 3);
        const auto id = read16(header, 0);
        const auto word = slice(bytes, 3, header[2]);
        check(!word.empty() && std::ranges::all_of(word, [](auto c) { return c >= 32 && c < 127; }));
        if (feature == AdvanceFeature::bestiary) {
            check(id < (adventures ? 423 : 384) && !listed.test(id));
            listed.set(id);
        } else if (feature == AdvanceFeature::music_player) {
            check(id >= first_song && id <= 0xa34 && (!i || id > result.back().identity));
        } else {
            check(id == magic_label_id(i));
        }
        result.push_back({id, std::string(word.begin(), word.end())});
        bytes = bytes.subspan(3 + word.size());
    }
    if (feature == AdvanceFeature::adventures) {
        check(bytes.size() == 3);
        for (std::size_t i = 0; i < bytes.size(); ++i) {
            check(bytes[i] < 3);
            result[i].category = bytes[i];
        }
        bytes = bytes.subspan(3);
    }
    if (feature == AdvanceFeature::bestiary) {
        check(bytes.size() == 4);
        const auto first = read16(bytes, 0), second = read16(bytes, 2);
        auto page = std::ranges::find(result, first, &AdvanceEntry::identity);
        check(page != result.end() && second < (adventures ? 423 : 384) && !listed.test(second));
        page->alternate = second;
        bytes = bytes.subspan(4);
    }
    check(bytes.empty());
    return result;
}
} // namespace ff6
