#pragma once
#include "game_presenter.hpp"
#include <array>

namespace presentation {
void blend_menu_backdrops(ff6::FrameBuffer& destination,const ff6::FrameBuffer& live,unsigned weight,unsigned denominator);
// Frozen, genuinely composed exploration picture. The viewport anchors
// belong to that same publication, so resizing a small map cannot stretch it.
class MenuBackdrop {
  public:
    void begin(ff6::FrameBuffer snapshot,std::array<int,129> anchors,
               std::optional<ff6::FrameBuffer> exact={},std::uint16_t logical_height=224);
    void expand(ff6::FrameBuffer wide);
    void clear();
    bool active()const{return snapshot_.has_value();}
    unsigned width()const{return static_cast<unsigned>(source_width_);}
    unsigned height()const{return source_height_;}
    // blur: 0 is exact sharp source; 15 is the fully defocused backdrop.
    // The alpha plane contains only original menu-owned texels.
    std::optional<ff6::FrameBuffer> compose(std::uint16_t width,unsigned scale,unsigned blur,
        const ff6::CanonicalFrame* menu=nullptr,std::span<const std::uint8_t> opacity={});
  private:
    std::optional<ff6::FrameBuffer> snapshot_,exact_;
    const ff6::FrameBuffer* selected_=nullptr;
    std::array<int,129> anchors_{};
    std::array<std::optional<ff6::FrameBuffer>,6> gaussian_{};
    std::optional<ff6::FrameBuffer> cached_;
    unsigned last_width_=0,last_scale_=0,last_blur_=99,source_height_=224;
    int left_=0,source_scale_=1,source_width_=256,exact_width_=0;
    const ff6::FrameBuffer& radius(unsigned r);
    void copy_sharp(ff6::FrameBuffer& dst,unsigned scale)const;
    const ff6::FrameBuffer& prepare(unsigned width,unsigned scale,unsigned phase);
};
}
