// voyabon-service - modern MCP 2026-07-28 over loopback Streamable HTTP.
//
// Scope/approval/audit authority stays in the service: every authenticated MCP
// request opens a local service::Client connection, performs service.hello with
// the Bearer token, and maps tool calls to the service's existing methods. The
// MCP layer never mutates project files directly.
#include "mcp_http.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <fstream>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <system_error>
#include <thread>
#include <vector>

#include "internal.hpp"
#include "mcp_http_internal.hpp"
#include "voyabon/api.hpp"
#include "voyabon/code.hpp"
#include "voyabon/effects.hpp"
#include "voyabon/mcp.hpp"
#include "voyabon/platform.hpp"
#include "voyabon/skills.hpp"
#include "voyabon/util.hpp"

namespace voyabon::service::detail {
namespace {

namespace fs = std::filesystem;
using nlohmann::json;

constexpr std::size_t kMaxHeaderBytes = 16 * 1024;
constexpr int kMcpHeaderMismatch = -32020;
constexpr int kMcpUnauthorized = -33001;
constexpr int kMcpForbidden = -33002;
constexpr int kMcpUnavailable = -33003;

bool isLoopbackHost(const std::string& host) {
    return host == "127.0.0.1" || host == "localhost" || host == "::1";
}

std::string normalizeHost(const std::string& host) {
    return host == "localhost" ? "127.0.0.1" : host;
}

const std::string* findHeader(const std::map<std::string, std::string>& headers,
                              const std::string& lowerName) {
    auto it = headers.find(lowerName);
    return it == headers.end() ? nullptr : &it->second;
}

std::optional<std::string> decodeBase64(const std::string& text) {
    static const std::string alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    int value = 0;
    int bits = -8;
    for (unsigned char c : text) {
        if (c == '=') break;
        const auto position = alphabet.find(static_cast<char>(c));
        if (position == std::string::npos) return std::nullopt;
        value = (value << 6) | static_cast<int>(position);
        bits += 6;
        if (bits >= 0) {
            out.push_back(static_cast<char>((value >> bits) & 0xFF));
            bits -= 8;
        }
    }
    return out;
}

std::optional<std::string> decodeHeaderValue(const std::string& value) {
    constexpr const char* prefix = "=?base64?";
    constexpr const char* suffix = "?=";
    if (value.rfind(prefix, 0) == 0 && value.size() >= std::strlen(prefix) + std::strlen(suffix) &&
        value.substr(value.size() - std::strlen(suffix)) == suffix) {
        const std::string encoded = value.substr(
            std::strlen(prefix), value.size() - std::strlen(prefix) - std::strlen(suffix));
        return decodeBase64(encoded);
    }
    return value;
}

json rpcError(const json& id, int code, const std::string& message,
              const json& data = json::object()) {
    json error{{"code", code}, {"message", message}};
    if (data.is_object() && !data.empty()) error["data"] = data;
    return json{{"jsonrpc", "2.0"}, {"id", id}, {"error", error}};
}

struct HttpResponse {
    int status = 200;
    std::string reason = "OK";
    std::string body;
    std::vector<std::pair<std::string, std::string>> headers;
};

const char* reasonFor(int status) {
    switch (status) {
        case 200:
            return "OK";
        case 202:
            return "Accepted";
        case 400:
            return "Bad Request";
        case 401:
            return "Unauthorized";
        case 403:
            return "Forbidden";
        case 404:
            return "Not Found";
        case 405:
            return "Method Not Allowed";
        case 406:
            return "Not Acceptable";
        case 408:
            return "Request Timeout";
        case 411:
            return "Length Required";
        case 413:
            return "Content Too Large";
        case 415:
            return "Unsupported Media Type";
        case 431:
            return "Request Header Fields Too Large";
        case 500:
            return "Internal Server Error";
        case 503:
            return "Service Unavailable";
        default:
            return "Error";
    }
}

void sendResponse(platform::LocalSocket& socket, const HttpResponse& response) {
    std::ostringstream head;
    head << "HTTP/1.1 " << response.status << " " << response.reason << "\r\n";
    head << "Content-Length: " << response.body.size() << "\r\n";
    head << "Connection: close\r\n";
    head << "Cache-Control: no-store\r\n";
    if (!response.body.empty()) head << "Content-Type: application/json\r\n";
    for (const auto& [name, value] : response.headers) {
        head << name << ": " << value << "\r\n";
    }
    head << "\r\n";
    const std::string text = head.str() + response.body;
    const auto bytes = std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
    (void)socket.sendAll(bytes);
}

HttpResponse jsonResponse(int status, const json& body,
                          std::vector<std::pair<std::string, std::string>> headers = {}) {
    HttpResponse response;
    response.status = status;
    response.reason = reasonFor(status);
    response.body = body.dump();
    response.headers = std::move(headers);
    return response;
}

HttpResponse errorResponse(int status, const json& id, int code, const std::string& message,
                           const json& data = json::object()) {
    std::vector<std::pair<std::string, std::string>> headers;
    if (status == 401) headers.push_back({"WWW-Authenticate", "Bearer realm=\"voyabon\""});
    if (status == 405) headers.push_back({"Allow", "POST"});
    return jsonResponse(status, rpcError(id, code, message, data), std::move(headers));
}

bool isAllowedOrigin(const std::string& origin) {
    if (origin.empty()) return true;
    auto stripPort = [](const std::string& hostPort) {
        if (hostPort.empty()) return hostPort;
        if (hostPort.front() == '[') {
            const auto close = hostPort.find(']');
            return close == std::string::npos ? hostPort : hostPort.substr(0, close + 1);
        }
        const auto colon = hostPort.rfind(':');
        return colon == std::string::npos ? hostPort : hostPort.substr(0, colon);
    };
    constexpr const char* httpPrefix = "http://";
    constexpr const char* httpsPrefix = "https://";
    std::string rest;
    if (origin.rfind(httpPrefix, 0) == 0) {
        rest = origin.substr(std::strlen(httpPrefix));
    } else if (origin.rfind(httpsPrefix, 0) == 0) {
        rest = origin.substr(std::strlen(httpsPrefix));
    } else {
        return false;
    }
    const std::string host = stripPort(rest);
    return host == "127.0.0.1" || host == "localhost" || host == "[::1]";
}

bool isAllowedHost(const std::string& host) {
    if (host.empty()) return true;
    const auto colon = host.rfind(':');
    const std::string name = colon == std::string::npos ? host : host.substr(0, colon);
    return name == "127.0.0.1" || name == "localhost" || name == "[::1]";
}

std::optional<std::string> bearerToken(const std::string& header) {
    constexpr const char* prefix = "Bearer ";
    if (header.size() <= std::strlen(prefix)) return std::nullopt;
    std::string scheme = header.substr(0, std::strlen(prefix));
    std::transform(scheme.begin(), scheme.end(), scheme.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (scheme != "bearer ") return std::nullopt;
    const std::string token = core::trimAscii(header.substr(std::strlen(prefix)));
    if (token.empty()) return std::nullopt;
    return token;
}

std::string expectedMcpName(const json& message) {
    auto paramsIt = message.find("params");
    if (paramsIt == message.end() || !paramsIt->is_object()) return {};
    const std::string method = message.contains("method") && message["method"].is_string()
                                   ? message["method"].get<std::string>()
                                   : std::string{};
    const char* field = nullptr;
    if (method == "tools/call" || method == "prompts/get") {
        field = "name";
    } else if (method == "resources/read") {
        field = "uri";
    }
    if (field == nullptr) return {};
    auto valueIt = paramsIt->find(field);
    if (valueIt == paramsIt->end() || !valueIt->is_string()) return {};
    return valueIt->get<std::string>();
}

bool requiresMcpName(const std::string& method) {
    return method == "tools/call" || method == "resources/read" || method == "prompts/get";
}

std::optional<json> readJsonBody(const std::string& body, json& error, int& errorCode) {
    try {
        auto message = json::parse(body);
        if (!message.is_object()) {
            error = rpcError(nullptr, -32600, "request must be a JSON object");
            errorCode = -32600;
            return std::nullopt;
        }
        return message;
    } catch (const std::exception&) {
        error = rpcError(nullptr, -32700, "parse error");
        errorCode = -32700;
        return std::nullopt;
    }
}

}  // namespace

// --- public parser ----------------------------------------------------------

const std::string* HttpRequest::header(const std::string& lowerName) const {
    return findHeader(headers, lowerName);
}

std::expected<HttpRequest, HttpError> parseHttpRequest(const std::string& raw,
                                                       std::size_t maxBodyBytes) {
    const auto headEnd = raw.find("\r\n\r\n");
    if (headEnd == std::string::npos) {
        return std::unexpected(HttpError{400, "missing header terminator"});
    }
    if (headEnd > kMaxHeaderBytes) {
        return std::unexpected(HttpError{431, "request headers are too large"});
    }

    HttpRequest request;
    std::istringstream headStream(raw.substr(0, headEnd));
    std::string requestLine;
    if (!std::getline(headStream, requestLine)) {
        return std::unexpected(HttpError{400, "missing request line"});
    }
    if (!requestLine.empty() && requestLine.back() == '\r') requestLine.pop_back();
    {
        std::istringstream line(requestLine);
        std::string extra;
        if (!(line >> request.method >> request.path >> request.version) || (line >> extra)) {
            return std::unexpected(HttpError{400, "malformed request line"});
        }
    }
    if (request.method.empty() || request.path.empty() || request.version != "HTTP/1.1") {
        return std::unexpected(HttpError{400, "malformed request line"});
    }
    if (request.path.empty() || request.path.front() != '/') {
        return std::unexpected(HttpError{400, "request path must start with '/'"});
    }

    std::string line;
    bool seenContentLength = false;
    while (std::getline(headStream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        const auto colon = line.find(':');
        if (colon == std::string::npos || colon == 0) {
            return std::unexpected(HttpError{400, "malformed header"});
        }
        std::string name = core::toLowerAscii(core::trimAscii(line.substr(0, colon)));
        const std::string value = core::trimAscii(line.substr(colon + 1));
        if (name.empty() || !std::all_of(name.begin(), name.end(), [](unsigned char c) {
                return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
            })) {
            return std::unexpected(HttpError{400, "malformed header name"});
        }
        if (std::any_of(value.begin(), value.end(),
                        [](unsigned char c) { return c == '\r' || c == '\n' || c == '\0'; })) {
            return std::unexpected(HttpError{400, "malformed header value"});
        }
        if (name == "transfer-encoding") {
            return std::unexpected(HttpError{400, "chunked request bodies are not supported"});
        }
        if (name == "content-length") {
            if (seenContentLength) {
                return std::unexpected(HttpError{400, "duplicate Content-Length"});
            }
            seenContentLength = true;
            if (value.empty() || !std::all_of(value.begin(), value.end(), [](unsigned char c) {
                    return c >= '0' && c <= '9';
                })) {
                return std::unexpected(HttpError{400, "invalid Content-Length"});
            }
            try {
                const auto length = std::stoull(value);
                if (length > maxBodyBytes) {
                    return std::unexpected(HttpError{413, "request body is too large"});
                }
                request.hasContentLength = true;
            } catch (...) {
                return std::unexpected(HttpError{400, "invalid Content-Length"});
            }
        }
        auto existing = request.headers.find(name);
        if (existing != request.headers.end()) {
            existing->second += ", " + value;
        } else {
            request.headers.emplace(std::move(name), value);
        }
    }

    request.body = raw.substr(headEnd + 4);
    if (request.body.size() > maxBodyBytes) {
        return std::unexpected(HttpError{413, "request body is too large"});
    }
    if (const auto* length = request.header("content-length"); length != nullptr) {
        std::size_t expected = 0;
        try {
            expected = static_cast<std::size_t>(std::stoull(*length));
        } catch (...) {
            return std::unexpected(HttpError{400, "invalid Content-Length"});
        }
        if (request.body.size() != expected) {
            return std::unexpected(HttpError{400, "body length does not match Content-Length"});
        }
    } else if (!request.body.empty()) {
        return std::unexpected(HttpError{400, "body without Content-Length"});
    }
    return request;
}

// --- HTTP server ------------------------------------------------------------

struct McpHttpServer::Impl {
    explicit Impl(McpHttpConfig value) : config(std::move(value)) {}

    McpHttpConfig config;
    std::atomic<bool> stopping{false};
    platform::TcpListener listener;
    std::uint16_t boundPort = 0;
    std::string endpoint;
    std::thread acceptThread;
    std::vector<std::thread> workers;
    std::mutex queueMutex;
    std::condition_variable queueCv;
    std::deque<platform::LocalSocket> queue;
    std::size_t activeConnections = 0;

    using Clock = std::chrono::steady_clock;

    static std::int64_t remainingMs(Clock::time_point deadline) {
        return std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now())
            .count();
    }

    std::string serviceEndpoint() const {
        if (!config.socketPath.empty()) return platform::pathToUtf8(config.socketPath);
        return normalizeHost(config.tcpHost) + ":" + std::to_string(config.tcpPort);
    }

    ClientOptions serviceClientOptions(Clock::time_point deadline) const {
        ClientOptions options;
        if (!config.socketPath.empty()) {
            options.socketPath = config.socketPath;
        } else {
            options.host = config.tcpHost;
            options.port = config.tcpPort;
        }
        // The service client uses this cap for both requests and responses.
        // Requests are small; responses (schema/docs) may approach the service
        // response cap, so use the larger limit here.
        options.maxMessageBytes = config.maxResponseBytes;
        const auto remaining = remainingMs(deadline);
        options.connectTimeoutMs = static_cast<std::uint32_t>(
            std::clamp<std::int64_t>(std::min<std::int64_t>(remaining, 2000), 1, 2000));
        constexpr std::int64_t kMaxTimeout =
            static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max());
        options.requestTimeoutMs = static_cast<std::uint32_t>(std::clamp<std::int64_t>(
            std::min<std::int64_t>(remaining, kMaxTimeout), 1, kMaxTimeout));
        return options;
    }

