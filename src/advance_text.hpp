#pragma once
#include "ff6/bytes.hpp"
#include <array>

namespace ff6 {
// Field and menu TEXT directories each have their own character order,
// terminator and control sequences. Entry zero identifies this alphabet.
class AdvanceText {
  public:
    static constexpr std::size_t text_base = 0x174454, count = 6114;
  private:
    static void require(bool valid) {
        if (!valid) throw std::invalid_argument("Invalid Advance text data");
    }
    ByteView data_;
    std::array<char, 256> alphabet_{};

  public:
    ByteView entry(std::size_t index) const {
        require(index < count);
        const auto first = read32(data_, 16 + 4 * index);
        const auto last = read32(data_, index + 1 == count ? 12 : 20 + 4 * index);
        require(first >= 16 + 4 * count && first < last && last <= data_.size());
        return data_.subspan(first, last - first);
    }

    explicit AdvanceText(ByteView gba) {
        require(text_base <= gba.size());
        const auto size = read32(gba, text_base + 12);
        require(size >= 16 + 4 * count && size <= gba.size() - text_base);
        data_ = gba.subspan(text_base, size);
        require(read32(data_, 4) == 0x54584554 && data_[8] == 1 && read16(data_, 9) == count);
        const auto codes = entry(0);
        require(codes.size() == 73);
        alphabet_[0] = ' ';
        alphabet_[0x18] = '\'';
        alphabet_[0x19] = ':';
        alphabet_[0x1e] = ',';
        alphabet_[0x39] = '"';
        alphabet_[0x3c] = '(';
        alphabet_[0x3d] = ')';
        for (std::size_t i = 0; i < 62; ++i) {
            const auto code = codes[i];
            require(!alphabet_[code]);
            alphabet_[code] = static_cast<char>(i < 26 ? 'A' + i :
                                                i < 52 ? 'a' + i - 26 : '0' + i - 52);
        }
        alphabet_[codes[62]] = '!';
        alphabet_[codes[63]] = '?';
        alphabet_[codes[64]] = '-';
        alphabet_[codes[71]] = '.';
    }

    char glyph(std::uint8_t code) const {
        require(alphabet_[code] != 0);
        return alphabet_[code];
    }
};
} // namespace ff6
