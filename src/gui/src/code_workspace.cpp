// voyabon-gui - headless Code workspace model implementation (P5.4).
#include "code_workspace.hpp"

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <string>
#include <utility>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace voyabon::gui {

namespace {

namespace fs = std::filesystem;

std::string lowerAscii(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return text;
}

bool containsIgnoreCase(const std::string& text, const std::string& needle) {
    if (needle.empty()) return true;
    return lowerAscii(text).find(lowerAscii(needle)) != std::string::npos;
}

std::string stageLabel(const agent::StageResult& stage) {
    if (!stage.ran) return "skip";
    return stage.ok ? "ok" : "fail";
}

bool pathEscapes(const fs::path& relative) {
    if (relative.is_absolute()) return true;
    for (const auto& part : relative) {
        if (part == "..") return true;
    }
    return false;
}

}  // namespace

bool CodeWorkspace::refreshFiles(const std::filesystem::path& projectPath) {
    std::error_code error;
    if (!fs::is_directory(projectPath, error)) {
        error_ = "project directory does not exist";
        appendLog("info", error_);
        return false;
    }

    std::vector<CodeFileEntry> files;
    const auto addFile = [&](const fs::path& path, const char* category) {
        std::error_code sizeError;
        const auto size = fs::file_size(path, sizeError);
        std::error_code relativeError;
        auto relative = fs::relative(path, projectPath, relativeError);
        if (relativeError) relative = path.filename();
        const std::string generic = relative.generic_string();
        if (generic.empty() || pathEscapes(relative)) return;
        files.push_back(CodeFileEntry{generic, category,
                                      sizeError ? 0 : static_cast<std::uint64_t>(size)});
    };

    for (const char* name : {"project.json", "match_config.json", "duel.json"}) {
        const auto file = projectPath / name;
        if (fs::is_regular_file(file, error)) addFile(file, "config");
    }

    const auto addDirectory = [&](const char* directoryName, const char* extension,
                                  const char* category) {
        const auto directory = projectPath / directoryName;
        if (!fs::is_directory(directory, error)) return;

        std::vector<fs::path> paths;
        for (auto it = fs::directory_iterator(directory, error);
             !error && it != fs::directory_iterator(); it.increment(error)) {
            if (!it->is_regular_file(error)) continue;
            if (extension[0] != '\0' && it->path().extension() != extension) continue;
            paths.push_back(it->path());
        }
        std::sort(paths.begin(), paths.end(), [](const fs::path& a, const fs::path& b) {
            return a.filename() < b.filename();
        });
        for (const auto& path : paths) addFile(path, category);
    };

    addDirectory("cards", ".dsl", "dsl");
    addDirectory("cards", ".json", "card");
    addDirectory("decks", ".json", "deck");
    addDirectory("templates", ".json", "template");

    const auto assets = projectPath / "assets";
    if (fs::is_directory(assets, error)) {
        std::vector<fs::path> paths;
        for (auto it = fs::recursive_directory_iterator(
                 assets, fs::directory_options::skip_permission_denied, error);
             !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
            if (!it->is_regular_file(error)) continue;
            const auto relative = it->path().lexically_relative(assets);
            bool cached = false;
            for (const auto& part : relative) {
                if (part == ".cache") cached = true;
            }
            if (cached) continue;
            paths.push_back(it->path());
        }
        std::sort(paths.begin(), paths.end(), [&assets](const fs::path& a, const fs::path& b) {
            return a.lexically_relative(assets) < b.lexically_relative(assets);
        });
        for (const auto& path : paths) addFile(path, "asset");
    }

    std::sort(files.begin(), files.end(), [](const CodeFileEntry& a, const CodeFileEntry& b) {
        return a.relativePath < b.relativePath;
    });
    files_ = std::move(files);

    if (!selectedFile_.empty()) {
        const auto found = std::find_if(files_.begin(), files_.end(), [&](const CodeFileEntry& e) {
            return e.relativePath == selectedFile_;
        });
        if (found == files_.end()) selectedFile_.clear();
    }

    error_.clear();
    status_ = std::to_string(files_.size()) + " project file(s)";
    appendLog("info", "refreshed project tree (" + std::to_string(files_.size()) + " files)");
    return true;
}

std::vector<const CodeFileEntry*> CodeWorkspace::filteredFiles() const {
    std::vector<const CodeFileEntry*> result;
    for (const auto& entry : files_) {
        if (containsIgnoreCase(entry.relativePath, fileFilter)) result.push_back(&entry);
    }
    return result;
}

