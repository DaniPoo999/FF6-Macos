#include "metal_pipeline.hpp"
#include <algorithm>
#include <bit>
#include <cstring>
#include <stdexcept>

namespace presentation {
namespace {
id<MTLRenderPipelineState> pipeline(id<MTLDevice> device, id<MTLLibrary> library,
                                  NSString* fragment, int mode = -1, bool supersampled = false,
                                  bool subpixel = true) {
    MTLRenderPipelineDescriptor* description = [MTLRenderPipelineDescriptor new];
    description.vertexFunction = [library newFunctionWithName:@"fullscreen"];
    NSError* error = nil;
    if (mode < 0) description.fragmentFunction = [library newFunctionWithName:fragment];
    else {
        auto* values = [MTLFunctionConstantValues new];
        auto selected = static_cast<std::uint32_t>(mode);
        [values setConstantValue:&selected type:MTLDataTypeUInt atIndex:0];
        [values setConstantValue:&supersampled type:MTLDataTypeBool atIndex:1];
        [values setConstantValue:&subpixel type:MTLDataTypeBool atIndex:2];
        description.fragmentFunction = [library newFunctionWithName:fragment constantValues:values error:&error];
    }
    description.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA16Float;
    if ([fragment isEqualToString:@"present_notice"]) {
        auto* color = description.colorAttachments[0];
        color.blendingEnabled = YES;
        color.sourceRGBBlendFactor = color.sourceAlphaBlendFactor = MTLBlendFactorOne;
        color.destinationRGBBlendFactor = color.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
    }
    if (!description.vertexFunction || !description.fragmentFunction)
        throw std::runtime_error("CRT shader library is missing a required function");
    id<MTLRenderPipelineState> result = [device newRenderPipelineStateWithDescriptor:description error:&error];
    if (!result) throw std::runtime_error(error ? error.localizedDescription.UTF8String : "Metal pipeline failed");
    return result;
}
id<MTLRenderCommandEncoder> encoder(id<MTLCommandBuffer> commands, id<MTLTexture> target) {
    MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = target;
    pass.colorAttachments[0].loadAction = MTLLoadActionDontCare;
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    id<MTLRenderCommandEncoder> result = [commands renderCommandEncoderWithDescriptor:pass];
    if (!result) throw std::runtime_error("Cannot encode CRT render pass");
    return result;
}
}
MetalPipeline::MetalPipeline(const std::filesystem::path& path) {
    device = MTLCreateSystemDefaultDevice();
    if (!device) throw std::runtime_error("Metal is unavailable");
    queue = [device newCommandQueue];
    if (!queue) throw std::runtime_error("Cannot create Metal command queue");
    NSError* error = nil;
    NSURL* url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:path.c_str()]];
    id<MTLLibrary> library = [device newLibraryWithURL:url error:&error];
    if (!library) throw std::runtime_error(error ? error.localizedDescription.UTF8String : "Cannot load CRT shaders");
    prepare_ = pipeline(device, library, @"prepare_source");
    diffuse_ = pipeline(device, library, @"diffuse_source");
    // The curvature probe also opens older libraries for image comparisons.
    if ([library.functionNames containsObject:@"present_notice"])
        notice_ = pipeline(device, library, @"present_notice");
    if (auto function = [library newFunctionWithName:@"prepare_field"]) {
        prepare_field_ = [device newComputePipelineStateWithFunction:function error:&error];
        if (!prepare_field_) throw std::runtime_error(error ? error.localizedDescription.UTF8String : "Cannot prepare field light");
    }
    // Compile once. Most CRT frames (including composed menus) have no
    // fractional meter or field planes to resolve at each beam tap.
    for (unsigned mode=0;mode<3;++mode) {
        for (unsigned hd=0;hd<=(mode ? 1U : 0U);++hd) {
            auto& variants = present_[mode][hd];
            variants.subpixel = pipeline(device,library,@"present_frame",static_cast<int>(mode),hd!=0);
            variants.standard = mode ? pipeline(device,library,@"present_frame",static_cast<int>(mode),hd!=0,false)
                                     : variants.subpixel;
        }
    }
}
MetalFrame MetalPipeline::make_frame(unsigned width, unsigned height) const {
    MTLTextureDescriptor* raw = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                width:width height:height mipmapped:NO];
    raw.storageMode = MTLStorageModeShared;
    raw.usage = MTLTextureUsageShaderRead;
    MTLTextureDescriptor* linear = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float
                                   width:width height:height mipmapped:NO];
    linear.storageMode = MTLStorageModePrivate;
    linear.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    // Keep the full linear source for the beam, but diffuse light at the
    // original pitch. This also avoids two large 4× intermediate textures.
    const unsigned scale = raster_scale(height);
    if (width % scale) throw std::invalid_argument("Incomplete CRT source cell");
    auto* signal = [device newTextureWithDescriptor:linear];
    linear.width = width / scale;
    linear.height = height / scale;
    MetalFrame result{[device newTextureWithDescriptor:raw], signal,
                      [device newTextureWithDescriptor:linear], [device newTextureWithDescriptor:linear]};
    if (!result.raw || !result.linear || !result.blur || !result.diffuse) throw std::runtime_error("Cannot allocate CRT source textures");
    return result;
}
void MetalPipeline::upload(MetalFrame& frame, std::span<const std::uint32_t> pixels,
                           std::uint64_t generation, const ff6::FieldSamples* field) const {
    const auto width = frame.raw.width, height = frame.raw.height;
    if (pixels.size() != width*height) throw std::invalid_argument("Incorrect CRT frame size");
    if (frame.generation == generation) return;
    frame.field_grid = {};
    if (field) {
        const auto valid = [](const ff6::FieldGrid::Axis& axis) {
            unsigned last = 0;
            for (unsigned i = 0; i < 3; ++i) {
                if (i + 1 < axis[3]) {
                    if (axis[i] <= last || axis[i] >= 256) return false;
                    last = axis[i];
                } else if (axis[i] != 256) return false;
            }
            return axis[3] >= 1 && axis[3] <= 4;
        };
        if (!valid(field->grid.x) || !valid(field->grid.y) ||
            field->colors.size() != pixels.size() * field->grid.count())
            throw std::invalid_argument("Invalid field samples");
        const auto bytes = field->colors.size() * sizeof(std::uint32_t);
        if (frame.field_colors.length < bytes)
            frame.field_colors = [device newBufferWithLength:bytes options:MTLResourceStorageModeShared];
        if (!frame.field_colors) throw std::runtime_error("Cannot allocate field samples");
        std::memcpy(frame.field_colors.contents, field->colors.data(), bytes);
        frame.field_grid = field->grid;
    }
    // The native words are 0xRRGGBBAA. Let the input shader select RGB
    // from the little-endian bytes instead of staging a second HD image.
    static_assert(std::endian::native == std::endian::little);
    [frame.raw replaceRegion:MTLRegionMake2D(0,0,width,height) mipmapLevel:0
                  withBytes:pixels.data() bytesPerRow:width*sizeof(std::uint32_t)];
    frame.generation = generation;
    frame.prepared = false;
    frame.diffused = false;
}
void MetalPipeline::encode(id<MTLCommandBuffer> commands, MetalFrame& frame,
                           id<MTLTexture> output, const Uniforms& uniforms,
                           std::span<const ff6::HorizontalEdgeRow> edges, MetalNotice notice) const {
    static_assert(sizeof(ff6::HorizontalEdgeRow) == 32);
    if (notice.mask && !notice_) throw std::runtime_error("Missing Metal notice shader");
    if (!edges.empty() && frame.raw.height % edges.size() != 0)
        throw std::invalid_argument("Invalid subpixel edge dimensions");
    auto params = uniforms;
    // Nearest output addresses texels. The CRT beam addresses logical rows.
    const auto rows = params.mode ? frame.diffuse.height : frame.raw.height;
    if (params.mode && (params.raster_scale != static_cast<float>(frame.raw.height / rows) ||
                        (!edges.empty() && rows % edges.size() != 0)))
        throw std::invalid_argument("Mismatched CRT raster scale");
    params.edge_scale = edges.empty() ? 0.F : static_cast<float>(rows / edges.size());
    // Send only the occupied band so two meters per row fit Metal's
    // inline argument buffer even with a high-resolution battlefield.
    const ff6::HorizontalEdgeRow none{};
    params.edge_start = 0;
    while (!edges.empty() && edges.front() == none) {
        ++params.edge_start;
        edges = edges.subspan(1);
    }
    while (!edges.empty() && edges.back() == none) edges = edges.first(edges.size()-1);
    if (edges.size_bytes() >= 4096) throw std::invalid_argument("Invalid meter band");
    params.edge_count = static_cast<std::uint32_t>(edges.size());
    if (edges.empty()) edges = {&none, 1};
    const bool motion = frame.field_grid.count() > 1;
    const bool decode_field = prepare_field_ && params.mode && motion && params.raster_scale == 1;
    if (uniforms.mode != 0 && !frame.prepared) {
        // Share the lifetime of the linear source, including a retained
        // frame switching from unfiltered to CRT. The input buffer can be
        // larger than the current grid. Decode only this generation's planes.
        if (decode_field) {
            const auto samples = frame.raw.width * frame.raw.height * frame.field_grid.count();
            if (samples > UINT32_MAX) throw std::invalid_argument("Field grid too large");
            const auto count = static_cast<std::uint32_t>(samples);
            const NSUInteger bytes = samples * 3 * sizeof(float); // Metal packed_float3
            if (frame.field_light.length < bytes)
                frame.field_light = [device newBufferWithLength:bytes options:MTLResourceStorageModePrivate];
            if (!frame.field_light) throw std::runtime_error("Cannot allocate field light");
            auto decode = [commands computeCommandEncoder];
            if (!decode) throw std::runtime_error("Cannot encode field light");
            [decode setComputePipelineState:prepare_field_];
            [decode setBuffer:frame.field_colors offset:0 atIndex:0];
            [decode setBuffer:frame.field_light offset:0 atIndex:1];
            [decode setBytes:&count length:sizeof(count) atIndex:2];
            const NSUInteger n = prepare_field_.threadExecutionWidth;
            [decode dispatchThreadgroups:MTLSizeMake((count+n-1)/n,1,1) threadsPerThreadgroup:MTLSizeMake(n,1,1)];
            [decode endEncoding];
        }
        auto prepare = encoder(commands, frame.linear);
        [prepare setRenderPipelineState:prepare_];
        [prepare setFragmentTexture:frame.raw atIndex:0];
        [prepare drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [prepare endEncoding];
        frame.prepared = true;
    }
    if (uniforms.mode != 0 && params.glow > 0 && !frame.diffused) {
        for (unsigned axis=0;axis<2;++axis) {
            auto blur = encoder(commands,axis==0 ? frame.blur : frame.diffuse);
            const std::array<int,2> direction{axis==0 ? static_cast<int>(params.raster_scale) : 0,axis==1 ? 1 : 0};
            [blur setRenderPipelineState:diffuse_];
            [blur setFragmentTexture:axis==0 ? frame.linear : frame.blur atIndex:0];
            [blur setFragmentBytes:direction.data() length:sizeof(direction) atIndex:0];
            [blur drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
            [blur endEncoding];
        }
        frame.diffused = true;
    }
    auto present = encoder(commands, output);
    const bool supersampled = params.mode && params.raster_scale > 1;
    const auto& variants = present_.at(params.mode)[supersampled ? 1 : 0];
    const bool subpixel = params.edge_count != 0 || motion;
    [present setRenderPipelineState:subpixel ? variants.subpixel : variants.standard];
    [present setFragmentBytes:&params length:sizeof(params) atIndex:0];
    [present setFragmentBytes:edges.data() length:edges.size_bytes() atIndex:1];
    static_assert(sizeof(ff6::FieldGrid) == 32);
    [present setFragmentBytes:&frame.field_grid length:sizeof(frame.field_grid) atIndex:2];
    if (motion)
        [present setFragmentBuffer:frame.field_colors offset:0 atIndex:3];
    else
        [present setFragmentBytes:&none length:sizeof(none) atIndex:3];
    if (decode_field)
        [present setFragmentBuffer:frame.field_light offset:0 atIndex:4];
    else
        [present setFragmentBytes:&none length:sizeof(none) atIndex:4];
    [present setFragmentTexture:frame.raw atIndex:0];
    [present setFragmentTexture:frame.linear atIndex:1];
    [present setFragmentTexture:frame.diffuse atIndex:2];
    [present drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    // Keep host text out of the CRT filter. A resize can change the
    // drawable after a packet was queued, so clip to the acquired size.
    const NSUInteger inset = notice.inset;
    if (notice.mask && output.width > inset && output.height > inset) {
        const MTLScissorRect rect{inset, inset, std::min(notice.mask.width, output.width-inset),
                                  std::min(notice.mask.height, output.height-inset)};
        [present setScissorRect:rect];
        [present setRenderPipelineState:notice_];
        [present setFragmentTexture:notice.mask atIndex:0];
        [present setFragmentBytes:&notice.inset length:sizeof(notice.inset) atIndex:0];
        [present drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    }
    [present endEncoding];
}
} // namespace presentation
