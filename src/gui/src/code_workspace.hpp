// voyabon-gui - headless Code workspace model (post-v1.0 Phase 5, P5.4).
//
// The Code workspace is the coder's control plane over one project: a compact
// project tree, DSL diagnostics (the same compiler and LSP mapping the external
// editor sees), a schema/API explorer, deterministic simulation controls, an
// activity log, and curated gate shortcuts. External editors are the editing
// surface; the workspace never embeds a second editor or mutation path.
//
// The model has no ImGui/SDL dependency so all behavior is testable headless.
// Project writes still go through the typed API; the only external process is
// the user-configured editor command.
#pragma once

#include <cstdint>
#include <filesystem>
#include <future>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "voyabon/agent.hpp"
#include "voyabon/api.hpp"
#include "voyabon/lsp.hpp"
#include "voyabon/replay.hpp"

namespace voyabon::gui {

inline constexpr std::size_t kMaxCodeLogEntries = 200;
inline constexpr std::uint32_t kMaxCodeSimulationMatches = 4096;

/// One plaintext project file shown in the Code tree.
struct CodeFileEntry {
    std::string relativePath;  // project-relative, forward slashes
    std::string category;      // "dsl" | "card" | "deck" | "template" | "asset" | "config"
    std::uint64_t bytes = 0;
};

/// One DSL diagnostic, with the file made project-relative for display.
struct CodeDiagnostic {
    std::string file;
    std::uint32_t line = 0;  // 1-based; 0 means file-level
    std::uint32_t endCharacter = 0;
    std::string code;
    std::string message;
};

/// One typed API method from `api::Client::describe()`.
struct CodeApiMethod {
    std::string name;
    std::string permission;
    std::string description;
    std::size_t parameterCount = 0;
    nlohmann::json document;  // the raw manifest method object
};

/// A curated build/test command the workspace can copy to the clipboard.
struct CodeGateCommand {
    std::string name;
    std::string command;
    std::string description;
};

/// One line in the Code workspace activity log.
struct CodeLogEntry {
    std::uint64_t sequence = 0;
    std::string kind;  // "check" | "diagnostics" | "simulation" | "editor" | "gate" | "info"
    std::string message;
};

/// Deterministic aggregate of the last mass simulation.
struct CodeSimulationSummary {
    std::uint32_t matches = 0;
    std::uint32_t failures = 0;
    std::uint64_t totalActions = 0;
    std::uint64_t totalTicks = 0;
    std::map<std::string, std::uint64_t> winners;
    std::map<std::string, std::uint64_t> reasons;
};

class CodeWorkspace {
public:
    CodeWorkspace() = default;

    // --- project tree ----------------------------------------------------
    /// Scan the known plaintext project files (config, cards, decks,
    /// templates, assets). Deterministic order; no writes.
    bool refreshFiles(const std::filesystem::path& projectPath);
    const std::vector<CodeFileEntry>& files() const { return files_; }
    std::vector<const CodeFileEntry*> filteredFiles() const;

    const std::string& selectedFile() const { return selectedFile_; }
    void selectFile(const std::string& relativePath);
    std::filesystem::path selectedAbsolutePath(const std::filesystem::path& projectPath) const;

    // --- DSL diagnostics -------------------------------------------------
    /// Compile the project read-only through the DSL compiler (the same source
    /// of truth as `voyabon compile` and the LSP) and keep every diagnostic.
    bool refreshDiagnostics(const std::filesystem::path& projectPath);
    bool hasDiagnosticsRun() const { return diagnosticsRun_; }
    const std::vector<CodeDiagnostic>& diagnostics() const { return diagnostics_; }
    std::size_t errorCount() const { return diagnostics_.size(); }
    std::vector<const CodeDiagnostic*> filteredDiagnostics() const;

    // --- schema/API explorer --------------------------------------------
    bool refreshApi();
    const std::vector<CodeApiMethod>& methods() const { return methods_; }
    std::vector<const CodeApiMethod*> filteredMethods() const;
    void selectMethod(const std::string& name);
    const CodeApiMethod* selectedMethod() const;
    std::string selectedMethodJson() const;

    bool loadSchema(const std::string& kind);
    static const std::vector<std::string>& schemaKinds();
    const std::string& schemaKind() const { return schemaKind_; }
    const std::string& schemaJson() const { return schemaJson_; }
    const std::string& schemaError() const { return schemaError_; }

    // --- simulation controls --------------------------------------------
    void startSimulation(const std::filesystem::path& projectPath, std::uint32_t matches,
                         std::uint32_t jobs,
                         std::optional<std::filesystem::path> logPath = std::nullopt);
    void poll();
    void wait();
    bool simulationBusy() const { return simulationFuture_.has_value(); }
    const replay::SimulationResult* simulation() const {
        return simulation_.has_value() ? &*simulation_ : nullptr;
    }
    CodeSimulationSummary simulationSummary() const;
    const std::string& simulationError() const { return simulationError_; }
    const std::string& simulationStatus() const { return simulationStatus_; }
    void clearSimulation();

    // --- build-play-read-fix and activity log ----------------------------
    void recordCheck(const agent::CheckReport& report);
    void recordInfo(std::string kind, std::string message);
    const std::vector<CodeLogEntry>& log() const { return log_; }
    void clearLog();

    const std::string& status() const { return status_; }
    const std::string& error() const { return error_; }

    // --- external editor -------------------------------------------------
    std::string editorCommand;
    void resolveEditorFromEnvironment();
    static std::string resolveEditor(const char* visual, const char* editor);
    static std::string quoteShellArgument(const std::string& text);
    /// `{}` in the editor command is replaced by the quoted path; otherwise the
    /// quoted path is appended. An empty editor command returns an empty string.
    static std::string editorInvocation(const std::string& editorCommand,
                                        const std::string& path);
    /// Launch the configured editor detached. Used by the GUI only; headless
    /// callers can inspect editorInvocation() without spawning a process.
    static bool launch(const std::string& command);
    bool openInEditor(const std::filesystem::path& projectPath,
                      const std::string& relativePath);
    bool openSelectedInEditor(const std::filesystem::path& projectPath);

    // --- gate shortcuts ---------------------------------------------------
    static const std::vector<CodeGateCommand>& gateCommands();

    // UI-owned options, shared by the panel and tests.
    std::string fileFilter;
    std::string diagnosticFilter;
    std::string apiFilter;
    std::string selectedMethodName;

    std::uint32_t simulationMatches = 64;
    std::uint32_t simulationJobs = 0;
    bool simulationWriteLog = false;
    std::string simulationLogPath;

private:
    void appendLog(std::string kind, std::string message);

    std::vector<CodeFileEntry> files_;
    std::string selectedFile_;

    std::vector<CodeDiagnostic> diagnostics_;
    bool diagnosticsRun_ = false;

    nlohmann::json apiManifest_ = nlohmann::json::object();
    std::vector<CodeApiMethod> methods_;

    std::string schemaKind_;
    std::string schemaJson_;
    std::string schemaError_;

    std::optional<std::future<api::Result<replay::SimulationResult>>> simulationFuture_;
    std::optional<replay::SimulationResult> simulation_;
    std::string simulationError_;
    std::string simulationStatus_;

    std::vector<CodeLogEntry> log_;
    std::uint64_t nextLogSequence_ = 1;

    std::string status_;
    std::string error_;
};

}  // namespace voyabon::gui
