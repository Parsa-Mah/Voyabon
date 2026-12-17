// voyabon-render2d - pixel-perfect composite layout.
//
// Maps a virtual-resolution scene target into the physical output (swapchain)
// with integer scaling and centered letterbox/pillarbox bars. When the output
// is smaller than the virtual resolution we fall back to fractional scaling
// with nearest sampling (no integer scale is possible).
#pragma once

#include <cstdint>

#include "voyabon/render2d/types.hpp"

namespace voyabon::render2d {

struct CompositeLayout {
    /// Physical output size in pixels after DPI conversion.
    std::uint32_t outputWidth = 0;
    std::uint32_t outputHeight = 0;
    /// Virtual scene target size in pixels.
    std::uint32_t virtualWidth = 0;
    std::uint32_t virtualHeight = 0;
    /// Destination rectangle of the scene target in physical output pixels.
    Rect viewport;
    /// Physical pixels per virtual pixel (uniform on both axes).
    float scale = 0.0f;
    /// True when `scale` is an integer >= 1 (pixel-perfect upscale path).
    bool integerScale = false;
    /// True when the output is smaller than the virtual resolution on at least
    /// one axis and a fractional nearest-sampled downscale is required.
    bool downscaled = false;

    bool valid() const {
        return outputWidth > 0 && outputHeight > 0 && virtualWidth > 0 && virtualHeight > 0 &&
               viewport.valid() && scale > 0.0f;
    }
};

/// Computes the composite layout for a logical output size (points) converted
/// to physical pixels with `dpiScale`. Pass `dpiScale = 1.0f` when the output
/// dimensions are already physical pixels (for example a swapchain texture).
/// Invalid inputs return an invalid layout (zero viewport and scale).
CompositeLayout computeCompositeLayout(std::uint32_t outputWidth, std::uint32_t outputHeight,
                                       std::uint32_t virtualWidth, std::uint32_t virtualHeight,
                                       float dpiScale = 1.0f);

}  // namespace voyabon::render2d
