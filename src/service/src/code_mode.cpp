// voyabon-service - code-mode dispatch (P5.6).
//
// `code.search` is a read-only manifest/schema/docs query. `code.execute` runs
// a script in the capability-bound runtime and routes every host call back
// through this service's dispatch table. The script never sees the project
// filesystem, network, tokens, or approvals directly.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "approval.hpp"
#include "document_history.hpp"
#include "internal.hpp"
#include "voyabon/code.hpp"

namespace voyabon::service::detail {
namespace {

using Result = std::expected<nlohmann::json, ServiceError>;

const code::Catalog& sdkCatalog() {
    static const code::Catalog catalog =
        code::Catalog::fromDescribe(api::Client::describe());
    return catalog;
}

std::string accessForScopes(const std::vector<Scope>& scopes) {
    if (hasScope(scopes, Scope::Admin)) return "admin";
    if (hasScope(scopes, Scope::Write)) return "write";
    if (hasScope(scopes, Scope::Simulate)) return "simulate";
    return "read";
}

// Search covers the whole service surface (API + approval/service/code-mode
// methods), while the generated SDK remains API-only so a script cannot call
// service or approval administration directly.
const code::Catalog& searchCatalog() {
    static const code::Catalog catalog = [] {
        nlohmann::json describe = api::Client::describe();
        nlohmann::json methods = describe.value("methods", nlohmann::json::array());
        std::set<std::string> names;
        for (const auto& method : methods) {
            if (method.is_object()) names.insert(method.value("name", ""));
        }
        const nlohmann::json manifest = serviceManifest();
        if (const auto serviceMethods = manifest.find("service_methods");
            serviceMethods != manifest.end() && serviceMethods->is_array()) {
            for (const auto& method : *serviceMethods) {
                if (!method.is_object()) continue;
                const std::string name = method.value("name", "");
                if (name.empty() || names.contains(name)) continue;
                std::vector<Scope> scopes;
                for (const auto& scope : method.value("scopes", nlohmann::json::array())) {
                    if (!scope.is_string()) continue;
                    if (const auto parsed = scopeFromString(scope.get<std::string>());
                        parsed.has_value()) {
                        scopes.push_back(*parsed);
                    }
                }
                methods.push_back(nlohmann::json{
                    {"name", name},
                    {"access", accessForScopes(scopes)},
                    {"description", method.value("description", "")},
                    {"params", nlohmann::json::array()}});
                names.insert(name);
            }
        }
        describe["methods"] = std::move(methods);
        return code::Catalog::fromDescribe(describe);
    }();
    return catalog;
}

bool isCallableMethod(const std::string& method) {
    if (method.rfind("service.", 0) == 0) return false;
    if (method.rfind("approval.", 0) == 0) return false;
    if (method.rfind("code.", 0) == 0) return false;
    // Vault lifecycle is an administrative setup operation, not a code-mode
    // capability. Sealed objects stay reachable only through scoped API calls.
    if (method.rfind("vault.", 0) == 0) return false;
    if (method.rfind("object.", 0) == 0) return false;
    // Sealed-project lifecycle is an administrative migration boundary, not a
    // code-mode capability; scripts may read/write documents through the API
    // while the service has already materialized the working tree.
    if (method.rfind("project.seal", 0) == 0) return false;
    if (method.rfind("project.unseal", 0) == 0) return false;
    const MethodSpec* spec = findMethod(method);
    return spec != nullptr && !spec->handshake;
}

void auditNested(const DispatchContext& context, const std::string& method,
                 std::vector<Scope> scopes, const nlohmann::json& params,
                 const std::string& decision, const std::string& outcome,
                 const std::string& errorCode = {}, const std::string& approvalId = {},
                 const nlohmann::json* result = nullptr,
                 const ChangeTarget* targetOverride = nullptr) {
    if (!context.auditAppend) return;
    AuditRecord record;
    record.client = context.clientName;
    record.clientVersion = context.clientVersion;
    record.tokenId = context.tokenId;
    record.tokenName = context.tokenName;
    record.tokenRole = context.tokenRole;
    record.method = method;
    record.requiredScopes = std::move(scopes);
    record.decision = decision;
    record.outcome = outcome;
    record.errorCode = errorCode;
    record.paramsHash = paramsHash(params);
    record.approvalId = approvalId;
    const std::filesystem::path targetRoot =
        context.apiRoot.empty() ? context.projectPath : context.apiRoot;
    const ChangeTarget target =
        targetOverride != nullptr
            ? *targetOverride
            : changeTargetFor(method, params, result, targetRoot);
    record.change = target.change;
    record.document = target.document;
    record.asset = target.asset;
    record.etag = target.etag;
    record.handoffId = target.handoffId;
    (void)context.auditAppend(std::move(record));
}

code::HostResult callFromScript(api::Client& client, const DispatchContext& context,
                                const code::HostCall& call) {
    if (!isCallableMethod(call.method)) {
        auditNested(context, call.method, {}, call.params, "denied", "error",
                    "method-not-allowed");
        return code::HostResult::failure(
            "method-not-allowed",
            "'" + call.method + "' is not callable from code mode",
            nlohmann::json{{"method", call.method}});
    }
    const MethodSpec* spec = findMethod(call.method);
    if (spec == nullptr) {
        auditNested(context, call.method, {}, call.params, "denied", "error",
                    "method-not-found");
        return code::HostResult::failure("method-not-found", "unknown method: " + call.method,
                                         nlohmann::json{{"method", call.method}});
    }

    std::vector<Scope> required = spec->scopes;
    for (const Scope scope : required) {
        if (!hasScope(context.tokenScopes, scope)) {
            auditNested(context, call.method, required, call.params, "denied", "error",
                        "missing-scope");
            return code::HostResult::failure(
                "missing-scope", "token lacks the required scope",
                nlohmann::json{{"missing", scopeName(scope)}, {"method", call.method}});
        }
    }

    const bool write = requiresWriteForParams(*spec, call.params);
    if (write) required.push_back(Scope::Write);

    if (write && !hasScope(context.tokenScopes, Scope::Write)) {
        auditNested(context, call.method, required, call.params, "denied", "error",
                    "missing-scope");
        return code::HostResult::failure(
            "missing-scope", "token lacks the required write scope",
            nlohmann::json{{"missing", "write"}, {"method", call.method}});
    }

    if (write && context.approval == ApprovalMode::Queue && isQueueableWrite(call.method)) {
        auto preview = previewWrite(client, call.method, call.params, context);
        if (!preview.has_value()) {
            auditNested(context, call.method, required, call.params, "denied", "error",
                        preview.error().serviceCode);
            return code::HostResult::failure(preview.error().serviceCode,
                                             preview.error().message,
                                             preview.error().data);
        }
        auto etag = checkPreviewEtag(call.params, *preview);
        if (!etag.has_value()) {
            auditNested(context, call.method, required, call.params, "denied", "error",
                        etag.error().serviceCode);
            return code::HostResult::failure(etag.error().serviceCode, etag.error().message,
                                             etag.error().data);
        }

        ApprovalEntry entry;
        entry.tokenId = context.tokenId;
        entry.tokenName = context.tokenName;
        entry.tokenRole = context.tokenRole;
        entry.client = context.clientName;
        entry.clientVersion = context.clientVersion;
        entry.method = call.method;
        entry.requiredScopes = required;
        entry.params = call.params;
        entry.paramsHash = paramsHash(call.params);
        auto target = changeTargetFor(call.method, call.params, nullptr,
                                      context.apiRoot.empty() ? context.projectPath
                                                              : context.apiRoot);
        applyPreviewTarget(call.method, preview->diff, target);
        entry.change = target.change;
        entry.document = target.document;
        entry.asset = target.asset;
        entry.diff = std::move(preview->diff);
        entry.precondition = std::move(preview->precondition);
        entry.executionParams = std::move(preview->executionParams);

        auto queued = enqueueApproval(context.projectPath, std::move(entry),
                                      context.maxPendingApprovals,
                                      context.maxApprovalEntries);
        if (!queued.has_value()) {
            auditNested(context, call.method, required, call.params, "denied", "error",
                        queued.error().serviceCode);
            return code::HostResult::failure(queued.error().serviceCode,
                                             queued.error().message, queued.error().data);
        }
        auditNested(context, call.method, required, call.params, "pending", "pending", "",
                    queued->id, nullptr, &target);
        return code::HostResult::failure(
            "approval-required",
            "write is queued for approval; it was not applied",
            nlohmann::json{{"approval_id", queued->id},
                           {"method", call.method},
                           {"status", "pending"}});
    }

    auto result = dispatch(client, call.method, call.params, context);
    if (!result.has_value()) {
        auditNested(context, call.method, required, call.params, "allowed", "error",
                    result.error().serviceCode);
        return code::HostResult::failure(result.error().serviceCode,
                                         result.error().message, result.error().data);
    }
    auditNested(context, call.method, required, call.params, "allowed", "ok", "", "",
                &*result);
    return code::HostResult::success(std::move(*result));
}

}  // namespace

Result codeSearch(const nlohmann::json& params, const DispatchContext& context) {
    code::SearchOptions options;
    options.query = optionalString(params, "query").value_or("");
    options.kinds = optionalStringArray(params, "kinds");
    const std::uint32_t limit =
        requireUint32(params, "limit", 1, static_cast<std::uint32_t>(code::kMaxSearchLimit),
                      static_cast<std::uint32_t>(code::kDefaultSearchLimit));
    options.limit = limit;
    options.docsRoot = context.docsRoot;

    nlohmann::json result = searchCatalog().search(options);
    if (result.contains("error")) {
        paramError("invalid-params", result["error"].get<std::string>(),
                   nlohmann::json{{"field", "kinds"}});
    }
    return result;
}

Result codeExecute(api::Client& client, const nlohmann::json& params,
                   const DispatchContext& context) {
    const std::string script = requireString(params, "script");
    if (script.size() > code::kMaxScriptBytes) {
        paramError("script-too-large", "script exceeds the 64 KiB limit",
                   nlohmann::json{{"bytes", script.size()},
                                  {"max_bytes", code::kMaxScriptBytes}});
    }

    code::RuntimeLimits limits;
    limits.maxCalls =
        requireUint32(params, "maxCalls", 1, static_cast<std::uint32_t>(code::kHardMaxCalls),
                      static_cast<std::uint32_t>(code::kDefaultMaxCalls));
    limits.timeoutMs =
        requireUint32(params, "timeoutMs", code::kMinTimeoutMs, code::kHardMaxTimeoutMs,
                      code::kDefaultTimeoutMs);
    limits.maxOutputBytes = requireUint32(
        params, "maxOutputBytes", static_cast<std::uint32_t>(code::kMinMaxOutputBytes),
        static_cast<std::uint32_t>(code::kHardMaxOutputBytes),
        static_cast<std::uint32_t>(code::kDefaultMaxOutputBytes));

    auto runtime = code::makeQuickJsRuntime();
    auto host = [&client, &context](const code::HostCall& call) {
        return callFromScript(client, context, call);
    };
    code::ExecutionResult execution =
        runtime->run(sdkCatalog().sdkSource(), script, host, limits);

    nlohmann::json output = execution.toJSON();
    output["limits"] = nlohmann::json{{"max_calls", limits.maxCalls},
                                      {"timeout_ms", limits.timeoutMs},
                                      {"max_output_bytes", limits.maxOutputBytes},
                                      {"max_memory_bytes", limits.maxMemoryBytes}};
    output["api_version"] = sdkCatalog().describe().value("api_version", 0);
    return output;
}

}  // namespace voyabon::service::detail
