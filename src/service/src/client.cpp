// voyabon-service - synchronous local JSON-RPC client.
#include "voyabon/service.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <limits>
#include <system_error>

#include "internal.hpp"
#include "voyabon/platform.hpp"

namespace voyabon::service {
namespace {

std::string normalizeHost(const std::string& host) {
    return host == "localhost" ? "127.0.0.1" : host;
}

}  // namespace

struct Client::Impl {
    explicit Impl(ClientOptions value) : options(std::move(value)) {}

    ClientOptions options;
    platform::LocalSocket socket;
    std::uint64_t nextId = 1;
    std::string buffer;
    std::vector<Scope> scopes;
    std::string project;
    std::string tokenId;
    bool authenticated = false;
    using Clock = std::chrono::steady_clock;
    Clock::time_point absoluteDeadline{};

    ~Impl() { closeSocket(); }

    void closeSocket() {
        socket.close();
        buffer.clear();
        scopes.clear();
        project.clear();
        tokenId.clear();
        authenticated = false;
        absoluteDeadline = {};
    }

    Clock::time_point effectiveDeadline() const {
        Clock::time_point deadline = absoluteDeadline;
        if (options.requestTimeoutMs > 0) {
            const auto relative =
                Clock::now() + std::chrono::milliseconds(options.requestTimeoutMs);
            if (deadline == Clock::time_point{} || relative < deadline) deadline = relative;
        }
        return deadline;
    }

    ServiceError timeoutError() const {
        return detail::makeError(
            kRpcInternalError, "request-timeout", "timed out waiting for the service response",
            nlohmann::json{{"timeout_ms", options.requestTimeoutMs}});
    }

    std::expected<void, ServiceError> connectSocket() {
        if (socket.valid()) return {};
        const bool unixSocket = !options.socketPath.empty();
        std::expected<platform::LocalSocket, platform::PlatformError> connected;
        std::string endpoint;
        if (unixSocket) {
            endpoint = platform::pathToUtf8(options.socketPath);
            connected = platform::LocalSocket::connect(
                options.socketPath, static_cast<int>(options.connectTimeoutMs));
        } else {
            const std::string host = normalizeHost(options.host);
            if ((host != "127.0.0.1" && host != "::1") || options.port == 0) {
                return std::unexpected(detail::makeError(
                    kRpcInvalidParams, "invalid-endpoint",
                    "TCP endpoint must be a loopback host and a non-zero port"));
            }
            endpoint = host + ":" + std::to_string(options.port);
            connected = platform::LocalSocket::connectTcp(
                host, options.port, static_cast<int>(options.connectTimeoutMs));
        }
        if (!connected.has_value()) {
            const platform::PlatformError& error = connected.error();
            std::string serviceCode = "connect-failed";
            if (error.code == "connect-timeout") serviceCode = "connect-timeout";
            if (error.code == "path-too-long") serviceCode = "socket-path-too-long";
            if (error.code == "invalid-argument") serviceCode = "invalid-endpoint";
            return std::unexpected(detail::makeError(
                kRpcInternalError, serviceCode, error.message,
                nlohmann::json{{"endpoint", endpoint}, {"error", error.message}}));
        }
        socket = std::move(*connected);
        return {};
    }

