// voyabon-service - audit-backed document history (Phase 7.3).
#include "document_history.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <map>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "path_policy.hpp"

namespace voyabon::service::detail {
namespace {

namespace fs = std::filesystem;

std::string stringField(const nlohmann::json& value, const char* key) {
    if (!value.is_object()) return {};
    const auto found = value.find(key);
    if (found == value.end() || !found->is_string()) return {};
    return found->get<std::string>();
}

std::string nestedId(const nlohmann::json& value, const char* key) {
    const auto found = value.find(key);
    if (found == value.end() || !found->is_object()) return {};
    return stringField(*found, "id");
}

std::string objectPath(const char* directory, const std::string& id, const char* extension) {
    if (id.empty() || !api::isValidCardId(id)) return {};
    auto path = canonicalObjectPath(std::string(directory) + id + extension);
    return path.has_value() ? *path : std::string();
}

std::string resultField(const nlohmann::json* result, const char* key) {
    return result == nullptr ? std::string() : stringField(*result, key);
}

std::string relativePath(const std::string& value, const fs::path& root) {
    if (value.empty() || root.empty()) return {};
    std::error_code error;
    const fs::path relative = fs::relative(fs::path(value), root, error);
    if (error || relative.empty()) return {};
    auto canonical = canonicalObjectPath(relative.generic_string());
    return canonical.has_value() ? *canonical : std::string();
}

std::string cardId(const std::string& method, const nlohmann::json& params,
                   const nlohmann::json* result) {
    std::string id;
    if (method == "card.addEffect") {
        id = stringField(params, "cardId");
    } else if (method == "card.create" || method == "card.update") {
        id = nestedId(params, "card");
    } else {
        id = stringField(params, "id");
    }
    if (id.empty() && result != nullptr) id = nestedId(*result, "card");
    return id;
}

std::string nestedObjectId(const char* objectKey, const nlohmann::json& params,
                           const nlohmann::json* result) {
    std::string id = nestedId(params, objectKey);
    if (id.empty() && result != nullptr) id = nestedId(*result, objectKey);
    return id;
}

std::string assetId(const nlohmann::json& params, const nlohmann::json* result) {
    std::string id = stringField(params, "id");
    if (id.empty() && result != nullptr) id = nestedId(*result, "asset");
    return api::isValidCardId(id) ? id : std::string();
}

}  // namespace

ChangeTarget changeTargetFor(const std::string& method, const nlohmann::json& params,
                             const nlohmann::json* result, const fs::path& apiRoot) {
    ChangeTarget target;
    if (method.rfind("handoff.", 0) == 0 && method != "handoff.list" &&
        method != "handoff.get") {
        const nlohmann::json* view = nullptr;
        if (result != nullptr && result->is_object()) {
            const auto found = result->find("handoff");
            if (found != result->end() && found->is_object()) view = &*found;
        }
        if (view != nullptr) {
            target.change = "handoff";
            target.document = stringField(*view, "document");
            target.asset = stringField(*view, "asset");
            target.etag = stringField(*view, "etag");
            target.handoffId = stringField(*view, "id");
        }
        return target;
    }
    if (method == "card.create") {
        target.change = "create";
        target.document = objectPath("cards/", cardId(method, params, result), ".json");
    } else if (method == "card.update" || method == "card.addEffect") {
        target.change = "update";
        target.document = objectPath("cards/", cardId(method, params, result), ".json");
    } else if (method == "card.delete") {
        target.change = "delete";
        target.document = objectPath("cards/", cardId(method, params, result), ".json");
    } else if (method == "deck.create") {
        target.change = "create";
        target.document =
            objectPath("decks/", nestedObjectId("deck", params, result), ".json");
    } else if (method == "deck.update") {
        target.change = "update";
        target.document =
            objectPath("decks/", nestedObjectId("deck", params, result), ".json");
    } else if (method == "deck.delete") {
        target.change = "delete";
        target.document = objectPath("decks/", stringField(params, "id"), ".json");
    } else if (method == "template.create") {
        target.change = "create";
        target.document =
            objectPath("templates/", nestedObjectId("template", params, result), ".json");
    } else if (method == "template.update") {
        target.change = "update";
        target.document =
            objectPath("templates/", nestedObjectId("template", params, result), ".json");
    } else if (method == "template.delete") {
        target.change = "delete";
        target.document = objectPath("templates/", stringField(params, "id"), ".json");
    } else if (method == "asset.import") {
        target.change = "import";
        target.asset = assetId(params, result);
        target.document = relativePath(resultField(result, "file"), apiRoot);
    } else if (method == "asset.update") {
        target.change = "update";
        target.asset = assetId(params, result);
        target.document = relativePath(resultField(result, "file"), apiRoot);
    } else if (method == "asset.reimport") {
        target.change = "reimport";
        target.asset = assetId(params, result);
        target.document = relativePath(resultField(result, "file"), apiRoot);
    } else if (method == "asset.delete") {
        target.change = "delete";
        target.asset = assetId(params, nullptr);
    } else if (method == "authoring.compile") {
        target.change = "compile";
    } else if (method == "project.seal") {
        target.change = "seal";
    } else if (method == "project.unseal") {
        target.change = "unseal";
    }
    if (result != nullptr) target.etag = resultField(result, "etag");
    return target;
}

void applyPreviewTarget(const std::string& method, const nlohmann::json& previewDiff,
                        ChangeTarget& target) {
    if (!previewDiff.is_object()) return;
    const auto found = previewDiff.find("target");
    if (found == previewDiff.end() || !found->is_string()) return;
    std::string targetPath = found->get<std::string>();
    // Asset previews target the metadata sidecar; history uses the binary path
    // so pending and executed entries share the same document.
    static constexpr std::string_view kMetaSuffix = ".meta.json";
    if (method.rfind("asset.", 0) == 0 && targetPath.size() > kMetaSuffix.size() &&
        targetPath.compare(targetPath.size() - kMetaSuffix.size(), kMetaSuffix.size(),
                           kMetaSuffix) == 0) {
        targetPath.resize(targetPath.size() - kMetaSuffix.size());
    }
    auto document = canonicalObjectPath(targetPath);
    if (!document.has_value()) return;
    if (target.document.empty()) target.document = *document;
    if (target.asset.empty() && method.rfind("asset.", 0) == 0) {
        const std::string stem = fs::path(*document).stem().string();
        if (api::isValidCardId(stem)) target.asset = stem;
    }
}

std::expected<nlohmann::json, ServiceError>
projectHistory(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    DocumentHistoryQuery query;
    query.limit = kDefaultDocumentHistoryEntries;
    const bool hasPath = params.contains("path");
    const bool hasAsset = params.contains("asset");
    if (hasPath && hasAsset) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-target",
            "history accepts either path or asset, not both",
            nlohmann::json{{"fields", nlohmann::json::array({"path", "asset"})}}));
    }
    if (hasPath) {
        const auto found = params.find("path");
        if (!found->is_string() || found->get<std::string>().empty()) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "invalid-type", "'path' must be a non-empty string",
                nlohmann::json{{"field", "path"}}));
        }
        query.path = found->get<std::string>();
    }
    if (hasAsset) {
        const auto found = params.find("asset");
        if (!found->is_string() || found->get<std::string>().empty()) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "invalid-type", "'asset' must be a non-empty string",
                nlohmann::json{{"field", "asset"}}));
        }
        query.asset = found->get<std::string>();
    }
    if (params.contains("limit")) {
        query.limit = requireUint32(params, "limit", 1, kMaxDocumentHistoryEntries,
                                    kDefaultDocumentHistoryEntries);
    }
    if (params.contains("before")) query.before = optionalUint64(params, "before").value_or(0);

    const fs::path auditPath = context.auditPath.empty()
                                   ? defaultAuditPath(context.projectPath)
                                   : context.auditPath;
    return readDocumentHistory(auditPath, query);
}

}  // namespace voyabon::service::detail