    void requestStop() {
        stopping.store(true, std::memory_order_release);
        queueCv.notify_all();
    }

    std::expected<void, ServiceError> bindLoopback() {
        const std::string host = normalizeHost(config.host);
        if (!isLoopbackHost(host)) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "non-loopback-bind",
                "the MCP HTTP endpoint only binds loopback addresses; got: " + config.host,
                json{{"host", config.host}}));
        }
        auto created = platform::TcpListener::listen(host, config.port);
        if (!created.has_value()) {
            return std::unexpected(makeError(kRpcInternalError, "socket-bind-failed",
                                             created.error().message,
                                             json{{"host", host}, {"port", config.port}}));
        }
        listener = std::move(*created);
        boundPort = listener.port();
        const bool ipv6 = host == "::1";
        endpoint = std::string("http://") + (ipv6 ? "[::1]" : host) + ":" +
                   std::to_string(boundPort) + "/mcp";
        return {};
    }

    bool readRequest(platform::LocalSocket& socket, std::string& raw, Clock::time_point deadline,
                     HttpError& error) {
        std::string buffer;
        while (true) {
            const auto headEnd = buffer.find("\r\n\r\n");
            if (headEnd != std::string::npos) {
                std::optional<std::size_t> contentLength;
                {
                    const std::string head = buffer.substr(0, headEnd);
                    std::istringstream lines(head);
                    std::string line;
                    while (std::getline(lines, line)) {
                        if (!line.empty() && line.back() == '\r') line.pop_back();
                        const auto colon = line.find(':');
                        if (colon == std::string::npos) continue;
                        if (core::toLowerAscii(core::trimAscii(line.substr(0, colon))) !=
                            "content-length") {
                            continue;
                        }
                        try {
                            contentLength = static_cast<std::size_t>(
                                std::stoull(core::trimAscii(line.substr(colon + 1))));
                        } catch (...) {
                            error = HttpError{400, "invalid Content-Length"};
                            return false;
                        }
                    }
                }
                if (contentLength.has_value() && *contentLength > config.maxBodyBytes) {
                    error = HttpError{413, "request body is too large"};
                    return false;
                }
                const std::size_t required =
                    headEnd + 4 + (contentLength.has_value() ? *contentLength : 0);
                if (buffer.size() >= required) {
                    raw = buffer.substr(0, required);
                    return true;
                }
            }
            if (headEnd == std::string::npos && buffer.size() > kMaxHeaderBytes) {
                error = HttpError{431, "request headers are too large"};
                return false;
            }
            if (buffer.size() > kMaxHeaderBytes + config.maxBodyBytes) {
                error = HttpError{413, "request is too large"};
                return false;
            }
            if (Clock::now() >= deadline) {
                error = HttpError{408, "request timeout"};
                return false;
            }
            auto ready = socket.waitReadable(200);
            if (!ready.has_value()) {
                error = HttpError{500, "socket poll failed"};
                return false;
            }
            if (!*ready) {
                if (stopping.load(std::memory_order_acquire)) {
                    error = HttpError{503, "server stopping"};
                    return false;
                }
                continue;
            }
            std::array<std::uint8_t, 4096> chunk{};
            auto received = socket.receive(chunk);
            if (!received.has_value()) {
                error = HttpError{500, "socket read failed"};
                return false;
            }
            if (*received == 0) {
                error = HttpError{0, "client closed"};
                return false;
            }
            buffer.append(reinterpret_cast<const char*>(chunk.data()), *received);
        }
    }

    std::unique_ptr<service::Client> authenticate(const HttpRequest& request,
                                                  Clock::time_point deadline,
                                                  std::string& errorCode, std::string& errorMessage,
                                                  int& status) {
        const auto* authorization = request.header("authorization");
        if (authorization == nullptr) return nullptr;
        const auto token = bearerToken(*authorization);
        if (!token.has_value()) {
            errorCode = "invalid-authorization";
            errorMessage = "Authorization must be 'Bearer <token>'";
            status = 401;
            return nullptr;
        }
        if (remainingMs(deadline) <= 0) {
            errorCode = "request-timeout";
            errorMessage = "request deadline exceeded";
            status = 408;
            return nullptr;
        }
        auto client = std::make_unique<service::Client>(serviceClientOptions(deadline));
        client->setRequestDeadline(deadline);
        auto connected = client->connect();
        if (!connected.has_value()) {
            if (remainingMs(deadline) <= 0) {
                errorCode = "request-timeout";
                errorMessage = "request deadline exceeded";
                status = 408;
            } else {
                errorCode = "service-unavailable";
                errorMessage = "cannot connect to voyabon-service";
                status = 503;
            }
            return nullptr;
        }
        auto hello = client->hello(*token, "voyabon-mcp-http", config.serverVersion);
        if (!hello.has_value()) {
            errorCode = hello.error().serviceCode;
            errorMessage = hello.error().message;
            if (hello.error().serviceCode == "request-timeout") {
                errorCode = "request-timeout";
                errorMessage = "request deadline exceeded";
                status = 408;
            } else {
                status = hello.error().code == kRpcUnauthorized ? 401 : 503;
            }
            return nullptr;
        }
        return client;
    }

    void handleClient(platform::LocalSocket socket) {
        (void)socket.setSendTimeout(5000);
        const auto deadline =
            Clock::now() + std::chrono::milliseconds(config.requestTimeoutMs == 0
                                                         ? kDefaultMcpHttpRequestTimeoutMs
                                                         : config.requestTimeoutMs);

        std::string raw;
        HttpError readError;
        if (!readRequest(socket, raw, deadline, readError)) {
            if (readError.status == 0) return;
            sendResponse(socket,
                         errorResponse(readError.status, nullptr, -32700, readError.message));
            return;
        }
        auto parsed = parseHttpRequest(raw, config.maxBodyBytes);
        if (!parsed.has_value()) {
            sendResponse(socket, errorResponse(parsed.error().status, nullptr, -32700,
                                               parsed.error().message));
            return;
        }
        const HttpRequest& request = *parsed;

        if (request.method != "POST") {
            sendResponse(socket, errorResponse(405, nullptr, -32600,
                                               "only POST is supported on the MCP endpoint"));
            return;
        }
        if (request.path != "/mcp") {
            sendResponse(socket, errorResponse(404, nullptr, -32601, "unknown MCP endpoint"));
            return;
        }
        if (const auto* origin = request.header("origin");
            origin != nullptr && !isAllowedOrigin(*origin)) {
            sendResponse(socket, errorResponse(403, nullptr, -32600, "Origin is not allowed"));
            return;
        }
        if (const auto* host = request.header("host"); host != nullptr && !isAllowedHost(*host)) {
            sendResponse(socket, errorResponse(403, nullptr, -32600, "Host is not allowed"));
            return;
        }
        if (const auto* accept = request.header("accept");
            accept != nullptr && accept->find("application/json") == std::string::npos &&
            accept->find("*/*") == std::string::npos) {
            sendResponse(socket, errorResponse(406, nullptr, -32600,
                                               "Accept must include application/json"));
            return;
        }
        if (const auto* contentType = request.header("content-type");
            contentType == nullptr || contentType->find("application/json") == std::string::npos) {
            sendResponse(socket, errorResponse(415, nullptr, -32600,
                                               "Content-Type must be application/json"));
            return;
        }
        if (!request.hasContentLength) {
            sendResponse(socket, errorResponse(411, nullptr, -32600, "Content-Length is required"));
            return;
        }

        json bodyError;
        int bodyErrorCode = 0;
        auto message = readJsonBody(request.body, bodyError, bodyErrorCode);
        if (!message.has_value()) {
            sendResponse(socket, errorResponse(400, nullptr, bodyErrorCode,
                                               bodyError["error"]["message"].get<std::string>()));
            return;
        }

        const bool notification = !message->contains("id");
        if (notification) {
            auto notificationMethod = message->find("method");
            if (notificationMethod == message->end() || !notificationMethod->is_string()) {
                sendResponse(socket, errorResponse(400, nullptr, -32600,
                                                   "notification requires a string 'method'"));
                return;
            }
            sendResponse(socket, HttpResponse{202, "Accepted", "", {}});
            return;
        }
        auto methodIt = message->find("method");
        if (methodIt == message->end() || !methodIt->is_string() ||
            methodIt->get<std::string>().empty()) {
            sendResponse(socket, errorResponse(400, message->value("id", json(nullptr)), -32600,
                                               "'method' is required"));
            return;
        }
        const std::string method = methodIt->get<std::string>();
        if (method == "initialize") {
            sendResponse(socket, errorResponse(400, message->value("id", json(nullptr)), -32600,
                                               "legacy initialize is not supported over HTTP; "
                                               "use the legacy stdio server"));
            return;
        }

        // Required modern headers and _meta agreement.
        const auto* protocolHeader = request.header("mcp-protocol-version");
        const auto* methodHeader = request.header("mcp-method");
        const auto* nameHeader = request.header("mcp-name");
        auto paramsIt = message->find("params");
        if (paramsIt == message->end() || !paramsIt->is_object()) {
            sendResponse(socket, errorResponse(400, message->value("id", json(nullptr)), -32602,
                                               "modern requests require an object 'params'"));
            return;
        }
        auto metaIt = paramsIt->find("_meta");
        if (metaIt == paramsIt->end() || !metaIt->is_object()) {
            sendResponse(socket, errorResponse(400, message->value("id", json(nullptr)), -32602,
                                               "modern requests require params._meta"));
            return;
        }
        const auto& meta = *metaIt;
        auto versionIt = meta.find("io.modelcontextprotocol/protocolVersion");
        if (versionIt == meta.end() || !versionIt->is_string()) {
            sendResponse(socket, errorResponse(400, message->value("id", json(nullptr)), -32602,
                                               "_meta requires protocolVersion"));
            return;
        }
        auto capabilitiesIt = meta.find("io.modelcontextprotocol/clientCapabilities");
        if (capabilitiesIt == meta.end() || !capabilitiesIt->is_object()) {
            sendResponse(socket, errorResponse(400, message->value("id", json(nullptr)), -32602,
                                               "_meta requires clientCapabilities"));
            return;
        }
        const std::string protocolVersion = versionIt->get<std::string>();
        if (protocolHeader == nullptr || *protocolHeader != protocolVersion) {
            sendResponse(socket,
                         errorResponse(400, message->value("id", json(nullptr)), kMcpHeaderMismatch,
                                       "MCP-Protocol-Version header does not match _meta"));
            return;
        }
        if (protocolVersion != mcp::kModernProtocolVersion) {
            sendResponse(socket, errorResponse(
                                     400, message->value("id", json(nullptr)), -32022,
                                     "Unsupported protocol version",
                                     json{{"supported", json::array({mcp::kModernProtocolVersion})},
                                          {"requested", protocolVersion}}));
            return;
        }
        if (methodHeader == nullptr || *methodHeader != method) {
            sendResponse(socket,
                         errorResponse(400, message->value("id", json(nullptr)), kMcpHeaderMismatch,
                                       "Mcp-Method header does not match the body"));
            return;
        }
        if (requiresMcpName(method)) {
            const std::string expected = expectedMcpName(*message);
            const auto decoded =
                nameHeader == nullptr ? std::nullopt : decodeHeaderValue(*nameHeader);
            if (!decoded.has_value() || *decoded != expected) {
                sendResponse(socket, errorResponse(400, message->value("id", json(nullptr)),
                                                   kMcpHeaderMismatch,
                                                   "Mcp-Name header does not match the body"));
                return;
            }
        }

        // Authentication. server/discover may run unauthenticated; every other
        // method requires a valid service token. A present-but-invalid token is
        // always rejected, even for discover.
        const bool hasAuthorization = request.header("authorization") != nullptr;
        std::string authCode;
        std::string authMessage;
        int authStatus = 401;
        auto client = authenticate(request, deadline, authCode, authMessage, authStatus);
        if (client == nullptr && hasAuthorization) {
            const int status = authStatus == 503 ? 503 : (authStatus == 408 ? 408 : 401);
            const int errorCode = status == 408   ? -32603
                                  : status == 503 ? kMcpUnavailable
                                                  : kMcpUnauthorized;
            sendResponse(socket,
                         errorResponse(status, message->value("id", json(nullptr)), errorCode,
                                       authMessage, json{{"service_code", authCode}}));
            return;
        }
        if (client == nullptr && method != "server/discover") {
            if (authCode.empty()) {
                authCode = "missing-token";
                authMessage = "Authorization: Bearer <token> is required";
            }
            sendResponse(socket,
                         errorResponse(401, message->value("id", json(nullptr)), kMcpUnauthorized,
                                       authMessage, json{{"service_code", authCode}}));
            return;
        }
        if (remainingMs(deadline) <= 0) {
            sendResponse(socket, errorResponse(408, message->value("id", json(nullptr)), -32603,
                                               "request deadline exceeded",
                                               json{{"service_code", "request-timeout"}}));
            return;
        }

        std::vector<Scope> scopes;
        if (client != nullptr) scopes = client->scopes();

        mcp::McpConfig mcpConfig;
        mcpConfig.allowWrite = true;
        mcpConfig.auditLogPath = "";  // the service audit log is authoritative
        mcpConfig.serverName = config.serverName;
        mcpConfig.serverVersion = config.serverVersion;
        mcpConfig.instructions =
            "Voyabon card project. Read voyabon://manifest, voyabon://docs/architecture, and "
            "voyabon://schema/card before authoring. Tools require read/write/simulate scopes; "
            "queued writes return approval_required and are not applied until an admin approves.";
        mcpConfig.modernToolFilter = [scopes](const mcp::ToolMetadata& metadata) {
            const mcp::ToolAccess access = metadata.permission == mcp::ToolPermission::Write
                                               ? mcp::ToolAccess::Write
                                               : metadata.access;
            switch (access) {
                case mcp::ToolAccess::Read:
                    return hasScope(scopes, Scope::Read);
                case mcp::ToolAccess::Write:
                    return hasScope(scopes, Scope::Write);
                case mcp::ToolAccess::Simulate:
                    return hasScope(scopes, Scope::Simulate);
            }
            return false;
        };
        mcpConfig.modernCallFilter = [](const mcp::ToolMetadata&) { return true; };
        mcpConfig.modernMetadataTransform = [](mcp::ToolMetadata& metadata) {
            // The HTTP server is bound to one project; projectPath is
            // redundant on the modern surface (legacy stdio keeps it).
            if (!metadata.inputSchema.is_object()) return;
            if (auto properties = metadata.inputSchema.find("properties");
                properties != metadata.inputSchema.end() && properties->is_object()) {
                properties->erase("projectPath");
            }
            if (auto required = metadata.inputSchema.find("required");
                required != metadata.inputSchema.end() && required->is_array()) {
                nlohmann::json filtered = nlohmann::json::array();
                for (const auto& value : *required) {
                    if (value != "projectPath") filtered.push_back(value);
                }
                *required = std::move(filtered);
            }
        };

        BridgeContext bridge;
        bridge.client = client.get();
        bridge.projectPath = config.projectPath;
        bridge.docsRoot = config.docsRoot;
        bridge.examplesRoot = config.examplesRoot;
        bridge.scopes = scopes;
        bridge.serverVersion = config.serverVersion;
        bridge.hasService = client != nullptr;
        bridge.hasDocs = !config.docsRoot.empty();
        bridge.hasExamples = !config.examplesRoot.empty();

        mcp::McpServer server(mcpConfig);
        static const std::vector<mcp::ToolMetadata> catalog = [] {
            mcp::McpServer source(mcp::McpConfig{});
            mcp::registerDefaultTools(source);
            return source.toolCatalog();
        }();
        for (const auto& metadata : catalog) {
            const std::string toolName = metadata.name;
            server.addTool(metadata, [clientPtr = client.get(), project = config.projectPath,
                                      docsRoot = config.docsRoot, scopes = scopes,
                                      toolName](const json& args) {
                if (clientPtr == nullptr) {
                    throw mcp::ToolExecutionError("service is unavailable", "service-unavailable");
                }
                return callTool(*clientPtr, project, docsRoot, scopes, toolName, args);
            });
        }
        // Code mode (P5.6) is service-only: the standalone stdio server has no
        // token scopes or approval queue, so it does not expose execute.
        for (const auto& metadata : codeModeToolCatalog()) {
            const std::string toolName = metadata.name;
            server.addTool(metadata, [clientPtr = client.get(), toolName](const json& args) {
                if (clientPtr == nullptr) {
                    throw mcp::ToolExecutionError("service is unavailable", "service-unavailable");
                }
                if (toolName == "search") {
                    json params = json::object();
                    if (args.contains("query")) {
                        if (!args.at("query").is_string()) {
                            throw mcp::ToolExecutionError("'query' must be a string",
                                                          "invalid-params",
                                                          json{{"field", "query"}});
                        }
                        params["query"] = args.at("query");
                    }
                    if (args.contains("kinds")) params["kinds"] = args.at("kinds");
                    if (args.contains("limit")) params["limit"] = args.at("limit");
                    json result = callService(*clientPtr, "code.search", params);
                    result["valid"] = true;
                    result["tool"] = toolName;
                    return result;
                }
                if (!args.contains("script") || !args.at("script").is_string() ||
                    args.at("script").get<std::string>().empty()) {
                    throw mcp::ToolExecutionError("'script' is required (non-empty string)",
                                                  "invalid-params", json{{"field", "script"}});
                }
                json params{{"script", args.at("script")}};
                if (args.contains("maxCalls")) params["maxCalls"] = args.at("maxCalls");
                if (args.contains("timeoutMs")) params["timeoutMs"] = args.at("timeoutMs");
                if (args.contains("maxOutputBytes")) {
                    params["maxOutputBytes"] = args.at("maxOutputBytes");
                }
                json result = callService(*clientPtr, "code.execute", params);
                if (!result.value("ok", false)) {
                    const json error = result.value("error", json::object());
                    throw mcp::ToolExecutionError(
                        error.value("message", std::string("code-mode script failed")),
                        error.value("code", std::string("script-error")), result);
                }
                result["valid"] = true;
                result["tool"] = toolName;
                return result;
            });
        }
        registerTeachingSurface(server, bridge);

        auto response = server.handleMessage(*message);
        if (Clock::now() >= deadline) {
            sendResponse(socket, errorResponse(408, message->value("id", json(nullptr)), -32603,
                                               "request deadline exceeded",
                                               json{{"service_code", "request-timeout"}}));
            return;
        }
        if (!response.has_value()) {
            sendResponse(socket, HttpResponse{202, "Accepted", "", {{"Allow", "POST"}}});
            return;
        }
        if (response->contains("error")) {
            const int code = response->at("error").value("code", -32603);
            int status = 200;
            if (code == kMcpHeaderMismatch || code == -32021 || code == -32022 || code == -32600 ||
                code == -32602) {
                status = 400;
            } else if (code == -32601) {
                status = 404;
            } else if (code == kMcpForbidden) {
                status = 403;
            } else if (code == -32603) {
                status = 500;
            }
            sendResponse(socket, jsonResponse(status, *response));
            return;
        }
        const std::string dump = response->dump();
        if (dump.size() > config.maxResponseBytes) {
            sendResponse(socket, errorResponse(500, message->value("id", json(nullptr)), -32603,
                                               "response exceeds the maximum size"));
            return;
        }
        sendResponse(socket, jsonResponse(200, *response));
    }

    void workerLoop() {
        while (true) {
            platform::LocalSocket socket;
            {
                std::unique_lock lock(queueMutex);
                queueCv.wait(lock, [this] {
                    return stopping.load(std::memory_order_acquire) || !queue.empty();
                });
                if (stopping.load(std::memory_order_acquire)) break;
                socket = std::move(queue.front());
                queue.pop_front();
            }
            try {
                handleClient(std::move(socket));
            } catch (...) {
            }
            std::lock_guard lock(queueMutex);
            if (activeConnections > 0) --activeConnections;
        }
    }

    void acceptLoop() {
        while (!stopping.load(std::memory_order_acquire)) {
            if (!listener.valid()) break;
            auto ready = listener.waitReadable(200);
            if (!ready.has_value()) break;
            if (!*ready) continue;
            auto accepted = listener.accept();
            if (!accepted.has_value()) {
                if (stopping.load(std::memory_order_acquire)) break;
                continue;
            }
            {
                std::lock_guard lock(queueMutex);
                if (stopping.load(std::memory_order_acquire)) {
                    accepted->close();
                    continue;
                }
                if (activeConnections >= config.maxConnections) {
                    accepted->close();
                    continue;
                }
                ++activeConnections;
                queue.push_back(std::move(*accepted));
            }
            queueCv.notify_one();
        }
    }

    void stopWorkers() {
        {
            std::lock_guard lock(queueMutex);
            while (!queue.empty()) {
                queue.front().close();
                queue.pop_front();
                if (activeConnections > 0) --activeConnections;
            }
        }
        queueCv.notify_all();
        for (auto& worker : workers) {
            if (worker.joinable()) worker.join();
        }
        workers.clear();
    }
};

