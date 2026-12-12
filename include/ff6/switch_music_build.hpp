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
// Builder-only extraction/conversion. The destination must not exist and must
// belong to the caller's private staging directory. Never modifies the NSP,
// key file, ROM or source tree. No decrypted package or key is persisted.
// Returns the corresponding data-only English Opera resource for the pack.
Bytes build_switch_music(const SwitchMusicBuildOptions& options,
                        const std::filesystem::path& destination,
                        const std::filesystem::path& converter,
                        const std::function<bool()>& cancelled,
                        const std::function<void(const std::string&)>& progress);
} // namespace ff6