    std::expected<std::string, ServiceError> readLine(Clock::time_point deadline) {
        while (true) {
            const auto newline = buffer.find('\n');
            if (newline != std::string::npos) {
                std::string line = buffer.substr(0, newline);
                buffer.erase(0, newline + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                return line;
            }
            if (buffer.size() > options.maxMessageBytes) {
                return std::unexpected(detail::makeError(
                    kRpcInternalError, "message-too-large",
                    "service response exceeds the maximum message size"));
            }
            if (deadline != Clock::time_point{}) {
                const auto now = Clock::now();
                if (now >= deadline) return std::unexpected(timeoutError());
                const auto remaining =
                    std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
                const int budget = static_cast<int>(
                    std::clamp<std::int64_t>(remaining, 1, std::numeric_limits<int>::max()));
                auto ready = socket.waitReadable(budget);
                if (!ready.has_value()) {
                    return std::unexpected(detail::makeError(
                        kRpcInternalError, "read-failed", "cannot read from the service",
                        nlohmann::json{{"error", ready.error().message}}));
                }
                if (!*ready) continue;
            }
            std::array<std::uint8_t, 4096> chunk{};
            auto received = socket.receive(chunk);
            if (!received.has_value()) {
                if (deadline != Clock::time_point{} && Clock::now() >= deadline) {
                    return std::unexpected(timeoutError());
                }
                return std::unexpected(detail::makeError(
                    kRpcInternalError, "read-failed", "cannot read from the service",
                    nlohmann::json{{"error", received.error().message}}));
            }
            if (*received == 0) {
                return std::unexpected(detail::makeError(
                    kRpcInternalError, "connection-closed", "service closed the connection"));
            }
            buffer.append(reinterpret_cast<const char*>(chunk.data()), *received);
        }
    }

    std::expected<nlohmann::json, ServiceError>
    request(const std::string& method, const nlohmann::json& params) {
        if (!socket.valid()) {
            return std::unexpected(detail::makeError(kRpcInternalError, "not-connected",
                                                     "client is not connected"));
        }
        const std::uint64_t id = nextId++;
        const nlohmann::json request{{"jsonrpc", "2.0"},
                                     {"id", id},
                                     {"method", method},
                                     {"params", params}};
        const std::string line = request.dump() + "\n";
        if (line.size() > options.maxMessageBytes) {
            return std::unexpected(detail::makeError(kRpcInvalidParams, "message-too-large",
                                                     "request exceeds the maximum message size"));
        }
        const auto deadline = effectiveDeadline();
        if (deadline != Clock::time_point{} && Clock::now() >= deadline) {
            return std::unexpected(timeoutError());
        }
        if (deadline != Clock::time_point{}) {
            const auto remaining =
                std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now())
                    .count();
            if (remaining <= 0) return std::unexpected(timeoutError());
            const int sendBudget = static_cast<int>(
                std::clamp<std::int64_t>(remaining, 1, std::numeric_limits<int>::max()));
            (void)socket.setSendTimeout(sendBudget);
        }
        const auto bytes = std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(line.data()), line.size());
        auto sent = socket.sendAll(bytes);
        if (!sent.has_value()) {
            if (deadline != Clock::time_point{} && Clock::now() >= deadline) {
                closeSocket();
                return std::unexpected(timeoutError());
            }
            return std::unexpected(detail::makeError(
                kRpcInternalError, "write-failed", "cannot write to the service",
                nlohmann::json{{"error", sent.error().message}}));
        }
        auto responseLine = readLine(deadline);
        if (!responseLine.has_value()) {
            if (responseLine.error().serviceCode == "request-timeout") closeSocket();
            return std::unexpected(responseLine.error());
        }

        nlohmann::json response;
        try {
            response = nlohmann::json::parse(*responseLine);
        } catch (const std::exception&) {
            return std::unexpected(detail::makeError(
                kRpcInternalError, "invalid-response", "service returned malformed JSON"));
        }
        return detail::interpretServiceResponse(response, nlohmann::json(id));
    }
};

namespace detail {

std::expected<nlohmann::json, ServiceError>
interpretServiceResponse(const nlohmann::json& response, const nlohmann::json& requestId) {
    if (!response.is_object()) {
        return std::unexpected(makeError(kRpcInternalError, "invalid-response",
                                         "service returned a non-object response"));
    }
    if (response.contains("id") && !response.at("id").is_null() &&
        response.at("id") != requestId) {
        return std::unexpected(makeError(kRpcInternalError, "invalid-response",
                                         "service returned a mismatched request id"));
    }
    if (response.contains("error")) {
        const auto& error = response.at("error");
        ServiceError serviceError;
        if (error.is_object()) {
            const auto stringField = [&](const char* field, std::string fallback) {
                const auto it = error.find(field);
                if (it != error.end() && it->is_string()) {
                    std::string value = it->get<std::string>();
                    if (!value.empty()) return value;
                }
                return std::move(fallback);
            };
            const auto codeIt = error.find("code");
            if (codeIt != error.end()) {
                if (codeIt->is_number_unsigned()) {
                    const auto value = codeIt->get<std::uint64_t>();
                    if (value <= static_cast<std::uint64_t>(std::numeric_limits<int>::max())) {
                        serviceError.code = static_cast<int>(value);
                    }
                } else if (codeIt->is_number_integer()) {
                    const auto value = codeIt->get<std::int64_t>();
                    if (value >= std::numeric_limits<int>::min() &&
                        value <= std::numeric_limits<int>::max()) {
                        serviceError.code = static_cast<int>(value);
                    }
                }
            }
            serviceError.message = stringField("message", "service error");
            const auto dataIt = error.find("data");
            serviceError.data = dataIt != error.end() ? *dataIt : nlohmann::json::object();
            if (serviceError.data.is_object()) {
                const auto serviceCodeIt = serviceError.data.find("service_code");
                if (serviceCodeIt != serviceError.data.end() && serviceCodeIt->is_string() &&
                    !serviceCodeIt->get<std::string>().empty()) {
                    serviceError.serviceCode = serviceCodeIt->get<std::string>();
                } else {
                    serviceError.serviceCode = "service-error";
                }
            } else {
                serviceError.serviceCode = "service-error";
            }
        } else {
            serviceError.serviceCode = "service-error";
            serviceError.message = "service returned a malformed error";
        }
        return std::unexpected(std::move(serviceError));
    }
    if (!response.contains("result")) {
        return std::unexpected(makeError(kRpcInternalError, "invalid-response",
                                         "service response has no result"));
    }
    return response.at("result");
}

}  // namespace detail

