// voyabon-service - project-document views, reads, and diffs (Phase 6).
#include "project_objects.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "content_diff.hpp"
#include "object_view.hpp"
#include "project_seal.hpp"
#include "vault_store.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/vault.hpp"

namespace voyabon::service::detail {
namespace {

namespace fs = std::filesystem;

constexpr std::uint64_t kMaxInlineProjectBytes = 4ull << 20;
constexpr std::uint64_t kMaxProjectReadChunkBytes = 1ull << 20;

std::string hexBytes(std::span<const std::uint8_t> bytes) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string text = "0x";
    text.reserve(2 + bytes.size() * 2);
    for (const std::uint8_t byte : bytes) {
        text.push_back(kHex[byte >> 4]);
        text.push_back(kHex[byte & 0x0f]);
    }
    return text;
}

std::string hashBytes(std::span<const std::uint8_t> bytes) {
    std::string text;
    if (!bytes.empty()) {
        text.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    }
    return core::formatHashHex(core::fnv1a64(text));
}

std::expected<std::vector<std::uint8_t>, ServiceError>
readProjectFile(const fs::path& path, std::uint64_t maxBytes) {
    std::error_code error;
    const fs::file_status status = fs::symlink_status(path, error);
    if (error) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "project-document-not-found",
            "project document not found: " + path.generic_string(),
            nlohmann::json{{"file", path.generic_string()}}));
    }
    if (fs::is_symlink(status)) {
        return std::unexpected(makeError(
            kRpcPathDenied, "project-document-symlink",
            "project documents do not follow symlinks: " + path.generic_string(),
            nlohmann::json{{"file", path.generic_string()}}));
    }
    if (!fs::is_regular_file(status)) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "project-document-not-found",
            "project document not found: " + path.generic_string(),
            nlohmann::json{{"file", path.generic_string()}}));
    }
    const std::uintmax_t size = fs::file_size(path, error);
    if (error) {
        return std::unexpected(makeError(
            kRpcInternalError, "read-failed",
            "cannot read project document size: " + path.generic_string(),
            nlohmann::json{{"file", path.generic_string()}, {"error", error.message()}}));
    }
    if (size > maxBytes) {
        return std::unexpected(makeError(
            kRpcCapExceeded, "project-document-too-large",
            "project document exceeds the read cap: " + path.generic_string(),
            nlohmann::json{{"file", path.generic_string()}, {"bytes", size},
                           {"maximum", maxBytes}}));
    }
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return std::unexpected(makeError(
            kRpcInternalError, "read-failed",
            "cannot open project document: " + path.generic_string(),
            nlohmann::json{{"file", path.generic_string()}}));
    }
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    if (!bytes.empty()) {
        in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    if (!in || static_cast<std::uintmax_t>(in.gcount()) != size) {
        return std::unexpected(makeError(
            kRpcInternalError, "read-failed",
            "cannot read project document: " + path.generic_string(),
            nlohmann::json{{"file", path.generic_string()}}));
    }
    return bytes;
}

struct ProjectDocument {
    std::string path;
    std::vector<std::uint8_t> bytes;
    std::string etag;
    bool sealed = false;
    std::string sealedEtag;
};

std::expected<ProjectDocument, ServiceError>
readProjectDocument(const DispatchContext& context, const std::string& path) {
    auto state = readSealedProjectState(context.projectPath);
    if (!state.has_value()) return std::unexpected(state.error());

    ProjectDocument document;
    document.path = path;
    document.sealed = state->sealed;
    if (state->sealed) {
        const auto found = std::find_if(
            state->objects.begin(), state->objects.end(),
            [&](const SealedProjectEntry& entry) { return entry.path == path; });
        if (found == state->objects.end()) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "project-document-not-found",
                "project document is not in the sealed manifest: " + path,
                nlohmann::json{{"path", path}}));
        }
        auto opened = context.vaultKey->withKey(
            [&](const vault::ProjectKey& key)
                -> std::expected<std::vector<std::uint8_t>, ServiceError> {
                return openSealedProjectEntry(context.projectPath, key, state->projectId,
                                              *found);
            });
        if (!opened.has_value()) return std::unexpected(opened.error());
        document.bytes = std::move(*opened);
        document.etag = found->plaintextEtag;
        document.sealedEtag = found->sealedEtag;
        return document;
    }

    if (!isSealableProjectPath(path)) {
        return std::unexpected(makeError(
            kRpcPathDenied, "project-document-outside-seal-set",
            "path is not a sealable project document: " + path,
            nlohmann::json{{"path", path}}));
    }
    auto bytes = readProjectFile(context.projectPath / fs::path(path),
                                 kMaxSealedProjectFileBytes);
    if (!bytes.has_value()) return std::unexpected(bytes.error());
    document.bytes = std::move(*bytes);
    document.etag = hashBytes(document.bytes);
    return document;
}

