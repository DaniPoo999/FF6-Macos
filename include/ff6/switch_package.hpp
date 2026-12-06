#pragma once
#include "ff6/bytes.hpp"
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ff6 {
struct SwitchMusicBundle {
    std::string path;
    std::uint64_t size = 0;
};
// Builder-only bounded reader. Keys stay in memory; no NCA executable bytes,
// decrypted package copy, global key profiles or subprocesses are involved.
// Supports the reviewed FFVI base NSP's NCA3/AES-CTR/IVFC/RomFS profile.
class SwitchMusicPackage {
    struct Impl;
    std::unique_ptr<Impl> impl_;

  public:
    SwitchMusicPackage(const std::filesystem::path& nsp,
                       const std::filesystem::path& supplied_keys,
                       std::function<void()> check_cancelled = {});
    ~SwitchMusicPackage();
    SwitchMusicPackage(const SwitchMusicPackage&) = delete;
    SwitchMusicPackage& operator=(const SwitchMusicPackage&) = delete;
    std::span<const SwitchMusicBundle> music_bundles() const;
    // Only names returned by music_bundles() are accepted. Every returned byte
    // is checked through the IVFC hash chain to the decrypted section header.
    Bytes read_music_bundle(std::string_view path);
    Bytes read_music_catalog_bundle();
};

struct UnityTextAsset {
    std::string name;
    Bytes data;
};
// Data extraction only: never loads or executes Unity/IL2CPP game code.
// Reviewed UnityFS v6..8, raw/LZ4 blocks, serialized v22 little-endian assets.
std::vector<UnityTextAsset> extract_unity_text_assets(ByteView bundle);
} // namespace ff6
