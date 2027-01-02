// Native procedural CRT. Equations and research provenance: docs/CRT.md.
#include <metal_stdlib>
using namespace metal;
struct Vertex { float4 position [[position]]; };
struct Uniforms {
    float4 viewport; uint mode; float gain; float headroom; float detail;
    float curvature; float sharpness; float scanlines; float phosphor_size;
    float phosphor_strength; float glow; float brightness; float edge_scale;
    uint edge_start; uint edge_count; float grille_width; float raster_scale;
};
constant uint crt_mode [[function_constant(0)]];
constant bool supersampled [[function_constant(1)]];
constant bool subpixel [[function_constant(2)]];
vertex Vertex fullscreen(uint id [[vertex_id]]) {
    const float2 positions[] = {float2(-1,-1), float2(3,-1), float2(-1,3)};
    return {float4(positions[id],0,1)};
}
// White text on 85% black. Blend premultiplied linear light over the
// finished drawable, with white at reference level even in HDR.
fragment half4 present_notice(Vertex in [[stage_in]], texture2d<half> mask [[texture(0)]],
                              constant uint& inset [[buffer(0)]]) {
    const half ink = mask.read(uint2(in.position.xy) - inset).r;
    return half4(half3(ink), .85h + .15h * ink);
}
float3 decode_srgb(float3 c) {
    return select(pow((c+.055f)/1.055f,float3(2.4f)),c/12.92f,c<=.04045f);
}
// Only the uploaded native frame has A,B,G,R byte order. All subsequent
// passes use conventional RGBA, including the linear light textures.
float3 native_rgb(float4 texel) { return texel.abg; }
fragment half4 prepare_source(Vertex in [[stage_in]], texture2d<float> source [[texture(0)]]) {
    return half4(half3(pow(native_rgb(source.read(uint2(in.position.xy))),float3(2.22f))),1);
}
float3 read_edge(texture2d<half> source, int2 p) {
    const int2 last=int2(source.get_width(),source.get_height())-1;
    return float3(source.read(uint2(clamp(p,int2(0),last))).rgb);
}
// Only the glass glow uses the mean light from each logical pixel. Four
// bilinear taps integrate a 3×3 or 4×4 block, one integrates a 2×2 block.
float3 glow_cell(texture2d<half> source, int2 cell, int scale) {
    constexpr sampler block_filter(coord::pixel,address::clamp_to_edge,filter::linear);
    const int2 last=int2(source.get_width(),source.get_height())/scale-1;
    const float2 center=(float2(clamp(cell,int2(0),last))+.5f)*float(scale);
    if (scale==2) return float3(source.sample(block_filter,center).rgb);
    const float d=scale==3 ? 2.0f/3.0f : 1.0f;
    return .25f*(float3(source.sample(block_filter,center+float2(-d,-d)).rgb)+
                 float3(source.sample(block_filter,center+float2( d,-d)).rgb)+
                 float3(source.sample(block_filter,center+float2(-d, d)).rgb)+
                 float3(source.sample(block_filter,center+float2( d, d)).rgb));
}
fragment half4 diffuse_source(Vertex in [[stage_in]], texture2d<half> source [[texture(0)]],
                              constant int2& direction [[buffer(0)]]) {
    const int2 p=int2(in.position.xy);
    if (direction.x>1) {
        const int n=direction.x;
        const float3 light=(glow_cell(source,p-int2(2,0),n)+glow_cell(source,p+int2(2,0),n)+
                           4*(glow_cell(source,p-int2(1,0),n)+glow_cell(source,p+int2(1,0),n))+
                           6*glow_cell(source,p,n))/16;
        return half4(half3(light),1);
    }
    const float3 light=(read_edge(source,p-direction*2)+read_edge(source,p+direction*2)+
                       4*(read_edge(source,p-direction)+read_edge(source,p+direction))+6*read_edge(source,p))/16;
    return half4(half3(light),1);
}
struct SurfaceSample { float2 position; float2 footprint; };
SurfaceSample surface(float2 p, float2 viewport, float angle, float2 size) {
    if (angle<.0001f) return {(p+1)*(size*.5f),size/viewport};
    const float inverse_radius=sin(angle), eye=2, aspect=viewport.y/viewport.x;
    // A rectangular image lies on a convex sphere, with its center closest to
    // the viewer. Fit the short-axis extremum using one scale: no overscan and
    // no independent axis stretching. Aspect is the physical viewport's ratio.
    const float sag=2*pow(sin(angle*aspect*.5f),2.0f)/inverse_radius;
    const float edge=eye*sin(angle*aspect)/(inverse_radius*aspect*(eye+sag));
    const float2 q=p*float2(1,aspect)*edge;
    const float squared=dot(q,q), distance=sqrt(squared);
    // Rationalized near intersection of a view ray with the sphere. This form
    // avoids cancellation as curvature approaches zero.
    const float k=inverse_radius*inverse_radius+2*inverse_radius/eye;
    const float root=sqrt(max(1-squared*k,1e-6f));
    const float denominator=1+eye*inverse_radius+root;
    const float ray=(2+eye*inverse_radius)/denominator;
    const float sine=clamp(distance*ray*inverse_radius,0.0f,.999999f);
    const float factor=distance<1e-5f ? inverse_radius/angle : asin(sine)/(angle*distance);
    const float radial=ray*inverse_radius*(1+squared*k/(root*denominator))/
                       (angle*sqrt(1-sine*sine));
    const float2 direction=distance<1e-5f ? float2(0) : q/distance;
    const float delta=radial-factor;
    // Full Jacobian: both source coordinates vary along both output axes.
    // Include cross derivatives when filtering curved beams and phosphors.
    const float cross=delta*direction.x*direction.y;
    const float2 diagonal=factor+delta*direction*direction;
    const float2 footprint=edge*size*
        float2((abs(diagonal.x)+abs(cross))/viewport.x,
               (abs(diagonal.y)+abs(cross))/viewport.y);
    return {(p*(factor*edge)+1)*(size*.5f),footprint};
}
float3 beam_integral(float distance,float3 signal) {
    const float3 radius=(.45f+.45f*signal)*.5f;
    const float3 t=min(abs(distance)/radius,1.0f);
    const float3 value=radius*(t+(-1+.6f*signal)*t*t*t+(.5f-.45f*signal)*t*t*t*t);
    return distance<0 ? -value : value;
}
float3 pulse_integral(float3 p) { return floor(p)*.25f+clamp(fract(p),0.0f,.25f); }
float3 edge_color(uint rgba) {
    return float3(rgba>>24,(rgba>>16)&255u,(rgba>>8)&255u)/255.0f;
}
// Decode each input plane once, before many projected beam taps reuse it.
kernel void prepare_field(device const uint* colors [[buffer(0)]],
                          device packed_float3* light [[buffer(1)]],
                          constant uint& count [[buffer(2)]],
                          uint i [[thread_position_in_grid]]) {
    if (i<count) light[i]=packed_float3(pow(edge_color(colors[i]),float3(2.22f)));
}
// Split just the tap under the moving edge. Approximate the Gaussian
// integral with a logistic CDF, normalized to the tap's original weight.
float edge_weight(float x, float split, float center, float sigma) {
    if (split<=x) return 0;
    if (split>=x+1) return 1;
    float3 t=clamp((float3(x,split,x+1)-center)/sigma,-6.0f,6.0f);
    float3 cdf=1.0f/(1.0f+exp(-1.7f*t));
    return saturate((cdf.y-cdf.x)/max(cdf.z-cdf.x,1e-6f));
}
struct FieldGrid { uint4 x, y; };
// The grid partitions a single source texel. Samples already contain
// the winning terrain, objects and color math for their own rectangle.
float4 intervals(float3 cumulative) {
    return float4(cumulative,1)-float4(0,cumulative);
}
float4 field_beam(uint4 axis, float origin, float center, float sigma) {
    if (axis.w<=2) {
        const float a=axis.w==1 ? 1.f : edge_weight(origin,origin+float(axis.x)/256,center,sigma);
        return float4(a,1-a,0,0);
    }
    float3 cdf=1;
    for (uint i=0;i+1<axis.w;++i)
        cdf[i]=edge_weight(origin,origin+float(axis[i])/256,center,sigma);
    return intervals(cdf);
}
float3 field_color(device const uint* colors, device const packed_float3* light, FieldGrid grid, uint2 p,
                   uint2 size, float4 wx, float4 wy) {
    const uint pixel=p.y*size.x+p.x, stride=size.x*size.y;
    // A single fractional scroll per axis needs at most four colors.
    // Keep the same plane order as the general parallax loop below.
    if (crt_mode && grid.x.w<=2 && grid.y.w<=2) {
        float3 v=(wx.x*wy.x)*float3(light[pixel]);
        if (grid.x.w>1) v+=(wx.y*wy.x)*float3(light[pixel+stride]);
        if (grid.y.w>1) {
            const uint second=pixel+grid.x.w*stride;
            v+=(wx.x*wy.y)*float3(light[second]);
            if (grid.x.w>1) v+=(wx.y*wy.y)*float3(light[second+stride]);
        }
        return v;
    }
    float3 result=0;
    for (uint y=0;y<grid.y.w;++y) {
        if (wy[y]<=0) continue;
        for (uint x=0;x<grid.x.w;++x) {
            if (wx[x]<=0) continue;
            const uint index=pixel+(y*grid.x.w+x)*stride;
            result+=(wx[x]*wy[y])*(crt_mode==0 ? edge_color(colors[index]) : float3(light[index]));
        }
    }
    return result;
}
struct Beam { float3 base, scanned; };
inline Beam project_beam(texture2d<half> linear, constant Uniforms& u,
                         constant uint4* edges, FieldGrid grid, device const uint* colors,
                         device const packed_float3* planes, float2 size, float2 source,
                         float2 footprint, int2 pixel,
                         bool field, bool meter) {
    const float sigma=.65f-.4f*u.sharpness;
    const float4 distances=float(pixel.x)+float4(-.5f,.5f,1.5f,2.5f)-source.x;
    float4 weights=exp(-.5f*distances*distances/(sigma*sigma));
    weights/=dot(weights,float4(1));
    // The unmodulated light covers whole rows. Integrate it over the same
    // projected pixel as the scanned beam so thin strokes keep their weight
    // as a curved or fractionally scaled image moves across display pixels.
    const float y=source.y-float(pixel.y);
    const float2 sides=saturate(.5f-float2(y,1-y)/footprint.y);
    const float3 coverage=float3(sides.x,1-sides.x-sides.y,sides.y);
    float3 beam=0, base=0;
    for (int row=-1;row<=1;++row) {
        const float distance=source.y-(float(pixel.y+row)+.5f);
        if (row!=0 && abs(distance)>=.5f+footprint.y*.5f) continue;
        float3 signal=0;
        float4 wy=0;
        if (field) wy=field_beam(grid.y,float(pixel.y+row),source.y,max(.25f,footprint.y*.5f));
        uint4 e=0;
        if (meter) {
            const uint line=uint(clamp(pixel.y+row,0,int(size.y)-1))/uint(u.edge_scale)-u.edge_start;
            if (line<u.edge_count) {
                e=edges[2*line];
                // Command and readout columns are farther apart than the beam.
                if (pixel.x+2<float(e.x)*u.edge_scale || pixel.x-1>=float(e.x+1)*u.edge_scale)
                    e=edges[2*line+1];
            }
        }
        for (int tap=0;tap<4;++tap) {
            const int2 pos=pixel+int2(tap-1,row);
            float3 color;
            if (field) {
                const float4 wx=field_beam(grid.x,float(pos.x),source.x,max(sigma,footprint.x*.5f));
                const uint2 sample=uint2(clamp(pos,int2(0),int2(size)-1));
                color=field_color(colors,planes,grid,sample,uint2(size),wx,wy);
            } else if (supersampled) {
                // Resolve detail inside the current tap. Clamping at texel
                // centers keeps replicated text and sprites identical to 1×.
                constexpr sampler hd(coord::pixel,address::clamp_to_edge,filter::linear);
                const float2 origin=float2(pos)*u.raster_scale;
                const float2 sample=clamp(source*u.raster_scale,origin+.5f,origin+u.raster_scale-.5f);
                color=float3(linear.sample(hd,sample).rgb);
            } else color=read_edge(linear,pos);
            if (e.y && pos.x>=float(e.x)*u.edge_scale && pos.x<float(e.x+1)*u.edge_scale) {
                const float split=(float(e.x)+float(e.y)/256)*u.edge_scale;
                const float fill=edge_weight(float(pos.x),split,source.x,max(sigma,footprint.x*.5f));
                color=mix(pow(edge_color(e.w),float3(2.22f)),pow(edge_color(e.z),float3(2.22f)),fill);
            }
            signal+=color*weights[tap];
        }
        base+=signal*coverage[row+1];
        beam+=signal*.585f/((.45f+.45f*signal)*(.5f+.15f*signal))*
            (beam_integral(distance+footprint.y*.5f,signal)-beam_integral(distance-footprint.y*.5f,signal))/footprint.y;
    }
    return {base,beam};
}
fragment half4 present_frame(Vertex in [[stage_in]], constant Uniforms& u [[buffer(0)]],
                            constant uint4* edges [[buffer(1)]],
                            constant FieldGrid& grid [[buffer(2)]], device const uint* colors [[buffer(3)]],
                            device const packed_float3* planes [[buffer(4)]],
                            texture2d<float> raw [[texture(0)]], texture2d<half> linear [[texture(1)]],
                            texture2d<half> diffuse [[texture(2)]]) {
    const float2 local=in.position.xy-u.viewport.xy;
    if (any(local<0) || any(local>=u.viewport.zw)) return half4(0,0,0,1);
    const float2 p=local*2/u.viewport.zw-1;
    const float2 texture_size=float2(raw.get_width(),raw.get_height());
    // Field motion planes have native resolution. HD terrain and composed
    // menus carry their resolved samples in the image itself.
    const bool field=subpixel && !supersampled && (grid.x.w>1 || grid.y.w>1);
    constexpr sampler bilinear(coord::normalized,address::clamp_to_edge,filter::linear);
    if (crt_mode==0) {
        const float2 size=texture_size;
        // Keep unfiltered movies smooth and game pixels sharp.
        const uint2 texel=uint2(local*size/u.viewport.zw);
        float3 rgb;
        if (field) {
            // Pin both ends to the same physical pixels as nearest scaling.
            // At a fractional zoom adjacent texels need not be equally wide.
            const float2 scale=u.viewport.zw/size;
            const float2 lo=ceil(u.viewport.xy+float2(texel)*scale-.5f);
            const float2 hi=ceil(u.viewport.xy+(float2(texel)+1)*scale-.5f);
            const float2 start=lo-in.position.xy+.5f, step=(hi-lo)/256;
            const float4 wx=intervals(saturate(start.x+step.x*float3(grid.x.xyz)));
            const float4 wy=intervals(saturate(start.y+step.y*float3(grid.y.xyz)));
            rgb=field_color(colors,planes,grid,texel,uint2(size),wx,wy);
        } else if ((raw.get_width()==320 && raw.get_height()==240) ||
                   (raw.get_width()==1280 && raw.get_height()==960)) {
            rgb=native_rgb(raw.sample(bilinear,local/u.viewport.zw));
        } else rgb=native_rgb(raw.read(texel));
        if (subpixel && u.edge_count) {
            const uint2 cell=texel/uint(u.edge_scale);
            const uint row=cell.y-u.edge_start;
            uint4 e=0;
            if (row<u.edge_count) {
                e=edges[2*row];
                if (e.x!=cell.x) e=edges[2*row+1];
            }
            if (e.y && cell.x==e.x) {
                // Match nearest sampling at both ends, including fractional
                // viewport scales. Only one physical pixel can be partial.
                const float scale=u.viewport.z*u.edge_scale/size.x;
                const float2 bounds=ceil(u.viewport.x+float2(e.x,e.x+1)*scale-.5f);
                const float split=mix(bounds.x,bounds.y,float(e.y)/256);
                rgb=mix(edge_color(e.w),edge_color(e.z),saturate(split-in.position.x+.5f));
            }
        }
        return half4(half3(decode_srgb(rgb)),1);
    }
    // Beam, grille, motion boundaries and curvature live in the original
    // raster. Terrain detail can change without moving any of these.
    const float2 size=supersampled ? texture_size/u.raster_scale : texture_size;
    const auto projected=surface(p,u.viewport.zw,u.curvature,size);
    const float2 source=projected.position;
    const float2 footprint=max(projected.footprint,1e-5f);
    const float2 edge=clamp(min(source,size-source)/footprint+.5f,0.0f,1.0f);
    const float border=edge.x*edge.y;
    if (border==0) return half4(0,0,0,1);
    const int2 pixel=int2(floor(source-float2(.5f,0)));
    // A curved beam may reach either adjacent row. Resolve meters only
    // within that expanded band, in logical coordinates after projection.
    const bool meter=subpixel && u.edge_count &&
        max(pixel.y+1,0)>=int(float(u.edge_start)*u.edge_scale) &&
        min(pixel.y-1,int(size.y)-1)<int(float(u.edge_start+u.edge_count)*u.edge_scale);
    // A diagonal pan commonly cuts each axis once. Give the same integral
    // fixed plane counts so Metal can remove the general parallax loop and
    // the per-tap meter tests. Keep both actual split positions.
    const FieldGrid single={uint4(grid.x.xyz,2),uint4(grid.y.xyz,2)};
    const Beam beam=field && grid.x.w==2 && grid.y.w==2 && !meter ?
        project_beam(linear,u,edges,single,colors,planes,size,source,footprint,pixel,true,false) :
        field||meter ?
        project_beam(linear,u,edges,grid,colors,planes,size,source,footprint,pixel,field,meter) :
        project_beam(linear,u,edges,grid,colors,planes,size,source,footprint,pixel,false,false);
    const float scan=u.detail*u.scanlines*(crt_mode==1 ? .25f : 1.0f);
    // Keep pitch and RGB phase locked to the central game image. Additional
    // scenery continues the grille on both sides, even during live resizing.
    const float span=u.grille_width>0 ? u.grille_width : size.x;
    const float triads=480/u.phosphor_size, width=footprint.x*triads/span;
    // Integrate each phosphor over this pixel's footprint; fade unresolved color
    // stripes towards their mean rather than letting them alias into broad bands.
    const float mask=u.detail*u.phosphor_strength*(crt_mode==1 ? .22f : 1.0f)*smoothstep(2.0f,4.0f,1/width);
    const float3 phase=(source.x-(size.x-span)*.5f)*triads/span-float3(.5f,1.5f,2.5f)/3+.125f;
    const float3 grille=(pulse_integral(phase+width*.5f)-pulse_integral(phase-width*.5f))/width;
    const float coverage=(1-.415f*scan)*(1-.75f*mask);
    float3 light=mix(beam.base,beam.scanned,scan)*mix(float3(1),grille,mask);
    if (u.glow>0)
        light=mix(light,float3(diffuse.sample(bilinear,source/size).rgb)*coverage,u.glow);
    if (crt_mode==2) {
        const float peak=max(light.r,max(light.g,light.b));
        light*=min(u.brightness/coverage,u.headroom/max(peak,.00001f));
    } else {
        const float peak=max(light.r,max(light.g,light.b));
        light*=u.brightness/(coverage+(1-coverage)*peak*u.brightness);
        light=decode_srgb(pow(clamp(light,0.0f,1.0f),float3(1/2.2f)));
    }
    return half4(half3(light*border),1);
}