nlohmann::json documentJson(const ProjectDocument& document) {
    return nlohmann::json{{"path", document.path},
                          {"bytes", document.bytes.size()},
                          {"etag", document.etag},
                          {"sealed", document.sealed}};
}

}  // namespace

std::expected<nlohmann::json, ServiceError>
projectList(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    std::string prefix;
    if (const auto found = params.find("prefix"); found != params.end() && found->is_string()) {
        prefix = found->get<std::string>();
        if (!prefix.empty()) {
            auto validated = canonicalObjectPath(prefix);
            if (!validated.has_value()) return std::unexpected(validated.error());
            prefix = *validated;
        }
    }

    auto state = readSealedProjectState(context.projectPath);
    if (!state.has_value()) return std::unexpected(state.error());

    nlohmann::json objects = nlohmann::json::array();
    std::size_t count = 0;
    if (state->sealed) {
        for (const auto& entry : state->objects) {
            if (!prefix.empty() && entry.path != prefix &&
                entry.path.rfind(prefix + "/", 0) != 0) {
                continue;
            }
            objects.push_back(nlohmann::json{{"path", entry.path},
                                             {"bytes", entry.bytes},
                                             {"etag", entry.plaintextEtag},
                                             {"sealed_etag", entry.sealedEtag}});
            ++count;
        }
    } else {
        auto files = listSealableProjectFiles(context.projectPath);
        if (!files.has_value()) return std::unexpected(files.error());
        for (const auto& path : *files) {
            if (!prefix.empty() && path != prefix && path.rfind(prefix + "/", 0) != 0) {
                continue;
            }
            auto bytes = readProjectFile(context.projectPath / fs::path(path),
                                         kMaxSealedProjectFileBytes);
            if (!bytes.has_value()) return std::unexpected(bytes.error());
            objects.push_back(nlohmann::json{{"path", path},
                                             {"bytes", bytes->size()},
                                             {"etag", hashBytes(*bytes)}});
            ++count;
        }
    }
    return nlohmann::json{{"sealed", state->sealed},
                          {"objects", std::move(objects)},
                          {"count", count}};
}

std::expected<nlohmann::json, ServiceError>
projectRead(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    auto path = canonicalObjectPath(requireString(params, "path"));
    if (!path.has_value()) return std::unexpected(path.error());
    auto document = readProjectDocument(context, *path);
    if (!document.has_value()) return std::unexpected(document.error());

    const auto offsetField = optionalUint64(params, "offset");
    const auto lengthField = optionalUint64(params, "length");
    const bool chunked = offsetField.has_value() || lengthField.has_value();
    nlohmann::json result = documentJson(*document);
    if (!document->sealedEtag.empty()) result["sealed_etag"] = document->sealedEtag;
    if (chunked) {
        const std::uint64_t offset = offsetField.value_or(0);
        const std::uint64_t length = lengthField.value_or(kMaxProjectReadChunkBytes);
        if (length == 0 || length > kMaxProjectReadChunkBytes) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "invalid-chunk",
                "project read length must be 1..1048576 bytes",
                nlohmann::json{{"field", "length"},
                               {"maximum", kMaxProjectReadChunkBytes}}));
        }
        if (offset > document->bytes.size()) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "invalid-offset",
                "project read offset is past the end of the document",
                nlohmann::json{{"field", "offset"},
                               {"bytes", document->bytes.size()}}));
        }
        const std::size_t available =
            document->bytes.size() - static_cast<std::size_t>(offset);
        const std::size_t count = static_cast<std::size_t>(
            std::min<std::uint64_t>(length, available));
        result["offset"] = offset;
        result["length"] = count;
        result["eof"] = offset + count >= document->bytes.size();
        result["content_hex"] =
            hexBytes(std::span<const std::uint8_t>(document->bytes.data() + offset, count));
        return result;
    }
    if (document->bytes.size() > kMaxInlineProjectBytes) {
        result["content_omitted"] = true;
        result["hint"] = "use offset/length chunks for large project documents";
        return result;
    }
    if (isTextualBytes(document->bytes)) {
        result["content"] =
            std::string(document->bytes.begin(), document->bytes.end());
    } else {
        result["content_hex"] = hexBytes(document->bytes);
    }
    return result;
}

