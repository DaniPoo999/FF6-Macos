#include "game_presenter.hpp"
#include <array>
#include <iostream>
#include <stdexcept>

namespace presentation {
void copy_game_pixels(const ff6::CanonicalFrame& source, ff6::FrameBuffer& output) {
    if (source.width != output.width || source.height != output.height ||
        source.intensity.size() != source.height ||
        source.colors.size() != std::size_t{source.width} * source.height ||
        output.rgba.size() != source.colors.size())
        throw std::invalid_argument("Mismatched presentation frame dimensions");

    // Brightness acts on each five-bit channel independently. Use the same
    // quantization and expansion as the scalar path, once per possible input.
    static const auto channels = [] {
        std::array<std::array<std::uint32_t,32>,16> rows{};
        for (std::uint8_t level = 0; level < rows.size(); ++level) {
            for (ff6::Rgb555 red = 0; red < rows[level].size(); ++red) {
                const auto color = ff6::quantize_intensity_rgb555(red, level);
                rows[level][red] = ff6::rgba8(ff6::decode_color(color)) >> 24U;
            }
        }
        return rows;
    }();
    std::size_t pixel = 0;
    for (const auto level : source.intensity) {
        if (level >= channels.size()) throw std::runtime_error("Invalid raster intensity");
        const auto& channel = channels[level];
        for (unsigned x = 0; x < source.width; ++x, ++pixel) {
            const auto c = source.colors[pixel];
            if (c > 0x7fff) throw std::runtime_error("Canonical color exceeds RGB555");
            output.rgba[pixel] = (channel[c & 31U] << 24U) |
                                 (channel[(c >> 5U) & 31U] << 16U) |
                                 (channel[c >> 10U] << 8U) | 255U;
        }
    }
}

namespace {
void check(bool ok) { if (!ok) throw std::runtime_error(SDL_GetError()); }
class SDLBackend final : public Backend {
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer_{nullptr, SDL_DestroyRenderer};
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture_{nullptr, SDL_DestroyTexture};
    std::string overlay_;
    Status status_;
  public:
    explicit SDLBackend(SDL_Window* window) {
        renderer_.reset(SDL_CreateRenderer(window, nullptr));
        check(renderer_ != nullptr);
    }
    void overlay(const std::string& text) override { overlay_ = text; }
    Status status() const override { return status_; }
    void present(const ff6::FrameBuffer& frame, Settings settings, std::uint64_t, bool) override {
        status_.requested = settings.mode();
        if (!texture_ || texture_->w != frame.width || texture_->h != frame.height) {
            texture_.reset(SDL_CreateTexture(renderer_.get(),SDL_PIXELFORMAT_RGBA8888,
                                             SDL_TEXTUREACCESS_STREAMING,frame.width,frame.height));
            check(texture_ != nullptr);
            check(SDL_SetTextureScaleMode(texture_.get(),frame.height == 240 ?
                                          SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST));
        }
        check(SDL_SetRenderLogicalPresentation(renderer_.get(),settings.aspect_4_3 ? 896 : 768,672,
                                               SDL_LOGICAL_PRESENTATION_LETTERBOX));
        check(SDL_UpdateTexture(texture_.get(),nullptr,frame.rgba.data(),frame.width*4));
        check(SDL_SetRenderDrawColor(renderer_.get(),0,0,0,255));
        check(SDL_RenderClear(renderer_.get()));
        check(SDL_RenderTexture(renderer_.get(),texture_.get(),nullptr,nullptr));
        if (!overlay_.empty()) {
            check(SDL_SetRenderDrawColor(renderer_.get(),255,255,255,255));
            check(SDL_RenderDebugText(renderer_.get(),8,8,overlay_.c_str()));
        }
        check(SDL_RenderPresent(renderer_.get()));
        ++status_.presented;
    }
};
}
GamePresenter::GamePresenter(SDL_Window* window, const std::filesystem::path& library,
                             std::filesystem::path preferences, std::optional<Mode> initial,
                             bool persist, std::unique_ptr<Backend> backend)
    : window_(window), preferences_(std::move(preferences)),
      backend_(std::move(backend)),
      settings_(persist ? load_settings(preferences_) : Settings{}), persist_(persist) {
    if (initial) {
        settings_.enabled = *initial != Mode::off;
        if (settings_.enabled) settings_.shader = *initial;
    }
    requested_ = settings_.mode();
#ifdef __APPLE__
    if (!backend_ && std::string_view(SDL_GetCurrentVideoDriver()) == "cocoa") {
        try { backend_ = make_metal_backend(window,library); }
        catch (const std::exception& e) { failure_ = e.what(); }
    }
#else
    (void)library;
#endif
    if (!backend_) fallback(failure_);
    if (requested_ != Mode::off || !failure_.empty()) notice_until_ = SDL_GetTicks() + 4000;
}
GamePresenter::~GamePresenter() = default;
void GamePresenter::fallback(const std::string& error) {
    failure_ = error;
    backend_.reset();
    backend_ = std::make_unique<SDLBackend>(window_);
    if (!error.empty()) std::cerr << "Presentation fallback: " << error << '\n';
    notice_until_ = SDL_GetTicks() + 4000;
}
void GamePresenter::select(Mode mode, bool save) {
    auto settings = settings_;
    settings.enabled = mode != Mode::off;
    if (settings.enabled) settings.shader = mode;
    configure(settings, save);
}
void GamePresenter::configure(Settings settings, bool save) {
    settings = sanitized(settings);
    if (settings == settings_) return;
    settings_ = settings;
    requested_ = settings_.mode();
    notice_until_ = SDL_GetTicks() + 3000;
    if (save && persist_) {
        try { save_settings(preferences_,settings_); }
        catch (const std::exception& e) {
            // A failed host preference write must never stop a gameplay session.
            std::cerr << "Cannot save CRT preference: " << e.what() << '\n';
        }
    }
}
Status GamePresenter::status() const {
    auto result = backend_->status();
    result.requested = requested_;
    if (result.error.empty()) result.error = failure_;
    return result;
}
void GamePresenter::render(const ff6::FrameBuffer& frame, Settings profile, std::uint64_t next_tick_ns,
                           bool new_movie_sample) {
    const auto state = backend_->status();
    if (state.metal && !state.error.empty()) fallback(state.error);
    // Backend display queries and rendering never receive a game-state reference.
    try { backend_->present(frame,profile,next_tick_ns,new_movie_sample); }
    catch (const std::exception& e) {
        if (!backend_->status().metal) throw;
        fallback(e.what());
        backend_->present(frame,profile,next_tick_ns,new_movie_sample);
    }
}
void GamePresenter::present_movie(const ff6::FrameBuffer& frame, std::uint64_t next_refresh_ns,
                                  bool new_sample) {
    if (frame.width != 320 || frame.height != 240 || frame.rgba.size() != 320U*240U)
        throw std::invalid_argument("Expected a complete 320x240 movie frame");
    // Both square-pixel and TV presentation of the movies are 4:3.
    auto profile = settings_;
    profile.aspect_4_3 = true;
    backend_->overlay({});
    render(frame,profile,next_refresh_ns,new_sample);
}
void GamePresenter::present(const ff6::FrameBuffer& frame, const std::string& notice,
                            std::uint64_t next_tick_ns) {
    if (frame.width != 256 || frame.height != 224 || frame.rgba.size() != 256U*224U)
        throw std::invalid_argument("Expected a complete 256x224 presentation frame");
    render(frame,settings_,next_tick_ns,false);
    const auto state = backend_->status();
    if (state.effective != effective_) {
        effective_ = state.effective;
        notice_until_ = SDL_GetTicks() + 3000;
    }
    std::string message = notice;
    if (SDL_GetTicks() < notice_until_) {
        if (!message.empty()) message += '\n';
        message += requested_ == Mode::off ? "CRT Off" : requested_ == Mode::sdr ? "CRT SDR" : "CRT HDR";
        if (requested_ != Mode::off && !state.metal) message += " - unavailable; unfiltered";
        else if (requested_ == Mode::hdr && effective_ != Mode::hdr) message += " - SDR until HDR is available";
    }
    backend_->overlay(message);
}
} // namespace presentation
