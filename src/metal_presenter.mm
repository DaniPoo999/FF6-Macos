#include "game_presenter.hpp"
#include "metal_pipeline.hpp"
#import <AppKit/AppKit.h>
#import <QuartzCore/CAMetalLayer.h>
#include <algorithm>
#include <condition_variable>
#include <cmath>
#include <mutex>
#include <thread>

namespace presentation {
MetalNotice make_metal_notice(id<MTLDevice> device, const std::string& text, int width, double scale) {
    if (text.empty() || width <= 0 || !std::isfinite(scale) || scale <= 0 || 24 * scale >= width)
        return {};
    const auto inset = static_cast<unsigned>(std::lround(12 * scale));
    if (static_cast<unsigned>(width) <= 2 * inset) return {};
    const unsigned w = static_cast<unsigned>(width) - 2 * inset;
    NSString* message = [NSString stringWithUTF8String:text.c_str()];
    NSDictionary* attributes = @{NSFontAttributeName:[NSFont systemFontOfSize:13 weight:NSFontWeightMedium],
                                 NSForegroundColorAttributeName:NSColor.whiteColor};
    constexpr auto options = NSStringDrawingUsesLineFragmentOrigin | NSStringDrawingUsesFontLeading;
    // A media warning can coincide with F10 and a display change. Measure
    // wrapped text only when constructing a new mask, never per refresh.
    const auto bounds = [message boundingRectWithSize:NSMakeSize(w/scale, 192)
                                             options:options attributes:attributes];
    const auto h = static_cast<unsigned>(std::ceil(std::clamp(bounds.size.height + 2.0,56.0,192.0) * scale));
    if (!h) return {};
    auto* desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Unorm
                                   width:w height:h mipmapped:NO];
    desc.usage = MTLTextureUsageShaderRead;
    desc.storageMode = MTLStorageModeShared;
    auto mask = [device newTextureWithDescriptor:desc];
    if (!mask) throw std::runtime_error("Cannot allocate the display notice");
    // Draw white coverage only. No window-backed text view or separate
    // compositor layer changes visibility when the notice expires.
    const auto stride = (w + 63U) & ~63U;
    auto* bitmap = CGBitmapContextCreate(nullptr,w,h,8,stride,nullptr,kCGImageAlphaOnly);
    if (!bitmap) throw std::runtime_error("Cannot draw the display notice");
    CGContextClearRect(bitmap,CGRectMake(0,0,w,h));
    CGContextScaleCTM(bitmap,scale,scale);
    [NSGraphicsContext saveGraphicsState];
    NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext:bitmap flipped:NO];
    [message drawWithRect:NSMakeRect(0,0,w/scale,h/scale) options:options attributes:attributes];
    [NSGraphicsContext restoreGraphicsState];
    [mask replaceRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0
              withBytes:CGBitmapContextGetData(bitmap) bytesPerRow:stride];
    CGContextRelease(bitmap);
    return {mask,inset};
}
namespace {
struct RenderSettings {
    Settings profile;
    Mode requested{}, effective{};
    float current{1}, gain{1};
    bool active{}, edr{}, paced{}, track_phase{};
    int width{}, height{};
    unsigned source_width{}, source_height{};
    MetalNotice notice{};
    bool operator==(const RenderSettings&) const = default;
};
struct Packet {
    std::shared_ptr<const ff6::FrameBuffer> pixels;
    std::uint64_t generation{};
    RenderSettings settings;
    double present_at{};
};
struct Shared {
    std::mutex mutex;
    std::condition_variable wake;
    Packet pending;
    bool ready{}, stop{};
    std::array<bool,2> busy{};
    PresentationCadence cadence;
    PresentationPhase phase;
    std::uint64_t presented{}, coalesced{};
    std::array<double,2048> timings{};
    std::size_t timing_count{}, timing_next{};
    double gpu_p95_ms{};
    std::string error;
};
class MetalBackend final : public Backend {
    SDL_Window* window_;
    MetalPipeline pipeline_;
    SDL_MetalView view_{};
    CAMetalLayer* layer_;
    MetalNotice notice_;
    double notice_scale_{};
    std::shared_ptr<Shared> shared_ = std::make_shared<Shared>();
    std::thread worker_;
    Status status_;
    RenderSettings previous_;
    RefreshRange refresh_range_;
    std::shared_ptr<const ff6::FrameBuffer> pixels_;
    std::uint64_t generation_{}, time_{}, last_queued_tick_{};
    float gain_{1};
    std::string overlay_;

