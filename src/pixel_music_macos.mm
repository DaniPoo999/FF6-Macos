#include "ff6/pixel_music.hpp"
#include "ff6/io.hpp"
#import <AudioToolbox/AudioToolbox.h>
#import <Foundation/Foundation.h>
#include <algorithm>
#include "ff6/hca_decoder.hpp"
#include "macos_game_bundle.hpp"
#include <dlfcn.h>
#include <cerrno>
#include <condition_variable>
#include <cstring>
#include <fcntl.h>
#include <mutex>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

namespace ff6 {
namespace {
[[noreturn]] void fail(std::string_view reason) {
    throw std::runtime_error("Pixel Remaster music: " + std::string(reason));
}
void checked(OSStatus status, std::string_view operation) {
    if (status != noErr) fail(std::string(operation) + " (" + std::to_string(status) + ")");
}
NSURL* file_url(const std::filesystem::path& path) {
    NSString* text = [[NSString alloc] initWithBytes:path.native().data()
                                            length:path.native().size()
                                          encoding:NSUTF8StringEncoding];
    if (!text) fail("file path is not valid UTF-8");
    return [NSURL fileURLWithPath:text];
}
// AudioToolbox seeks between the header, packet table and compressed samples.
// Check each block before copying any of its bytes to the decoder. Keep the
// descriptor open across seeks so a path replacement cannot switch streams.
class CheckedMusicFile {
  public:
    explicit CheckedMusicFile(const PixelMusicFile& file)
        : size_(static_cast<SInt64>(file.byte_size)), hashes_(file.blocks), buffer_(pixel_music_block_size) {}
    CheckedMusicFile(const CheckedMusicFile&) = delete;
    CheckedMusicFile& operator=(const CheckedMusicFile&) = delete;
    ~CheckedMusicFile() {
        if (audio_) AudioFileClose(audio_);
        if (fd_ >= 0) ::close(fd_);
    }
    void open_file(const std::filesystem::path& path) {
        fd_ = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
        struct stat st{};
        if (fd_ < 0 || ::fstat(fd_, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size != size_)
            fail("indexed audio is missing or has the wrong size");
    }
    void copy(std::uint64_t offset, std::span<std::uint8_t> bytes) {
        if (offset > static_cast<std::uint64_t>(size_) || bytes.size() > pixel_music_block_size)
            fail("invalid compressed audio range");
        UInt32 n = 0;
        const auto status = read(this, static_cast<SInt64>(offset), static_cast<UInt32>(bytes.size()),
                                 bytes.data(), &n);
        check();
        if (status != noErr || n != bytes.size()) fail("incomplete compressed audio read");
    }
    void open(const std::filesystem::path& path, ExtAudioFileRef& decoder) {
        open_file(path);
        const auto status = AudioFileOpenWithCallbacks(this, read, nullptr, size, nullptr,
                                                       kAudioFileCAFType, &audio_);
        check();
        checked(status, "cannot open indexed CAF audio");
        checked(ExtAudioFileWrapAudioFileID(audio_, false, &decoder), "cannot create CAF decoder");
    }
    void check() const {
        if (failed_) fail("indexed audio read or block SHA-256 verification failed");
    }
  private:
    int fd_ = -1;
    AudioFileID audio_ = nullptr;
    SInt64 size_;
    std::vector<Digest> hashes_;
    Bytes buffer_;
    std::size_t cached_ = pixel_music_file_limit;
    bool failed_ = false;

    static SInt64 size(void* context) noexcept { return static_cast<CheckedMusicFile*>(context)->size_; }
    bool load(std::size_t offset, std::size_t length) {
        if (cached_ == offset) return true;
        std::size_t done = 0;
        while (done < length) {
            const auto n = ::pread(fd_, buffer_.data() + done, length - done, static_cast<off_t>(offset + done));
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) return false;
            done += static_cast<std::size_t>(n);
        }
        if (sha256(ByteView(buffer_).first(length)) != hashes_.at(offset / pixel_music_block_size)) return false;
        cached_ = offset;
        return true;
    }
    static OSStatus read(void* context, SInt64 position, UInt32 count, void* output, UInt32* actual) noexcept {
        auto& self = *static_cast<CheckedMusicFile*>(context);
        *actual = 0;
        if (self.failed_ || position < 0) return kAudioFileInvalidFileError;
        try {
            while (*actual < count && position < self.size_) {
                const auto at = static_cast<std::size_t>(position);
                const auto start = at - at % pixel_music_block_size;
                const auto length = std::min(pixel_music_block_size, static_cast<std::size_t>(self.size_) - start);
                if (!self.load(start, length)) {
                    self.failed_ = true;
                    return kAudioFileInvalidFileError;
                }
                const auto n = std::min<std::size_t>(count - *actual, length - (at - start));
                std::memcpy(static_cast<std::uint8_t*>(output) + *actual, self.buffer_.data() + (at - start), n);
                *actual += static_cast<UInt32>(n);
                position += static_cast<SInt64>(n);
            }
            return noErr;
        } catch (...) {
            // Never unwind through a Core Audio callback.
            self.failed_ = true;
            return kAudioFileInvalidFileError;
        }
    }
};
class CafStream final : public StreamedMusicStream {
  public:
    CafStream(const std::filesystem::path& path, const StreamedMusicInfo& info,
              const PixelMusicFile* indexed = nullptr) : info_(info) {
        @autoreleasepool {
            try {
                if (indexed) {
                    source_ = std::make_unique<CheckedMusicFile>(*indexed);
                    source_->open(path, file_);
                } else {
                    checked(ExtAudioFileOpenURL((__bridge CFURLRef)file_url(path), &file_), "cannot open CAF audio");
                }
                AudioStreamBasicDescription source{};
                UInt32 size = sizeof(source);
                checked(ExtAudioFileGetProperty(file_, kExtAudioFileProperty_FileDataFormat,
                                               &size, &source), "cannot inspect CAF format");
                // FFmpeg CAF descriptors leave ALAC format flags unspecified;
                // CoreAudio obtains precision from the codec cookie instead.
                if (source.mFormatID != kAudioFormatAppleLossless || source.mChannelsPerFrame != 2 ||
                    source.mSampleRate != info.sample_rate || source.mFormatFlags > 1)
                    fail("CAF must be stereo Apple Lossless at the indexed rate");
                SInt64 count = 0;
                size = sizeof(count);
                checked(ExtAudioFileGetProperty(file_, kExtAudioFileProperty_FileLengthFrames,
                                               &size, &count), "cannot inspect CAF duration");
                if (count < 0 || static_cast<std::uint64_t>(count) != info.frame_count)
                    fail("CAF duration does not match the music index");
                AudioStreamBasicDescription client{};
                client.mSampleRate = info.sample_rate;
                client.mFormatID = kAudioFormatLinearPCM;
                client.mFormatFlags = static_cast<AudioFormatFlags>(kAudioFormatFlagsNativeEndian) |
                                      static_cast<AudioFormatFlags>(kAudioFormatFlagIsSignedInteger) |
                                      static_cast<AudioFormatFlags>(kAudioFormatFlagIsPacked);
                client.mBytesPerPacket = 4;
                client.mFramesPerPacket = 1;
                client.mBytesPerFrame = 4;
                client.mChannelsPerFrame = 2;
                client.mBitsPerChannel = 16;
                checked(ExtAudioFileSetProperty(file_, kExtAudioFileProperty_ClientDataFormat,
                                               sizeof(client), &client), "cannot configure CAF decoding");
                if (source_) source_->check();
            } catch (...) {
                if (file_) ExtAudioFileDispose(file_);
                file_ = nullptr;
                throw;
            }
        }
    }
    ~CafStream() override { if (file_) ExtAudioFileDispose(file_); }
    StreamedMusicInfo info() const override { return info_; }
    std::size_t read(std::uint64_t first, std::span<StereoFrame> output) override {
        if (first >= info_.frame_count || output.empty()) return 0;
        const auto count = static_cast<std::size_t>(std::min<std::uint64_t>(output.size(), info_.frame_count - first));
        if (first != position_) {
            const auto status = ExtAudioFileSeek(file_, static_cast<SInt64>(first));
            if (source_) source_->check();
            checked(status, "cannot seek CAF audio");
            position_ = first;
        }
        std::size_t done = 0;
        while (done < count) {
            UInt32 frames = static_cast<UInt32>(std::min<std::size_t>(count - done, 16384));
            AudioBufferList buffers{};
            buffers.mNumberBuffers = 1;
            buffers.mBuffers[0].mNumberChannels = 2;
            buffers.mBuffers[0].mDataByteSize = frames * 4;
            buffers.mBuffers[0].mData = output.data() + done;
            const auto status = ExtAudioFileRead(file_, &frames, &buffers);
            if (source_) source_->check();
            checked(status, "cannot read CAF audio");
            if (!frames) fail("CAF audio ended before its indexed duration");
            done += frames;
            position_ += frames;
        }
        return done;
    }
  private:
    std::unique_ptr<CheckedMusicFile> source_;
    ExtAudioFileRef file_ = nullptr;
    StreamedMusicInfo info_;
    std::uint64_t position_ = 0;
};
// Load only the library next to our executable, never from a resource
// directory chosen by a content pack or the caller of load_pixel_music_source.
const FF6HcaDecoder& hca_decoder() {
    static const auto* api = [] {
        @autoreleasepool {
            const auto bundle = NSBundle.mainBundle;
            std::filesystem::path app(bundle.bundlePath.UTF8String);
            std::filesystem::path library;
            if (app.extension() == ".app") {
                if ([bundle.bundleIdentifier isEqualToString:
                        [NSString stringWithUTF8String:macos_game::low_power_id]])
                    app = app.parent_path().parent_path().parent_path();
                library = app / "Contents/Frameworks/ff6-hca.dylib";
            } else {
                // Unbundled development targets use the CMake output directory.
                if (!bundle.executablePath) fail("cannot locate the executable");
                library = std::filesystem::path(bundle.executablePath.UTF8String).parent_path() /
                          "ffmpeg/ff6-hca.dylib";
            }
            if (!library.is_absolute() ||
                !std::filesystem::is_regular_file(std::filesystem::symlink_status(library)))
                fail("missing HCA decoder");
            auto* handle = dlopen(library.c_str(), RTLD_NOW | RTLD_LOCAL | RTLD_FIRST);
            if (!handle) fail("cannot load HCA decoder");
            auto* decoder = static_cast<const FF6HcaDecoder*>(dlsym(handle, "ff6_hca_v1"));
            if (!decoder || !decoder->create || !decoder->destroy || !decoder->reset || !decoder->decode) {
                dlclose(handle);
                fail("unsupported HCA decoder");
            }
            return decoder; // Keep one module loaded for the life of the process.
        }
    }();
    return *api;
}

class HcaStream final : public StreamedMusicStream {
  public:
    HcaStream(const std::filesystem::path& path, const PixelMusicFile& file)
        : source_(file), decoder_(hca_decoder()), voice_(nullptr, decoder_.destroy) {
        source_.open_file(path);
        std::array<std::uint8_t, 8> prefix{};
        source_.copy(0, prefix);
        Bytes header(std::size_t{prefix[6]} * 256 + prefix[7]);
        if (header.size() < 42) fail("invalid HCA header length");
        source_.copy(0, header);
        layout_ = inspect_pixel_music_hca(header, file.byte_size);
        if (layout_.info.sample_rate != file.info.sample_rate ||
            layout_.info.frame_count != file.info.frame_count || layout_.info.loop != file.info.loop)
            fail("HCA timing does not match the music index");
        packet_.resize(layout_.block_size);
        voice_.reset(decoder_.create(header.data(), layout_.header_size, layout_.info.sample_rate,
                                     layout_.block_size));
        if (!voice_) fail("cannot initialize HCA decoder");
    }

