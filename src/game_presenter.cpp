#include "game_presenter.hpp"
#include "raster_color.hpp"
#include "raster_rows.hpp"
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

    output.edges = source.edges;
    output.field.reset();
    std::shared_ptr<ff6::FieldSamples> field;
    const auto& channels = ff6::detail::brightness_channels();
    constexpr unsigned pixel_area = 256U * 256U;
    unsigned base_area = pixel_area;
    if (source.presentation_blend && !source.presentation_blend->regions.empty()) {
        const auto& blend = *source.presentation_blend;
        if (blend.scale != 256 || blend.weight || blend.palette_weight || blend.regions.size() > 15)
            throw std::invalid_argument("Invalid motion regions");
        for (const auto& region : blend.regions) {
            if (!region.area || region.area >= base_area || region.colors.size() != source.colors.size() ||
                (!region.precise.empty() && region.precise.size() != source.colors.size()))
                throw std::invalid_argument("Invalid motion region extent");
            base_area -= region.area;
        }
        if (blend.field_grid.count() > 1) {
            if (blend.field_grid.count() != blend.regions.size() + 1)
                throw std::invalid_argument("Invalid field motion grid");
            field = std::make_shared<ff6::FieldSamples>();
            field->grid = blend.field_grid;
            field->colors.resize(source.colors.size() * field->grid.count());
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
    // At full brightness RGB555 expands directly. Fades and fractional
    // blends with precise colors still use the general conversion below.
    const auto expand = [](unsigned v) { return (v << 3U) | (v >> 2U); };
    constexpr unsigned max_width = 512;
    const bool plain_regions = base_area != pixel_area && source.width <= max_width &&
        source.presentation_rgba.empty() &&
        std::ranges::all_of(source.presentation_blend->regions,
                            [](const auto& region) { return region.precise.empty(); });
    const auto convert_row = [&](unsigned y) {
        std::size_t pixel = std::size_t{y} * source.width;
        const auto level = source.intensity[y];
        if (level >= 16) throw std::runtime_error("Invalid raster intensity");
        const unsigned fixed = source.presentation_intensity.empty() ? unsigned{level} * 16U :
                               source.presentation_intensity[y];
        if (fixed >= channels.size()) throw std::runtime_error("Invalid fractional brightness");
        if (fixed == 240 && !source.presentation_blend) {
            // HD terrain and battle effects already resolved any fractional
            // colors. Expand the ordinary samples in parallel across a row,
            // preserving precise overrides and validating even hidden colors.
            const auto* colors = source.colors.data() + pixel;
            const auto* precise = source.presentation_rgba.empty() ? nullptr : source.presentation_rgba.data() + pixel;
            auto* out = output.rgba.data() + pixel;
            unsigned used_bits = 0;
            for (unsigned x=0;x<source.width;++x) {
                const unsigned c=colors[x];
                used_bits |= c;
                const auto rgba = (expand(c&31U)<<24U) | (expand((c>>5U)&31U)<<16U) |
                                  (expand(c>>10U)<<8U) | 255U;
                out[x] = precise && precise[x] ? precise[x] : rgba;
            }
            if (used_bits > 0x7fff) throw std::runtime_error("Canonical color exceeds RGB555");
            return;
        }
        if (plain_regions && fixed == 240) {
            // Areas sum to 65536. Even full white fits in 24 bits per
            // channel. Check the reserved color bit once for the whole row.
            unsigned used_bits = 0;
            std::array<unsigned, max_width> red{}, green{}, blue{};
            const auto add = [&](const auto& colors, unsigned area, std::size_t plane) {
                auto* dest = field ? field->colors.data() + plane * source.colors.size() + pixel : nullptr;
                for (unsigned j = 0; j < source.width; ++j) {
                    const unsigned c = colors[pixel + j];
                    used_bits |= c;
                    const auto r = expand(c & 31U), g = expand((c >> 5U) & 31U), b = expand((c >> 10U) & 31U);
                    red[j] += area * r;
                    green[j] += area * g;
                    blue[j] += area * b;
                    if (dest) dest[j] = (r << 24U) | (g << 16U) | (b << 8U) | 255U;
                }
            };
            // Samples are composed in increasing source phase, the reverse
            // of display order. The unshifted top-left sample is always 0.
            add(source.colors, base_area, 0);
            auto plane = source.presentation_blend->regions.size();
            for (const auto& region : source.presentation_blend->regions)
                add(region.colors, region.area, plane--);
            if (used_bits > 0x7fff) throw std::runtime_error("Motion color exceeds RGB555");
            const auto average = [](unsigned sum) { return (sum + pixel_area / 2U) / pixel_area; };
            for (unsigned j = 0; j < source.width; ++j)
                output.rgba[pixel + j] = (average(red[j]) << 24U) | (average(green[j]) << 16U) |
                                         (average(blue[j]) << 8U) | 255U;
            return;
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
                    if (field) field->colors[pixel] = base;
                    auto plane = blend.regions.size();
                    unsigned r = (base >> 24U) * base_area;
                    unsigned g = ((base >> 16U) & 255U) * base_area;
                    unsigned b = ((base >> 8U) & 255U) * base_area;
                    for (const auto& region : blend.regions) {
                        const auto color = region.colors[pixel];
                        if (color > 0x7fff) throw std::runtime_error("Invalid motion region color");
                        const auto precise = region.precise.empty() ? 0U : region.precise[pixel];
                        const auto red = precise ? precise >> 24U : sample(color & 31U);
                        const auto green = precise ? (precise >> 16U) & 255U : sample((color >> 5U) & 31U);
                        const auto blue = precise ? (precise >> 8U) & 255U : sample(color >> 10U);
                        r += region.area * red;
                        g += region.area * green;
                        b += region.area * blue;
                        if (field) field->colors[plane-- * source.colors.size() + pixel] =
                            (red << 24U) | (green << 16U) | (blue << 8U) | 255U;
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
    };
    ff6::detail::render_rows(source.width, source.height, 1, [&](unsigned first, unsigned last) {
        for (auto y = first; y < last; ++y) convert_row(y);
    });
    output.field = std::move(field);
}

namespace {
void check(bool ok) { if (!ok) throw std::runtime_error(SDL_GetError()); }
bool movie_size(const ff6::FrameBuffer& frame) {
    return (frame.width == 320 && frame.height == 240) || (frame.width == 1280 && frame.height == 960);
}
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
            check(SDL_SetTextureScaleMode(texture_.get(),movie_size(frame) ?
                                          SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST));
        }
        if (settings.adaptive) {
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
    if (initial) settings_.set_mode(*initial);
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
    settings.set_mode(mode);
    configure(settings, save);
}
void GamePresenter::configure(Settings settings, bool save) {
    settings = sanitized(settings);
    if (settings == settings_ && !(settings_unsaved_ && save && persist_)) return;
    // The overlay only describes the display mode. Resizing the terrain or
    // tuning a shader shouldn't show and hide an unchanged native label.
    if (settings.adaptive != settings_.adaptive || settings.mode() != requested_)
        notice_until_ = SDL_GetTicks() + 3000;
    settings_ = settings;
    requested_ = settings_.mode();
    if (save && persist_) {
        try {
            save_settings(preferences_,settings_);
            settings_unsaved_ = false;
        }
        catch (const std::exception& e) {
            // A failed host preference write must never stop a gameplay session.
            if (!settings_unsaved_)
                std::cerr << "Cannot save graphics settings: " << e.what() << '\n';
            settings_unsaved_ = true;
            settings_notice_until_ = SDL_GetTicks() + 5000;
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
                                  bool new_sample, const std::string& notice) {
    if (!movie_size(frame) || frame.rgba.size() != static_cast<std::size_t>(frame.width * frame.height))
        throw std::invalid_argument("Expected a complete 320x240 or 1280x960 movie frame");
    // Both square-pixel and TV presentation of the movies are 4:3.
    auto profile = settings_;
    profile.adaptive = false;
    profile.aspect_4_3 = true;
    update_notice(notice, true);
    render(frame,profile,next_refresh_ns,new_sample);
}
void GamePresenter::present(const ff6::FrameBuffer& frame, const std::string& notice,
                            std::uint64_t next_tick_ns,bool menu_composite) {
    const bool wide = settings_.adaptive;
    int resolution=frame.height/224;
    bool taller=false;
    if(wide&&frame.width%256==0){
        const int scale=frame.width/256;
        taller=scale>=1&&scale<=4&&frame.height%scale==0&&
            frame.height/scale>224&&frame.height/scale<=262&&frame.height/scale%2==0;
        if(taller)resolution=scale;
    }
    if (resolution<1||resolution>4||(!taller&&frame.height!=224*resolution)||
        (resolution>1&&settings_.world_resolution!=static_cast<unsigned>(resolution)&&
         !(menu_composite&&settings_.blurred_menu&&static_cast<unsigned>(resolution)==settings_.menu_raster_scale()))||
        frame.width < 256*resolution || frame.width > (wide ? 512 : 256)*resolution ||
        frame.width%resolution||frame.rgba.size() != static_cast<std::size_t>(frame.width)*static_cast<unsigned>(frame.height))
        throw std::invalid_argument("Unexpected game presentation dimensions");
    update_notice(notice, false);
    render(frame,settings_,next_tick_ns,false);
}
void GamePresenter::update_notice(const std::string& notice, bool movie) {
    const auto state = backend_->status();
    if (state.effective != effective_) {
        effective_ = state.effective;
        notice_until_ = SDL_GetTicks() + 3000;
    }
    std::string message = notice;
    const auto now = SDL_GetTicks();
    if (settings_unsaved_ && now < settings_notice_until_) {
        if (!message.empty()) message += '\n';
        message += "Couldn't save graphics settings. Changes apply this session.";
    }
    if (now < notice_until_) {
        if (!message.empty()) message += '\n';
        if (!movie && settings_.adaptive) message += "Adaptive widescreen / ";
        message += requested_ == Mode::off ? "CRT Off" : requested_ == Mode::sdr ? "CRT SDR" : "CRT HDR";
        if (requested_ != Mode::off && !state.metal) message += " - unavailable; unfiltered";
        else if (requested_ == Mode::hdr && effective_ != Mode::hdr) message += " - SDR until HDR is available";
    }
    backend_->overlay(message);
}
} // namespace presentation
