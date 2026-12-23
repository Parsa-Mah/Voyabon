// voyabon-service - shared validation, path policy, randomness, atomic writes.
#include "internal.hpp"

#include <algorithm>
#include <span>

#include "voyabon/hash.hpp"
#include "voyabon/platform.hpp"

namespace voyabon::service::detail {
namespace {

namespace fs = std::filesystem;

fs::path normalize(const fs::path& path) {
    std::error_code error;
    const fs::path canonical = fs::weakly_canonical(path, error);
    if (!error) return canonical;
    const fs::path absolute = fs::absolute(path, error);
    return error ? path.lexically_normal() : absolute.lexically_normal();
}

std::expected<fs::path, ServiceError> resolvePath(const fs::path& projectRoot,
                                                  const std::string& value,
                                                  bool mustExist, bool createParents,
                                                  bool requireProjectRoot) {
    if (value.empty()) {
        return std::unexpected(makeError(kRpcInvalidParams, "invalid-path",
                                         "path must not be empty",
                                         nlohmann::json{{"field", "path"}}));
    }
    const fs::path input(value);
    fs::path candidate = input.is_absolute() ? input : projectRoot / input;
    candidate = normalize(candidate);

    if (requireProjectRoot && !platform::pathIsWithin(projectRoot, candidate)) {
        return std::unexpected(makeError(
            kRpcPathDenied, "path-outside-project",
            "path escapes the project directory: " + value,
            nlohmann::json{{"path", value}, {"project", projectRoot.string()}}));
    }

    std::error_code error;
    if (mustExist) {
        if (!fs::is_regular_file(candidate, error) || error) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "path-not-found",
                "path is not a regular file: " + value,
                nlohmann::json{{"path", value}}));
        }
        return candidate;
    }

    if (createParents) {
        const fs::path parent = candidate.parent_path();
        if (!parent.empty()) {
            auto directory = ensurePrivateDirectory(parent);
            if (!directory.has_value()) {
                return std::unexpected(makeError(
                    kRpcInternalError, "path-create-failed",
                    "cannot create parent directory for: " + value,
                    nlohmann::json{{"path", value}, {"error", directory.error().message}}));
            }
            candidate = normalize(candidate);
            if (requireProjectRoot && !platform::pathIsWithin(projectRoot, candidate)) {
                return std::unexpected(makeError(
                    kRpcPathDenied, "path-outside-project",
                    "path escapes the project directory: " + value,
                    nlohmann::json{{"path", value}, {"project", projectRoot.string()}}));
            }
        }
    }
    if (fs::is_directory(candidate, error) && !error) {
        return std::unexpected(makeError(kRpcInvalidParams, "path-is-directory",
                                         "path is a directory: " + value,
                                         nlohmann::json{{"path", value}}));
    }
    return candidate;
}

}  // namespace

ServiceError makeError(int code, std::string serviceCode, std::string message,
                       nlohmann::json data) {
    return ServiceError{code, std::move(serviceCode), std::move(message), std::move(data)};
}

ServiceError fromApiError(const api::ApiError& error) {
    nlohmann::json data = error.toJSON();
    const core::ErrorRecord* first = error.first();
    const std::string code = first != nullptr && !first->code.empty() ? first->code : "api-error";
    return makeError(kRpcApiError, code, error.firstMessage(), std::move(data));
}

ProcessHardening hardenProcess() {
    const platform::ProcessHardening hardening = platform::hardenProcess();
    ProcessHardening result;
    result.coreDumpsDisabled = hardening.coreDumpsDisabled;
    result.notDumpable = hardening.notDumpable;
    result.bestEffort = hardening.bestEffort;
    return result;
}

std::string paramsHash(const nlohmann::json& params) {
    return core::formatHashHex(core::fnv1a64(params.dump()));
}

std::recursive_mutex& projectMutationMutex() {
    static std::recursive_mutex mutex;
    return mutex;
}

