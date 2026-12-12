#include "voyabon/render2d/atlas.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace voyabon::render2d {
namespace {

bool finiteVec(Vec2 value) {
    return std::isfinite(value.x) && std::isfinite(value.y);
}

bool inside(const Rect& outer, const Rect& inner) {
    return inner.x >= outer.x && inner.y >= outer.y && inner.right() <= outer.right() &&
           inner.bottom() <= outer.bottom();
}

}  // namespace

bool AtlasRegion::valid(const AtlasPage& page) const {
    if (!page.valid() || !source.valid()) {
        return false;
    }
    constexpr float tolerance = 1e-4f;
    if (source.x < 0.0f || source.y < 0.0f ||
        source.right() > static_cast<float>(page.width) + tolerance ||
        source.bottom() > static_cast<float>(page.height) + tolerance) {
        return false;
    }
    if (!finiteVec(pivot) || pivot.x < 0.0f || pivot.x > 1.0f || pivot.y < 0.0f || pivot.y > 1.0f) {
        return false;
    }
    if (!finiteVec(pixelsPerUnit) || pixelsPerUnit.x <= 0.0f || pixelsPerUnit.y <= 0.0f) {
        return false;
    }
    if (!nineSlice.validFor(static_cast<std::uint32_t>(source.width),
                            static_cast<std::uint32_t>(source.height))) {
        return false;
    }
    if (trimmed && (!trim.valid() || !inside(source, trim))) {
        return false;
    }
    return true;
}

bool Atlas::valid() const {
    for (std::size_t index = 0; index < pages.size(); ++index) {
        if (!pages[index].valid()) {
            return false;
        }
    }
    for (const AtlasRegion& entry : regions) {
        const AtlasPage* pagePtr = page(entry.page);
        if (pagePtr == nullptr || !entry.valid(*pagePtr)) {
            return false;
        }
    }
    return true;
}

const AtlasPage* Atlas::page(AtlasPageId id) const {
    if (!id.valid() || id.id > pages.size()) {
        return nullptr;
    }
    return &pages[id.id - 1];
}

const AtlasRegion* Atlas::region(AtlasRegionId id) const {
    if (!id.valid() || id.id > regions.size()) {
        return nullptr;
    }
    return &regions[id.id - 1];
}

Rect Atlas::uvRect(AtlasRegionId id, float insetTexels) const {
    const AtlasRegion* entry = region(id);
    if (entry == nullptr) {
        return {};
    }
    const AtlasPage* pagePtr = page(entry->page);
    if (pagePtr == nullptr || !pagePtr->valid() || !entry->source.valid()) {
        return {};
    }

    const float inset = std::max(0.0f, insetTexels);
    float x0 = entry->source.x + inset;
    float y0 = entry->source.y + inset;
    float x1 = entry->source.right() - inset;
    float y1 = entry->source.bottom() - inset;
    if (x1 <= x0 || y1 <= y0) {
        x0 = entry->source.x;
        y0 = entry->source.y;
        x1 = entry->source.right();
        y1 = entry->source.bottom();
    }

    const float width = static_cast<float>(pagePtr->width);
    const float height = static_cast<float>(pagePtr->height);
    return {x0 / width, y0 / height, (x1 - x0) / width, (y1 - y0) / height};
}

std::optional<AtlasPageId> Atlas::addPage(AtlasPage entry) {
    if (!entry.valid() || pages.size() >= std::numeric_limits<std::uint32_t>::max()) {
        return std::nullopt;
    }
    pages.push_back(entry);
    return AtlasPageId{static_cast<std::uint32_t>(pages.size())};
}

std::optional<AtlasRegionId> Atlas::addRegion(AtlasRegion entry) {
    const AtlasPage* pagePtr = page(entry.page);
    if (pagePtr == nullptr || !entry.valid(*pagePtr) ||
        regions.size() >= std::numeric_limits<std::uint32_t>::max()) {
        return std::nullopt;
    }
    regions.push_back(entry);
    return AtlasRegionId{static_cast<std::uint32_t>(regions.size())};
}

}  // namespace voyabon::render2d
