// voyabon-service - vault envelope create/unlock/recovery/rotation/lock handlers.
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "project_seal.hpp"
#include "voyabon/platform.hpp"
#include "voyabon/util.hpp"
#include "voyabon/vault.hpp"
#include "vault_store.hpp"
#include "vault_store_internal.hpp"

namespace voyabon::service::detail {

namespace fs = std::filesystem;

std::expected<nlohmann::json, ServiceError> vaultCreate(api::Client&, const nlohmann::json& params,
                                                        const DispatchContext& context) {
    const std::string passphrase = requireString(params, "passphrase");
    if (passphrase.empty() || passphrase.size() > kMaxPassphraseBytes) {
        return std::unexpected(makeError(kRpcInvalidParams, "invalid-passphrase",
                                         "passphrase must be 1..1024 characters",
                                         nlohmann::json{{"maximum", kMaxPassphraseBytes}}));
    }
    const bool force = optionalBool(params, "force", false);
    const bool withRecovery = optionalBool(params, "recovery", true);
    const std::string recoveryMode = optionalString(params, "recoveryMode").value_or("code");
    if (recoveryMode != "code" && recoveryMode != "shares") {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-recovery-mode", "recoveryMode must be 'code' or 'shares'",
            nlohmann::json{{"field", "recoveryMode"}, {"value", recoveryMode}}));
    }
    if (!withRecovery && recoveryMode != "code") {
        return std::unexpected(makeError(kRpcInvalidParams, "invalid-recovery-mode",
                                         "recoveryMode requires recovery=true",
                                         nlohmann::json{{"field", "recoveryMode"}}));
    }
    if (rotationJournalPending(context.projectPath)) {
        return std::unexpected(makeError(
            kRpcApiError, "project-rotation-pending",
            "a project-key rotation is pending; unlock with the rotation passphrase to finish it",
            nlohmann::json{{"hint", "vault.unlock"}}));
    }
    auto existingState = readSealedProjectState(context.projectPath);
    if (!existingState.has_value()) return std::unexpected(existingState.error());
    if (existingState->sealed) {
        return std::unexpected(
            makeError(kRpcApiError, "project-sealed",
                      "the project is sealed; unseal it before creating a new key envelope",
                      nlohmann::json{{"hint", "project.unseal"}}));
    }
    const fs::path target = envelopePathFor(params, context, /*forWrite=*/true);
    std::error_code error;
    if (fs::exists(target, error) && !force) {
        return std::unexpected(makeError(
            kRpcApiError, "vault-already-initialized",
            "a key envelope already exists; pass force=true to replace it and shred all objects",
            nlohmann::json{{"path", target.generic_string()}}));
    }

    auto ensuredId = ensureProjectVaultId(context.projectPath, target);
    if (!ensuredId.has_value()) return std::unexpected(ensuredId.error());
    const std::string projectId = *ensuredId;
    std::string recoveryCode;
    std::vector<std::string> recoveryShares;
    vault::KeyEnvelope envelope;
    if (withRecovery && recoveryMode == "shares") {
        auto created = vault::createKeyEnvelope(projectId, passphrase);
        if (!created.has_value()) return std::unexpected(fromVaultError(created.error()));
        envelope = std::move(*created);
        auto project = vault::unlockProjectKey(envelope, passphrase);
        if (!project.has_value()) return std::unexpected(fromVaultError(project.error()));
        auto material = vault::createRecoveryShares(projectId, *project);
        if (!material.has_value()) return std::unexpected(fromVaultError(material.error()));
        envelope.recovery = std::move(material->wrap);
        recoveryShares = std::move(material->shares);
    } else if (withRecovery) {
        auto created = vault::createKeyEnvelopeWithRecovery(projectId, passphrase);
        if (!created.has_value()) return std::unexpected(fromVaultError(created.error()));
        envelope = std::move(created->envelope);
        recoveryCode = std::move(created->recoveryCode);
    } else {
        auto created = vault::createKeyEnvelope(projectId, passphrase);
        if (!created.has_value()) return std::unexpected(fromVaultError(created.error()));
        envelope = std::move(*created);
    }
    auto written = vault::writeKeyEnvelopeFile(target, envelope);
    if (!written.has_value()) return std::unexpected(fromVaultError(written.error()));
    auto unlocked = context.vaultKey->unlock(target, passphrase, projectId);
    if (!unlocked.has_value()) return std::unexpected(unlocked.error());

    // A forced re-key makes every prior sealed object unrecoverable. Remove the
    // ciphertext too so the old objects do not linger on disk.
    bool shredded = false;
    if (force) {
        std::lock_guard<std::mutex> guard(objectMutationMutex());
        std::error_code cleanup;
        fs::remove_all(objectsDirectory(context.projectPath), cleanup);
        cleanup.clear();
        fs::remove_all(historyDirectory(context.projectPath), cleanup);
        shredded = !cleanup;
    }

    nlohmann::json status = context.vaultKey->status();
    status["created"] = true;
    status["envelope_path"] = target.generic_string();
    status["recovery"] = withRecovery;
    status["recovery_mode"] = withRecovery ? recoveryMode : "none";
    if (withRecovery && recoveryMode == "shares") {
        status["recovery_shares"] = recoveryShares;
        status["recovery_threshold"] = vault::kRecoveryShareThreshold;
    } else if (withRecovery) {
        status["recovery_code"] = recoveryCode;
    }
    if (force) status["objects_shredded"] = shredded;
    return status;
}

