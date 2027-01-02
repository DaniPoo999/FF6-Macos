#include "movie_enhancement.hpp"
#import <AVFoundation/AVFoundation.h>
#import <CoreML/CoreML.h>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>

namespace ff6::fmv {
namespace {
class Network {
    Filter filter_;
    MLModel* model_;
    MLDictionaryFeatureProvider* features_;
    // Retained by the input feature, including through asynchronous teardown.
    std::shared_ptr<Plane> input_ = std::make_shared<Plane>(pixels * 48);

  public:
    explicit Network(NSURL* url) {
        auto* config = [[MLModelConfiguration alloc] init];
        config.computeUnits = MLComputeUnitsCPUAndNeuralEngine;
        model_ = [MLModel modelWithContentsOfURL:url configuration:config error:nil];
        if (!model_) throw std::runtime_error("Cannot load movie model");
        const auto storage = input_;
        auto* x = [[MLMultiArray alloc] initWithDataPointer:storage->data()
            shape:@[@1,@240,@320,@48] dataType:MLMultiArrayDataTypeFloat32
            strides:@[@(pixels*48),@(width*48),@48,@1]
            deallocator:^(void*) { (void)storage; } error:nil];
        if (x)
            features_ = [[MLDictionaryFeatureProvider alloc] initWithDictionary:@{@"x":x} error:nil];
        if (!features_) throw std::runtime_error("Cannot allocate movie features");
    }
    std::shared_ptr<FrameBuffer> enhance(const Window& pictures) {
        filter_.prepare(pictures, input_->data());
        auto* answer = [model_ predictionFromFeatures:features_ error:nil];
        auto* y = [answer featureValueForName:@"result"].multiArrayValue;
        if (y.dataType != MLMultiArrayDataTypeFloat32 ||
            ![y.shape isEqual:@[@1,@240,@320,@24]] || y.strides.count != 4)
            throw std::runtime_error("Unexpected movie prediction");
        // On Apple silicon 24 channels can occupy 32 floats. Read the actual
        // physical layout while the result is mapped, ignoring padded lanes.
        __block std::shared_ptr<FrameBuffer> frame;
        __block std::exception_ptr failure;
        [y getBytesWithHandler:^(const void* bytes, NSInteger length) {
            const auto step = y.strides[2].unsignedLongValue;
            const auto row = y.strides[1].unsignedLongValue;
            if (!bytes || length <= 0 || step < 24 || step > 1024 || row < width * step ||
                row > 1024 * width || y.strides[3].intValue != 1 ||
                static_cast<std::size_t>(length) < sizeof(float) * ((height-1)*row + (width-1)*step + 24))
                return;
            try {
                frame = filter_.finish(input_->data(), static_cast<const float*>(bytes), step, row);
            } catch (...) { failure = std::current_exception(); }
        }];
        if (failure) std::rethrow_exception(failure);
        if (!frame) throw std::runtime_error("Invalid movie tensor strides");
        return frame;
    }
};

class Decoder {
    AVAssetReader* reader_;
    AVAssetReaderTrackOutput* track_;
  public:
    explicit Decoder(NSURL* url) {
        auto* asset = [AVURLAsset URLAssetWithURL:url options:nil];
        auto* video = [asset tracksWithMediaType:AVMediaTypeVideo].firstObject;
        if (!video) throw std::runtime_error("No movie video");
        reader_ = [[AVAssetReader alloc] initWithAsset:asset error:nil];
        track_ = [[AVAssetReaderTrackOutput alloc] initWithTrack:video outputSettings:@{
            (NSString*)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA)
        }];
        track_.alwaysCopiesSampleData = NO;
        if (![reader_ canAddOutput:track_]) throw std::runtime_error("Cannot read movie");
        [reader_ addOutput:track_];
        if (![reader_ startReading]) throw std::runtime_error("Cannot start movie reader");
    }
    ~Decoder() { [reader_ cancelReading]; }

