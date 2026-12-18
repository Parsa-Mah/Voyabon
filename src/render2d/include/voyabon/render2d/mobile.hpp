// voyabon-render2d - M8.5 mobile presentation core.
//
// SDL-free helpers for the mobile path: quality-tier profiles and internal
// resolution selection, safe-area-aware composite layout, logical/normalized
// touch coordinate mapping, the ASTC/RGBA8 texture format policy, and the
// application lifecycle state machine. Public headers stay SDL-free and game
// state stays untouched.
#pragma once

#include <atomic>
#include <cstdint>
#include <optional>

#include "voyabon/render2d/composite_layout.hpp"
#include "voyabon/render2d/gpu_device.hpp"
#include "voyabon/render2d/paper.hpp"

namespace voyabon::render2d {

enum class MobileOrientation : std::uint8_t { Landscape = 0, Portrait = 1 };

/// Default mobile quality tier: pixel mode, 480x270, no forward lighting.
inline constexpr QualityTier kDefaultMobileQualityTier = QualityTier::Low;

/// Internal resolution and tier defaults for a mobile presentation profile.
/// Low = 480x270, Medium = 640x360, High = 960x540 (landscape; width/height
/// swap in portrait). Tiers remain configuration, not separate renderers.
struct MobileProfile {
    QualityTier qualityTier = kDefaultMobileQualityTier;
    MobileOrientation orientation = MobileOrientation::Landscape;
    std::uint32_t virtualWidth = 480;
    std::uint32_t virtualHeight = 270;
    std::uint32_t maxForwardLights = 0;
    bool postProcessing = false;
    LightingSettings lighting;
};

/// Landscape when width >= height, portrait otherwise.
MobileOrientation mobileOrientationForSize(std::uint32_t width, std::uint32_t height);

/// Returns the mobile profile for a quality tier and orientation.
MobileProfile mobileProfile(QualityTier tier, MobileOrientation orientation);

/// Non-negative physical-pixel insets from a display's safe area (notches,
/// rounded corners, system bars). Rendered content stays inside the safe area;
/// letterbox bars still clear the full output.
struct SafeAreaInsets {
    std::uint32_t left = 0;
    std::uint32_t top = 0;
    std::uint32_t right = 0;
    std::uint32_t bottom = 0;

    constexpr bool isZero() const { return left == 0 && top == 0 && right == 0 && bottom == 0; }
};

/// Returns the safe rectangle inside outputWidth x outputHeight (physical
/// pixels), or nullopt when either dimension is zero or the insets consume the
/// full output on either axis.
std::optional<Rect> safeAreaRect(std::uint32_t outputWidth, std::uint32_t outputHeight,
                                 const SafeAreaInsets& insets);

/// Converts a logical window-space safe-area rect (for example
/// SDL_GetWindowSafeArea) into physical-pixel insets for an output of
/// outputWidth x outputHeight. Invalid inputs or an empty safe rect return
/// nullopt; out-of-bounds rects are clamped to the window.
std::optional<SafeAreaInsets>
safeAreaInsetsFromWindowRect(int windowWidth, int windowHeight, int safeX, int safeY, int safeWidth,
                             int safeHeight, std::uint32_t outputWidth, std::uint32_t outputHeight);

/// Like computeCompositeLayout but centers/letterboxes the virtual scene inside
/// the display's safe area while the layout still describes the full output
/// size. Returns an invalid layout when output/virtual sizes are invalid or
/// the safe area is empty.
CompositeLayout computeMobileCompositeLayout(std::uint32_t outputWidth, std::uint32_t outputHeight,
                                             const SafeAreaInsets& insets,
                                             std::uint32_t virtualWidth,
                                             std::uint32_t virtualHeight);

/// Maps a window-space point in logical points (SDL mouse coordinates) to
/// virtual-scene pixels using the present frame's composite layout. Returns
/// nullopt for invalid sizes or points outside the scene viewport.
std::optional<Vec2> mapLogicalPointToVirtual(Vec2 logicalPoint, std::uint32_t logicalWidth,
                                             std::uint32_t logicalHeight,
                                             const CompositeLayout& layout);

/// Maps a normalized window-space point (SDL3 touch finger x/y in 0..1) to
/// virtual-scene pixels. Returns nullopt outside the scene viewport.
std::optional<Vec2> mapNormalizedPointToVirtual(Vec2 normalizedPoint,
                                                const CompositeLayout& layout);

/// Picks the sampled texture format for mobile content: ASTC 4x4 when the
/// backend supports it and the caller prefers compression, RGBA8 otherwise.
TextureFormat selectMobileTextureFormat(bool astcSupported, bool preferAstc = true);

/// Application lifecycle states for mobile hosts (SDL_WILL_ENTER_BACKGROUND,
/// SDL_LOW_MEMORY, SDL_TERMINATING, ...).
enum class MobileLifecycleState : std::uint8_t {
    Foreground = 0,
    Background = 1,
    Terminated = 2,
};

/// Thread-safe lifecycle state machine: OS event-watch callbacks may run
/// outside the render loop, which polls renderAllowed()/consume...().
class MobileLifecycle {
public:
    MobileLifecycle() noexcept = default;
    MobileLifecycle(const MobileLifecycle&) = delete;
    MobileLifecycle& operator=(const MobileLifecycle&) = delete;

    [[nodiscard]] MobileLifecycleState state() const noexcept;
    [[nodiscard]] bool renderAllowed() const noexcept {
        return state() == MobileLifecycleState::Foreground;
    }
    [[nodiscard]] bool terminated() const noexcept {
        return state() == MobileLifecycleState::Terminated;
    }

    /// The app is about to lose interactivity (iOS resign-active / Android pause).
    void onWillEnterBackground() noexcept;
    /// The app is returning to the foreground (SDL WILL/DID_ENTER_FOREGROUND).
    void onWillEnterForeground() noexcept;
    void onDidEnterForeground() noexcept;
    /// The OS requested memory reclamation; reported once by consumeResourceRelease().
    void onLowMemory() noexcept;
    /// The app is terminating; sticky until destruction.
    void onTerminating() noexcept;
    /// True once after an onLowMemory() request that has not been consumed yet.
    [[nodiscard]] bool consumeResourceRelease() noexcept;

private:
    std::atomic<std::uint8_t> state_{static_cast<std::uint8_t>(MobileLifecycleState::Foreground)};
    std::atomic<bool> release_{false};
};

}  // namespace voyabon::render2d
