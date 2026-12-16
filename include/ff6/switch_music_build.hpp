#pragma once
#include "ff6/bytes.hpp"
#include <filesystem>
#include <functional>
#include <string>

namespace ff6 {
struct SwitchMusicBuildOptions {
    std::filesystem::path nsp, keys;
    bool enabled() const { return !nsp.empty() || !keys.empty(); }
    void validate() const;
};
class SwitchMusicPackage;
Bytes extract_switch_opera(SwitchMusicPackage& package);

// Builder-only extraction/conversion. The destination must not exist and must
// belong to the caller's private staging directory. Never modifies the NSP,
// key file, ROM or source tree. No decrypted package or key is persisted.
void build_switch_music(SwitchMusicPackage& package,
                        const std::filesystem::path& destination,
                        const std::filesystem::path& converter,
                        const std::function<bool()>& cancelled,
                        const std::function<void(std::size_t, std::size_t)>& track);
} // namespace ff6
