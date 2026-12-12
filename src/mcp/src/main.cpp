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
#include <stdexcept>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/mcp.hpp"
#include "voyabon/platform.hpp"

namespace {

void printUsage() {
    std::cout
        << "voyabon-mcp - MCP server for the Voyabon IDE (headless)\n"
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
        << "  --skills-root PATH     Directory containing <name>/SKILL.md skills\n"
        << "                         (default: project, cwd, and installed roots)\n"
        << "  --protocol-version V   Protocol version to negotiate (default: 2025-06-18)\n"
        << "  --max-message-bytes N  Reject JSON-RPC lines larger than N bytes\n"
        << "                         (default: 1048576)\n"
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
        } else if (arg == "--skills-root" && i + 1 < argc) {
            config.skillsRoot = argv[++i];
        } else if (arg == "--protocol-version" && i + 1 < argc) {
            config.protocolVersion = argv[++i];
        } else if (arg == "--max-message-bytes" && i + 1 < argc) {
            const std::string value = argv[++i];
            try {
                if (value.empty() || value.front() == '-') {
                    throw std::invalid_argument("negative");
                }
                const auto bytes = std::stoull(value);
                if (bytes == 0) throw std::invalid_argument("zero");
                config.maxMessageBytes = static_cast<std::size_t>(bytes);
            } catch (const std::exception&) {
                std::cerr << "error: --max-message-bytes must be a positive integer\n";
                return std::nullopt;
            }
        } else {
            std::cerr << "error: unknown or malformed option '" << arg << "'\n";
            return std::nullopt;
        }
    }
    return config;
}

/// Reads one newline-delimited line, keeping at most `maxBytes` in `line`.
/// When the line is longer, the remainder is discarded and `oversized` is set.
/// Returns false at EOF (or when the final partial line is empty).
bool readBoundedLine(std::istream& in, std::size_t maxBytes, std::string& line, bool& oversized) {
    line.clear();
    oversized = false;
    char c = 0;
    while (in.get(c)) {
        if (c == '\n') return true;
        if (line.size() < maxBytes) {
            line.push_back(c);
        } else {
            oversized = true;
        }
    }
    return !line.empty() || oversized;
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
        voyabon::mcp::registerDefaultTools(server, config->skillsRoot);

        std::string line;
        bool oversized = false;
        while (readBoundedLine(std::cin, config->maxMessageBytes, line, oversized)) {
            auto response = server.handleLine(line, oversized);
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