void CodeWorkspace::selectFile(const std::string& relativePath) {
    const auto found = std::find_if(files_.begin(), files_.end(), [&](const CodeFileEntry& entry) {
        return entry.relativePath == relativePath;
    });
    if (found != files_.end()) selectedFile_ = found->relativePath;
}

std::filesystem::path
CodeWorkspace::selectedAbsolutePath(const std::filesystem::path& projectPath) const {
    if (selectedFile_.empty()) return projectPath;
    const fs::path relative(selectedFile_);
    if (pathEscapes(relative)) return projectPath;
    return projectPath / relative;
}

bool CodeWorkspace::refreshDiagnostics(const std::filesystem::path& projectPath) {
    const auto compiled = lsp::diagnoseProject(projectPath);
    diagnostics_.clear();
    diagnostics_.reserve(compiled.size());
    for (const auto& diagnostic : compiled) {
        std::string file = diagnostic.file;
        std::error_code error;
        const auto relative = fs::relative(diagnostic.file, projectPath, error);
        if (!error && !relative.empty() && !pathEscapes(relative)) {
            file = relative.generic_string();
        } else if (!diagnostic.file.empty()) {
            file = fs::path(diagnostic.file).filename().generic_string();
        }
        diagnostics_.push_back(CodeDiagnostic{std::move(file), diagnostic.line,
                                              diagnostic.endCharacter, diagnostic.code,
                                              diagnostic.message});
    }
    std::stable_sort(diagnostics_.begin(), diagnostics_.end(),
                     [](const CodeDiagnostic& a, const CodeDiagnostic& b) {
                         if (a.file != b.file) return a.file < b.file;
                         if (a.line != b.line) return a.line < b.line;
                         return a.code < b.code;
                     });
    diagnosticsRun_ = true;
    error_.clear();
    status_ = diagnostics_.empty() ? "DSL diagnostics: clean"
                                   : "DSL diagnostics: " + std::to_string(diagnostics_.size()) +
                                         " error(s)";
    appendLog("diagnostics", status_);
    return true;
}

std::vector<const CodeDiagnostic*> CodeWorkspace::filteredDiagnostics() const {
    std::vector<const CodeDiagnostic*> result;
    for (const auto& diagnostic : diagnostics_) {
        if (containsIgnoreCase(diagnostic.file, diagnosticFilter) ||
            containsIgnoreCase(diagnostic.code, diagnosticFilter) ||
            containsIgnoreCase(diagnostic.message, diagnosticFilter)) {
            result.push_back(&diagnostic);
        }
    }
    return result;
}

bool CodeWorkspace::refreshApi() {
    apiManifest_ = api::Client::describe();
    methods_.clear();
    if (apiManifest_.contains("methods") && apiManifest_["methods"].is_array()) {
        for (const auto& method : apiManifest_["methods"]) {
            if (!method.is_object()) continue;
            CodeApiMethod entry;
            entry.name = method.value("name", std::string{});
            entry.permission = method.value("permission", std::string{});
            entry.description = method.value("description", std::string{});
            if (method.contains("parameters") && method["parameters"].is_array()) {
                entry.parameterCount = method["parameters"].size();
            }
            entry.document = method;
            methods_.push_back(std::move(entry));
        }
    }

    const auto selected = std::find_if(methods_.begin(), methods_.end(),
                                       [&](const CodeApiMethod& method) {
                                           return method.name == selectedMethodName;
                                       });
    if (selected == methods_.end()) {
        selectedMethodName = methods_.empty() ? std::string{} : methods_.front().name;
    }

    if (methods_.empty()) {
        error_ = "API manifest has no methods";
        appendLog("info", error_);
        return false;
    }
    error_.clear();
    status_ = "API manifest: " + std::to_string(methods_.size()) + " method(s)";
    appendLog("info", status_);
    return true;
}

std::vector<const CodeApiMethod*> CodeWorkspace::filteredMethods() const {
    std::vector<const CodeApiMethod*> result;
    for (const auto& method : methods_) {
        if (containsIgnoreCase(method.name, apiFilter) ||
            containsIgnoreCase(method.description, apiFilter) ||
            containsIgnoreCase(method.permission, apiFilter)) {
            result.push_back(&method);
        }
    }
    return result;
}

