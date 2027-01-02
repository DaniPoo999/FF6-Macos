#include "movie_player.hpp"
#include "movie_enhancement.hpp"
#include "movie_files.hpp"
#include <SDL3/SDL.h>
#import <AVFoundation/AVFoundation.h>
#import <CoreVideo/CoreVideo.h>
#include <cmath>
#include <optional>

// AVFoundation can seek in a local WAVE stream. Supply only the requested
// bytes from the compact disc audio, without a temporary PCM file or a
// second playback clock. The immutable data belongs to this delegate.
@interface FF6MovieWave : NSObject<AVAssetResourceLoaderDelegate> {
    ff6::Bytes audio_;
}
// Keep the URL asset and its loader alive after composition setup. Otherwise
// playback can lose the custom data source after reading just the header.
@property(nonatomic, strong) AVURLAsset* source;
- (instancetype)initWithAudio:(ff6::Bytes)audio;
@end

@implementation FF6MovieWave
- (instancetype)initWithAudio:(ff6::Bytes)audio {
    if ((self = [super init])) audio_ = std::move(audio);
    return self;
}
- (BOOL)resourceLoader:(AVAssetResourceLoader*)loader
    shouldWaitForLoadingOfRequestedResource:(AVAssetResourceLoadingRequest*)request {
    @autoreleasepool {
        try {
            const auto length = static_cast<std::int64_t>(ff6::movie_audio::wave_size(audio_));
            auto* info = request.contentInformationRequest;
            info.contentType = @"com.microsoft.waveform-audio";
            info.contentLength = length;
            info.byteRangeAccessSupported = YES;
            info.entireLengthAvailableOnDemand = YES;
            auto* read = request.dataRequest;
            if (read) {
                auto offset = read.currentOffset;
                const auto start = read.requestedOffset;
                if (start < 0 || offset < start || offset > length || read.requestedLength < 0)
                    throw std::runtime_error("Invalid movie audio request");
                const auto end = read.requestsAllDataToEndOfResource ? length :
                    start + std::min<std::int64_t>(length - start, read.requestedLength);
                while (offset < end && !request.cancelled) {
                    @autoreleasepool {
                        const auto count = std::min<std::int64_t>(end - offset, 65536);
                        const auto data = ff6::movie_audio::read_wave(audio_,
                            static_cast<std::size_t>(offset), static_cast<std::size_t>(count));
                        [read respondWithData:[NSData dataWithBytes:data.data() length:data.size()]];
                        offset += count;
                    }
                }
            }
            if (!request.cancelled) [request finishLoading];
        } catch (const std::exception&) {
            [request finishLoadingWithError:[NSError errorWithDomain:NSCocoaErrorDomain
                code:NSFileReadCorruptFileError userInfo:nil]];
        }
        return YES;
    }
}
@end

namespace ff6 {
namespace {
AVAsset* movie_asset(NSURL* file, FF6MovieWave* wave) {
    auto* picture = [AVURLAsset URLAssetWithURL:file options:nil];
    if (!wave) {
        // Earlier Builders muxed ALAC into the MOV itself.
        return [picture tracksWithMediaType:AVMediaTypeAudio].count ? picture : nil;
    }
    auto* address = [@"ff6movie://local/" stringByAppendingString:NSUUID.UUID.UUIDString];
    auto* url = [[NSURL URLWithString:address] URLByAppendingPathComponent:@"audio.wav"];
    auto* sound = [AVURLAsset URLAssetWithURL:url options:nil];
    wave.source = sound;
    [sound.resourceLoader setDelegate:wave queue:dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0)];
    auto* video = [picture tracksWithMediaType:AVMediaTypeVideo].firstObject;
    auto* audio = [sound tracksWithMediaType:AVMediaTypeAudio].firstObject;
    if (!video || !audio) return nil;
    const auto delta = CMTimeGetSeconds(CMTimeSubtract(audio.timeRange.duration, video.timeRange.duration));
    if (!std::isfinite(delta) || std::abs(delta) > 1.0 / 15) return nil;
    // Keep each track's duration, including the opening's short audio tail.
    auto* composition = [AVMutableComposition composition];
    for (AVAssetTrack* source in @[video, audio]) {
        auto* track = [composition addMutableTrackWithMediaType:source.mediaType
                                               preferredTrackID:kCMPersistentTrackID_Invalid];
        if (![track insertTimeRange:source.timeRange ofTrack:source atTime:kCMTimeZero error:nil])
            return nil;
    }
    return composition;
}

class Player final : public MoviePlayer {
    FF6MovieWave* wave_; // The resource loader holds its delegate weakly.
    AVPlayer* player_;
    AVPlayerItemVideoOutput* video_;
    FrameBuffer frame_{320, 240, 0x000000ffU};
    fmv::Enhancer enhancement_;
    std::shared_ptr<const FrameBuffer> enhanced_;
    bool starting_ = true;
    bool running_ = false;
    bool new_sample_ = false;
    MovieIssue issue_ = MovieIssue::none;
    Uint64 last_progress_ = 0;
    std::optional<Uint64> skip_start_;

