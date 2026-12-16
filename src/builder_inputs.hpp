#pragma once

#include "ff6/advance.hpp"
#include "ff6/io.hpp"
#include "ff6/optional_mods.hpp"
#include "ff6/switch_package.hpp"
#include <memory>
#include <stdexcept>
#include <unistd.h>

namespace builder {
inline void check_file(const std::filesystem::path& file, const char* message) {
    std::error_code error;
    if (!std::filesystem::is_regular_file(file, error) || ::access(file.c_str(), R_OK) != 0)
        throw std::runtime_error(message);
}

inline ff6::RomImage read_us(const std::filesystem::path& file) {
    check_file(file, "Choose a readable US SNES ROM.");
    if (std::filesystem::file_size(file) > ff6::rom_size + 512)
        throw std::runtime_error("Choose Final Fantasy III (USA Rev 1), a 3 MiB SNES ROM.");
    return ff6::validate_rom(ff6::read_file(file, ff6::rom_size + 512));
}

inline ff6::Bytes read_cartridge(const std::filesystem::path& file, bool japan) {
    const auto size = japan ? ff6::rom_size : ff6::advance_rom_size;
    const auto hash = japan ? ff6::japanese_snes_rom_hash : ff6::advance_rom_hash;
    const auto* message = japan ? "Choose an unmodified Japanese Final Fantasy VI SNES ROM (3 MiB)."
                                : "Choose an unmodified US Final Fantasy VI Advance ROM (8 MiB).";
    check_file(file, message);
    const auto actual = std::filesystem::file_size(file);
    if (actual != size && !(japan && actual == size + 512)) throw std::runtime_error(message);
    auto bytes = ff6::read_file(file, size + (japan ? 512U : 0U));
    if (japan && bytes.size() == size + 512) bytes.erase(bytes.begin(), bytes.begin() + 512);
    if (bytes.size() != size || ff6::hex(ff6::sha256(bytes)) != hash)
        throw std::runtime_error(message);
    return bytes;
}

inline auto open_switch(const std::filesystem::path& nsp, const std::filesystem::path& keys,
                        const std::function<void()>& checkpoint = {}) {
    check_file(nsp, "Choose a readable Switch base NSP.");
    check_file(keys, "Choose a readable Switch key file.");
    return std::make_unique<ff6::SwitchMusicPackage>(nsp, keys, checkpoint);
}
} // namespace builder