std::expected<nlohmann::json, ServiceError> vaultUnlock(api::Client&, const nlohmann::json& params,
                                                        const DispatchContext& context) {
    const std::string passphrase = requireString(params, "passphrase");
    const fs::path target = envelopePathFor(params, context, /*forWrite=*/false);
    auto state = readSealedProjectState(context.projectPath);
    if (!state.has_value()) return std::unexpected(state.error());
    std::unique_lock<std::shared_mutex> guard(sealedProjectMutex(), std::defer_lock);
    if (state->sealed) guard.lock();

    auto ensuredId = ensureProjectVaultId(context.projectPath, target);
    if (!ensuredId.has_value()) return std::unexpected(ensuredId.error());
    const std::string projectId = *ensuredId;
    auto unlocked = context.vaultKey->unlock(target, passphrase, projectId);
    if (!unlocked.has_value()) return std::unexpected(unlocked.error());
    auto recovered = recoverProjectKeyRotation(context, passphrase, target, projectId);
    if (!recovered.has_value()) {
        context.vaultKey->lock();
        return std::unexpected(recovered.error());
    }
    if (state->sealed) {
        auto materialized = context.vaultKey->withKey(
            [&](const vault::ProjectKey& key) -> std::expected<void, ServiceError> {
                return ensureSealedProjectWorktree(context.projectPath, key);
            });
        if (!materialized.has_value()) {
            context.vaultKey->lock();
            return std::unexpected(materialized.error());
        }
    }
    nlohmann::json status = context.vaultKey->status();
    status["project_sealed"] = state->sealed;
    if (state->sealed) status["worktree_present"] = true;
    if (recovered->has_value()) {
        status["rotation_recovered"] = (*recovered)->action;
        status["rotation_files"] = (*recovered)->files;
    }
    return status;
}

