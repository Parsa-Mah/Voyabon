#include "voyabon/render2d/composite_layout.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace voyabon::render2d {

CompositeLayout computeCompositeLayout(std::uint32_t outputWidth, std::uint32_t outputHeight,
                                       std::uint32_t virtualWidth, std::uint32_t virtualHeight,
                                       float dpiScale) {
    CompositeLayout layout;
    if (outputWidth == 0 || outputHeight == 0 || virtualWidth == 0 || virtualHeight == 0 ||
        !std::isfinite(dpiScale) || dpiScale <= 0.0f) {
        return layout;
    }

    constexpr double kMaxUint32 = static_cast<double>(std::numeric_limits<std::uint32_t>::max());
    const double physicalWidth = static_cast<double>(outputWidth) * static_cast<double>(dpiScale);
    const double physicalHeight = static_cast<double>(outputHeight) * static_cast<double>(dpiScale);
    if (!std::isfinite(physicalWidth) || !std::isfinite(physicalHeight) || physicalWidth < 1.0 ||
        physicalHeight < 1.0 || physicalWidth > kMaxUint32 || physicalHeight > kMaxUint32) {
        return layout;
    }

    const auto physicalW = static_cast<std::uint64_t>(std::llround(physicalWidth));
    const auto physicalH = static_cast<std::uint64_t>(std::llround(physicalHeight));
    if (physicalW == 0 || physicalH == 0) {
        return layout;
    }

    layout.outputWidth = static_cast<std::uint32_t>(physicalW);
    layout.outputHeight = static_cast<std::uint32_t>(physicalH);
    layout.virtualWidth = virtualWidth;
    layout.virtualHeight = virtualHeight;

    std::uint64_t viewportWidth = 0;
    std::uint64_t viewportHeight = 0;
    if (physicalW >= virtualWidth && physicalH >= virtualHeight) {
        const std::uint64_t scale = std::min(physicalW / virtualWidth, physicalH / virtualHeight);
        layout.scale = static_cast<float>(scale);
        layout.integerScale = true;
        viewportWidth = static_cast<std::uint64_t>(virtualWidth) * scale;
        viewportHeight = static_cast<std::uint64_t>(virtualHeight) * scale;
    } else {
        // Fractional nearest fallback below the virtual resolution. Integer
        // arithmetic keeps the limiting edge exact and the other axis inside
        // the output bounds.
        layout.downscaled = true;
        layout.integerScale = false;
        if (physicalW * static_cast<std::uint64_t>(virtualHeight) <=
            physicalH * static_cast<std::uint64_t>(virtualWidth)) {
            viewportWidth = physicalW;
            viewportHeight =
                std::max<std::uint64_t>(1, physicalW * static_cast<std::uint64_t>(virtualHeight) /
                                               static_cast<std::uint64_t>(virtualWidth));
            layout.scale = static_cast<float>(physicalW) / static_cast<float>(virtualWidth);
        } else {
            viewportHeight = physicalH;
            viewportWidth =
                std::max<std::uint64_t>(1, physicalH * static_cast<std::uint64_t>(virtualWidth) /
                                               static_cast<std::uint64_t>(virtualHeight));
            layout.scale = static_cast<float>(physicalH) / static_cast<float>(virtualHeight);
        }
    }

    const std::uint64_t offsetX = (physicalW - viewportWidth) / 2;
    const std::uint64_t offsetY = (physicalH - viewportHeight) / 2;
    layout.viewport = {static_cast<float>(offsetX), static_cast<float>(offsetY),
                       static_cast<float>(viewportWidth), static_cast<float>(viewportHeight)};
    return layout;
}

}  // namespace voyabon::render2d
