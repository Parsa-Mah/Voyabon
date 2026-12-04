// voyabon-mcp - stdio transport wrapper (Milestone 5).
//
// The MCP server core lives in voyabon-mcp (protocol-agnostic, testable); this
// executable is the thin transport shell around it:
//   - reads newline-delimited JSON-RPC messages from stdin
//   - dispatches them through the security harness (voyabon-mcp)
//   - writes responses to stdout (NEVER anything else - the MCP spec forbids
//     non-message bytes on stdout)
//   - logs all human-facing messages to stderr
//
// Exit codes:
//   0 - clean exit (stdin EOF)
//   1 - server setup failure (e.g. audit log cannot be opened)
//   2 - usage error
#include <iostream>
#include <optional>
#include <sstream>
#include <string>

#include <nlohmann/json.hpp>

#include "voyabon/mcp.hpp"

namespace {

void printUsage() {
    std::cout << "voyabon-mcp - MCP server for the Voyabon IDE (headless)\n"
              << "Usage:\n"
              << "  voyabon-mcp [--allow-write] [--audit-log PATH] [--no-audit]\n"
              << "              [--allowed-tools name,name,...] [--protocol-version V]\n"
              << "  voyabon-mcp --help\n"
              << "\n"
              << "Options:\n"
              << "  --allow-write          Permit write-permission tools (create_card, add_effect).\n"
              << "                         Default: write tools are refused.\n"
              << "  --audit-log PATH       Audit log path (default: mcp-audit.jsonl in cwd)\n"
              << "  --no-audit             Disable audit logging (not recommended)\n"
              << "  --allowed-tools LIST   Comma-separated tool allowlist (default: all tools)\n"
              << "  --protocol-version V   Protocol version to negotiate (default: 2025-06-18)\n"
              << "  --help                 Show this help\n";
}

/// Parses process args. Returns nullopt on a usage error (details on stderr);
/// sets `help` when --help was passed.
std::optional<voyabon::mcp::McpConfig> parseArgs(int argc, char** argv, bool& help) {
    help = false;

    voyabon::mcp::McpConfig config;
    config.auditLogPath = "mcp-audit.jsonl";  // default, overridable

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h" || arg == "help") {
            help = true;
            return config;
        } else if (arg == "--allow-write") {
            config.allowWrite = true;
        } else if (arg == "--audit-log" && i + 1 < argc) {
            config.auditLogPath = argv[++i];
        } else if (arg == "--no-audit") {
            config.auditLogPath = "";
        } else if (arg == "--allowed-tools" && i + 1 < argc) {
            std::string list = argv[++i];
            std::vector<std::string> tools;
            std::istringstream stream(list);
            std::string item;
            while (std::getline(stream, item, ',')) {
                if (!item.empty()) tools.push_back(item);
            }
            config.allowedTools = tools;
        } else if (arg == "--protocol-version" && i + 1 < argc) {
            config.protocolVersion = argv[++i];
        } else {
            std::cerr << "error: unknown or malformed option '" << arg << "'\n";
            return std::nullopt;
        }
    }
    return config;
}

std::string trimLine(const std::string& line) {
    std::string result = line;
    while (!result.empty() &&
           (result.back() == '\n' || result.back() == '\r' ||
            result.back() == ' ' || result.back() == '\t')) {
        result.pop_back();
    }
    std::size_t first = 0;
    while (first < result.size() && (result[first] == ' ' || result[first] == '\t')) ++first;
    if (first > 0) result = result.substr(first);
    return result;
}

}  // namespace

int main(int argc, char** argv) {
    // No args at all: run the server with defaults (like the voyabon CLI's
    // flagless modes). Flags are entirely optional.
    bool help = false;
    auto config = parseArgs(argc, argv, help);
    if (help) {
        printUsage();
        return 0;
    }
    if (!config.has_value()) {
        printUsage();
        return 2;
    }

    try {
        voyabon::mcp::McpServer server(*config);
        voyabon::mcp::registerDefaultTools(server);

        std::string line;
        while (std::getline(std::cin, line)) {
            auto trimmed = trimLine(line);
            if (trimmed.empty()) continue;

            nlohmann::json message;
            try {
                message = nlohmann::json::parse(trimmed);
            } catch (const std::exception&) {
                // Protocol-level parse failure: respond with a parse-error
                // response and keep serving (never crash on a bad line).
                nlohmann::json response{
                    {"jsonrpc", "2.0"},
                    {"id", nullptr},
                    {"error", nlohmann::json{{"code", -32700}, {"message", "parse error"}}},
                };
                std::cout << response.dump() << std::endl;
                std::cout.flush();
                continue;
            }

            auto response = server.handleMessage(message);
            if (response.has_value()) {
                // Single-line JSON only - never anything else on stdout.
                std::cout << response->dump() << std::endl;
                std::cout.flush();
            }
        }
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << std::endl;
        return 1;
    }
}