std::expected<std::string, ServiceError> randomHex(std::size_t bytes) {
    auto buffer = platform::randomBytes(bytes);
    if (!buffer.has_value()) {
        return std::unexpected(makeError(
            kRpcInternalError, "random-failed", "cannot obtain secure randomness",
            nlohmann::json{{"error", buffer.error().message}}));
    }

    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes * 2);
    for (const std::uint8_t byte : *buffer) {
        out.push_back(kHex[byte >> 4]);
        out.push_back(kHex[byte & 0x0f]);
    }
    return out;
}

bool constantTimeEquals(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    unsigned char difference = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        difference |= static_cast<unsigned char>(a[i]) ^ static_cast<unsigned char>(b[i]);
    }
    return difference == 0;
}

fs::path canonicalProjectPath(const fs::path& path) {
    return normalize(path);
}

bool isQueueableWrite(const std::string& method) {
    return method != "asset.lock" && method != "asset.unlock" &&
           method.rfind("handoff.", 0) != 0;
}

std::expected<void, ServiceError> ensurePrivateDirectory(const fs::path& path) {
    if (path.empty()) return {};
    auto ensured = platform::ensurePrivateDirectory(path);
    if (!ensured.has_value()) {
        const auto& error = ensured.error();
        const bool notDirectory = error.code == "invalid-argument";
        return std::unexpected(makeError(
            kRpcInternalError, notDirectory ? "path-not-directory" : "directory-create-failed",
            notDirectory ? "path exists and is not a directory: " + path.string()
                         : "cannot create directory: " + path.string(),
            nlohmann::json{{"path", path.string()}, {"error", error.message}}));
    }
    return {};
}

std::expected<void, ServiceError> writeFileAtomic0600Bytes(
    const fs::path& path, std::span<const std::uint8_t> bytes, std::uint64_t maxBytes) {
    auto written = platform::writeFileAtomicBounded(path, bytes, maxBytes, true);
    if (!written.has_value()) {
        const auto& error = written.error();
        if (error.code == "too-large") {
            return std::unexpected(makeError(
                kRpcCapExceeded, "write-too-large",
                "content exceeds the maximum write size of " + std::to_string(maxBytes) +
                    " bytes",
                nlohmann::json{{"file", path.string()},
                               {"bytes", error.size},
                               {"maximum", error.limit == 0 ? maxBytes : error.limit}}));
        }
        return std::unexpected(makeError(
            kRpcInternalError, "write-failed", "cannot write file: " + path.string(),
            nlohmann::json{{"file", path.string()}, {"error", error.message}}));
    }
    return {};
}

std::expected<void, ServiceError> writeFileAtomic0600(const fs::path& path,
                                                      const std::string& text,
                                                      std::uint64_t maxBytes) {
    return writeFileAtomic0600Bytes(
        path,
        std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(text.data()),
                                      text.size()),
        maxBytes);
}

std::expected<fs::path, ServiceError> resolveReadPath(const fs::path& projectRoot,
                                                       const std::string& value) {
    return resolvePath(projectRoot, value, /*mustExist=*/true, /*createParents=*/false,
                       /*requireProjectRoot=*/true);
}

std::expected<fs::path, ServiceError> resolveWritePath(const fs::path& projectRoot,
                                                        const std::string& value) {
    return resolvePath(projectRoot, value, /*mustExist=*/false, /*createParents=*/true,
                       /*requireProjectRoot=*/true);
}

std::expected<fs::path, ServiceError> resolveWritePathDryRun(const fs::path& projectRoot,
                                                             const std::string& value) {
    return resolvePath(projectRoot, value, /*mustExist=*/false, /*createParents=*/false,
                       /*requireProjectRoot=*/true);
}

