// voyabon-service - sealed object list/read/view/write/delete/history/diff handlers.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "content_diff.hpp"
#include "object_view.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/util.hpp"
#include "voyabon/vault.hpp"
#include "vault_store.hpp"
#include "vault_store_internal.hpp"

namespace voyabon::service::detail {

namespace fs = std::filesystem;

std::expected<nlohmann::json, ServiceError> objectList(api::Client&, const nlohmann::json& params,
                                                       const DispatchContext& context) {
    std::string prefix;
    if (const auto found = params.find("prefix"); found != params.end() && found->is_string()) {
        prefix = found->get<std::string>();
        if (!prefix.empty()) {
            auto validated = canonicalObjectPath(prefix);
            if (!validated.has_value()) return std::unexpected(validated.error());
            prefix = *validated;
        }
    }

    std::vector<nlohmann::json> entries;
    const fs::path directory = objectsDirectory(context.projectPath);
    std::error_code error;
    if (fs::is_directory(directory, error) && !error) {
        for (fs::recursive_directory_iterator
                 it(directory, fs::directory_options::skip_permission_denied, error),
             end;
             !error && it != end; it.increment(error)) {
            std::error_code fileError;
            if (!it->is_regular_file(fileError) || fileError) continue;
            if (it->path().extension().string() != ".sealed") continue;
            const fs::path relative = fs::relative(it->path(), directory, fileError);
            if (fileError) continue;
            std::string path = relative.generic_string();
            path.resize(path.size() - std::string_view(".sealed").size());
            if (!prefix.empty() && path != prefix && path.rfind(prefix + "/", 0) != 0) continue;
            const auto size = it->file_size(fileError);
            if (fileError) continue;
            entries.push_back(nlohmann::json{
                {"path", path}, {"sealed_bytes", size}, {"etag", sealedObjectEtag(it->path())}});
        }
    }
    std::sort(entries.begin(), entries.end(), [](const nlohmann::json& a, const nlohmann::json& b) {
        return a.at("path").get<std::string>() < b.at("path").get<std::string>();
    });
    const std::size_t count = entries.size();
    nlohmann::json array = nlohmann::json::array();
    for (auto& entry : entries)
        array.push_back(std::move(entry));
    return nlohmann::json{
        {"objects", std::move(array)}, {"count", count}, {"version", std::string(kObjectVersion)}};
}

std::expected<nlohmann::json, ServiceError> objectRead(api::Client&, const nlohmann::json& params,
                                                       const DispatchContext& context) {
    auto path = canonicalObjectPath(requireString(params, "path"));
    if (!path.has_value()) return std::unexpected(path.error());

    std::string requestedEtag;
    const auto etagField = params.find("etag");
    if (etagField != params.end() && !etagField->is_null()) {
        if (!etagField->is_string() || etagField->get<std::string>().empty()) {
            return std::unexpected(makeError(kRpcInvalidParams, "invalid-type",
                                             "'etag' must be a non-empty string",
                                             nlohmann::json{{"field", "etag"}}));
        }
        requestedEtag = etagField->get<std::string>();
    }

    struct OpenedObject {
        ResolvedRevision revision;
        std::vector<std::uint8_t> content;
    };
    std::lock_guard<std::mutex> guard(objectMutationMutex());
    // Check the key first: a locked vault must not reveal whether an object
    // exists through an object-not-found response.
    auto opened = context.vaultKey->withKey(
        [&](const vault::ProjectKey& key) -> std::expected<OpenedObject, ServiceError> {
            ResolvedRevision revision;
            if (requestedEtag.empty()) {
                const fs::path target = sealedObjectPath(context.projectPath, *path);
                std::error_code error;
                if (!fs::is_regular_file(target, error) || error) {
                    return std::unexpected(makeError(kRpcInvalidParams, "object-not-found",
                                                     "sealed object not found: " + *path,
                                                     nlohmann::json{{"path", *path}}));
                }
                revision =
                    makeResolved(target, nextRevision(listHistory(context.projectPath, *path)),
                                 std::string(kObjectVersion), true);
            } else {
                auto found = findRevision(context.projectPath, *path, requestedEtag);
                if (!found.has_value()) {
                    return std::unexpected(
                        makeError(kRpcInvalidParams, "object-version-not-found",
                                  "no sealed revision matches the requested etag",
                                  nlohmann::json{{"path", *path}, {"etag", requestedEtag}}));
                }
                revision = std::move(*found);
            }
            auto bytes = vault::readSealedObject(
                revision.file, key, objectContextFor(context.projectPath, *path, revision.version),
                kMaxSealedBytes);
            if (!bytes.has_value()) return std::unexpected(fromVaultError(bytes.error()));
            return OpenedObject{std::move(revision), std::move(*bytes)};
        });
    if (!opened.has_value()) return std::unexpected(opened.error());

    nlohmann::json result{{"path", *path},
                          {"bytes", opened->content.size()},
                          {"content_hex", core::hexEncode(opened->content)},
                          {"version", opened->revision.version},
                          {"etag", opened->revision.etag},
                          {"revision", opened->revision.revision},
                          {"current", opened->revision.current}};
    if (isTextualBytes(opened->content)) {
        result["content"] = std::string(opened->content.begin(), opened->content.end());
    }
    return result;
}

std::expected<nlohmann::json, ServiceError>
objectView(api::Client& client, const nlohmann::json& params, const DispatchContext& context) {
    auto read = objectRead(client, params, context);
    if (!read.has_value()) return std::unexpected(read.error());
    const std::string path = read->at("path").get<std::string>();
    const std::string etag = read->at("etag").get<std::string>();

    const std::string hex = read->at("content_hex").get<std::string>();
    auto decoded = core::hexDecode(hex);
    if (!decoded.has_value()) {
        return std::unexpected(makeError(kRpcInternalError, "object-content-invalid",
                                         "stored object hex is malformed"));
    }
    std::vector<std::uint8_t> content = std::move(*decoded);

    auto view = buildObjectView(path, etag, content);
    if (!view.has_value()) return std::unexpected(view.error());
    nlohmann::json result = view->toJSON();
    result["revision"] = read->at("revision");
    result["current"] = read->at("current");
    result["version"] = read->at("version");
    return result;
}

std::expected<nlohmann::json, ServiceError> objectWrite(api::Client&, const nlohmann::json& params,
                                                        const DispatchContext& context) {
    auto path = canonicalObjectPath(requireString(params, "path"));
    if (!path.has_value()) return std::unexpected(path.error());
    auto content = objectContent(params);
    if (!content.has_value()) return std::unexpected(content.error());

    std::lock_guard<std::mutex> guard(objectMutationMutex());
    const fs::path target = sealedObjectPath(context.projectPath, *path);
    auto etagCheck = checkExpectedEtag(params, sealedObjectEtag(target));
    if (!etagCheck.has_value()) return std::unexpected(etagCheck.error());

    auto sealed =
        context.vaultKey->withKey([&](const vault::ProjectKey& key)
                                      -> std::expected<std::vector<std::uint8_t>, ServiceError> {
            auto sealedBytes = vault::sealObject(key, objectContext(context, *path), *content);
            if (!sealedBytes.has_value()) {
                return std::unexpected(fromVaultError(sealedBytes.error()));
            }
            return std::move(*sealedBytes);
        });
    if (!sealed.has_value()) return std::unexpected(sealed.error());

    // Preserve the current revision before replacing it. If archiving fails the
    // write is aborted; a failed replacement can leave a duplicate history entry,
    // which is harmless.
    auto archived = archiveCurrentObject(context.projectPath, *path);
    if (!archived.has_value()) return std::unexpected(archived.error());
    pruneHistory(context.projectPath, *path);

    const std::string sealedText(reinterpret_cast<const char*>(sealed->data()), sealed->size());
    auto written = writeFileAtomic0600(target, sealedText);
    if (!written.has_value()) return std::unexpected(written.error());
    return nlohmann::json{{"path", *path},
                          {"bytes", content->size()},
                          {"version", std::string(kObjectVersion)},
                          {"etag", sealedObjectEtag(target)},
                          {"revision", nextRevision(listHistory(context.projectPath, *path))},
                          {"current", true}};
}

std::expected<nlohmann::json, ServiceError> objectDelete(api::Client&, const nlohmann::json& params,
                                                         const DispatchContext& context) {
    auto path = canonicalObjectPath(requireString(params, "path"));
    if (!path.has_value()) return std::unexpected(path.error());
    const fs::path target = sealedObjectPath(context.projectPath, *path);

    std::lock_guard<std::mutex> guard(objectMutationMutex());
    // Authenticate the object before shredding it: a wrong key or a path/context
    // mismatch must not be treated as a successful deletion, and a locked vault
    // must not reveal whether the object exists.
    auto verified = context.vaultKey->withKey(
        [&](const vault::ProjectKey& key) -> std::expected<void, ServiceError> {
            const std::string etag = sealedObjectEtag(target);
            if (etag == "0x0") {
                return std::unexpected(makeError(kRpcInvalidParams, "object-not-found",
                                                 "sealed object not found: " + *path,
                                                 nlohmann::json{{"path", *path}}));
            }
            auto etagCheck = checkExpectedEtag(params, etag);
            if (!etagCheck.has_value()) return std::unexpected(etagCheck.error());
            auto opened = vault::readSealedObject(target, key, objectContext(context, *path),
                                                  kMaxSealedBytes);
            if (!opened.has_value()) return std::unexpected(fromVaultError(opened.error()));
            return {};
        });
    if (!verified.has_value()) return std::unexpected(verified.error());

    // Deleting an object shreds every revision: keeping history would defeat the
    // deletion guarantee once the ciphertext is still readable with the live key.
    const auto history = listHistory(context.projectPath, *path);
    std::error_code error;
    fs::remove(target, error);
    if (error) {
        return std::unexpected(makeError(kRpcInternalError, "delete-failed",
                                         "cannot remove sealed object: " + error.message(),
                                         nlohmann::json{{"path", *path}}));
    }
    auto historyRemoved = removeObjectHistory(context.projectPath, *path);
    if (!historyRemoved.has_value()) return std::unexpected(historyRemoved.error());
    return nlohmann::json{{"deleted", *path}, {"revisions_deleted", history.size()}};
}

std::expected<nlohmann::json, ServiceError>
objectHistory(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    auto path = canonicalObjectPath(requireString(params, "path"));
    if (!path.has_value()) return std::unexpected(path.error());
    const std::uint32_t limit =
        requireUint32(params, "limit", 1, static_cast<std::uint32_t>(kMaxObjectHistoryEntries),
                      static_cast<std::uint32_t>(kMaxObjectHistoryEntries));

    std::lock_guard<std::mutex> guard(objectMutationMutex());
    const auto history = listHistory(context.projectPath, *path);
    const fs::path currentPath = sealedObjectPath(context.projectPath, *path);
    std::error_code error;
    nlohmann::json current = nullptr;
    if (fs::is_regular_file(currentPath, error) && !error) {
        const ResolvedRevision revision =
            makeResolved(currentPath, nextRevision(history), std::string(kObjectVersion), true);
        current = nlohmann::json{{"revision", revision.revision},
                                 {"version", revision.version},
                                 {"sealed_bytes", revision.sealedBytes},
                                 {"etag", revision.etag},
                                 {"current", true}};
    }
    nlohmann::json revisions = nlohmann::json::array();
    for (auto it = history.rbegin(); it != history.rend() && revisions.size() < limit; ++it) {
        revisions.push_back(nlohmann::json{{"revision", it->revision},
                                           {"version", it->version},
                                           {"sealed_bytes", it->sealedBytes},
                                           {"etag", sealedObjectEtag(it->path)},
                                           {"current", false}});
    }
    const std::size_t count = revisions.size();
    return nlohmann::json{{"path", *path},
                          {"current", std::move(current)},
                          {"revisions", std::move(revisions)},
                          {"count", count},
                          {"version", std::string(kObjectVersion)}};
}

std::expected<nlohmann::json, ServiceError> objectDiff(api::Client&, const nlohmann::json& params,
                                                       const DispatchContext& context) {
    auto path = canonicalObjectPath(requireString(params, "path"));
    if (!path.has_value()) return std::unexpected(path.error());

    const auto optionalEtag =
        [&](const char* field) -> std::expected<std::optional<std::string>, ServiceError> {
        const auto found = params.find(field);
        if (found == params.end() || found->is_null()) return std::optional<std::string>{};
        if (!found->is_string() || found->get<std::string>().empty()) {
            return std::unexpected(
                makeError(kRpcInvalidParams, "invalid-type",
                          std::string("'") + field + "' must be a non-empty string",
                          nlohmann::json{{"field", field}}));
        }
        return std::optional<std::string>(found->get<std::string>());
    };
    auto fromEtag = optionalEtag("from");
    if (!fromEtag.has_value()) return std::unexpected(fromEtag.error());
    auto toEtag = optionalEtag("to");
    if (!toEtag.has_value()) return std::unexpected(toEtag.error());

    std::lock_guard<std::mutex> guard(objectMutationMutex());
    const auto history = listHistory(context.projectPath, *path);
    const fs::path currentPath = sealedObjectPath(context.projectPath, *path);
    std::error_code error;
    const bool hasCurrent = fs::is_regular_file(currentPath, error) && !error;

    const auto resolve =
        [&](const std::string& etag) -> std::expected<ResolvedRevision, ServiceError> {
        auto found = findRevision(context.projectPath, *path, etag);
        if (!found.has_value()) {
            return std::unexpected(makeError(kRpcInvalidParams, "object-version-not-found",
                                             "no sealed revision matches the requested etag",
                                             nlohmann::json{{"path", *path}, {"etag", etag}}));
        }
        return std::move(*found);
    };

    ResolvedRevision toRevision;
    if (toEtag->has_value()) {
        auto resolved = resolve(**toEtag);
        if (!resolved.has_value()) return std::unexpected(resolved.error());
        toRevision = std::move(*resolved);
    } else if (hasCurrent) {
        toRevision =
            makeResolved(currentPath, nextRevision(history), std::string(kObjectVersion), true);
    } else {
        return std::unexpected(makeError(kRpcInvalidParams, "object-not-found",
                                         "sealed object not found: " + *path,
                                         nlohmann::json{{"path", *path}}));
    }

    ResolvedRevision fromRevision;
    if (fromEtag->has_value()) {
        auto resolved = resolve(**fromEtag);
        if (!resolved.has_value()) return std::unexpected(resolved.error());
        fromRevision = std::move(*resolved);
    } else if (!history.empty()) {
        fromRevision = makeResolved(history.back().path, history.back().revision,
                                    history.back().version, false);
    } else {
        fromRevision = toRevision;
    }

    struct DiffContents {
        std::vector<std::uint8_t> before;
        std::vector<std::uint8_t> after;
    };
    auto contents = context.vaultKey->withKey(
        [&](const vault::ProjectKey& key) -> std::expected<DiffContents, ServiceError> {
            auto before = vault::readSealedObject(
                fromRevision.file, key,
                objectContextFor(context.projectPath, *path, fromRevision.version),
                kMaxSealedBytes);
            if (!before.has_value()) return std::unexpected(fromVaultError(before.error()));
            auto after = vault::readSealedObject(
                toRevision.file, key,
                objectContextFor(context.projectPath, *path, toRevision.version), kMaxSealedBytes);
            if (!after.has_value()) return std::unexpected(fromVaultError(after.error()));
            return DiffContents{std::move(*before), std::move(*after)};
        });
    if (!contents.has_value()) return std::unexpected(contents.error());

    const bool changed = fromRevision.etag != toRevision.etag;
    nlohmann::json result{{"path", *path},
                          {"changed", changed},
                          {"from", revisionJson(fromRevision, contents->before.size())},
                          {"to", revisionJson(toRevision, contents->after.size())}};
    const ContentDiff diff = diffContent(contents->before, contents->after);
    if (!changed) {
        result["text"] = diff.textual;
        result["lines"] = nlohmann::json::array();
        return result;
    }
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
