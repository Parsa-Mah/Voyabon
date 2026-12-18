#include "voyabon/render2d/mobile.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace voyabon::render2d {
namespace {

bool finitePoint(Vec2 point) {
    return std::isfinite(point.x) && std::isfinite(point.y);
}

std::optional<Vec2> mapPhysicalPointToVirtual(Vec2 physicalPoint, const CompositeLayout& layout) {
    if (!layout.valid() || !finitePoint(physicalPoint)) {
        return std::nullopt;
    }
    if (!layout.viewport.contains(physicalPoint)) {
        return std::nullopt;
    }
    return Vec2{(physicalPoint.x - layout.viewport.x) / layout.scale,
                (physicalPoint.y - layout.viewport.y) / layout.scale};
}

}  // namespace

MobileOrientation mobileOrientationForSize(std::uint32_t width, std::uint32_t height) {
    return width >= height ? MobileOrientation::Landscape : MobileOrientation::Portrait;
}

MobileProfile mobileProfile(QualityTier tier, MobileOrientation orientation) {
    MobileProfile profile;
    profile.qualityTier = tier;
    profile.orientation = orientation;
    std::uint32_t landscapeWidth = 480;
    std::uint32_t landscapeHeight = 270;
    switch (tier) {
        case QualityTier::Low:
            landscapeWidth = 480;
            landscapeHeight = 270;
            break;
        case QualityTier::Medium:
            landscapeWidth = 640;
            landscapeHeight = 360;
            break;
        case QualityTier::High:
            landscapeWidth = 960;
            landscapeHeight = 540;
            break;
    }
    if (orientation == MobileOrientation::Portrait) {
        profile.virtualWidth = landscapeHeight;
        profile.virtualHeight = landscapeWidth;
    } else {
        profile.virtualWidth = landscapeWidth;
        profile.virtualHeight = landscapeHeight;
    }
    profile.maxForwardLights = maxForwardLights(tier);
    profile.postProcessing = false;
    profile.lighting.qualityTier = tier;
    profile.lighting.ambientColor = kDefaultAmbientLight;
    return profile;
}

std::optional<Rect> safeAreaRect(std::uint32_t outputWidth, std::uint32_t outputHeight,
                                 const SafeAreaInsets& insets) {
    if (outputWidth == 0 || outputHeight == 0) {
        return std::nullopt;
    }
    const std::uint64_t horizontal = static_cast<std::uint64_t>(insets.left) + insets.right;
    const std::uint64_t vertical = static_cast<std::uint64_t>(insets.top) + insets.bottom;
    if (horizontal >= outputWidth || vertical >= outputHeight) {
        return std::nullopt;
    }
    return Rect{static_cast<float>(insets.left), static_cast<float>(insets.top),
                static_cast<float>(outputWidth - horizontal),
                static_cast<float>(outputHeight - vertical)};
}

std::optional<SafeAreaInsets> safeAreaInsetsFromWindowRect(int windowWidth, int windowHeight,
                                                           int safeX, int safeY, int safeWidth,
                                                           int safeHeight,
                                                           std::uint32_t outputWidth,
                                                           std::uint32_t outputHeight) {
    if (windowWidth <= 0 || windowHeight <= 0 || outputWidth == 0 || outputHeight == 0 ||
        safeWidth <= 0 || safeHeight <= 0) {
        return std::nullopt;
    }
    const std::int64_t clampedX = std::clamp<std::int64_t>(safeX, 0, windowWidth);
    const std::int64_t clampedY = std::clamp<std::int64_t>(safeY, 0, windowHeight);
    const std::int64_t safeRight =
        std::clamp<std::int64_t>(static_cast<std::int64_t>(safeX) + safeWidth, 0, windowWidth);
    const std::int64_t safeBottom =
        std::clamp<std::int64_t>(static_cast<std::int64_t>(safeY) + safeHeight, 0, windowHeight);
    if (safeRight <= clampedX || safeBottom <= clampedY) {
        return std::nullopt;
    }

    const auto scaleEdge = [](std::int64_t value, std::int64_t extent,
                              std::uint32_t output) -> std::uint32_t {
        const double physical =
            static_cast<double>(value) * static_cast<double>(output) / static_cast<double>(extent);
        const long rounded = std::lround(physical);
        return static_cast<std::uint32_t>(std::clamp<long>(rounded, 0, output));
    };

    const std::uint32_t pixelLeft = scaleEdge(clampedX, windowWidth, outputWidth);
    const std::uint32_t pixelRight = scaleEdge(safeRight, windowWidth, outputWidth);
    const std::uint32_t pixelTop = scaleEdge(clampedY, windowHeight, outputHeight);
    const std::uint32_t pixelBottom = scaleEdge(safeBottom, windowHeight, outputHeight);
    if (pixelRight <= pixelLeft || pixelBottom <= pixelTop) {
        return std::nullopt;
    }

    SafeAreaInsets insets;
    insets.left = pixelLeft;
    insets.top = pixelTop;
    insets.right = outputWidth - pixelRight;
    insets.bottom = outputHeight - pixelBottom;
    return insets;
}