std::expected<fs::path, ServiceError>
resolveImportPath(const fs::path& projectRoot, const std::vector<fs::path>& importRoots,
                  const std::string& value) {
    auto resolved = resolvePath(projectRoot, value, /*mustExist=*/true,
                                /*createParents=*/false, /*requireProjectRoot=*/false);
    if (!resolved.has_value()) return resolved;

    if (platform::pathIsWithin(projectRoot, *resolved)) return resolved;
    for (const auto& root : importRoots) {
        if (platform::pathIsWithin(normalize(root), *resolved)) return resolved;
    }
    return std::unexpected(makeError(
        kRpcPathDenied, "import-source-denied",
        "import source must be inside the project or an allowed import root: " + value,
        nlohmann::json{{"path", value}, {"project", projectRoot.string()}}));
}

void paramError(std::string serviceCode, std::string message, nlohmann::json data) {
    throw ParamError{makeError(kRpcInvalidParams, std::move(serviceCode), std::move(message),
                               std::move(data))};
}

void requireObject(const nlohmann::json& value, const std::string& field) {
    if (!value.is_object()) {
        paramError("invalid-type", "'" + field + "' must be an object",
                   nlohmann::json{{"field", field}});
    }
}

std::string requireString(const nlohmann::json& params, const std::string& field,
                          bool allowEmpty) {
    const auto found = params.find(field);
    if (found == params.end()) {
        paramError("missing-field", "missing required field '" + field + "'",
                   nlohmann::json{{"field", field}});
    }
    if (!found->is_string()) {
        paramError("invalid-type", "'" + field + "' must be a string",
                   nlohmann::json{{"field", field}});
    }
    std::string value = found->get<std::string>();
    if (!allowEmpty && value.empty()) {
        paramError("invalid-value", "'" + field + "' must not be empty",
                   nlohmann::json{{"field", field}});
    }
    return value;
}

std::optional<std::string> optionalString(const nlohmann::json& params,
                                          const std::string& field) {
    const auto found = params.find(field);
    if (found == params.end() || found->is_null()) return std::nullopt;
    if (!found->is_string()) {
        paramError("invalid-type", "'" + field + "' must be a string",
                   nlohmann::json{{"field", field}});
    }
    return found->get<std::string>();
}

bool optionalBool(const nlohmann::json& params, const std::string& field, bool fallback) {
    const auto found = params.find(field);
    if (found == params.end() || found->is_null()) return fallback;
    if (!found->is_boolean()) {
        paramError("invalid-type", "'" + field + "' must be a boolean",
                   nlohmann::json{{"field", field}});
    }
    return found->get<bool>();
}

std::uint32_t requireUint32(const nlohmann::json& params, const std::string& field,
                            std::uint32_t minimum, std::uint32_t maximum,
                            std::uint32_t fallback) {
    const auto found = params.find(field);
    if (found == params.end() || found->is_null()) {
        if (fallback < minimum || fallback > maximum) {
            paramError("invalid-default", "internal default out of range for '" + field + "'",
                       nlohmann::json{{"field", field}});
        }
        return fallback;
    }
    if (!found->is_number_integer() && !found->is_number_unsigned()) {
        paramError("invalid-type", "'" + field + "' must be an integer",
                   nlohmann::json{{"field", field}});
    }
    std::uint64_t value = 0;
    if (found->is_number_unsigned()) {
        value = found->get<std::uint64_t>();
    } else {
        const auto signedValue = found->get<std::int64_t>();
        if (signedValue < 0) {
            paramError("invalid-value", "'" + field + "' must be >= 0",
                       nlohmann::json{{"field", field}, {"value", signedValue}});
        }
        value = static_cast<std::uint64_t>(signedValue);
    }
    if (value < minimum || value > maximum) {
        paramError("out-of-range", "'" + field + "' is outside the allowed range",
                   nlohmann::json{{"field", field},
                                  {"value", value},
                                  {"minimum", minimum},
                                  {"maximum", maximum}});
    }
    return static_cast<std::uint32_t>(value);
}

