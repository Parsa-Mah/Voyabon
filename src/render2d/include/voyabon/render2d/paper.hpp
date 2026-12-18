// voyabon-render2d - M8.4 paper-tier profile: materials, forward lighting, and
// quality tiers.
//
// Paper mode is a profile of the same renderer, not a separate engine. It adds
// masked/lit material behavior, optional normal maps on Lit sprites, forward
// 2D lights (point and global), and Low/Medium/High quality tiers. Public
// headers stay SDL-free and game state stays untouched.
#pragma once

#include <array>
#include <cstdint>

#include "voyabon/render2d/draw_list.hpp"

namespace voyabon::render2d {

/// Tiers are renderer configuration, not separate renderers.
/// - Low: forward lighting disabled (baked/unlit pixel path), 0 forward lights.
/// - Medium: forward normal-mapped lighting with up to 4 lights (paper default).
/// - High: forward normal-mapped lighting with up to 8 lights; tier-2 shaped
///   lights/shadows/lightmaps and post-processing remain future quality work.
enum class QualityTier : std::uint8_t { Low = 0, Medium = 1, High = 2 };

inline constexpr std::uint32_t kMaxForwardLights = 8;
/// Masked/cutout alpha test threshold: sample alpha * tint alpha below this
/// value is discarded.
inline constexpr float kMaskedAlphaCutoff = 0.5f;
inline constexpr Color kDefaultAmbientLight = Color::rgba(64, 64, 64, 255);

std::uint32_t maxForwardLights(QualityTier tier);
const char* qualityTierName(QualityTier tier);

struct LightingSettings {
    QualityTier qualityTier = QualityTier::Medium;
    /// Baseline added to Lit sprites (RGBA8, RGB used). Ignored by Unlit,
    /// Masked, and Translucent materials.
    Color ambientColor = kDefaultAmbientLight;
};

/// A validated light converted to virtual-screen pixels for the forward pass.
/// `global` lights add color/intensity uniformly and ignore position/radius;
/// point lights (global == false) use radius falloff and the sprite normal.
struct ForwardLight {
    Vec2 screenPosition;
    float radius = 0.0f;
    Color color = Color::white();
    float intensity = 1.0f;
    bool global = false;
};

struct LightingDesc {
    QualityTier qualityTier = QualityTier::Medium;
    Color ambientColor = kDefaultAmbientLight;
    std::uint32_t lightCount = 0;
    std::array<ForwardLight, kMaxForwardLights> lights{};
    bool enabled = false;

    bool valid() const;
};

struct LightingStats {
    QualityTier qualityTier = QualityTier::Medium;
    std::uint32_t inputLightCount = 0;
    std::uint32_t activeLightCount = 0;
    std::uint32_t droppedLightCount = 0;
    std::uint32_t ignoredLightCount = 0;
    bool forwardLightingEnabled = false;
};

/// Validates, caps by tier, converts light positions from world to virtual
/// screen pixels, and packs the forward-light descriptor. Unsupported kinds
/// (Spot, Sprite, Freeform) and invalid records are ignored; valid lights past
/// the tier cap are dropped deterministically in list order.
LightingDesc prepareLighting(const DrawList& list, const Camera2D& camera,
                             const LightingSettings& settings, LightingStats* stats = nullptr);

}  // namespace voyabon::render2d
