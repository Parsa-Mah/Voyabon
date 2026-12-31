// voyabon-runtime - scene/prefab format 1 parsing, validation, canonical output,
// and deterministic prefab expansion/override application.
#include "voyabon/runtime/scene_document.hpp"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>
#include <utility>

#include "internal.hpp"
#include "voyabon/project.hpp"
#include "voyabon/util.hpp"

namespace voyabon::runtime {

namespace {

using json = nlohmann::json;

enum class FixedBound { None, Coordinate, Positive };

enum class OverrideFieldKind {
    Coordinate,
    Rotation,
    Positive,
    Color,
    Material,
    Blend,
    Layer,
    Order,
    YSort,
};

void addError(ValidationErrors& errors, std::string code, std::string message,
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

bool isCoordinateInBounds(core::Fixed value) {
    const std::int64_t backing = value.backing();
    return backing >= -kMaxCoordinateBacking && backing <= kMaxCoordinateBacking;
}

std::optional<core::ErrorRecord> readFixed(const json& value, const std::string& field,
                                           FixedBound bound, core::Fixed& out) {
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
    if (bound == FixedBound::Coordinate && !isCoordinateInBounds(*parsed)) {
        return core::ErrorRecord("out-of-range", "coordinate exceeds the safe range [-1024, 1024]",
                                 json{{"field", field}, {"limit", kMaxCoordinateUnits}});
    }
    if (bound == FixedBound::Positive &&
        (parsed->backing() <= 0 || parsed->backing() > kMaxCoordinateBacking)) {
        return core::ErrorRecord("out-of-range", "size must be positive and within (0, 1024]",
                                 json{{"field", field}, {"limit", kMaxCoordinateUnits}});
    }
    out = *parsed;
    return std::nullopt;
}

bool parseColor(const std::string& text, ColorRGBA& out) {
    if (text.size() != 7 && text.size() != 9) return false;
    if (text[0] != '#') return false;
    auto hexDigit = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    int bytes[4] = {0, 0, 0, 255};
    const int channelCount = text.size() == 7 ? 3 : 4;
    for (int i = 0; i < channelCount; ++i) {
        const int high = hexDigit(text[static_cast<std::size_t>(1 + i * 2)]);
        const int low = hexDigit(text[static_cast<std::size_t>(2 + i * 2)]);
        if (high < 0 || low < 0) return false;
        bytes[i] = high * 16 + low;
    }
    out = ColorRGBA{static_cast<std::uint8_t>(bytes[0]), static_cast<std::uint8_t>(bytes[1]),
                    static_cast<std::uint8_t>(bytes[2]), static_cast<std::uint8_t>(bytes[3])};
    return true;
}

std::string formatColor(const ColorRGBA& color) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out = "#";
    out.push_back(kHex[color.r >> 4]);
    out.push_back(kHex[color.r & 0x0F]);
    out.push_back(kHex[color.g >> 4]);
    out.push_back(kHex[color.g & 0x0F]);
    out.push_back(kHex[color.b >> 4]);
    out.push_back(kHex[color.b & 0x0F]);
    if (color.a != 255) {
        out.push_back(kHex[color.a >> 4]);
        out.push_back(kHex[color.a & 0x0F]);
    }
    return out;
}

std::optional<core::ErrorRecord> readColor(const json& value, const std::string& field,
                                           ColorRGBA& out) {
    if (!value.is_string()) {
        return core::ErrorRecord("invalid-type", "color must be a #RRGGBB/#RRGGBBAA string",
                                 json{{"field", field}});
    }
    if (!parseColor(value.get<std::string>(), out)) {
        return core::ErrorRecord("invalid-value",
                                 "malformed color string; expected #RRGGBB or "
                                 "#RRGGBBAA",
                                 json{{"field", field}});
    }
    return std::nullopt;
}

std::optional<core::ErrorRecord> readMaterial(const json& value, const std::string& field,
                                              QuadMaterial& out) {
    if (!value.is_string()) {
        return core::ErrorRecord("invalid-type", "material must be a string",
                                 json{{"field", field}});
    }
    const std::string text = value.get<std::string>();
    if (text == "unlit") {
        out = QuadMaterial::Unlit;
    } else if (text == "masked") {
        out = QuadMaterial::Masked;
    } else if (text == "lit") {
        out = QuadMaterial::Lit;
    } else if (text == "translucent") {
        out = QuadMaterial::Translucent;
    } else {
        return core::ErrorRecord("invalid-value", "material must be unlit|masked|lit|translucent",
                                 json{{"field", field}});
    }
    return std::nullopt;
}

const char* materialName(QuadMaterial material) {
    switch (material) {
        case QuadMaterial::Unlit:
            return "unlit";
        case QuadMaterial::Masked:
            return "masked";
        case QuadMaterial::Lit:
            return "lit";
        case QuadMaterial::Translucent:
            return "translucent";
    }
    return "unlit";
}

std::optional<core::ErrorRecord> readBlend(const json& value, const std::string& field,
                                           QuadBlend& out) {
    if (!value.is_string()) {
        return core::ErrorRecord("invalid-type", "blend must be a string", json{{"field", field}});
    }
    const std::string text = value.get<std::string>();
    if (text == "alpha") {
        out = QuadBlend::Alpha;
    } else if (text == "additive") {
        out = QuadBlend::Additive;
    } else if (text == "opaque") {
        out = QuadBlend::Opaque;
    } else {
        return core::ErrorRecord("invalid-value", "blend must be alpha|additive|opaque",
                                 json{{"field", field}});
    }
    return std::nullopt;
}

const char* blendName(QuadBlend blend) {
    switch (blend) {
        case QuadBlend::Alpha:
            return "alpha";
        case QuadBlend::Additive:
            return "additive";
        case QuadBlend::Opaque:
            return "opaque";
    }
    return "alpha";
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

std::optional<core::ErrorRecord> readInt32(const json& value, const std::string& field,
                                           std::int32_t& out) {
    if (!value.is_number_integer()) {
        return core::ErrorRecord("invalid-type", "expected an integer", json{{"field", field}});
    }
    if (value.is_number_unsigned()) {
        const std::uint64_t raw = value.get<std::uint64_t>();
        if (raw > 2147483647ULL) {
            return core::ErrorRecord("out-of-range", "signed 32-bit integer out of range",
                                     json{{"field", field}});
        }
        out = static_cast<std::int32_t>(raw);
        return std::nullopt;
    }
    const std::int64_t parsed = value.get<std::int64_t>();
    if (parsed < -2147483648LL || parsed > 2147483647LL) {
        return core::ErrorRecord("out-of-range", "signed 32-bit integer out of range",
                                 json{{"field", field}});
    }
    out = static_cast<std::int32_t>(parsed);
    return std::nullopt;
}

std::optional<core::ErrorRecord> readBool(const json& value, const std::string& field, bool& out) {
    if (!value.is_boolean()) {
        return core::ErrorRecord("invalid-type", "expected a boolean", json{{"field", field}});
    }
    out = value.get<bool>();
    return std::nullopt;
}

void validateDisplayName(const std::string& name, const std::string& field,
                         ValidationErrors& errors) {
    if (name.empty()) {
        addError(errors, "invalid-value", "display name must not be empty", json{{"field", field}});
        return;
    }
    if (name.size() > kMaxDisplayNameBytes) {
        addError(errors, "out-of-range", "display name exceeds 256 bytes",
                 json{{"field", field}, {"limit", kMaxDisplayNameBytes}});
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

void parseVec2(const json& value, const std::string& field, FixedBound bound, Vec2Fixed& out,
               ValidationErrors& errors) {
    if (!value.is_object()) {
        addError(errors, "invalid-type", "expected an object with x/y strings",
                 json{{"field", field}});
        return;
    }
    for (const auto& [key, ignored] : value.items()) {
        (void)ignored;
        if (key != "x" && key != "y") {
            addError(errors, "unknown-field", "unknown field in vector object",
                     json{{"field", childField(field, key)}});
        }
    }
    for (const char* axis : {"x", "y"}) {
        const std::string axisField = childField(field, axis);
        const auto it = value.find(axis);
        if (it == value.end()) {
            addError(errors, "missing-required-field", "vector requires both x and y",
                     json{{"field", axisField}});
            continue;
        }
        core::Fixed parsed;
        if (auto error = readFixed(*it, axisField, bound, parsed)) {
            errors.push_back(std::move(*error));
            continue;
        }
        (axis[0] == 'x' ? out.x : out.y) = parsed;
    }
}

void parseTransformComponent(const json& object, const std::string& field, Transform2D& transform,
                             ValidationErrors& errors) {
    if (!object.is_object()) {
        addError(errors, "invalid-type", "transform component must be an object",
                 json{{"field", field}});
        return;
    }
    for (const auto& [key, ignored] : object.items()) {
        (void)ignored;
        if (key != "position" && key != "rotation" && key != "scale") {
            addError(errors, "unknown-field", "unknown field in transform component",
                     json{{"field", childField(field, key)}});
        }
    }
    if (const auto it = object.find("position"); it != object.end()) {
        parseVec2(*it, childField(field, "position"), FixedBound::Coordinate, transform.position,
                  errors);
    }
    if (const auto it = object.find("rotation"); it != object.end()) {
        core::Fixed rotation;
        if (auto error =
                readFixed(*it, childField(field, "rotation"), FixedBound::None, rotation)) {
            errors.push_back(std::move(*error));
        } else {
            transform.rotation = normalizeTurns(rotation);
        }
    }
    if (const auto it = object.find("scale"); it != object.end()) {
        parseVec2(*it, childField(field, "scale"), FixedBound::Coordinate, transform.scale, errors);
    }
}

void parseQuadComponent(const json& object, const std::string& field, Quad2D& quad,
                        ValidationErrors& errors) {
    if (!object.is_object()) {
        addError(errors, "invalid-type", "quad component must be an object",
                 json{{"field", field}});
        return;
    }
    for (const auto& [key, ignored] : object.items()) {
        (void)ignored;
        if (key != "size" && key != "color" && key != "material" && key != "blend" &&
            key != "layer" && key != "order" && key != "y_sort") {
            addError(errors, "unknown-field", "unknown field in quad component",
                     json{{"field", childField(field, key)}});
        }
    }
    const auto sizeIt = object.find("size");
    if (sizeIt == object.end()) {
        addError(errors, "missing-required-field", "quad component requires size",
                 json{{"field", childField(field, "size")}});
    } else {
        parseVec2(*sizeIt, childField(field, "size"), FixedBound::Positive, quad.size, errors);
    }
    if (const auto it = object.find("color"); it != object.end()) {
        if (auto error = readColor(*it, childField(field, "color"), quad.color)) {
            errors.push_back(std::move(*error));
        }
    }
    if (const auto it = object.find("material"); it != object.end()) {
        if (auto error = readMaterial(*it, childField(field, "material"), quad.material)) {
            errors.push_back(std::move(*error));
        }
    }
    if (const auto it = object.find("blend"); it != object.end()) {
        if (auto error = readBlend(*it, childField(field, "blend"), quad.blend)) {
            errors.push_back(std::move(*error));
        }
    }
    if (const auto it = object.find("layer"); it != object.end()) {
        if (auto error = readUInt32(*it, childField(field, "layer"), quad.layer)) {
            errors.push_back(std::move(*error));
        }
    }
    if (const auto it = object.find("order"); it != object.end()) {
        if (auto error = readInt32(*it, childField(field, "order"), quad.order)) {
            errors.push_back(std::move(*error));
        }
    }
    if (const auto it = object.find("y_sort"); it != object.end()) {
        if (auto error = readBool(*it, childField(field, "y_sort"), quad.ySort)) {
            errors.push_back(std::move(*error));
        }
    }
}

bool isValidComponentField(const json& object, const std::set<std::string>& allowed,
                           const std::string& field, const char* component,
                           ValidationErrors& errors) {
    if (!object.is_object()) {
        addError(errors, "invalid-type", std::string(component) + " component must be an object",
                 json{{"field", field}});
        return false;
    }
    for (const auto& [key, ignored] : object.items()) {
        (void)ignored;
        if (allowed.count(key) == 0) {
            addError(errors, "unknown-field",
                     "unknown field in " + std::string(component) + " component",
                     json{{"field", childField(field, key)}});
        }
    }
    return true;
}

std::optional<core::ErrorRecord> readExistingFixed(const json& object, const char* key,
                                                   const std::string& field, FixedBound bound,
                                                   core::Fixed& out) {
    const auto it = object.find(key);
    if (it == object.end()) return std::nullopt;
    return readFixed(*it, childField(field, key), bound, out);
}

void parseColliderComponent(const json& object, const std::string& field, Collider2D& collider,
                            ValidationErrors& errors) {
    static const std::set<std::string> kAllowed = {"shape",  "half_extents", "radius",
                                                   "offset", "category",     "mask"};
    if (!isValidComponentField(object, kAllowed, field, "collider", errors)) return;
    bool shapeValid = true;
    if (const auto it = object.find("shape"); it != object.end()) {
        if (!it->is_string()) {
            addError(errors, "invalid-type", "collider shape must be a string",
                     json{{"field", childField(field, "shape")}});
            shapeValid = false;
        } else if (it->get<std::string>() == "box") {
            collider.shape = ColliderShape::Box;
        } else if (it->get<std::string>() == "circle") {
            collider.shape = ColliderShape::Circle;
        } else {
            addError(errors, "invalid-value", "collider shape must be box|circle",
                     json{{"field", childField(field, "shape")}});
            shapeValid = false;
        }
    }
    if (!shapeValid) {
        // Shape-specific required-field checks are skipped for an invalid shape.
    } else if (collider.shape == ColliderShape::Box) {
        if (object.contains("radius")) {
            addError(errors, "invalid-value", "box collider must not set radius",
                     json{{"field", childField(field, "radius")}});
        }
        const auto it = object.find("half_extents");
        if (it == object.end()) {
            addError(errors, "missing-required-field", "box collider requires half_extents",
                     json{{"field", childField(field, "half_extents")}});
        } else {
            parseVec2(*it, childField(field, "half_extents"), FixedBound::Positive,
                      collider.halfExtents, errors);
        }
    } else {
        if (object.contains("half_extents")) {
            addError(errors, "invalid-value", "circle collider must not set half_extents",
                     json{{"field", childField(field, "half_extents")}});
        }
        const auto it = object.find("radius");
        if (it == object.end()) {
            addError(errors, "missing-required-field", "circle collider requires radius",
                     json{{"field", childField(field, "radius")}});
        } else if (auto error = readFixed(*it, childField(field, "radius"), FixedBound::Positive,
                                          collider.radius)) {
            errors.push_back(std::move(*error));
        }
    }
    if (const auto it = object.find("offset"); it != object.end()) {
        parseVec2(*it, childField(field, "offset"), FixedBound::Coordinate, collider.offset,
                  errors);
    }
    if (const auto it = object.find("category"); it != object.end()) {
        if (auto error = readUInt32(*it, childField(field, "category"), collider.category)) {
            errors.push_back(std::move(*error));
        }
    }
    if (const auto it = object.find("mask"); it != object.end()) {
        if (auto error = readUInt32(*it, childField(field, "mask"), collider.mask)) {
            errors.push_back(std::move(*error));
        }
    }
}

void parseBodyComponent(const json& object, const std::string& field, RigidBody2D& body,
                        ValidationErrors& errors) {
    static const std::set<std::string> kAllowed = {"motion",        "velocity", "angular_velocity",
                                                   "gravity_scale", "friction", "restitution",
                                                   "density"};
    if (!isValidComponentField(object, kAllowed, field, "body", errors)) return;
    if (const auto it = object.find("motion"); it != object.end()) {
        if (!it->is_string()) {
            addError(errors, "invalid-type", "body motion must be a string",
                     json{{"field", childField(field, "motion")}});
        } else if (it->get<std::string>() == "static") {
            body.motion = BodyMotion::Static;
        } else if (it->get<std::string>() == "kinematic") {
            body.motion = BodyMotion::Kinematic;
        } else if (it->get<std::string>() == "dynamic") {
            body.motion = BodyMotion::Dynamic;
        } else {
            addError(errors, "invalid-value", "body motion must be static|kinematic|dynamic",
                     json{{"field", childField(field, "motion")}});
        }
    }
    if (const auto it = object.find("velocity"); it != object.end()) {
        parseVec2(*it, childField(field, "velocity"), FixedBound::Coordinate, body.velocity,
                  errors);
    }
    auto readFixedField = [&](const char* key, core::Fixed& target) {
        if (auto error = readExistingFixed(object, key, field, FixedBound::None, target)) {
            errors.push_back(std::move(*error));
        }
    };
    readFixedField("angular_velocity", body.angularVelocity);
    readFixedField("gravity_scale", body.gravityScale);
    readFixedField("friction", body.friction);
    readFixedField("restitution", body.restitution);
    readFixedField("density", body.density);
}

void parseSpriteComponent(const json& object, const std::string& field, Sprite2D& sprite,
                          ValidationErrors& errors) {
    static const std::set<std::string> kAllowed = {"sprite", "color", "material", "blend",
                                                   "layer",  "order", "y_sort"};
    if (!isValidComponentField(object, kAllowed, field, "sprite", errors)) return;
    const auto it = object.find("sprite");
    if (it == object.end()) {
        addError(errors, "missing-required-field", "sprite component requires sprite",
                 json{{"field", childField(field, "sprite")}});
    } else if (!it->is_string()) {
        addError(errors, "invalid-type", "sprite reference must be a string",
                 json{{"field", childField(field, "sprite")}});
    } else {
        sprite.sprite = it->get<std::string>();
    }
    if (const auto colorIt = object.find("color"); colorIt != object.end()) {
        if (auto error = readColor(*colorIt, childField(field, "color"), sprite.color)) {
            errors.push_back(std::move(*error));
        }
    }
    if (const auto matIt = object.find("material"); matIt != object.end()) {
        if (auto error = readMaterial(*matIt, childField(field, "material"), sprite.material)) {
            errors.push_back(std::move(*error));
        }
    }
    if (const auto blendIt = object.find("blend"); blendIt != object.end()) {
        if (auto error = readBlend(*blendIt, childField(field, "blend"), sprite.blend)) {
            errors.push_back(std::move(*error));
        }
    }
    if (const auto l = object.find("layer"); l != object.end()) {
        if (auto error = readUInt32(*l, childField(field, "layer"), sprite.layer))
            errors.push_back(std::move(*error));
    }
    if (const auto o = object.find("order"); o != object.end()) {
        if (auto error = readInt32(*o, childField(field, "order"), sprite.order))
            errors.push_back(std::move(*error));
    }
    if (const auto y = object.find("y_sort"); y != object.end()) {
        if (auto error = readBool(*y, childField(field, "y_sort"), sprite.ySort))
            errors.push_back(std::move(*error));
    }
}

void parseAnimationComponent(const json& object, const std::string& field,
                             AnimationPlayer2D& animation, ValidationErrors& errors) {
    static const std::set<std::string> kAllowed = {"animation", "playing"};
    if (!isValidComponentField(object, kAllowed, field, "animation", errors)) return;
    const auto it = object.find("animation");
    if (it == object.end()) {
        addError(errors, "missing-required-field", "animation component requires animation",
                 json{{"field", childField(field, "animation")}});
    } else if (!it->is_string()) {
        addError(errors, "invalid-type", "animation reference must be a string",
                 json{{"field", childField(field, "animation")}});
    } else {
        animation.animation = it->get<std::string>();
    }
    if (const auto playingIt = object.find("playing"); playingIt != object.end()) {
        if (auto error = readBool(*playingIt, childField(field, "playing"), animation.playing))
            errors.push_back(std::move(*error));
    }
}

void parseTilemapComponent(const json& object, const std::string& field, Tilemap2D& tilemap,
                           ValidationErrors& errors) {
    static const std::set<std::string> kAllowed = {"width", "height", "tile_size", "tile_sprites",
                                                   "tiles", "layer",  "order",     "y_sort"};
    if (!isValidComponentField(object, kAllowed, field, "tilemap", errors)) return;
    auto readRequiredU32 = [&](const char* key, std::uint32_t& target) {
        const auto it = object.find(key);
        if (it == object.end()) {
            addError(errors, "missing-required-field",
                     std::string("tilemap component requires ") + key,
                     json{{"field", childField(field, key)}});
            return;
        }
        if (auto error = readUInt32(*it, childField(field, key), target))
            errors.push_back(std::move(*error));
    };
    readRequiredU32("width", tilemap.width);
    readRequiredU32("height", tilemap.height);
    const auto sizeIt = object.find("tile_size");
    if (sizeIt == object.end()) {
        addError(errors, "missing-required-field", "tilemap component requires tile_size",
                 json{{"field", childField(field, "tile_size")}});
    } else {
        parseVec2(*sizeIt, childField(field, "tile_size"), FixedBound::Positive, tilemap.tileSize,
                  errors);
    }
    const auto spritesIt = object.find("tile_sprites");
    if (spritesIt != object.end()) {
        if (!spritesIt->is_array()) {
            addError(errors, "invalid-type", "tile_sprites must be an array",
                     json{{"field", childField(field, "tile_sprites")}});
        } else if (spritesIt->size() > kMaxTilesetSprites) {
            addError(
                errors, "out-of-range", "tile_sprites count exceeds the maximum",
                json{{"field", childField(field, "tile_sprites")}, {"limit", kMaxTilesetSprites}});
        } else {
            std::size_t i = 0;
            for (const auto& item : *spritesIt) {
                const std::string itemField =
                    childField(field, "tile_sprites") + "[" + std::to_string(i) + "]";
                if (!item.is_string()) {
                    addError(errors, "invalid-type", "tile sprite references must be strings",
                             json{{"field", itemField}});
                } else {
                    tilemap.tileSprites.push_back(item.get<std::string>());
                }
                ++i;
            }
        }
    }
    const auto tilesIt = object.find("tiles");
    if (tilesIt == object.end()) {
        addError(errors, "missing-required-field", "tilemap component requires tiles",
                 json{{"field", childField(field, "tiles")}});
    } else if (!tilesIt->is_array()) {
        addError(errors, "invalid-type", "tiles must be an array",
                 json{{"field", childField(field, "tiles")}});
    } else if (tilesIt->size() > kMaxTilemapTiles) {
        addError(errors, "out-of-range", "tiles array exceeds the maximum",
                 json{{"field", childField(field, "tiles")}, {"limit", kMaxTilemapTiles}});
    } else {
        std::size_t i = 0;
        for (const auto& item : *tilesIt) {
            std::uint32_t value = 0;
            const std::string itemField =
                childField(field, "tiles") + "[" + std::to_string(i) + "]";
            if (auto error = readUInt32(item, itemField, value)) {
                errors.push_back(std::move(*error));
            } else {
                tilemap.tiles.push_back(value);
            }
            ++i;
        }
    }
    if (const auto l = object.find("layer"); l != object.end()) {
        if (auto error = readUInt32(*l, childField(field, "layer"), tilemap.layer))
            errors.push_back(std::move(*error));
    }
    if (const auto o = object.find("order"); o != object.end()) {
        if (auto error = readInt32(*o, childField(field, "order"), tilemap.order))
            errors.push_back(std::move(*error));
    }
    if (const auto y = object.find("y_sort"); y != object.end()) {
        if (auto error = readBool(*y, childField(field, "y_sort"), tilemap.ySort))
            errors.push_back(std::move(*error));
    }
}

void parseParticlesComponent(const json& object, const std::string& field,
                             ParticleEmitter2D& emitter, ValidationErrors& errors) {
    static const std::set<std::string> kAllowed = {
        "max_particles",  "rate_per_tick", "burst_count", "one_shot",
        "lifetime_ticks", "offset",        "speed_min",   "speed_max",
        "acceleration",   "size_start",    "size_end",    "color_start",
        "color_end",      "layer",         "order",       "y_sort"};
    if (!isValidComponentField(object, kAllowed, field, "particles", errors)) return;
    auto readU32 = [&](const char* key, std::uint32_t& target) {
        if (const auto it = object.find(key); it != object.end()) {
            if (auto error = readUInt32(*it, childField(field, key), target))
                errors.push_back(std::move(*error));
        }
    };
    readU32("max_particles", emitter.maxParticles);
    readU32("burst_count", emitter.burstCount);
    readU32("lifetime_ticks", emitter.lifetimeTicks);
    readU32("layer", emitter.layer);
    if (const auto it = object.find("order"); it != object.end()) {
        if (auto error = readInt32(*it, childField(field, "order"), emitter.order))
            errors.push_back(std::move(*error));
    }
    if (const auto it = object.find("y_sort"); it != object.end()) {
        if (auto error = readBool(*it, childField(field, "y_sort"), emitter.ySort))
            errors.push_back(std::move(*error));
    }
    if (const auto it = object.find("one_shot"); it != object.end()) {
        if (auto error = readBool(*it, childField(field, "one_shot"), emitter.oneShot))
            errors.push_back(std::move(*error));
    }
    auto readFixedField = [&](const char* key, core::Fixed& target, FixedBound bound) {
        if (auto error = readExistingFixed(object, key, field, bound, target))
            errors.push_back(std::move(*error));
    };
    readFixedField("rate_per_tick", emitter.ratePerTick, FixedBound::None);
    readFixedField("speed_min", emitter.speedMin, FixedBound::None);
    readFixedField("speed_max", emitter.speedMax, FixedBound::None);
    readFixedField("size_start", emitter.sizeStart, FixedBound::Positive);
    readFixedField("size_end", emitter.sizeEnd, FixedBound::Positive);
    if (const auto it = object.find("offset"); it != object.end()) {
        parseVec2(*it, childField(field, "offset"), FixedBound::Coordinate, emitter.offset, errors);
    }
    if (const auto it = object.find("acceleration"); it != object.end()) {
        parseVec2(*it, childField(field, "acceleration"), FixedBound::Coordinate,
                  emitter.acceleration, errors);
    }
    if (const auto it = object.find("color_start"); it != object.end()) {
        if (auto error = readColor(*it, childField(field, "color_start"), emitter.colorStart))
            errors.push_back(std::move(*error));
    }
    if (const auto it = object.find("color_end"); it != object.end()) {
        if (auto error = readColor(*it, childField(field, "color_end"), emitter.colorEnd))
            errors.push_back(std::move(*error));
    }
}

void parseAudioSourceComponent(const json& object, const std::string& field, AudioSource2D& source,
                               ValidationErrors& errors) {
    static const std::set<std::string> kAllowed = {"clip",   "autoplay", "loop",
                                                   "volume", "pan",      "pitch"};
    if (!isValidComponentField(object, kAllowed, field, "audio_source", errors)) return;
    const auto it = object.find("clip");
    if (it == object.end()) {
        addError(errors, "missing-required-field", "audio_source component requires clip",
                 json{{"field", childField(field, "clip")}});
    } else if (!it->is_string()) {
        addError(errors, "invalid-type", "audio clip reference must be a string",
                 json{{"field", childField(field, "clip")}});
    } else {
        source.clip = it->get<std::string>();
    }
    if (const auto autoplay = object.find("autoplay"); autoplay != object.end()) {
        if (auto error = readBool(*autoplay, childField(field, "autoplay"), source.autoplay))
            errors.push_back(std::move(*error));
    }
    if (const auto loop = object.find("loop"); loop != object.end()) {
        if (auto error = readBool(*loop, childField(field, "loop"), source.loop))
            errors.push_back(std::move(*error));
    }
    for (const auto& [key, target] : std::vector<std::pair<const char*, core::Fixed*>>{
             {"volume", &source.volume}, {"pan", &source.pan}, {"pitch", &source.pitch}}) {
        if (auto error = readExistingFixed(object, key, field, FixedBound::None, *target)) {
            errors.push_back(std::move(*error));
        }
    }
}

void parseEntity(const json& value, const std::string& field, SceneEntity& entity,
                 ValidationErrors& errors) {
    if (!value.is_object()) {
        addError(errors, "invalid-type", "entity must be an object", json{{"field", field}});
        return;
    }
    for (const auto& [key, ignored] : value.items()) {
        (void)ignored;
        if (key != "id" && key != "name" && key != "parent" && key != "components") {
            addError(errors, "unknown-field", "unknown field in entity",
                     json{{"field", childField(field, key)}});
        }
    }
    const auto idIt = value.find("id");
    if (idIt == value.end()) {
        addError(errors, "missing-required-field", "entity requires id",
                 json{{"field", childField(field, "id")}});
    } else if (!idIt->is_string()) {
        addError(errors, "invalid-type", "entity id must be a string",
                 json{{"field", childField(field, "id")}});
    } else {
        const std::string& id = idIt->get_ref<const std::string&>();
        if (!core::isSafeFileId(id)) {
            addError(errors, "invalid-id", "entity id must be a safe lowercase id (max 64 chars)",
                     json{{"field", childField(field, "id")}});
        } else {
            entity.id = id;
        }
    }
    const auto nameIt = value.find("name");
    if (nameIt == value.end()) {
        entity.name = entity.id;
    } else if (!nameIt->is_string()) {
        addError(errors, "invalid-type", "entity name must be a string",
                 json{{"field", childField(field, "name")}});
    } else {
        const std::string& name = nameIt->get_ref<const std::string&>();
        if (name.empty()) {
            // Empty entity name canonicalizes like an omitted name (display name = id).
            entity.name = entity.id;
        } else {
            entity.name = name;
            validateDisplayName(entity.name, childField(field, "name"), errors);
        }
    }
    const auto parentIt = value.find("parent");
    if (parentIt != value.end()) {
        if (!parentIt->is_string()) {
            addError(errors, "invalid-type", "entity parent must be a string",
                     json{{"field", childField(field, "parent")}});
        } else {
            entity.parent = parentIt->get<std::string>();
        }
    }
    const auto componentsIt = value.find("components");
    if (componentsIt == value.end()) return;
    if (!componentsIt->is_object()) {
        addError(errors, "invalid-type", "components must be an object",
                 json{{"field", childField(field, "components")}});
        return;
    }
    const std::string componentsField = childField(field, "components");
    static const std::set<std::string> kComponents = {"transform", "quad",      "collider",
                                                      "body",      "sprite",    "animation",
                                                      "tilemap",   "particles", "audio_source"};
    for (const auto& [name, ignored] : componentsIt->items()) {
        (void)ignored;
        if (kComponents.count(name) == 0) {
            addError(errors, "unknown-component", "unknown component name: " + name,
                     json{{"field", childField(componentsField, name)}});
        }
    }
    if (const auto it = componentsIt->find("transform"); it != componentsIt->end()) {
        Transform2D transform;
        parseTransformComponent(*it, childField(componentsField, "transform"), transform, errors);
        entity.transform = transform;
    }
    if (const auto it = componentsIt->find("quad"); it != componentsIt->end()) {
        Quad2D quad;
        parseQuadComponent(*it, childField(componentsField, "quad"), quad, errors);
        entity.quad = quad;
    }
    if (const auto it = componentsIt->find("collider"); it != componentsIt->end()) {
        Collider2D collider;
        parseColliderComponent(*it, childField(componentsField, "collider"), collider, errors);
        entity.collider = collider;
    }
    if (const auto it = componentsIt->find("body"); it != componentsIt->end()) {
        RigidBody2D body;
        parseBodyComponent(*it, childField(componentsField, "body"), body, errors);
        entity.body = body;
    }
    if (const auto it = componentsIt->find("sprite"); it != componentsIt->end()) {
        Sprite2D sprite;
        parseSpriteComponent(*it, childField(componentsField, "sprite"), sprite, errors);
        entity.sprite = sprite;
    }
    if (const auto it = componentsIt->find("animation"); it != componentsIt->end()) {
        AnimationPlayer2D animation;
        parseAnimationComponent(*it, childField(componentsField, "animation"), animation, errors);
        entity.animation = animation;
    }
    if (const auto it = componentsIt->find("tilemap"); it != componentsIt->end()) {
        Tilemap2D tilemap;
        parseTilemapComponent(*it, childField(componentsField, "tilemap"), tilemap, errors);
        entity.tilemap = tilemap;
    }
    if (const auto it = componentsIt->find("particles"); it != componentsIt->end()) {
        ParticleEmitter2D particles;
        parseParticlesComponent(*it, childField(componentsField, "particles"), particles, errors);
        entity.particles = particles;
    }
    if (const auto it = componentsIt->find("audio_source"); it != componentsIt->end()) {
        AudioSource2D audio;
        parseAudioSourceComponent(*it, childField(componentsField, "audio_source"), audio, errors);
        entity.audioSource = audio;
    }
}

std::string overrideComponent(const std::string& path) {
    if (path.rfind("/transform/", 0) == 0) return "transform";
    if (path.rfind("/quad/", 0) == 0) return "quad";
    return {};
}

bool classifyOverridePath(const std::string& path, OverrideFieldKind& kind) {
    if (path == "/transform/position/x" || path == "/transform/position/y" ||
        path == "/transform/scale/x" || path == "/transform/scale/y") {
        kind = OverrideFieldKind::Coordinate;
        return true;
    }
    if (path == "/transform/rotation") {
        kind = OverrideFieldKind::Rotation;
        return true;
    }
    if (path == "/quad/size/x" || path == "/quad/size/y") {
        kind = OverrideFieldKind::Positive;
        return true;
    }
    if (path == "/quad/color") {
        kind = OverrideFieldKind::Color;
        return true;
    }
    if (path == "/quad/material") {
        kind = OverrideFieldKind::Material;
        return true;
    }
    if (path == "/quad/blend") {
        kind = OverrideFieldKind::Blend;
        return true;
    }
    if (path == "/quad/layer") {
        kind = OverrideFieldKind::Layer;
        return true;
    }
    if (path == "/quad/order") {
        kind = OverrideFieldKind::Order;
        return true;
    }
    if (path == "/quad/y_sort") {
        kind = OverrideFieldKind::YSort;
        return true;
    }
    return false;
}

void validateOverrideValue(const std::string& path, const json& value, const std::string& field,
                           ValidationErrors& errors) {
    OverrideFieldKind kind{};
    if (!classifyOverridePath(path, kind)) return;
    std::optional<core::ErrorRecord> error;
    switch (kind) {
        case OverrideFieldKind::Coordinate:
        case OverrideFieldKind::Rotation:
        case OverrideFieldKind::Positive: {
            core::Fixed ignored;
            const FixedBound bound =
                kind == OverrideFieldKind::Coordinate
                    ? FixedBound::Coordinate
                    : (kind == OverrideFieldKind::Rotation ? FixedBound::None
                                                           : FixedBound::Positive);
            error = readFixed(value, field, bound, ignored);
            break;
        }
        case OverrideFieldKind::Color: {
            ColorRGBA ignored;
            error = readColor(value, field, ignored);
            break;
        }
        case OverrideFieldKind::Material: {
            QuadMaterial ignored;
            error = readMaterial(value, field, ignored);
            break;
        }
        case OverrideFieldKind::Blend: {
            QuadBlend ignored;
            error = readBlend(value, field, ignored);
            break;
        }
        case OverrideFieldKind::Layer: {
            std::uint32_t ignored = 0;
            error = readUInt32(value, field, ignored);
            break;
        }
        case OverrideFieldKind::Order: {
            std::int32_t ignored = 0;
            error = readInt32(value, field, ignored);
            break;
        }
        case OverrideFieldKind::YSort: {
            bool ignored = false;
            error = readBool(value, field, ignored);
            break;
        }
    }
    if (error) errors.push_back(std::move(*error));
}

void parseOverride(const json& value, const std::string& field, PrefabOverride& override,
                   ValidationErrors& errors) {
    if (!value.is_object()) {
        addError(errors, "invalid-type", "override must be an object", json{{"field", field}});
        return;
    }
    for (const auto& [key, ignored] : value.items()) {
        (void)ignored;
        if (key != "entity" && key != "path" && key != "value") {
            addError(errors, "unknown-field", "unknown field in override",
                     json{{"field", childField(field, key)}});
        }
    }
    bool pathValid = false;
    const auto entityIt = value.find("entity");
    if (entityIt == value.end()) {
        addError(errors, "missing-required-field", "override requires entity",
                 json{{"field", childField(field, "entity")}});
    } else if (!entityIt->is_string()) {
        addError(errors, "invalid-type", "override entity must be a string",
                 json{{"field", childField(field, "entity")}});
    } else {
        override.entity = entityIt->get<std::string>();
        if (!core::isSafeFileId(override.entity)) {
            addError(errors, "invalid-id", "override entity must be a safe prefab entity id",
                     json{{"field", childField(field, "entity")}});
        }
    }
    const auto pathIt = value.find("path");
    if (pathIt == value.end()) {
        addError(errors, "missing-required-field", "override requires path",
                 json{{"field", childField(field, "path")}});
    } else if (!pathIt->is_string()) {
        addError(errors, "invalid-type", "override path must be a string",
                 json{{"field", childField(field, "path")}});
    } else {
        override.path = pathIt->get<std::string>();
        OverrideFieldKind kind{};
        pathValid = classifyOverridePath(override.path, kind);
        if (!pathValid) {
            addError(errors, "invalid-override-path",
                     "override path must target an existing component field",
                     json{{"field", childField(field, "path")}, {"path", override.path}});
        }
    }
    const auto valueIt = value.find("value");
    if (valueIt == value.end()) {
        addError(errors, "missing-required-field", "override requires value",
                 json{{"field", childField(field, "value")}});
    } else {
        override.value = *valueIt;
        if (pathValid) {
            validateOverrideValue(override.path, *valueIt, childField(field, "value"), errors);
        }
    }
}

void parseInstance(const json& value, const std::string& field, PrefabInstance& instance,
                   ValidationErrors& errors) {
    if (!value.is_object()) {
        addError(errors, "invalid-type", "prefab instance must be an object",
                 json{{"field", field}});
        return;
    }
    for (const auto& [key, ignored] : value.items()) {
        (void)ignored;
        if (key != "id" && key != "prefab" && key != "parent" && key != "overrides") {
            addError(errors, "unknown-field", "unknown field in prefab instance",
                     json{{"field", childField(field, key)}});
        }
    }
    const auto idIt = value.find("id");
    if (idIt == value.end()) {
        addError(errors, "missing-required-field", "prefab instance requires id",
                 json{{"field", childField(field, "id")}});
    } else if (!idIt->is_string()) {
        addError(errors, "invalid-type", "prefab instance id must be a string",
                 json{{"field", childField(field, "id")}});
    } else {
        instance.id = idIt->get<std::string>();
        if (!core::isSafeFileId(instance.id)) {
            addError(errors, "invalid-id", "prefab instance id must be a safe lowercase id",
                     json{{"field", childField(field, "id")}});
        }
    }
    const auto prefabIt = value.find("prefab");
    if (prefabIt == value.end()) {
        addError(errors, "missing-required-field", "prefab instance requires prefab",
                 json{{"field", childField(field, "prefab")}});
    } else if (!prefabIt->is_string()) {
        addError(errors, "invalid-type", "prefab reference must be a string",
                 json{{"field", childField(field, "prefab")}});
    } else {
        instance.prefab = prefabIt->get<std::string>();
        if (!core::isSafeFileId(instance.prefab)) {
            addError(errors, "invalid-id", "prefab reference must be a safe prefab id",
                     json{{"field", childField(field, "prefab")}});
        }
    }
    const auto parentIt = value.find("parent");
    if (parentIt != value.end()) {
        if (!parentIt->is_string()) {
            addError(errors, "invalid-type", "prefab instance parent must be a string",
                     json{{"field", childField(field, "parent")}});
        } else {
            instance.parent = parentIt->get<std::string>();
        }
    }
    const auto overridesIt = value.find("overrides");
    if (overridesIt == value.end()) return;
    if (!overridesIt->is_array()) {
        addError(errors, "invalid-type", "overrides must be an array",
                 json{{"field", childField(field, "overrides")}});
        return;
    }
    if (overridesIt->size() > kMaxOverridesPerInstance) {
        addError(
            errors, "out-of-range", "override count exceeds the maximum",
            json{{"field", childField(field, "overrides")}, {"limit", kMaxOverridesPerInstance}});
        return;
    }
    std::size_t index = 0;
    for (const auto& item : *overridesIt) {
        PrefabOverride override;
        parseOverride(item, childField(field, "overrides") + "[" + std::to_string(index) + "]",
                      override, errors);
        instance.overrides.push_back(std::move(override));
        ++index;
    }
}

void validateEntityList(const std::vector<SceneEntity>& entities, bool isPrefab,
                        ValidationErrors& errors) {
    if (entities.size() > kMaxDocumentEntities) {
        addError(errors, "out-of-range", "entity count exceeds the maximum",
                 json{{"field", "entities"}, {"limit", kMaxDocumentEntities}});
        return;
    }
    if (isPrefab && entities.empty()) {
        addError(errors, "invalid-value", "prefab must contain at least one entity",
                 json{{"field", "entities"}});
        return;
    }
    std::map<std::string, std::size_t> byId;
    for (std::size_t i = 0; i < entities.size(); ++i) {
        const SceneEntity& entity = entities[i];
        const std::string field = "entities[" + std::to_string(i) + "]";
        if (!core::isSafeFileId(entity.id)) {
            addError(errors, "invalid-id", "entity id must be a safe lowercase id",
                     json{{"field", childField(field, "id")}});
            continue;
        }
        if (byId.count(entity.id) != 0) {
            addError(errors, "duplicate-id", "duplicate entity id: " + entity.id,
                     json{{"field", childField(field, "id")}, {"id", entity.id}});
            continue;
        }
        byId.emplace(entity.id, i);
    }
    for (std::size_t i = 0; i < entities.size(); ++i) {
        const SceneEntity& entity = entities[i];
        const std::string field = "entities[" + std::to_string(i) + "]";
        if (!entity.name.empty() && entity.name != entity.id) {
            validateDisplayName(entity.name, childField(field, "name"), errors);
        }
        if (!entity.parent.empty()) {
            if (entity.parent == entity.id) {
                addError(errors, "parent-cycle", "an entity cannot be its own parent",
                         json{{"entity", entity.id}, {"field", childField(field, "parent")}});
            } else if (!core::isSafeFileId(entity.parent)) {
                addError(errors, "invalid-id", "parent must be a safe entity id",
                         json{{"field", childField(field, "parent")}});
            } else if (byId.count(entity.parent) == 0) {
                addError(errors, "unknown-parent", "parent entity is not in this document",
                         json{{"entity", entity.id},
                              {"parent", entity.parent},
                              {"field", childField(field, "parent")}});
            }
        }
        if (entity.transform) {
            if (!isCoordinateInBounds(entity.transform->position.x) ||
                !isCoordinateInBounds(entity.transform->position.y) ||
                !isCoordinateInBounds(entity.transform->scale.x) ||
                !isCoordinateInBounds(entity.transform->scale.y)) {
                addError(errors, "out-of-range",
                         "transform position/scale exceeds the safe coordinate range",
                         json{{"entity", entity.id}, {"field", childField(field, "components")}});
            }
        }
        if (entity.quad) {
            const Quad2D& quad = *entity.quad;
            if (quad.size.x.backing() <= 0 || quad.size.y.backing() <= 0 ||
                quad.size.x.backing() > kMaxCoordinateBacking ||
                quad.size.y.backing() > kMaxCoordinateBacking) {
                addError(errors, "out-of-range",
                         "quad size must be positive and within the safe coordinate range",
                         json{{"entity", entity.id}, {"field", childField(field, "components")}});
            }
            if (static_cast<unsigned>(quad.material) > 3 || static_cast<unsigned>(quad.blend) > 2) {
                addError(errors, "invalid-value", "quad enum value is out of range",
                         json{{"entity", entity.id}, {"field", childField(field, "components")}});
            }
        }
        const auto addComponentError = [&](const std::optional<core::ErrorRecord>& error) {
            if (!error) return;
            core::ErrorRecord copy = *error;
            copy.context["entity"] = entity.id;
            errors.push_back(std::move(copy));
        };
        if (entity.collider)
            addComponentError(validateCollider2D(*entity.collider, "components.collider"));
        if (entity.body) addComponentError(validateRigidBody2D(*entity.body, "components.body"));
        if (entity.sprite) addComponentError(validateSprite2D(*entity.sprite, "components.sprite"));
        if (entity.animation) {
            addComponentError(validateAnimationPlayer2D(*entity.animation, "components.animation"));
        }
        if (entity.tilemap)
            addComponentError(validateTilemap2D(*entity.tilemap, "components.tilemap"));
        if (entity.particles) {
            addComponentError(validateParticleEmitter2D(*entity.particles, "components.particles"));
        }
        if (entity.audioSource) {
            addComponentError(
                validateAudioSource2D(*entity.audioSource, "components.audio_source"));
        }
        if ((entity.collider || entity.body) && !entity.parent.empty()) {
            addError(errors, "invalid-value",
                     "physics collider/body must be a root entity in M8b.1",
                     json{{"entity", entity.id}, {"field", childField(field, "parent")}});
        }
    }
    // Cycle and depth detection by walking parent chains.
    for (std::size_t i = 0; i < entities.size(); ++i) {
        const SceneEntity& entity = entities[i];
        if (entity.parent.empty()) continue;
        std::set<std::string> seen;
        seen.insert(entity.id);
        std::string cursor = entity.parent;
        std::int32_t depth = 1;
        bool cycleReported = false;
        while (!cursor.empty()) {
            if (seen.count(cursor) != 0) {
                addError(errors, "parent-cycle", "parent hierarchy contains a cycle",
                         json{{"entity", entity.id}});
                cycleReported = true;
                break;
            }
            seen.insert(cursor);
            const auto it = byId.find(cursor);
            if (it == byId.end()) break;  // missing parent already reported
            if (depth > kMaxHierarchyDepth) {
                addError(errors, "out-of-range", "parent hierarchy depth exceeds the maximum",
                         json{{"entity", entity.id}, {"max_depth", kMaxHierarchyDepth}});
                cycleReported = true;
                break;
            }
            cursor = entities[it->second].parent;
            ++depth;
        }
        (void)cycleReported;
    }
    if (isPrefab) {
        std::size_t roots = 0;
        for (const SceneEntity& entity : entities) {
            if (entity.parent.empty()) ++roots;
        }
        if (roots != 1) {
            addError(errors, "invalid-value", "prefab must have exactly one root entity",
                     json{{"field", "entities"}, {"roots", roots}});
        }
    }
}

void validateInstanceList(const SceneDocument& scene, ValidationErrors& errors) {
    if (scene.prefabInstances.size() > kMaxPrefabInstances) {
        addError(errors, "out-of-range", "prefab instance count exceeds the maximum",
                 json{{"field", "prefab_instances"}, {"limit", kMaxPrefabInstances}});
        return;
    }
    std::set<std::string> sceneEntityIds;
    for (const SceneEntity& entity : scene.entities)
        sceneEntityIds.insert(entity.id);
    std::set<std::string> namespaceIds = sceneEntityIds;
    for (std::size_t i = 0; i < scene.prefabInstances.size(); ++i) {
        const PrefabInstance& instance = scene.prefabInstances[i];
        const std::string field = "prefab_instances[" + std::to_string(i) + "]";
        if (!core::isSafeFileId(instance.id)) {
            addError(errors, "invalid-id", "prefab instance id must be a safe lowercase id",
                     json{{"field", childField(field, "id")}});
        } else if (!namespaceIds.insert(instance.id).second) {
            addError(errors, "duplicate-id", "prefab instance id collides in scene namespace",
                     json{{"field", childField(field, "id")}, {"id", instance.id}});
        }
        if (!core::isSafeFileId(instance.prefab)) {
            addError(errors, "invalid-id", "prefab reference must be a safe lowercase id",
                     json{{"field", childField(field, "prefab")}});
        }
        if (!instance.parent.empty()) {
            if (!core::isSafeFileId(instance.parent)) {
                addError(errors, "invalid-id", "prefab instance parent must be a safe entity id",
                         json{{"field", childField(field, "parent")}});
            } else if (sceneEntityIds.count(instance.parent) == 0) {
                addError(errors, "unknown-parent",
                         "prefab instance parent must be a scene-owned entity",
                         json{{"field", childField(field, "parent")}, {"parent", instance.parent}});
            }
        }
        if (instance.overrides.size() > kMaxOverridesPerInstance) {
            addError(errors, "out-of-range", "override count exceeds the maximum",
                     json{{"field", childField(field, "overrides")},
                          {"limit", kMaxOverridesPerInstance}});
            continue;
        }
        std::set<std::pair<std::string, std::string>> seenTargets;
        for (std::size_t j = 0; j < instance.overrides.size(); ++j) {
            const PrefabOverride& override = instance.overrides[j];
            const std::string overrideField =
                childField(field, "overrides") + "[" + std::to_string(j) + "]";
            if (!core::isSafeFileId(override.entity)) {
                addError(errors, "invalid-id", "override entity must be a safe prefab entity id",
                         json{{"field", childField(overrideField, "entity")}});
            }
            OverrideFieldKind kind{};
            if (!classifyOverridePath(override.path, kind)) {
                addError(
                    errors, "invalid-override-path",
                    "override path must target an existing component field",
                    json{{"field", childField(overrideField, "path")}, {"path", override.path}});
            }
            if (!seenTargets.insert({override.entity, override.path}).second) {
                addError(errors, "duplicate-override", "duplicate override target",
                         json{{"field", childField(overrideField, "path")},
                              {"entity", override.entity},
                              {"path", override.path}});
            }
            validateOverrideValue(override.path, override.value, childField(overrideField, "value"),
                                  errors);
        }
    }
}

void validateSceneModel(const SceneDocument& scene, ValidationErrors& errors) {
    if (scene.formatVersion != kSceneFormatVersion) {
        addError(errors, "unsupported-format-version", "scene format_version must be 1",
                 json{{"field", "format_version"}});
    }
    if (!core::isSafeFileId(scene.id)) {
        addError(errors, "invalid-id", "scene id must be a safe lowercase id",
                 json{{"field", "id"}});
    }
    validateDisplayName(scene.name, "name", errors);
    validateEntityList(scene.entities, false, errors);
    validateInstanceList(scene, errors);
}

void validatePrefabModel(const PrefabDocument& prefab, ValidationErrors& errors) {
    if (prefab.formatVersion != kSceneFormatVersion) {
        addError(errors, "unsupported-format-version", "prefab format_version must be 1",
                 json{{"field", "format_version"}});
    }
    if (!core::isSafeFileId(prefab.id)) {
        addError(errors, "invalid-id", "prefab id must be a safe lowercase id",
                 json{{"field", "id"}});
    }
    validateDisplayName(prefab.name, "name", errors);
    validateEntityList(prefab.entities, true, errors);
}

void parseHeader(const json& object, bool isPrefab, std::int32_t& formatVersion, std::string& id,
                 std::string& name, ValidationErrors& errors) {
    (void)isPrefab;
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
        } else if (parsed != kSceneFormatVersion) {
            addError(errors, "unsupported-format-version", "unsupported format_version",
                     json{{"field", "format_version"}, {"value", parsed}});
        } else {
            formatVersion = kSceneFormatVersion;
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

void parseEntitiesField(const json& object, std::vector<SceneEntity>& entities,
                        ValidationErrors& errors) {
    const auto entitiesIt = object.find("entities");
    if (entitiesIt == object.end()) {
        addError(errors, "missing-required-field", "missing required field: entities",
                 json{{"field", "entities"}});
        return;
    }
    if (!entitiesIt->is_array()) {
        addError(errors, "invalid-type", "entities must be an array", json{{"field", "entities"}});
        return;
    }
    if (entitiesIt->size() > kMaxDocumentEntities) {
        addError(errors, "out-of-range", "entity count exceeds the maximum",
                 json{{"field", "entities"}, {"limit", kMaxDocumentEntities}});
        return;
    }
    std::size_t index = 0;
    for (const auto& item : *entitiesIt) {
        SceneEntity entity;
        parseEntity(item, "entities[" + std::to_string(index) + "]", entity, errors);
        entities.push_back(std::move(entity));
        ++index;
    }
}

std::optional<core::ErrorRecord> applyOverrideFields(const std::string& path, const json& value,
                                                     const std::string& field,
                                                     std::optional<Transform2D>& transform,
                                                     std::optional<Quad2D>& quad) {
    OverrideFieldKind kind{};
    if (!classifyOverridePath(path, kind)) {
        return core::ErrorRecord("invalid-override-path",
                                 "override path must target an existing component field",
                                 json{{"field", field}, {"path", path}});
    }
    const bool targetsTransform = overrideComponent(path) == "transform";
    if (targetsTransform && !transform) {
        return core::ErrorRecord("invalid-override-path",
                                 "override targets a transform component the entity does not have",
                                 json{{"field", field}, {"path", path}});
    }
    if (!targetsTransform && !quad) {
        return core::ErrorRecord("invalid-override-path",
                                 "override targets a quad component the entity does not have",
                                 json{{"field", field}, {"path", path}});
    }

    if (kind == OverrideFieldKind::Coordinate || kind == OverrideFieldKind::Rotation ||
        kind == OverrideFieldKind::Positive) {
        core::Fixed parsed;
        const FixedBound bound =
            kind == OverrideFieldKind::Coordinate
                ? FixedBound::Coordinate
                : (kind == OverrideFieldKind::Rotation ? FixedBound::None : FixedBound::Positive);
        if (auto error = readFixed(value, field, bound, parsed)) return error;
        if (targetsTransform) {
            if (path == "/transform/position/x") {
                transform->position.x = parsed;
            } else if (path == "/transform/position/y") {
                transform->position.y = parsed;
            } else if (path == "/transform/rotation") {
                transform->rotation = normalizeTurns(parsed);
            } else if (path == "/transform/scale/x") {
                transform->scale.x = parsed;
            } else if (path == "/transform/scale/y") {
                transform->scale.y = parsed;
            }
        } else {
            if (path == "/quad/size/x") {
                quad->size.x = parsed;
            } else if (path == "/quad/size/y") {
                quad->size.y = parsed;
            }
        }
        return std::nullopt;
    }
    switch (kind) {
        case OverrideFieldKind::Color: {
            ColorRGBA parsed;
            if (auto error = readColor(value, field, parsed)) return error;
            quad->color = parsed;
            return std::nullopt;
        }
        case OverrideFieldKind::Material: {
            QuadMaterial parsed;
            if (auto error = readMaterial(value, field, parsed)) return error;
            quad->material = parsed;
            return std::nullopt;
        }
        case OverrideFieldKind::Blend: {
            QuadBlend parsed;
            if (auto error = readBlend(value, field, parsed)) return error;
            quad->blend = parsed;
            return std::nullopt;
        }
        case OverrideFieldKind::Layer: {
            std::uint32_t parsed = 0;
            if (auto error = readUInt32(value, field, parsed)) return error;
            quad->layer = parsed;
            return std::nullopt;
        }
        case OverrideFieldKind::Order: {
            std::int32_t parsed = 0;
            if (auto error = readInt32(value, field, parsed)) return error;
            quad->order = parsed;
            return std::nullopt;
        }
        case OverrideFieldKind::YSort: {
            bool parsed = false;
            if (auto error = readBool(value, field, parsed)) return error;
            quad->ySort = parsed;
            return std::nullopt;
        }
        default:
            break;
    }
    return core::ErrorRecord("invalid-override-path", "unsupported override field",
                             json{{"field", field}, {"path", path}});
}

json vecToJSON(const Vec2Fixed& value) {
    return json{{"x", value.x.toString()}, {"y", value.y.toString()}};
}

json transformToJSON(const Transform2D& transform) {
    return json{{"position", vecToJSON(transform.position)},
                {"rotation", normalizeTurns(transform.rotation).toString()},
                {"scale", vecToJSON(transform.scale)}};
}

json quadToJSON(const Quad2D& quad) {
    json out = json::object();
    out["size"] = vecToJSON(quad.size);
    if (quad.color != ColorRGBA{}) out["color"] = formatColor(quad.color);
    if (quad.material != QuadMaterial::Unlit) out["material"] = materialName(quad.material);
    if (quad.blend != QuadBlend::Alpha) out["blend"] = blendName(quad.blend);
    if (quad.layer != 0) out["layer"] = quad.layer;
    if (quad.order != 0) out["order"] = quad.order;
    if (quad.ySort) out["y_sort"] = true;
    return out;
}

json colliderToJSON(const Collider2D& collider) {
    json out = json::object();
    if (collider.shape == ColliderShape::Circle) {
        out["shape"] = "circle";
        out["radius"] = collider.radius.toString();
    } else {
        out["half_extents"] = vecToJSON(collider.halfExtents);
    }
    if (collider.offset.x.backing() != 0 || collider.offset.y.backing() != 0) {
        out["offset"] = vecToJSON(collider.offset);
    }
    if (collider.category != 1) out["category"] = collider.category;
    if (collider.mask != 0xFFFFFFFFu) out["mask"] = collider.mask;
    return out;
}

json bodyToJSON(const RigidBody2D& body) {
    const RigidBody2D defaults;
    json out = json::object();
    if (body.motion == BodyMotion::Kinematic) {
        out["motion"] = "kinematic";
    } else if (body.motion == BodyMotion::Dynamic) {
        out["motion"] = "dynamic";
    }
    if (body.velocity.x.backing() != 0 || body.velocity.y.backing() != 0) {
        out["velocity"] = vecToJSON(body.velocity);
    }
    if (body.angularVelocity.backing() != 0) {
        out["angular_velocity"] = body.angularVelocity.toString();
    }
    if (body.gravityScale != defaults.gravityScale) {
        out["gravity_scale"] = body.gravityScale.toString();
    }
    if (body.friction != defaults.friction) out["friction"] = body.friction.toString();
    if (body.restitution.backing() != 0) out["restitution"] = body.restitution.toString();
    if (body.density != defaults.density) out["density"] = body.density.toString();
    return out;
}

json spriteToJSON(const Sprite2D& sprite) {
    json out = json::object();
    out["sprite"] = sprite.sprite;
    if (sprite.color != ColorRGBA{}) out["color"] = formatColor(sprite.color);
    if (sprite.material != QuadMaterial::Unlit) out["material"] = materialName(sprite.material);
    if (sprite.blend != QuadBlend::Alpha) out["blend"] = blendName(sprite.blend);
    if (sprite.layer != 0) out["layer"] = sprite.layer;
    if (sprite.order != 0) out["order"] = sprite.order;
    if (sprite.ySort) out["y_sort"] = true;
    return out;
}

json animationToJSON(const AnimationPlayer2D& animation) {
    json out = json::object();
    out["animation"] = animation.animation;
    if (!animation.playing) out["playing"] = false;
    return out;
}

json tilemapToJSON(const Tilemap2D& tilemap) {
    json out = json::object();
    out["width"] = tilemap.width;
    out["height"] = tilemap.height;
    out["tile_size"] = vecToJSON(tilemap.tileSize);
    if (!tilemap.tileSprites.empty()) out["tile_sprites"] = tilemap.tileSprites;
    json tiles = json::array();
    for (const std::uint32_t tile : tilemap.tiles)
        tiles.push_back(tile);
    out["tiles"] = std::move(tiles);
    if (tilemap.layer != 0) out["layer"] = tilemap.layer;
    if (tilemap.order != 0) out["order"] = tilemap.order;
    if (tilemap.ySort) out["y_sort"] = true;
    return out;
}

json particlesToJSON(const ParticleEmitter2D& emitter) {
    const ParticleEmitter2D defaults;
    json out = json::object();
    if (emitter.maxParticles != defaults.maxParticles) out["max_particles"] = emitter.maxParticles;
    if (emitter.ratePerTick.backing() != 0) out["rate_per_tick"] = emitter.ratePerTick.toString();
    if (emitter.burstCount != 0) out["burst_count"] = emitter.burstCount;
    if (emitter.oneShot) out["one_shot"] = true;
    if (emitter.lifetimeTicks != defaults.lifetimeTicks) {
        out["lifetime_ticks"] = emitter.lifetimeTicks;
    }
    if (emitter.offset.x.backing() != 0 || emitter.offset.y.backing() != 0) {
        out["offset"] = vecToJSON(emitter.offset);
    }
    if (emitter.speedMin.backing() != 0) out["speed_min"] = emitter.speedMin.toString();
    if (emitter.speedMax.backing() != 0) out["speed_max"] = emitter.speedMax.toString();
    if (emitter.acceleration.x.backing() != 0 || emitter.acceleration.y.backing() != 0) {
        out["acceleration"] = vecToJSON(emitter.acceleration);
    }
    if (emitter.sizeStart != defaults.sizeStart) out["size_start"] = emitter.sizeStart.toString();
    if (emitter.sizeEnd != defaults.sizeEnd) out["size_end"] = emitter.sizeEnd.toString();
    if (emitter.colorStart != ColorRGBA{}) out["color_start"] = formatColor(emitter.colorStart);
    if (emitter.colorEnd != ColorRGBA{}) out["color_end"] = formatColor(emitter.colorEnd);
    if (emitter.layer != 0) out["layer"] = emitter.layer;
    if (emitter.order != 0) out["order"] = emitter.order;
    if (emitter.ySort) out["y_sort"] = true;
    return out;
}

json audioSourceToJSON(const AudioSource2D& source) {
    const AudioSource2D defaults;
    json out = json::object();
    out["clip"] = source.clip;
    if (!source.autoplay) out["autoplay"] = false;
    if (source.loop) out["loop"] = true;
    if (source.volume != defaults.volume) out["volume"] = source.volume.toString();
    if (source.pan.backing() != 0) out["pan"] = source.pan.toString();
    if (source.pitch != defaults.pitch) out["pitch"] = source.pitch.toString();
    return out;
}

json entityToJSON(const SceneEntity& entity) {
    json components = json::object();
    if (entity.animation) components["animation"] = animationToJSON(*entity.animation);
    if (entity.audioSource) components["audio_source"] = audioSourceToJSON(*entity.audioSource);
    if (entity.body) components["body"] = bodyToJSON(*entity.body);
    if (entity.collider) components["collider"] = colliderToJSON(*entity.collider);
    if (entity.particles) components["particles"] = particlesToJSON(*entity.particles);
    if (entity.quad) components["quad"] = quadToJSON(*entity.quad);
    if (entity.sprite) components["sprite"] = spriteToJSON(*entity.sprite);
    if (entity.tilemap) components["tilemap"] = tilemapToJSON(*entity.tilemap);
    if (entity.transform) components["transform"] = transformToJSON(*entity.transform);
    json out = json::object();
    if (!components.empty()) out["components"] = std::move(components);
    out["id"] = entity.id;
    if (!entity.name.empty() && entity.name != entity.id) out["name"] = entity.name;
    if (!entity.parent.empty()) out["parent"] = entity.parent;
    return out;
}

json canonicalOverrideValue(const std::string& path, const json& value) {
    OverrideFieldKind kind{};
    if (!classifyOverridePath(path, kind)) return value;
    switch (kind) {
        case OverrideFieldKind::Coordinate:
        case OverrideFieldKind::Rotation:
        case OverrideFieldKind::Positive: {
            core::Fixed parsed;
            const FixedBound bound =
                kind == OverrideFieldKind::Coordinate
                    ? FixedBound::Coordinate
                    : (kind == OverrideFieldKind::Rotation ? FixedBound::None
                                                           : FixedBound::Positive);
            if (readFixed(value, "value", bound, parsed)) return value;
            if (kind == OverrideFieldKind::Rotation) parsed = normalizeTurns(parsed);
            return parsed.toString();
        }
        case OverrideFieldKind::Color: {
            ColorRGBA parsed;
            if (readColor(value, "value", parsed)) return value;
            return formatColor(parsed);
        }
        case OverrideFieldKind::Material: {
            QuadMaterial parsed;
            if (readMaterial(value, "value", parsed)) return value;
            return materialName(parsed);
        }
        case OverrideFieldKind::Blend: {
            QuadBlend parsed;
            if (readBlend(value, "value", parsed)) return value;
            return blendName(parsed);
        }
        case OverrideFieldKind::Layer: {
            std::uint32_t parsed = 0;
            if (readUInt32(value, "value", parsed)) return value;
            return parsed;
        }
        case OverrideFieldKind::Order: {
            std::int32_t parsed = 0;
            if (readInt32(value, "value", parsed)) return value;
            return parsed;
        }
        case OverrideFieldKind::YSort: {
            bool parsed = false;
            if (readBool(value, "value", parsed)) return value;
            return parsed;
        }
    }
    return value;
}

json overrideToJSON(const PrefabOverride& override) {
    return json{{"entity", override.entity},
                {"path", override.path},
                {"value", canonicalOverrideValue(override.path, override.value)}};
}

json instanceToJSON(const PrefabInstance& instance) {
    json out = json::object();
    out["id"] = instance.id;
    if (!instance.parent.empty()) out["parent"] = instance.parent;
    if (!instance.overrides.empty()) {
        std::vector<PrefabOverride> sorted = instance.overrides;
        std::sort(sorted.begin(), sorted.end(),
                  [](const PrefabOverride& a, const PrefabOverride& b) {
                      if (a.entity != b.entity) return a.entity < b.entity;
                      return a.path < b.path;
                  });
        json overrides = json::array();
        for (const PrefabOverride& override : sorted) {
            overrides.push_back(overrideToJSON(override));
        }
        out["overrides"] = std::move(overrides);
    }
    out["prefab"] = instance.prefab;
    return out;
}

struct CachedPrefab {
    const PrefabDocument* document = nullptr;
    bool valid = false;
    std::map<std::string, const SceneEntity*> byId;
    std::vector<const SceneEntity*> sortedEntities;
};

/// Resolve each referenced prefab once (no TOCTOU/double lookup within a call),
/// validate the returned prefab model once, and check instance override targets
/// with stable numeric document-path error context.
void resolveAndValidatePrefabs(const SceneDocument& scene, const PrefabLookup& lookup,
                               std::map<std::string, CachedPrefab>& cache,
                               ValidationErrors& errors) {
    for (std::size_t instanceIndex = 0; instanceIndex < scene.prefabInstances.size();
         ++instanceIndex) {
        const PrefabInstance& instance = scene.prefabInstances[instanceIndex];
        auto it = cache.find(instance.prefab);
        if (it == cache.end()) {
            CachedPrefab entry;
            entry.document = lookup != nullptr ? lookup(instance.prefab) : nullptr;
            if (entry.document != nullptr && entry.document->id != instance.prefab) {
                addError(errors, "invalid-value", "prefab lookup returned a different document id",
                         json{{"prefab", instance.prefab}, {"returned_id", entry.document->id}});
            } else if (entry.document != nullptr) {
                ValidationErrors prefabErrors;
                validatePrefabModel(*entry.document, prefabErrors);
                if (!prefabErrors.empty()) {
                    for (core::ErrorRecord& error : prefabErrors) {
                        error.context["prefab"] = instance.prefab;
                        errors.push_back(std::move(error));
                    }
                } else {
                    entry.valid = true;
                    for (const SceneEntity& entity : entry.document->entities) {
                        entry.byId.emplace(entity.id, &entity);
                        entry.sortedEntities.push_back(&entity);
                    }
                    std::sort(
                        entry.sortedEntities.begin(), entry.sortedEntities.end(),
                        [](const SceneEntity* a, const SceneEntity* b) { return a->id < b->id; });
                }
            }
            it = cache.emplace(instance.prefab, std::move(entry)).first;
        }
        if (it->second.document == nullptr) {
            addError(errors, "unknown-prefab", "prefab reference cannot be resolved",
                     json{{"instance", instance.id}, {"prefab", instance.prefab}});
            continue;
        }
        if (!it->second.valid) continue;  // prefab model errors already reported once
        const std::string overridesField =
            "prefab_instances[" + std::to_string(instanceIndex) + "].overrides";
        for (std::size_t overrideIndex = 0; overrideIndex < instance.overrides.size();
             ++overrideIndex) {
            const PrefabOverride& override = instance.overrides[overrideIndex];
            const std::string field = overridesField + "[" + std::to_string(overrideIndex) + "]";
            const auto target = it->second.byId.find(override.entity);
            if (target == it->second.byId.end()) {
                addError(
                    errors, "unknown-override-target",
                    "override entity does not exist in the referenced prefab",
                    json{{"field", field}, {"instance", instance.id}, {"entity", override.entity}});
                continue;
            }
            const std::string component = overrideComponent(override.path);
            if (component == "transform" && !target->second->transform) {
                addError(errors, "invalid-override-path",
                         "override targets a transform component the entity does not have",
                         json{{"field", field}, {"path", override.path}});
            } else if (component == "quad" && !target->second->quad) {
                addError(errors, "invalid-override-path",
                         "override targets a quad component the entity does not have",
                         json{{"field", field}, {"path", override.path}});
            }
        }
    }
}

}  // namespace

nlohmann::json SceneDocument::toJSON() const {
    std::vector<SceneEntity> sortedEntities = entities;
    std::sort(sortedEntities.begin(), sortedEntities.end(),
              [](const SceneEntity& a, const SceneEntity& b) { return a.id < b.id; });
    json entityArray = json::array();
    for (const SceneEntity& entity : sortedEntities)
        entityArray.push_back(entityToJSON(entity));

    json out = json::object();
    out["entities"] = std::move(entityArray);
    out["format_version"] = formatVersion;
    out["id"] = id;
    out["name"] = name;

    if (!prefabInstances.empty()) {
        std::vector<PrefabInstance> sortedInstances = prefabInstances;
        std::sort(sortedInstances.begin(), sortedInstances.end(),
                  [](const PrefabInstance& a, const PrefabInstance& b) { return a.id < b.id; });
        json instanceArray = json::array();
        for (const PrefabInstance& instance : sortedInstances) {
            instanceArray.push_back(instanceToJSON(instance));
        }
        out["prefab_instances"] = std::move(instanceArray);
    }
    return out;
}

std::string SceneDocument::dump() const {
    return toJSON().dump(2) + "\n";
}

std::expected<SceneDocument, ValidationErrors>
SceneDocument::fromJSON(const nlohmann::json& documentJson) {
    ValidationErrors errors;
    if (!documentJson.is_object()) {
        addError(errors, "invalid-type", "scene document must be a JSON object",
                 nlohmann::json{{"field", ""}});
        return std::unexpected(std::move(errors));
    }
    SceneDocument document;
    static const std::set<std::string> kAllowed = {"format_version", "id", "name", "entities",
                                                   "prefab_instances"};
    for (const auto& [key, ignored] : documentJson.items()) {
        (void)ignored;
        if (kAllowed.count(key) == 0) {
            addError(errors, "unknown-field", "unknown top-level field: " + key,
                     nlohmann::json{{"field", key}});
        }
    }
    parseHeader(documentJson, false, document.formatVersion, document.id, document.name, errors);
    parseEntitiesField(documentJson, document.entities, errors);
    if (const auto instancesIt = documentJson.find("prefab_instances");
        instancesIt != documentJson.end()) {
        if (!instancesIt->is_array()) {
            addError(errors, "invalid-type", "prefab_instances must be an array",
                     nlohmann::json{{"field", "prefab_instances"}});
        } else if (instancesIt->size() > kMaxPrefabInstances) {
            addError(errors, "out-of-range", "prefab instance count exceeds the maximum",
                     nlohmann::json{{"field", "prefab_instances"}, {"limit", kMaxPrefabInstances}});
        } else {
            std::size_t index = 0;
            for (const auto& item : *instancesIt) {
                PrefabInstance instance;
                parseInstance(item, "prefab_instances[" + std::to_string(index) + "]", instance,
                              errors);
                document.prefabInstances.push_back(std::move(instance));
                ++index;
            }
        }
    }
    if (errors.empty()) validateSceneModel(document, errors);
    if (!errors.empty()) return std::unexpected(std::move(errors));
    return document;
}

nlohmann::json PrefabDocument::toJSON() const {
    std::vector<SceneEntity> sortedEntities = entities;
    std::sort(sortedEntities.begin(), sortedEntities.end(),
              [](const SceneEntity& a, const SceneEntity& b) { return a.id < b.id; });
    json entityArray = json::array();
    for (const SceneEntity& entity : sortedEntities)
        entityArray.push_back(entityToJSON(entity));

    json out = json::object();
    out["entities"] = std::move(entityArray);
    out["format_version"] = formatVersion;
    out["id"] = id;
    out["name"] = name;
    return out;
}

std::string PrefabDocument::dump() const {
    return toJSON().dump(2) + "\n";
}

std::expected<PrefabDocument, ValidationErrors>
PrefabDocument::fromJSON(const nlohmann::json& documentJson) {
    ValidationErrors errors;
    if (!documentJson.is_object()) {
        addError(errors, "invalid-type", "prefab document must be a JSON object",
                 nlohmann::json{{"field", ""}});
        return std::unexpected(std::move(errors));
    }
    PrefabDocument document;
    static const std::set<std::string> kAllowed = {"format_version", "id", "name", "entities"};
    for (const auto& [key, ignored] : documentJson.items()) {
        (void)ignored;
        if (key == "prefab_instances") {
            addError(errors, "unsupported-nested-prefab",
                     "prefabs cannot contain prefab_instances in format 1",
                     nlohmann::json{{"field", "prefab_instances"}});
        } else if (kAllowed.count(key) == 0) {
            addError(errors, "unknown-field", "unknown top-level field: " + key,
                     nlohmann::json{{"field", key}});
        }
    }
    parseHeader(documentJson, true, document.formatVersion, document.id, document.name, errors);
    parseEntitiesField(documentJson, document.entities, errors);
    if (errors.empty()) validatePrefabModel(document, errors);
    if (!errors.empty()) return std::unexpected(std::move(errors));
    return document;
}

std::expected<void, ValidationErrors> validateSceneReferences(const SceneDocument& scene,
                                                              const PrefabLookup& lookup) {
    // Share the full expansion validation path (expanded entity cap, hierarchy
    // depth, and root-only physics checks) so reference validation never
    // accepts a scene that expansion/runtime construction would reject.
    auto expanded = expandScene(scene, lookup);
    if (!expanded) return std::unexpected(expanded.error());
    return {};
}

std::expected<void, ValidationErrors>
validateSceneAssetReferences(const SceneDocument& scene, const SpriteLookup& sprites,
                             const AnimationLookup& animations, const PrefabLookup& prefabs) {
    ValidationErrors errors;
    auto expanded = expandScene(scene, prefabs);
    if (!expanded) return std::unexpected(expanded.error());
    const SpriteLookup spriteLookup = [&sprites](const std::string& id) -> const SpriteDocument* {
        const SpriteDocument* document = sprites != nullptr ? sprites(id) : nullptr;
        return document != nullptr && document->id == id ? document : nullptr;
    };
    const AnimationLookup animationLookup =
        [&animations](const std::string& id) -> const AnimationDocument* {
        const AnimationDocument* document = animations != nullptr ? animations(id) : nullptr;
        return document != nullptr && document->id == id ? document : nullptr;
    };
    for (const ExpandedEntity& entity : expanded->entities) {
        if (entity.sprite && spriteLookup(entity.sprite->sprite) == nullptr) {
            addError(errors, "unknown-sprite", "sprite reference cannot be resolved",
                     json{{"key", entity.key},
                          {"field", "components.sprite.sprite"},
                          {"sprite", entity.sprite->sprite}});
        }
        if (entity.animation) {
            const AnimationDocument* animation = animationLookup(entity.animation->animation);
            if (animation == nullptr) {
                addError(errors, "unknown-animation", "animation reference cannot be resolved",
                         json{{"key", entity.key},
                              {"field", "components.animation.animation"},
                              {"animation", entity.animation->animation}});
            } else if (auto refs = validateAnimationReferences(*animation, spriteLookup); !refs) {
                for (core::ErrorRecord& error : refs.error()) {
                    error.context["key"] = entity.key;
                    errors.push_back(std::move(error));
                }
            }
        }
        if (entity.tilemap) {
            for (std::size_t j = 0; j < entity.tilemap->tileSprites.size(); ++j) {
                const std::string& spriteId = entity.tilemap->tileSprites[j];
                if (spriteLookup(spriteId) == nullptr) {
                    addError(errors, "unknown-sprite",
                             "tilemap tile sprite reference cannot be resolved",
                             json{{"key", entity.key},
                                  {"field", "components.tilemap.tile_sprites"},
                                  {"index", j},
                                  {"sprite", spriteId}});
                }
            }
        }
    }
    if (!errors.empty()) return std::unexpected(std::move(errors));
    return {};
}

std::expected<ExpandedScene, ValidationErrors> expandScene(const SceneDocument& scene,
                                                           const PrefabLookup& lookup) {
    ValidationErrors errors;
    validateSceneModel(scene, errors);
    if (!errors.empty()) return std::unexpected(std::move(errors));
    std::map<std::string, CachedPrefab> cache;
    resolveAndValidatePrefabs(scene, lookup, cache, errors);
    if (!errors.empty()) return std::unexpected(std::move(errors));

    // Enforce the expanded entity cap before materializing anything so a small
    // document with many instances of a large prefab cannot amplify memory.
    std::size_t totalEntities = scene.entities.size();
    for (const PrefabInstance& instance : scene.prefabInstances) {
        const auto it = cache.find(instance.prefab);
        totalEntities += it != cache.end() ? it->second.sortedEntities.size() : 0;
        if (totalEntities > kMaxEntities) {
            addError(errors, "out-of-range", "expanded scene entity count exceeds the maximum",
                     json{{"field", "entities"}, {"limit", kMaxEntities}});
            return std::unexpected(std::move(errors));
        }
    }

    ExpandedScene expanded;
    expanded.entities.reserve(totalEntities);

    std::vector<SceneEntity> sortedEntities = scene.entities;
    std::sort(sortedEntities.begin(), sortedEntities.end(),
              [](const SceneEntity& a, const SceneEntity& b) { return a.id < b.id; });
    for (const SceneEntity& entity : sortedEntities) {
        ExpandedEntity out;
        out.key = entity.id;
        out.parentKey = entity.parent;
        out.transform = entity.transform;
        if (out.transform) out.transform->rotation = normalizeTurns(out.transform->rotation);
        out.quad = entity.quad;
        out.collider = entity.collider;
        out.body = entity.body;
        out.sprite = entity.sprite;
        out.animation = entity.animation;
        if (out.animation) {
            out.animation->frameIndex = 0;
            out.animation->frameTicks = 0;
            out.animation->finished = false;
            out.animation->reversing = false;
        }
        out.tilemap = entity.tilemap;
        out.particles = entity.particles;
        out.audioSource = entity.audioSource;
        expanded.entities.push_back(std::move(out));
    }

    std::vector<std::pair<std::size_t, const PrefabInstance*>> orderedInstances;
    orderedInstances.reserve(scene.prefabInstances.size());
    for (std::size_t i = 0; i < scene.prefabInstances.size(); ++i) {
        orderedInstances.push_back({i, &scene.prefabInstances[i]});
    }
    std::sort(orderedInstances.begin(), orderedInstances.end(),
              [](const auto& a, const auto& b) { return a.second->id < b.second->id; });

    for (const auto& [instanceIndex, instancePtr] : orderedInstances) {
        const PrefabInstance& instance = *instancePtr;
        const CachedPrefab& prefab = cache.at(instance.prefab);

        std::map<std::string, std::size_t> localIndex;
        for (const SceneEntity* entity : prefab.sortedEntities) {
            ExpandedEntity out;
            out.key = instance.id + "/" + entity->id;
            out.parentKey =
                entity->parent.empty() ? instance.parent : instance.id + "/" + entity->parent;
            out.transform = entity->transform;
            if (out.transform) out.transform->rotation = normalizeTurns(out.transform->rotation);
            out.quad = entity->quad;
            out.collider = entity->collider;
            out.body = entity->body;
            out.sprite = entity->sprite;
            out.animation = entity->animation;
            if (out.animation) {
                out.animation->frameIndex = 0;
                out.animation->frameTicks = 0;
                out.animation->finished = false;
                out.animation->reversing = false;
            }
            out.tilemap = entity->tilemap;
            out.particles = entity->particles;
            out.audioSource = entity->audioSource;
            localIndex.emplace(entity->id, expanded.entities.size());
            expanded.entities.push_back(std::move(out));
        }

        std::vector<PrefabOverride> sortedOverrides = instance.overrides;
        std::sort(sortedOverrides.begin(), sortedOverrides.end(),
                  [](const PrefabOverride& a, const PrefabOverride& b) {
                      if (a.entity != b.entity) return a.entity < b.entity;
                      return a.path < b.path;
                  });
        for (const PrefabOverride& override : sortedOverrides) {
            const auto target = localIndex.find(override.entity);
            if (target == localIndex.end()) {
                addError(errors, "unknown-override-target",
                         "override entity does not exist in the referenced prefab",
                         json{{"instance", instance.id}, {"entity", override.entity}});
                continue;
            }
            std::size_t originalOverrideIndex = 0;
            for (std::size_t i = 0; i < instance.overrides.size(); ++i) {
                if (instance.overrides[i].entity == override.entity &&
                    instance.overrides[i].path == override.path) {
                    originalOverrideIndex = i;
                    break;
                }
            }
            ExpandedEntity& entity = expanded.entities[target->second];
            const std::string field = "prefab_instances[" + std::to_string(instanceIndex) +
                                      "].overrides[" + std::to_string(originalOverrideIndex) + "]";
            if (auto error = applyOverrideFields(override.path, override.value, field,
                                                 entity.transform, entity.quad)) {
                errors.push_back(std::move(*error));
            }
        }
    }

    if (errors.empty()) {
        std::map<std::string, std::size_t> byKey;
        for (std::size_t i = 0; i < expanded.entities.size(); ++i) {
            if (!byKey.emplace(expanded.entities[i].key, i).second) {
                addError(errors, "duplicate-id", "duplicate expanded entity key",
                         json{{"key", expanded.entities[i].key}});
            }
        }
        for (std::size_t i = 0; i < expanded.entities.size() && errors.empty(); ++i) {
            const ExpandedEntity& entity = expanded.entities[i];
            if ((entity.collider || entity.body) && !entity.parentKey.empty()) {
                addError(errors, "invalid-value",
                         "physics collider/body must be a root entity in M8b.1",
                         json{{"key", entity.key}, {"parent", entity.parentKey}});
                continue;
            }
            if (entity.parentKey.empty()) continue;
            std::set<std::string> seen;
            seen.insert(entity.key);
            std::string cursor = entity.parentKey;
            std::int32_t depth = 1;
            while (!cursor.empty()) {
                if (seen.count(cursor) != 0) {
                    addError(errors, "parent-cycle", "expanded hierarchy contains a cycle",
                             json{{"key", entity.key}});
                    break;
                }
                seen.insert(cursor);
                const auto it = byKey.find(cursor);
                if (it == byKey.end()) {
                    addError(errors, "unknown-parent", "expanded parent key does not exist",
                             json{{"key", entity.key}, {"parent", entity.parentKey}});
                    break;
                }
                if (depth > kMaxHierarchyDepth) {
                    addError(errors, "out-of-range", "expanded hierarchy depth exceeds the maximum",
                             json{{"key", entity.key}, {"max_depth", kMaxHierarchyDepth}});
                    break;
                }
                cursor = expanded.entities[it->second].parentKey;
                ++depth;
            }
        }
    }
    if (!errors.empty()) return std::unexpected(std::move(errors));
    return expanded;
}

}  // namespace voyabon::runtime
