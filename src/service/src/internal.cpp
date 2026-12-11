// voyabon-service - shared validation, path policy, randomness, atomic writes.
#include "internal.hpp"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <random>
#include <system_error>

#include <fcntl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#if defined(__linux__)
#include <sys/prctl.h>
#include <sys/random.h>
#endif

#include "voyabon/hash.hpp"

namespace voyabon::service::detail {
namespace {

namespace fs = std::filesystem;

std::atomic<std::uint64_t> tempCounter{0};

std::uint64_t processId() {
    return static_cast<std::uint64_t>(::getpid());
}

bool isWithin(const fs::path& root, const fs::path& candidate) {
    auto rootIt = root.begin();
    auto candidateIt = candidate.begin();
    for (; rootIt != root.end(); ++rootIt, ++candidateIt) {
        if (candidateIt == candidate.end() || *candidateIt != *rootIt) return false;
    }
    return true;
}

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

    if (requireProjectRoot && !isWithin(projectRoot, candidate)) {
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
            if (requireProjectRoot && !isWithin(projectRoot, candidate)) {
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
    ProcessHardening result;
    rlimit limit{};
    if (::getrlimit(RLIMIT_CORE, &limit) == 0) {
        limit.rlim_cur = 0;
        limit.rlim_max = 0;
        result.coreDumpsDisabled = ::setrlimit(RLIMIT_CORE, &limit) == 0;
    }
#if defined(__linux__)
    result.notDumpable = ::prctl(PR_SET_DUMPABLE, 0, 0, 0, 0) == 0;
#endif
    return result;
}

std::string paramsHash(const nlohmann::json& params) {
    return core::formatHashHex(core::fnv1a64(params.dump()));
}

std::string randomHex(std::size_t bytes) {
    std::vector<unsigned char> buffer(bytes);
    std::size_t filled = 0;
#if defined(__linux__)
    while (filled < bytes) {
        const ssize_t got = ::getrandom(buffer.data() + filled, bytes - filled, 0);
        if (got < 0) {
            if (errno == EINTR) continue;
            break;
        }
        filled += static_cast<std::size_t>(got);
    }
#endif
    if (filled < bytes) {
        std::ifstream random("/dev/urandom", std::ios::binary);
        if (random.is_open()) {
            random.read(reinterpret_cast<char*>(buffer.data() + filled),
                        static_cast<std::streamsize>(bytes - filled));
            filled += static_cast<std::size_t>(random.gcount());
        }
    }
    if (filled < bytes) {
        std::random_device device;
        for (std::size_t i = filled; i < bytes; ++i) {
            buffer[i] = static_cast<unsigned char>(device());
        }
    }

    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes * 2);
    for (const unsigned char byte : buffer) {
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
    std::error_code error;
    if (fs::exists(path, error)) {
        if (error || !fs::is_directory(path, error) || error) {
            return std::unexpected(makeError(
                kRpcInternalError, "path-not-directory",
                "path exists and is not a directory: " + path.string(),
                nlohmann::json{{"path", path.string()}}));
        }
        return {};
    }
    fs::create_directories(path, error);
    if (error) {
        return std::unexpected(makeError(
            kRpcInternalError, "directory-create-failed",
            "cannot create directory: " + path.string(),
            nlohmann::json{{"path", path.string()}, {"error", error.message()}}));
    }
    fs::permissions(path, fs::perms::owner_all, fs::perm_options::replace, error);
    return {};
}

std::expected<void, ServiceError> writeFileAtomic0600(const fs::path& path,
                                                       const std::string& text) {
    std::error_code error;
    const fs::path parent = path.parent_path();
    if (!parent.empty()) {
        auto directory = ensurePrivateDirectory(parent);
        if (!directory.has_value()) return directory;
    }

    const fs::path temp =
        path.string() + ".tmp." + std::to_string(processId()) + "." +
        std::to_string(tempCounter.fetch_add(1, std::memory_order_relaxed));
    const int fd = ::open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) {
        return std::unexpected(makeError(
            kRpcInternalError, "write-failed", "cannot open temporary file: " + temp.string(),
            nlohmann::json{{"file", path.string()}, {"error", std::strerror(errno)}}));
    }

    std::size_t written = 0;
    while (written < text.size()) {
        const ssize_t result = ::write(fd, text.data() + written, text.size() - written);
        if (result < 0) {
            if (errno == EINTR) continue;
            const std::string message = std::strerror(errno);
            ::close(fd);
            ::unlink(temp.c_str());
            return std::unexpected(makeError(
                kRpcInternalError, "write-failed", "cannot write file: " + path.string(),
                nlohmann::json{{"file", path.string()}, {"error", message}}));
        }
        written += static_cast<std::size_t>(result);
    }
    if (::fsync(fd) != 0) {
        const std::string message = std::strerror(errno);
        ::close(fd);
        ::unlink(temp.c_str());
        return std::unexpected(makeError(
            kRpcInternalError, "write-failed", "cannot flush file: " + path.string(),
            nlohmann::json{{"file", path.string()}, {"error", message}}));
    }
    if (::close(fd) != 0) {
        const std::string message = std::strerror(errno);
        ::unlink(temp.c_str());
        return std::unexpected(makeError(
            kRpcInternalError, "write-failed", "cannot close file: " + path.string(),
            nlohmann::json{{"file", path.string()}, {"error", message}}));
    }
    if (::rename(temp.c_str(), path.c_str()) != 0) {
        const std::string message = std::strerror(errno);
        ::unlink(temp.c_str());
        return std::unexpected(makeError(
            kRpcInternalError, "write-failed", "cannot replace file: " + path.string(),
            nlohmann::json{{"file", path.string()}, {"error", message}}));
    }
    return {};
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

    if (isWithin(projectRoot, *resolved)) return resolved;
    for (const auto& root : importRoots) {
        if (isWithin(normalize(root), *resolved)) return resolved;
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
    const auto cardsIt = deckValue.find("cards");
    if (cardsIt == deckValue.end() || !cardsIt->is_array()) {
        paramError("invalid-deck", "'deck.cards' must be an array",
                   nlohmann::json{{"field", "deck.cards"}});
    }
    for (const auto& entry : *cardsIt) {
        if (!entry.is_object()) {
            paramError("invalid-deck", "every deck entry must be an object",
                       nlohmann::json{{"field", "deck.cards"}});
        }
        const std::string cardId = requireString(entry, "card");
        if (!entry.contains("quantity")) {
            paramError("missing-field", "deck entry is missing 'quantity'",
                       nlohmann::json{{"field", "deck.cards.quantity"}});
        }
        const std::uint32_t quantity =
            requireUint32(entry, "quantity", 1, 100000, 1);
        deck.cards.emplace_back(cardId, quantity);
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