    StreamedMusicInfo info() const override { return layout_.info; }

    std::size_t read(std::uint64_t first, std::span<StereoFrame> output) override {
        if (first >= layout_.info.frame_count) return 0;
        const auto count = static_cast<std::size_t>(
            std::min<std::uint64_t>(layout_.info.frame_count - first, output.size()));
        std::size_t done = 0;
        while (done < count) {
            const auto position = first + done + layout_.encoder_delay;
            const auto block = position / frames;
            if (cached_ != block) {
                if (!cached_ || *cached_ + 1 != block) {
                    decoder_.reset(voice_.get());
                    // HCA uses overlapped windows. Recover the previous window
                    // before exposing samples at a loop point or a resume.
                    if (block) decode(block - 1, 0, 0);
                }
                const auto start = block * frames;
                const auto end = std::min(start + frames, layout_.encoded_frame_count - layout_.encoder_padding);
                skip_ = start < layout_.encoder_delay ? static_cast<unsigned>(layout_.encoder_delay - start) : 0U;
                decode(block, skip_, static_cast<unsigned>(end - start) - skip_);
                cached_ = block;
            }
            const auto offset = static_cast<std::size_t>(position % frames);
            const auto n = std::min(count - done, frames - offset);
            for (std::size_t j = 0; j < n; ++j)
                output[done + j] = {left_[offset - skip_ + j], right_[offset - skip_ + j]};
            done += n;
        }
        return count;
    }

