#include "ps1_movies.hpp"
#include "ff6/io.hpp"
#include "ff6/sha256.hpp"
#include "media_converter.hpp"
#include "movie_audio.hpp"
#import <CommonCrypto/CommonDigest.h>

namespace ff6 {
namespace {
namespace fs = std::filesystem;
// Final Fantasy Anthology, US FFVI disc v1.1, one MODE2/2352 track.
// ISO directory lengths count 2048-byte blocks. Keep whole raw sectors:
// their XA subheaders and interleaved audio are part of the STR stream.
constexpr std::size_t sector_size = 2352;
constexpr std::size_t disc_size = 114230 * sector_size;
constexpr auto disc_digest = "78065981f86eb8a8a2ba6a375f6df496973879d0a864186f1373d68265196838";
struct Movie {
    const char* file;
    std::size_t lba, sectors;
    const char* video_digest;
    const char* audio_digest;
};
constexpr Movie opening{opening_movie, 34288, 29464,
    "0538c6b421fb56cc6c12ce55d0e0d86c244cdc51209219595003c67f33ef9a86",
    "5cd97431b6c7144b30ff6c836c58cf9b8a926cadb4b8133fa29f7f523d898092"};
constexpr Movie ending{ending_movie, 63752, 31800,
    "d46ec75614071af34f6b7a636d8e9d9d67849fc88003f24dd48d5d807fda7e68",
    "4dfae4d6966e6265aea91b6dd2e873886f31c794efa95c6931b8578e305932c6"};

Digest media_digest(ByteView bytes) {
    // All callers have already bounded the file sizes below 4 GiB.
    Digest result{};
    CC_SHA256(bytes.data(), static_cast<CC_LONG>(bytes.size()), result.data());
    return result;
}
NSURL* url(const fs::path& path) {
    return [NSURL fileURLWithFileSystemRepresentation:path.c_str() isDirectory:NO relativeToURL:nil];
}
} // namespace

Bytes read_movie_disc(const fs::path& file) {
    constexpr auto invalid = "Choose the US Final Fantasy Anthology FFVI v1.1 disc (.bin, MODE2/2352).";
    if (!fs::is_regular_file(file) || fs::file_size(file) != disc_size)
        throw std::runtime_error(invalid);
    auto bytes = read_file(file, disc_size);
    if (bytes.size() != disc_size || media_digest(bytes) != parse_digest(disc_digest))
        throw std::runtime_error(invalid);
    return bytes;
}

void build_disc_movies(const DiscMovies& selection, Bytes disc, const fs::path& staging,
                       const fs::path& converter, const std::function<bool()>& cancelled,
                       const std::function<void(bool opening)>& converting) {
    if (!selection.enabled()) return;
    auto checkpoint = [&] {
        if (cancelled && cancelled()) throw std::runtime_error("Movie conversion cancelled.");
    };
    checkpoint();
    const auto folder = staging / movie_directory;
    if (!fs::create_directory(folder)) throw std::runtime_error("Movie staging directory exists.");
    {
        // Extract from the authenticated buffer, never reopen the user's path.
        auto extract = [&](const Movie& clip) {
            checkpoint();
            const auto sectors = slice(disc, clip.lba * sector_size, clip.sectors * sector_size);
            const auto audio = movie_audio::pack(sectors);
            if (media_digest(audio) != parse_digest(clip.audio_digest))
                throw std::runtime_error("Movie audio failed validation.");
            write_new_file((folder / clip.file).replace_extension(movie_audio::extension), audio);
            write_new_file(staging / (std::string(clip.file) + ".str"), sectors);
        };
        if (selection.opening) extract(opening);
        if (selection.ending) extract(ending);
    }
    disc = Bytes{};
    auto convert = [&](const Movie& clip) {
        @autoreleasepool {
            checkpoint();
            const auto source = staging / (std::string(clip.file) + ".str");
            const auto output = folder / clip.file;
            NSTask* task = [[NSTask alloc] init];
            task.executableURL = url(converter);
            task.arguments = @[@"-v", @"error", @"-xerror", @"-nostdin", @"-n", @"-threads", @"1",
                @"-f", @"psxstr", @"-i", url(source).path, @"-map", @"0:v:0", @"-an",
                @"-map_metadata", @"-1", @"-c:v", @"mjpeg", @"-threads:v", @"1", @"-pix_fmt",
                @"yuvj420p", @"-q:v", @"2",
                @"-fflags", @"+bitexact", @"-flags:v", @"+bitexact",
                @"-f", @"mov", url(output).path];
            constexpr auto limit = 80U * 1024U * 1024U;
            media::convert(task, output, staging / "movie.log", limit, cancelled);
            if (media_digest(read_file(output, limit)) != parse_digest(clip.video_digest))
                throw std::runtime_error("Converted movie failed validation. Check the bundled converter.");
            fs::remove(source);
        }
    };
    if (selection.opening) {
        converting(true);
        convert(opening);
    }
    if (selection.ending) {
        converting(false);
        convert(ending);
    }
    checkpoint();
}
} // namespace ff6
