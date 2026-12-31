#pragma once
#import <Metal/Metal.h>
#include "presentation.hpp"
#include "ff6/video.hpp"
#include <filesystem>
#include <span>
#include <string>

// Objective-C++ only. The game core never includes this header.
namespace presentation {
struct MetalFrame {
    id<MTLTexture> raw, linear, blur, diffuse;
    std::uint64_t generation{};
    bool prepared{}, diffused{};
    id<MTLBuffer> field_colors{}, field_light{};
    ff6::FieldGrid field_grid{};
};
// AppKit lays out text on the main thread. A queued frame owns immutable
// glyph coverage at the window's backing scale, independent of game pixels.
struct MetalNotice {
    id<MTLTexture> mask{};
    unsigned inset{};
    bool operator==(const MetalNotice&) const = default;
};
MetalNotice make_metal_notice(id<MTLDevice> device, const std::string& text, int width, double scale);
class MetalPipeline {
  public:
    id<MTLDevice> device;
    id<MTLCommandQueue> queue;
    explicit MetalPipeline(const std::filesystem::path& library);
    MetalFrame make_frame(unsigned width = 256, unsigned height = 224) const;
    void upload(MetalFrame& frame, std::span<const std::uint32_t> pixels,
                std::uint64_t generation, const ff6::FieldSamples* field = nullptr) const;
    void encode(id<MTLCommandBuffer> commands, MetalFrame& frame,
                id<MTLTexture> output, const Uniforms& uniforms,
                std::span<const ff6::HorizontalEdgeRow> edges = {}, MetalNotice notice = {}) const;
  private:
    id<MTLRenderPipelineState> prepare_, diffuse_, notice_;
    id<MTLComputePipelineState> prepare_field_{};
    struct Presentation {
        id<MTLRenderPipelineState> standard, subpixel;
    };
    std::array<std::array<Presentation,2>,3> present_{};
};
} // namespace presentation