std::expected<nlohmann::json, ServiceError> vaultRecover(api::Client&, const nlohmann::json& params,
                                                         const DispatchContext& context) {
    const bool hasCode = params.contains("recoveryCode") && !params.at("recoveryCode").is_null();
    const bool hasShares =
        params.contains("recoveryShares") && !params.at("recoveryShares").is_null();
    if (hasCode == hasShares) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-recovery-params",
            "provide exactly one of 'recoveryCode' or 'recoveryShares'",
            nlohmann::json{{"fields", nlohmann::json::array({"recoveryCode", "recoveryShares"})}}));
    }
    std::string recoveryCode;
    std::vector<std::string> recoveryShares;
    if (hasCode) {
        recoveryCode = requireString(params, "recoveryCode");
        if (recoveryCode.empty() || recoveryCode.size() > kMaxPassphraseBytes) {
            return std::unexpected(makeError(kRpcInvalidParams, "invalid-recovery-code",
                                             "recoveryCode must be 1..1024 characters",
                                             nlohmann::json{{"maximum", kMaxPassphraseBytes}}));
        }
    } else {
        const auto& array = params.at("recoveryShares");
        if (!array.is_array() || array.empty() || array.size() > vault::kMaxRecoveryShares) {
            return std::unexpected(
                makeError(kRpcInvalidParams, "invalid-recovery-shares",
                          "recoveryShares must be a non-empty array within the share cap",
                          nlohmann::json{{"maximum", vault::kMaxRecoveryShares}}));
        }
        for (const auto& entry : array) {
            if (!entry.is_string()) {
                return std::unexpected(makeError(kRpcInvalidParams, "invalid-recovery-shares",
                                                 "every recovery share must be a string"));
            }
            std::string share = entry.get<std::string>();
            if (share.empty() || share.size() > kMaxPassphraseBytes) {
                return std::unexpected(makeError(kRpcInvalidParams, "invalid-recovery-share",
                                                 "every recovery share must be 1..1024 characters",
                                                 nlohmann::json{{"maximum", kMaxPassphraseBytes}}));
            }
            recoveryShares.push_back(std::move(share));
        }
    }
    if (rotationJournalPending(context.projectPath)) {
        return std::unexpected(makeError(
            kRpcApiError, "project-rotation-pending",
            "a project-key rotation is pending; unlock with the rotation passphrase to finish it",
            nlohmann::json{{"hint", "vault.unlock"}}));
    }
    // Recovery consumes the envelope's recovery wrap, so the envelope is a
    // write target even though the caller only supplies recovery material.
    const fs::path target = envelopePathFor(params, context, /*forWrite=*/true);
    auto state = readSealedProjectState(context.projectPath);
    if (!state.has_value()) return std::unexpected(state.error());
    std::unique_lock<std::shared_mutex> guard(sealedProjectMutex(), std::defer_lock);
    if (state->sealed) guard.lock();

    auto ensuredId = ensureProjectVaultId(context.projectPath, target);
    if (!ensuredId.has_value()) return std::unexpected(ensuredId.error());
    std::expected<void, ServiceError> unlocked =
        hasCode ? context.vaultKey->unlockWithRecovery(target, recoveryCode, *ensuredId)
                : context.vaultKey->unlockWithRecoveryShares(target, recoveryShares, *ensuredId);
    if (!unlocked.has_value()) return std::unexpected(unlocked.error());
    if (state->sealed) {
        auto materialized = context.vaultKey->withKey(
            [&](const vault::ProjectKey& key) -> std::expected<void, ServiceError> {
                return ensureSealedProjectWorktree(context.projectPath, key);
            });
        if (!materialized.has_value()) {
            context.vaultKey->lock();
            return std::unexpected(materialized.error());
        }
    }
    nlohmann::json status = context.vaultKey->status();
    status["recovered"] = true;
    status["recovery_consumed"] = true;
    status["recovery_mode"] = hasShares ? "shares" : "code";
    status["envelope_path"] = target.generic_string();
    status["project_sealed"] = state->sealed;
    if (state->sealed) status["worktree_present"] = true;
    return status;
}

std::expected<nlohmann::json, ServiceError> vaultRecovery(api::Client&, const nlohmann::json&,
                                                          const DispatchContext& context) {
    auto ensuredId = ensureProjectVaultId(context.projectPath);
    if (!ensuredId.has_value()) return std::unexpected(ensuredId.error());
    auto code = context.vaultKey->mintRecovery(*ensuredId);
    if (!code.has_value()) return std::unexpected(code.error());
    nlohmann::json status = context.vaultKey->status();
    status["recovery_created"] = true;
    status["recovery_mode"] = "code";
    status["recovery_code"] = *code;
    return status;
}

std::expected<nlohmann::json, ServiceError> vaultRecoveryShamir(api::Client&, const nlohmann::json&,
                                                                const DispatchContext& context) {
    auto ensuredId = ensureProjectVaultId(context.projectPath);
    if (!ensuredId.has_value()) return std::unexpected(ensuredId.error());
    auto shares = context.vaultKey->mintRecoveryShares(*ensuredId);
    if (!shares.has_value()) return std::unexpected(shares.error());
    nlohmann::json status = context.vaultKey->status();
    status["recovery_created"] = true;
    status["recovery_mode"] = "shares";
    status["recovery_shares"] = *shares;
    status["recovery_threshold"] = vault::kRecoveryShareThreshold;
    return status;
}