  private:
    void decode(std::uint64_t block, unsigned skip, unsigned count) {
        cached_.reset();
        source_.copy(layout_.header_size + block * layout_.block_size, packet_);
        if (!decoder_.decode(voice_.get(), packet_.data(), skip, count, left_.data(), right_.data()))
            fail("cannot decode HCA packet");
    }
    static constexpr std::size_t frames = 1024;
    CheckedMusicFile source_;
    const FF6HcaDecoder& decoder_;
    std::unique_ptr<void, void (*)(void*)> voice_;
    PixelMusicHcaHeader layout_{};
    Bytes packet_;
    std::optional<std::uint64_t> cached_;
    unsigned skip_ = 0;
    std::array<std::int16_t, frames> left_{}, right_{};
};

class PixelMusicSource final : public StreamedMusicSource {
  public:
    PixelMusicSource(std::filesystem::path directory, std::vector<PixelMusicEntry> entries,
                     MusicWarning warning)
        : directory_(std::move(directory)), entries_(std::move(entries)), warning_(std::move(warning)) {
        // Start the title decoder while the host opens the window and audio
        // device. Later cues get their own hints at the preceding handoffs.
        try {
            prepare(2);
        } catch (const std::exception&) {
            // Thread creation is optional. open() still verifies on demand.
        }
    }
    ~PixelMusicSource() override {
        if (!worker_.joinable()) return;
        {
            std::lock_guard lock(mutex_);
            stopping_ = true;
        }
        changed_.notify_one();
        worker_.join();
    }
    // Port mix calibration (Q8), independent of the source volume envelopes.
    // Matched excerpts with sustained excess level get a further 1–2 dB cut.
    // Never boost quiet introductions or ride the gain within a performance.
    std::uint16_t mix_gain_q8(std::uint8_t song) const override {
        switch (song) {
        case 34: case 40: case 68: case 70: case 84: return 74;
        case 10: case 13: case 15: case 26: case 65: case 67: return 82;
        default: return 92;
        }
    }
    const PixelMusicEntry* lookup(std::uint8_t song, bool alternate) const {
        const auto found = std::find_if(entries_.begin(), entries_.end(), [&](const auto& entry) {
            return entry.song == song && entry.alternate == alternate;
        });
        // The SNES confrontation selects alternate voices for song 77.
        // Switch sc_e_1002_1 uses the same recording as the regular theme.
        // Prefer an explicit alternate and never alias unrelated openings.
        if (found == entries_.end()) {
            if (alternate && song == 77) return lookup(song, false);
            return nullptr;
        }
        return &*found;
    }
    std::optional<StreamedMusicInfo> recover(std::uint8_t song, bool alternate,
                                             std::string_view reason) const override {
        if (!warning_) return {};
        const auto* entry = lookup(song, alternate);
        if (!entry) return {};
        warning_(pixel_music_filename(song, entry->alternate, entry->file.format) + ": " + std::string(reason));
        return entry->file.info;
    }
    std::unique_ptr<StreamedMusicStream> open(std::uint8_t song, bool alternate) const override {
        const auto* found = lookup(song, alternate);
        if (!found) return nullptr;
        alternate = found->alternate;
        const auto path = directory_ / pixel_music_filename(song, alternate, found->file.format);
        if (!alternate) {
            Prepared prepared;
            {
                std::lock_guard lock(mutex_);
                if (requested_ && requested_->song == song) requested_ = nullptr;
                if (ready_.song == song) prepared = std::move(ready_);
            }
            // Never wait on preparation. A stale prediction follows the
            // same checked path as an unannounced script command.
            if (prepared.stream && unchanged(path, prepared.identity))
                return std::move(prepared.stream);
        }
        return verified_stream(path, found->file);
    }
    void prepare(std::uint8_t song) const override {
        const auto* found = lookup(song, false);
        if (!found) return;
        {
            std::lock_guard lock(mutex_);
            if (!worker_.joinable()) worker_ = std::thread([this] { prepare_queued(); });
            // Host hints are edge-triggered. Keep the latest even if the
            // preceding read is still in flight, without a backlog of cues.
            requested_ = found;
        }
        changed_.notify_one();
    }
  private:
    struct Prepared {
        std::uint8_t song{};
        struct stat identity{};
        std::unique_ptr<StreamedMusicStream> stream;
    };
    mutable std::mutex mutex_;
    mutable std::condition_variable changed_;
    mutable std::thread worker_;
    mutable const PixelMusicEntry* requested_ = nullptr; // entries_ is immutable until after join.
    mutable Prepared ready_;
    bool stopping_ = false;
    void prepare_queued() const {
        for (;;) {
            std::unique_lock lock(mutex_);
            changed_.wait(lock, [this] { return stopping_ || requested_; });
            if (stopping_) return;
            const auto& entry = *requested_;
            requested_ = nullptr;
            // A sequence can announce the same cue across several map
            // transitions. Reuse the prediction until open() consumes it
            // and checks the file identity, even after a cancelled load.
            if (ready_.stream && ready_.song == entry.song) continue;
            lock.unlock();

            Prepared result;
            result.song = entry.song;
            try {
                const auto path = directory_ / pixel_music_filename(entry.song, false, entry.file.format);
                if (::lstat(path.c_str(), &result.identity) != 0 || !S_ISREG(result.identity.st_mode))
                    continue;
                result.stream = verified_stream(path, entry.file);
                if (!unchanged(path, result.identity)) continue;
            } catch (const std::exception&) {
                // A failed prediction cannot stop the currently playing cue.
                continue;
            }
            // Swap so closing a superseded decoder also happens outside the lock.
            lock.lock();
            std::swap(ready_, result);
            lock.unlock();
        }
    }
    static bool unchanged(const std::filesystem::path& path, const struct stat& old) {
        struct stat now{};
        return ::lstat(path.c_str(), &now) == 0 && S_ISREG(now.st_mode) &&
               old.st_dev == now.st_dev && old.st_ino == now.st_ino && old.st_size == now.st_size &&
               old.st_mtimespec.tv_sec == now.st_mtimespec.tv_sec &&
               old.st_mtimespec.tv_nsec == now.st_mtimespec.tv_nsec &&
               old.st_ctimespec.tv_sec == now.st_ctimespec.tv_sec &&
               old.st_ctimespec.tv_nsec == now.st_ctimespec.tv_nsec;
    }
    static std::unique_ptr<StreamedMusicStream> verified_stream(const std::filesystem::path& path,
                                                              const PixelMusicFile& file) {
        if (file.format == PixelMusicFormat::hca) return std::make_unique<HcaStream>(path, file);
        if (!file.blocks.empty()) return std::make_unique<CafStream>(path, file.info, &file);
        if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path)))
            fail("indexed audio is missing or is not a regular file");
        // Legacy indexes have only a whole-file digest.
        {
            const auto compressed = read_file(path, pixel_music_file_limit);
            if (compressed.size() != file.byte_size || sha256(compressed) != file.digest)
                fail("indexed audio size or SHA-256 does not match");
        }
        return std::make_unique<CafStream>(path, file.info);
    }
    std::filesystem::path directory_;
    std::vector<PixelMusicEntry> entries_;
    MusicWarning warning_;
};
class TemporaryDirectory {
  public:
    explicit TemporaryDirectory(const std::filesystem::path& parent) {
        auto name = (parent / ".pixel-music-XXXXXX").string();
        if (!mkdtemp(name.data())) fail("cannot create temporary conversion directory");
        path = name;
    }
    ~TemporaryDirectory() {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
    std::filesystem::path path;
};
void check_cancelled(const std::function<bool()>& cancelled) {
    if (cancelled && cancelled()) fail("conversion cancelled");
}
} // namespace

