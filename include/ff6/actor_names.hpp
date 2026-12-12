#pragma once
#include "ff6/fit_text.hpp"
#include "ff6/party.hpp"
#include "ff6/pixel_text.hpp"

namespace ff6 {
// A presentation overlay. The roster remains the authority for entered names,
// saves, scripted aliases and the guest battle mask derived from name bytes.
class ActorNames {
    using Name = std::array<std::uint8_t, 6>;
    struct Entry {
        Name original{}, display{};
        bool mapped = false;
    };
    std::array<Entry, 64> entries_{};

  public:
    ActorNames() = default;
    explicit ActorNames(const ContentPack& pack) {
        if (!has_pixel_text(pack)) return;
        const auto names = pack.get("text_char_name_bin");
        for (std::size_t id = 0; id < entries_.size(); ++id) {
            const auto value = pixel_text(pack, "character", id);
            if (value.empty()) continue;
            const auto glyphs = small_menu_text(value);
            auto& entry = entries_[id];
            if (glyphs.size() > entry.display.size())
                throw std::invalid_argument("Translated character name exceeds six glyphs");
            std::ranges::copy(slice(names, id * 6, 6), entry.original.begin());
            entry.display.fill(0xff);
            std::ranges::copy(glyphs, entry.display.begin());
            entry.mapped = true;
        }
    }

    Name operator()(std::optional<std::uint8_t> properties, const Name& name) const {
        if (!properties || *properties >= entries_.size()) return name;
        const auto& entry = entries_[*properties];
        return entry.mapped && name == entry.original ? entry.display : name;
    }
    Name operator()(const Character& character) const {
        return (*this)(character.properties, character.name);
    }
};
} // namespace ff6