    std::shared_ptr<const Picture> next(std::int64_t index) {
        const auto sample = [track_ copyNextSampleBuffer];
        if (!sample) {
            if (reader_.status == AVAssetReaderStatusCompleted) return {};
            throw std::runtime_error("Cannot decode movie");
        }
        struct Release {
            CMSampleBufferRef sample;
            ~Release() { CFRelease(sample); }
        } release{sample};
        const auto time = CMSampleBufferGetPresentationTimeStamp(sample);
        const auto image = CMSampleBufferGetImageBuffer(sample);
        if (!CMTIME_IS_NUMERIC(time) || CMTimeCompare(time, CMTimeMake(index, 15)) ||
            !image || CVPixelBufferGetPixelFormatType(image) != kCVPixelFormatType_32BGRA ||
            CVPixelBufferGetWidth(image) != width || CVPixelBufferGetHeight(image) != height ||
            CVPixelBufferGetBytesPerRow(image) < width * 4 ||
            CVPixelBufferLockBaseAddress(image, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess)
            throw std::runtime_error("Unexpected movie sample");
        struct Unlock {
            CVPixelBufferRef image;
            ~Unlock() { CVPixelBufferUnlockBaseAddress(image, kCVPixelBufferLock_ReadOnly); }
        } unlock{image};
        const auto* data = static_cast<const std::uint8_t*>(CVPixelBufferGetBaseAddress(image));
        if (!data) throw std::runtime_error("Missing movie pixels");
        return std::make_shared<Picture>(data, CVPixelBufferGetBytesPerRow(image));
    }
};
} // namespace

struct Enhancer::State {
    std::mutex mutex;
    std::condition_variable space;
    std::deque<std::pair<std::int64_t, std::shared_ptr<FrameBuffer>>> ready;
    const std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
    bool stopped = false, done = false;
    int misses = 0;
    std::int64_t requested = -1;

    void run(NSURL* movie, NSURL* model) {
        {
            std::lock_guard lock(mutex);
            if (stopped) return;
        }
        Network network(model);
        Decoder decoder(movie);
        Window frames;
        std::int64_t decoded = 0;
        bool end = false;
        for (std::int64_t i = 0; ; ++i) {
            @autoreleasepool {
                {
                    std::unique_lock lock(mutex);
                    space.wait(lock, [&] { return stopped || ready.size() < 4; });
                    if (stopped) return;
                }
                // Clamp both ends, including the final two genuine pictures.
                while (!end && decoded <= i + 2) {
                    auto next = decoder.next(decoded);
                    if (!next) { end = true; break; }
                    if (decoded == 0) frames.fill(next);
                    frames[static_cast<std::size_t>(decoded - i + 2)] = std::move(next);
                    ++decoded;
                }
                if (i >= decoded) return;
                auto result = network.enhance(frames);
                std::move(frames.begin()+1, frames.end(), frames.begin());
                frames.back() = frames[3];
                std::lock_guard lock(mutex);
                if (requested < i && !stopped) ready.emplace_back(i, std::move(result));
            }
        }
    }
};

Enhancer::Enhancer(const std::filesystem::path& movie) {
    const auto model = movie.parent_path().parent_path() / "FMV4x.mlmodelc";
    std::error_code ec;
    if (!std::filesystem::is_regular_file(model / "coremldata.bin", ec)) return;
    auto* video = [NSURL fileURLWithFileSystemRepresentation:movie.c_str() isDirectory:NO relativeToURL:nil];
    auto* weights = [NSURL fileURLWithFileSystemRepresentation:model.c_str() isDirectory:YES relativeToURL:nil];
    const auto state = state_ = std::make_shared<State>();
    // Rapid skips cannot start multiple readers or concurrent model loads.
    static dispatch_queue_t queue = dispatch_queue_create("org.ff6native.movie",
        dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL, QOS_CLASS_USER_INITIATED, 0));
    dispatch_async(queue, ^{
        @autoreleasepool {
            try {
                state->run(video, weights);
            } catch (const std::exception& e) {
                NSLog(@"Movie enhancement disabled: %s", e.what());
            }
            std::lock_guard lock(state->mutex);
            state->done = true;
        }
    });
}

Enhancer::~Enhancer() {
    if (!state_) return;
    std::lock_guard lock(state_->mutex);
    state_->stopped = true;
    state_->space.notify_one();
}

bool Enhancer::pending() const {
    if (!state_) return false;
    std::lock_guard lock(state_->mutex);
    return !state_->done && !state_->stopped && state_->ready.size() < 3 &&
        std::chrono::steady_clock::now() - state_->started < std::chrono::milliseconds(1200);
}

std::shared_ptr<const FrameBuffer> Enhancer::take(std::int64_t sample) {
    if (!state_) return {};
    std::lock_guard lock(state_->mutex);
    if (state_->stopped) return {};
    auto& ready = state_->ready;
    state_->requested = sample;
    while (!ready.empty() && ready.front().first < sample) ready.pop_front();
    state_->space.notify_one();
    if (ready.empty() || ready.front().first != sample) {
        // Stay at native quality if the hardware cannot sustain the movie rate.
        if (++state_->misses >= 4) state_->stopped = true;
        return {};
    }
    auto result = std::move(ready.front().second);
    ready.pop_front();
    state_->misses = 0;
    return result;
}
} // namespace ff6::fmv
