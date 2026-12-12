#include "movie_player.hpp"
#include <SDL3/SDL.h>
#import <AVFoundation/AVFoundation.h>
#import <CoreVideo/CoreVideo.h>
#include <cmath>

namespace ff6 {
namespace {
class Player final : public MoviePlayer {
    AVPlayer* player_;
    AVPlayerItemVideoOutput* video_;
    FrameBuffer frame_{320, 240, 0x000000ffU};
    bool running_ = false;
    Uint64 last_progress_ = 0;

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
    explicit Player(NSURL* file) {
        AVPlayerItem* item = [AVPlayerItem playerItemWithURL:file];
        video_ = [[AVPlayerItemVideoOutput alloc] initWithPixelBufferAttributes:@{
            (NSString*)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA)
        }];
        video_.suppressesPlayerRendering = YES;
        [item addOutput:video_];
        player_ = [AVPlayer playerWithPlayerItem:item];
        player_.actionAtItemEnd = AVPlayerActionAtItemEndPause;
    }
    const FrameBuffer& frame() const override { return frame_; }
    ~Player() override {
        @autoreleasepool {
            [player_ pause];
            [player_ replaceCurrentItemWithPlayerItem:nil];
        }
    }
    bool update(bool active, bool muted) override {
        @autoreleasepool {
            AVPlayerItem* item = player_.currentItem;
            if (!item || item.status == AVPlayerItemStatusFailed || player_.status == AVPlayerStatusFailed) {
                NSError* error = item.error ? item.error : player_.error;
                SDL_Log("Movie playback failed: %s", error ? error.localizedDescription.UTF8String : "no item");
                return false;
            }
            if (player_.muted != muted) player_.muted = muted;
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
            if (CMTIME_IS_NUMERIC(now) && [video_ hasNewPixelBufferForItemTime:now]) {
                CVPixelBufferRef buffer = [video_ copyPixelBufferForItemTime:now itemTimeForDisplay:nil];
                if (buffer) {
                    const bool copied = copy_frame(buffer);
                    CVPixelBufferRelease(buffer);
                    if (!copied) {
                        SDL_Log("Invalid movie frame, resuming game");
                        return false;
                    }
                    last_progress_ = SDL_GetTicks();
                }
            }
            if (SDL_GetTicks() - last_progress_ > 10000) {
                SDL_Log("Movie stalled, resuming game");
                return false;
            }
            return true;
        }
    }
};
} // namespace

std::unique_ptr<MoviePlayer> open_movie(const std::filesystem::path& path) {
    @autoreleasepool {
        std::error_code error;
        if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path, error))) return {};
        NSURL* url = [NSURL fileURLWithFileSystemRepresentation:path.c_str() isDirectory:NO relativeToURL:nil];
        return std::make_unique<Player>(url);
    }
}
} // namespace ff6
