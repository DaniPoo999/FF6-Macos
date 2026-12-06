#pragma once
#include "ff6/sha256.hpp"
#include "ff6/streamed_music.hpp"
#include <filesystem>
#include <functional>

namespace ff6 {
// All audio bytes and per-track metadata are derived from the supplied package.
// The optional wrapper table is inferred from HCA frame markers, never bundled.
using PixelMusicXorKey = std::array<std::uint8_t, 256>;
struct PixelMusicHca {
    Bytes bytes;
    StreamedMusicInfo info;
    std::uint32_t encoder_delay = 0;
    std::uint32_t encoder_padding = 0;
    std::uint64_t encoded_frame_count = 0;
};
struct PixelMusicFile {
    StreamedMusicInfo info;
    std::uint64_t byte_size = 0;
    Digest digest{};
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
std::string pixel_music_filename(std::uint8_t song, bool alternate);
Bytes encode_pixel_music_index(std::span<const PixelMusicEntry> entries);
std::vector<PixelMusicEntry> decode_pixel_music_index(ByteView bytes);
void write_pixel_music_index(const std::filesystem::path& directory,
                            std::span<const PixelMusicEntry> entries);

// macOS: FFmpeg is an external, user-selected build tool. Only the resulting
// lossless CAF audio is packaged. Neither FFmpeg nor an HCA decoder is bundled.
// Cancellation, conversion failure and an existing destination leave no output.
PixelMusicFile convert_pixel_music_track(
    ByteView mab, const std::filesystem::path& ffmpeg,
    const std::filesystem::path& output,
    const std::function<bool()>& cancelled = {}, ByteView wrapper_key = {});

// No index means a vanilla build. An invalid present index/file is an error.
// Track files are verified and decoded only when requested, not all at startup.
std::shared_ptr<const StreamedMusicSource>
load_pixel_music_source(const std::filesystem::path& directory);
} // namespace ff6