std::optional<std::uint64_t> optionalSeedHash(const nlohmann::json& params,
                                             const std::string& field) {
    const auto found = params.find(field);
    if (found == params.end() || found->is_null()) return std::nullopt;
    if (found->is_string()) {
        const auto parsed = core::hashFromHex(found->get<std::string>());
        if (!parsed.has_value()) {
            paramError("invalid-value",
                       "'" + field + "' must be a 16-digit hex string or non-negative integer",
                       nlohmann::json{{"field", field}});
        }
        return *parsed;
    }
    if (!found->is_number_integer() && !found->is_number_unsigned()) {
        paramError("invalid-type",
                   "'" + field + "' must be a 16-digit hex string or non-negative integer",
                   nlohmann::json{{"field", field}});
    }
    if (found->is_number_unsigned()) return found->get<std::uint64_t>();
    const auto signedValue = found->get<std::int64_t>();
    if (signedValue < 0) {
        paramError("invalid-value", "'" + field + "' must be >= 0",
                   nlohmann::json{{"field", field}, {"value", signedValue}});
    }
    return static_cast<std::uint64_t>(signedValue);
}

std::optional<std::uint64_t> optionalUint64(const nlohmann::json& params,
                                            const std::string& field) {
    const auto found = params.find(field);
    if (found == params.end() || found->is_null()) return std::nullopt;
    if (!found->is_number_integer() && !found->is_number_unsigned()) {
        paramError("invalid-type", "'" + field + "' must be an integer",
                   nlohmann::json{{"field", field}});
    }
    if (found->is_number_unsigned()) return found->get<std::uint64_t>();
    const auto signedValue = found->get<std::int64_t>();
    if (signedValue < 0) {
        paramError("invalid-value", "'" + field + "' must be >= 0",
                   nlohmann::json{{"field", field}, {"value", signedValue}});
    }
    return static_cast<std::uint64_t>(signedValue);
}

std::vector<std::string> optionalStringArray(const nlohmann::json& params,
                                             const std::string& field) {
    const auto found = params.find(field);
    if (found == params.end() || found->is_null()) return {};
    if (!found->is_array()) {
        paramError("invalid-type", "'" + field + "' must be an array of strings",
                   nlohmann::json{{"field", field}});
    }
    std::vector<std::string> values;
    for (const auto& entry : *found) {
        if (!entry.is_string()) {
            paramError("invalid-type", "'" + field + "' must be an array of strings",
                       nlohmann::json{{"field", field}});
        }
        values.push_back(entry.get<std::string>());
    }
    return values;
}

core::CardDefinition parseCard(const nlohmann::json& params) {
    const nlohmann::json& cardValue = params.at("card");
    requireObject(cardValue, "card");
    auto parsed = core::CardDefinition::fromJSON(cardValue);
    if (!parsed.has_value()) {
        throw ParamError{makeError(kRpcInvalidParams, "invalid-card", parsed.error().message,
                                   parsed.error().toJSON())};
    }
    return std::move(*parsed);
}

core::EffectRecord parseEffect(const nlohmann::json& params) {
    const nlohmann::json& effectValue = params.at("effect");
    requireObject(effectValue, "effect");
    auto parsed = core::EffectRecord::fromJSON(effectValue);
    if (!parsed.has_value()) {
        throw ParamError{makeError(kRpcInvalidParams, "invalid-effect", parsed.error().message,
                                   parsed.error().toJSON())};
    }
    return std::move(*parsed);
}