void CodeWorkspace::selectMethod(const std::string& name) {
    const auto found = std::find_if(methods_.begin(), methods_.end(),
                                    [&](const CodeApiMethod& method) {
                                        return method.name == name;
                                    });
    if (found != methods_.end()) selectedMethodName = found->name;
}

const CodeApiMethod* CodeWorkspace::selectedMethod() const {
    const auto found = std::find_if(methods_.begin(), methods_.end(),
                                    [&](const CodeApiMethod& method) {
                                        return method.name == selectedMethodName;
                                    });
    return found == methods_.end() ? nullptr : &*found;
}

std::string CodeWorkspace::selectedMethodJson() const {
    const auto* method = selectedMethod();
    return method == nullptr ? std::string("{}") : method->document.dump(2);
}

const std::vector<std::string>& CodeWorkspace::schemaKinds() {
    static const std::vector<std::string> kinds = {
        "api", "all", "project", "card", "match_config", "deck",
        "effect", "asset", "template", "duel", "duel_effect"};
    return kinds;
}

bool CodeWorkspace::loadSchema(const std::string& kind) {
    schemaError_.clear();
    api::Client client(".");
    auto schema = client.schema(kind);
    if (!schema.has_value()) {
        schemaKind_ = kind;
        schemaJson_.clear();
        schemaError_ = schema.error().firstMessage();
        appendLog("info", "schema " + kind + " failed: " + schemaError_);
        return false;
    }
    schemaKind_ = kind;
    schemaJson_ = schema->dump(2);
    status_ = "schema loaded: " + kind;
    appendLog("info", status_);
    return true;
}

void CodeWorkspace::startSimulation(const std::filesystem::path& projectPath,
                                    std::uint32_t matches, std::uint32_t jobs,
                                    std::optional<std::filesystem::path> logPath) {
    if (simulationFuture_.has_value()) {
        simulationError_ = "a simulation is already running";
        return;
    }

    const std::uint32_t cappedMatches =
        std::clamp(matches, 1u, kMaxCodeSimulationMatches);
    const std::uint32_t cappedJobs = std::min(jobs, 256u);
    simulation_.reset();
    simulationError_.clear();
    simulationStatus_ = "running " + std::to_string(cappedMatches) + " match(es)...";
    appendLog("simulation", simulationStatus_);

    simulationFuture_ = std::async(
        std::launch::async,
        [projectPath, cappedMatches, cappedJobs, logPath = std::move(logPath)]() {
            api::Client client(projectPath);
            return client.simulate(cappedMatches, cappedJobs, std::nullopt, logPath);
        });
}

void CodeWorkspace::poll() {
    if (!simulationFuture_.has_value()) return;
    if (simulationFuture_->wait_for(std::chrono::milliseconds(0)) !=
        std::future_status::ready) {
        return;
    }

    auto result = simulationFuture_->get();
    simulationFuture_.reset();
    if (!result.has_value()) {
        simulation_.reset();
        simulationError_ = result.error().firstMessage();
        simulationStatus_.clear();
        appendLog("simulation", "failed: " + simulationError_);
        return;
    }

    simulation_ = std::move(*result);
    const auto summary = simulationSummary();
    simulationStatus_ = "finished " + std::to_string(summary.matches) + " match(es), " +
                        std::to_string(summary.failures) + " failure(s)";
    appendLog("simulation", simulationStatus_);
}

void CodeWorkspace::wait() {
    if (!simulationFuture_.has_value()) return;
    simulationFuture_->wait();
    poll();
}

CodeSimulationSummary CodeWorkspace::simulationSummary() const {
    CodeSimulationSummary summary;
    if (!simulation_.has_value()) return summary;

    summary.matches = static_cast<std::uint32_t>(simulation_->results.size());
    summary.totalActions = simulation_->totalActions;
    for (const auto& match : simulation_->results) {
        if (!match.summary.ok) ++summary.failures;
        summary.totalTicks += match.summary.state.tickCount;
        ++summary.winners[match.summary.winner];
        ++summary.reasons[match.summary.reason];
    }
    return summary;
}

void CodeWorkspace::clearSimulation() {
    if (simulationFuture_.has_value()) {
        simulationError_ = "cannot clear while a simulation is running";
        return;
    }
    simulation_.reset();
    simulationError_.clear();
    simulationStatus_.clear();
}