std::expected<nlohmann::json, ServiceError> vaultRotate(api::Client&, const nlohmann::json& params,
                                                        const DispatchContext& context) {
    const std::string passphrase = requireString(params, "passphrase");
    if (passphrase.empty() || passphrase.size() > kMaxPassphraseBytes) {
        return std::unexpected(makeError(kRpcInvalidParams, "invalid-passphrase",
                                         "passphrase must be 1..1024 characters",
                                         nlohmann::json{{"maximum", kMaxPassphraseBytes}}));
    }
    const fs::path target = envelopePathFor(params, context, /*forWrite=*/true);
    auto ensuredId = ensureProjectVaultId(context.projectPath, target);
    if (!ensuredId.has_value()) return std::unexpected(ensuredId.error());
    const std::string projectId = *ensuredId;
    if (rotationJournalPending(context.projectPath)) {
        return std::unexpected(makeError(
            kRpcApiError, "project-rotation-pending",
            "a project-key rotation is pending; unlock with the rotation passphrase to finish it",
            nlohmann::json{{"hint", "vault.unlock"}}));
    }

    // Keep an existing recovery wrap valid across a passphrase rotation: it
    // wraps the same project KEK, and replacing the envelope must not silently
    // drop the only recovery path.
    std::optional<vault::KeyEnvelope> previous;
    if (auto existing = vault::readKeyEnvelopeFile(target);
        existing.has_value() && existing->projectId == projectId) {
        previous = std::move(*existing);
    }

    // Rewrap the held project key under a fresh master key. The project KEK is
    // unchanged, so existing sealed objects stay readable; only the envelope
    // changes. Re-unlocking afterwards verifies the new envelope.
    auto rotated = context.vaultKey->withKey(
        [&](const vault::ProjectKey& key) -> std::expected<void, ServiceError> {
            auto envelope = vault::rewrapKeyEnvelope(projectId, passphrase, key);
            if (!envelope.has_value()) return std::unexpected(fromVaultError(envelope.error()));
            if (previous.has_value() && previous->recovery.has_value()) {
                envelope->recovery = previous->recovery;
            }
            auto written = vault::writeKeyEnvelopeFile(target, *envelope);
            if (!written.has_value()) return std::unexpected(fromVaultError(written.error()));
            return {};
        });
    if (!rotated.has_value()) return std::unexpected(rotated.error());

    auto unlocked = context.vaultKey->unlock(target, passphrase, projectId);
    if (!unlocked.has_value()) return std::unexpected(unlocked.error());
    nlohmann::json status = context.vaultKey->status();
    status["rotated"] = true;
    status["envelope_path"] = target.generic_string();
    return status;
}

std::expected<nlohmann::json, ServiceError> vaultLock(api::Client&, const nlohmann::json&,
                                                      const DispatchContext& context) {
    auto state = readSealedProjectState(context.projectPath);
    if (!state.has_value()) return std::unexpected(state.error());
    std::unique_lock<std::shared_mutex> guard(sealedProjectMutex(), std::defer_lock);
    if (state->sealed) guard.lock();

    context.vaultKey->lock();
    nlohmann::json status = context.vaultKey->status();
    status["locked"] = true;
    if (state->sealed) {
        auto removed = removeSealedProjectWorktree(context.projectPath);
        status["worktree_removed"] = removed.has_value();
        if (!removed.has_value()) {
            return std::unexpected(makeError(
                kRpcApiError, "worktree-remove-failed",
                "the vault is locked but the sealed-project working tree could not be removed",
                removed.error().data));
        }
    }
    return status;
}

std::expected<nlohmann::json, ServiceError> vaultStatus(api::Client&, const nlohmann::json&,
                                                        const DispatchContext& context) {
    nlohmann::json status = context.vaultKey->status();
    status["rotation_pending"] = rotationJournalPending(context.projectPath);
    auto state = readSealedProjectState(context.projectPath);
    if (!state.has_value()) {
        // Status must stay readable so a malformed manifest can be diagnosed;
        // every operation that needs the sealed store still fails closed.
        status["project_sealed"] = nullptr;
        status["sealed_project_error"] = state.error().serviceCode;
        return status;
    }
    status["project_sealed"] = state->sealed;
    if (state->sealed) {
        std::error_code error;
        status["worktree_present"] =
            fs::is_directory(sealedProjectWorktreePath(context.projectPath), error) && !error;
        status["sealed_objects"] = state->objects.size();
    }
    return status;
}

}  // namespace voyabon::service::detail
