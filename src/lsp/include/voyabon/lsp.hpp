// voyabon-lsp - Language Server Protocol support for the card DSL (P5.4).
//
// The server is deliberately small and headless: it reuses the DSL compiler as
// the single source of truth for diagnostics and maps structured error records
// to LSP ranges. It has no rendering, filesystem-watching, or mutation path --
// `cards/*.json` remains canonical and compile writes stay in the CLI/API.
//
// Protocol surface (stdio, Content-Length framed JSON-RPC):
//   initialize / initialized / shutdown / exit
//   textDocument/didOpen / didChange (full sync) / didSave / didClose
//   textDocument/hover
//   textDocument/completion
//
// Diagnostics are pushed with textDocument/publishDiagnostics. Unsaved buffers
// participate in project-wide checks through the DSL compiler's in-memory
// override support, so duplicate card ids are reported consistently.
#pragma once

#include <cstdint>
#include <filesystem>
#include <istream>
#include <map>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace voyabon::lsp {

/// Transport cap for one framed JSON-RPC message.
inline constexpr std::size_t kMaxMessageBytes = 8 * 1024 * 1024;

inline constexpr const char* kServerName = "voyabon-lsp";
inline constexpr const char* kServerVersion = "1.0.0";

/// One DSL diagnostic, still in 1-based compiler coordinates.
struct Diagnostic {
    std::string file;
    std::uint32_t line = 0;  // 1-based; 0 means a file-level diagnostic
    std::uint32_t startCharacter = 0;
    std::uint32_t endCharacter = 0;
    std::string code;
    std::string message;
    std::string severity = "error";

    nlohmann::json toJSON() const;
};

/// Hover details for one source position.
struct Hover {
    bool found = false;
    std::string markdown;
    std::uint32_t startCharacter = 0;
    std::uint32_t endCharacter = 0;
};

/// One completion candidate. `kind` is a short LSP-style label
/// ("keyword" or "enum"), mapped to the numeric protocol value by the server.
struct CompletionItem {
    std::string label;
    std::string kind = "keyword";
    std::string detail;
    std::string documentation;
    std::string insertText;
};

/// Compile one buffer and map its errors to diagnostics.
std::vector<Diagnostic> diagnoseSource(const std::string& source,
                                       const std::filesystem::path& sourcePath);

/// Compile the project read-only and map every error to a diagnostic. When
/// `overridePath` is given, that source is replaced by `overrideSource` (and
/// included even when it is not saved yet).
std::vector<Diagnostic> diagnoseProject(const std::filesystem::path& projectPath,
                                        const std::filesystem::path& overridePath = {},
                                        const std::string& overrideSource = {});

/// Resolve the word under a 0-based LSP position to short DSL documentation.
Hover hoverAt(const std::string& source, std::uint32_t line, std::uint32_t character);

/// Context-aware completions for directives, effect types, and targets.
std::vector<CompletionItem> completionAt(const std::string& source, std::uint32_t line,
                                         std::uint32_t character);

/// Convert an absolute path to a `file://` URI (percent-encoded UTF-8).
std::string pathToUri(const std::filesystem::path& path);

/// Convert a `file://` URI to a path; nullopt for non-file or malformed URIs.
std::optional<std::filesystem::path> uriToPath(const std::string& uri);

/// Read one Content-Length framed JSON message. Returns nullopt on EOF,
/// malformed framing, invalid JSON, or an over-cap message.
std::optional<nlohmann::json> readMessage(std::istream& in);

/// Write one Content-Length framed JSON message and flush.
void writeMessage(std::ostream& out, const nlohmann::json& message);

/// One LSP session. `handle` is transport-agnostic and fully unit-testable:
/// it appends responses/notifications to `out` and returns false after `exit`.
class Server {
public:
    explicit Server(std::filesystem::path projectPath = {});

    bool handle(const nlohmann::json& message, std::vector<nlohmann::json>& out);

    bool exitRequested() const { return exitRequested_; }
    bool shutdownRequested() const { return shutdownRequested_; }
    const std::filesystem::path& projectPath() const { return projectPath_; }

private:
    struct Document {
        std::string uri;
        std::filesystem::path path;
        std::string text;
        std::int64_t version = 0;
    };

    void resolveProjectFromInitialize(const nlohmann::json& params);
    void publishDiagnostics(const Document& document, std::vector<nlohmann::json>& out);
    std::vector<Diagnostic> documentDiagnostics(const Document& document) const;

    std::filesystem::path projectPath_;
    std::map<std::string, Document> documents_;  // keyed by URI
    bool initialized_ = false;
    bool shutdownRequested_ = false;
    bool exitRequested_ = false;
};

/// Serve LSP over stdio until `exit` or EOF. No non-protocol output on stdout.
int runStdioServer(const std::filesystem::path& projectPath);

}  // namespace voyabon::lsp
