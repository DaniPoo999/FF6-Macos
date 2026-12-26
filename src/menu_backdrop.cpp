#include "menu_backdrop.hpp"
#include <algorithm>
#include <stdexcept>

namespace presentation {
namespace {
constexpr unsigned alpha=255;
std::uint32_t mix(std::uint32_t a,std::uint32_t b,unsigned w,unsigned denominator){
    if(w==0)return a;
    if(w>=denominator)return b;
    std::uint32_t result=alpha;
    for(unsigned shift:{24U,16U,8U})
        result|=((((a>>shift)&255U)*(denominator-w)+((b>>shift)&255U)*w+denominator/2U)/denominator)<<shift;
    return result;
}
// A running sum is independent of blur radius. Three separable box passes
// approximate a gentle Gaussian, at two samples per logical pixel.
ff6::FrameBuffer blur_pass(const ff6::FrameBuffer& in,int r,bool horizontal){
    ff6::FrameBuffer out(in.width,in.height,0);
    const int across=horizontal?in.width:in.height,rows=horizontal?in.height:in.width;
    const unsigned divisor=static_cast<unsigned>(2*r+1);
    const auto at=[&](int row,int x){return horizontal?std::size_t(row)*static_cast<unsigned>(in.width)+static_cast<unsigned>(x):
        std::size_t(x)*static_cast<unsigned>(in.width)+static_cast<unsigned>(row);};
    for(int row=0;row<rows;++row){
        std::array<int,3> sum{};
        const auto add=[&](int x,int sign){
            const auto c=in.rgba[at(row,std::clamp(x,0,across-1))];
            for(unsigned k=0;k<3;++k)sum[k]+=sign*int((c>>(24U-8U*k))&255U);
        };
        for(int p=-r;p<=r;++p)add(p,1);
        for(int x=0;x<across;++x){
            std::uint32_t rgb=alpha;
            for(unsigned k=0;k<3;++k)rgb|=((static_cast<unsigned>(sum[k])+divisor/2U)/divisor)<<(24U-8U*k);
            out.rgba[at(row,x)]=rgb;
            add(x-r,-1);add(x+r+1,1);
        }
    }
    return out;
}
std::uint32_t bilinear(const ff6::FrameBuffer& in,unsigned x,unsigned y,unsigned scale){
    if(scale==2)return in.rgba[std::size_t{y}*static_cast<unsigned>(in.width)+x];
    const int ux=int((2U*x+1U)*256U/scale)-128,uy=int((2U*y+1U)*256U/scale)-128;
    const int bx=std::max(0,ux),by=std::max(0,uy);
    const unsigned fx=static_cast<unsigned>(bx%256),fy=static_cast<unsigned>(by%256);
    const int x0=std::min(bx/256,in.width-1),y0=std::min(by/256,in.height-1);
    const int x1=std::min(x0+1,in.width-1),y1=std::min(y0+1,in.height-1);
    const auto at=[&](int a,int b){return in.rgba[std::size_t(b)*static_cast<unsigned>(in.width)+static_cast<unsigned>(a)];};
    return mix(mix(at(x0,y0),at(x1,y0),fx,256),mix(at(x0,y1),at(x1,y1),fx,256),fy,256);
}
}
void blend_menu_backdrops(ff6::FrameBuffer& destination,const ff6::FrameBuffer& live,unsigned weight,unsigned denominator){
    if(destination.width!=live.width||destination.height!=live.height||destination.rgba.size()!=live.rgba.size()||!denominator)
        throw std::invalid_argument("Menu return blend extent mismatch");
    for(std::size_t i=0;i<destination.rgba.size();++i)
        destination.rgba[i]=mix(destination.rgba[i],live.rgba[i],weight,denominator);
}
void MenuBackdrop::clear(){
    snapshot_.reset();exact_.reset();selected_=nullptr;exact_width_=0;cached_.reset();for(auto& f:gaussian_)f.reset();
    last_width_=last_scale_=0;last_blur_=99;
}
void MenuBackdrop::begin(ff6::FrameBuffer snapshot,std::array<int,129> anchors,std::optional<ff6::FrameBuffer> exact,std::uint16_t logical_height){
    clear();
    if(logical_height<224||logical_height>262||logical_height%2)return;
    source_height_=logical_height;
    source_scale_=snapshot.height/logical_height;
    if(source_scale_<1||source_scale_>4||snapshot.height!=logical_height*source_scale_||
       snapshot.width%source_scale_||snapshot.rgba.size()!=std::size_t(snapshot.width)*static_cast<unsigned>(snapshot.height))return;
    source_width_=snapshot.width/source_scale_;
    if(source_width_<256||source_width_>512||source_width_%2||(source_height_>224&&source_width_!=256))return;
    anchors_=anchors;snapshot_=std::move(snapshot);
    if(exact&&exact->height>=int(source_height_)&&exact->height%int(source_height_)==0){
        const int scale=exact->height/int(source_height_);
        exact_width_=exact->width/scale;
        if(scale<=4&&exact->width%scale==0&&exact_width_>=256&&exact_width_<=source_width_&&
           exact->rgba.size()==std::size_t(exact->width)*static_cast<unsigned>(exact->height))
            exact_=std::move(exact);
        else exact_width_=0;
    }
}
std::uint32_t MenuBackdrop::sharp(unsigned x,unsigned y,unsigned scale)const{
    const auto& src=*selected_;
    const int sx=left_*source_scale_+int((2U*x+1U)*static_cast<unsigned>(source_scale_)/(2U*scale));
    const int sy=int((2U*y+1U)*static_cast<unsigned>(source_scale_)/(2U*scale));
    return src.rgba[std::size_t(std::clamp(sy,0,src.height-1))*static_cast<unsigned>(src.width)+
                    static_cast<unsigned>(std::clamp(sx,0,src.width-1))];
}
const ff6::FrameBuffer& MenuBackdrop::radius(unsigned r){
    if(gaussian_[r])return *gaussian_[r];
    if(!gaussian_[0]){
        gaussian_[0].emplace(static_cast<int>(last_width_*2U),static_cast<int>(source_height_*2U),0);
        auto& dst=*gaussian_[0];
        for(unsigned y=0;y<source_height_*2U;++y)for(unsigned x=0;x<last_width_*2U;++x)
            dst.rgba[std::size_t{y}*last_width_*2U+x]=sharp(x,y,2);
    }
    if(!r)return *gaussian_[0];
    auto frame=*gaussian_[0];
    for(unsigned p=0;p<3;++p){
        frame=blur_pass(frame,static_cast<int>(r),true);
        frame=blur_pass(frame,static_cast<int>(r),false);
    }
    gaussian_[r]=std::move(frame);return *gaussian_[r];
}
void MenuBackdrop::prepare(unsigned width,unsigned scale,unsigned phase){
    if(width!=last_width_){
        for(auto& f:gaussian_)f.reset();
        cached_.reset();last_blur_=99;
        selected_=exact_&&static_cast<int>(width)==exact_width_?&*exact_:&*snapshot_;
        source_scale_=selected_->height/int(source_height_);
        const int actual=selected_->width/source_scale_;
        const auto src=anchors_[static_cast<unsigned>(actual-256)/2U];
        left_=std::clamp(src-anchors_[(width-256U)/2U],0,actual-static_cast<int>(width));
        last_width_=width;
    }
    if(cached_&&last_scale_==scale&&last_blur_==phase)return;
    last_scale_=scale;last_blur_=phase;
    cached_.emplace(static_cast<int>(width*scale),static_cast<int>(source_height_*scale),0);
    const auto lo=phase*5U/15U,remainder=phase*5U%15U;
    const auto* a=lo?&radius(lo):nullptr;
    const auto* b=remainder?&radius(lo+1U):nullptr;
    for(unsigned y=0;y<source_height_*scale;++y)for(unsigned x=0;x<width*scale;++x){
        const auto first=a?bilinear(*a,x,y,scale):sharp(x,y,scale);
        cached_->rgba[std::size_t{y}*width*scale+x]=b?mix(first,bilinear(*b,x,y,scale),remainder,15):first;
    }
}
std::optional<ff6::FrameBuffer> MenuBackdrop::compose(std::uint16_t width,unsigned scale,unsigned blur,
        const ff6::CanonicalFrame* menu,std::span<const std::uint8_t> opacity){
    if(!snapshot_||width<256||width>source_width_||width%2||scale<1||scale>4||blur>15)return {};
    prepare(width,scale,blur);
    auto result=*cached_;
    if(!menu)return result;
    if(menu->width!=width||menu->height!=224||opacity.size()!=std::size_t{width}*224)
        throw std::invalid_argument("Menu backdrop overlay extent mismatch");
    ff6::FrameBuffer panel(width,224,0);copy_game_pixels(*menu,panel);
    // Copy original menu texels nearest-neighbour. Blur never touches UI,
    // border corners, portraits, text, cursor or other opaque menu elements.
    for(unsigned y=0;y<224;++y)for(unsigned x=0;x<width;++x){
        const auto i=std::size_t{y}*width+x;
        const unsigned a=opacity[i];if(!a)continue;
        const auto color=panel.rgba[i];
        for(unsigned dy=0;dy<scale;++dy){
            auto* row=result.rgba.data()+std::size_t{(y+(source_height_-224U)/2U)*scale+dy}*width*scale+x*scale;
            if(a==255)std::fill_n(row,scale,color);
            else for(unsigned dx=0;dx<scale;++dx)row[dx]=mix(row[dx],color,a,255);
        }
    }
    return result;
}
}