    bool copy_frame(CVPixelBufferRef buffer) {
        const auto width = static_cast<std::size_t>(frame_.width);
        const auto height = static_cast<std::size_t>(frame_.height);
        if (CVPixelBufferGetPixelFormatType(buffer) != kCVPixelFormatType_32BGRA ||
            CVPixelBufferGetWidth(buffer) != width || CVPixelBufferGetHeight(buffer) != height ||
            CVPixelBufferGetBytesPerRow(buffer) < width * 4 ||
            CVPixelBufferLockBaseAddress(buffer, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess)
            return false;
        const auto* base = static_cast<const std::uint8_t*>(CVPixelBufferGetBaseAddress(buffer));
        const auto stride = CVPixelBufferGetBytesPerRow(buffer);
        // Core Video can pad rows. The presenter expects packed 0xRRGGBBAA.
        for (std::size_t y = 0; base && y < height; ++y) {
            const auto* pixel = base + y * stride;
            for (std::size_t x = 0; x < width; ++x, pixel += 4)
                frame_.rgba[y * width + x] = (std::uint32_t{pixel[2]} << 24) |
                    (std::uint32_t{pixel[1]} << 16) | (std::uint32_t{pixel[0]} << 8) | 0xffU;
        }
        CVPixelBufferUnlockBaseAddress(buffer, kCVPixelBufferLock_ReadOnly);
        return base != nullptr;
    }

  public:
    Player(AVAsset* asset, FF6MovieWave* wave, const std::filesystem::path& path)
        : wave_(wave), enhancement_(path) {
        AVPlayerItem* item = [AVPlayerItem playerItemWithAsset:asset];
        video_ = [[AVPlayerItemVideoOutput alloc] initWithPixelBufferAttributes:@{
            (NSString*)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA)
        }];
        video_.suppressesPlayerRendering = YES;
        [item addOutput:video_];
        player_ = [AVPlayer playerWithPlayerItem:item];
        player_.volume = movie_gain;
        player_.actionAtItemEnd = AVPlayerActionAtItemEndPause;
    }
    const FrameBuffer& frame() const override { return enhanced_ ? *enhanced_ : frame_; }
    bool new_sample() const override { return new_sample_; }
    bool skipping() const override { return skip_start_.has_value(); }
    MovieIssue issue() const override { return issue_; }
    ~Player() override {
        @autoreleasepool {
            [player_ pause];
            [player_ replaceCurrentItemWithPlayerItem:nil];
            wave_ = nil;
        }
    }
    bool update(bool active, bool muted, double display_time, bool skip) override {
        new_sample_ = false;
        @autoreleasepool {
            AVPlayerItem* item = player_.currentItem;
            if (!item || item.status == AVPlayerItemStatusFailed || player_.status == AVPlayerStatusFailed) {
                NSError* error = item.error ? item.error : player_.error;
                SDL_Log("Movie playback failed: %s", error ? error.localizedDescription.UTF8String : "no item");
                issue_ = MovieIssue::playback;
                return false;
            }
            if (skip || skipping()) {
                // Never start, unmute or resume a player just to fade it out.
                if (!active || muted || player_.muted || !running_ ||
                    player_.timeControlStatus != AVPlayerTimeControlStatusPlaying)
                    return false;
                const auto now = SDL_GetTicks();
                if (!skip_start_) skip_start_ = now;
                const auto elapsed = now - *skip_start_;
                player_.volume = movie_skip_gain(elapsed);
                return elapsed < movie_skip_ms;
            }
            if (player_.muted != muted) player_.muted = muted;
            // Bounded preroll, still servicing pause, quit and skip every tick.
            if (starting_ && active) {
                if (enhancement_.pending()) return true;
                starting_ = false;
            }
            if (running_ != active) {
                running_ = active;
                last_progress_ = SDL_GetTicks();
                if (active) [player_ play];
                else [player_ pause];
            }
            if (!active) return true;
            // Pull only new pictures on the player's audio clock. Keep the last
            // picture available to the presenter for EDR refreshes and resizes.
            const CMTime now = player_.currentTime;
            const double time = CMTimeGetSeconds(now);
            const double duration = CMTimeGetSeconds(item.duration);
            if (std::isfinite(duration) && duration > 0 && time >= duration - 0.001)
                return false;
            // Ask AVPlayer which sample belongs to the scheduled refresh.
            // The audio clock still owns completion, including any audio tail.
            CMTime sample = now;
            if (display_time > 0 && time > 0 && player_.timeControlStatus == AVPlayerTimeControlStatusPlaying) {
                const CMTime target = [video_ itemTimeForHostTime:display_time];
                if (CMTIME_IS_NUMERIC(target) && CMTimeCompare(target, now) > 0 &&
                    CMTimeGetSeconds(target) < duration)
                    sample = target;
            }
            if (CMTIME_IS_NUMERIC(sample) && [video_ hasNewPixelBufferForItemTime:sample]) {
                CMTime pts = kCMTimeInvalid;
                CVPixelBufferRef buffer = [video_ copyPixelBufferForItemTime:sample itemTimeForDisplay:&pts];
                if (buffer) {
                    // Match the displayed picture, never a future refresh deadline.
                    const auto id = CMTIME_IS_NUMERIC(pts) ?
                        CMTimeConvertScale(pts, 15, kCMTimeRoundingMethod_RoundHalfAwayFromZero).value : -1;
                    enhanced_ = enhancement_.take(id);
                    const bool copied = enhanced_ || copy_frame(buffer);
                    CVPixelBufferRelease(buffer);
                    if (!copied) {
                        SDL_Log("Invalid movie frame, resuming game");
                        issue_ = MovieIssue::playback;
                        return false;
                    }
                    new_sample_ = true;
                    last_progress_ = SDL_GetTicks();
                }
            }
            if (SDL_GetTicks() - last_progress_ > 10000) {
                SDL_Log("Movie stalled, resuming game");
                issue_ = MovieIssue::stalled;
                return false;
            }
            return true;
        }
    }
};
} // namespace