std::shared_ptr<const StreamedMusicSource>
load_pixel_music_source(const std::filesystem::path& directory, MusicWarning warning) {
    const auto path = directory / pixel_music_index_filename;
    std::error_code error;
    const auto status = std::filesystem::symlink_status(path, error);
    if (status.type() == std::filesystem::file_type::not_found) return nullptr;
    if (error || !std::filesystem::is_regular_file(status)) fail("music index is not a regular file");
    return std::make_shared<PixelMusicSource>(directory, decode_pixel_music_index(read_file(path, pixel_music_index_limit)),
                                               std::move(warning));
}
PixelMusicFile store_pixel_music_track(ByteView mab, const std::filesystem::path& output,
                                       const std::function<bool()>& cancelled, ByteView wrapper_key) {
    check_cancelled(cancelled);
    if (std::filesystem::exists(std::filesystem::symlink_status(output)))
        fail("recording destination already exists");
    const auto hca = extract_pixel_music_hca(mab, wrapper_key);
    const auto parent = output.has_parent_path() ? output.parent_path() : std::filesystem::current_path();
    TemporaryDirectory staging(parent);
    const auto path = staging.path / "audio.hca";
    write_new_file(path, hca.bytes);
    PixelMusicFile result{hca.info, hca.bytes.size(), sha256(hca.bytes), {}, PixelMusicFormat::hca};
    for (ByteView rest(hca.bytes); !rest.empty();) {
        const auto block = rest.first(std::min(rest.size(), pixel_music_block_size));
        result.blocks.push_back(sha256(block));
        rest = rest.subspan(block.size());
    }
    // Read every sample through the game decoder before publishing this track.
    HcaStream verify(path, result);
    std::array<StereoFrame, 16384> samples{};
    for (std::uint64_t at = 0; at < hca.info.frame_count;) {
        check_cancelled(cancelled);
        at += verify.read(at, samples);
    }
    check_cancelled(cancelled);
    std::filesystem::create_hard_link(path, output);
    return result;
}
} // namespace ff6