CompositeLayout computeMobileCompositeLayout(std::uint32_t outputWidth, std::uint32_t outputHeight,
                                             const SafeAreaInsets& insets,
                                             std::uint32_t virtualWidth,
                                             std::uint32_t virtualHeight) {
    const auto safe = safeAreaRect(outputWidth, outputHeight, insets);
    if (!safe.has_value()) {
        return {};
    }
    const auto safeX = static_cast<std::uint32_t>(safe->x);
    const auto safeY = static_cast<std::uint32_t>(safe->y);
    const auto safeWidth = static_cast<std::uint32_t>(safe->width);
    const auto safeHeight = static_cast<std::uint32_t>(safe->height);
    CompositeLayout layout =
        computeCompositeLayout(safeWidth, safeHeight, virtualWidth, virtualHeight);
    if (!layout.valid()) {
        return {};
    }
    layout.viewport.x += static_cast<float>(safeX);
    layout.viewport.y += static_cast<float>(safeY);
    layout.outputWidth = outputWidth;
    layout.outputHeight = outputHeight;
    return layout;
}

std::optional<Vec2> mapLogicalPointToVirtual(Vec2 logicalPoint, std::uint32_t logicalWidth,
                                             std::uint32_t logicalHeight,
                                             const CompositeLayout& layout) {
    if (!layout.valid() || logicalWidth == 0 || logicalHeight == 0 || !finitePoint(logicalPoint)) {
        return std::nullopt;
    }
    const double physicalX = static_cast<double>(logicalPoint.x) *
                             static_cast<double>(layout.outputWidth) /
                             static_cast<double>(logicalWidth);
    const double physicalY = static_cast<double>(logicalPoint.y) *
                             static_cast<double>(layout.outputHeight) /
                             static_cast<double>(logicalHeight);
    if (!std::isfinite(physicalX) || !std::isfinite(physicalY)) {
        return std::nullopt;
    }
    return mapPhysicalPointToVirtual(
        Vec2{static_cast<float>(physicalX), static_cast<float>(physicalY)}, layout);
}

std::optional<Vec2> mapNormalizedPointToVirtual(Vec2 normalizedPoint,
                                                const CompositeLayout& layout) {
    if (!layout.valid() || !finitePoint(normalizedPoint)) {
        return std::nullopt;
    }
    const double physicalX =
        static_cast<double>(normalizedPoint.x) * static_cast<double>(layout.outputWidth);
    const double physicalY =
        static_cast<double>(normalizedPoint.y) * static_cast<double>(layout.outputHeight);
    if (!std::isfinite(physicalX) || !std::isfinite(physicalY)) {
        return std::nullopt;
    }
    return mapPhysicalPointToVirtual(
        Vec2{static_cast<float>(physicalX), static_cast<float>(physicalY)}, layout);
}

TextureFormat selectMobileTextureFormat(bool astcSupported, bool preferAstc) {
    return astcSupported && preferAstc ? TextureFormat::ASTC4x4 : TextureFormat::RGBA8;
}

MobileLifecycleState MobileLifecycle::state() const noexcept {
    return static_cast<MobileLifecycleState>(state_.load(std::memory_order_acquire));
}

void MobileLifecycle::onWillEnterBackground() noexcept {
    std::uint8_t expected = static_cast<std::uint8_t>(MobileLifecycleState::Foreground);
    state_.compare_exchange_strong(expected,
                                   static_cast<std::uint8_t>(MobileLifecycleState::Background),
                                   std::memory_order_acq_rel);
}

void MobileLifecycle::onWillEnterForeground() noexcept {
    std::uint8_t expected = static_cast<std::uint8_t>(MobileLifecycleState::Background);
    state_.compare_exchange_strong(expected,
                                   static_cast<std::uint8_t>(MobileLifecycleState::Foreground),
                                   std::memory_order_acq_rel);
}

void MobileLifecycle::onDidEnterForeground() noexcept {
    onWillEnterForeground();
}

void MobileLifecycle::onLowMemory() noexcept {
    release_.store(true, std::memory_order_release);
}

void MobileLifecycle::onTerminating() noexcept {
    state_.store(static_cast<std::uint8_t>(MobileLifecycleState::Terminated),
                 std::memory_order_release);
}

bool MobileLifecycle::consumeResourceRelease() noexcept {
    return release_.exchange(false, std::memory_order_acq_rel);
}

}  // namespace voyabon::render2d