    void render() {
        try {
            @autoreleasepool {
                std::array<MetalFrame,2> frames{};
                for (;;) {
                    Packet packet;
                    std::size_t slot = 0;
                    {
                        std::unique_lock lock(shared_->mutex);
                        shared_->wake.wait(lock,[&] {
                            return shared_->stop || (shared_->ready &&
                                (!shared_->busy[0] || !shared_->busy[1]));
                        });
                        if (shared_->stop) return;
                        packet = shared_->pending;
                        shared_->ready = false;
                        if (!packet.settings.active) continue;
                        slot = shared_->busy[0] ? 1 : 0;
                        shared_->busy[slot] = true;
                    }
                    @autoreleasepool {
                        // No AppKit work or game references on this thread. Drawable
                        // acquisition may block; only this presentation worker waits.
                        id<CAMetalDrawable> drawable = [layer_ nextDrawable];
                        if (!drawable) {
                            std::lock_guard lock(shared_->mutex);
                            shared_->busy[slot] = false;
                            // A timeout during a resize/minimize is not device loss.
                            if (!shared_->ready) {
                                shared_->pending = packet;
                                shared_->ready = true;
                            }
                            continue;
                        }
                        PresentationCadence cadence;
                        {
                            std::lock_guard lock(shared_->mutex);
                            // A resize/mode change can arrive while nextDrawable waits.
                            if (shared_->ready) {
                                packet = shared_->pending;
                                shared_->ready = false;
                                ++shared_->coalesced;
                            }
                            if (shared_->stop) return;
                            cadence = shared_->cadence;
                            if (!packet.settings.active) {
                                shared_->busy[slot] = false;
                                continue;
                            }
                        }
                        auto& frame = frames[slot];
                        // Only resize the acquired slot. The other may still be
                        // presenting a picture from before a movie transition.
                        const auto& s = packet.settings;
                        if (frame.raw.width != s.source_width || frame.raw.height != s.source_height)
                            frame = pipeline_.make_frame(s.source_width,s.source_height);
                        pipeline_.upload(frame,packet.pixels->rgba,packet.generation,packet.pixels->field.get());
                        const auto viewport = fit_frame(static_cast<int>(drawable.texture.width),
                                                   static_cast<int>(drawable.texture.height),s.profile,
                                                   static_cast<int>(s.source_width),static_cast<int>(s.source_height));
                        const float scale = crt_display_scale(viewport,s.source_height);
                        const float gain = std::min(packet.settings.gain,target_gain(scale,packet.settings.current,packet.settings.profile));
                        const auto parameters = uniforms(viewport,packet.settings.effective,
                            packet.settings.current,gain,packet.settings.profile,s.source_height);
                        id<MTLCommandBuffer> commands = [pipeline_.queue commandBuffer];
                        if (!commands) throw std::runtime_error("Cannot create presentation commands");
                        pipeline_.encode(commands,frame,drawable.texture,parameters,packet.pixels->edges,s.notice);
                        // Only the packet that survived drawable acquisition owns
                        // a deadline. An untimed or expired request stays immediate.
                        const auto timing = cadence.timing(packet.present_at,CACurrentMediaTime());
                        const double target = packet.present_at;
                        const bool track = s.track_phase && timing == PresentationCadence::Timing::absolute;
                        double advance;
                        {
                            std::lock_guard lock(shared_->mutex);
                            advance = shared_->phase.advance(track ? target : 0);
                        }
                        if (timing == PresentationCadence::Timing::relative)
                            [commands presentDrawable:drawable afterMinimumDuration:presentation_period];
                        else if (timing == PresentationCadence::Timing::draining)
                            [commands presentDrawable:drawable afterMinimumDuration:presentation_period/2];
                        else if (timing == PresentationCadence::Timing::absolute)
                            [commands presentDrawable:drawable atTime:target - advance];
                        else
                            [commands presentDrawable:drawable];
                        auto shared = shared_;
                        if ((track && advance == 0) || timing == PresentationCadence::Timing::relative ||
                            timing == PresentationCadence::Timing::draining) {
                            [drawable addPresentedHandler:^(id<MTLDrawable> shown) {
                                const double when = shown.presentedTime;
                                std::lock_guard lock(shared->mutex);
                                if (track) shared->phase.displayed(target,when);
                                else shared->cadence.displayed(target,when);
                            }];
                        }
                        [commands addCompletedHandler:^(id<MTLCommandBuffer> completed) {
                            std::lock_guard lock(shared->mutex);
                            shared->busy[slot] = false;
                            if (completed.status == MTLCommandBufferStatusError) {
                                shared->error = completed.error ? completed.error.localizedDescription.UTF8String : "Metal submission failed";
                                shared->stop = true;
                            } else {
                                ++shared->presented;
                                shared->cadence.completed(timing,target,completed.GPUEndTime);
                                const double milliseconds = (completed.GPUEndTime-completed.GPUStartTime)*1000;
                                if (milliseconds > 0) {
                                    shared->timings[shared->timing_next] = milliseconds;
                                    shared->timing_next = (shared->timing_next+1)%shared->timings.size();
                                    shared->timing_count = std::min(shared->timing_count+1,shared->timings.size());
                                    if (shared->presented % 32 == 0 || shared->presented == 1) {
                                        auto times = shared->timings;
                                        const auto index = (shared->timing_count-1)*95/100;
                                        std::nth_element(times.begin(),times.begin()+static_cast<std::ptrdiff_t>(index),
                                            times.begin()+static_cast<std::ptrdiff_t>(shared->timing_count));
                                        shared->gpu_p95_ms = times[index];
                                    }
                                }
                            }
                            shared->wake.notify_one();
                        }];
                        [commands commit];
                    }
                }
            }
        } catch (const std::exception& e) {
            std::lock_guard lock(shared_->mutex);
            shared_->error = e.what();
            shared_->stop = true;
        }
    }
  public:
    MetalBackend(SDL_Window* window, const std::filesystem::path& library)
        : window_(window), pipeline_(library) {
        @autoreleasepool {
            view_ = SDL_Metal_CreateView(window);
            if (!view_) throw std::runtime_error(SDL_GetError());
            layer_ = (__bridge CAMetalLayer*)SDL_Metal_GetLayer(view_);
            layer_.device = pipeline_.device;
            // One linear format avoids rebuilding the swapchain during mode changes.
            layer_.pixelFormat = MTLPixelFormatRGBA16Float;
            layer_.framebufferOnly = YES;
            layer_.maximumDrawableCount = 2;
            layer_.displaySyncEnabled = YES;
            layer_.allowsNextDrawableTimeout = YES;
            layer_.wantsExtendedDynamicRangeContent = NO;
            CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceExtendedLinearSRGB);
            layer_.colorspace = space;
            CGColorSpaceRelease(space);
            layer_.EDRMetadata = nil; // Application maps to the current headroom.
            status_.metal = true;
            try { worker_ = std::thread([this] { render(); }); }
            catch (...) {
                SDL_Metal_DestroyView(view_);
                view_ = nullptr;
                throw;
            }
        }
    }
    ~MetalBackend() override {
        {
            std::lock_guard lock(shared_->mutex);
            shared_->stop = true;
        }
        shared_->wake.notify_one();
        if (worker_.joinable()) worker_.join();
        @autoreleasepool {
            layer_.wantsExtendedDynamicRangeContent = NO;
            if (view_) SDL_Metal_DestroyView(view_);
        }
    }
    static double target_time(std::uint64_t next_tick_ns, double fastest, double slowest) {
        const double delay = presentation_delay(next_tick_ns, SDL_GetTicksNS(), fastest, slowest);
        return delay > 0 ? CACurrentMediaTime() + delay : 0;
    }
    static double maximum_interval(RefreshRange& range, NSScreen* screen,
                                   std::uint64_t now, double fastest) {
        NSNumber* display = screen.deviceDescription[@"NSScreenNumber"];
        return range.observe(display.unsignedIntValue, now, fastest, screen.maximumRefreshInterval);
    }
    double presentation_time(std::uint64_t next_tick_ns) const override {
        @autoreleasepool {
            auto* view = (__bridge NSView*)view_;
            NSScreen* screen = view.window.screen;
            auto range = refresh_range_; // Movie predictions don't change presentation history.
            const double fastest = screen.minimumRefreshInterval;
            return target_time(next_tick_ns, fastest, maximum_interval(range,screen,SDL_GetTicksNS(),fastest));
        }
    }
    void present(const ff6::FrameBuffer& frame, Settings profile, std::uint64_t next_tick_ns,
                 bool new_movie_sample) override {
        const auto requested = profile.mode();
        @autoreleasepool {
            auto* view = (__bridge NSView*)view_;
            NSScreen* screen = view.window.screen;
            status_.requested = requested;
            status_.potential = headroom(static_cast<float>(screen.maximumPotentialExtendedDynamicRangeColorComponentValue));
            status_.current = headroom(static_cast<float>(screen.maximumExtendedDynamicRangeColorComponentValue));
            // SDL's macOS HDR query substitutes potential headroom when current is
            // one. Read NSScreen directly to avoid exceeding the CURRENT limit.
            status_.effective = effective(requested,true,status_.potential,status_.current);
            int width = 0, height = 0;
            SDL_GetWindowSizeInPixels(window_,&width,&height);
            const auto viewport = fit_frame(width,height,profile,frame.width,frame.height);
            const auto now = SDL_GetTicksNS();
            const float seconds = time_ == 0 ? 0 : static_cast<float>(now-time_)/1e9F;
            time_ = now;
            const float target = status_.effective == Mode::hdr ?
                target_gain(crt_display_scale(viewport,static_cast<unsigned>(frame.height)),status_.current,profile) : 1.0F;
            gain_ = approach_gain(gain_,target,seconds);
            if (std::abs(gain_-target) < 0.0001F) gain_ = target;
            const auto flags = SDL_GetWindowFlags(window_);
            const double fastest = screen.minimumRefreshInterval;
            const double slowest = maximum_interval(refresh_range_,screen,now,fastest);
            if (!overlay_.empty() && width > 0) {
                const double scale = view.window.backingScaleFactor;
                if (!notice_.mask || width != previous_.width || scale != notice_scale_) {
                    notice_ = make_metal_notice(pipeline_.device,overlay_,width,scale);
                    notice_scale_ = scale;
                }
            }
            RenderSettings settings{profile,requested,status_.effective,status_.render_headroom(),gain_,
                              width > 0 && height > 0 && !(flags & (SDL_WINDOW_MINIMIZED|SDL_WINDOW_HIDDEN)),
                              requested == Mode::hdr && status_.potential > 1,
                              paced_display(fastest,slowest),
                              paced_display(fastest,slowest) && (frame.height % 224 == 0 || profile.adaptive) &&
                                  std::abs(fastest - presentation_period / 2) < presentation_period / 200,
                              width,height,
                              static_cast<unsigned>(frame.width),static_cast<unsigned>(frame.height),notice_};
            // Request EDR even before current headroom rises above one.
            if (settings.edr != previous_.edr) layer_.wantsExtendedDynamicRangeContent = settings.edr;
            // A timed drawable can still be queued when the next frame needs
            // a surface. Leave room for that frame and the one on screen.
            // Keep two GPU slots and just one replaceable pending packet.
            if (settings.paced != previous_.paced) layer_.maximumDrawableCount = settings.paced ? 3 : 2;
            // Two different spatial patterns can have the same averaged RGB.
            const bool changed = !pixels_ || pixels_->rgba != frame.rgba || pixels_->edges != frame.edges ||
                (pixels_->field != frame.field &&
                 (!pixels_->field || !frame.field || *pixels_->field != *frame.field));
            if (changed) {
                pixels_ = std::make_shared<const ff6::FrameBuffer>(frame);
                ++generation_;
            }
            // Cache unchanged source textures, not the visible EDR presentation.
            // Once gain settles, deduplicating whole HDR frames leaves Core
            // Animation with an idle drawable even while the game is running.
            // Keep presenting the retained image while HDR is requested on an
            // EDR screen (including warmup); hidden/minimized windows stay idle.
            // Movies keep their own sample cadence through repeated pictures.
            // For a still game image, keep the paced layer responsive without
            // uploading the texture again or redrawing it every tick.
            const bool refresh = settings.active && (settings.edr || new_movie_sample ||
                idle_refresh_due(settings.paced, next_tick_ns, last_queued_tick_));
            if (changed || settings != previous_ || refresh) {
                // Anchor each packet to the game clock, independent of CPU/GPU
                // completion jitter. A newer packet replaces its target too.
                const double present_at = target_time(next_tick_ns, fastest, slowest);
                std::lock_guard lock(shared_->mutex);
                if (shared_->ready) ++shared_->coalesced;
                shared_->pending = {pixels_,generation_,settings,present_at};
                last_queued_tick_ = next_tick_ns;
                shared_->ready = true;
                shared_->wake.notify_one();
            }
            previous_ = settings;
        }
    }
    void overlay(const std::string& text) override {
        if (text == overlay_) return;
        overlay_ = text;
        notice_ = {};
        @autoreleasepool {
            NSView* view = (__bridge NSView*)view_;
            view.accessibilityHelp = text.empty() ? nil : [NSString stringWithUTF8String:text.c_str()];
        }
    }
    Status status() const override {
        auto result = status_;
        std::lock_guard lock(shared_->mutex);
        result.presented = shared_->presented;
        result.coalesced = shared_->coalesced;
        result.error = shared_->error;
        result.gpu_p95_ms = shared_->gpu_p95_ms;
        return result;
    }
};
} // namespace
std::unique_ptr<Backend> make_metal_backend(SDL_Window* window, const std::filesystem::path& library) {
    return std::make_unique<MetalBackend>(window,library);
}
} // namespace presentation
