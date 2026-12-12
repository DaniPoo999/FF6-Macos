#include "ps1_movies.hpp"
#include "ff6/io.hpp"
#include "ff6/sha256.hpp"
#include "media_converter.hpp"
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
    const char* converted_digest;
};
constexpr Movie opening{opening_movie, 34288, 29464,
    "05bf879b87459ff37775fb783d135c781e55185177bb088be81051001b408b7f"};
constexpr Movie ending{ending_movie, 63752, 31800,
    "d1dbe65c88b3cd499658ae4ed13ee2785f6e787428686198dc67824897ad9460"};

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

void build_disc_movies(const DiscMovies& selection, const fs::path& staging,
                       const fs::path& converter, const std::function<bool()>& cancelled,
                       const std::function<void(const std::string&)>& progress) {
    if (!selection.enabled()) return;
    auto checkpoint = [&] {
        if (cancelled && cancelled()) throw std::runtime_error("Movie conversion cancelled.");
    };
    checkpoint();
    progress("Checking the PlayStation disc image…");
    constexpr auto invalid = "Choose the US Final Fantasy Anthology FFVI v1.1 disc (.bin, MODE2/2352).";
    if (!fs::is_regular_file(selection.disc) || fs::file_size(selection.disc) != disc_size)
        throw std::runtime_error(invalid);
    {
        const auto disc = read_file(selection.disc, disc_size);
        if (disc.size() != disc_size || media_digest(disc) != parse_digest(disc_digest))
            throw std::runtime_error(invalid);
        // Extract from the authenticated buffer, never reopen the user's path.
        auto extract = [&](const Movie& clip) {
            checkpoint();
            write_new_file(staging / (std::string(clip.file) + ".str"),
                           slice(disc, clip.lba * sector_size, clip.sectors * sector_size));
        };
        if (selection.opening) extract(opening);
        if (selection.ending) extract(ending);
    }
    const auto folder = staging / movie_directory;
    if (!fs::create_directory(folder)) throw std::runtime_error("Movie staging directory exists.");
    auto convert = [&](const Movie& clip) {
        @autoreleasepool {
            checkpoint();
            const auto source = staging / (std::string(clip.file) + ".str");
            const auto output = folder / clip.file;
            NSTask* task = [[NSTask alloc] init];
            task.executableURL = url(converter);
            task.arguments = @[@"-v", @"error", @"-xerror", @"-nostdin", @"-n", @"-threads", @"1",
                @"-f", @"psxstr", @"-i", url(source).path, @"-map", @"0:v:0", @"-map", @"0:a:0",
                @"-map_metadata", @"-1", @"-c:v", @"mjpeg", @"-threads:v", @"1", @"-pix_fmt",
                @"yuvj420p", @"-q:v", @"2", @"-c:a", @"alac", @"-sample_fmt", @"s16p",
                @"-fflags", @"+bitexact", @"-flags:v", @"+bitexact", @"-flags:a", @"+bitexact",
                @"-f", @"mov", url(output).path];
            constexpr auto limit = 80U * 1024U * 1024U;
            media::convert(task, output, staging / "movie.log", limit, cancelled);
            if (media_digest(read_file(output, limit)) != parse_digest(clip.converted_digest))
                throw std::runtime_error("Converted movie failed validation. Check the bundled converter.");
            fs::remove(source);
        }
    };
    if (selection.opening) {
        progress("Converting the PlayStation opening…");
        convert(opening);
    }
    if (selection.ending) {
        progress("Converting the PlayStation ending…");
        convert(ending);
    }
    checkpoint();
}
} // namespace ff6
