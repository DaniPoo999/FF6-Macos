#pragma once
#include "ff6/bytes.hpp"
#include <array>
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
struct SwitchOperaTiming {
    std::array<std::uint32_t, 5> aria_ms{}, duet_ms{};
    std::array<std::uint8_t, 3> choice_quarters{};
    std::uint32_t second_prompt_ms = 0;
};
// Builder-only bounded reader. Keys and the verified controller section stay
// in memory. Only semantic movement and timing settings leave the controller reader.
// Supports the reviewed FFVI base NSP's NCA3/AES-CTR/IVFC/RomFS profile.
class SwitchMusicPackage {
    struct Impl;
    std::unique_ptr<Impl> impl_;
    Bytes controller_text();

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
    Bytes read_message_bundle();
    SwitchOperaTiming opera_timing();
    Bytes dash_timing();
    Bytes diagonal_rules();
};

struct UnityTextAsset {
    std::string name;
    Bytes data;
};
// Data extraction only: never loads or executes Unity/IL2CPP game code.
// Reviewed UnityFS v6..8, raw/LZ4 blocks, serialized v22 little-endian assets.
std::vector<UnityTextAsset> extract_unity_text_assets(ByteView bundle);
struct ContentPack;
// Headerless field-caption records for the original sequenced performance.
std::string switch_opera_captions(const ContentPack& pack, const std::vector<UnityTextAsset>& assets);
} // namespace ff6
