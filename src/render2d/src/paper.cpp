#include "voyabon/render2d/paper.hpp"

#include <cmath>

namespace voyabon::render2d {
namespace {

bool finiteVec(Vec2 value) {
    return std::isfinite(value.x) && std::isfinite(value.y);
}

}  // namespace

std::uint32_t maxForwardLights(QualityTier tier) {
    switch (tier) {
        case QualityTier::Low:
            return 0;
        case QualityTier::Medium:
            return 4;
        case QualityTier::High:
            return 8;
    }
    return 0;
}

const char* qualityTierName(QualityTier tier) {
    switch (tier) {
        case QualityTier::Low:
            return "low";
        case QualityTier::Medium:
            return "medium";
        case QualityTier::High:
            return "high";
    }
    return "unknown";
}

bool LightingDesc::valid() const {
    if (lightCount > kMaxForwardLights) {
        return false;
    }
    for (std::uint32_t index = 0; index < lightCount; ++index) {
        const ForwardLight& light = lights[index];
        if (!finiteVec(light.screenPosition) || !std::isfinite(light.radius) ||
            light.radius < 0.0f || !std::isfinite(light.intensity) || light.intensity < 0.0f) {
            return false;
        }
        if (!light.global && light.radius <= 0.0f) {
            return false;
        }
    }
    return true;
}

LightingDesc prepareLighting(const DrawList& list, const Camera2D& camera,
                             const LightingSettings& settings, LightingStats* stats) {
    LightingDesc desc;
    desc.qualityTier = settings.qualityTier;
    desc.ambientColor = settings.ambientColor;

    LightingStats computed;
    computed.qualityTier = settings.qualityTier;
    computed.inputLightCount = static_cast<std::uint32_t>(list.lights().size());

    const std::uint32_t cap = maxForwardLights(settings.qualityTier);
    for (const LightDraw& light : list.lights()) {
        bool global = false;
        bool valid = false;
        if (light.kind == LightKind::Global) {
            global = true;
            valid = std::isfinite(light.intensity) && light.intensity >= 0.0f;
        } else if (light.kind == LightKind::Point) {
            valid = finiteVec(light.position) && std::isfinite(light.radius) &&
                    light.radius > 0.0f && std::isfinite(light.intensity) &&
                    light.intensity >= 0.0f;
        }
        if (!valid) {
            ++computed.ignoredLightCount;
            continue;
        }
        if (desc.lightCount >= cap) {
            ++computed.droppedLightCount;
            continue;
        }

        ForwardLight converted;
        converted.color = light.color;
        converted.intensity = light.intensity;
        converted.global = global;
        converted.radius = global ? 0.0f : light.radius;
        converted.screenPosition = global ? Vec2{} : camera.worldToScreen(light.position);
        if (!finiteVec(converted.screenPosition)) {
            ++computed.ignoredLightCount;
            continue;
        }
        desc.lights[desc.lightCount++] = converted;
    }

    desc.enabled = settings.qualityTier != QualityTier::Low && desc.lightCount > 0;
    computed.activeLightCount = desc.lightCount;
    computed.forwardLightingEnabled = desc.enabled;
    if (stats != nullptr) {
        *stats = computed;
    }
    return desc;
}

}  // namespace voyabon::render2d
