// voyabon-service - append-only deterministic audit log.
#include "voyabon/service.hpp"

#include <algorithm>
#include <fstream>
#include <mutex>
#include <system_error>

#include "internal.hpp"
#include "voyabon/platform.hpp"

namespace voyabon::service {
namespace {

namespace fs = std::filesystem;

ServiceError platformError(const platform::PlatformError& error, const fs::path& path,
                           const char* serviceCode, const char* message) {
    nlohmann::json context{{"file", platform::pathToUtf8(path)}};
    if (error.nativeError != 0) context["native_error"] = error.nativeError;
    return detail::makeError(kRpcInternalError, serviceCode,
                             error.message.empty() ? message : error.message,
                             std::move(context));
}

std::expected<std::uint64_t, ServiceError> lastSequence(const fs::path& path) {
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error) {
        return std::unexpected(detail::makeError(
            kRpcInternalError, "audit-unreadable", "cannot stat the audit log",
            nlohmann::json{{"file", path.string()}, {"error", error.message()}}));
    }
    if (size == 0) return 1;

    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return std::unexpected(detail::makeError(
            kRpcInternalError, "audit-unreadable", "cannot open the audit log",
            nlohmann::json{{"file", path.string()}}));
    }
    const std::uint64_t tailSize = std::min<std::uint64_t>(size, 64ull * 1024ull);
    in.seekg(static_cast<std::streamoff>(size - tailSize));
    std::string tail(static_cast<std::size_t>(tailSize), '\0');
    in.read(tail.data(), static_cast<std::streamsize>(tail.size()));
    tail.resize(static_cast<std::size_t>(in.gcount()));

    while (!tail.empty() && (tail.back() == '\n' || tail.back() == '\r')) tail.pop_back();
    const auto newline = tail.rfind('\n');
    const std::string lastLine = newline == std::string::npos ? tail : tail.substr(newline + 1);
    if (lastLine.empty()) return 1;

    nlohmann::json record;
    try {
        record = nlohmann::json::parse(lastLine);
    } catch (const std::exception&) {
        return std::unexpected(detail::makeError(
            kRpcInternalError, "audit-corrupt", "the last audit line is not valid JSON",
            nlohmann::json{{"file", path.string()}}));
    }
    if (!record.is_object() || !record.contains("seq") ||
        !record.at("seq").is_number_unsigned()) {
        return std::unexpected(detail::makeError(
            kRpcInternalError, "audit-corrupt", "the last audit line has no sequence",
            nlohmann::json{{"file", path.string()}}));
    }
    return record.at("seq").get<std::uint64_t>() + 1;
}

}  // namespace

struct AuditLog::Stream {
    explicit Stream(platform::FileAppender appender) : appender(std::move(appender)) {}
    platform::FileAppender appender;
    std::mutex mutex;
};

nlohmann::json AuditRecord::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["seq"] = seq;
    json["client"] = client;
    json["client_version"] = clientVersion;
    json["token_id"] = tokenId;
    json["token_name"] = tokenName;
    if (!tokenRole.empty()) json["token_role"] = tokenRole;
    json["method"] = method;
    json["required_scopes"] = scopeNames(requiredScopes);
    json["decision"] = decision;
    json["outcome"] = outcome;
    json["error"] = errorCode;
    json["params_hash"] = paramsHash;
    json["approval_id"] = approvalId;
    if (!change.empty()) json["change"] = change;
    if (!document.empty()) json["document"] = document;
    if (!asset.empty()) json["asset"] = asset;
    if (!etag.empty()) json["etag"] = etag;
    if (!handoffId.empty()) json["handoff_id"] = handoffId;
    return json;
}

std::expected<std::unique_ptr<AuditLog>, ServiceError>
AuditLog::open(const fs::path& path) {
    std::error_code error;
    const fs::path parent = path.parent_path();
    if (!parent.empty()) {
        auto directory = detail::ensurePrivateDirectory(parent);
        if (!directory.has_value()) {
            return std::unexpected(detail::makeError(
                kRpcInternalError, "audit-open-failed",
                "cannot create audit directory: " + parent.string(),
                nlohmann::json{{"file", path.string()}}));
        }
    }
    if (fs::exists(path, error) && !error) {
        const auto sequence = lastSequence(path);
        if (!sequence.has_value()) return std::unexpected(sequence.error());
        // The sequence is applied after the stream is opened below so a missing
        // or unwritable file fails before any state is committed.
    }

    auto appender = platform::FileAppender::open(path, false);
    if (!appender.has_value()) {
        return std::unexpected(platformError(appender.error(), path, "audit-open-failed",
                                            "cannot open the audit log"));
    }
    if (appender->size() > 0) {
        const auto last = appender->lastByte();
        if (!last.has_value()) {
            return std::unexpected(platformError(last.error(), path, "audit-read-failed",
                                                "cannot read the audit log"));
        }
        if (!last->has_value() || **last != '\n') {
            constexpr std::uint8_t newline = '\n';
            auto appended = appender->append(std::span<const std::uint8_t>(&newline, 1));
            if (!appended.has_value()) {
                return std::unexpected(platformError(appended.error(), path,
                                                    "audit-write-failed",
                                                    "cannot append to the audit log"));
            }
            (void)appender->flush();
        }
    }

    auto log = std::unique_ptr<AuditLog>(new AuditLog());
    log->path_ = path;
    log->stream_ = std::make_unique<Stream>(std::move(*appender));
    const auto sequence = lastSequence(path);
    if (!sequence.has_value()) return std::unexpected(sequence.error());
    log->nextSeq_ = *sequence;
    return log;
}

std::expected<std::uint64_t, ServiceError> AuditLog::append(AuditRecord record) {
    std::lock_guard lock(stream_->mutex);
    const std::uint64_t sequence = nextSeq_;
    record.seq = sequence;
    const std::string line = record.toJSON().dump() + "\n";
    const auto bytes = std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(line.data()), line.size());
    auto written = stream_->appender.append(bytes);
    if (!written.has_value()) {
        return std::unexpected(platformError(written.error(), path_, "audit-write-failed",
                                            "cannot append to the audit log"));
    }
    nextSeq_ = sequence + 1;
    auto flushed = stream_->appender.flush();
    if (!flushed.has_value()) {
        return std::unexpected(platformError(flushed.error(), path_, "audit-write-failed",
                                            "cannot flush the audit log"));
    }
    return sequence;
}

std::uint64_t AuditLog::nextSeq() {
    std::lock_guard lock(stream_->mutex);
    return nextSeq_;
}

AuditLog::~AuditLog() = default;

}  // namespace voyabon::service
