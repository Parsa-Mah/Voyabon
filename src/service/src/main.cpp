// voyabon-service - foreground authenticated local service executable.
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/platform.hpp"
#include "voyabon/service.hpp"

namespace {

volatile std::sig_atomic_t stopRequested = 0;

void handleSignal(int) { stopRequested = 1; }

void printUsage() {
    std::cout << "voyabon-service - authenticated local API service (P5.2)\n";
    std::cout << "Usage:\n";
    std::cout << "  voyabon-service <project-path> [options]\n";
    std::cout << "Options:\n";
    std::cout << "  --socket PATH                 Unix domain socket (default: runtime dir)\n";
    std::cout << "  --listen HOST:PORT            Loopback TCP listener (127.0.0.1 or ::1)\n";
    std::cout << "  --state-dir PATH              Token-store directory override\n";
    std::cout << "  --audit PATH                  Audit log (default: "
                 "<project>/.voyabon/audit.jsonl)\n";
    std::cout << "  --import-root PATH            Allow imports from an extra root (repeatable)\n";
    std::cout << "  --max-message-bytes N         Request line cap (default 1048576)\n";
    std::cout << "  --max-response-bytes N        Response cap (default 8388608)\n";
    std::cout << "  --max-simulation-matches N    Per-call simulation cap (default 4096)\n";
    std::cout << "  --max-connections N           Concurrent connection cap (default 32)\n";
    std::cout << "  --max-pending-approvals N     Pending approval cap (default 100)\n";
    std::cout << "  --max-approval-entries N      Retained approval entries (default 200)\n";
    std::cout << "  --handshake-timeout-ms N      Unauthenticated connection timeout "
                 "(default 5000)\n";
    std::cout << "  --connection-idle-timeout-ms N Authenticated connection idle timeout "
                 "(default 300000)\n";
    std::cout << "  --vault-idle-timeout-ms N     Auto-lock the vault after N idle ms "
                 "(default 900000, 0 disables)\n";
    std::cout << "  --mcp-http HOST:PORT          Enable modern MCP 2026-07-28 over loopback "
                 "HTTP\n";
    std::cout << "                                (PORT 0 = ephemeral; 127.0.0.1 default host)\n";
    std::cout << "  --mcp-http-workers N          MCP HTTP worker threads (default 4)\n";
    std::cout << "  --mcp-http-timeout-ms N       MCP HTTP total request deadline ms "
                 "(default 5000)\n";
    std::cout << "  --mcp-docs-root PATH          Docs root for voyabon://docs/*\n";
    std::cout << "  --mcp-examples PATH           Showcase project for voyabon://examples/*\n";
    std::cout << "  --help                        Show this help\n";
}

bool parseUnsigned(const std::string& text, std::uint64_t& value) {
    try {
        std::size_t consumed = 0;
        const unsigned long long parsed = std::stoull(text, &consumed);
        if (consumed != text.size()) return false;
        value = static_cast<std::uint64_t>(parsed);
        return true;
    } catch (...) {
        return false;
    }
}

}  // namespace

