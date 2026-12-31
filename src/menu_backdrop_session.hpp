#pragma once
#include "menu_backdrop.hpp"
#include "ff6/field_session.hpp"

namespace presentation {
// Observes completed native publications only. It never advances, pauses,
// edits or reloads a FieldSession, or changes the exploration tick frequency.
class FieldMenuPresentation {
    MenuBackdrop backdrop_;
    std::optional<ff6::FieldSession::WorldView> resize_world_;
    bool opening_=false,had_menu_=false;
    std::optional<std::uint64_t> return_started_,return_wait_;
  public:
    void clear(){backdrop_.clear();resize_world_.reset();opening_=had_menu_=false;return_started_.reset();return_wait_.reset();}
    bool active()const{return backdrop_.active();}
    void observe(const ff6::FieldSession& session, Settings profile,std::uint16_t wanted,std::uint16_t height=224){
        if(!profile.effective_blurred_menu()||session.stopped()){clear();return;}
        if(session.field_menu_fade()==15&&!opening_&&session.exploration_picture()){
            clear();
            // The request tick still owns the undimmed field/world picture.
            // Retain the full supported extent, with its exact original
            // coordinate anchor for every smaller window.
            std::array<int,129> anchors{};
            for(unsigned i=0;i<anchors.size();++i)
                anchors[i]=session.exploration_anchor(static_cast<std::uint16_t>(256U+2U*i));
            // A second 512-column HD world render is only needed on resize.
            // Freeze its scene here, but draw just the requested aspect now.
            const auto resolution=profile.effective_world_resolution();
            if(height==224&&wanted!=512)
                resize_world_=session.menu_resize_world(profile.improved_smoothness,resolution);
            const auto wide=height==224&&!resize_world_?
                session.adaptive_picture(512,profile.improved_smoothness,resolution):std::nullopt;
            const auto current=wide&&wanted==512?std::nullopt:
                session.adaptive_picture(wanted,profile.improved_smoothness,resolution,height);
            const auto& picture=wide?wide:current?current:session.visible();
            // The exact initial aspect also preserves HUD objects (minimap)
            // that are not at identical logical coordinates at other widths.
            std::optional<ff6::FrameBuffer> exact;
            if(wide&&wanted!=512){
                if(const auto& at_current=current?current:session.visible()){
                    exact.emplace(at_current->width,at_current->height,0);
                    copy_game_pixels(*at_current,*exact);
                }
            }
            if(picture&&(height==224||(picture->width%wanted==0&&picture->height==height*(picture->width/wanted)))){
                ff6::FrameBuffer snapshot(picture->width,picture->height,0);
                copy_game_pixels(*picture,snapshot);
                backdrop_.begin(std::move(snapshot),anchors,std::move(exact),height);
                opening_=backdrop_.active();
            }
        }
        if(backdrop_.active()&&session.field_menu()){had_menu_=true;opening_=false;}
    }
    std::optional<ff6::FrameBuffer> compose(const ff6::FieldSession& session,Settings profile,std::uint16_t width,std::uint16_t height=224){
        if(!profile.effective_blurred_menu()||session.stopped()){clear();return {};}
        if(!backdrop_.active())return {};
        if(backdrop_.height()!=height){clear();return {};}
        if(resize_world_&&width!=backdrop_.width()){
            const auto view=resize_world_->render();
            resize_world_.reset();
            ff6::FrameBuffer wide(view.width,view.height,0);
            copy_game_pixels(view,wide);
            backdrop_.expand(std::move(wide));
        }
        const auto scale=std::max(2U,profile.effective_world_resolution());
        if(session.field_menu_fade()!=0)
            return backdrop_.compose(width,scale,15U-session.field_menu_fade());
        if(session.field_menu()){
            had_menu_=true;opening_=false;
            const auto overlay=session.field_menu_overlay(width);
            return overlay?backdrop_.compose(width,scale,15,&overlay->picture,overlay->opacity):
                           backdrop_.compose(width,scale,15);
        }
        // An item that deliberately changes scenes (Warp/Tent) should keep
        // its original transition instead of revealing an old location.
        if(!had_menu_||!session.field_menu_normal_return()){clear();return {};}
        // A menu exit reloads the field/world, resetting animation state and
        // advancing movement during the native return fade. Reveal the
        // *current* scene under the blur, never the old sharp snapshot.
        if(!return_wait_)return_wait_=session.ticks();
        // The last sharp composite and normal frame use the same publication.
        // On this tick let the ordinary presenter take over without rendering twice.
        if(return_started_&&session.ticks()-*return_started_>=6&&session.exploration_brightness()==15){
            clear();return {};
        }
        const auto current=session.menu_return_picture(width,profile.improved_smoothness,profile.effective_world_resolution(),height);
        if(!current){
            // A new battle, screen or authored event can interrupt the return.
            // Never hold a stale menu backdrop over a new scene indefinitely.
            if(return_started_||session.ticks()-*return_wait_>=30){clear();return {};}
            return backdrop_.compose(width,scale,15);
        }
        if(current->width%width||current->height!=height*(current->width/width)){
            clear();return {}; // an authored finite scene keeps native framing
        }
        if(!return_started_)return_started_=session.ticks();
        const auto elapsed=std::min<std::uint64_t>(7,session.ticks()-*return_started_+1);
        // Two ticks to blend away reload discontinuities while fully blurred,
        // followed by five ticks of defocus reduction. The game may already
        // be moving; every sample is rendered from its actual publication.
        const unsigned phase=elapsed<=2?15U:15U-static_cast<unsigned>(elapsed-2)*3U;
        ff6::FrameBuffer snapshot(current->width,current->height,0);
        copy_game_pixels(*current,snapshot);
        if(phase==0&&snapshot.width==int(width*scale))return snapshot;
        std::array<int,129> anchors{};
        MenuBackdrop live;
        live.begin(std::move(snapshot),anchors,std::nullopt,height);
        auto result=live.compose(width,scale,phase);
        if(elapsed==1&&result){
            auto frozen=backdrop_.compose(width,scale,15);
            if(frozen){blend_menu_backdrops(*frozen,*result,1,2);return frozen;}
        }
        return result;
    }
};
}
