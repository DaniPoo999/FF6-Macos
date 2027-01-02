#include "movie_files.hpp"
#include "media_converter.hpp"

namespace ff6 {
namespace {
namespace fs = std::filesystem;
// Final Fantasy Anthology, US FFVI disc v1.1, one MODE2/2352 track.
// ISO directory lengths count 2048-byte blocks. Keep whole raw sectors:
// their XA subheaders and interleaved audio are part of the STR stream.
constexpr std::size_t sector_size = 2352;
constexpr std::size_t disc_size = 114230 * sector_size;
constexpr auto disc_digest = "78065981f86eb8a8a2ba6a375f6df496973879d0a864186f1373d68265196838";
using namespace movie_files;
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
            if (!valid_audio(audio, clip))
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
            media::convert(task, output, staging / "movie.log", video_limit, cancelled);
            if (!valid_video(output, clip, true))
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