McpHttpServer::McpHttpServer(McpHttpConfig config)
    : impl_(std::make_unique<Impl>(std::move(config))) {}

McpHttpServer::~McpHttpServer() {
    stop();
}

std::expected<void, ServiceError> McpHttpServer::start() {
    if (impl_->listener.valid()) return {};
    impl_->stopping.store(false);
    auto bound = impl_->bindLoopback();
    if (!bound.has_value()) return bound;
    const std::size_t maxWorkers = std::max<std::size_t>(1, impl_->config.workers);
    const std::size_t workerCount =
        std::min(maxWorkers, std::max<std::size_t>(1, impl_->config.maxConnections));
    try {
        impl_->workers.reserve(workerCount);
        for (std::size_t i = 0; i < workerCount; ++i) {
            impl_->workers.emplace_back([impl = impl_.get()] { impl->workerLoop(); });
        }
        impl_->acceptThread = std::thread([impl = impl_.get()] { impl->acceptLoop(); });
    } catch (const std::system_error& error) {
        impl_->requestStop();
        impl_->stopWorkers();
        if (impl_->acceptThread.joinable()) impl_->acceptThread.join();
        impl_->listener.close();
        return std::unexpected(
            makeError(kRpcInternalError, "thread-start-failed",
                      std::string("cannot start the MCP HTTP thread: ") + error.what()));
    }
    return {};
}

void McpHttpServer::stop() {
    if (!impl_) return;
    impl_->requestStop();
    if (impl_->acceptThread.joinable()) impl_->acceptThread.join();
    impl_->listener.close();
    impl_->stopWorkers();
}

bool McpHttpServer::running() const {
    return impl_ && impl_->listener.valid() && !impl_->stopping.load(std::memory_order_acquire);
}

std::uint16_t McpHttpServer::port() const {
    return impl_ ? impl_->boundPort : 0;
}

std::string McpHttpServer::endpoint() const {
    return impl_ ? impl_->endpoint : std::string{};
}

}  // namespace voyabon::service::detail