std::expected<nlohmann::json, ServiceError>
projectView(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    auto path = canonicalObjectPath(requireString(params, "path"));
    if (!path.has_value()) return std::unexpected(path.error());
    auto document = readProjectDocument(context, *path);
    if (!document.has_value()) return std::unexpected(document.error());
    if (document->bytes.size() > kMaxInlineProjectBytes) {
        nlohmann::json result = documentJson(*document);
        result["sealed"] = document->sealed;
        result["view_omitted"] = true;
        result["hint"] = "document exceeds the 4 MiB view cap; use project.read chunks";
        if (!document->sealedEtag.empty()) result["sealed_etag"] = document->sealedEtag;
        return result;
    }

    auto view = buildObjectView(document->path, document->etag, document->bytes);
    if (!view.has_value()) return std::unexpected(view.error());
    nlohmann::json result = view->toJSON();
    result["sealed"] = document->sealed;
    if (!document->sealedEtag.empty()) result["sealed_etag"] = document->sealedEtag;
    return result;
}

std::expected<nlohmann::json, ServiceError>
projectMergePreview(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    auto path = canonicalObjectPath(requireString(params, "path"));
    if (!path.has_value()) return std::unexpected(path.error());
    const auto base = params.find("base");
    if (base == params.end()) {
        paramError("missing-field", "missing required field 'base'",
                   nlohmann::json{{"field", "base"}});
    }
    const auto local = params.find("local");
    if (local == params.end()) {
        paramError("missing-field", "missing required field 'local'",
                   nlohmann::json{{"field", "local"}});
    }

    auto document = readProjectDocument(context, *path);
    if (!document.has_value()) return std::unexpected(document.error());

    nlohmann::json remote;
    try {
        const std::string text(document->bytes.begin(), document->bytes.end());
        remote = nlohmann::json::parse(text);
    } catch (const nlohmann::json::exception&) {
        return std::unexpected(makeError(kRpcApiError, "invalid-json",
                                         "project document is not valid JSON: " + *path,
                                         nlohmann::json{{"path", *path}}));
    }

    auto merged = api::mergeJsonDocuments(*base, *local, remote);
    if (!merged.has_value()) return std::unexpected(fromApiError(merged.error()));

    nlohmann::json result = merged->toJSON();
    result["path"] = *path;
    result["etag"] = document->etag;
    result["sealed"] = document->sealed;
    if (!document->sealedEtag.empty()) result["sealed_etag"] = document->sealedEtag;
    return result;
}

std::expected<nlohmann::json, ServiceError>
projectDiff(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    auto leftPath = canonicalObjectPath(requireString(params, "left"));
    if (!leftPath.has_value()) return std::unexpected(leftPath.error());
    auto rightPath = canonicalObjectPath(requireString(params, "right"));
    if (!rightPath.has_value()) return std::unexpected(rightPath.error());

    auto left = readProjectDocument(context, *leftPath);
    if (!left.has_value()) return std::unexpected(left.error());
    auto right = readProjectDocument(context, *rightPath);
    if (!right.has_value()) return std::unexpected(right.error());

    const bool changed = left->etag != right->etag;
    nlohmann::json result = nlohmann::json::object();
    result["left"] = documentJson(*left);
    result["right"] = documentJson(*right);
    result["changed"] = changed;
    if (!changed) {
        result["text"] = isTextualBytes(left->bytes);
        result["lines"] = nlohmann::json::array();
        return result;
    }

    const ContentDiff diff = diffContent(left->bytes, right->bytes);
    result["text"] = diff.textual;
    if (!diff.textual) {
        result["binary"] = true;
        return result;
    }
    result["lines"] = diff.lines;
    result["truncated"] = diff.truncated;
    if (diff.json) {
        result["json"] = true;
        result["json_changes"] = diff.jsonChanges;
        result["json_truncated"] = diff.jsonTruncated;
    }
    return result;
}

}  // namespace voyabon::service::detail