core::Deck parseDeck(const nlohmann::json& params) {
    const nlohmann::json& deckValue = params.at("deck");
    requireObject(deckValue, "deck");
    core::Deck deck;
    deck.id = requireString(deckValue, "id");
    const auto parseEntries = [&](const nlohmann::json& entriesJson, const char* field,
                                  std::vector<core::Deck::Entry>& out) {
        if (!entriesJson.is_array()) {
            paramError("invalid-deck", std::string("'deck.") + field + "' must be an array",
                       nlohmann::json{{"field", std::string("deck.") + field}});
        }
        for (const auto& entry : entriesJson) {
            if (!entry.is_object()) {
                paramError("invalid-deck", "every deck entry must be an object",
                           nlohmann::json{{"field", std::string("deck.") + field}});
            }
            const std::string cardId = requireString(entry, "card");
            if (!entry.contains("quantity")) {
                paramError("missing-field", "deck entry is missing 'quantity'",
                           nlohmann::json{{"field", std::string("deck.") + field + ".quantity"}});
            }
            const std::uint32_t quantity =
                requireUint32(entry, "quantity", 1, 100000, 1);
            out.emplace_back(cardId, quantity);
        }
    };
    const auto cardsIt = deckValue.find("cards");
    if (cardsIt == deckValue.end() || !cardsIt->is_array()) {
        paramError("invalid-deck", "'deck.cards' must be an array",
                   nlohmann::json{{"field", "deck.cards"}});
    }
    parseEntries(*cardsIt, "cards", deck.cards);
    if (const auto sideboardIt = deckValue.find("sideboard"); sideboardIt != deckValue.end()) {
        parseEntries(*sideboardIt, "sideboard", deck.sideboard);
    }
    return deck;
}

api::AssetMetadataPatch parseAssetPatch(const nlohmann::json& params) {
    api::AssetMetadataPatch patch;
    if (params.contains("tags")) patch.tags = optionalStringArray(params, "tags");
    if (params.contains("license")) patch.license = optionalString(params, "license").value_or("");
    if (params.contains("source")) patch.source = optionalString(params, "source").value_or("");
    if (params.contains("source_note")) {
        patch.source = optionalString(params, "source_note").value_or("");
    }
    return patch;
}

api::CardTemplate parseTemplate(const nlohmann::json& params) {
    const nlohmann::json& templateValue = params.at("template");
    requireObject(templateValue, "template");
    auto parsed = api::CardTemplate::fromJSON(templateValue);
    if (!parsed.has_value()) {
        throw ParamError{makeError(kRpcInvalidParams, "invalid-template", parsed.error().message,
                                   parsed.error().toJSON())};
    }
    return std::move(*parsed);
}

std::optional<fs::path> optionalWritePath(const nlohmann::json& params,
                                          const std::string& field,
                                          const DispatchContext& context) {
    const auto value = optionalString(params, field);
    if (!value.has_value() || value->empty()) return std::nullopt;
    auto resolved = resolveWritePath(context.projectPath, *value);
    if (!resolved.has_value()) throw ParamError{resolved.error()};
    return *resolved;
}

fs::path requiredReadPath(const nlohmann::json& params, const std::string& field,
                          const DispatchContext& context) {
    const std::string value = requireString(params, field);
    auto resolved = resolveReadPath(context.projectPath, value);
    if (!resolved.has_value()) throw ParamError{resolved.error()};
    return *resolved;
}

fs::path requiredWritePath(const nlohmann::json& params, const std::string& field,
                           const DispatchContext& context) {
    const std::string value = requireString(params, field);
    auto resolved = resolveWritePath(context.projectPath, value);
    if (!resolved.has_value()) throw ParamError{resolved.error()};
    return *resolved;
}

std::uint32_t cappedMatches(const nlohmann::json& params, const DispatchContext& context,
                            const std::uint32_t maximum) {
    if (!params.contains("matches")) {
        paramError("missing-field", "missing required field 'matches'",
                   nlohmann::json{{"field", "matches"}});
    }
    const std::uint32_t cap = std::min(maximum, context.maxSimulationMatches);
    return requireUint32(params, "matches", 1, cap, 1);
}

std::uint32_t jobsParam(const nlohmann::json& params) {
    return requireUint32(params, "jobs", 0, kDefaultMaxJobs, 0);
}

}  // namespace voyabon::service::detail