void CodeWorkspace::recordCheck(const agent::CheckReport& report) {
    std::string message = report.ok ? "check ok" : "check failed";
    message += " | compile " + stageLabel(report.compile);
    message += " | load " + stageLabel(report.load);
    message += " | validate " + stageLabel(report.validate);
    message += " | simulate " + stageLabel(report.simulate);
    message += " | " + std::to_string(report.diagnostics.size()) + " diagnostic(s)";
    appendLog("check", std::move(message));
}

void CodeWorkspace::recordInfo(std::string kind, std::string message) {
    appendLog(std::move(kind), std::move(message));
}

void CodeWorkspace::clearLog() { log_.clear(); }

void CodeWorkspace::appendLog(std::string kind, std::string message) {
    log_.push_back(CodeLogEntry{nextLogSequence_++, std::move(kind), std::move(message)});
    while (log_.size() > kMaxCodeLogEntries) log_.erase(log_.begin());
}

void CodeWorkspace::resolveEditorFromEnvironment() {
    editorCommand = resolveEditor(std::getenv("VISUAL"), std::getenv("EDITOR"));
}

std::string CodeWorkspace::resolveEditor(const char* visual, const char* editor) {
    if (visual != nullptr && visual[0] != '\0') return visual;
    if (editor != nullptr && editor[0] != '\0') return editor;
    return {};
}

std::string CodeWorkspace::quoteShellArgument(const std::string& text) {
    std::string quoted = "'";
    for (const char c : text) {
        if (c == '\'') {
            quoted += "'\\''";
        } else {
            quoted.push_back(c);
        }
    }
    quoted.push_back('\'');
    return quoted;
}

std::string CodeWorkspace::editorInvocation(const std::string& editorCommand,
                                            const std::string& path) {
    if (editorCommand.empty()) return {};
    const std::string quotedPath = quoteShellArgument(path);

    std::string command = editorCommand;
    const std::string placeholder = "{}";
    bool replaced = false;
    std::size_t position = 0;
    while ((position = command.find(placeholder, position)) != std::string::npos) {
        command.replace(position, placeholder.size(), quotedPath);
        position += quotedPath.size();
        replaced = true;
    }
    if (replaced) return command;
    return command + " " + quotedPath;
}

bool CodeWorkspace::launch(const std::string& command) {
    if (command.empty()) return false;
#if defined(__unix__) || defined(__APPLE__)
    const pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        // Double-fork so a terminal editor does not hold the GUI process.
        const pid_t grandchild = fork();
        if (grandchild < 0) _exit(127);
        if (grandchild > 0) _exit(0);
        setsid();
        execl("/bin/sh", "sh", "-c", command.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return false;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
#else
    return std::system(command.c_str()) == 0;
#endif
}

bool CodeWorkspace::openInEditor(const std::filesystem::path& projectPath,
                                 const std::string& relativePath) {
    if (editorCommand.empty()) {
        error_ = "set an editor command (or VISUAL/EDITOR)";
        appendLog("editor", error_);
        return false;
    }

    fs::path target = projectPath;
    if (!relativePath.empty()) {
        const fs::path relative(relativePath);
        if (pathEscapes(relative)) {
            error_ = "invalid project file path";
            appendLog("editor", error_);
            return false;
        }
        target /= relative;
    }

    if (!launch(editorInvocation(editorCommand, target.string()))) {
        error_ = "editor command failed to launch";
        appendLog("editor", error_);
        return false;
    }
    error_.clear();
    appendLog("editor", "opened " + target.string());
    return true;
}

bool CodeWorkspace::openSelectedInEditor(const std::filesystem::path& projectPath) {
    return openInEditor(projectPath, selectedFile_);
}

const std::vector<CodeGateCommand>& CodeWorkspace::gateCommands() {
    static const std::vector<CodeGateCommand> commands = {
        {"Build", "cmake --build build", "Incremental Ninja build"},
        {"Test gate", "ctest --test-dir build --output-on-failure", "Full ctest suite"},
        {"Verify", "./verify.sh", "Configure, build, and run the gate"},
        {"Sanitizers", "./verify-sanitizers.sh", "ASan+UBSan and TSan builds"},
        {"Determinism", "./verify-determinism.sh", "Cross-build byte identity"},
        {"Install", "./verify-install.sh", "Install and package smoke"},
        {"Format check", "cmake --build build --target format-check", "clang-format dry run"},
    };
    return commands;
}

}  // namespace voyabon::gui
