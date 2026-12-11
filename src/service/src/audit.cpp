// voyabon-service - append-only deterministic audit log.
#include "voyabon/service.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <mutex>
#include <system_error>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "internal.hpp"

namespace voyabon::service {
namespace {

namespace fs = std::filesystem;

std::expected<void, ServiceError> writeAll(int fd, const std::string& text) {
    std::size_t written = 0;
    while (written < text.size()) {
        const ssize_t result = ::write(fd, text.data() + written, text.size() - written);
        if (result < 0) {
            if (errno == EINTR) continue;
            return std::unexpected(detail::makeError(
                kRpcInternalError, "audit-write-failed",
                "cannot append to the audit log",
                nlohmann::json{{"error", std::strerror(errno)}}));
        }
        written += static_cast<std::size_t>(result);
    }
    return {};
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
    explicit Stream(int descriptor) : fd(descriptor) {}
    ~Stream() {
        if (fd >= 0) ::close(fd);
    }
    int fd = -1;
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

    const int fd = ::open(path.c_str(), O_APPEND | O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    if (fd < 0) {
        return std::unexpected(detail::makeError(
            kRpcInternalError, "audit-open-failed", "cannot open the audit log",
            nlohmann::json{{"file", path.string()}, {"error", std::strerror(errno)}}));
    }
    (void)::fchmod(fd, 0600);
    const off_t size = ::lseek(fd, 0, SEEK_END);
    if (size > 0) {
        char last = '\0';
        if (::pread(fd, &last, 1, size - 1) == 1 && last != '\n') {
            (void)writeAll(fd, "\n");
        }
    }

    auto log = std::unique_ptr<AuditLog>(new AuditLog());
    log->path_ = path;
    log->stream_ = std::make_unique<Stream>(fd);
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
    auto written = writeAll(stream_->fd, line);
    if (!written.has_value()) return std::unexpected(written.error());
    nextSeq_ = sequence + 1;
    if (::fsync(stream_->fd) != 0) {
        return std::unexpected(detail::makeError(
            kRpcInternalError, "audit-write-failed", "cannot flush the audit log",
            nlohmann::json{{"file", path_.string()}, {"error", std::strerror(errno)}}));
    }
    return sequence;
}

std::uint64_t AuditLog::nextSeq() {
    std::lock_guard lock(stream_->mutex);
    return nextSeq_;
}

AuditLog::~AuditLog() = default;

}  // namespace voyabon::service
