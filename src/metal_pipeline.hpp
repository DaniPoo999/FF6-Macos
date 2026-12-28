#pragma once
#import <Metal/Metal.h>
#include "presentation.hpp"
#include "ff6/video.hpp"
#include <filesystem>
#include <span>

// Objective-C++ only. The game core never includes this header.
namespace presentation {
struct MetalFrame {
    id<MTLTexture> raw, linear, blur, diffuse;
    std::uint64_t generation{};
    bool prepared{}, diffused{};
    id<MTLBuffer> field_colors{};
    ff6::FieldGrid field_grid{};
};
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
                std::span<const ff6::HorizontalEdgeRow> edges = {}) const;
  private:
    id<MTLRenderPipelineState> prepare_, diffuse_;
    std::array<std::array<id<MTLRenderPipelineState>,2>,3> present_;
};
} // namespace presentation