std::unique_ptr<MoviePlayer> open_movie(const std::filesystem::path& path, MovieIssue* issue) {
    @autoreleasepool {
        if (issue) *issue = MovieIssue::none;
        try {
            const auto& clip = path.filename() == opening_movie ? movie_files::opening : movie_files::ending;
            Bytes bytes;
            const auto state = movie_files::inspect(path, clip, &bytes);
            if (state == movie_files::State::damaged && issue) *issue = MovieIssue::damaged;
            if (state != movie_files::State::intact) return {};
            FF6MovieWave* wave = nil;
            if (!bytes.empty()) {
                movie_audio::wave_size(bytes);
                wave = [[FF6MovieWave alloc] initWithAudio:std::move(bytes)];
            }
            if (issue) *issue = MovieIssue::playback;
            NSURL* url = [NSURL fileURLWithFileSystemRepresentation:path.c_str() isDirectory:NO relativeToURL:nil];
            auto* asset = movie_asset(url, wave);
            if (asset) {
                auto result = std::make_unique<Player>(asset, wave, path);
                if (issue) *issue = MovieIssue::none;
                return result;
            }
        } catch (const std::exception& e) {
            if (issue && *issue == MovieIssue::none) *issue = MovieIssue::damaged;
            SDL_Log("Movie open failed: %s", e.what());
        }
        return {};
    }
}
} // namespace ff6
