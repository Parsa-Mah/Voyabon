// voyabon-service - synchronous local JSON-RPC client.
#include "voyabon/service.hpp"

#include <cerrno>
#include <cstring>
#include <system_error>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "internal.hpp"

namespace voyabon::service {
namespace {

bool sendAll(int fd, const std::string& data) {
    std::size_t sent = 0;
    while (sent < data.size()) {
        const ssize_t result =
            ::send(fd, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
        if (result < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        sent += static_cast<std::size_t>(result);
    }
    return true;
}

std::string normalizeHost(const std::string& host) {
    return host == "localhost" ? "127.0.0.1" : host;
}

}  // namespace

struct Client::Impl {
    explicit Impl(ClientOptions value) : options(std::move(value)) {}

    ClientOptions options;
    int fd = -1;
    std::uint64_t nextId = 1;
    std::string buffer;
    std::vector<Scope> scopes;
    std::string project;
    std::string tokenId;
    bool authenticated = false;

    ~Impl() { closeSocket(); }

    void closeSocket() {
        if (fd >= 0) {
            ::shutdown(fd, SHUT_RDWR);
            ::close(fd);
            fd = -1;
        }
        buffer.clear();
        scopes.clear();
        project.clear();
        tokenId.clear();
        authenticated = false;
    }

    std::expected<void, ServiceError> connectSocket() {
        if (fd >= 0) return {};
        const bool unixSocket = !options.socketPath.empty();
        if (unixSocket) {
            if (options.socketPath.string().size() >= sizeof(sockaddr_un::sun_path)) {
                return std::unexpected(detail::makeError(
                    kRpcInvalidParams, "socket-path-too-long",
                    "Unix socket path is too long: " + options.socketPath.string()));
            }
        } else {
            const std::string host = normalizeHost(options.host);
            if ((host != "127.0.0.1" && host != "::1") || options.port == 0) {
                return std::unexpected(detail::makeError(
                    kRpcInvalidParams, "invalid-endpoint",
                    "TCP endpoint must be a loopback host and a non-zero port"));
            }
        }

        const int socketFd = ::socket(unixSocket ? AF_UNIX : (normalizeHost(options.host) == "::1"
                                                                  ? AF_INET6
                                                                  : AF_INET),
                                      SOCK_STREAM, 0);
        if (socketFd < 0) {
            return std::unexpected(detail::makeError(
                kRpcInternalError, "connect-failed", "cannot create client socket",
                nlohmann::json{{"error", std::strerror(errno)}}));
        }
        const int flags = ::fcntl(socketFd, F_GETFL, 0);
        if (flags >= 0) (void)::fcntl(socketFd, F_SETFL, flags | O_NONBLOCK);

        int result = -1;
        if (unixSocket) {
            sockaddr_un address{};
            address.sun_family = AF_UNIX;
            const std::string path = options.socketPath.string();
            std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
            result = ::connect(socketFd, reinterpret_cast<sockaddr*>(&address), sizeof(address));
        } else {
            const std::string host = normalizeHost(options.host);
            if (host == "::1") {
                sockaddr_in6 address{};
                address.sin6_family = AF_INET6;
                address.sin6_port = htons(options.port);
                (void)::inet_pton(AF_INET6, "::1", &address.sin6_addr);
                result =
                    ::connect(socketFd, reinterpret_cast<sockaddr*>(&address), sizeof(address));
            } else {
                sockaddr_in address{};
                address.sin_family = AF_INET;
                address.sin_port = htons(options.port);
                (void)::inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
                result =
                    ::connect(socketFd, reinterpret_cast<sockaddr*>(&address), sizeof(address));
            }
        }

        if (result != 0 && errno != EINPROGRESS) {
            const std::string message = std::strerror(errno);
            ::close(socketFd);
            return std::unexpected(detail::makeError(
                kRpcInternalError, "connect-failed", "cannot connect to the service: " + message,
                nlohmann::json{{"endpoint", unixSocket ? options.socketPath.string()
                                                       : options.host + ":" +
                                                             std::to_string(options.port)},
                               {"error", message}}));
        }
        if (result != 0) {
            pollfd descriptor{socketFd, POLLOUT, 0};
            const int ready = ::poll(&descriptor, 1, static_cast<int>(options.connectTimeoutMs));
            if (ready <= 0) {
                ::close(socketFd);
                return std::unexpected(detail::makeError(
                    kRpcInternalError, "connect-timeout", "connecting to the service timed out",
                    nlohmann::json{{"timeout_ms", options.connectTimeoutMs}}));
            }
            int socketError = 0;
            socklen_t length = sizeof(socketError);
            (void)::getsockopt(socketFd, SOL_SOCKET, SO_ERROR, &socketError, &length);
            if (socketError != 0) {
                const std::string message = std::strerror(socketError);
                ::close(socketFd);
                return std::unexpected(detail::makeError(
                    kRpcInternalError, "connect-failed",
                    "cannot connect to the service: " + message,
                    nlohmann::json{{"error", message}}));
            }
        }
        if (flags >= 0) (void)::fcntl(socketFd, F_SETFL, flags);
        fd = socketFd;
        return {};
    }

    std::expected<std::string, ServiceError> readLine() {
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
            char chunk[4096];
            const ssize_t received = ::recv(fd, chunk, sizeof(chunk), 0);
            if (received == 0) {
                return std::unexpected(detail::makeError(
                    kRpcInternalError, "connection-closed", "service closed the connection"));
            }
            if (received < 0) {
                if (errno == EINTR) continue;
                return std::unexpected(detail::makeError(
                    kRpcInternalError, "read-failed", "cannot read from the service",
                    nlohmann::json{{"error", std::strerror(errno)}}));
            }
            buffer.append(chunk, static_cast<std::size_t>(received));
        }
    }

    std::expected<nlohmann::json, ServiceError>
    request(const std::string& method, const nlohmann::json& params) {
        if (fd < 0) {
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
        if (!sendAll(fd, line)) {
            return std::unexpected(detail::makeError(
                kRpcInternalError, "write-failed", "cannot write to the service",
                nlohmann::json{{"error", std::strerror(errno)}}));
        }
        auto responseLine = readLine();
        if (!responseLine.has_value()) return std::unexpected(responseLine.error());

        nlohmann::json response;
        try {
            response = nlohmann::json::parse(*responseLine);
        } catch (const std::exception&) {
            return std::unexpected(detail::makeError(
                kRpcInternalError, "invalid-response", "service returned malformed JSON"));
        }
        if (!response.is_object()) {
            return std::unexpected(detail::makeError(
                kRpcInternalError, "invalid-response", "service returned a non-object response"));
        }
        if (response.contains("id") && !response.at("id").is_null() &&
            response.at("id") != id) {
            return std::unexpected(detail::makeError(
                kRpcInternalError, "invalid-response", "service returned a mismatched request id"));
        }
        if (response.contains("error")) {
            const auto& error = response.at("error");
            ServiceError serviceError;
            if (error.is_object()) {
                serviceError.code = error.value("code", kRpcInternalError);
                serviceError.message = error.value("message", "service error");
                serviceError.data = error.value("data", nlohmann::json::object());
                serviceError.serviceCode =
                    serviceError.data.is_object()
                        ? serviceError.data.value("service_code", "service-error")
                        : "service-error";
            } else {
                serviceError.message = "service returned a malformed error";
            }
            return std::unexpected(std::move(serviceError));
        }
        if (!response.contains("result")) {
            return std::unexpected(detail::makeError(
                kRpcInternalError, "invalid-response", "service response has no result"));
        }
        return response.at("result");
    }
};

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
    impl_->project = result->value("project", "");
    impl_->tokenId = result->value("client_id", "");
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

void Client::close() { impl_->closeSocket(); }

bool Client::connected() const { return impl_->fd >= 0; }

const std::vector<Scope>& Client::scopes() const { return impl_->scopes; }

const std::string& Client::project() const { return impl_->project; }

const std::string& Client::tokenId() const { return impl_->tokenId; }

}  // namespace voyabon::service
