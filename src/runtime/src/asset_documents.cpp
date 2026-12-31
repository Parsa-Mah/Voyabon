// voyabon-runtime - typed 2D asset documents and deterministic atlas packing.
#include "voyabon/runtime/asset_documents.hpp"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>
#include <utility>

#include "voyabon/hash.hpp"
#include "voyabon/project.hpp"
#include "voyabon/util.hpp"

namespace voyabon::runtime {

namespace {

using json = nlohmann::json;

void addError(AssetValidationErrors& errors, std::string code, std::string message,
              json context = json::object()) {
    errors.push_back(core::ErrorRecord(std::move(code), std::move(message), std::move(context)));
}

std::string childField(const std::string& base, const std::string& key) {
    return base.empty() ? key : base + "." + key;
}

bool jsonInt64(const json& value, std::int64_t& out) {
    if (!value.is_number_integer()) return false;
    if (value.is_number_unsigned()) {
        const std::uint64_t raw = value.get<std::uint64_t>();
        if (raw > static_cast<std::uint64_t>(9223372036854775807LL)) return false;
        out = static_cast<std::int64_t>(raw);
        return true;
    }
    out = value.get<std::int64_t>();
    return true;
}

std::optional<core::ErrorRecord> readUInt32(const json& value, const std::string& field,
                                            std::uint32_t& out) {
    if (!value.is_number_integer()) {
        return core::ErrorRecord("invalid-type", "expected a non-negative integer",
                                 json{{"field", field}});
    }
    if (value.is_number_unsigned()) {
        const std::uint64_t raw = value.get<std::uint64_t>();
        if (raw > 4294967295ULL) {
            return core::ErrorRecord("out-of-range", "unsigned 32-bit integer out of range",
                                     json{{"field", field}});
        }
        out = static_cast<std::uint32_t>(raw);
        return std::nullopt;
    }
    const std::int64_t parsed = value.get<std::int64_t>();
    if (parsed < 0 || parsed > 4294967295LL) {
        return core::ErrorRecord("out-of-range", "unsigned 32-bit integer out of range",
                                 json{{"field", field}});
    }
    out = static_cast<std::uint32_t>(parsed);
    return std::nullopt;
}

std::optional<core::ErrorRecord> readFixed(const json& value, const std::string& field,
                                           core::Fixed& out) {
    if (!value.is_string()) {
        return core::ErrorRecord("invalid-type", "fixed-point fields must be decimal strings",
                                 json{{"field", field}});
    }
    auto parsed = core::Fixed::fromDecimal(value.get<std::string>());
    if (!parsed.has_value()) {
        const bool outOfRange = parsed.error().find("out of range") != std::string::npos;
        return core::ErrorRecord(outOfRange ? "out-of-range" : "invalid-value", parsed.error(),
                                 json{{"field", field}});
    }
    out = *parsed;
    return std::nullopt;
}

void validateDisplayName(const std::string& name, const std::string& field,
                         AssetValidationErrors& errors) {
    if (name.empty()) {
        addError(errors, "invalid-value", "display name must not be empty", json{{"field", field}});
        return;
    }
    if (name.size() > 256) {
        addError(errors, "out-of-range", "display name exceeds 256 bytes",
                 json{{"field", field}, {"limit", 256}});
        return;
    }
    if (!core::isValidUtf8(name)) {
        addError(errors, "invalid-value", "display name must be valid UTF-8",
                 json{{"field", field}});
        return;
    }
    for (const char c : name) {
        const unsigned char byte = static_cast<unsigned char>(c);
        if (byte < 0x20 || byte == 0x7F) {
            addError(errors, "invalid-value", "display name must be single-line",
                     json{{"field", field}});
            return;
        }
    }
}

void parseHeader(const json& object, std::int32_t& formatVersion, std::string& id,
                 std::string& name, AssetValidationErrors& errors) {
    const auto formatIt = object.find("format_version");
    if (formatIt == object.end()) {
        addError(errors, "missing-required-field", "missing required field: format_version",
                 json{{"field", "format_version"}});
    } else if (!formatIt->is_number_integer()) {
        addError(errors, "invalid-type", "format_version must be an integer",
                 json{{"field", "format_version"}});
    } else {
        std::int64_t parsed = 0;
        if (!jsonInt64(*formatIt, parsed)) {
            addError(errors, "out-of-range", "format_version integer out of range",
                     json{{"field", "format_version"}});
        } else if (parsed != kAssetFormatVersion) {
            addError(errors, "unsupported-format-version", "unsupported format_version",
                     json{{"field", "format_version"}, {"value", parsed}});
        } else {
            formatVersion = kAssetFormatVersion;
        }
    }
    const auto idIt = object.find("id");
    if (idIt == object.end()) {
        addError(errors, "missing-required-field", "missing required field: id",
                 json{{"field", "id"}});
    } else if (!idIt->is_string()) {
        addError(errors, "invalid-type", "id must be a string", json{{"field", "id"}});
    } else {
        id = idIt->get<std::string>();
        if (!core::isSafeFileId(id)) {
            addError(errors, "invalid-id", "id must be a safe lowercase id (max 64 chars)",
                     json{{"field", "id"}});
        }
    }
    const auto nameIt = object.find("name");
    if (nameIt == object.end()) {
        addError(errors, "missing-required-field", "missing required field: name",
                 json{{"field", "name"}});
    } else if (!nameIt->is_string()) {
        addError(errors, "invalid-type", "name must be a string", json{{"field", "name"}});
    } else {
        name = nameIt->get<std::string>();
        validateDisplayName(name, "name", errors);
    }
}

void parsePixelRect(const json& value, const std::string& field, PixelRect& out,
                    AssetValidationErrors& errors) {
    if (!value.is_object()) {
        addError(errors, "invalid-type", "source must be an object", json{{"field", field}});
        return;
    }
    for (const auto& [key, ignored] : value.items()) {
        (void)ignored;
        if (key != "x" && key != "y" && key != "width" && key != "height") {
            addError(errors, "unknown-field", "unknown field in pixel rectangle",
                     json{{"field", childField(field, key)}});
        }
    }
    auto readField = [&](const char* key, std::uint32_t& target) {
        const auto it = value.find(key);
        if (it == value.end()) {
            addError(errors, "missing-required-field", "source rectangle requires x/y/width/height",
                     json{{"field", childField(field, key)}});
            return;
        }
        if (auto error = readUInt32(*it, childField(field, key), target)) {
            errors.push_back(std::move(*error));
        }
    };
    readField("x", out.x);
    readField("y", out.y);
    readField("width", out.width);
    readField("height", out.height);
}

void parseFixedObject(const json& value, const std::string& field, const char* const* keys,
                      std::size_t keyCount, Vec2Fixed& out, AssetValidationErrors& errors) {
    if (!value.is_object()) {
        addError(errors, "invalid-type", "expected an object", json{{"field", field}});
        return;
    }
    for (const auto& [key, ignored] : value.items()) {
        (void)ignored;
        bool known = false;
        for (std::size_t i = 0; i < keyCount; ++i) {
            if (key == keys[i]) known = true;
        }
        if (!known) {
            addError(errors, "unknown-field", "unknown field in vector object",
                     json{{"field", childField(field, key)}});
        }
    }
    for (std::size_t i = 0; i < keyCount; ++i) {
        const auto it = value.find(keys[i]);
        if (it == value.end()) {
            addError(errors, "missing-required-field", "vector requires both axes",
                     json{{"field", childField(field, keys[i])}});
            continue;
        }
        core::Fixed parsed;
        if (auto error = readFixed(*it, childField(field, keys[i]), parsed)) {
            errors.push_back(std::move(*error));
            continue;
        }
        (i == 0 ? out.x : out.y) = parsed;
    }
}

}  // namespace

namespace {

struct ResolvedAtlasSprite {
    std::string id;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

/// Validate atlas structure and resolve each referenced sprite exactly once.
std::expected<std::vector<ResolvedAtlasSprite>, AssetValidationErrors>
resolveAtlasSprites(const AtlasDocument& atlas, const SpriteLookup& lookup) {
    AssetValidationErrors errors;
    if (atlas.formatVersion != kAssetFormatVersion) {
        addError(errors, "unsupported-format-version", "unsupported format_version",
                 json{{"field", "format_version"}});
    }
    if (!core::isSafeFileId(atlas.id)) {
        addError(errors, "invalid-id", "atlas id must be a safe lowercase id",
                 json{{"field", "id"}});
    }
    if (atlas.pageWidth == 0 || atlas.pageHeight == 0 || atlas.pageWidth > kMaxPixelDimension ||
        atlas.pageHeight > kMaxPixelDimension) {
        addError(errors, "out-of-range", "page_size dimensions must be within [1, 16384]",
                 json{{"field", "page_size"}});
    }
    if (atlas.maxPages == 0 || atlas.maxPages > kMaxAtlasPages) {
        addError(errors, "out-of-range", "max_pages must be within [1, 64]",
                 json{{"field", "max_pages"}});
    }
    if (atlas.padding > kMaxAtlasPadding || atlas.extrusion > kMaxAtlasPadding ||
        atlas.extrusion > atlas.padding) {
        addError(errors, "invalid-value", "padding/extrusion are out of range",
                 json{{"field", "padding"}});
    }
    if (atlas.sprites.empty()) {
        addError(errors, "invalid-value", "atlas must reference at least one sprite",
                 json{{"field", "sprites"}});
    }
    if (atlas.sprites.size() > kMaxAtlasSprites) {
        addError(errors, "out-of-range", "atlas sprite count exceeds the maximum",
                 json{{"field", "sprites"}, {"limit", kMaxAtlasSprites}});
        return std::unexpected(std::move(errors));
    }
    std::vector<ResolvedAtlasSprite> resolved;
    resolved.reserve(atlas.sprites.size());
    std::set<std::string> seen;
    for (std::size_t i = 0; i < atlas.sprites.size(); ++i) {
        const std::string& spriteId = atlas.sprites[i];
        const std::string field = "sprites[" + std::to_string(i) + "]";
        if (!core::isSafeFileId(spriteId)) {
            addError(errors, "invalid-id", "sprite reference must be a safe lowercase id",
                     json{{"field", field}});
            continue;
        }
        if (!seen.insert(spriteId).second) {
            addError(errors, "duplicate-id", "duplicate sprite reference: " + spriteId,
                     json{{"field", field}, {"id", spriteId}});
            continue;
        }
        const SpriteDocument* sprite = lookup != nullptr ? lookup(spriteId) : nullptr;
        if (sprite == nullptr) {
            addError(errors, "unknown-sprite", "sprite reference cannot be resolved",
                     json{{"field", field}, {"sprite", spriteId}});
            continue;
        }
        if (sprite->id != spriteId) {
            addError(errors, "invalid-value", "sprite lookup returned a different document id",
                     json{{"field", field}, {"sprite", spriteId}, {"returned_id", sprite->id}});
            continue;
        }
        if (!core::isSafeFileId(sprite->id) || sprite->source.width == 0 ||
            sprite->source.height == 0 || sprite->source.width > kMaxPixelDimension ||
            sprite->source.height > kMaxPixelDimension) {
            addError(errors, "invalid-value", "referenced sprite document is invalid",
                     json{{"field", field}, {"sprite", spriteId}});
            continue;
        }
        resolved.push_back(
            ResolvedAtlasSprite{spriteId, sprite->source.width, sprite->source.height});
    }
    if (!errors.empty()) return std::unexpected(std::move(errors));
    return resolved;
}

}  // namespace

SpriteDocument::SpriteDocument()
    : pivot{core::Fixed::fromBacking(core::Fixed::kOne / 2).value(),
            core::Fixed::fromBacking(core::Fixed::kOne / 2).value()},
      pixelsPerUnit(core::Fixed::fromBacking(core::Fixed::kOne).value()) {
    source.width = 1;
    source.height = 1;
}

nlohmann::json SpriteDocument::toJSON() const {
    return json{
        {"format_version", formatVersion},
        {"id", id},
        {"name", name},
        {"image", image},
        {"source",
         {{"x", source.x}, {"y", source.y}, {"width", source.width}, {"height", source.height}}},
        {"pivot", {{"x", pivot.x.toString()}, {"y", pivot.y.toString()}}},
        {"pixels_per_unit", pixelsPerUnit.toString()}};
}

std::string SpriteDocument::dump() const {
    return toJSON().dump(2) + "\n";
}

std::expected<SpriteDocument, AssetValidationErrors>
SpriteDocument::fromJSON(const nlohmann::json& documentJson) {
    AssetValidationErrors errors;
    if (!documentJson.is_object()) {
        addError(errors, "invalid-type", "sprite document must be a JSON object",
                 json{{"field", ""}});
        return std::unexpected(std::move(errors));
    }
    static const std::set<std::string> kAllowed = {
        "format_version", "id", "name", "image", "source", "pivot", "pixels_per_unit"};
    for (const auto& [key, ignored] : documentJson.items()) {
        (void)ignored;
        if (kAllowed.count(key) == 0) {
            addError(errors, "unknown-field", "unknown top-level field: " + key,
                     json{{"field", key}});
        }
    }
    SpriteDocument document;
    parseHeader(documentJson, document.formatVersion, document.id, document.name, errors);
    const auto imageIt = documentJson.find("image");
    if (imageIt == documentJson.end()) {
        addError(errors, "missing-required-field", "missing required field: image",
                 json{{"field", "image"}});
    } else if (!imageIt->is_string()) {
        addError(errors, "invalid-type", "image must be a string", json{{"field", "image"}});
    } else {
        document.image = imageIt->get<std::string>();
        if (!core::isSafeFileId(document.image)) {
            addError(errors, "invalid-id", "image must be a safe asset id",
                     json{{"field", "image"}});
        }
    }
    const auto sourceIt = documentJson.find("source");
    if (sourceIt == documentJson.end()) {
        addError(errors, "missing-required-field", "missing required field: source",
                 json{{"field", "source"}});
    } else {
        parsePixelRect(*sourceIt, "source", document.source, errors);
        if (document.source.width == 0 || document.source.height == 0 ||
            document.source.width > kMaxPixelDimension ||
            document.source.height > kMaxPixelDimension ||
            static_cast<std::uint64_t>(document.source.x) + document.source.width >
                kMaxPixelCoordinate ||
            static_cast<std::uint64_t>(document.source.y) + document.source.height >
                kMaxPixelCoordinate) {
            addError(errors, "out-of-range", "sprite source rectangle is out of bounds",
                     json{{"field", "source"}});
        }
    }
    if (const auto pivotIt = documentJson.find("pivot"); pivotIt != documentJson.end()) {
        static const char* const kKeys[] = {"x", "y"};
        parseFixedObject(*pivotIt, "pivot", kKeys, 2, document.pivot, errors);
        if (document.pivot.x.backing() < 0 || document.pivot.x.backing() > core::Fixed::kOne ||
            document.pivot.y.backing() < 0 || document.pivot.y.backing() > core::Fixed::kOne) {
            addError(errors, "out-of-range", "pivot must be within [0, 1] on each axis",
                     json{{"field", "pivot"}});
        }
    }
    if (const auto ppuIt = documentJson.find("pixels_per_unit"); ppuIt != documentJson.end()) {
        if (auto error = readFixed(*ppuIt, "pixels_per_unit", document.pixelsPerUnit)) {
            errors.push_back(std::move(*error));
        } else if (document.pixelsPerUnit.backing() <= 0 ||
                   document.pixelsPerUnit.backing() > kMaxCoordinateBacking) {
            addError(errors, "out-of-range", "pixels_per_unit must be within (0, 1024]",
                     json{{"field", "pixels_per_unit"}});
        }
    }
    if (!errors.empty()) return std::unexpected(std::move(errors));
    return document;
}

nlohmann::json AtlasDocument::toJSON() const {
    std::vector<std::string> sortedSprites = sprites;
    std::sort(sortedSprites.begin(), sortedSprites.end());
    json spriteArray = json::array();
    for (const std::string& sprite : sortedSprites)
        spriteArray.push_back(sprite);
    return json{{"format_version", formatVersion},
                {"id", id},
                {"name", name},
                {"page_size", {{"width", pageWidth}, {"height", pageHeight}}},
                {"max_pages", maxPages},
                {"padding", padding},
                {"extrusion", extrusion},
                {"sprites", std::move(spriteArray)}};
}

std::string AtlasDocument::dump() const {
    return toJSON().dump(2) + "\n";
}

std::expected<AtlasDocument, AssetValidationErrors>
AtlasDocument::fromJSON(const nlohmann::json& documentJson) {
    AssetValidationErrors errors;
    if (!documentJson.is_object()) {
        addError(errors, "invalid-type", "atlas document must be a JSON object",
                 json{{"field", ""}});
        return std::unexpected(std::move(errors));
    }
    static const std::set<std::string> kAllowed = {"format_version", "id",        "name",
                                                   "page_size",      "max_pages", "padding",
                                                   "extrusion",      "sprites"};
    for (const auto& [key, ignored] : documentJson.items()) {
        (void)ignored;
        if (kAllowed.count(key) == 0) {
            addError(errors, "unknown-field", "unknown top-level field: " + key,
                     json{{"field", key}});
        }
    }
    AtlasDocument document;
    parseHeader(documentJson, document.formatVersion, document.id, document.name, errors);
    const auto pageIt = documentJson.find("page_size");
    if (pageIt == documentJson.end()) {
        addError(errors, "missing-required-field", "missing required field: page_size",
                 json{{"field", "page_size"}});
    } else if (!pageIt->is_object()) {
        addError(errors, "invalid-type", "page_size must be an object",
                 json{{"field", "page_size"}});
    } else {
        for (const auto& [key, ignored] : pageIt->items()) {
            (void)ignored;
            if (key != "width" && key != "height") {
                addError(errors, "unknown-field", "unknown page_size field",
                         json{{"field", childField("page_size", key)}});
            }
        }
        for (const char* key : {"width", "height"}) {
            const auto it = pageIt->find(key);
            if (it == pageIt->end()) {
                addError(errors, "missing-required-field", "page_size requires width and height",
                         json{{"field", childField("page_size", key)}});
                continue;
            }
            std::uint32_t value = 0;
            if (auto error = readUInt32(*it, childField("page_size", key), value)) {
                errors.push_back(std::move(*error));
            } else {
                (std::string(key) == "width" ? document.pageWidth : document.pageHeight) = value;
            }
        }
    }
    if (document.pageWidth == 0 || document.pageHeight == 0 ||
        document.pageWidth > kMaxPixelDimension || document.pageHeight > kMaxPixelDimension) {
        addError(errors, "out-of-range", "page_size dimensions must be within [1, 16384]",
                 json{{"field", "page_size"}});
    }
    auto readOptionalU32 = [&](const char* key, std::uint32_t& out, std::uint32_t fallback) {
        const auto it = documentJson.find(key);
        if (it == documentJson.end()) {
            out = fallback;
            return;
        }
        if (auto error = readUInt32(*it, key, out)) errors.push_back(std::move(*error));
    };
    readOptionalU32("max_pages", document.maxPages, document.maxPages);
    readOptionalU32("padding", document.padding, document.padding);
    readOptionalU32("extrusion", document.extrusion, document.extrusion);
    if (document.maxPages == 0 || document.maxPages > kMaxAtlasPages) {
        addError(errors, "out-of-range", "max_pages must be within [1, 64]",
                 json{{"field", "max_pages"}, {"limit", kMaxAtlasPages}});
    }
    if (document.padding > kMaxAtlasPadding || document.extrusion > kMaxAtlasPadding) {
        addError(errors, "out-of-range", "padding/extrusion must be within [0, 64]",
                 json{{"field", "padding"}, {"limit", kMaxAtlasPadding}});
    } else if (document.extrusion > document.padding) {
        addError(errors, "invalid-value", "extrusion must not exceed padding",
                 json{{"field", "extrusion"}, {"padding", document.padding}});
    }
    const auto spritesIt = documentJson.find("sprites");
    if (spritesIt == documentJson.end()) {
        addError(errors, "missing-required-field", "missing required field: sprites",
                 json{{"field", "sprites"}});
    } else if (!spritesIt->is_array()) {
        addError(errors, "invalid-type", "sprites must be an array", json{{"field", "sprites"}});
    } else {
        if (spritesIt->empty()) {
            addError(errors, "invalid-value", "atlas must reference at least one sprite",
                     json{{"field", "sprites"}});
        }
        if (spritesIt->size() > kMaxAtlasSprites) {
            addError(errors, "out-of-range", "atlas sprite count exceeds the maximum",
                     json{{"field", "sprites"}, {"limit", kMaxAtlasSprites}});
        } else {
            std::set<std::string> seen;
            for (std::size_t i = 0; i < spritesIt->size(); ++i) {
                const auto& item = (*spritesIt)[i];
                const std::string field = "sprites[" + std::to_string(i) + "]";
                if (!item.is_string()) {
                    addError(errors, "invalid-type", "sprite references must be strings",
                             json{{"field", field}});
                    continue;
                }
                const std::string id = item.get<std::string>();
                if (!core::isSafeFileId(id)) {
                    addError(errors, "invalid-id", "sprite reference must be a safe lowercase id",
                             json{{"field", field}});
                    continue;
                }
                if (!seen.insert(id).second) {
                    addError(errors, "duplicate-id", "duplicate sprite reference: " + id,
                             json{{"field", field}, {"id", id}});
                    continue;
                }
                document.sprites.push_back(id);
            }
            std::sort(document.sprites.begin(), document.sprites.end());
        }
    }
    if (!errors.empty()) return std::unexpected(std::move(errors));
    return document;
}

nlohmann::json PackedAtlas::toJSON() const {
    json pagesJson = json::array();
    for (const PackedAtlasPage& page : pages) {
        json regions = json::array();
        for (const PackedAtlasRegion& region : page.regions) {
            regions.push_back(json{{"sprite", region.sprite},
                                   {"x", region.x},
                                   {"y", region.y},
                                   {"width", region.width},
                                   {"height", region.height}});
        }
        pagesJson.push_back(
            json{{"width", page.width}, {"height", page.height}, {"regions", std::move(regions)}});
    }
    return json{{"format_version", kAssetFormatVersion},
                {"pages", std::move(pagesJson)},
                {"content_hash", core::formatHashHex(contentHash)}};
}

std::string PackedAtlas::dump() const {
    return toJSON().dump(2) + "\n";
}

std::expected<void, AssetValidationErrors> validateAtlasReferences(const AtlasDocument& atlas,
                                                                   const SpriteLookup& lookup) {
    auto resolved = resolveAtlasSprites(atlas, lookup);
    if (!resolved) return std::unexpected(resolved.error());
    return {};
}

std::expected<PackedAtlas, AssetValidationErrors> packAtlas(const AtlasDocument& atlas,
                                                            const SpriteLookup& lookup) {
    auto resolved = resolveAtlasSprites(atlas, lookup);
    if (!resolved) return std::unexpected(resolved.error());
    std::vector<ResolvedAtlasSprite> entries = std::move(*resolved);
    // Deterministic FFDH ordering: taller first, then wider, then id.
    std::sort(entries.begin(), entries.end(),
              [](const ResolvedAtlasSprite& a, const ResolvedAtlasSprite& b) {
                  if (a.height != b.height) return a.height > b.height;
                  if (a.width != b.width) return a.width > b.width;
                  return a.id < b.id;
              });

    struct Shelf {
        std::uint32_t y = 0;
        std::uint32_t height = 0;
        std::uint32_t cursorX = 0;
    };
    struct PageState {
        PackedAtlasPage page;
        std::vector<Shelf> shelves;
    };
    std::vector<PageState> pages;
    const std::uint32_t pad = atlas.padding;

    auto newPage = [&]() -> PageState& {
        PageState state;
        state.page.width = atlas.pageWidth;
        state.page.height = atlas.pageHeight;
        pages.push_back(std::move(state));
        return pages.back();
    };

    for (const ResolvedAtlasSprite& entry : entries) {
        if (entry.width == 0 || entry.height == 0 || entry.width > kMaxPixelDimension ||
            entry.height > kMaxPixelDimension) {
            AssetValidationErrors errors;
            addError(errors, "invalid-value", "sprite source dimensions are invalid",
                     json{{"sprite", entry.id}});
            return std::unexpected(std::move(errors));
        }
        const std::uint64_t cellWidth = static_cast<std::uint64_t>(entry.width) + 2ULL * pad;
        const std::uint64_t cellHeight = static_cast<std::uint64_t>(entry.height) + 2ULL * pad;
        if (cellWidth > atlas.pageWidth || cellHeight > atlas.pageHeight) {
            AssetValidationErrors errors;
            addError(errors, "atlas-too-large", "sprite plus padding does not fit in one page",
                     json{{"sprite", entry.id},
                          {"width", entry.width},
                          {"height", entry.height},
                          {"page_width", atlas.pageWidth},
                          {"page_height", atlas.pageHeight}});
            return std::unexpected(std::move(errors));
        }
        bool placed = false;
        for (PageState& page : pages) {
            // Try the current shelf of each page first, then a new shelf.
            for (std::size_t s = 0; s < page.shelves.size() && !placed; ++s) {
                Shelf& shelf = page.shelves[s];
                if (cellHeight <= shelf.height &&
                    static_cast<std::uint64_t>(shelf.cursorX) + cellWidth <= page.page.width) {
                    PackedAtlasRegion region;
                    region.sprite = entry.id;
                    region.x = shelf.cursorX + pad;
                    region.y = shelf.y + pad;
                    region.width = entry.width;
                    region.height = entry.height;
                    page.page.regions.push_back(std::move(region));
                    shelf.cursorX += static_cast<std::uint32_t>(cellWidth);
                    placed = true;
                }
            }
            if (!placed) {
                std::uint32_t nextY = 0;
                if (!page.shelves.empty()) {
                    const Shelf& last = page.shelves.back();
                    nextY = last.y + last.height;
                }
                if (static_cast<std::uint64_t>(nextY) + cellHeight <= page.page.height) {
                    Shelf shelf;
                    shelf.y = nextY;
                    shelf.height = static_cast<std::uint32_t>(cellHeight);
                    shelf.cursorX = static_cast<std::uint32_t>(cellWidth);
                    PackedAtlasRegion region;
                    region.sprite = entry.id;
                    region.x = pad;
                    region.y = nextY + pad;
                    region.width = entry.width;
                    region.height = entry.height;
                    page.page.regions.push_back(std::move(region));
                    page.shelves.push_back(shelf);
                    placed = true;
                }
            }
            if (placed) break;
        }
        if (!placed) {
            if (pages.size() >= atlas.maxPages) {
                AssetValidationErrors errors;
                addError(errors, "atlas-too-large", "atlas exceeds max_pages pages",
                         json{{"sprite", entry.id}, {"max_pages", atlas.maxPages}});
                return std::unexpected(std::move(errors));
            }
            PageState& page = newPage();
            Shelf shelf;
            shelf.y = 0;
            shelf.height = static_cast<std::uint32_t>(cellHeight);
            shelf.cursorX = static_cast<std::uint32_t>(cellWidth);
            PackedAtlasRegion region;
            region.sprite = entry.id;
            region.x = pad;
            region.y = pad;
            region.width = entry.width;
            region.height = entry.height;
            page.page.regions.push_back(std::move(region));
            page.shelves.push_back(shelf);
        }
    }

    PackedAtlas packed;
    for (PageState& state : pages) {
        std::sort(state.page.regions.begin(), state.page.regions.end(),
                  [](const PackedAtlasRegion& a, const PackedAtlasRegion& b) {
                      return a.sprite < b.sprite;
                  });
        packed.pages.push_back(std::move(state.page));
    }
    json hashPayload = json::object();
    json pagesJson = json::array();
    for (const PackedAtlasPage& page : packed.pages) {
        json regions = json::array();
        for (const PackedAtlasRegion& region : page.regions) {
            regions.push_back(json{{"sprite", region.sprite},
                                   {"x", region.x},
                                   {"y", region.y},
                                   {"width", region.width},
                                   {"height", region.height}});
        }
        pagesJson.push_back(
            json{{"width", page.width}, {"height", page.height}, {"regions", regions}});
    }
    hashPayload["format_version"] = kAssetFormatVersion;
    hashPayload["atlas_id"] = atlas.id;
    hashPayload["page_width"] = atlas.pageWidth;
    hashPayload["page_height"] = atlas.pageHeight;
    hashPayload["padding"] = atlas.padding;
    hashPayload["extrusion"] = atlas.extrusion;
    hashPayload["pages"] = pagesJson;
    packed.contentHash = core::fnv1a64(hashPayload.dump());
    return packed;
}

std::string atlasCachePath(const AtlasDocument& atlas, const PackedAtlas& packed) {
    if (!core::isSafeFileId(atlas.id)) return {};
    return std::string(kAtlasCacheDirectory) + "/" + atlas.id + "/" +
           core::formatHashHex(packed.contentHash) + ".json";
}

nlohmann::json AnimationDocument::toJSON() const {
    json frameArray = json::array();
    for (const AnimationFrame& frame : frames) {
        json item{{"sprite", frame.sprite}, {"duration_ticks", frame.durationTicks}};
        if (!frame.event.empty()) item["event"] = frame.event;
        frameArray.push_back(std::move(item));
    }
    json out{{"format_version", formatVersion},
             {"id", id},
             {"name", name},
             {"frames", std::move(frameArray)}};
    if (loop != AnimationLoopMode::Once) {
        out["loop"] = loop == AnimationLoopMode::Loop ? "loop" : "ping_pong";
    }
    return out;
}

std::string AnimationDocument::dump() const {
    return toJSON().dump(2) + "\n";
}

std::expected<AnimationDocument, AssetValidationErrors>
AnimationDocument::fromJSON(const nlohmann::json& documentJson) {
    AssetValidationErrors errors;
    if (!documentJson.is_object()) {
        addError(errors, "invalid-type", "animation document must be a JSON object",
                 json{{"field", ""}});
        return std::unexpected(std::move(errors));
    }
    static const std::set<std::string> kAllowed = {"format_version", "id", "name", "frames",
                                                   "loop"};
    for (const auto& [key, ignored] : documentJson.items()) {
        (void)ignored;
        if (kAllowed.count(key) == 0) {
            addError(errors, "unknown-field", "unknown top-level field: " + key,
                     json{{"field", key}});
        }
    }
    AnimationDocument document;
    parseHeader(documentJson, document.formatVersion, document.id, document.name, errors);
    if (const auto loopIt = documentJson.find("loop"); loopIt != documentJson.end()) {
        if (!loopIt->is_string()) {
            addError(errors, "invalid-type", "loop must be a string", json{{"field", "loop"}});
        } else {
            const std::string text = loopIt->get<std::string>();
            if (text == "once") {
                document.loop = AnimationLoopMode::Once;
            } else if (text == "loop") {
                document.loop = AnimationLoopMode::Loop;
            } else if (text == "ping_pong") {
                document.loop = AnimationLoopMode::PingPong;
            } else {
                addError(errors, "invalid-value", "loop must be once|loop|ping_pong",
                         json{{"field", "loop"}});
            }
        }
    }
    const auto framesIt = documentJson.find("frames");
    if (framesIt == documentJson.end()) {
        addError(errors, "missing-required-field", "missing required field: frames",
                 json{{"field", "frames"}});
    } else if (!framesIt->is_array()) {
        addError(errors, "invalid-type", "frames must be an array", json{{"field", "frames"}});
    } else {
        if (framesIt->empty()) {
            addError(errors, "invalid-value", "animation must contain at least one frame",
                     json{{"field", "frames"}});
        }
        if (framesIt->size() > kMaxAnimationFrames) {
            addError(errors, "out-of-range", "animation frame count exceeds the maximum",
                     json{{"field", "frames"}, {"limit", kMaxAnimationFrames}});
        } else {
            for (std::size_t i = 0; i < framesIt->size(); ++i) {
                const auto& item = (*framesIt)[i];
                const std::string field = "frames[" + std::to_string(i) + "]";
                if (!item.is_object()) {
                    addError(errors, "invalid-type", "animation frame must be an object",
                             json{{"field", field}});
                    continue;
                }
                for (const auto& [key, ignored] : item.items()) {
                    (void)ignored;
                    if (key != "sprite" && key != "duration_ticks" && key != "event") {
                        addError(errors, "unknown-field", "unknown field in animation frame",
                                 json{{"field", childField(field, key)}});
                    }
                }
                AnimationFrame frame;
                const auto spriteIt = item.find("sprite");
                if (spriteIt == item.end()) {
                    addError(errors, "missing-required-field", "frame requires sprite",
                             json{{"field", childField(field, "sprite")}});
                } else if (!spriteIt->is_string()) {
                    addError(errors, "invalid-type", "frame sprite must be a string",
                             json{{"field", childField(field, "sprite")}});
                } else {
                    frame.sprite = spriteIt->get<std::string>();
                    if (!core::isSafeFileId(frame.sprite)) {
                        addError(errors, "invalid-id", "frame sprite must be a safe lowercase id",
                                 json{{"field", childField(field, "sprite")}});
                    }
                }
                const auto durationIt = item.find("duration_ticks");
                if (durationIt == item.end()) {
                    addError(errors, "missing-required-field", "frame requires duration_ticks",
                             json{{"field", childField(field, "duration_ticks")}});
                } else if (auto error = readUInt32(*durationIt, childField(field, "duration_ticks"),
                                                   frame.durationTicks)) {
                    errors.push_back(std::move(*error));
                } else if (frame.durationTicks == 0 ||
                           frame.durationTicks > kMaxFrameDurationTicks) {
                    addError(errors, "out-of-range", "duration_ticks must be within [1, 65535]",
                             json{{"field", childField(field, "duration_ticks")}});
                }
                if (const auto eventIt = item.find("event"); eventIt != item.end()) {
                    if (!eventIt->is_string()) {
                        addError(errors, "invalid-type", "frame event must be a string",
                                 json{{"field", childField(field, "event")}});
                    } else {
                        frame.event = eventIt->get<std::string>();
                        if (!frame.event.empty() && !core::isSafeFileId(frame.event)) {
                            addError(errors, "invalid-id",
                                     "frame event must be a safe lowercase id",
                                     json{{"field", childField(field, "event")}});
                        }
                    }
                }
                document.frames.push_back(std::move(frame));
            }
        }
    }
    if (!errors.empty()) return std::unexpected(std::move(errors));
    return document;
}

std::expected<void, AssetValidationErrors>
validateAnimationReferences(const AnimationDocument& animation, const SpriteLookup& lookup) {
    AssetValidationErrors errors;
    if (animation.formatVersion != kAssetFormatVersion) {
        addError(errors, "unsupported-format-version", "unsupported format_version",
                 json{{"field", "format_version"}});
    }
    if (!core::isSafeFileId(animation.id)) {
        addError(errors, "invalid-id", "animation id must be a safe lowercase id",
                 json{{"field", "id"}});
    }
    if (animation.loop != AnimationLoopMode::Once && animation.loop != AnimationLoopMode::Loop &&
        animation.loop != AnimationLoopMode::PingPong) {
        addError(errors, "invalid-value", "animation loop mode is out of range",
                 json{{"field", "loop"}});
    }
    if (animation.frames.empty()) {
        addError(errors, "invalid-value", "animation frame count is out of range",
                 json{{"field", "frames"}});
    } else if (animation.frames.size() > kMaxAnimationFrames) {
        addError(errors, "out-of-range", "animation frame count exceeds the maximum",
                 json{{"field", "frames"}, {"limit", kMaxAnimationFrames}});
    }
    for (std::size_t i = 0; i < animation.frames.size(); ++i) {
        const AnimationFrame& frame = animation.frames[i];
        const std::string field = "frames[" + std::to_string(i) + "]";
        if (!core::isSafeFileId(frame.sprite) || frame.durationTicks == 0 ||
            frame.durationTicks > kMaxFrameDurationTicks) {
            addError(errors, "invalid-value", "animation frame is invalid", json{{"field", field}});
            continue;
        }
        const SpriteDocument* sprite = lookup != nullptr ? lookup(frame.sprite) : nullptr;
        if (sprite == nullptr) {
            addError(errors, "unknown-sprite", "animation frame sprite cannot be resolved",
                     json{{"field", childField(field, "sprite")}, {"sprite", frame.sprite}});
        } else if (sprite->id != frame.sprite) {
            addError(errors, "invalid-value", "sprite lookup returned a different document id",
                     json{{"field", childField(field, "sprite")},
                          {"sprite", frame.sprite},
                          {"returned_id", sprite->id}});
        }
    }
    if (!errors.empty()) return std::unexpected(std::move(errors));
    return {};
}

}  // namespace voyabon::runtime
