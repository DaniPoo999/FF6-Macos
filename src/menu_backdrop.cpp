#include "menu_backdrop.hpp"
#include "raster_rows.hpp"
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
// Three separable box passes approximate a Gaussian at two samples per
// logical pixel. Preserve rounding after *each* axis. Specializing the five
// radii makes the divisions constant without changing the filter kernel.
struct Sum {
    unsigned r=0,g=0,b=0;
    void add(std::uint32_t c){r+=c>>24;g+=(c>>16)&255U;b+=(c>>8)&255U;}
    void remove(std::uint32_t c){r-=c>>24;g-=(c>>16)&255U;b-=(c>>8)&255U;}
    std::uint32_t average(unsigned radius)const{
        const unsigned n=2*radius+1;
        return ((r+radius)/n<<24)|((g+radius)/n<<16)|((b+radius)/n<<8)|alpha;
    }
};
template<unsigned R>
void blur(const ff6::FrameBuffer& input,ff6::FrameBuffer& result){
    const auto w=static_cast<unsigned>(input.width),h=static_cast<unsigned>(input.height);
    ff6::FrameBuffer scratch(input.width,input.height,0);
    for(unsigned pass=0;pass<3;++pass){
        const auto& src=pass==0?input:result;
        ff6::detail::render_rows(w,h,1,[&](unsigned begin,unsigned end){
            for(unsigned y=begin;y<end;++y){
                const auto* row=src.rgba.data()+y*w;
                auto* out=scratch.rgba.data()+y*w;
                Sum sum;
                for(unsigned i=0;i<R;++i)sum.add(row[0]);
                for(unsigned i=0;i<=R;++i)sum.add(row[i]);
                for(unsigned x=0;x<w;++x){
                    out[x]=sum.average(R);
                    sum.remove(row[x<R?0:x-R]);
                    sum.add(row[std::min(x+R+1,w-1)]);
                }
            }
        });
        // Keep one rolling sum per column. Each band seeds from the
        // completed horizontal pass, including rows outside its own band.
        ff6::detail::render_rows(w,h,1,[&](unsigned begin,unsigned end){
            std::vector<Sum> sums(w);
            const auto row=[&](unsigned y){return scratch.rgba.data()+y*w;};
            for(unsigned i=0;i<2*R;++i){
                const auto* first=row(std::min(std::max(begin+i,R)-R,h-1));
                for(unsigned x=0;x<w;++x)sums[x].add(first[x]);
            }
            for(unsigned y=begin;y<end;++y){
                const auto* next=row(std::min(y+R,h-1));
                const auto* prev=row(y<R?0:y-R);
                auto* out=result.rgba.data()+y*w;
                for(unsigned x=0;x<w;++x){
                    sums[x].add(next[x]);
                    out[x]=sums[x].average(R);
                    sums[x].remove(prev[x]);
                }
            }
        });
    }
}
struct Sample { unsigned first,second,weight; };
Sample sample(unsigned pos,unsigned extent,unsigned scale){
    const auto center=(2*pos+1)*256/scale;
    const auto fixed=std::max(center,128U)-128;
    const auto first=std::min(fixed/256,extent-1);
    return {first,std::min(first+1,extent-1),fixed%256};
}
// The original bilinear filter rounds horizontally before vertically.
// Keep the two contributing rows per band, reusing them as the output advances.
void resize_blur(const ff6::FrameBuffer& src,ff6::FrameBuffer& dst,unsigned scale){
    const auto w=static_cast<unsigned>(dst.width),h=static_cast<unsigned>(dst.height);
    const auto sw=static_cast<unsigned>(src.width),sh=static_cast<unsigned>(src.height);
    if(scale==2){dst.rgba=src.rgba;return;}
    std::vector<Sample> columns(w);
    for(unsigned x=0;x<w;++x)columns[x]=sample(x,sw,scale);
    ff6::detail::render_rows(w,h,1,[&](unsigned begin,unsigned end){
        std::array<unsigned,2> filled{sh,sh};
        std::vector<std::uint32_t> rows(2*w);
        const auto horizontal=[&](unsigned y){
            auto* values=rows.data()+(y%2)*w;
            if(filled[y%2]!=y){
                const auto* in=src.rgba.data()+y*sw;
                for(unsigned x=0;x<w;++x){
                    const auto c=columns[x];
                    values[x]=mix(in[c.first],in[c.second],c.weight,256);
                }
                filled[y%2]=y;
            }
            return values;
        };
        for(unsigned y=begin;y<end;++y){
            const auto c=sample(y,sh,scale);
            const auto* top=horizontal(c.first);
            const auto* bottom=horizontal(c.second);
            auto* out=dst.rgba.data()+y*w;
            for(unsigned x=0;x<w;++x)out[x]=mix(top[x],bottom[x],c.weight,256);
        }
    });
}
}
void blend_menu_backdrops(ff6::FrameBuffer& destination,const ff6::FrameBuffer& live,unsigned weight,unsigned denominator){
    if(destination.width!=live.width||destination.height!=live.height||destination.rgba.size()!=live.rgba.size()||!denominator)
        throw std::invalid_argument("Menu return blend extent mismatch");
    const auto w=static_cast<unsigned>(destination.width);
    ff6::detail::render_rows(w,static_cast<unsigned>(destination.height),1,[&](unsigned begin,unsigned end){
        if(weight==1&&denominator==2){
            for(auto i=begin*w;i<end*w;++i)
                destination.rgba[i]=mix(destination.rgba[i],live.rgba[i],1,2);
        }else{
            for(auto i=begin*w;i<end*w;++i)
                destination.rgba[i]=mix(destination.rgba[i],live.rgba[i],weight,denominator);
        }
    });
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
void MenuBackdrop::expand(ff6::FrameBuffer wide){
    // Keep the original framing (including the HUD) for a resize back.
    begin(std::move(wide),anchors_,std::move(snapshot_),static_cast<std::uint16_t>(source_height_));
}
void MenuBackdrop::copy_sharp(ff6::FrameBuffer& dst,unsigned scale)const{
    const auto& src=*selected_;
    const auto w=static_cast<unsigned>(dst.width),h=static_cast<unsigned>(dst.height);
    const auto from=static_cast<unsigned>(source_scale_);
    const auto left=static_cast<unsigned>(left_)*from;
    const auto nearest=[&](unsigned pos){return (2*pos+1)*from/(2*scale);};
    std::vector<unsigned> columns(w);
    for(unsigned x=0;x<w;++x)columns[x]=nearest(x);
    ff6::detail::render_rows(w,h,1,[&](unsigned begin,unsigned end){
        for(unsigned y=begin;y<end;++y){
            const auto* in=src.rgba.data()+nearest(y)*static_cast<unsigned>(src.width)+left;
            auto* out=dst.rgba.data()+y*w;
            if(scale==from)std::copy_n(in,w,out);
            else for(unsigned x=0;x<w;++x)out[x]=in[columns[x]];
        }
    });
}
const ff6::FrameBuffer& MenuBackdrop::radius(unsigned r){
    if(gaussian_[r])return *gaussian_[r];
    if(!gaussian_[0]){
        gaussian_[0].emplace(static_cast<int>(last_width_*2U),static_cast<int>(source_height_*2U),0);
        copy_sharp(*gaussian_[0],2);
    }
    const auto& input=*gaussian_[0];
    if(!r)return input;
    auto& result=gaussian_[r].emplace(input.width,input.height,0);
    switch(r){
        case 1:blur<1>(input,result);break;
        case 2:blur<2>(input,result);break;
        case 3:blur<3>(input,result);break;
        case 4:blur<4>(input,result);break;
        case 5:blur<5>(input,result);break;
        default:throw std::logic_error("Invalid blur radius");
    }
    return result;
}
const ff6::FrameBuffer& MenuBackdrop::prepare(unsigned width,unsigned scale,unsigned phase){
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
    const auto lo=phase/3U,remainder=phase%3U;
    if(scale==2&&!remainder)return radius(lo);
    if(cached_&&last_scale_==scale&&last_blur_==phase)return *cached_;
    last_scale_=scale;last_blur_=phase;
    auto& output=cached_.emplace(static_cast<int>(width*scale),static_cast<int>(source_height_*scale),0);
    if(lo)resize_blur(radius(lo),output,scale);
    else copy_sharp(output,scale);
    if(remainder){
        ff6::FrameBuffer second(output.width,output.height,0);
        resize_blur(radius(lo+1),second,scale);
        blend_menu_backdrops(output,second,remainder,3);
    }
    return output;
}
std::optional<ff6::FrameBuffer> MenuBackdrop::compose(std::uint16_t width,unsigned scale,unsigned blur,
        const ff6::CanonicalFrame* menu,std::span<const std::uint8_t> opacity){
    if(!snapshot_||width<256||width>source_width_||width%2||scale<1||scale>4||blur>15)return {};
    auto result=prepare(width,scale,blur);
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
