// voyabon-service - modern MCP 2026-07-28 over loopback Streamable HTTP (P5.3).
//
// The HTTP layer is intentionally small and local: POST /mcp only, one request
// per connection, JSON responses, strict header/body caps, Origin validation,
// and Bearer tokens mapped to the service's existing scopes/approvals/audit.
// It is not an internet-facing MCP server and does not implement OAuth.
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <memory>
#include <string>

#include "voyabon/service.hpp"

namespace voyabon::service::detail {

struct HttpError {
    int status = 400;
    std::string message;
};

struct HttpRequest {
    std::string method;
    std::string path;
    std::string version;
    std::map<std::string, std::string> headers;  // lower-case names
    std::string body;
    bool hasContentLength = false;

    const std::string* header(const std::string& lowerName) const;
};

/// Parses a complete HTTP/1.1 request (headers + body). Header names are
/// lower-cased. Rejects chunked bodies, duplicate Content-Length, oversized
/// bodies, and malformed request lines/headers. This is a pure function so the
/// deterministic fuzz gate can exercise it without sockets.
std::expected<HttpRequest, HttpError> parseHttpRequest(const std::string& raw,
                                                       std::size_t maxBodyBytes);

struct McpHttpConfig {
    std::string host = "127.0.0.1";
    std::uint16_t port = 0;  // 0 = ephemeral
    std::filesystem::path projectPath;
    // The service's own JSON-RPC endpoint used for hello/tool calls. Exactly
    // one of socketPath or tcpPort is set.
    std::filesystem::path socketPath;
    std::string tcpHost;
    std::uint16_t tcpPort = 0;
    std::filesystem::path docsRoot;
    std::filesystem::path examplesRoot;
    std::size_t maxBodyBytes = kDefaultMaxMessageBytes;
    std::size_t maxResponseBytes = kDefaultMaxResponseBytes;
    std::size_t maxConnections = kDefaultMaxConnections;
    std::size_t workers = kDefaultMcpHttpWorkers;
    std::uint32_t requestTimeoutMs = kDefaultMcpHttpRequestTimeoutMs;
    std::string serverName = "voyabon-mcp";
    std::string serverVersion = "1.2.0";
};

/// Loopback HTTP listener. start() binds, launches a bounded worker pool, and
/// launches the accept thread; stop() closes the listener, waits for in-flight
/// requests and workers, and is safe to call repeatedly.
class McpHttpServer {
public:
    explicit McpHttpServer(McpHttpConfig config);
    ~McpHttpServer();

    McpHttpServer(const McpHttpServer&) = delete;
    McpHttpServer& operator=(const McpHttpServer&) = delete;

    std::expected<void, ServiceError> start();
    void stop();
    bool running() const;
    std::uint16_t port() const;
    std::string endpoint() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace voyabon::service::detail