int main(int argc, char** argv) {
    voyabon::platform::configureStandardStreams();
    std::vector<std::string> arguments = voyabon::platform::commandLineArguments(argc, argv);
    std::vector<char*> argumentPointers;
    argumentPointers.reserve(arguments.size());
    for (std::string& argument : arguments) argumentPointers.push_back(argument.data());
    argc = static_cast<int>(argumentPointers.size());
    argv = argumentPointers.data();
    if (argc < 2) {
        printUsage();
        return 2;
    }
    const std::string project = argv[1];
    if (project == "--help" || project == "-h") {
        printUsage();
        return 0;
    }

    voyabon::service::ServiceOptions options;
    options.projectPath = project;
    for (int i = 2; i < argc; ++i) {
        const std::string argument = argv[i];
        auto requireValue = [&](const std::string& name) -> std::string {
            if (i + 1 >= argc) {
                std::cerr << "error: " << name << " requires a value\n";
                std::exit(2);
            }
            return argv[++i];
        };

        std::uint64_t value = 0;
        if (argument == "--socket") {
            options.socketPath = requireValue(argument);
        } else if (argument == "--listen") {
            const std::string endpoint = requireValue(argument);
            const auto colon = endpoint.rfind(':');
            const std::string portText =
                colon == std::string::npos ? endpoint : endpoint.substr(colon + 1);
            std::uint64_t port = 0;
            if (!parseUnsigned(portText, port) || port == 0 || port > 65535) {
                std::cerr << "error: --listen must be HOST:PORT with a valid port\n";
                return 2;
            }
            options.listenHost = colon == std::string::npos ? "127.0.0.1"
                                                             : endpoint.substr(0, colon);
            options.listenPort = static_cast<std::uint16_t>(port);
        } else if (argument == "--state-dir") {
            options.stateDir = requireValue(argument);
        } else if (argument == "--audit") {
            options.auditPath = requireValue(argument);
        } else if (argument == "--import-root") {
            options.importRoots.emplace_back(requireValue(argument));
        } else if (argument == "--max-message-bytes") {
            if (!parseUnsigned(requireValue(argument), value)) {
                std::cerr << "error: --max-message-bytes must be an integer\n";
                return 2;
            }
            options.maxMessageBytes = static_cast<std::size_t>(value);
        } else if (argument == "--max-response-bytes") {
            if (!parseUnsigned(requireValue(argument), value)) {
                std::cerr << "error: --max-response-bytes must be an integer\n";
                return 2;
            }
            options.maxResponseBytes = static_cast<std::size_t>(value);
        } else if (argument == "--max-simulation-matches") {
            if (!parseUnsigned(requireValue(argument), value) || value > 1'000'000) {
                std::cerr << "error: --max-simulation-matches must be in [1, 1000000]\n";
                return 2;
            }
            options.maxSimulationMatches = static_cast<std::uint32_t>(value);
        } else if (argument == "--max-connections") {
            if (!parseUnsigned(requireValue(argument), value)) {
                std::cerr << "error: --max-connections must be an integer\n";
                return 2;
            }
            options.maxConnections = static_cast<std::size_t>(value);
        } else if (argument == "--max-pending-approvals") {
            if (!parseUnsigned(requireValue(argument), value) || value == 0 ||
                value > 1'000'000) {
                std::cerr << "error: --max-pending-approvals must be in [1, 1000000]\n";
                return 2;
            }
            options.maxPendingApprovals = static_cast<std::uint32_t>(value);
        } else if (argument == "--max-approval-entries") {
            if (!parseUnsigned(requireValue(argument), value) || value == 0 ||
                value > 1'000'000) {
                std::cerr << "error: --max-approval-entries must be in [1, 1000000]\n";
                return 2;
            }
            options.maxApprovalEntries = static_cast<std::uint32_t>(value);
        } else if (argument == "--handshake-timeout-ms") {
            if (!parseUnsigned(requireValue(argument), value) || value > 600'000) {
                std::cerr << "error: --handshake-timeout-ms must be in [1, 600000]\n";
                return 2;
            }
            options.handshakeTimeoutMs = static_cast<std::uint32_t>(value);
        } else if (argument == "--connection-idle-timeout-ms") {
            if (!parseUnsigned(requireValue(argument), value) || value == 0 ||
                value > 86'400'000) {
                std::cerr << "error: --connection-idle-timeout-ms must be in [1, 86400000]\n";
                return 2;
            }
            options.connectionIdleTimeoutMs = static_cast<std::uint32_t>(value);
        } else if (argument == "--vault-idle-timeout-ms") {
            if (!parseUnsigned(requireValue(argument), value) || value > 86'400'000) {
                std::cerr << "error: --vault-idle-timeout-ms must be in [0, 86400000]\n";
                return 2;
            }
            options.vaultIdleTimeoutMs = static_cast<std::uint32_t>(value);
        } else if (argument == "--mcp-http") {
            const std::string endpoint = requireValue(argument);
            const auto colon = endpoint.rfind(':');
            const std::string portText =
                colon == std::string::npos ? endpoint : endpoint.substr(colon + 1);
            std::uint64_t port = 0;
            if (!parseUnsigned(portText, port) || port > 65535) {
                std::cerr << "error: --mcp-http must be HOST:PORT with a valid port\n";
                return 2;
            }
            options.mcpHttpEnabled = true;
            options.mcpHttpHost = colon == std::string::npos ? "127.0.0.1"
                                                            : endpoint.substr(0, colon);
            options.mcpHttpPort = static_cast<std::uint16_t>(port);
        } else if (argument == "--mcp-http-workers") {
            if (!parseUnsigned(requireValue(argument), value) || value == 0 || value > 256) {
                std::cerr << "error: --mcp-http-workers must be in [1, 256]\n";
                return 2;
            }
            options.mcpHttpWorkers = static_cast<std::size_t>(value);
        } else if (argument == "--mcp-http-timeout-ms") {
            if (!parseUnsigned(requireValue(argument), value) || value == 0 || value > 600'000) {
                std::cerr << "error: --mcp-http-timeout-ms must be in [1, 600000]\n";
                return 2;
            }
            options.mcpHttpRequestTimeoutMs = static_cast<std::uint32_t>(value);
        } else if (argument == "--mcp-docs-root") {
            options.mcpDocsRoot = requireValue(argument);
        } else if (argument == "--mcp-examples") {
            options.mcpExamplesRoot = requireValue(argument);
        } else {
            std::cerr << "error: unknown option '" << argument << "'\n";
            printUsage();
            return 2;
        }
    }

    voyabon::service::Server server(options);
    auto started = server.start();
    if (!started.has_value()) {
        std::cout << nlohmann::json{{"valid", false},
                                    {"error", started.error().toJSON()}}
                         .dump(2)
                  << std::endl;
        return 1;
    }

    std::signal(SIGINT, handleSignal);
    std::signal(SIGTERM, handleSignal);

    std::cout << nlohmann::json{{"valid", true},
                                {"endpoint", server.endpoint()},
                                {"mcp_http_endpoint", server.mcpHttpEndpoint()},
                                {"project", options.projectPath.string()},
                                {"protocol_version", voyabon::service::kServiceProtocolVersion},
                                {"service_version", voyabon::service::kServiceVersion},
                                {"vault_idle_timeout_ms", options.vaultIdleTimeoutMs}}
                     .dump(2)
              << std::endl;

    while (server.running() && stopRequested == 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return 0;
}
