#pragma once
#include "ff6/sha256.hpp"
#include "ff6/streamed_music.hpp"
#include <filesystem>
#include <functional>

namespace ff6 {
// All audio bytes and per-track metadata are derived from the supplied package.
// The optional wrapper table is inferred from HCA frame markers, never bundled.
using PixelMusicXorKey = std::array<std::uint8_t, 256>;
struct PixelMusicHcaHeader {
    std::uint16_t header_size = 0, block_size = 0;
    StreamedMusicInfo info;
    std::uint32_t encoder_delay = 0;
    std::uint32_t encoder_padding = 0;
    std::uint64_t encoded_frame_count = 0;
};
struct PixelMusicHca : PixelMusicHcaHeader {
    Bytes bytes;
};
PixelMusicHcaHeader inspect_pixel_music_hca(ByteView header, std::uint64_t size);
enum class PixelMusicFormat { caf, hca };
struct PixelMusicFile {
    StreamedMusicInfo info;
    std::uint64_t byte_size = 0;
    Digest digest{};
    std::vector<Digest> blocks{}; // Empty for the original whole-file index.
    PixelMusicFormat format = PixelMusicFormat::caf;
};
struct PixelMusicEntry {
    std::uint8_t song = 0;
    bool alternate = false;
    PixelMusicFile file;
};

PixelMusicXorKey derive_pixel_music_xor_key(ByteView mab);
PixelMusicHca extract_pixel_music_hca(ByteView mab, ByteView wrapper_key = {});

inline constexpr std::string_view pixel_music_index_filename = "index.bin";
inline constexpr std::size_t pixel_music_file_limit = 128U * 1024U * 1024U;
inline constexpr std::size_t pixel_music_block_size = 128U * 1024U;
inline constexpr std::size_t pixel_music_index_limit =
    16 + 512 * (72 + pixel_music_file_limit / pixel_music_block_size * sizeof(Digest)) + sizeof(Digest);
std::string pixel_music_filename(std::uint8_t song, bool alternate,
                                 PixelMusicFormat format = PixelMusicFormat::caf);
Bytes encode_pixel_music_index(std::span<const PixelMusicEntry> entries);
std::vector<PixelMusicEntry> decode_pixel_music_index(ByteView bytes);
void write_pixel_music_index(const std::filesystem::path& directory,
                            std::span<const PixelMusicEntry> entries);

// Save the unwrapped recording after verifying every decoded frame.
PixelMusicFile store_pixel_music_track(ByteView mab, const std::filesystem::path& output,
                                       const std::function<bool()>& cancelled = {},
                                       ByteView wrapper_key = {});

// No index means a vanilla build. An invalid present index/file is an error.
// Track files are verified and decoded only when requested, not all at startup.
// Only interactive playback opts into per-recording recovery. Direct access
// and Builder verification always reject bad recordings.
using MusicWarning = std::function<void(std::string_view)>;
std::shared_ptr<const StreamedMusicSource>
load_pixel_music_source(const std::filesystem::path& directory, MusicWarning warning = {});
} // namespace ff6
