#pragma once
#include "ff6/bytes.hpp"

namespace ff6 {
// CalcMagicDmg (C2/2B69) is shared by combat and field magic. LsrA
// counts through zero, so a starting count of four shifts five times.
constexpr std::uint16_t battle_magic_base(std::uint8_t power, std::uint8_t magic,
                                          std::uint8_t level) {
    return wrap16(unsigned{power} * (level ? 4U : 1U) +
                  ((std::uint32_t{power} * magic * level) >> 5U));
}
} // namespace ff6