Client::Client(ClientOptions options) : impl_(std::make_unique<Impl>(std::move(options))) {}

Client::~Client() = default;

Client::Client(Client&&) noexcept = default;
Client& Client::operator=(Client&&) noexcept = default;

std::expected<void, ServiceError> Client::connect() {
    auto connected = impl_->connectSocket();
    if (!connected.has_value()) return connected;
    impl_->authenticated = false;
    return {};
}

std::expected<nlohmann::json, ServiceError>
Client::hello(const std::string& token, const std::string& clientName,
              const std::string& clientVersion) {
    impl_->authenticated = false;
    auto result = impl_->request(
        "service.hello",
        nlohmann::json{{"token", token},
                       {"client", nlohmann::json{{"name", clientName},
                                                 {"version", clientVersion}}}});
    if (!result.has_value()) return result;
    if (!result->is_object()) {
        return std::unexpected(detail::makeError(kRpcInternalError, "invalid-response",
                                                 "service.hello returned a non-object"));
    }
    impl_->scopes.clear();
    const auto scopesIt = result->find("scopes");
    if (scopesIt != result->end() && scopesIt->is_array()) {
        for (const auto& entry : *scopesIt) {
            if (!entry.is_string()) continue;
            if (const auto scope = scopeFromString(entry.get<std::string>());
                scope.has_value()) {
                impl_->scopes.push_back(*scope);
            }
        }
    }
    const auto stringField = [&](const char* field) {
        const auto it = result->find(field);
        return it != result->end() && it->is_string() ? it->get<std::string>()
                                                      : std::string{};
    };
    impl_->project = stringField("project");
    impl_->tokenId = stringField("client_id");
    impl_->authenticated = true;
    return result;
}

std::expected<nlohmann::json, ServiceError>
Client::call(const std::string& method, const nlohmann::json& params) {
    if (!impl_->authenticated) {
        return std::unexpected(detail::makeError(kRpcUnauthorized, "not-authenticated",
                                                 "call service.hello before other methods"));
    }
    return impl_->request(method, params);
}

std::expected<nlohmann::json, ServiceError> Client::status() { return call("service.status"); }

std::expected<void, ServiceError> Client::shutdown() {
    auto result = call("service.shutdown");
    if (!result.has_value()) return std::unexpected(result.error());
    close();
    return {};
}

std::expected<nlohmann::json, ServiceError>
Client::approvalList(const nlohmann::json& params) {
    return call("approval.list", params);
}

std::expected<nlohmann::json, ServiceError> Client::approvalGet(const std::string& id) {
    return call("approval.get", nlohmann::json{{"id", id}});
}

std::expected<nlohmann::json, ServiceError> Client::approvalApprove(const std::string& id) {
    return call("approval.approve", nlohmann::json{{"id", id}});
}

std::expected<nlohmann::json, ServiceError>
Client::approvalReject(const std::string& id, const std::string& reason) {
    nlohmann::json params{{"id", id}};
    if (!reason.empty()) params["reason"] = reason;
    return call("approval.reject", params);
}

void Client::setRequestDeadline(std::chrono::steady_clock::time_point deadline) {
    impl_->absoluteDeadline = deadline;
}

void Client::close() { impl_->closeSocket(); }

bool Client::connected() const { return impl_->socket.valid(); }

const std::vector<Scope>& Client::scopes() const { return impl_->scopes; }

const std::string& Client::project() const { return impl_->project; }

const std::string& Client::tokenId() const { return impl_->tokenId; }

}  // namespace voyabon::service
