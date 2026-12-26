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
        // Moving layers can sample several composites per pixel. Interpolate
        // the sixteen brightness levels once, preserving exact RGB8 rounding.
        std::array<std::array<std::uint8_t,32>,241> table{};
        for (unsigned fixed = 0; fixed < table.size(); ++fixed) {
            const auto& lower = rows[fixed / 16U];
            const auto& upper = rows[std::min(15U, fixed / 16U + 1U)];
            const auto fraction = fixed % 16U;
            for (unsigned i = 0; i < lower.size(); ++i)
                table[fixed][i] = static_cast<std::uint8_t>(
                    (lower[i] * (16U - fraction) + upper[i] * fraction + 8U) / 16U);
        }
        return table;
    }();
    constexpr unsigned pixel_area = 256U * 256U;
    unsigned base_area = pixel_area;
    if (source.presentation_blend && !source.presentation_blend->regions.empty()) {
        const auto& blend = *source.presentation_blend;
        if (blend.scale != 256 || blend.weight || blend.palette_weight || blend.regions.size() > 8)
            throw std::invalid_argument("Invalid motion regions");
        for (const auto& region : blend.regions) {
            if (!region.area || region.area >= base_area || region.colors.size() != source.colors.size() ||
                (!region.precise.empty() && region.precise.size() != source.colors.size()))
                throw std::invalid_argument("Invalid motion region extent");
            base_area -= region.area;
        }
    } else if(source.presentation_blend){
        const auto& blend=*source.presentation_blend;
        const auto valid=[&](const auto& v){return !v.empty()&&v.size()<=source.colors.size()&&
                                                source.width&&v.size()%source.width==0;};
        if((blend.scale!=128&&blend.scale!=256)||blend.weight>=blend.scale||blend.palette_weight>=blend.scale||(!blend.weight&&!blend.palette_weight)||
           (blend.weight?!valid(blend.next):!blend.next.empty())||
           (blend.palette_weight?!valid(blend.palette_next):!blend.palette_next.empty())||
           (blend.weight&&blend.palette_weight?(!valid(blend.combined_next)||
               blend.combined_next.size()!=blend.next.size()||
               blend.combined_next.size()!=blend.palette_next.size()):!blend.combined_next.empty()))
            throw std::invalid_argument("Invalid fractional presentation extent");
    }
    if(!source.presentation_rgba.empty()&&source.presentation_rgba.size()!=source.colors.size())throw std::invalid_argument("Invalid precise color extent");
    if(!source.presentation_intensity.empty()&&source.presentation_intensity.size()!=source.height)
        throw std::invalid_argument("Invalid fractional brightness extent");
    // Accumulate one row at a time so adjacent pixels can be vectorized.
    // At full brightness RGB555 expands directly. Fades and precise
    // palette overrides still use the general conversion below.
    constexpr unsigned max_width = 512;
    const bool plain_regions = base_area != pixel_area && source.width <= max_width &&
        source.presentation_rgba.empty() &&
        std::ranges::all_of(source.presentation_blend->regions,
                            [](const auto& region) { return region.precise.empty(); });
    std::size_t pixel = 0;
    for (const auto level : source.intensity) {
        if (level >= 16) throw std::runtime_error("Invalid raster intensity");
        const unsigned fixed = source.presentation_intensity.empty() ? unsigned{level} * 16U :
                               source.presentation_intensity[pixel/source.width];
        if (fixed >= channels.size()) throw std::runtime_error("Invalid fractional brightness");
        if (plain_regions && fixed == 240) {
            // Areas sum to 65536. Even full white fits in 24 bits per
            // channel. Check the reserved color bit once for the whole row.
            unsigned used_bits = 0;
            std::array<unsigned, max_width> red{}, green{}, blue{};
            const auto expand = [](unsigned v) { return (v << 3U) | (v >> 2U); };
            const auto add = [&](const auto& colors, unsigned area) {
                for (unsigned j = 0; j < source.width; ++j) {
                    const unsigned c = colors[pixel + j];
                    used_bits |= c;
                    red[j] += area * expand(c & 31U);
                    green[j] += area * expand((c >> 5U) & 31U);
                    blue[j] += area * expand((c >> 10U) & 31U);
                }
            };
            add(source.colors, base_area);
            for (const auto& region : source.presentation_blend->regions)
                add(region.colors, region.area);
            if (used_bits > 0x7fff) throw std::runtime_error("Motion color exceeds RGB555");
            const auto average = [](unsigned sum) { return (sum + pixel_area / 2U) / pixel_area; };
            for (unsigned j = 0; j < source.width; ++j)
                output.rgba[pixel + j] = (average(red[j]) << 24U) | (average(green[j]) << 16U) |
                                         (average(blue[j]) << 8U) | 255U;
            pixel += source.width;
            continue;
        }
        const auto& row = channels[fixed];
        const auto sample = [&](unsigned index) -> unsigned { return row[index]; };
        for (unsigned x = 0; x < source.width; ++x, ++pixel) {
            const auto c = source.colors[pixel];
            if (c > 0x7fff) throw std::runtime_error("Canonical color exceeds RGB555");
            output.rgba[pixel] = (sample(c & 31U) << 24U) |
                                 (sample((c >> 5U) & 31U) << 16U) |
                                 (sample(c >> 10U) << 8U) | 255U;
            if(!source.presentation_rgba.empty()&&source.presentation_rgba[pixel])output.rgba[pixel]=source.presentation_rgba[pixel];
            if(source.presentation_blend){
                const auto& blend=*source.presentation_blend;
                if (base_area != pixel_area) {
                    const auto base = output.rgba[pixel];
                    unsigned r = (base >> 24U) * base_area;
                    unsigned g = ((base >> 16U) & 255U) * base_area;
                    unsigned b = ((base >> 8U) & 255U) * base_area;
                    for (const auto& region : blend.regions) {
                        const auto color = region.colors[pixel];
                        if (color > 0x7fff) throw std::runtime_error("Invalid motion region color");
                        const auto precise = region.precise.empty() ? 0U : region.precise[pixel];
                        r += region.area * (precise ? precise >> 24U : sample(color & 31U));
                        g += region.area * (precise ? (precise >> 16U) & 255U : sample((color >> 5U) & 31U));
                        b += region.area * (precise ? (precise >> 8U) & 255U : sample(color >> 10U));
                    }
                    const auto average = [](unsigned sum) { return (sum + pixel_area / 2U) / pixel_area; };
                    output.rgba[pixel] = (average(r) << 24U) | (average(g) << 16U) | (average(b) << 8U) | 255U;
                    continue;
                }
                const auto a=pixel<blend.next.size()?blend.next[pixel]:c;
                const auto b=pixel<blend.palette_next.size()?blend.palette_next[pixel]:c;
                const auto d=pixel<blend.combined_next.size()?blend.combined_next[pixel]:c;
                if(a>0x7fff||b>0x7fff||d>0x7fff)throw std::runtime_error("Invalid fractional color");
                if(a!=c||b!=c||d!=c||(!source.presentation_rgba.empty()&&source.presentation_rgba[pixel])||
                   (pixel<blend.next_precise.size()&&blend.next_precise[pixel])||
                   (pixel<blend.palette_next_precise.size()&&blend.palette_next_precise[pixel])||
                   (pixel<blend.combined_next_precise.size()&&blend.combined_next_precise[pixel])){
                    const unsigned wx=blend.weight,wy=blend.palette_weight;
                    const auto mix=[&](unsigned shift){
                        const auto get=[&](auto v){return sample((v>>shift)&31U);};
                        const unsigned packed_shift=24U-(shift/5U)*8U;
                        const unsigned c0=!source.presentation_rgba.empty()&&source.presentation_rgba[pixel]?(source.presentation_rgba[pixel]>>packed_shift)&255U:get(c);
                        const unsigned c1=pixel<blend.next_precise.size()&&blend.next_precise[pixel]?(blend.next_precise[pixel]>>packed_shift)&255U:get(a);
                        const unsigned c2=pixel<blend.palette_next_precise.size()&&blend.palette_next_precise[pixel]?(blend.palette_next_precise[pixel]>>packed_shift)&255U:get(b);
                        const unsigned c3=pixel<blend.combined_next_precise.size()&&blend.combined_next_precise[pixel]?(blend.combined_next_precise[pixel]>>packed_shift)&255U:get(d);
                        const unsigned n=blend.scale;
                        return (c0*(n-wx)*(n-wy)+c1*wx*(n-wy)+c2*(n-wx)*wy+c3*wx*wy+n*n/2U)/(n*n);
                    };
                    output.rgba[pixel]=(mix(0)<<24U)|(mix(5)<<16U)|(mix(10)<<8U)|255U;
                }
            }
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
            check(SDL_SetTextureScaleMode(texture_.get(),frame.width == 320 && frame.height == 240 ?
                                          SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST));
        }
        if (settings.adaptive && !settings.enabled) {
            int w=0,h=0;
            check(SDL_GetRenderOutputSize(renderer_.get(),&w,&h));
            const auto v=fit_frame(w,h,settings,frame.width,frame.height);
            check(SDL_SetRenderLogicalPresentation(renderer_.get(),frame.width*7,frame.height*6,
                v.x<0 || v.y<0 ? SDL_LOGICAL_PRESENTATION_OVERSCAN : SDL_LOGICAL_PRESENTATION_LETTERBOX));
        } else {
            check(SDL_SetRenderLogicalPresentation(renderer_.get(),settings.aspect_4_3 ? 896 : 768,672,
                                                    SDL_LOGICAL_PRESENTATION_LETTERBOX));
        }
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
        settings_.adaptive = false;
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
    settings.adaptive = false;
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
    profile.adaptive = false;
    profile.aspect_4_3 = true;
    backend_->overlay({});
    render(frame,profile,next_refresh_ns,new_sample);
}
void GamePresenter::present(const ff6::FrameBuffer& frame, const std::string& notice,
                            std::uint64_t next_tick_ns,bool menu_composite) {
    const bool wide = settings_.adaptive && !settings_.enabled;
    int resolution=frame.height/224;
    bool taller=false;
    if(wide&&frame.width%256==0){
        const int scale=frame.width/256;
        taller=scale>=1&&scale<=4&&frame.height%scale==0&&
            frame.height/scale>224&&frame.height/scale<=262&&frame.height/scale%2==0;
        if(taller)resolution=scale;
    }
    if (resolution<1||resolution>4||(!taller&&frame.height!=224*resolution)||
        (resolution>1&&settings_.effective_world_resolution()!=static_cast<unsigned>(resolution)&&
         !(menu_composite&&settings_.effective_blurred_menu()&&static_cast<unsigned>(resolution)==std::max(2U,settings_.effective_world_resolution())))||
        frame.width < 256*resolution || frame.width > (wide ? 512 : 256)*resolution ||
        frame.width%resolution||frame.rgba.size() != static_cast<std::size_t>(frame.width)*static_cast<unsigned>(frame.height))
        throw std::invalid_argument("Unexpected game presentation dimensions");
    render(frame,settings_,next_tick_ns,false);
    const auto state = backend_->status();
    if (state.effective != effective_) {
        effective_ = state.effective;
        notice_until_ = SDL_GetTicks() + 3000;
    }
    std::string message = notice;
    if (SDL_GetTicks() < notice_until_) {
        if (!message.empty()) message += '\n';
        message += settings_.adaptive ? "Adaptive widescreen (experimental)" :
                   requested_ == Mode::off ? "CRT Off" : requested_ == Mode::sdr ? "CRT SDR" : "CRT HDR";
        if (requested_ != Mode::off && !state.metal) message += " - unavailable; unfiltered";
        else if (requested_ == Mode::hdr && effective_ != Mode::hdr) message += " - SDR until HDR is available";
    }
    backend_->overlay(message);
}
} // namespace presentation
