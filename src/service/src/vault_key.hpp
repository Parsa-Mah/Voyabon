// voyabon-service - in-memory service-held vault key (post-v1.0 Phase 6).
//
// The service process owns the unlocked project KEK so agents only receive
// scoped API access. The key is move-only, held under a mutex, and zeroized on
// lock() or destruction. It can also be locked automatically after a
// configurable idle period. It is never serialized or returned to a client.
#pragma once

#include <chrono>
#include <expected>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/service.hpp"
#include "voyabon/vault.hpp"

namespace voyabon::service::detail {

class VaultKeyHolder {
public:
    using Clock = std::chrono::steady_clock;

    /// Configure the inactivity window. Zero disables the automatic lock.
    void setIdleTimeout(std::chrono::milliseconds timeout);

    /// Read and authenticate a key envelope, verify its project id, and hold the
    /// unwrapped project key. Replaces any previously held key.
    std::expected<void, ServiceError> unlock(const std::filesystem::path& envelopePath,
                                             std::string_view passphrase,
                                             const std::string& expectedProjectId);

    /// Unlock using a one-time recovery code and consume the envelope's recovery
    /// wrap in the same operation. A write failure leaves the vault locked.
    std::expected<void, ServiceError> unlockWithRecovery(
        const std::filesystem::path& envelopePath, std::string_view recoveryCode,
        const std::string& expectedProjectId);

    /// Unlock using Shamir recovery shares (any threshold of the set) and consume
    /// the envelope's recovery wrap in the same operation.
    std::expected<void, ServiceError> unlockWithRecoveryShares(
        const std::filesystem::path& envelopePath, std::span<const std::string> shares,
        const std::string& expectedProjectId);

    /// Mint a fresh recovery wrap for the held envelope and return the one-time
    /// code. Requires an unlocked vault; replaces any previous recovery code.
    std::expected<std::string, ServiceError> mintRecovery(
        const std::string& expectedProjectId);

    /// Mint a fresh Shamir recovery share set (3 shares, threshold 2) for the
    /// held envelope. Requires an unlocked vault; replaces any previous wrap.
    std::expected<std::vector<std::string>, ServiceError> mintRecoveryShares(
        const std::string& expectedProjectId);

    /// Adopt an already-unlocked key after a successful project-KEK rotation.
    void adopt(vault::ProjectKey key, std::string projectId,
               std::filesystem::path envelopePath);

    /// Zeroize the held key and forget its identity.
    void lock();

    /// Zeroize the held key when the configured idle window has elapsed.
    /// Returns true only when this call performed the lock.
    bool lockIfIdle();

    /// True when an unlocked key has exceeded the idle window. Does not lock.
    bool idleExpired() const;

    /// Key identity and hardening state only; never includes key material or a
    /// passphrase.
    nlohmann::json status() const;

    /// Run `fn` under the key lock. `fn` must return std::expected<T, ServiceError>.
    /// A locked vault produces a stable `vault-locked` error without calling `fn`.
    template <typename Fn>
    decltype(auto) withKey(Fn&& fn) {
        std::lock_guard<std::mutex> guard(mutex_);
        using Outcome = std::invoke_result_t<Fn, const vault::ProjectKey&>;
        if (!key_.valid()) return Outcome(std::unexpected(lockedError()));
        if (idleExpiredLocked(Clock::now())) {
            lockLocked("idle");
            return Outcome(std::unexpected(lockedError()));
        }
        lastActivity_ = Clock::now();
        return std::invoke(std::forward<Fn>(fn), key_);
    }

private:
    static ServiceError lockedError() {
        return ServiceError{kRpcApiError, "vault-locked",
                            "the project vault key is not unlocked",
                            nlohmann::json{{"hint", "vault.unlock"}}};
    }

    bool idleExpiredLocked(Clock::time_point now) const;
    void lockLocked(std::string reason);

    mutable std::mutex mutex_;
    vault::ProjectKey key_;
    std::string projectId_;
    std::filesystem::path envelopePath_;
    std::chrono::milliseconds idleTimeout_{0};
    std::optional<Clock::time_point> lastActivity_;
    std::string lastLockReason_;
};

}  // namespace voyabon::service::detail
