#include "ff6/field_session.hpp"
#include "rom-materials/battle_initial_refresh_level.macros.inc"
#include "rom-materials/audio_loading_choices.macros.inc"
#include "rom-materials/menu_save_success_sound.macros.inc"
#include "rom-materials/menu_navigation_sound_bound.macros.inc"
#include "rom-materials/field_transition_brightness.macros.inc"
#include "world_hd.hpp"
#include "affine_hd.hpp"
#include "ff6/adaptive_scene.hpp"
#include "ff6/advance_spells.hpp"
#include "ff6/advance.hpp"
#include "ff6/advance_clear.hpp"
#include "ff6/advance_credit.hpp"
#include "ff6/battle_display.hpp"
#include "ff6/battle_entry.hpp"
#include "ff6/battle_scene.hpp"
#include "ff6/battle_schedule.hpp"
#include "ff6/battle_submission.hpp"
#include "ff6/field_boot.hpp"
#include "ff6/field_adaptive.hpp"
#include "ff6/field_party_switch.hpp"
#include "ff6/game_time.hpp"

namespace ff6 {
const std::optional<CanonicalFrame>& FieldSession::visible() const {
    if (!cached_visible_ && published_picture_)
        cached_visible_ = render_scene(*published_picture_);
    return cached_visible_;
}
void FieldSession::publish_picture(RasterScene image, PictureKind kind) {
    // HD renders directly from the scene. Retain the exact Classic snapshot
    // for visible(), even if the cinematic owner finishes on this tick.
    if (kind == PictureKind::world || kind == PictureKind::opening || kind == PictureKind::terrain_cinematic)
        cached_visible_.reset();
    else
        cached_visible_ = render_scene(image);
    picture_kind_ = kind;
    published_field_frame_ = scene_.frames();
    published_picture_ = std::move(image);
    published_world_.reset();
}
bool FieldSession::exploration_picture() const {
    return picture_kind_==PictureKind::field||picture_kind_==PictureKind::world;
}
std::uint8_t FieldSession::exploration_brightness() const {
    if (!exploration_picture() || !published_picture_) return 0;
    const auto& levels = published_picture_->intensity;
    return levels.empty() ? 0 : levels[levels.size()/2];
}
int FieldSession::exploration_anchor(std::uint16_t width)const{
    if(width<=256)return 0;
    if(picture_kind_==PictureKind::field&&published_field_frame_==scene_.frames())
        return scene_.published_field_viewport(width).anchor;
    return (int(width)-256)/2;
}
// A menu return can substitute full brightness, but still uses the same
// published camera, scenery, apertures and hidden-object state as gameplay.
FieldSession::WorldView FieldSession::published_world_view(std::uint16_t width, std::uint16_t height,
        bool smooth, unsigned resolution, std::uint8_t brightness) const {
    const auto& p=*published_world_;
    auto scene=compose_world_scene(*world_assets_,p.state,p.graphics,p.palette,brightness,p.camera_scale,
                                   p.presentation,width,smooth,p.free_motion,height);
    if(p.hide_objects)scene.objects.reset();
    const auto& shot=p.presentation;
    const bool cinematic=shot.approach||shot.falcon||shot.crash||shot.ruin||shot.judgment;
    return {std::move(scene),p.state.poison_flash?1U:resolution,cinematic?0U:(p.state.chocobo?2U:1U)};
}
CanonicalFrame FieldSession::WorldView::render() const {
    if(resolution>1){
        if(terrain_count)
            if(auto hd=render_world_hd(scene,resolution,terrain_count))return std::move(*hd);
        return render_affine_hd(scene,resolution);
    }
    return render_scene(scene);
}
std::optional<FieldSession::WorldView> FieldSession::menu_resize_world(bool smooth,unsigned resolution) const {
    if(picture_kind_!=PictureKind::world||!published_world_||!world_assets_)return {};
    return published_world_view(512,224,smooth,resolution,published_world_->brightness);
}
std::optional<FieldSession::MenuOverlay> FieldSession::field_menu_overlay(std::uint16_t width)const{
    if(!field_menu_||picture_kind_!=PictureKind::menu||!published_picture_)return {};
    auto scene=expand_adaptive_menu_overlay(*published_picture_,width);
    const auto intensity=scene.intensity;
    // The existing menu fade is presentation opacity over the frozen world,
    // instead of making both panels and scenery go black.
    scene.intensity.assign(scene.height,15);
    std::vector<std::uint8_t> opacity;
    auto frame=render_scene_with_coverage(scene,opacity);
    MenuOverlay overlay{std::move(frame),std::move(opacity)};
    for(std::size_t i=0;i<overlay.opacity.size();++i)
        if(overlay.opacity[i])overlay.opacity[i]=static_cast<std::uint8_t>(intensity[i/scene.width]*17U);
    return overlay;
}
std::optional<CanonicalFrame> FieldSession::menu_return_picture(std::uint16_t width,bool smooth,unsigned resolution) const {
    const auto level = exploration_brightness();
    if(!level)return {}; // the reload has not yet produced a visible scene
    if(level==15){
        auto current=adaptive_picture(width,smooth,resolution);
        return current?current:visible();
    }
    if(picture_kind_==PictureKind::world&&published_world_&&world_assets_)
        return published_world_view(width,224,smooth,resolution,15).render();
    if(picture_kind_==PictureKind::field&&published_picture_&&published_field_frame_==scene_.frames()){
        auto scene=*published_picture_;
        if(width>256)if(auto wide=scene_.adaptive_scene(scene,width,224,smooth))scene=std::move(*wide);
        // Keep authored row masks (e.g. dark cinematic bars); only lift rows
        // using the global return fade level.
        for(auto& intensity:scene.intensity)if(intensity==level)intensity=15;
        if(!scene.presentation_intensity.empty())
            for(auto& intensity:scene.presentation_intensity)if(intensity/16U==level)intensity=240;
        if(smooth&&scene.width==256)scene_.smooth_parallax(scene);
        return render_scene(scene);
    }
    return {};
}
std::optional<CanonicalFrame> FieldSession::menu_return_picture(std::uint16_t width,bool smooth,unsigned resolution,std::uint16_t height) const {
    if(height==224)return menu_return_picture(width,smooth,resolution);
    if (width!=256 || height<=224 || height>262 || height%2) return {};
    const auto level = exploration_brightness();
    if(!level)return {};
    if(level==15){
        auto picture=adaptive_picture(width,smooth,resolution,height);
        if(picture&&picture->width%256==0&&picture->height==height*(picture->width/256))return picture;
        return {};
    }
    if(picture_kind_==PictureKind::world&&published_world_&&world_assets_)
        return published_world_view(width,height,smooth,resolution,15).render();
    if(picture_kind_==PictureKind::field&&published_picture_&&published_field_frame_==scene_.frames())
        if(auto field=scene_.adaptive_tall_scene(*published_picture_,height,smooth)){
            for(auto& intensity:field->intensity)if(intensity==level)intensity=15;
            if(!field->presentation_intensity.empty())
                for(auto& intensity:field->presentation_intensity)if(intensity/16U==level)intensity=240;
            return render_scene(*field);
        }
    return {};
}
std::optional<CanonicalFrame> FieldSession::responsive_field_picture(std::uint16_t width, std::uint16_t height) const {
    // FieldLoop::advance publishes the preceding draw/scroll state, samples
    // input, then prepares the next draw state. Only display already-decided
    // motion. No future held-button guess, event visit, timer dispatch, random
    // draw, music update or persistence access is needed to remove this lag.
    if (height < 224 || height > 262 || height % 2 || (height != 224 && width != 256) ||
        width < 256 || width > 512 || width % 2 || !published_picture_ ||
        picture_kind_ != PictureKind::field || boundary_ != FieldLoopBoundary::frame ||
        stopped_ || pending_tick_ || loading_ || menu_fade_ || field_menu_ || save_menu_ ||
        battle_transition_ || battle_menus_ || battle_entry_ || scene_.owned_.world ||
        published_field_frame_ != scene_.frames() ||
        scene_.phase_ != FieldLoop::Phase::frame_begin || !scene_.drawing_ready_ ||
        scene_.event_running())
        return {};
    const auto& field = scene_.owned_;
    // Holding a direction through an ordinary map reveal or a location
    // title already moves the party. Switching to the prepared pose only
    // when the overlay ends would skip a movement sample at that boundary.
    const auto& fade = field.transition.fade;
    const bool revealing = fade.direction == FieldFadeDirection::brighter && fade.step == 16 &&
                           fade.brightness == scene_.published_field_brightness() &&
                           fade.brightness != 0 && fade.brightness % 16U == 0;
    if (field.startup || field.transition.pending ||
        (!revealing && (fade.active() || fade.brightness != 240)) ||
        ((revealing || field.dialogue.title_remaining()) && !published_picture_->objects) ||
        field.dialogue.open() || field.dialogue.status().ending_bars ||
        field.ending_bars || field.flashlight.active || field.pyramid.object ||
        field.flash.rate || field.shake.control || field.player.effects.mosaic_counter ||
        field.selected_encounter || field.battle ||
        std::ranges::any_of(field.dialogue.bands(), [](auto phase){return phase != 0;}) ||
        std::ranges::any_of(field.timers, [](const auto& timer){
            return timer.event || timer.visible_field || timer.remaining;
        }))
        return {};
    // The player's free movement must be under control. Scripted scenes
    // sometimes use the same map and must retain the authored publication.
    const auto player = field.state.field.update_order[0];
    if (!player || field.state.field.objects[*player].movement.mode != 2)
        return {};
    // Use an isolated value-owned FieldLoop. Its immutable asset handles are
    // shared just as in FieldLoop::advance's existing transactional copy.
    // Invoke only the existing display publication (not advance_impl).
    auto next = scene_;
    next.smooth_player_stride();
    // Only the motion gets a preview. Keep the current light level and
    // title lifetime, including the first actor-free LoadMap picture.
    if (revealing)
        next.owned_.transition.fade = FieldFade{fade.brightness};
    next.publish_frame();
    auto picture = *next.visible();
    if (width > 256 || height > 224) {
        auto expanded = next.adaptive_scene(picture, width, height, true);
        if (!expanded) return {};
        picture = std::move(*expanded);
    } else (void)next.smooth_parallax(picture);
    return render_scene(picture);
}
std::optional<CanonicalFrame> FieldSession::responsive_battle_picture(std::uint16_t width, std::uint16_t height) const {
    // Tall adaptive layouts also retain the authored 256x224 battle frame.
    if (height < 224 || height > 262 || height % 2 || (height != 224 && width != 256) ||
        width < 256 || width > 512 || width % 2 || stopped_ ||
        picture_kind_ != PictureKind::battle || !battle_menus_ || !battle_state_)
        return {};
    auto scene = battle_menus_->responsive_menu_picture(*battle_state_);
    if (!scene) return {};
    if (width > 256) *scene = expand_adaptive_scene(*scene, width, AdaptiveScene::battle);
    return render_smooth_battle(*scene);
}
bool FieldSession::fractional_field_fade(bool smooth) const {
    // At levels 1..15 the native picture already reads as black. Use the
    // published field level before taking the blank-frame shortcut in any
    // aspect ratio. Live event state can already refer to the next fade.
    const auto brightness=scene_.published_field_brightness();
    return smooth&&picture_kind_==PictureKind::field&&published_picture_&&
        published_field_frame_==scene_.frames()&&brightness<240&&brightness%16U;
}
std::optional<CanonicalFrame> FieldSession::adaptive_picture(std::uint16_t width, bool improved_smoothness,unsigned world_resolution) const {
    if(!published_picture_||width<256)return std::nullopt;
    // The last tier picture still belongs to the scroll after the live
    // transition has handed control back to the battle.
    const bool tier = picture_kind_ == PictureKind::cinematic;
    if (improved_smoothness && (picture_kind_ == PictureKind::battle || tier) &&
        published_picture_ && has_battle_motion(*published_picture_)) {
        const auto& scene = *published_picture_;
        const auto scale = scene.affine_layers.empty() ? 1U : world_resolution;
        if (width == 256) return render_smooth_battle(scene, scale);
        const auto kind = tier ? AdaptiveScene::battle_tier : AdaptiveScene::battle;
        return render_smooth_battle(expand_adaptive_scene(scene, width, kind), scale);
    }
    if(picture_kind_==PictureKind::world&&published_world_&&world_assets_){
        if(width==256&&!improved_smoothness&&(world_resolution<=1||published_world_->state.poison_flash))
            return std::nullopt;
        return published_world_view(width,224,improved_smoothness,world_resolution,published_world_->brightness).render();
    }
    const auto smooth_terrain = [&]() -> std::optional<RasterScene> {
        if (continent_rise_) return continent_rise_->scene(true);
        if (world_ruin_) return world_ruin_->scene(true);
        if (ending_flight_) return ending_flight_->scene(true);
        return {};
    };
    // Flat interludes and loading frames stay on the ordinary path. Only
    // rebuild the published scene for additional detail or a smooth phase.
    if (world_resolution > 1 && !published_picture_->affine_layers.empty()) {
        std::optional<RasterScene> enhanced;
        std::optional<AdaptiveScene> kind;
        if (picture_kind_ == PictureKind::opening && credits_) {
            if (improved_smoothness) enhanced = credits_->adaptive_visible();
            kind = AdaptiveScene::opening;
        } else if (picture_kind_ == PictureKind::terrain_cinematic) {
            if (mine_cart_) enhanced = mine_cart_->hd_scene();
            else if (improved_smoothness) enhanced = smooth_terrain();
            kind = AdaptiveScene::terrain_cinematic;
        } else if (picture_kind_ == PictureKind::battle) {
            kind = AdaptiveScene::battle;
        }
        if (kind) {
            const auto& picture = enhanced ? *enhanced : *published_picture_;
            if (width > 256)
                return render_affine_hd(expand_adaptive_scene(picture, width, *kind), world_resolution);
            return render_affine_hd(picture, world_resolution);
        }
    }
    if(width==256&&!improved_smoothness)return std::nullopt;
    const bool fractional_field=fractional_field_fade(improved_smoothness);
    const auto smooth_field=[&](CanonicalFrame result,bool wide){
        if(!fractional_field)return result;
        const bool extra_rows=wide&&!scene_.state().ending_bars&&!scene_.state().dialogue.status().ending_bars;
        refine_field_fade(result.intensity,result.presentation_intensity,scene_.published_field_brightness(),extra_rows);
        return result;
    };
    if(improved_smoothness){
        std::optional<RasterScene> enhanced;std::optional<AdaptiveScene> kind;
        if(picture_kind_==PictureKind::title&&title_){
            enhanced=title_->smooth_visible();kind=title_->adaptive_town_scene()?AdaptiveScene::title_town:AdaptiveScene::title;
        }else if(picture_kind_==PictureKind::terrain_cinematic){
            enhanced=smooth_terrain();
            kind=AdaptiveScene::terrain_cinematic;
        }else if(picture_kind_==PictureKind::cast_cinematic&&ending_characters_){
            enhanced=ending_characters_->scene(true);kind=AdaptiveScene::cast_cinematic;
        }else if(picture_kind_==PictureKind::book&&ending_book_){
            enhanced=ending_book_->scene(true);kind=AdaptiveScene::book;
        }
        if(enhanced&&kind){
            if(width==256)return render_scene(*enhanced);
            auto wide=render_scene(expand_adaptive_scene(*enhanced,width,*kind));
            if(*kind==AdaptiveScene::title){
                // The exact native center owns the finite logo; wide lightning
                // and backdrop keep their own independently composed sides.
                auto center=render_scene(*enhanced);const unsigned margin=(width-256U)/2U;
                if(!center.presentation_rgba.empty()&&wide.presentation_rgba.empty())wide.presentation_rgba.resize(wide.colors.size());
                for(unsigned y=0;y<center.height;++y){
                    std::copy_n(center.colors.begin()+y*256U,256,wide.colors.begin()+y*width+margin);
                    if(!wide.presentation_rgba.empty()){
                        if(center.presentation_rgba.empty())std::fill_n(wide.presentation_rgba.begin()+y*width+margin,256,0U);
                        else std::copy_n(center.presentation_rgba.begin()+y*256U,256,wide.presentation_rgba.begin()+y*width+margin);
                    }
                }
            }
            return wide;
        }
    }
    if(width==256&&picture_kind_!=PictureKind::opening){
        if(improved_smoothness&&picture_kind_==PictureKind::field&&published_picture_&&published_field_frame_==scene_.frames()){
            auto picture=*published_picture_;if(scene_.smooth_parallax(picture))return smooth_field(render_scene(picture),false);
        }
        if(fractional_field)return smooth_field(*visible(),false);
        return std::nullopt;
    }
    // Fully faded/loading frames are still a wide picture. In particular the
    // field-to-battle handoff publishes a blank Classic-kind frame before the
    // battle owner has a semantic scene; don't resize the presenter here.
    if(!fractional_field&&std::ranges::all_of(published_picture_->intensity,[](auto level){return level==0;})){
        const auto height=published_picture_->height;
        return CanonicalFrame{width,height,std::vector<Rgb555>(std::size_t{width}*height),published_picture_->intensity};
    }
    if(picture_kind_==PictureKind::opening&&credits_){
        if(auto picture=improved_smoothness?credits_->adaptive_visible():credits_->visible()){
            if(width==256)return render_scene(*picture);
            return render_scene(expand_adaptive_scene(*picture,width,AdaptiveScene::opening));
        }
    }
    if(width==256)return std::nullopt;
    // Keep finite artwork centred, but use the actual published atmospheric
    // sprite layer around it. Flattening the logo stage into a 256-wide image
    // previously confined lightning to the centre, making dark side bands.
    if(picture_kind_==PictureKind::title) {
        if(published_picture_) {
            const bool town=title_&&title_->adaptive_town_scene();
            auto picture=render_scene(expand_adaptive_scene(*published_picture_,width,
                town?AdaptiveScene::title_town:AdaptiveScene::title));
            if(!town){
                const unsigned margin=(width-256U)/2U;
                const auto& original=*visible();
                for(unsigned y=0;y<original.height;++y)
                    std::copy_n(original.colors.begin()+y*256U,256,picture.colors.begin()+y*width+margin);
            }
            return picture;
        }
        return expand_finite_title_picture(*visible(),width);
    }
    if (picture_kind_ == PictureKind::field && published_picture_ &&
        published_field_frame_ == scene_.frames()) {
        if (auto expanded=scene_.adaptive_scene(*published_picture_,width,224,improved_smoothness)) {
            return smooth_field(render_scene(*expanded),true);
        }
        if(fractional_field)return smooth_field(*visible(),false);
    }
    if(published_picture_) {
        std::optional<AdaptiveScene> kind;
        switch(picture_kind_) {
        case PictureKind::battle: kind=AdaptiveScene::battle;break;
        case PictureKind::cinematic: kind=AdaptiveScene::battle_tier;break;
        case PictureKind::menu: kind=AdaptiveScene::menu;break;
        case PictureKind::title: kind=title_ && title_->adaptive_town_scene()?AdaptiveScene::title_town:AdaptiveScene::title;break;
        case PictureKind::opening: kind=AdaptiveScene::opening;break;
        case PictureKind::terrain_cinematic: kind=AdaptiveScene::terrain_cinematic;break;
        case PictureKind::cast_cinematic: kind=AdaptiveScene::cast_cinematic;break;
        case PictureKind::book: kind=AdaptiveScene::book;break;
        case PictureKind::end: kind=AdaptiveScene::end;break;
        default:break;
        }
        if(kind) return render_scene(expand_adaptive_scene(*published_picture_,width,*kind));
    }
    // Unsupported authored scenes retain original framing, never image stretching.
    return std::nullopt;
}
std::optional<CanonicalFrame> FieldSession::adaptive_picture(std::uint16_t width,bool improved_smoothness,unsigned world_resolution,std::uint16_t height) const {
    if(!published_picture_||width!=256||height<=224||height>262||height%2)
        return adaptive_picture(width,improved_smoothness,world_resolution);
    const bool fractional_field=fractional_field_fade(improved_smoothness);
    if(!fractional_field&&std::ranges::all_of(published_picture_->intensity,[](auto level){return level==0;}))
        return CanonicalFrame{width,height,std::vector<Rgb555>(std::size_t{width}*height),std::vector<std::uint8_t>(height)};
    if(picture_kind_==PictureKind::world&&published_world_&&world_assets_)
        return published_world_view(width,height,improved_smoothness,world_resolution,published_world_->brightness).render();
    if(picture_kind_==PictureKind::field&&published_picture_&&published_field_frame_==scene_.frames()){
        if(auto field=scene_.adaptive_tall_scene(*published_picture_,height,improved_smoothness))
            return render_scene(*field);
    }
    if(picture_kind_==PictureKind::menu&&published_picture_){
        if(auto menu=expand_adaptive_tall_menu(*published_picture_,height))return render_scene(*menu);
    }
    // No guessed vertical texture for unique set pieces, window masks,
    // battle effects or cinematics: keep the authored native picture.
    return adaptive_picture(width,improved_smoothness,world_resolution);
}
FieldSessionTick FieldSession::advance(const ContentPack& pack, Buttons buttons, std::size_t budget,
                                       bool audio_ready, Buttons second, bool music_finished,
                                       std::optional<std::uint8_t> music_position,
                                       std::string_view name_keyboard) {
    // Field events can consult their history immediately, even after a stop
    // in the same visit. Commit the complete command stream from the entry
    // snapshot so interleaved battle, world and field changes count once.
    auto songs = scene_.owned_.songs;
    auto tick = advance_tick(pack, buttons, budget, audio_ready, second, music_finished,
                             music_position, name_keyboard);
    if (tick.complete) {
        for (const auto& command : tick.audio) {
            if (const auto* song = std::get_if<GameSong>(&command))
                songs.select(song->identity);
            else if (const auto* load = std::get_if<SongLoad>(&command))
                songs.select(load->identity);
            else if (const auto* stop = std::get_if<StopPlayback>(&command);
                     stop && stop->group != PlaybackGroup::effects)
                songs.select(std::nullopt);
        }
        scene_.owned_.songs = songs;
    }
    return tick;
}
FieldSessionTick FieldSession::advance_tick(const ContentPack& pack, Buttons buttons,
                                            std::size_t budget, bool audio_ready, Buttons second,
                                            bool music_finished,
                                            std::optional<std::uint8_t> music_position,
                                            std::string_view name_keyboard) {
    FieldSessionTick tick;
    if (stopped_)
        return tick;
    try {
        if (save_menu_)
            return advance_save_menu(pack, buttons);
        if (menu_fade_) {
            scene_.advance_external_timers();
            menu_fade_ = static_cast<std::uint8_t>(menu_fade_ > (quick_menu_fade_?3U:2U) ? menu_fade_ - (quick_menu_fade_?3U:2U) : 0);
            if (scene_.owned_.world) {
                // The blurred backdrop can be captured during a world
                // reveal. Its underlying picture must never brighten.
                const auto level = quick_menu_fade_
                    ? static_cast<std::uint8_t>(unsigned{world_brightness_} * menu_fade_ / 15U)
                    : menu_fade_;
                publish_world_picture(level);
            } else {
                auto image=*scene_.visible();
                image.intensity.assign(image.height,menu_fade_);
                publish_picture(std::move(image), PictureKind::field);
            }
            advance_game_time(scene_.owned_.menu.time, scene_.owned_.menu.time_frames);
            ++ticks_;
            tick.complete = tick.input_sampled = true;
            if (!menu_fade_)
                enter_field_menu(pack, buttons);
            return tick;
        }
        if (field_menu_) {
            const auto timer = scene_.owned_.timers[0];
            scene_.advance_external_timers();
            field_menu_->event_timer(
                timer.visible_menu_battle ? std::optional{scene_.owned_.timers[0].remaining}
                                          : std::nullopt,
                timer.terminate_external && !timer.remaining);
            const auto mono = field_menu_->values().preferences.mono;
            const auto update = field_menu_->advance(buttons,quick_menu_fade_);
            if (mono != field_menu_->values().preferences.mono)
                tick.audio.push_back(MonoPlayback{field_menu_->values().preferences.mono});
            for (auto sound : update.sounds)
                tick.audio.push_back(SystemSoundEffect{sound});
            for (auto sound : update.game_sounds)
                tick.audio.push_back(GameSoundEffect{sound, 128});
            publish_picture(field_menu_->scene(), PictureKind::menu);
            ++ticks_;
            tick.complete = tick.input_sampled = true;
            if (field_menu_->page() == FieldMenuPage::save) {
                const auto& v = field_menu_->values();
                save_menu_.emplace(
                    pack, SaveMenuMode::save,
                    save_store_ ? save_store_->save_destinations() : std::array<SaveSlot, 3>{},
                    MenuWindowAppearance{v.window_skin, v.window_colors[v.window_skin]}, v.input,
                    buttons, last_slot());
            } else if (field_menu_->complete())
                return_from_field_menu(pack);
            return tick;
        }
        if (final_order_menu_) {
            const auto update = final_order_menu_->advance(buttons);
            for (auto sound : update.sounds) tick.audio.push_back(SystemSoundEffect{sound});
            publish_picture(final_order_menu_->scene(), PictureKind::menu);
            tick.complete = tick.input_sampled = true; ++ticks_;
            advance_game_time(scene_.owned_.menu.time, scene_.owned_.menu.time_frames);
            if (final_order_menu_->complete()) {
                final_order_ = final_order_menu_->selection().order();
                return_from_event_menu(pack, false);
                final_order_menu_.reset();
            }
            return tick;
        }
        if (final_transition_) {
            sample_input(scene_.owned_.input, scene_.owned_.settings, InputContext::battle,
                         buttons, second, {scene_.owned_.menu.multiplayer,
                                           scene_.owned_.menu.second_player_characters, 0});
            tick.input_sampled = true;
            tick.audio = final_transition_->advance();
            publish_picture(final_transition_->scene(), PictureKind::cinematic);
            tick.complete = true; ++ticks_;
            advance_game_time(scene_.owned_.menu.time, scene_.owned_.menu.time_frames);
            if (final_transition_->complete()) {
                final_transition_.reset();
                if (!battle_entrance_->complete()) return tick;
                battle_menus_.emplace(pack, *battle_entrance_, scene_.owned_.menu, scene_.owned_.input);
                battle_menus_->connect_combat(*battle_formation_, *battle_preparation_, scene_.owned_.state.battle_variables,
                                             true, (scene_.owned_.state.roster.recruited & (1U << 11U)) != 0);
                battle_state_->time.previous_clock = battle_menus_->clock();
            }
            return tick;
        }
        if (party_menu_) {
            const auto update = party_menu_->advance(pack, buttons);
            for (auto sound : update.sounds) tick.audio.push_back(SystemSoundEffect{sound});
            publish_picture(party_menu_->scene(), PictureKind::menu);
            tick.complete = true;
            tick.input_sampled = true;
            ++ticks_;
            advance_game_time(scene_.owned_.menu.time, scene_.owned_.menu.time_frames);
            if (party_menu_->complete()) {
                auto& state = scene_.owned_.state;
                state.roster = party_menu_->roster();
                for (unsigned id = 0; id < 16; ++id)
                    state.field.objects[id].membership = state.roster.membership[id];
                sort_field_objects(state);
                return_from_event_menu(pack, false);
                party_menu_.reset();
            }
            return tick;
        }
        if (colosseum_menu_) {
            scene_.advance_external_timers();
            const auto update = colosseum_menu_->advance(buttons);
            for (auto sound : update.sounds) tick.audio.push_back(SystemSoundEffect{sound});
            publish_picture(colosseum_menu_->scene(), PictureKind::menu);
            tick.complete = tick.input_sampled = true;
            ++ticks_;
            advance_game_time(scene_.owned_.menu.time, scene_.owned_.menu.time_frames);
            if (colosseum_menu_->complete()) {
                scene_.owned_.colosseum = colosseum_menu_->selection();
                scene_.owned_.state.flags.story[0x1ee] = scene_.owned_.colosseum.has_value();
                return_from_event_menu(pack, false);
                colosseum_menu_.reset();
            }
            return tick;
        }
        if (shop_menu_) {
            scene_.advance_external_timers();
            const auto update = shop_menu_->advance(buttons);
            for (auto sound : update.sounds)
                tick.audio.push_back(SystemSoundEffect{sound});
            for (auto sound : update.game_sounds)
                tick.audio.push_back(GameSoundEffect{sound, 128});
            publish_picture(shop_menu_->scene(), PictureKind::menu);
            tick.complete = tick.input_sampled = true;
            ++ticks_;
            advance_game_time(scene_.owned_.menu.time, scene_.owned_.menu.time_frames);
            if (shop_menu_->complete()) {
                scene_.owned_.state.inventory = shop_menu_->values().inventory;
                return_from_event_menu(pack, true);
                shop_menu_.reset();
            }
            return tick;
        }
        if (name_menu_) {
            scene_.advance_external_timers();
            sample_input(name_input_, scene_.owned_.settings, InputContext::menu, buttons, 0);
            for (auto sound : name_menu_->advance(*name_assets_, name_input_.pressed, name_input_.repeating, name_keyboard))
                tick.audio.push_back(SystemSoundEffect{sound});
            MenuWindowAppearance appearance{scene_.owned_.window_skin, {}};
            if (scene_.owned_.window_colors) appearance.colors = (*scene_.owned_.window_colors)[appearance.skin];
            publish_picture(name_menu_->scene(*name_assets_, appearance, scene_.owned_.font_color), PictureKind::menu);
            tick.complete = tick.input_sampled = true;
            ++ticks_;
            advance_game_time(scene_.owned_.menu.time, scene_.owned_.menu.time_frames);
            if (name_menu_->phase() == NameMenuPhase::complete) return_from_name_menu(pack);
            return tick;
        }
        if (title_) {
            const auto result = title_->advance(held(buttons, Button::a), audio_ready);
            if (result.image_changed && title_->visible())
                publish_picture(*title_->visible(), PictureKind::title);
            // Event effects/fades preceding the cutscene in the suspended
            // field visit must reach audio before its initial song command.
            if (result.interval)
                append_field_audio(tick.audio);
            tick.audio.insert(tick.audio.end(), result.audio.begin(), result.audio.end());
            tick.input_sampled = result.input_sampled;
            tick.complete = result.interval;
            if (result.interval)
                ++ticks_;
            if (title_->complete()) {
                last_title_skipped_ = title_->skipped();
                scene_.complete_cutscene(cutscene_request_, EventCutscene::title,
                                         *last_title_skipped_);
                title_.reset();
            }
            return tick;
        }
        if (credits_) {
            const auto result = credits_->advance(held(buttons, Button::a), audio_ready);
            if (result.image_changed && credits_->visible())
                publish_picture(*credits_->visible(), PictureKind::opening);
            if (result.interval)
                append_field_audio(tick.audio);
            tick.audio.insert(tick.audio.end(), result.audio.begin(), result.audio.end());
            tick.input_sampled = result.input_sampled;
            tick.complete = result.interval;
            if (result.interval)
                ++ticks_;
            if (credits_->complete()) {
                last_credits_skipped_ = credits_->skipped();
                scene_.complete_cutscene(cutscene_request_, EventCutscene::opening_credits,
                                         *last_credits_skipped_);
                credits_.reset();
            }
            return tick;
        }
        if (continent_rise_) {
            append_field_audio(tick.audio);
            if (continent_rise_->advance()) {
                publish_picture(continent_rise_->scene(), PictureKind::terrain_cinematic);
                ++ticks_;
                advance_game_time(scene_.owned_.menu.time, scene_.owned_.menu.time_frames);
                tick.complete = true;
            }
            if (continent_rise_->complete()) {
                publish_picture(continent_rise_->scene(), PictureKind::terrain_cinematic);
                scene_.complete_cutscene(cutscene_request_, EventCutscene::floating_continent, false);
                continent_rise_.reset();
            }
            return tick;
        }
        if (world_ruin_) {
            append_field_audio(tick.audio);
            if (world_ruin_->advance()) {
                publish_picture(world_ruin_->scene(), PictureKind::terrain_cinematic);
                ++ticks_;
                advance_game_time(scene_.owned_.menu.time, scene_.owned_.menu.time_frames);
                tick.complete = true;
            }
            if (world_ruin_->complete()) {
                publish_picture(world_ruin_->scene(), PictureKind::terrain_cinematic);
                scene_.complete_cutscene(cutscene_request_, EventCutscene::world_ruin, false);
                world_ruin_.reset();
            }
            return tick;
        }
        if (the_end_) {
            append_field_audio(tick.audio);
            const auto sounds = the_end_->advance(music_position, music_finished);
            tick.audio.insert(tick.audio.end(), sounds.begin(), sounds.end());
            publish_picture(the_end_->scene(), PictureKind::end);
            // Only the optional Advance route can leave the terminal display.
            // End music must have completed. Never commit without slot input.
            if (pending_clear_ && save_store_ && the_end_->phase() == TheEndPhase::silence) {
                const auto& game = *pending_clear_;
                save_menu_.emplace(pack, SaveMenuMode::save, save_store_->save_destinations(),
                                   MenuWindowAppearance{game.skin, game.colors[game.skin]},
                                   game.input, buttons, last_slot());
                save_menu_->offer_clear_save();
            }
            ++ticks_;
            tick.complete = true;
            // BB jumps permanently into TheEnd; there is no field continuation
            // or game-time interrupt in this owner. Host close/reset still work.
            return tick;
        }
        if (ending_airship_) {
            append_field_audio(tick.audio);
            if (ending_airship_->advance()) {
                publish_picture(ending_airship_->scene(), PictureKind::terrain_cinematic);
                ++ticks_;
                tick.complete = true;
            }
            if (ending_airship_->complete()) {
                scene_.complete_cutscene(cutscene_request_, EventCutscene::ending_airship, false);
                ending_airship_.reset();
            }
            return tick;
        }
        if (ending_flight_) {
            append_field_audio(tick.audio);
            if (ending_flight_->advance()) {
                scene_.advance_external_timers();
                publish_picture(ending_flight_->scene(), PictureKind::terrain_cinematic);
                ++ticks_;
                advance_game_time(scene_.owned_.menu.time, scene_.owned_.menu.time_frames);
                tick.complete = true;
            }
            if (ending_flight_->complete()) {
                scene_.complete_cutscene(cutscene_request_, EventCutscene::ending, false);
                ending_flight_.reset();
            }
            return tick;
        }
        if (ending_characters_) {
            append_field_audio(tick.audio);
            if (ending_characters_->advance()) {
                scene_.advance_external_timers();
                publish_picture(ending_characters_->scene(), PictureKind::cast_cinematic);
                ++ticks_;
                advance_game_time(scene_.owned_.menu.time, scene_.owned_.menu.time_frames);
                tick.complete = true;
            }
            if (ending_characters_->complete()) {
                scene_.complete_cutscene(cutscene_request_, EventCutscene::ending, false);
                ending_characters_.reset();
            }
            return tick;
        }
        if (ending_book_) {
            append_field_audio(tick.audio);
            if (ending_book_->advance()) {
                // MenuNMI keeps the shared menu/battle timer policy running
                // while BA owns display. Ordinary field actors stay suspended.
                scene_.advance_external_timers();
                publish_picture(ending_book_->scene(), PictureKind::book);
                ++ticks_;
                advance_game_time(scene_.owned_.menu.time, scene_.owned_.menu.time_frames);
                tick.complete = true;
            }
            if (ending_book_->complete()) {
                scene_.complete_cutscene(cutscene_request_, EventCutscene::ending, false);
                ending_book_.reset();
            }
            return tick;
        }
        if (battle_menus_) {
            // Decide before any external timer/ATB/play-time mutation. The
            // preview consumes the same preceding input sample below.
            const bool leaving = battle_menus_->return_ready();
            const bool active = leaving || !battle_menus_->pause_decision(audio_ready).skip_active_updates;
            if (active) {
                if (scene_.owned_.timers[0].visible_menu_battle)
                    battle_timer_display_.advance(scene_.owned_.timers[0].remaining);
                battle_state_->event_timer_expired = scene_.advance_external_timers();
            }
            const auto timer = scene_.owned_.timers[0].visible_menu_battle
                                   ? std::optional{battle_timer_display_.frames} : std::nullopt;
            if (leaving)
                battle_menus_->advance_termination(timer);
            else
                tick.audio = battle_menus_->advance(*battle_state_, *battle_party_, buttons, second,
                                                     audio_ready, timer);
            if (active && !leaving) {
                if (battle_menus_->battle_change()) change_battle(pack);
                if (battle_menus_->scripted_event_active()) battle_state_->time.previous_clock = battle_menus_->clock();
                else if (!battle_menus_->ending()) service_battle_time(
                    *battle_state_,
                    {battle_menus_->clock(), battle_menus_->menus().wait_for_menu(),
                     battle_menus_->escape_held() && !battle_state_->menus_disabled},
                    battle_submission_data_);
            }
            publish_picture(battle_menus_->visible(), PictureKind::battle);
            tick.complete = tick.input_sampled = true;
            ++ticks_;
            if (active) advance_game_time(scene_.owned_.menu.time, scene_.owned_.menu.time_frames);
            if (!active) return tick;
            // A completed outcome only waits for the display. Never resubmit
            // commands, award items again or resume ATB while fading out.
            if (battle_menus_->return_ready()) {
                if (!leaving) {
                    // Start once, even when the last battle picture is already black.
                    // EE/1E00 reselects world music immediately, unlike a field reload.
                    const bool reload_field = !scene_.owned_.world && !mine_cart_;
                    if (const auto fade = battle_menus_->return_music_fade(reload_field))
                        tick.audio.push_back(*fade);
                }
                if (std::ranges::all_of(published_picture_->intensity, [](auto level) { return !level; }))
                    return_from_battle(pack);
                return tick;
            }
            notice_ = battle_menus_->menus().notice();
            if (single_action_study_ && battle_menus_->action_complete()) {
                stopped_ = true;
                notice_ = battle_menus_->animation_notice();
            }
            if (battle_menus_->victory_ready() && next_final_battle(battle_formation_->selection.formation)) {
                advance_final_tier(pack);
                return tick;
            }
            if (battle_menus_->victory_ready() && !rewards_applied_) {
                const auto preparation = load_battle_preparation_data(pack, battle_state_->combat_source());
                auto rewards = battle_state_->colosseum
                    ? award_colosseum_victory(*battle_state_, *battle_party_, scene_.owned_.state.roster,
                                               scene_.owned_.state.inventory, scene_.owned_.colosseum->prize)
                    : award_battle_victory(*battle_state_, *battle_party_, *battle_preparation_,
                    preparation.monsters, scene_.assets_.party, preparation.random,
                    scene_.owned_.state.roster, scene_.owned_.state.inventory,
                    battle_entry_->request.on_veldt, load_battle_reward_data(pack),
                    battle_formation_->selection,
                    (scene_.owned_.state.battle_variables[8] & 8U) != 0,
                    battle_menus_->cursed_shield_battles(),
                    scene_.owned_.advance ? &*scene_.owned_.advance : nullptr);
                battle_state_->menus_disabled = true;
                battle_menus_->begin_victory(std::move(rewards));
                rewards_applied_ = true;
            }
            return tick;
        }
        if (battle_entrance_) {
            battle_entrance_->update_gauges(*battle_party_, *battle_state_);
            const auto result = battle_entrance_->advance(audio_ready, budget);
            if (result.battle_time_requested)
                service_battle_time(*battle_state_, {wrap8(battle_entrance_->actors().clock)},
                                    battle_submission_data_);
            if (result.image_changed && battle_entrance_->visible())
                publish_picture(*battle_entrance_->visible(), PictureKind::battle);
            tick.audio = result.audio;
            tick.complete = result.interval;
            if (result.interval) {
                sample_input(scene_.owned_.input, scene_.owned_.settings, InputContext::battle,
                             buttons, second, {scene_.owned_.menu.multiplayer,
                                               scene_.owned_.menu.second_player_characters, 0});
                tick.input_sampled = true;
                scene_.advance_external_timers();
                ++ticks_;
            }
            if (result.scene_updated)
                advance_game_time(scene_.owned_.menu.time, scene_.owned_.menu.time_frames);
            if (battle_entrance_->complete()) {
                battle_menus_.emplace(pack, *battle_entrance_, scene_.owned_.menu,
                                      scene_.owned_.input, battle_state_->combat_source());
                const bool scrolling = battle_state_->entry.final_scrolling;
                if (!single_action_study_)
                    battle_menus_->connect_combat(*battle_formation_, *battle_preparation_,
                                                   scene_.owned_.state.battle_variables,
                                                   scrolling || battle_entry_->request.continue_music,
                                                   (scene_.owned_.state.roster.recruited & (1U << 11U)) != 0);
                if (scrolling) battle_state_->time.previous_clock = battle_menus_->clock();
            }
            return tick;
        }
        if (mine_cart_) return advance_mine_cart(pack);
        if (scene_.owned_.world) return advance_world(pack, buttons);
        if (loading_) {
            if (scene_.transition().pending->dispatch_world) {
                enter_world(pack, *scene_.transition().pending);
                loading_ = pending_tick_ = false;
                ++maps_loaded_;
                return advance_world(pack, buttons);
            }
            // Construct first: a rejected destination retains the pending old
            // scene and the last visible image for an actionable diagnostic.
            auto destination = scene_.load_destination(pack);
            scene_ = std::move(destination);
            observed_frames_ = 0;
            loading_ = false;
            ++maps_loaded_;
            return tick;
        }
        if (battle_transition_) {
            auto next = *battle_transition_;
            const auto size = next.advance();
            scene_.publish_battle_transition(buttons, size, !next.complete());
            battle_transition_ = next;
            observed_frames_ = scene_.frames();
            publish_picture(*scene_.visible(), PictureKind::field);
            ++ticks_;
            tick.complete = tick.input_sampled = true;
            if (next.complete())
                enter_battle(pack);
            else
                preparing_battle_.prepare_next(pack);
            return tick;
        }
        if (!pending_tick_ && !scene_.state().startup) {
            sampled_ = buttons;
            sampled_second_ = second;
            pending_tick_ = true;
            tick.input_sampled = true;
        }
        boundary_ =
            scene_.advance(sampled_, sampled_second_, budget, audio_ready, music_finished,
                           music_position).boundary;
        if (boundary_ == FieldLoopBoundary::budget || boundary_ == FieldLoopBoundary::startup_visit)
            return tick;
        if (boundary_ == FieldLoopBoundary::map_load) {
            loading_ = true;
            if (scene_.frames() == observed_frames_)
                pending_tick_ = false;
        } else if (boundary_ != FieldLoopBoundary::frame &&
                   boundary_ != FieldLoopBoundary::audio_wait) {
            stopped_ = true;
            switch (boundary_) {
            case FieldLoopBoundary::encounter:
                notice_ = "Encounter handling is not implemented yet";
                break;
            case FieldLoopBoundary::battle:
                battle_transition_.emplace(scene_.state().battle->mosaic);
                stopped_ = false;
                break;
            case FieldLoopBoundary::party_switch:
                switch_field_party(scene_.owned_);
                scene_.phase_ = FieldLoop::Phase::frame_begin;
                stopped_ = false;
                notice_.clear();
                break;
            case FieldLoopBoundary::menu:
                menu_fade_ = FF6_ROM_VALUE_FIELD_TRANSITION_BRIGHTNESS_0 >> 4;
                stopped_ = false;
                append_field_audio(tick.audio);
                notice_.clear();
                break;
            case FieldLoopBoundary::event_request:
                if (const auto* cutscene = std::get_if<EventRunCutscene>(
                        &scene_.state().events.pending_request()->operation);
                    cutscene && cutscene->scene == EventCutscene::title) {
                    // The field's cold profile retains a zero cutscene RNG seed.
                    // The unused field outline routine is its only other writer.
                    title_.emplace(pack, 0);
                    cutscene_request_ = scene_.state().events.pending_request()->identity;
                    stopped_ = false;
                } else if (cutscene && cutscene->scene == EventCutscene::opening_credits) {
                    credits_.emplace(load_opening_assets(pack), 0);
                    cutscene_request_ = scene_.state().events.pending_request()->identity;
                    stopped_ = false;
                } else if (cutscene && cutscene->scene == EventCutscene::floating_continent) {
                    continent_rise_.emplace(load_floating_continent_assets(pack));
                    cutscene_request_ = scene_.state().events.pending_request()->identity;
                    append_field_audio(tick.audio);
                    stopped_ = false;
                } else if (cutscene && cutscene->scene == EventCutscene::world_ruin) {
                    world_ruin_.emplace(load_world_ruin_assets(pack));
                    cutscene_request_ = scene_.state().events.pending_request()->identity;
                    append_field_audio(tick.audio);
                    stopped_ = false;
                } else if (cutscene && cutscene->scene == EventCutscene::ending_airship) {
                    ending_airship_.emplace(load_ending_airship_assets(pack));
                    cutscene_request_ = scene_.state().events.pending_request()->identity;
                    append_field_audio(tick.audio);
                    stopped_ = false;
                } else if (cutscene && cutscene->scene == EventCutscene::the_end) {
                    the_end_.emplace(load_the_end_assets(pack));
                    cutscene_request_ = scene_.state().events.pending_request()->identity;
                    append_field_audio(tick.audio);
                    stopped_ = false;
                } else if (cutscene && cutscene->scene == EventCutscene::ending) {
                    if (is_ending_book_segment(cutscene->segment))
                        ending_book_.emplace(load_ending_book_assets(pack), ending_book_segment(cutscene->segment));
                    else if (is_ending_flight_segment(cutscene->segment))
                        ending_flight_.emplace(load_ending_flight_assets(pack,
                            ending_flight_segment(cutscene->segment)));
                    else if (is_ending_character_segment(cutscene->segment))
                        ending_characters_.emplace(load_ending_character_assets(pack,
                            ending_character_segment(cutscene->segment), scene_.owned_.state.roster));
                    else
                        throw std::invalid_argument("Unimplemented ending cinematic segment " +
                                                    std::to_string(cutscene->segment));
                    cutscene_request_ = scene_.state().events.pending_request()->identity;
                    append_field_audio(tick.audio);
                    stopped_ = false;
                } else if (cutscene && cutscene->scene == EventCutscene::mine_cart) {
                    mine_cart_.emplace(load_mine_cart_assets(pack));
                    cutscene_request_ = scene_.state().events.pending_request()->identity;
                    append_field_audio(tick.audio);
                    tick.audio.push_back(GameSong{mine_cart_->song(), 255, false});
                    stopped_ = false;
                } else if (std::holds_alternative<EventFinalOrder>(scene_.state().events.pending_request()->operation)) {
                    save_field_membership(scene_.owned_.state);
                    FieldMenuValues values;
                    values.roster = scene_.owned_.state.roster;
                    values.input = scene_.owned_.settings;
                    values.window_colors = scene_.owned_.window_colors.value_or(scene_.assets_.dialogue.colors);
                    values.window_skin = scene_.owned_.window_skin;
                    values.font_color = scene_.owned_.font_color;
                    final_order_menu_.emplace(pack, std::move(values), buttons);
                    append_field_audio(tick.audio);
                    stopped_ = false; notice_.clear();
                } else if (const auto* selection = std::get_if<EventPartyMenu>(
                               &scene_.state().events.pending_request()->operation)) {
                    save_field_membership(scene_.owned_.state);
                    FieldMenuValues values;
                    values.roster = scene_.owned_.state.roster;
                    values.initialized_characters = scene_.owned_.state.flags.initialized_characters();
                    values.inventory = scene_.owned_.state.inventory;
                    values.preferences = scene_.owned_.menu;
                    values.advance = scene_.owned_.advance;
                    values.input = scene_.owned_.settings;
                    values.window_colors =
                        scene_.owned_.window_colors.value_or(scene_.assets_.dialogue.colors);
                    values.window_skin = scene_.owned_.window_skin;
                    values.font_color = scene_.owned_.font_color;
                    party_menu_.emplace(pack, std::move(values), selection->parties,
                                        selection->clear, selection->forced, buttons);
                    append_field_audio(tick.audio);
                    stopped_ = false;
                    notice_.clear();
                } else if (std::holds_alternative<EventColosseumMenu>(scene_.state().events.pending_request()->operation)) {
                    save_field_membership(scene_.owned_.state);
                    FieldMenuValues values;
                    values.roster = scene_.owned_.state.roster;
                    values.initialized_characters = scene_.owned_.state.flags.initialized_characters();
                    values.inventory = scene_.owned_.state.inventory;
                    values.input = scene_.owned_.settings;
                    values.window_colors = scene_.owned_.window_colors.value_or(scene_.assets_.dialogue.colors);
                    values.window_skin = scene_.owned_.window_skin;
                    values.font_color = scene_.owned_.font_color;
                    values.advance = scene_.owned_.advance;
                    colosseum_menu_.emplace(pack, std::move(values), scene_.owned_.state.flags.story[0x1ef], buttons);
                    append_field_audio(tick.audio);
                    stopped_ = false;
                    notice_.clear();
                } else if (const auto* shop = std::get_if<EventShop>(
                               &scene_.state().events.pending_request()->operation)) {
                    save_field_membership(scene_.owned_.state);
                    FieldMenuValues values;
                    values.roster = scene_.owned_.state.roster;
                    values.initialized_characters = scene_.owned_.state.flags.initialized_characters();
                    values.inventory = scene_.owned_.state.inventory;
                    values.input = scene_.owned_.settings;
                    values.window_colors =
                        scene_.owned_.window_colors.value_or(scene_.assets_.dialogue.colors);
                    values.window_skin = scene_.owned_.window_skin;
                    values.font_color = scene_.owned_.font_color;
                    const auto leader = *scene_.owned_.state.field.update_order[0];
                    shop_menu_.emplace(pack, shop->identity,
                                       scene_.owned_.state.field.objects[leader].graphics,
                                       std::move(values), buttons);
                    append_field_audio(tick.audio);
                    stopped_ = false;
                    notice_.clear();
                } else if (const auto* naming = std::get_if<EventNameMenu>(
                               &scene_.state().events.pending_request()->operation)) {
                    named_character_ = resolve_field_object_reference(scene_.owned_.state, naming->character);
                    if (named_character_ >= scene_.owned_.state.roster.characters.size())
                        throw std::invalid_argument("Naming requires a persistent character");
                    const auto& character = scene_.owned_.state.roster.characters[named_character_];
                    name_assets_ = load_name_menu(pack);
                    name_menu_.emplace(character.name, character.graphics);
                    name_input_ = {};
                    name_input_.previous = buttons;
                    append_field_audio(tick.audio);
                    stopped_ = false;
                    notice_.clear();
                } else if (std::holds_alternative<EventRestartGame>(
                               scene_.state().events.pending_request()->operation)) {
                    return restart_after_game_over(pack);
                } else if (std::holds_alternative<EventLoadMenu>(
                               scene_.state().events.pending_request()->operation)) {
                    const auto slots =
                        save_store_ ? save_store_->read() : std::array<SaveSlot, 3>{};
                    auto sources = save_store_ ? save_store_->import_sources()
                                               : std::array<SaveSlot, 3>{};
                    if (has_advance_feature(pack, AdvanceFeature::bestiary) ||
                        has_advance_feature(pack, AdvanceFeature::music_player) ||
                        std::ranges::any_of(sources, [](const auto& s) { return s.game.has_value(); }) ||
                        std::ranges::any_of(slots, [](const auto& slot) { return !slot.empty(); })) {
                        save_menu_.emplace(pack, SaveMenuMode::load, slots, MenuWindowAppearance{},
                                           InputSettings{}, buttons,
                                           save_store_ ? save_store_->last_saved_slot() : std::nullopt);
                        save_menu_->offer_import(std::move(sources));
                        stopped_ = false;
                        notice_.clear();
                    } else if (scene_.complete_load_without_save(storage_)) {
                        ++new_game_entries_;
                        stopped_ = false;
                    } else
                        notice_ = "Saved-game selection is not implemented yet";
                } else
                    notice_ = "This event operation is not implemented yet";
                break;
            default:
                throw std::logic_error("Unexpected field session boundary");
            }
        }
        if (scene_.frames() != observed_frames_ || boundary_ == FieldLoopBoundary::audio_wait) {
            if (scene_.frames() != observed_frames_) {
                if (scene_.frames() != observed_frames_ + 1 || !scene_.visible())
                    throw std::logic_error("Field session skipped a visible publication");
                publish_picture(*scene_.visible(), PictureKind::field);
            } else if (scene_.state().startup) {
                // LoadMap's startup has a blank display and no field interrupt
                // work. Continue audio without fabricating a gameplay visit.
                RasterScene blank;
                blank.intensity.resize(blank.height);
                publish_picture(blank);
            }
            append_field_audio(tick.audio);
            observed_frames_ = scene_.frames();
            ++ticks_;
            pending_tick_ = false;
            tick.complete = true;
        }
        if (battle_transition_) {
            // Drain the preceding event intentions before the transition effect.
            // This branch runs once at handoff, never on a budget continuation.
            append_field_audio(tick.audio);
            if (scene_.state().battle->sound)
                tick.audio.push_back(GameSoundEffect{FF6_ROM_VALUE_AUDIO_LOADING_CHOICES_10, 128});
            if (battle_transition_->complete())
                enter_battle(pack);
        }
    } catch (const std::exception& error) {
        stopped_ = true;
        notice_ = error.what();
    }
    return tick;
}
SavedGame FieldSession::menu_save_snapshot() const {
    auto seed = scene_.state();
    const auto& v = field_menu_->values();
    seed.state.roster = v.roster;
    seed.state.inventory = v.inventory;
    seed.menu = v.preferences;
    seed.advance = v.advance;
    seed.settings = v.input;
    seed.window_colors = v.window_colors;
    seed.window_skin = v.window_skin;
    seed.font_color = v.font_color;
    return capture_saved_game(seed);
}
FieldSessionTick FieldSession::advance_save_menu(const ContentPack& pack, Buttons buttons) {
    FieldSessionTick tick;
    if (!save_menu_->clearing()) scene_.advance_external_timers();
    if (field_menu_)
        field_menu_->advance(0,quick_menu_fade_);
    const SaveStore* store = nullptr;
    if (save_store_)
        store = &*save_store_;
    for (auto sound : save_menu_->advance(buttons, store))
        tick.audio.push_back(SystemSoundEffect{sound});
    if (const auto preview = save_menu_->take_preview()) {
        tick.audio.push_back(StopPlayback{PlaybackGroup::music});
        if (preview->song) {
            tick.audio.push_back(GameSong{preview->song, 255, false, false, preview->movement});
            if (preview->cue) tick.audio.push_back(MusicCue{});
        } else if (save_menu_->phase() == SaveMenuPhase::extra && scene_.state().map_song) {
            tick.audio.push_back(GameSong{scene_.state().map_song, 255});
        }
    }
    if (save_menu_->phase() == SaveMenuPhase::request) {
        try {
            if (save_menu_->mode() == SaveMenuMode::save) {
                if (!save_store_)
                    throw std::runtime_error("No save folder has been configured");
                auto game = save_menu_->clearing()
                    ? make_advance_clear_save(pack, *pending_clear_) : menu_save_snapshot();
                if (save_menu_->clearing()) {
                    // The battle snapshot protects rewards from the ending's
                    // temporary roster. The clock kept running through credits.
                    game.menu.time = scene_.state().menu.time;
                    game.menu.time_frames = scene_.state().menu.time_frames;
                }
                // SaveGame and CopyGameDataToSRAM (C3/25DF and C3/151D).
                // Stamp the outgoing copy so a failed write cannot count twice.
                game.menu.save_count = wrap16(unsigned{game.menu.save_count} + 1);
                game.menu.saved_time = game.menu.time;
                const auto slot = save_menu_->choice()->slot;
                save_store_->write(slot, game, &save_menu_->selected_slot());
                restart_.emplace(slot, game);
                if (save_menu_->clearing()) {
                    save_menu_->finish_request();
                } else {
                    field_menu_->record_save(game.menu);
                    save_menu_->saved(std::move(game));
                }
                tick.audio.push_back(SystemSoundEffect{FF6_ROM_VALUE_MENU_SAVE_SUCCESS_SOUND_0});
            } else if (const auto destination = save_menu_->choice()->import_to) {
                if (!save_store_)
                    throw std::runtime_error("No save folder has been configured");
                save_store_->import_vanilla(save_menu_->choice()->slot, *destination,
                                            &save_menu_->selected_game());
                save_menu_->imported(save_store_->read());
                tick.audio.push_back(SystemSoundEffect{FF6_ROM_VALUE_MENU_SAVE_SUCCESS_SOUND_0});
            } else if (!save_menu_->choice()->new_game) {
                const auto& game = save_menu_->selected_game();
                loaded_scene_.reset(new FieldLoop(restore_saved_game(pack, game)));
                restart_.emplace(save_menu_->choice()->slot, game);
            }
            if (save_menu_->mode() == SaveMenuMode::load &&
                save_menu_->phase() == SaveMenuPhase::request)
                save_menu_->finish_request();
        } catch (const SaveBusy&) {
            save_menu_->writer_busy();
            tick.audio.push_back(SystemSoundEffect{FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_BOUND_0});
        } catch (const std::exception& error) {
            if (save_store_ && save_menu_->mode() == SaveMenuMode::save)
                save_menu_->save_failed(save_store_->save_destinations(), error.what());
            else if (store)
                save_menu_->load_failed(*store, error.what());
            else
                save_menu_->finish_request(error.what());
            tick.audio.push_back(SystemSoundEffect{FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_BOUND_0});
        }
    }
    notice_ = save_menu_->notice();
    publish_picture(save_menu_->scene(), PictureKind::menu);
    ++ticks_;
    tick.complete = tick.input_sampled = true;
    if (save_menu_->phase() == SaveMenuPhase::complete) {
        if (save_menu_->clearing())
            pending_clear_.reset();
        else if (save_menu_->mode() == SaveMenuMode::save)
            field_menu_->finish_save();
        else if (save_menu_->choice()->new_game) {
            restart_.reset();
            OriginalSram empty;
            if (!scene_.complete_load_without_save(empty))
                throw std::logic_error("New game failed");
            ++new_game_entries_;
        } else {
            scene_ = *loaded_scene_;
            world_assets_.reset();
            world_exit_.reset();
            world_script_.reset();
            world_battle_zoom_ = 0;
            loaded_scene_.reset();
            observed_frames_ = 0;
            pending_tick_ = loading_ = false;
            boundary_ = FieldLoopBoundary::frame;
            // Loading a slot starts its field music rather than retaining the
            // title/credits song or the previous session's mono setting.
            tick.audio.push_back(MonoPlayback{scene_.state().menu.mono});
            tick.audio.push_back(GameSong{scene_.state().map_song, 255});
            ++maps_loaded_;
        }
        save_menu_.reset();
        notice_.clear();
        stopped_ = false;
    }
    return tick;
}
FieldSessionTick FieldSession::restart_after_game_over(const ContentPack& pack) {
    // C0/RestartGame retains experience against the last successful save/load.
    // A different file at that path must never receive this session's EXP.
    // Rebuild from the checkpoint each time, including on consecutive defeats.
    if (restart_) {
        auto restored = retain_game_over_progress(restart_->game, scene_.owned_.state.roster,
                                                  scene_.assets_.party);
        scene_ = restore_saved_game(pack, restored);
    } else {
        scene_ = std::move(make_initial_field_session(pack).scene_);
        storage_ = {};
    }
    world_assets_.reset();
    world_exit_.reset();
    world_script_.reset();
    world_battle_zoom_ = 0;
    observed_frames_ = 0;
    pending_tick_ = loading_ = stopped_ = false;
    boundary_ = FieldLoopBoundary::frame;
    notice_.clear();
    ++game_over_restarts_;
    ++maps_loaded_;
    ++ticks_;
    FieldSessionTick tick;
    tick.complete = tick.input_sampled = true;
    tick.audio.push_back(MonoPlayback{scene_.state().menu.mono});
    tick.audio.push_back(GameSong{scene_.state().map_song, 255});
    return tick;
}
void FieldSession::enter_field_menu(const ContentPack& pack, Buttons buttons) {
    auto& retained = scene_.owned_;
    save_field_membership(retained.state);
    FieldMenuValues values;
    values.roster = retained.state.roster;
    values.morph_available = (retained.state.battle_variables[8] & 4U) != 0;
    values.on_veldt = retained.world && retained.state.flags.story[0x1bb];
    values.initialized_characters = retained.state.flags.initialized_characters();
    values.inventory = retained.state.inventory;
    values.preferences = retained.menu;
    values.advance = retained.advance;
    values.input = retained.settings;
    values.window_colors = retained.window_colors.value_or(scene_.assets_.dialogue.colors);
    values.window_skin = retained.window_skin;
    values.font_color = retained.font_color;
    values.steps = retained.player.effects.steps;
    for (unsigned i = 0; i < values.rare_items.size(); ++i)
        values.rare_items[i] = retained.state.flags.story[0x1d0 + i];
    // WorldMain replaces $0201 with $80: rest/save are allowed, Warp is not.
    // The dormant field map's permissions must not leak into the world menu.
    values.permissions = {retained.world.has_value() || retained.state.flags.story[0x1bf],
                          !retained.world && (scene_.assets_.menu_permissions & 2U) != 0};
    field_menu_.emplace(pack, std::move(values), buttons);
}
void FieldSession::resume_field(PreparedFieldMapEntry&& entry, bool retain_framing) {
    // OpenMenu and ExecBattle reload the saved scroll via LoadMap (C0/BF08).
    // Carry only the width-independent framing. The new field still owns
    // the camera, actors, room checks and any scripted relocation.
    FieldLoop next(std::move(entry.assets), std::move(entry.seed));
    if (retain_framing && scene_.frames() &&
        next.state().state.field.current_map == scene_.state().state.field.current_map) {
        const auto origin = scene_.published_field_origin();
        next.published_room_focus_ = scene_.published_room_focus_;
        next.published_room_focus_.resume_at = FieldOrigin{origin.x - 8, origin.y + 1};
    }
    scene_ = std::move(next);
    observed_frames_ = 0;
    pending_tick_ = loading_ = false;
    boundary_ = FieldLoopBoundary::frame;
    notice_.clear();
}
void FieldSession::return_from_field_menu(const ContentPack& pack) {
    menu_normal_return_=!field_menu_->item_handoff().has_value();
    auto retained = scene_.owned_;
    const auto& values = field_menu_->values();
    retained.state.roster = values.roster;
    retained.state.inventory = values.inventory;
    retained.menu = values.preferences;
    retained.advance = values.advance;
    retained.settings = values.input;
    retained.window_colors = values.window_colors;
    retained.window_skin = values.window_skin;
    retained.font_color = values.font_color;
    for (unsigned i = 0; i < 16; ++i)
        retained.state.field.objects[i].membership = retained.state.roster.membership[i];
    if (retained.world) {
        const auto handoff = field_menu_->item_handoff();
        if (handoff && *handoff != FieldItemResult::tent)
            throw std::logic_error("World menu returned a prohibited item handoff");
        if (handoff) {
            // WorldMain's Tent menu return selects WorldTent_ext. Its authored
            // world commands enter the ordinary field rest map, whose tile
            // event owns healing, tent poses, song wait/resume and parent return.
            const auto world_tent_event =
                read24(pack.get("ptr_table_eeb260_world_and_vehicle_events"), 12);
            begin_world_event(pack, retained.events, world_tent_event);
        }
        // A quick blurred menu is a visual pause, not a new world. Carry
        // the displayed texture AND color-cycle phase through the native
        // reload, which must continue resetting its own gameplay/song clock.
        const auto water_resume = quick_menu_fade_&&!handoff&&retained.world->map<2
            ? static_cast<std::uint16_t>((std::uint64_t{retained.world->clock}+world_water_phase_offset_)%768U)
            : std::uint16_t{0};
        scene_.owned_ = std::move(retained);
        refresh_field_equipment(scene_.owned_.state, scene_.assets_.party, scene_.assets_.equipment);
        select_field_party_leader(scene_.owned_.state);
        field_menu_.reset();
        reload_world(pack);
        world_water_phase_offset_=water_resume;
        return;
    }
    const auto leader = retained.state.field.update_order[0];
    if (!leader)
        throw std::logic_error("Menu return has no field leader");
    FieldMapLoadPlan plan;
    plan.map = retained.state.field.current_map;
    plan.arrival = FieldMapArrival{
        {retained.actions.player_tile_position[0], retained.actions.player_tile_position[1]},
        static_cast<FieldFacing>(retained.state.field.objects[*leader].facing),
        false,
        true};
    plan.characters = save_field_character_locations(retained.state.field);
    plan.parent = retained.state.field.parent_map;
    plan.run_startup = plan.keep_dimensions = plan.fade_in = true;
    plan.saved_level = retained.actions.player_terrain.level;
    const auto scroll = retained.actions.scroll;
    retained.transition.pending = plan;
    retained.transition.fade = {};
    auto assets = load_field_map_entry_assets(pack, plan.map, scene_.display_.map());
    std::copy_n(scene_.assets_.objects.special_tiles.begin(), 32,
                assets.scene.objects.special_tiles.begin());
    auto entry = prepare_field_map_entry(std::move(assets), std::move(retained), true);
    entry.seed.actions.scroll = scroll;
    if (const auto handoff = field_menu_->item_handoff()) {
        // Named entries in the extracted event-language ABI. The original
        // script owns recovery, tent poses, song suspension and map travel.
        if (*handoff != FieldItemResult::tent && *handoff != FieldItemResult::warp)
            throw std::logic_error("Unexpected field item continuation");
        entry.seed.events.begin_object_event(*handoff == FieldItemResult::tent ? 0x34 : 0x39);
        auto& actor = entry.seed.state.field.objects[*leader];
        actor.saved_movement = actor.movement;
        actor.movement = {4, 0};
    }
    resume_field(std::move(entry), menu_normal_return_);
    field_menu_.reset();
}
void FieldSession::return_from_name_menu(const ContentPack& pack) {
    scene_.owned_.state.roster.characters[named_character_].name = name_menu_->name();
    return_from_event_menu(pack, false);
    name_menu_.reset();
    name_assets_.reset();
}
void FieldSession::return_from_event_menu(const ContentPack& pack, bool fade_in) {
    auto retained = scene_.owned_;
    const auto request = retained.events.pending_request();
    if (!request || (!std::holds_alternative<EventNameMenu>(request->operation) &&
                     !std::holds_alternative<EventShop>(request->operation) &&
                     !std::holds_alternative<EventColosseumMenu>(request->operation) &&
                     !std::holds_alternative<EventPartyMenu>(request->operation) &&
                     !std::holds_alternative<EventFinalOrder>(request->operation)))
        throw std::logic_error("Menu lost its field event continuation");
    save_field_membership(retained.state);
    FieldFlagAccess flags(retained.state);
    retained.events.complete_request(request->identity, flags);
    if (retained.events.advance(flags, {}) != EventYield::frame_wait)
        throw std::logic_error("Event menu return lost its event-visit boundary");
    const auto leader = retained.state.field.update_order[0];
    if (!leader)
        throw std::logic_error("Event menu return has no field leader");
    const auto& actor = retained.state.field.objects[*leader];
    FieldMapLoadPlan plan;
    plan.map = retained.state.field.current_map;
    plan.arrival = FieldMapArrival{{retained.actions.player_tile_position[0], retained.actions.player_tile_position[1]},
                                  static_cast<FieldFacing>(actor.facing), false, true};
    plan.characters = save_field_character_locations(retained.state.field);
    plan.parent = retained.state.field.parent_map;
    // Event 98 overrides OpenMenu's defaults with E0: same-map startup,
    // retained dimensions and no automatic fade. The event owns the reveal.
    plan.run_startup = true;
    plan.keep_dimensions = !fade_in && !std::holds_alternative<EventPartyMenu>(request->operation) &&
                           !std::holds_alternative<EventColosseumMenu>(request->operation);
    plan.fade_in = fade_in;
    plan.saved_level = retained.actions.player_terrain.level;
    const auto scroll = retained.actions.scroll;
    retained.transition.pending = plan;
    retained.transition.fade = {};
    auto assets = load_field_map_entry_assets(pack, plan.map, scene_.display_.map());
    std::copy_n(scene_.assets_.objects.special_tiles.begin(), 32, assets.scene.objects.special_tiles.begin());
    auto entry = prepare_field_map_entry(std::move(assets), std::move(retained), true);
    entry.seed.actions.scroll = scroll;
    resume_field(std::move(entry), true);
}
void FieldSession::return_from_battle(const ContentPack& pack) {
    auto retained = scene_.owned_;
    if (retained.advance && (retained.advance->requires_adventures ||
                             has_advance_feature(pack, AdvanceFeature::bestiary))) {
        credit_advance_battle(*retained.advance, decode_advance_credit(pack.get(advance_credit_resource)),
                              *battle_state_, *battle_preparation_, battle_formation_->selection.battle_identity,
                              rewards_applied_ && battle_menus_->victory_complete());
    }
    std::optional<AdvanceSceneEntry> award_scene;
    if (advance_encounter_) {
        if (!retained.advance || !retained.world ||
            battle_preparation_->source != BattleFormationSource::advance ||
            advance_encounter_->battle.formation != battle_formation_->selection.formation)
            throw std::logic_error("Lost Advance world battle continuation");
        award_scene = advance_encounter_->return_from_battle(
            *retained.advance, battle_formation_->selection.formation,
            rewards_applied_ && battle_menus_->victory_complete());
        advance_encounter_.reset();
    }
    retained.state.terra_magic_pending = battle_state_->terra_magic_pending;
    std::optional<std::uint16_t> doom_gaze_hp;
    if (const auto target = battle_preparation_->monsters.doom_gaze_target)
        doom_gaze_hp = battle_state_->stats[*target + 4U].hp.current;
    retain_field_battle_variables(retained, battle_entry_->request,
                                  battle_menus_->global_script_variables(), doom_gaze_hp);
    remember_veldt_formation(retained.state.encountered_formations, *battle_formation_);
    if (battle_state_->end_event == 4 || battle_state_->end_event == 8 || battle_state_->end_event == 10 ||
        battle_state_->end_event == 2 ||
        battle_menus_->defeat_complete())
        retain_battle_party(*battle_state_, *battle_party_, retained.state.roster, retained.state.inventory);
    const bool arena = battle_state_->colosseum && retained.colosseum && advance_events_ &&
                       retained.colosseum->wager == advance_events_->coliseum.auction_item;
    if (battle_state_->colosseum) {
        if (!retained.colosseum) throw std::logic_error("Coliseum return lost its wager");
        // Sneeze/escape clears the wager in C2/4897. Other endings pay it
        // after the victory prize has entered the shared inventory.
        if (battle_state_->end_event != 2)
            consume_colosseum_wager(retained.state.inventory, retained.colosseum->wager);
        if (arena) {
            // GBA 0800C644 sends this wager through the arena. The event
            // tests battle switch $44, set on escape but not on an ordinary loss.
            auto& switches = retained.state.battle_variables[8];
            switches = wrap8((switches & 0xefU) | (battle_state_->end_event == 2 ? 0x10U : 0U));
        }
        retained.colosseum.reset();
    }
    if (battle_state_->end_event == 4 || battle_state_->end_event == 10)
        learn_battle_rages(retained.state.roster.abilities, battle_formation_->formation);
    if (retained.advance && battle_formation_->selection.formation == 514 &&
        !battle_menus_->defeat_complete() && (battle_menus_->victory_complete() ||
                                               battle_menus_->scripted_return_ready())) {
        // A direct field entry can still be using the default window
        // colors. Materialize them for the clear snapshot as menus do.
        if (!retained.window_colors) retained.window_colors = scene_.assets_.dialogue.colors;
        pending_clear_ = std::make_shared<SavedGame>(capture_saved_game(retained));
    }
    // ExecBattle (C0/C13E) calls PopCharFlags before returning to field events.
    // Publish battle recruitment/removal for every return path, including a
    // retained-map reload, or the next party update restores stale membership.
    for (unsigned i = 0; i < retained.state.roster.membership.size(); ++i)
        retained.state.field.objects[i].membership = retained.state.roster.membership[i];
    if (mine_cart_) {
        retained.state.last_battle_lost = battle_menus_->defeat_complete();
        retained.battle.reset();
        if (!retained.state.last_battle_lost) {
            scene_.owned_ = std::move(retained);
            mine_cart_->resume_after_battle();
            // Re-init requests the ride song, including after the boss's song.
            scene_.play_song({mine_cart_->song(), 255, false});
        } else {
            // World PartyDefeated abandons the suspended cinematic and enters
            // the common field defeat event. It must not resume Cid's escape.
            FieldMapLoadPlan plan;
            plan.map = 3;
            plan.arrival = FieldMapArrival{{0, 0}};
            plan.characters = save_field_character_locations(retained.state.field);
            plan.parent = retained.state.field.parent_map;
            plan.fade_in = false;
            retained.events = FieldEventRunner(field_program(pack), 0x2e);
            retained.transition.pending = plan;
            auto assets = load_field_map_entry_assets(pack, plan.map, scene_.display_.map());
            auto entry = prepare_field_map_entry(std::move(assets), std::move(retained));
            scene_ = FieldLoop(std::move(entry.assets), std::move(entry.seed));
            mine_cart_.reset();
            observed_frames_ = 0;
            pending_tick_ = loading_ = false;
            ++maps_loaded_;
        }
        clear_battle();
        notice_.clear();
        return;
    }
    if (retained.world) {
        // Battle returns with the screen blank (EE/1E00). The on-foot zoom
        // used its own brightness table, leaving travel's old level intact.
        // Defeat and reward scenes can bypass ReloadMap and go to a field
        // directly, so their exit must also start from black.
        world_brightness_ = 0;
        if (battle_menus_->defeat_complete()) {
            doom_gaze_encounter_ = false;
            // World PartyDefeated enters the blank field map with the common
            // defeat event. That event owns the music, message and restart;
            // loading the saved slot directly would skip that presentation.
            constexpr std::uint32_t party_defeated_event = 0x2e;
            FieldMapLoadPlan plan;
            plan.map = 3;
            plan.arrival = FieldMapArrival{{0, 0}};
            plan.characters = save_field_character_locations(retained.state.field);
            plan.parent = retained.state.field.parent_map;
            plan.fade_in = false;
            retained.events = FieldEventRunner(field_program(pack), party_defeated_event);
            retained.state.last_battle_lost = true;
            retained.battle.reset();
            scene_.owned_ = std::move(retained);
            queue_world_exit(std::move(plan), WorldExitFade::event);
            world_script_.reset();
            world_battle_zoom_ = 0;
            clear_battle();
            return;
        }
        refresh_field_equipment(retained.state, scene_.assets_.party, scene_.assets_.equipment);
        select_field_party_leader(retained.state);
        retained.battle.reset();
        scene_.owned_ = std::move(retained);
        clear_battle();
        if (award_scene) {
            begin_advance_scene(*award_scene);
            return;
        }
        // EE/042B reloads the world with VehicleEvent_05 after complete Engulf.
        // Let the authored world destination set the cave's parent/entry flags.
        // Persistent field variables start at AI variable four: result 12
        // is field byte eight (the authored battle switch $47).
        if (scene_.owned_.state.battle_variables[8] & 0x80U)
            begin_world_event(pack, scene_.owned_.events, world_assets_->gogo_cave_event);
        else if (doom_gaze_encounter_ && (scene_.owned_.state.battle_variables[9] & 1U))
            begin_world_event(pack, scene_.owned_.events, world_assets_->doom_gaze_event);
        if (auto& vehicle = scene_.owned_.world->vehicle)
            resume_vehicle_after_battle(*vehicle, doom_gaze_encounter_);
        doom_gaze_encounter_ = false;
        reload_world(pack);
        return;
    }
    const auto& back = battle_entry_->request.field_return;
    FieldMapLoadPlan plan;
    plan.map = retained.state.field.current_map;
    plan.arrival = FieldMapArrival{back.party, static_cast<FieldFacing>(battle_entry_->facing), false, true};
    plan.characters = save_field_character_locations(retained.state.field);
    plan.parent = retained.state.field.parent_map;
    plan.run_startup = back.run_startup;
    plan.fade_in = back.fade_in;
    plan.keep_dimensions = back.keep_dimensions;
    plan.saved_level = battle_entry_->terrain_level;
    if (arena) {
        const auto& tile = advance_events_->coliseum.arena;
        plan.map = tile.map;
        plan.arrival = FieldMapArrival{{tile.x, tile.y}};
        plan.run_startup = true;
        plan.fade_in = plan.keep_dimensions = false;
        plan.saved_level.reset();
        retained.events = FieldEventRunner::parked(field_program(pack), scene_.assets_.player.idle_event);
    }
    retained.battle.reset();
    retained.state.last_battle_lost = battle_menus_->defeat_complete();
    const bool deck = advance_events_ && plan.map == advance_events_->ferry.deck.map &&
                      battle_entry_->request.source == BattleFormationSource::advance;
    plan.advance_scene = deck;
    retained.transition.pending = plan;
    retained.transition.fade = {};
    auto assets = load_field_map_entry_assets(pack, plan.map, scene_.display_.map(), deck);
    std::copy_n(scene_.assets_.objects.special_tiles.begin(), 32,
                assets.scene.objects.special_tiles.begin());
    auto entry = prepare_field_map_entry(std::move(assets), std::move(retained), !arena);
    if (!arena)
        entry.seed.actions.scroll = initialize_field_scroll(entry.assets.map.definition,
            entry.assets.map.parallax, back.scroll.x, back.scroll.y);
    // Keep the field song identity: the story override can request that exact
    // song after return. GameSong duplicate suppression belongs to the audio
    // owner, whose current song already reflects the intervening battle.
    resume_field(std::move(entry), !arena);
    clear_battle();
    ++maps_loaded_;
}
void FieldSession::clear_battle() {
    final_transition_.reset();
    final_order_.reset();
    battle_menus_.reset();
    battle_entrance_.reset();
    battle_transition_.reset();
    battle_state_.reset();
    battle_party_.reset();
    battle_preparation_.reset();
    battle_status_.reset();
    battle_formation_.reset();
    battle_entry_.reset();
}
void FieldSession::enter_battle(const ContentPack& pack) {
    auto random = BattleRandom::from_game_clock(scene_.owned_.menu.time_frames);
    const auto& request = *scene_.owned_.battle;
    const auto formation = [&]() {
        if (request.source == BattleFormationSource::advance) {
            if (!scene_.owned_.advance || !scene_.owned_.advance->requires_adventures || request.on_veldt)
                throw std::invalid_argument("Invalid Advance battle context");
            return load_advance_formation(pack, request.formation, random);
        }
        const auto data = load_battle_formation_data(pack);
        const auto choice = select_battle_formation(data, request.formation,
                                                     scene_.owned_.battle_conditions, {}, random);
        return BattleFormationEntry{choice, random, data.formations[choice.formation]};
    }();
    const auto& selection = formation.selection;
    // Those callers need their real selection UI/state; do not fabricate a
    // final lineup or colosseum participant for the generic field entry.
    if (selection.battle_identity == 0x1d7 && !final_order_)
        throw std::runtime_error("Final battle requires the event-selected lineup");
    const bool colosseum = selection.source == BattleFormationSource::native &&
                           selection.battle_identity >= 574;
    if (colosseum && !scene_.owned_.colosseum)
        throw std::logic_error("Coliseum entry lost its wager selection");
    const auto wager = colosseum ? scene_.owned_.colosseum->wager : ItemId{255};
    const auto preparation_data = load_battle_preparation_data(
        pack, combat_source(selection.source, request.shrine_rematch, wager));
    auto next = scene_.owned_;
    const auto entry = prepare_field_battle_entry(next);
    const auto party =
        initialize_battle_party(preparation_data.party, next.state.roster, formation,
                                {.final_lineup = selection.battle_identity == 0x1d7,
                                 .gau_may_return = entry.request.on_veldt,
                                 .retained = {},
                                 .final_order = final_order_.value_or(std::array<std::optional<std::uint8_t>, 12>{}),
                                 .colosseum_actor = colosseum ? std::optional{BattleActorSelection{next.colosseum->actor}} : std::nullopt});
    auto command_rules = next.battle_command_rules;
    command_rules.on_veldt = entry.request.on_veldt;
    const auto* progress = next.advance ? &*next.advance : nullptr;
    std::optional<AdvanceSpellMenu> advance_menu;
    if (progress && progress->requires_adventures) advance_menu.emplace(pack);
    auto preparation =
        prepare_battle(preparation_data, formation, party, scene_.assets_.party,
                       scene_.assets_.equipment, next.state.roster, next.state.inventory,
                       {next.menu, command_rules, entry.request.shrine_rematch ? std::uint16_t{0} : next.saved_doom_gaze_hp,
                        colosseum ? std::optional{next.colosseum->monster} : std::nullopt,
                        advance_menu ? &*advance_menu : nullptr, progress});
    auto status = initialize_battle_status(preparation, party);
    auto battle = initialize_battle_state(preparation, party, status);
    battle.shrine_rematch = entry.request.shrine_rematch;
    battle.colosseum_wager = wager;
    battle.terra_magic_pending = next.state.terra_magic_pending;
    battle.field_steps = next.player.effects.steps;
    battle.morph.saved_gauge = next.state.roster.morph_gauge;
    battle.morph.permanent = next.battle_command_rules.permanent_morph;
    battle.morph.double_duration = next.battle_command_rules.double_morph_duration;
    resolve_battle_status_consequences(battle);
    // InitBattle supplies the ROM-defined level for the initial condemned refresh.
    refresh_battle_actions(battle, preparation_data.commands, preparation_data.random, FF6_ROM_VALUE_BATTLE_INITIAL_REFRESH_LEVEL_0);
    next.state.roster.morph_gauge = battle.morph.saved_gauge;
    initialize_battle_entry(battle, formation.formation, preparation.characters.party_relic_effects,
                            load_battle_approach_weights(pack), preparation_data.random);
    prepare_battle_presentation(battle, formation.formation);
    scene_.owned_ = std::move(next);
    battle_entry_ = entry;
    battle_formation_ = formation;
    battle_party_ = party;
    battle_preparation_ = std::move(preparation);
    battle_status_ = std::move(status);
    battle_state_ = std::move(battle);
    battle_timer_display_ = {};
    battle_submission_data_ = load_battle_submission_data(pack);
    RasterScene blank;
    blank.intensity.resize(blank.height);
    publish_picture(blank);
    stopped_ = false;
    rewards_applied_ = false;
    notice_.clear();
    BattleSceneAppearance appearance;
    appearance.background = battle_entry_->request.background;
    appearance.window.skin = scene_.owned_.window_skin;
    if (scene_.owned_.window_colors)
        appearance.window.colors = scene_.owned_.window_colors->at(appearance.window.skin);
    appearance.font_color = scene_.owned_.font_color;
    appearance.green_soldier_disguise = scene_.owned_.state.flags.story[0x103];
    battle_entrance_ =
        make_battle_entrance(pack, *battle_formation_, *battle_party_, *battle_preparation_,
                             *battle_state_, appearance, battle_entry_->request.continue_music,
                             std::span{scene_.map().characters}.subspan(256, 256), preparing_battle_);
    preparing_battle_ = {};
    // The formation layout owns side membership. Targeting and escape checks
    // must use those same groups; BattleState's ungrouped defaults place every
    // monster on both sides and would erase all retarget candidates in a pincer.
    const auto& groups = battle_entrance_->actors().monsters.groups;
    battle_state_->monsters_on_left = groups.monsters_on_left;
    battle_state_->monsters_on_right = groups.monsters_on_right;
    update_battle_display(*battle_state_);
}
void FieldSession::append_field_audio(std::vector<MusicPlayerCommand>& target) {
    for (const auto& command : scene_.take_audio()) {
        std::visit(
            [&](const auto& value) {
                using T = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<T, SongLoad>)
                    target.push_back(GameSong{value.identity, value.volume, value.suspend_current,
                                              value.alternate});
                else if constexpr (std::is_same_v<T, FieldSoundEffect>)
                    target.push_back(GameSoundEffect{value.effect, value.pan});
                else {
                    static_assert(std::is_same_v<T, PlaybackVolumeRamp> ||
                                  std::is_same_v<T, EffectPanRamp> ||
                                  std::is_same_v<T, MusicTempoRamp> ||
                                  std::is_same_v<T, MusicPitchRamp> ||
                                  std::is_same_v<T, MusicCue> || std::is_same_v<T, StopPlayback>);
                    target.push_back(value);
                }
            },
            command);
    }
}
FieldSession make_development_field_session(const ContentPack& pack, std::uint16_t map) {
    if (map != 19 && map != 20)
        throw std::invalid_argument("Development entry supports Narshe maps 19 and 20");
    auto assets = load_field_map_entry_assets(pack, map, FieldMap{});
    FieldLoopSeed seed(
        FieldEventRunner::parked(field_program(pack), assets.scene.player.idle_event));
    initialize_field_inventory(seed, pack);
    seed.state.roster = new_roster(assets.scene.party);
    initialize_field_flags(seed.state, pack);
    initialize_field_treasure_flags(seed.state.flags);
    assign_character_name(seed.state.roster, assets.scene.party, 0, 0);
    assign_character_properties(seed.state.roster, assets.scene.party, 0, 0);
    seed.state.roster.active_party = 1;
    seed.state.roster.membership[0] = {.enabled = true, .party = 1, .visible = true};
    auto& field = seed.state.field;
    auto& actor = field.objects[0];
    actor.membership = seed.state.roster.membership[0];
    actor.movement.mode = 2;
    actor.walking_animation = true;
    actor.upper.palette = actor.lower.palette = 2;
    actor.upper.priority = actor.lower.priority = 2;
    // Different authored entry profiles, never a map-specific gameplay rule.
    actor.ride = map == 19 ? FieldRide::magitek : FieldRide::none;
    actor.rider_visible = map == 19;
    field.current_map = map;
    field.party_selectors[0] = 0;
    sort_field_objects(seed.state);
    FieldMapLoadPlan plan;
    plan.map = map;
    plan.arrival = FieldMapArrival{{38, 49}, FieldFacing::down, true};
    plan.characters = save_field_character_locations(field);
    plan.run_startup = true;
    seed.transition.pending = plan;
    auto entry = prepare_field_map_entry(std::move(assets), std::move(seed));
    return FieldSession(FieldLoop(std::move(entry.assets), std::move(entry.seed)));
}
void FieldPacer::update(std::uint64_t now, bool active) {
    if (!active || !previous_ || now < *previous_ || now - *previous_ >= 250000000U) {
        fraction_ = 0;
    } else {
        const auto elapsed = now - *previous_;
        if (fraction_ > UINT64_MAX - elapsed * field_session_rate)
            throw std::overflow_error("Field host clock overflow");
        fraction_ += elapsed * field_session_rate;
    }
    previous_ = active ? std::optional{now} : std::nullopt;
}
std::uint64_t FieldPacer::time_until_tick(std::uint64_t now) const {
    if (!previous_ || now < *previous_ || due())
        return 0;
    // Round the remaining fraction up, never the period. Rendering and
    // presentation since update() already used part of this interval.
    const auto remaining = (1000000000U - fraction_ + field_session_rate - 1U) / field_session_rate;
    const auto elapsed = now - *previous_;
    return elapsed >= remaining ? 0 : remaining - elapsed;
}
void FieldPacer::consume() {
    if (!due())
        throw std::logic_error("Field host consumed a tick before it was due");
    fraction_ -= 1000000000U;
}
} // namespace ff6
