#pragma once
#include "ps1_movies.hpp"
#include "movie_audio.hpp"
#include "ff6/io.hpp"
#include "ff6/sha256.hpp"
#include <CommonCrypto/CommonDigest.h>
#import <Foundation/Foundation.h>

namespace ff6::movie_files {
inline constexpr auto video_limit = 80U * 1024U * 1024U;
// The old single-file releases have an embedded ALAC track. Only those
// exact conversions can stand alone without a matching XA stream.
struct Movie {
    const char* file;
    std::size_t lba, sectors;
    const char* video_digest;
    const char* audio_digest;
    const char* legacy_digest;
};
inline constexpr Movie opening{opening_movie, 34288, 29464,
    "0538c6b421fb56cc6c12ce55d0e0d86c244cdc51209219595003c67f33ef9a86",
    "5cd97431b6c7144b30ff6c836c58cf9b8a926cadb4b8133fa29f7f523d898092",
    "05bf879b87459ff37775fb783d135c781e55185177bb088be81051001b408b7f"};
inline constexpr Movie ending{ending_movie, 63752, 31800,
    "d46ec75614071af34f6b7a636d8e9d9d67849fc88003f24dd48d5d807fda7e68",
    "4dfae4d6966e6265aea91b6dd2e873886f31c794efa95c6931b8578e305932c6",
    "d1dbe65c88b3cd499658ae4ed13ee2785f6e787428686198dc67824897ad9460"};

inline Digest media_digest(ByteView bytes) {
    // All callers have already bounded the file sizes below 4 GiB.
    Digest result{};
    CC_SHA256(bytes.data(), static_cast<CC_LONG>(bytes.size()), result.data());
    return result;
}

inline bool valid_video(const std::filesystem::path& path, const Movie& clip, bool paired) {
    return media_digest(read_file(path, video_limit)) ==
           parse_digest(paired ? clip.video_digest : clip.legacy_digest);
}
inline bool valid_audio(ByteView bytes, const Movie& clip) {
    return media_digest(bytes) == parse_digest(clip.audio_digest);
}
inline constexpr auto audio_limit = movie_audio::block_bytes * movie_audio::max_blocks;

enum class State { absent, intact, damaged };
// If both files vanished, distinguish an unselected movie from one the
// original bundle listed. This is only a restoration hint. The Builder
// still verifies the complete signature independently.
inline bool listed(const std::filesystem::path& path) {
    namespace fs = std::filesystem;
    const auto seal = path.parent_path().parent_path().parent_path() / "_CodeSignature";
    if (!fs::is_directory(fs::symlink_status(seal)) ||
        !fs::is_regular_file(fs::symlink_status(seal / "CodeResources"))) return false;
    const auto data = read_file(seal / "CodeResources", 1024 * 1024);
    id plist = [NSPropertyListSerialization propertyListWithData:
        [NSData dataWithBytes:data.data() length:data.size()] options:NSPropertyListImmutable format:nil error:nil];
    if (![plist isKindOfClass:NSDictionary.class] || ![plist[@"files2"] isKindOfClass:NSDictionary.class])
        return false;
    const auto key = fs::path("Resources") / movie_directory / path.filename();
    return plist[@"files2"][@(key.c_str())] != nil;
}
inline State inspect(const std::filesystem::path& path, const Movie& clip, Bytes* xa = nullptr) {
    namespace fs = std::filesystem;
    const auto folder = fs::symlink_status(path.parent_path());
    if (fs::exists(folder) && !fs::is_directory(folder))
        throw std::runtime_error("Expected a PlayStation movie folder.");
    const auto sidecar = fs::path(path).replace_extension(movie_audio::extension);
    const auto video = fs::symlink_status(path), audio = fs::symlink_status(sidecar);
    if (!fs::exists(video) && !fs::exists(audio))
        return listed(path) ? State::damaged : State::absent;
    if ((fs::exists(video) && !fs::is_regular_file(video)) ||
        (fs::exists(audio) && !fs::is_regular_file(audio)))
        throw std::runtime_error("Expected regular files for the PlayStation movies.");
    if (!fs::exists(video) || fs::file_size(path) > video_limit ||
        !valid_video(path, clip, fs::exists(audio))) return State::damaged;
    if (fs::exists(audio)) {
        if (fs::file_size(sidecar) > audio_limit) return State::damaged;
        auto bytes = read_file(sidecar, audio_limit);
        if (!valid_audio(bytes, clip)) return State::damaged;
        if (xa) *xa = std::move(bytes);
    }
    return State::intact;
}
} // namespace ff6::movie_files
