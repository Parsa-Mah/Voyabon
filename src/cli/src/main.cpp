// voyabon-cli - Voyabon headless runner over the typed API.
//
// Commands are thin adapters: argument parsing and JSON rendering live here;
// project loading, validation, writes, and simulation live in voyabon-api.
// Machine-readable JSON remains the default.
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/api.hpp"
#include "voyabon/code.hpp"
#include "voyabon/eval.hpp"
#include "voyabon/lsp.hpp"
#include "voyabon/platform.hpp"
#include "voyabon/service.hpp"
#include "voyabon/skills.hpp"

namespace {

void printUsage() {
    std::cout << "voyabon - headless runner (AI-first, machine-readable output)\n";
    std::cout << "Usage:\n";
    std::cout << "  voyabon validate <project-path>                  Validate a project tree\n";
    std::cout << "  voyabon init <dir> [--name NAME]                 Scaffold a minimal playable "
                 "project\n";
    std::cout << "  voyabon schema [--kind K]                        Export JSON Schema\n";
    std::cout
        << "                                                   (api|project|card|match_config|"
           "deck|effect|asset|template|duel|duel_effect|all)\n";
    std::cout << "  voyabon compile <project-path>                   Compile cards/*.dsl into "
                 "cards/*.json\n";
    std::cout << "  voyabon lsp [--project PATH]                     Language server over stdio "
                 "(cards/*.dsl)\n";
    std::cout << "  voyabon check <project-path> [--no-compile] [--no-simulate]\n";
    std::cout << "                                                   Build-play-read-fix loop\n";
    std::cout << "  voyabon run <project-path>                      Play the CardForge duel\n";
    std::cout << "  voyabon build <project-path> [--player PATH]    Package build/<project>/ "
                 "for the player\n";
    std::cout << "  voyabon archive <project-path> [--log PATH]     Archive one match to JSONL\n";
    std::cout << "  voyabon replay <log-path> --project <path> --match <id> --to-tick <N>\n";
    std::cout << "                                                   Seek a past tick\n";
    std::cout << "  voyabon replay-verify <log-path> --project <path> [--match <id>]\n";
    std::cout << "                                                   Verify per-tick checksums\n";
    std::cout << "  voyabon replay-diff <log-a> <log-b> --project <path>\n";
    std::cout << "                                                   [--match-a <id>] [--match-b <id>]\n";
    std::cout << "                                                   Find the first divergent tick\n";
    std::cout << "  voyabon simulate <project-path> --matches <N> [--jobs <J>] [--log PATH]\n";
    std::cout << "                                                   Headless mass-simulation\n";
    std::cout << "  voyabon balance <project-path> --matches <N> [--jobs <J>] [--baseline PATH]\n";
    std::cout << "                                                   [--report PATH] "
                 "[--log PATH]\n";
    std::cout << "                                                   Deterministic balance "
                 "report\n";
    std::cout << "  voyabon matchup <project-path> --matches <N> [--jobs <J>] [--decks all|a,b]\n";
    std::cout << "                                                   [--mirrors] "
                 "[--report PATH]\n";
    std::cout << "                                                   Seat-balanced matchup "
                 "matrix\n";
    std::cout << "  voyabon sensitivity <project-path> --matches <N> [--jobs <J>]\n";
    std::cout << "                                                   [--cards a,b]\n";
    std::cout << "                                                   One-card leave-out "
                 "sensitivity\n";
    std::cout << "  voyabon index <project-path>                    Project-wide ID index and "
                 "broken references\n";
    std::cout << "  voyabon asset list <project-path>                List imported assets\n";
    std::cout << "  voyabon asset get <project-path> --id ID         Show one asset\n";
    std::cout << "  voyabon asset import <project-path> --source PATH [--id ID] [--tags a,b]\n";
    std::cout << "                                                   [--license TEXT] "
                 "[--source-note TEXT]\n";
    std::cout << "  voyabon asset update <project-path> --id ID [--tags a,b] [--license TEXT]\n";
    std::cout << "                                                   [--source-note TEXT] [--etag "
                 "ETAG]\n";
    std::cout << "  voyabon asset reimport <project-path> --id ID --source PATH [--etag ETAG]\n";
    std::cout << "  voyabon asset delete <project-path> --id ID [--force] [--etag ETAG]\n";
    std::cout
        << "  voyabon asset references <project-path> --id ID  Find card/template references\n";
    std::cout
        << "  voyabon asset thumbnail <project-path> --id ID [--size N]  Generate a thumbnail\n";
    std::cout << "  voyabon template list <project-path>             List card templates\n";
    std::cout << "  voyabon template get <project-path> --id ID      Show one card template\n";
    std::cout << "  voyabon template create <project-path> --file PATH\n";
    std::cout << "  voyabon template update <project-path> --file PATH [--etag ETAG]\n";
    std::cout << "  voyabon template delete <project-path> --id ID [--force] [--etag ETAG]\n";
    std::cout << "  voyabon template references <project-path> --id ID  Find card references\n";
    std::cout << "  voyabon token create <project-path> --name NAME (--role ROLE | --scopes LIST)\n";
    std::cout << "                                                   [--approval auto|queue] "
                 "[--state-dir PATH]\n";
    std::cout << "  voyabon token list <project-path> [--state-dir PATH]\n";
    std::cout << "  voyabon token revoke <project-path> --id ID [--state-dir PATH]\n";
    std::cout << "  voyabon service status <project-path> --token TOKEN [--socket PATH]\n";
    std::cout << "                                                   [--listen HOST:PORT]\n";
    std::cout << "  voyabon service shutdown <project-path> --token TOKEN [--socket PATH]\n";
    std::cout << "  voyabon service socket <project-path> [--socket PATH]\n";
    std::cout << "  voyabon service manifest                         Show service method scopes\n";
    std::cout << "  voyabon service call <project-path> --method NAME --token TOKEN\n";
    std::cout << "                                                   [--params JSON | --params-file PATH]\n";
    std::cout << "                                                   [--socket PATH] [--listen HOST:PORT]\n";
    std::cout << "                                                   Call one scoped service method\n";
    std::cout << "  voyabon diff <project-path> --token TOKEN --path PATH\n";
    std::cout << "                                                   [--from ETAG] [--to ETAG]\n";
    std::cout << "                                                   [--format json|text]\n";
    std::cout << "                                                   Diff sealed object revisions\n";
    std::cout << "  voyabon diff <project-path> --token TOKEN --left PATH --right PATH\n";
    std::cout << "                                                   [--format json|text]\n";
    std::cout << "                                                   Diff two project documents\n";
    std::cout << "  voyabon export --plaintext <project-path> --out DIR --token TOKEN\n";
    std::cout << "                                                   [--kind project|objects] "
                 "[--path PATH]\n";
    std::cout << "                                                   Export decrypted project "
                 "documents or objects\n";
    std::cout << "  voyabon merge <project-path> --base FILE --local FILE --remote FILE\n";
    std::cout << "                                                   Preview a local three-way JSON merge\n";
    std::cout << "  voyabon merge <project-path> --base FILE --local FILE --path PATH --token TOKEN\n";
    std::cout << "                                                   Preview a service-backed merge\n";
    std::cout << "  voyabon history <project-path> [--path PATH | --asset ID]\n";
    std::cout << "                                                   [--limit N] [--before SEQ]\n";
    std::cout << "                                                   [--format json|text]\n";
    std::cout << "                                                   [--audit-log PATH]\n";
    std::cout << "                                                   [--token TOKEN "
                 "[--socket PATH]]\n";
    std::cout << "                                                   Review audit-backed document "
                 "change history\n";
    std::cout << "  voyabon approval list <project-path> [--state STATE] [--limit N]\n";
    std::cout << "                                                   --token TOKEN "
                 "[--socket PATH]\n";
    std::cout << "  voyabon approval get <project-path> <id> --token TOKEN\n";
    std::cout << "  voyabon approval approve <project-path> <id> --token TOKEN\n";
    std::cout << "  voyabon approval reject <project-path> <id> --token TOKEN [--reason TEXT]\n";
    std::cout << "  voyabon handoff list <project-path> --token TOKEN [--state STATE]\n";
    std::cout << "                                                   [--to-role ROLE] [--mine]\n";
    std::cout << "                                                   [--path PATH | --asset ID]\n";
    std::cout << "                                                   [--limit N] [--before SEQ]\n";
    std::cout << "                                                   List role handoffs\n";
    std::cout << "  voyabon handoff get <project-path> <id> --token TOKEN\n";
    std::cout << "  voyabon handoff create <project-path> --kind KIND --id ID\n";
    std::cout << "                                                   --to-role ROLE --token TOKEN\n";
    std::cout << "                                                   [--note TEXT] [--etag ETAG]\n";
    std::cout << "  voyabon handoff accept|decline|complete <project-path> <id>\n";
    std::cout << "                                                   --token TOKEN [--note TEXT]\n";
    std::cout << "                                                   [--force]\n";
    std::cout << "  voyabon handoff cancel <project-path> <id> --token TOKEN [--note TEXT]\n";
    std::cout << "                                                   Advance or close a handoff\n";
    std::cout << "  voyabon skills list [--project PATH] [--root PATH]\n";
    std::cout << "                                                   List Agent Skills\n";
    std::cout << "  voyabon skills get <name> [--project PATH] [--root PATH]\n";
    std::cout << "                                                   Show one Agent Skill\n";
    std::cout << "  voyabon skills validate [--project PATH] [--root PATH]\n";
    std::cout << "                                                   Validate all visible skills\n";
    std::cout << "  voyabon eval list <suite.json>                   List eval tasks\n";
    std::cout << "  voyabon eval run <suite.json> [--transcripts PATH]\n";
    std::cout << "                                                   [--project PATH] "
                 "[--skills-root PATH]\n";
    std::cout << "                                                   Run transcript-based evals\n";
    std::cout << "  voyabon code search <project-path> [--query TEXT]\n";
    std::cout << "                                                   [--kinds methods,schemas,docs]\n";
    std::cout << "                                                   [--limit N] [--docs PATH]\n";
    std::cout << "                                                   Search the API manifest and docs\n";
    std::cout << "  voyabon code sdk [--format js|ts]                Generate the code-mode SDK\n";
    std::cout << "  voyabon code run <project-path> (--script TEXT | --script-file PATH)\n";
    std::cout << "                                                   --token TOKEN\n";
    std::cout << "                                                   [--socket PATH]\n";
    std::cout << "                                                   [--max-calls N] "
                 "[--timeout-ms N]\n";
    std::cout << "                                                   Execute a scoped code-mode "
                 "script\n";
    std::cout << "  voyabon --help                                   Show this help\n";
}

nlohmann::json errorOutput(const voyabon::api::ApiError& error) {
    nlohmann::json output = nlohmann::json::object();
    output["valid"] = false;
    output["errors"] = error.toJSON()["errors"];
    return output;
}

int schemaCommand(const std::string& kind) {
    voyabon::api::Client client(".");
    auto schema = client.schema(kind);
    if (!schema.has_value()) {
        std::cout << "error: " << schema.error().firstMessage() << "\n";
        return 2;
    }
    std::cout << schema->dump(2) << std::endl;
    return 0;
}

int validateCommand(const std::string& projectPath) {
    voyabon::api::Client client(projectPath);
    const auto summary = client.inspect();

    nlohmann::json output = nlohmann::json::object();
    output["valid"] = summary.valid;
    output["errors"] = nlohmann::json::array();
    for (const auto& error : summary.errors)
        output["errors"].push_back(error.toJSON());
    std::cout << output.dump(2) << std::endl;
    return summary.valid ? 0 : 1;
}

int initCommand(const std::string& directory, const std::string& name) {
    auto result = voyabon::api::initProject(directory, name);
    if (!result.has_value()) {
        std::cout << errorOutput(result.error()).dump(2) << std::endl;
        return 1;
    }
    std::cout << result->toJSON().dump(2) << std::endl;
    return 0;
}

int compileCommand(const std::string& projectPath) {
    voyabon::api::Client client(projectPath);
    auto result = client.compile();
    if (!result.has_value()) {
        std::cout << errorOutput(result.error()).dump(2) << std::endl;
        return 1;
    }
    std::cout << result->toJSON().dump(2) << std::endl;
    return result->valid ? 0 : 1;
}

int checkCommand(const std::string& projectPath, bool compile, bool simulate) {
    voyabon::api::Client client(projectPath);
    voyabon::agent::CheckOptions options;
    options.compile = compile;
    options.simulate = simulate;

    auto report = client.check(options);
    if (!report.has_value()) {
        std::cout << errorOutput(report.error()).dump(2) << std::endl;
        return 1;
    }
    std::cout << report->toJSON().dump(2) << std::endl;
    return report->ok ? 0 : 1;
}

int runCommand(const std::string& projectPath) {
    voyabon::api::Client client(projectPath);
    auto summary = client.run();
    if (!summary.has_value()) {
        std::cout << errorOutput(summary.error()).dump(2) << std::endl;
        return 1;
    }
    std::cout << summary->toJSON().dump(2) << std::endl;
    return summary->ok ? 0 : 1;
}

std::filesystem::path defaultPlayerBinary() {
    auto executable = voyabon::platform::currentExecutablePath();
    if (!executable.has_value()) return {};
    const std::filesystem::path directory = executable->parent_path();
    const std::string filename = "voyabon-player" + executable->extension().string();
    const std::vector<std::filesystem::path> candidates = {
        directory / filename,
        directory.parent_path() / "player" / filename,
    };
    std::error_code error;
    for (const auto& candidate : candidates) {
        if (std::filesystem::is_regular_file(candidate, error) && !error) return candidate;
        error.clear();
    }
    return candidates.front();
}

int buildCommand(const std::string& projectPath, const std::string& playerPath) {
    voyabon::api::Client client(projectPath);
    voyabon::api::PackageOptions options;
    options.outputRoot = "build";
    options.playerBinary = playerPath.empty()
                               ? defaultPlayerBinary()
                               : std::filesystem::path(playerPath);
    auto result = client.buildPackage(options);
    if (!result.has_value()) {
        std::cout << errorOutput(result.error()).dump(2) << std::endl;
        return 1;
    }
    nlohmann::json output = result->toJSON();
    output["valid"] = true;
    std::cout << output.dump(2) << std::endl;
    return 0;
}

std::string defaultLogPath() {
    return "replays.jsonl";
}

int archiveCommand(const std::string& projectPath, const std::string& logPath) {
    voyabon::api::Client client(projectPath);
    auto outcome = client.archive(logPath);
    if (!outcome.has_value()) {
        std::cout << errorOutput(outcome.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json output = nlohmann::json::object();
    output["valid"] = outcome->summary.ok;
    output["match_id"] = outcome->matchId;
    output["archive"] = logPath;
    if (!outcome->summary.ok) {
        output["errors"] = nlohmann::json::array({outcome->summary.error.toJSON()});
    } else {
        output["winner"] = outcome->summary.winner;
        output["reason"] = outcome->summary.reason;
        output["turn_count"] = outcome->summary.state.tickCount;
    }
    std::cout << output.dump(2) << std::endl;
    return outcome->summary.ok ? 0 : 1;
}

int replayCommand(const std::string& logPath, const std::string& projectPath,
                  const std::string& matchId, std::uint64_t toTick) {
    voyabon::api::Client client(projectPath);
    auto state = client.replay(logPath, matchId, toTick);
    if (!state.has_value()) {
        std::cout << errorOutput(state.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json output = nlohmann::json::object();
    output["valid"] = true;
    output["match_id"] = matchId;
    output["to_tick"] = toTick;
    output["state"] = state->toJSON();
    std::cout << output.dump(2) << std::endl;
    return 0;
}

int replayVerifyCommand(const std::string& logPath, const std::string& projectPath,
                        const std::string& matchId) {
    voyabon::api::Client client(projectPath);
    auto diagnosis = client.diagnoseReplay(logPath, matchId);
    if (!diagnosis.has_value()) {
        std::cout << errorOutput(diagnosis.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json output = diagnosis->toJSON();
    output["valid"] = diagnosis->ok;
    output["project"] = projectPath;
    output["log"] = logPath;
    std::cout << output.dump(2) << std::endl;
    return diagnosis->ok ? 0 : 1;
}

int replayDiffCommand(const std::string& logPath, const std::string& otherLogPath,
                      const std::string& projectPath, const std::string& matchId,
                      const std::string& otherMatchId) {
    voyabon::api::Client client(projectPath);
    auto diagnosis = client.diagnoseReplay(logPath, matchId, otherLogPath, otherMatchId);
    if (!diagnosis.has_value()) {
        std::cout << errorOutput(diagnosis.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json output = diagnosis->toJSON();
    output["valid"] = diagnosis->ok;
    output["project"] = projectPath;
    output["log"] = logPath;
    output["other_log"] = otherLogPath;
    std::cout << output.dump(2) << std::endl;
    return diagnosis->ok ? 0 : 1;
}

int simulateCommand(const std::string& projectPath, std::uint32_t matches, std::uint32_t jobs,
                    const std::string& logPath) {
    voyabon::api::Client client(projectPath);
    const auto logOption =
        logPath.empty() ? std::nullopt : std::optional<std::filesystem::path>(logPath);

    auto started = std::chrono::steady_clock::now();
    auto result = client.simulate(matches, jobs, std::nullopt, logOption);
    auto elapsed = std::chrono::steady_clock::now() - started;

    if (!result.has_value()) {
        std::cout << errorOutput(result.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json output = result->toJSON();
    output["valid"] = result->allOk;
    std::cout << output.dump(2) << std::endl;

    const double seconds = std::chrono::duration<double>(elapsed).count();
    if (result->matches > 0 && seconds > 0.0) {
        std::cerr << "throughput: " << (result->matches / seconds) << " matches/sec "
                  << "(" << result->totalActions << " actions in " << seconds << "s)" << std::endl;
    }
    return result->allOk ? 0 : 1;
}

int balanceCommand(const std::string& projectPath, std::uint32_t matches, std::uint32_t jobs,
                   const std::string& baselinePath, const std::string& reportPath,
                   const std::string& logPath) {
    voyabon::api::Client client(projectPath);
    const auto logOption =
        logPath.empty() ? std::nullopt : std::optional<std::filesystem::path>(logPath);

    auto report = client.balance(matches, jobs, std::nullopt, logOption);
    if (!report.has_value()) {
        std::cout << errorOutput(report.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json output = report->toJSON();
    if (!baselinePath.empty()) {
        auto baseline = voyabon::balance::readBalanceReport(baselinePath);
        if (!baseline.has_value()) {
            std::cout << errorOutput(voyabon::api::ApiError(baseline.error())).dump(2)
                      << std::endl;
            return 1;
        }
        output["comparison"] = voyabon::balance::compareBalance(*baseline, *report).toJSON();
    }
    if (!reportPath.empty()) {
        auto wrote = voyabon::balance::writeBalanceReport(reportPath, *report);
        if (!wrote.has_value()) {
            std::cout << errorOutput(voyabon::api::ApiError(wrote.error())).dump(2)
                      << std::endl;
            return 1;
        }
        output["report"] = reportPath;
    }

    std::cout << output.dump(2) << std::endl;
    return report->allOk ? 0 : 1;
}

int matchupCommand(const std::string& projectPath, const voyabon::balance::MatchupOptions& options,
                   const std::string& reportPath) {
    voyabon::api::Client client(projectPath);
    auto report = client.matchup(options);
    if (!report.has_value()) {
        std::cout << errorOutput(report.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json output = report->toJSON();
    if (!reportPath.empty()) {
        auto wrote = voyabon::balance::writeMatchupReport(reportPath, *report);
        if (!wrote.has_value()) {
            std::cout << errorOutput(voyabon::api::ApiError(wrote.error())).dump(2)
                      << std::endl;
            return 1;
        }
        output["report"] = reportPath;
    }

    std::cout << output.dump(2) << std::endl;
    return report->allOk ? 0 : 1;
}

int sensitivityCommand(const std::string& projectPath, std::uint32_t matches, std::uint32_t jobs,
                       const std::vector<std::string>& cardIds) {
    voyabon::api::Client client(projectPath);
    auto report = client.sensitivity(matches, jobs, cardIds);
    if (!report.has_value()) {
        std::cout << errorOutput(report.error()).dump(2) << std::endl;
        return 1;
    }
    std::cout << report->toJSON().dump(2) << std::endl;
    return report->allOk ? 0 : 1;
}

int indexCommand(const std::string& projectPath) {
    voyabon::api::Client client(projectPath);
    auto index = client.projectIndex();
    if (!index.has_value()) {
        std::cout << errorOutput(index.error()).dump(2) << std::endl;
        return 1;
    }
    std::cout << index->toJSON().dump(2) << std::endl;
    return index->ok() ? 0 : 1;
}

std::vector<std::string> splitTags(const std::string& text) {
    std::vector<std::string> tags;
    std::string current;
    for (const char c : text) {
        if (c == ',') {
            if (!current.empty()) tags.push_back(current);
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    if (!current.empty()) tags.push_back(current);
    return tags;
}

bool parseUint32(const std::string& text, std::uint32_t& value) {
    std::uint32_t parsed = 0;
    const auto [end, error] =
        std::from_chars(text.data(), text.data() + text.size(), parsed);
    if (error != std::errc{} || end != text.data() + text.size()) return false;
    value = parsed;
    return true;
}

bool parseUint64(const std::string& text, std::uint64_t& value) {
    std::uint64_t parsed = 0;
    const auto [end, error] =
        std::from_chars(text.data(), text.data() + text.size(), parsed);
    if (error != std::errc{} || end != text.data() + text.size()) return false;
    value = parsed;
    return true;
}

std::optional<nlohmann::json> readJsonFile(const std::string& path, std::string& error) {
    std::error_code fileError;
    const auto size = std::filesystem::file_size(path, fileError);
    if (fileError || size > 16ull * 1024ull * 1024ull) {
        error = fileError ? "cannot stat JSON file: " + path
                          : "JSON file exceeds the 16 MiB limit: " + path;
        return std::nullopt;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        error = "cannot open JSON file: " + path;
        return std::nullopt;
    }
    try {
        nlohmann::json json;
        in >> json;
        return json;
    } catch (const std::exception& exception) {
        error = std::string("invalid JSON in ") + path + ": " + exception.what();
        return std::nullopt;
    }
}

std::optional<voyabon::api::CardTemplate> readTemplateFile(const std::string& path,
                                                           std::string& error) {
    std::error_code fileError;
    const auto size = std::filesystem::file_size(path, fileError);
    if (fileError || size > 8ull * 1024ull * 1024ull) {
        error = fileError ? "cannot stat template file: " + path
                          : "template file exceeds the 8 MiB limit";
        return std::nullopt;
    }
    std::ifstream in(path);
    if (!in.is_open()) {
        error = "cannot open template file: " + path;
        return std::nullopt;
    }
    nlohmann::json json;
    try {
        in >> json;
    } catch (const std::exception& exception) {
        error = std::string("invalid template JSON: ") + exception.what();
        return std::nullopt;
    }
    auto parsed = voyabon::api::CardTemplate::fromJSON(json);
    if (!parsed.has_value()) {
        error = parsed.error().message;
        return std::nullopt;
    }
    return *parsed;
}

int templateCommand(const std::string& projectPath, const std::string& subcommand,
                    const std::map<std::string, std::string>& values, bool force,
                    const std::vector<std::string>& allowedOptions) {
    for (const auto& [key, value] : values) {
        (void)value;
        bool allowed = false;
        for (const auto& name : allowedOptions) {
            if (key == name) {
                allowed = true;
                break;
            }
        }
        if (!allowed) {
            std::cout << "error: unknown template option '--" << key << "'\n";
            return 2;
        }
    }

    voyabon::api::Client client(projectPath);
    const auto valueFor = [&](const std::string& key) -> std::optional<std::string> {
        auto it = values.find(key);
        if (it == values.end()) return std::nullopt;
        return it->second;
    };

    if (subcommand == "list") {
        auto templates = client.listTemplates();
        if (!templates.has_value()) {
            std::cout << errorOutput(templates.error()).dump(2) << std::endl;
            return 1;
        }
        nlohmann::json output{{"valid", true}, {"templates", nlohmann::json::array()}};
        for (const auto& view : *templates)
            output["templates"].push_back(view.toJSON());
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    const auto id = valueFor("id");
    if ((subcommand == "get" || subcommand == "delete" || subcommand == "references") &&
        (!id.has_value() || id->empty())) {
        std::cout << "error: template " << subcommand << " requires --id\n";
        return 2;
    }

    if (subcommand == "get") {
        auto cardTemplate = client.getTemplate(*id);
        if (!cardTemplate.has_value()) {
            std::cout << errorOutput(cardTemplate.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true}, {"template", cardTemplate->toJSON()}}.dump(2)
                  << std::endl;
        return 0;
    }

    if (subcommand == "create" || subcommand == "update") {
        auto file = valueFor("file");
        if (!file.has_value() || file->empty()) {
            std::cout << "error: template " << subcommand << " requires --file\n";
            return 2;
        }
        std::string error;
        auto parsed = readTemplateFile(*file, error);
        if (!parsed.has_value()) {
            std::cout
                << errorOutput(voyabon::api::ApiError::make("invalid-template", error)).dump(2)
                << std::endl;
            return 1;
        }
        if (subcommand == "create") {
            auto created = client.createTemplate(*parsed);
            if (!created.has_value()) {
                std::cout << errorOutput(created.error()).dump(2) << std::endl;
                return 1;
            }
            std::cout << nlohmann::json{{"valid", true}, {"template", created->toJSON()}}.dump(2)
                      << std::endl;
        } else {
            auto updated = client.updateTemplate(*parsed, valueFor("etag"));
            if (!updated.has_value()) {
                std::cout << errorOutput(updated.error()).dump(2) << std::endl;
                return 1;
            }
            std::cout << nlohmann::json{{"valid", true}, {"template", updated->toJSON()}}.dump(2)
                      << std::endl;
        }
        return 0;
    }

    if (subcommand == "delete") {
        auto removed = client.deleteTemplate(*id, force, valueFor("etag"));
        if (!removed.has_value()) {
            std::cout << errorOutput(removed.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true}, {"deleted", *id}}.dump(2) << std::endl;
        return 0;
    }

    if (subcommand == "references") {
        auto references = client.templateReferences(*id);
        if (!references.has_value()) {
            std::cout << errorOutput(references.error()).dump(2) << std::endl;
            return 1;
        }
        nlohmann::json output{
            {"valid", true}, {"id", *id}, {"references", nlohmann::json::array()}};
        for (const auto& reference : *references) {
            output["references"].push_back(reference.toJSON());
        }
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    std::cout << "error: unknown template subcommand '" << subcommand << "'\n";
    printUsage();
    return 2;
}

int assetCommand(const std::string& projectPath, const std::string& subcommand,
                 const std::map<std::string, std::string>& values, bool force,
                 const std::vector<std::string>& allowedOptions) {
    for (const auto& [key, value] : values) {
        (void)value;
        bool allowed = false;
        for (const auto& name : allowedOptions) {
            if (key == name) {
                allowed = true;
                break;
            }
        }
        if (!allowed) {
            std::cout << "error: unknown asset option '--" << key << "'\n";
            return 2;
        }
    }

    voyabon::api::Client client(projectPath);
    const auto valueFor = [&](const std::string& key) -> std::optional<std::string> {
        auto it = values.find(key);
        if (it == values.end()) return std::nullopt;
        return it->second;
    };

    if (subcommand == "list") {
        auto assets = client.listAssets();
        if (!assets.has_value()) {
            std::cout << errorOutput(assets.error()).dump(2) << std::endl;
            return 1;
        }
        nlohmann::json output{{"valid", true}, {"assets", nlohmann::json::array()}};
        for (const auto& view : *assets)
            output["assets"].push_back(view.toJSON());
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    const auto id = valueFor("id");
    if (!id.has_value() || id->empty()) {
        std::cout << "error: asset " << subcommand << " requires --id\n";
        return 2;
    }

    if (subcommand == "get") {
        auto asset = client.getAsset(*id);
        if (!asset.has_value()) {
            std::cout << errorOutput(asset.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true}, {"asset", asset->toJSON()}}.dump(2)
                  << std::endl;
        return 0;
    }

    if (subcommand == "import") {
        auto source = valueFor("source");
        if (!source.has_value() || source->empty()) {
            std::cout << "error: asset import requires --source\n";
            return 2;
        }
        voyabon::api::AssetImportOptions options;
        if (id.has_value()) options.id = *id;
        if (auto tags = valueFor("tags"); tags.has_value()) options.tags = splitTags(*tags);
        if (auto license = valueFor("license"); license.has_value()) options.license = *license;
        if (auto note = valueFor("source-note"); note.has_value()) options.source = *note;
        auto asset = client.importAsset(*source, options);
        if (!asset.has_value()) {
            std::cout << errorOutput(asset.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true}, {"asset", asset->toJSON()}}.dump(2)
                  << std::endl;
        return 0;
    }

    if (subcommand == "update") {
        voyabon::api::AssetMetadataPatch patch;
        if (auto tags = valueFor("tags"); tags.has_value()) patch.tags = splitTags(*tags);
        if (auto license = valueFor("license"); license.has_value()) patch.license = *license;
        if (auto note = valueFor("source-note"); note.has_value()) patch.source = *note;
        auto asset = client.updateAsset(*id, patch, valueFor("etag"));
        if (!asset.has_value()) {
            std::cout << errorOutput(asset.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true}, {"asset", asset->toJSON()}}.dump(2)
                  << std::endl;
        return 0;
    }

    if (subcommand == "reimport") {
        auto source = valueFor("source");
        if (!source.has_value() || source->empty()) {
            std::cout << "error: asset reimport requires --source\n";
            return 2;
        }
        auto asset = client.reimportAsset(*id, *source, valueFor("etag"));
        if (!asset.has_value()) {
            std::cout << errorOutput(asset.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true}, {"asset", asset->toJSON()}}.dump(2)
                  << std::endl;
        return 0;
    }

    if (subcommand == "delete") {
        auto removed = client.deleteAsset(*id, force, valueFor("etag"));
        if (!removed.has_value()) {
            std::cout << errorOutput(removed.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true}, {"deleted", *id}}.dump(2) << std::endl;
        return 0;
    }

    if (subcommand == "references") {
        auto references = client.assetReferences(*id);
        if (!references.has_value()) {
            std::cout << errorOutput(references.error()).dump(2) << std::endl;
            return 1;
        }
        nlohmann::json output{
            {"valid", true}, {"id", *id}, {"references", nlohmann::json::array()}};
        for (const auto& reference : *references) {
            output["references"].push_back(reference.toJSON());
        }
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    if (subcommand == "thumbnail") {
        std::uint32_t size = 128;
        if (auto sizeText = valueFor("size");
            sizeText.has_value() && !parseUint32(*sizeText, size)) {
            std::cout << "error: --size must be an integer\n";
            return 2;
        }
        auto thumbnail = client.thumbnail(*id, size);
        if (!thumbnail.has_value()) {
            std::cout << errorOutput(thumbnail.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true}, {"thumbnail", thumbnail->toJSON()}}.dump(2)
                  << std::endl;
        return 0;
    }

    std::cout << "error: unknown asset subcommand '" << subcommand << "'\n";
    printUsage();
    return 2;
}

nlohmann::json serviceErrorOutput(const voyabon::service::ServiceError& error) {
    return nlohmann::json{{"valid", false}, {"error", error.toJSON()}};
}

std::filesystem::path stateDirFor(const std::map<std::string, std::string>& values) {
    const auto found = values.find("state-dir");
    return found == values.end() ? std::filesystem::path{} : std::filesystem::path(found->second);
}

int tokenCommand(const std::string& projectPath, const std::string& subcommand,
                 const std::map<std::string, std::string>& values) {
    auto loaded = voyabon::service::TokenStore::load(projectPath, stateDirFor(values));
    if (!loaded.has_value()) {
        std::cout << serviceErrorOutput(loaded.error()).dump(2) << std::endl;
        return 1;
    }
    auto& store = *loaded;

    if (subcommand == "create") {
        const auto nameIt = values.find("name");
        const std::string name = nameIt == values.end() ? "token" : nameIt->second;
        const auto roleIt = values.find("role");
        const auto scopesIt = values.find("scopes");
        if (roleIt != values.end() && scopesIt != values.end()) {
            std::cout << "error: use either --role or --scopes, not both\n";
            return 2;
        }

        std::vector<voyabon::service::Scope> scopes;
        voyabon::service::ApprovalMode approval = voyabon::service::ApprovalMode::Auto;
        std::string role;
        if (roleIt != values.end()) {
            const auto preset = voyabon::service::RolePreset::find(roleIt->second);
            if (!preset.has_value()) {
                std::cout << "error: unknown role '" << roleIt->second
                          << "' (artist, designer, coder, agent, admin)\n";
                return 2;
            }
            scopes = preset->scopes;
            approval = preset->approval;
            role = preset->name;
        } else if (scopesIt != values.end()) {
            for (const auto& text : splitTags(scopesIt->second)) {
                const auto scope = voyabon::service::scopeFromString(text);
                if (!scope.has_value()) {
                    std::cout << "error: unknown scope '" << text
                              << "' (read, write, simulate, admin)\n";
                    return 2;
                }
                scopes.push_back(*scope);
            }
            if (scopes.empty()) {
                std::cout << "error: --scopes requires at least one scope\n";
                return 2;
            }
        } else {
            std::cout << "error: token create requires --role or --scopes\n";
            return 2;
        }

        if (const auto approvalIt = values.find("approval"); approvalIt != values.end()) {
            const auto parsed = voyabon::service::approvalFromString(approvalIt->second);
            if (!parsed.has_value()) {
                std::cout << "error: --approval must be auto or queue\n";
                return 2;
            }
            approval = *parsed;
        }

        auto token = store.create(name, scopes, approval, role);
        if (!token.has_value()) {
            std::cout << serviceErrorOutput(token.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true},
                                    {"token", token->toJSON(true)},
                                    {"store", store.path().string()}}
                         .dump(2)
                  << std::endl;
        return 0;
    }

    if (subcommand == "list") {
        auto tokens = store.tokens();
        std::sort(tokens.begin(), tokens.end(),
                  [](const auto& a, const auto& b) { return a.id < b.id; });
        nlohmann::json output{{"valid", true},
                              {"project", store.projectPath().string()},
                              {"store", store.path().string()},
                              {"tokens", nlohmann::json::array()}};
        for (const auto& token : tokens) output["tokens"].push_back(token.toJSON(false));
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    if (subcommand == "revoke") {
        const auto idIt = values.find("id");
        if (idIt == values.end() || idIt->second.empty()) {
            std::cout << "error: token revoke requires --id\n";
            return 2;
        }
        auto revoked = store.revoke(idIt->second);
        if (!revoked.has_value()) {
            std::cout << serviceErrorOutput(revoked.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true}, {"id", idIt->second}, {"revoked", true}}
                         .dump(2)
                  << std::endl;
        return 0;
    }

    std::cout << "error: unknown token subcommand '" << subcommand << "'\n";
    printUsage();
    return 2;
}

struct ServiceEndpoint {
    std::filesystem::path socket;
    std::string host;
    std::uint16_t port = 0;
    bool valid = true;
};

ServiceEndpoint endpointFor(const std::string& projectPath,
                            const std::map<std::string, std::string>& values) {
    ServiceEndpoint endpoint;
    if (const auto socketIt = values.find("socket"); socketIt != values.end()) {
        endpoint.socket = socketIt->second;
        return endpoint;
    }
    if (const auto listenIt = values.find("listen"); listenIt != values.end()) {
        const std::string text = listenIt->second;
        const auto colon = text.rfind(':');
        const std::string portText =
            colon == std::string::npos ? text : text.substr(colon + 1);
        std::uint32_t port = 0;
        if (!parseUint32(portText, port) || port == 0 || port > 65535) {
            endpoint.valid = false;
            return endpoint;
        }
        endpoint.host = colon == std::string::npos ? "127.0.0.1" : text.substr(0, colon);
        endpoint.port = static_cast<std::uint16_t>(port);
        return endpoint;
    }
    endpoint.socket = voyabon::service::defaultSocketPath(projectPath);
    return endpoint;
}

int serviceCommand(const std::string& projectPath, const std::string& subcommand,
                   const std::map<std::string, std::string>& values) {
    if (subcommand == "manifest") {
        std::cout << voyabon::service::serviceManifest().dump(2) << std::endl;
        return 0;
    }
    if (subcommand == "socket") {
        auto endpoint = endpointFor(projectPath, values);
        if (!endpoint.valid) {
            std::cout << "error: --listen must be HOST:PORT with a valid port\n";
            return 2;
        }
        if (!endpoint.host.empty()) {
            std::cout << "error: service socket reports a Unix socket; use --socket\n";
            return 2;
        }
        std::cout << nlohmann::json{{"valid", true},
                                    {"socket", endpoint.socket.string()},
                                    {"project", projectPath}}
                         .dump(2)
                  << std::endl;
        return 0;
    }
    if (subcommand != "status" && subcommand != "shutdown" && subcommand != "call") {
        std::cout << "error: unknown service subcommand '" << subcommand << "'\n";
        printUsage();
        return 2;
    }

    std::string token;
    if (const auto tokenIt = values.find("token"); tokenIt != values.end()) {
        token = tokenIt->second;
    } else if (const char* env = std::getenv("VOYABON_TOKEN"); env != nullptr) {
        token = env;
    }
    if (token.empty()) {
        std::cout << "error: service " << subcommand
                  << " requires --token or VOYABON_TOKEN\n";
        return 2;
    }

    const auto endpoint = endpointFor(projectPath, values);
    if (!endpoint.valid) {
        std::cout << "error: --listen must be HOST:PORT with a valid port\n";
        return 2;
    }
    voyabon::service::ClientOptions options;
    options.socketPath = endpoint.socket;
    options.host = endpoint.host;
    options.port = endpoint.port;
    voyabon::service::Client client(options);
    auto connected = client.connect();
    if (!connected.has_value()) {
        std::cout << serviceErrorOutput(connected.error()).dump(2) << std::endl;
        return 1;
    }
    auto hello = client.hello(token, "voyabon-cli");
    if (!hello.has_value()) {
        std::cout << serviceErrorOutput(hello.error()).dump(2) << std::endl;
        return 1;
    }

    if (subcommand == "call") {
        const auto methodIt = values.find("method");
        if (methodIt == values.end() || methodIt->second.empty()) {
            std::cout << "error: service call requires --method NAME\n";
            return 2;
        }
        std::string paramsText = "{}";
        if (const auto paramsIt = values.find("params"); paramsIt != values.end()) {
            paramsText = paramsIt->second;
        }
        if (const auto fileIt = values.find("params-file"); fileIt != values.end()) {
            std::ifstream in(fileIt->second);
            if (!in.is_open()) {
                std::cout << "error: cannot read --params-file '" << fileIt->second << "'\n";
                return 2;
            }
            paramsText.assign(std::istreambuf_iterator<char>(in),
                              std::istreambuf_iterator<char>());
        }
        nlohmann::json params;
        try {
            params = nlohmann::json::parse(paramsText);
        } catch (const std::exception&) {
            std::cout << "error: --params must be a JSON object\n";
            return 2;
        }
        if (!params.is_object()) {
            std::cout << "error: --params must be a JSON object\n";
            return 2;
        }
        auto result = client.call(methodIt->second, params);
        if (!result.has_value()) {
            std::cout << serviceErrorOutput(result.error()).dump(2) << std::endl;
            return 1;
        }
        nlohmann::json output = *result;
        output["command_ok"] = true;
        output["method"] = methodIt->second;
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    if (subcommand == "status") {
        auto status = client.status();
        if (!status.has_value()) {
            std::cout << serviceErrorOutput(status.error()).dump(2) << std::endl;
            return 1;
        }
        nlohmann::json output = *status;
        output["valid"] = true;
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    auto stopped = client.shutdown();
    if (!stopped.has_value()) {
        std::cout << serviceErrorOutput(stopped.error()).dump(2) << std::endl;
        return 1;
    }
    std::cout << nlohmann::json{{"valid", true}, {"stopping", true}}.dump(2) << std::endl;
    return 0;
}

int approvalCommand(const std::string& projectPath, const std::string& subcommand,
                    const std::string& id,
                    const std::map<std::string, std::string>& values) {
    if (subcommand != "list" && subcommand != "get" && subcommand != "approve" &&
        subcommand != "reject") {
        std::cout << "error: unknown approval subcommand '" << subcommand << "'\n";
        printUsage();
        return 2;
    }
    if (subcommand != "list" && id.empty()) {
        std::cout << "error: approval " << subcommand << " requires an approval id\n";
        printUsage();
        return 2;
    }
    if (subcommand == "list" && !id.empty()) {
        std::cout << "error: approval list does not take an approval id\n";
        printUsage();
        return 2;
    }

    std::string token;
    if (const auto tokenIt = values.find("token"); tokenIt != values.end()) {
        token = tokenIt->second;
    } else if (const char* env = std::getenv("VOYABON_TOKEN"); env != nullptr) {
        token = env;
    }
    if (token.empty()) {
        std::cout << "error: approval " << subcommand
                  << " requires --token or VOYABON_TOKEN\n";
        return 2;
    }

    const auto endpoint = endpointFor(projectPath, values);
    if (!endpoint.valid) {
        std::cout << "error: --listen must be HOST:PORT with a valid port\n";
        return 2;
    }
    voyabon::service::ClientOptions options;
    options.socketPath = endpoint.socket;
    options.host = endpoint.host;
    options.port = endpoint.port;
    voyabon::service::Client client(options);
    auto connected = client.connect();
    if (!connected.has_value()) {
        std::cout << serviceErrorOutput(connected.error()).dump(2) << std::endl;
        return 1;
    }
    auto hello = client.hello(token, "voyabon-cli");
    if (!hello.has_value()) {
        std::cout << serviceErrorOutput(hello.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json params = nlohmann::json::object();
    if (subcommand == "list") {
        params["state"] = values.contains("state") ? values.at("state") : "all";
        if (values.contains("limit")) {
            std::uint32_t limit = 0;
            if (!parseUint32(values.at("limit"), limit) || limit == 0 || limit > 100) {
                std::cout << "error: --limit must be in [1, 100]\n";
                return 2;
            }
            params["limit"] = limit;
        }
    } else {
        params["id"] = id;
        if (subcommand == "reject" && values.contains("reason")) {
            params["reason"] = values.at("reason");
        }
    }

    const std::string method = "approval." + subcommand;
    auto result = client.call(method, params);
    if (!result.has_value()) {
        std::cout << serviceErrorOutput(result.error()).dump(2) << std::endl;
        return 1;
    }
    nlohmann::json output = *result;
    const bool executionFailed =
        subcommand == "approve" && output.contains("approval") &&
        output.at("approval").is_object() &&
        output.at("approval").value("state", "") == "failed";
    output["valid"] = !executionFailed;
    std::cout << output.dump(2) << std::endl;
    return executionFailed ? 1 : 0;
}

int handoffCommand(const std::string& projectPath, const std::string& subcommand,
                   const std::string& id,
                   const std::map<std::string, std::string>& values) {
    static const std::set<std::string> kSubcommands = {
        "list", "get", "create", "accept", "decline", "complete", "cancel"};
    if (kSubcommands.find(subcommand) == kSubcommands.end()) {
        std::cout << "error: unknown handoff subcommand '" << subcommand << "'\n";
        printUsage();
        return 2;
    }
    const bool wantsPositionalId =
        subcommand == "get" || subcommand == "accept" || subcommand == "decline" ||
        subcommand == "complete" || subcommand == "cancel";
    if (wantsPositionalId && id.empty()) {
        std::cout << "error: handoff " << subcommand << " requires a handoff id\n";
        printUsage();
        return 2;
    }
    if (!wantsPositionalId && !id.empty()) {
        std::cout << "error: handoff " << subcommand << " does not take a handoff id\n";
        printUsage();
        return 2;
    }

    std::set<std::string> allowed = {"token", "socket", "listen"};
    if (subcommand == "list") {
        allowed.insert({"state", "to-role", "mine", "path", "asset", "limit", "before"});
    } else if (subcommand == "create") {
        allowed.insert({"kind", "id", "to-role", "note", "etag"});
    } else if (subcommand == "accept" || subcommand == "decline" ||
               subcommand == "complete") {
        allowed.insert({"note", "force"});
    } else if (subcommand == "cancel") {
        allowed.insert("note");
    }
    for (const auto& [key, value] : values) {
        (void)value;
        if (allowed.find(key) == allowed.end()) {
            std::cout << "error: unknown handoff option '--" << key << "'\n";
            return 2;
        }
    }
    if (subcommand == "list" && values.contains("path") && values.contains("asset")) {
        std::cout << "error: handoff list accepts either --path or --asset, not both\n";
        return 2;
    }
    if (subcommand == "create") {
        if (!values.contains("kind") || !values.contains("id") ||
            !values.contains("to-role")) {
            std::cout << "error: handoff create requires --kind, --id, and --to-role\n";
            return 2;
        }
    }

    std::string token;
    if (const auto tokenIt = values.find("token"); tokenIt != values.end()) {
        token = tokenIt->second;
    } else if (const char* env = std::getenv("VOYABON_TOKEN"); env != nullptr) {
        token = env;
    }
    if (token.empty()) {
        std::cout << "error: handoff " << subcommand
                  << " requires --token or VOYABON_TOKEN\n";
        return 2;
    }

    const auto endpoint = endpointFor(projectPath, values);
    if (!endpoint.valid) {
        std::cout << "error: --listen must be HOST:PORT with a valid port\n";
        return 2;
    }
    voyabon::service::ClientOptions options;
    options.socketPath = endpoint.socket;
    options.host = endpoint.host;
    options.port = endpoint.port;
    voyabon::service::Client client(options);
    auto connected = client.connect();
    if (!connected.has_value()) {
        std::cout << serviceErrorOutput(connected.error()).dump(2) << std::endl;
        return 1;
    }
    auto hello = client.hello(token, "voyabon-cli");
    if (!hello.has_value()) {
        std::cout << serviceErrorOutput(hello.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json params = nlohmann::json::object();
    if (subcommand == "list") {
        params["state"] = values.contains("state") ? values.at("state") : "all";
        if (values.contains("to-role")) params["to_role"] = values.at("to-role");
        if (values.contains("mine")) params["mine"] = true;
        if (values.contains("path")) params["path"] = values.at("path");
        if (values.contains("asset")) params["asset"] = values.at("asset");
        if (values.contains("limit")) {
            std::uint32_t limit = 0;
            if (!parseUint32(values.at("limit"), limit) || limit == 0 || limit > 500) {
                std::cout << "error: --limit must be in [1, 500]\n";
                return 2;
            }
            params["limit"] = limit;
        }
        if (values.contains("before")) {
            std::uint64_t before = 0;
            if (!parseUint64(values.at("before"), before) || before == 0) {
                std::cout << "error: --before must be a positive integer\n";
                return 2;
            }
            params["before"] = before;
        }
    } else if (subcommand == "create") {
        params["kind"] = values.at("kind");
        params["id"] = values.at("id");
        params["to_role"] = values.at("to-role");
        if (values.contains("note")) params["note"] = values.at("note");
        if (values.contains("etag")) params["etag"] = values.at("etag");
    } else {
        params["id"] = id;
        if (values.contains("note")) params["note"] = values.at("note");
        if (values.contains("force")) params["force"] = true;
    }

    const std::string method = "handoff." + subcommand;
    auto result = client.call(method, params);
    if (!result.has_value()) {
        std::cout << serviceErrorOutput(result.error()).dump(2) << std::endl;
        return 1;
    }
    nlohmann::json output = *result;
    output["valid"] = true;
    std::cout << output.dump(2) << std::endl;
    return 0;
}

bool isSafeRelativePath(const std::string& value) {
    const std::filesystem::path path(value);
    if (path.empty() || path.is_absolute()) return false;
    for (const auto& part : path) {
        if (part == ".." || part == "." || part.empty()) return false;
    }
    return true;
}

std::string serviceTokenFor(const std::map<std::string, std::string>& values) {
    const auto found = values.find("token");
    if (found != values.end()) return found->second;
    if (const char* env = std::getenv("VOYABON_TOKEN"); env != nullptr) return env;
    return {};
}

int diffCommand(const std::string& projectPath,
                const std::map<std::string, std::string>& values) {
    const std::vector<std::string> allowed = {"token", "socket", "listen", "path", "from",
                                               "to", "left", "right", "format"};
    for (const auto& [key, unused] : values) {
        (void)unused;
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) {
            std::cout << "error: unknown diff option '--" << key << "'\n";
            return 2;
        }
    }
    const auto valueFor = [&](const std::string& key) -> std::optional<std::string> {
        const auto found = values.find(key);
        if (found == values.end()) return std::nullopt;
        return found->second;
    };
    const auto path = valueFor("path");
    const auto left = valueFor("left");
    const auto right = valueFor("right");
    if (path.has_value() == (left.has_value() || right.has_value())) {
        std::cout << "error: diff requires either --path or both --left and --right\n";
        return 2;
    }
    if (left.has_value() != right.has_value()) {
        std::cout << "error: diff requires both --left and --right\n";
        return 2;
    }
    const std::string format = valueFor("format").value_or("json");
    if (format != "json" && format != "text") {
        std::cout << "error: --format must be json or text\n";
        return 2;
    }
    const std::string token = serviceTokenFor(values);
    if (token.empty()) {
        std::cout << "error: diff requires --token or VOYABON_TOKEN\n";
        return 2;
    }
    const auto endpoint = endpointFor(projectPath, values);
    if (!endpoint.valid) {
        std::cout << "error: --listen must be HOST:PORT with a valid port\n";
        return 2;
    }
    voyabon::service::ClientOptions options;
    options.socketPath = endpoint.socket;
    options.host = endpoint.host;
    options.port = endpoint.port;
    voyabon::service::Client client(options);
    auto connected = client.connect();
    if (!connected.has_value()) {
        std::cout << serviceErrorOutput(connected.error()).dump(2) << std::endl;
        return 1;
    }
    auto hello = client.hello(token, "voyabon-cli");
    if (!hello.has_value()) {
        std::cout << serviceErrorOutput(hello.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json params = nlohmann::json::object();
    std::string method;
    if (path.has_value()) {
        method = "object.diff";
        params["path"] = *path;
        if (auto from = valueFor("from"); from.has_value()) params["from"] = *from;
        if (auto to = valueFor("to"); to.has_value()) params["to"] = *to;
    } else {
        method = "project.diff";
        params["left"] = *left;
        params["right"] = *right;
    }
    auto result = client.call(method, params);
    if (!result.has_value()) {
        std::cout << serviceErrorOutput(result.error()).dump(2) << std::endl;
        return 1;
    }

    if (format == "json") {
        nlohmann::json output = *result;
        output["valid"] = true;
        output["method"] = method;
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    std::cout << "changed: " << (result->value("changed", false) ? "true" : "false") << "\n";
    if (result->contains("lines") && result->at("lines").is_array()) {
        for (const auto& line : result->at("lines")) {
            const std::string op = line.value("op", std::string());
            const std::string text = line.value("text", std::string());
            if (op == "add") {
                std::cout << "+ " << text << "\n";
            } else if (op == "remove") {
                std::cout << "- " << text << "\n";
            } else {
                std::cout << "  " << text << "\n";
            }
        }
    }
    if (result->contains("json_changes") && result->at("json_changes").is_array()) {
        for (const auto& change : result->at("json_changes")) {
            std::cout << "~ " << change.value("op", std::string()) << " "
                      << change.value("path", std::string());
            if (change.contains("before")) std::cout << " before=" << change.at("before").dump();
            if (change.contains("after")) std::cout << " after=" << change.at("after").dump();
            std::cout << "\n";
        }
    }
    return 0;
}

int mergeCommand(const std::string& projectPath,
                 const std::map<std::string, std::string>& values) {
    const std::vector<std::string> allowed = {"base",    "local", "remote", "path",
                                               "token",   "socket", "listen"};
    for (const auto& [key, unused] : values) {
        (void)unused;
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) {
            std::cout << "error: unknown merge option '--" << key << "'\n";
            return 2;
        }
    }
    const auto valueFor = [&](const std::string& key) -> std::optional<std::string> {
        const auto found = values.find(key);
        if (found == values.end()) return std::nullopt;
        return found->second;
    };
    const auto basePath = valueFor("base");
    const auto localPath = valueFor("local");
    if (!basePath.has_value() || !localPath.has_value()) {
        std::cout << "error: merge requires --base FILE and --local FILE\n";
        return 2;
    }
    const auto remotePath = valueFor("remote");
    const auto documentPath = valueFor("path");
    if (remotePath.has_value() == documentPath.has_value()) {
        std::cout << "error: merge requires either --remote FILE or --path PATH\n";
        return 2;
    }

    std::string fileError;
    auto base = readJsonFile(*basePath, fileError);
    if (!base.has_value()) {
        std::cout << "error: " << fileError << "\n";
        return 2;
    }
    auto local = readJsonFile(*localPath, fileError);
    if (!local.has_value()) {
        std::cout << "error: " << fileError << "\n";
        return 2;
    }

    nlohmann::json result;
    if (remotePath.has_value()) {
        auto remote = readJsonFile(*remotePath, fileError);
        if (!remote.has_value()) {
            std::cout << "error: " << fileError << "\n";
            return 2;
        }
        auto merged = voyabon::api::mergeJsonDocuments(*base, *local, *remote);
        if (!merged.has_value()) {
            std::cout << errorOutput(merged.error()).dump(2) << std::endl;
            return 1;
        }
        result = merged->toJSON();
        result["mode"] = "local";
    } else {
        const std::string token = serviceTokenFor(values);
        if (token.empty()) {
            std::cout << "error: service merge requires --token or VOYABON_TOKEN\n";
            return 2;
        }
        const auto endpoint = endpointFor(projectPath, values);
        if (!endpoint.valid) {
            std::cout << "error: --listen must be HOST:PORT with a valid port\n";
            return 2;
        }
        voyabon::service::ClientOptions options;
        options.socketPath = endpoint.socket;
        options.host = endpoint.host;
        options.port = endpoint.port;
        voyabon::service::Client client(options);
        auto connected = client.connect();
        if (!connected.has_value()) {
            std::cout << serviceErrorOutput(connected.error()).dump(2) << std::endl;
            return 1;
        }
        auto hello = client.hello(token, "voyabon-cli");
        if (!hello.has_value()) {
            std::cout << serviceErrorOutput(hello.error()).dump(2) << std::endl;
            return 1;
        }
        auto response = client.call("project.mergePreview",
                                    nlohmann::json{{"path", *documentPath},
                                                   {"base", *base},
                                                   {"local", *local}});
        if (!response.has_value()) {
            std::cout << serviceErrorOutput(response.error()).dump(2) << std::endl;
            return 1;
        }
        result = *response;
        result["mode"] = "service";
    }

    const bool clean = result.value("clean", false);
    result["valid"] = clean;
    std::cout << result.dump(2) << std::endl;
    return clean ? 0 : 1;
}

int historyCommand(const std::string& projectPath,
                   const std::map<std::string, std::string>& values) {
    const std::vector<std::string> allowed = {"path",  "asset", "limit", "before", "format",
                                               "audit-log", "token", "socket", "listen"};
    for (const auto& [key, unused] : values) {
        (void)unused;
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) {
            std::cout << "error: unknown history option '--" << key << "'\n";
            return 2;
        }
    }
    const auto valueFor = [&](const std::string& key) -> std::optional<std::string> {
        const auto found = values.find(key);
        if (found == values.end()) return std::nullopt;
        return found->second;
    };
    const auto path = valueFor("path");
    const auto asset = valueFor("asset");
    if (path.has_value() && asset.has_value()) {
        std::cout << "error: history accepts either --path or --asset, not both\n";
        return 2;
    }
    if (path.has_value() && path->empty()) {
        std::cout << "error: --path must not be empty\n";
        return 2;
    }
    if (asset.has_value() && asset->empty()) {
        std::cout << "error: --asset must not be empty\n";
        return 2;
    }
    const std::string format = valueFor("format").value_or("json");
    if (format != "json" && format != "text") {
        std::cout << "error: --format must be json or text\n";
        return 2;
    }

    voyabon::service::DocumentHistoryQuery query;
    query.path = path.value_or("");
    query.asset = asset.value_or("");
    if (const auto limitText = valueFor("limit"); limitText.has_value()) {
        std::uint32_t limit = 0;
        if (!parseUint32(*limitText, limit) || limit < 1 ||
            limit > voyabon::service::kMaxDocumentHistoryEntries) {
            std::cout << "error: --limit must be 1.."
                      << voyabon::service::kMaxDocumentHistoryEntries << "\n";
            return 2;
        }
        query.limit = limit;
    }
    if (const auto beforeText = valueFor("before"); beforeText.has_value()) {
        if (!parseUint64(*beforeText, query.before) || query.before == 0) {
            std::cout << "error: --before must be a positive sequence number\n";
            return 2;
        }
    }

    const bool serviceMode = values.contains("token") || values.contains("socket") ||
                             values.contains("listen");
    nlohmann::json output;
    if (serviceMode) {
        if (values.contains("audit-log")) {
            std::cout << "error: --audit-log is only valid in local mode\n";
            return 2;
        }
        const std::string token = serviceTokenFor(values);
        if (token.empty()) {
            std::cout << "error: service history requires --token or VOYABON_TOKEN\n";
            return 2;
        }
        const auto endpoint = endpointFor(projectPath, values);
        if (!endpoint.valid) {
            std::cout << "error: --listen must be HOST:PORT with a valid port\n";
            return 2;
        }
        voyabon::service::ClientOptions options;
        options.socketPath = endpoint.socket;
        options.host = endpoint.host;
        options.port = endpoint.port;
        voyabon::service::Client client(options);
        auto connected = client.connect();
        if (!connected.has_value()) {
            std::cout << serviceErrorOutput(connected.error()).dump(2) << std::endl;
            return 1;
        }
        auto hello = client.hello(token, "voyabon-cli");
        if (!hello.has_value()) {
            std::cout << serviceErrorOutput(hello.error()).dump(2) << std::endl;
            return 1;
        }
        nlohmann::json params = nlohmann::json::object();
        if (!query.path.empty()) params["path"] = query.path;
        if (!query.asset.empty()) params["asset"] = query.asset;
        if (query.before != 0) params["before"] = query.before;
        if (query.limit != voyabon::service::kDefaultDocumentHistoryEntries) {
            params["limit"] = query.limit;
        }
        auto result = client.call("project.history", params);
        if (!result.has_value()) {
            std::cout << serviceErrorOutput(result.error()).dump(2) << std::endl;
            return 1;
        }
        output = *result;
        output["mode"] = "service";
    } else {
        const auto auditLog = valueFor("audit-log");
        const std::filesystem::path auditPath =
            auditLog.has_value() ? std::filesystem::path(*auditLog)
                                 : voyabon::service::defaultAuditPath(projectPath);
        auto result = voyabon::service::readDocumentHistory(auditPath, query);
        if (!result.has_value()) {
            std::cout << serviceErrorOutput(result.error()).dump(2) << std::endl;
            return 1;
        }
        output = *result;
        output["mode"] = "local";
    }
    output["valid"] = true;

    if (format == "json") {
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    const std::string target = !query.path.empty() ? query.path
                              : !query.asset.empty() ? ("asset:" + query.asset)
                                                     : std::string("project");
    std::cout << "history target=" << target << " count=" << output.value("count", 0)
              << " truncated=" << (output.value("truncated", false) ? "true" : "false") << "\n";
    for (const auto& entry : output.at("entries")) {
        std::cout << "seq=" << entry.value("seq", 0ull)
                  << " change=" << entry.value("change", std::string());
        if (entry.contains("document")) {
            std::cout << " document=" << entry.at("document").get<std::string>();
        }
        if (entry.contains("asset")) {
            std::cout << " asset=" << entry.at("asset").get<std::string>();
        }
        std::cout << " decision=" << entry.value("decision", std::string())
                  << " outcome=" << entry.value("outcome", std::string());
        if (entry.contains("token")) {
            std::cout << " token=" << entry.at("token").value("name", std::string())
                      << " role=" << entry.at("token").value("role", std::string());
        }
        if (entry.contains("etag")) {
            std::cout << " etag=" << entry.at("etag").get<std::string>();
        }
        if (entry.contains("previous_etag")) {
            std::cout << " previous_etag=" << entry.at("previous_etag").get<std::string>();
        }
        if (entry.contains("approval_id")) {
            std::cout << " approval=" << entry.at("approval_id").get<std::string>();
        }
        if (entry.contains("error")) {
            std::cout << " error=" << entry.at("error").get<std::string>();
        }
        std::cout << "\n";
    }
    return 0;
}

std::expected<std::string, std::string> hexToBytes(std::string hex) {
    if (hex.size() >= 2 && hex[0] == '0' && (hex[1] == 'x' || hex[1] == 'X')) {
        hex.erase(0, 2);
    }
    if (hex.size() % 2 != 0) return std::unexpected("service returned odd-length hex");
    std::string bytes(hex.size() / 2, '\0');
    const auto digit = [](char character) -> int {
        if (character >= '0' && character <= '9') return character - '0';
        if (character >= 'a' && character <= 'f') return character - 'a' + 10;
        if (character >= 'A' && character <= 'F') return character - 'A' + 10;
        return -1;
    };
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        const int high = digit(hex[index * 2]);
        const int low = digit(hex[index * 2 + 1]);
        if (high < 0 || low < 0) return std::unexpected("service returned invalid hex");
        bytes[index] = static_cast<char>((high << 4) | low);
    }
    return bytes;
}

std::expected<std::string, std::string>
documentBytes(const nlohmann::json& result) {
    if (result.contains("content") && result.at("content").is_string()) {
        return result.at("content").get<std::string>();
    }
    if (!result.contains("content_hex") || !result.at("content_hex").is_string()) {
        return std::unexpected("service returned no content");
    }
    return hexToBytes(result.at("content_hex").get<std::string>());
}

int exportCommand(const std::string& projectPath,
                  const std::map<std::string, std::string>& values) {
    const std::vector<std::string> allowed = {"token", "socket", "listen", "out", "path",
                                               "kind"};
    for (const auto& [key, unused] : values) {
        (void)unused;
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) {
            std::cout << "error: unknown export option '--" << key << "'\n";
            return 2;
        }
    }
    const auto valueFor = [&](const std::string& key) -> std::optional<std::string> {
        const auto found = values.find(key);
        if (found == values.end()) return std::nullopt;
        return found->second;
    };
    const auto out = valueFor("out");
    if (!out.has_value() || out->empty()) {
        std::cout << "error: export --plaintext requires --out DIR\n";
        return 2;
    }
    const std::string kind = valueFor("kind").value_or("project");
    if (kind != "project" && kind != "objects") {
        std::cout << "error: --kind must be project or objects\n";
        return 2;
    }
    const std::string token = serviceTokenFor(values);
    if (token.empty()) {
        std::cout << "error: export requires --token or VOYABON_TOKEN\n";
        return 2;
    }
    const auto endpoint = endpointFor(projectPath, values);
    if (!endpoint.valid) {
        std::cout << "error: --listen must be HOST:PORT with a valid port\n";
        return 2;
    }
    voyabon::service::ClientOptions options;
    options.socketPath = endpoint.socket;
    options.host = endpoint.host;
    options.port = endpoint.port;
    voyabon::service::Client client(options);
    auto connected = client.connect();
    if (!connected.has_value()) {
        std::cout << serviceErrorOutput(connected.error()).dump(2) << std::endl;
        return 1;
    }
    auto hello = client.hello(token, "voyabon-cli");
    if (!hello.has_value()) {
        std::cout << serviceErrorOutput(hello.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json listParams = nlohmann::json::object();
    if (auto path = valueFor("path"); path.has_value()) listParams["prefix"] = *path;
    const std::string listMethod = kind == "objects" ? "object.list" : "project.list";
    const std::string readMethod = kind == "objects" ? "object.read" : "project.read";
    auto listed = client.call(listMethod, listParams);
    if (!listed.has_value()) {
        std::cout << serviceErrorOutput(listed.error()).dump(2) << std::endl;
        return 1;
    }
    const auto& objects = listed->at("objects");
    const std::filesystem::path destination(*out);
    constexpr std::uint64_t kMaxExportBytes = 64ull << 20;
    std::error_code destinationError;
    const std::filesystem::file_status destinationStatus =
        std::filesystem::symlink_status(destination, destinationError);
    if (!destinationError &&
        destinationStatus.type() != std::filesystem::file_type::not_found) {
        if (std::filesystem::is_symlink(destinationStatus)) {
            std::cout << "error: output directory must not be a symlink\n";
            return 1;
        }
        if (!std::filesystem::is_directory(destinationStatus)) {
            std::cout << "error: output path exists and is not a directory\n";
            return 1;
        }
    } else if (destinationError &&
               destinationError != std::errc::no_such_file_or_directory) {
        std::cout << "error: cannot inspect output directory: "
                  << destinationError.message() << "\n";
        return 1;
    }
    auto ensured = voyabon::platform::ensurePrivateDirectory(destination);
    if (!ensured.has_value()) {
        std::cout << "error: cannot create output directory: " << ensured.error().message
                  << "\n";
        return 1;
    }

    nlohmann::json exported = nlohmann::json::array();
    for (const auto& entry : objects) {
        const std::string path = entry.at("path").get<std::string>();
        if (!isSafeRelativePath(path)) {
            std::cout << "error: service returned an unsafe path: " << path << "\n";
            return 1;
        }
        auto resolvedTarget = voyabon::platform::resolveContainedPathNoFollow(
            destination, std::filesystem::path(path), true);
        if (!resolvedTarget.has_value()) {
            std::cout << "error: refusing unsafe output path " << path << ": "
                      << resolvedTarget.error().message << "\n";
            return 1;
        }
        const std::filesystem::path target = *resolvedTarget;
        std::string content;
        if (kind == "objects") {
            auto read = client.call(readMethod, nlohmann::json{{"path", path}});
            if (!read.has_value()) {
                std::cout << serviceErrorOutput(read.error()).dump(2) << std::endl;
                return 1;
            }
            auto bytes = documentBytes(*read);
            if (!bytes.has_value()) {
                std::cout << "error: " << bytes.error() << " for " << path << "\n";
                return 1;
            }
            content = std::move(*bytes);
        } else {
            std::uint64_t offset = 0;
            while (true) {
                auto read = client.call(readMethod, nlohmann::json{{"path", path},
                                                                   {"offset", offset},
                                                                   {"length", 1u << 20}});
                if (!read.has_value()) {
                    std::cout << serviceErrorOutput(read.error()).dump(2) << std::endl;
                    return 1;
                }
                if (!read->contains("content_hex") ||
                    !read->at("content_hex").is_string()) {
                    std::cout << "error: service returned no chunk for " << path << "\n";
                    return 1;
                }
                auto bytes = hexToBytes(read->at("content_hex").get<std::string>());
                if (!bytes.has_value()) {
                    std::cout << "error: " << bytes.error() << " for " << path << "\n";
                    return 1;
                }
                if (bytes->size() > kMaxExportBytes - content.size()) {
                    std::cout << "error: exported file exceeds the output cap for " << path
                              << "\n";
                    return 1;
                }
                content.append(*bytes);
                if (read->value("eof", true)) break;
                const std::uint64_t count = read->value("length", 0ull);
                if (count == 0) {
                    std::cout << "error: service returned an empty chunk for " << path << "\n";
                    return 1;
                }
                offset += count;
            }
        }
        if (content.size() > kMaxExportBytes) {
            std::cout << "error: exported file exceeds the output cap for " << path << "\n";
            return 1;
        }
        auto written = voyabon::platform::writeFileAtomicBounded(
            target,
            std::span<const std::uint8_t>(
                reinterpret_cast<const std::uint8_t*>(content.data()), content.size()),
            kMaxExportBytes, true);
        if (!written.has_value()) {
            std::cout << "error: cannot write " << target.string() << ": "
                      << written.error().message << "\n";
            return 1;
        }
        exported.push_back(path);
    }

    nlohmann::json output{{"valid", true},
                          {"kind", kind},
                          {"out", destination.string()},
                          {"exported", exported.size()},
                          {"files", std::move(exported)}};
    std::cout << output.dump(2) << std::endl;
    return 0;
}

}  // namespace

std::vector<voyabon::skills::SkillRoot>
cliSkillRoots(const std::string& projectPath, const std::string& explicitRoot) {
    if (!explicitRoot.empty()) {
        return {voyabon::skills::SkillRoot{explicitRoot, "explicit"}};
    }
    return voyabon::skills::defaultRoots(projectPath.empty() ? "." : projectPath);
}

std::filesystem::path findDocsRoot(const std::string& projectPath) {
    std::error_code error;
    std::filesystem::path root = std::filesystem::absolute(projectPath, error);
    if (error) return {};
    for (int depth = 0; depth < 4; ++depth) {
        const auto candidate = root / "documents";
        if (std::filesystem::is_directory(candidate, error) &&
            std::filesystem::is_regular_file(candidate / "ai-context.md", error)) {
            return candidate;
        }
        if (!root.has_parent_path() || root.parent_path() == root) break;
        root = root.parent_path();
    }
    return {};
}

int codeCommand(const std::string& subcommand, const std::string& projectPath,
                const std::map<std::string, std::string>& values) {
    using namespace voyabon;
    const code::Catalog catalog = code::Catalog::fromDescribe(api::Client::describe());

    if (subcommand == "sdk") {
        const std::string format = values.contains("format") ? values.at("format") : "ts";
        if (format == "js" || format == "javascript") {
            std::cout << catalog.sdkSource();
            return 0;
        }
        if (format == "ts" || format == "typescript") {
            std::cout << catalog.typescriptDefinitions();
            return 0;
        }
        std::cout << "error: --format must be js or ts\n";
        return 2;
    }

    if (subcommand == "search") {
        code::SearchOptions options;
        options.query = values.contains("query") ? values.at("query") : "";
        if (values.contains("kinds") && !values.at("kinds").empty()) {
            options.kinds = splitTags(values.at("kinds"));
        }
        if (values.contains("docs")) {
            options.docsRoot = values.at("docs");
        } else {
            options.docsRoot = findDocsRoot(projectPath);
        }
        if (values.contains("limit")) {
            std::uint32_t limit = 0;
            if (!parseUint32(values.at("limit"), limit) || limit < 1 ||
                limit > code::kMaxSearchLimit) {
                std::cout << "error: --limit must be in [1, "
                          << code::kMaxSearchLimit << "]\n";
                return 2;
            }
            options.limit = limit;
        }
        nlohmann::json result = catalog.search(options);
        if (result.contains("error")) {
            std::cout << nlohmann::json{{"valid", false}, {"error", result.at("error")}}
                             .dump(2)
                      << std::endl;
            return 2;
        }
        result["valid"] = true;
        std::cout << result.dump(2) << std::endl;
        return 0;
    }

    if (subcommand == "run") {
        std::string script;
        if (values.contains("script-file")) {
            std::ifstream in(values.at("script-file"), std::ios::binary);
            if (!in) {
                std::cout << "error: cannot read script file '"
                          << values.at("script-file") << "'\n";
                return 2;
            }
            script.assign(std::istreambuf_iterator<char>(in),
                          std::istreambuf_iterator<char>());
        } else if (values.contains("script")) {
            script = values.at("script");
        } else {
            std::cout << "error: code run requires --script or --script-file\n";
            return 2;
        }
        if (script.empty() || script.size() > code::kMaxScriptBytes) {
            std::cout << "error: script must be non-empty and at most "
                      << code::kMaxScriptBytes << " bytes\n";
            return 2;
        }

        std::string token;
        if (const auto tokenIt = values.find("token"); tokenIt != values.end()) {
            token = tokenIt->second;
        } else if (const char* env = std::getenv("VOYABON_TOKEN"); env != nullptr) {
            token = env;
        }
        if (token.empty()) {
            std::cout << "error: code run requires --token or VOYABON_TOKEN\n";
            return 2;
        }

        nlohmann::json params{{"script", std::move(script)}};
        if (values.contains("max-calls")) {
            std::uint32_t count = 0;
            if (!parseUint32(values.at("max-calls"), count) || count < 1 ||
                count > code::kHardMaxCalls) {
                std::cout << "error: --max-calls must be in [1, "
                          << code::kHardMaxCalls << "]\n";
                return 2;
            }
            params["maxCalls"] = count;
        }
        if (values.contains("timeout-ms")) {
            std::uint32_t timeout = 0;
            if (!parseUint32(values.at("timeout-ms"), timeout) ||
                timeout < code::kMinTimeoutMs || timeout > code::kHardMaxTimeoutMs) {
                std::cout << "error: --timeout-ms must be in [" << code::kMinTimeoutMs
                          << ", " << code::kHardMaxTimeoutMs << "]\n";
                return 2;
            }
            params["timeoutMs"] = timeout;
        }
        if (values.contains("max-output-bytes")) {
            std::uint32_t bytes = 0;
            if (!parseUint32(values.at("max-output-bytes"), bytes) ||
                bytes < code::kMinMaxOutputBytes || bytes > code::kHardMaxOutputBytes) {
                std::cout << "error: --max-output-bytes must be in ["
                          << code::kMinMaxOutputBytes << ", " << code::kHardMaxOutputBytes
                          << "]\n";
                return 2;
            }
            params["maxOutputBytes"] = bytes;
        }

        const auto endpoint = endpointFor(projectPath, values);
        if (!endpoint.valid) {
            std::cout << "error: --listen must be HOST:PORT with a valid port\n";
            return 2;
        }
        service::ClientOptions options;
        options.socketPath = endpoint.socket;
        options.host = endpoint.host;
        options.port = endpoint.port;
        service::Client client(options);
        auto connected = client.connect();
        if (!connected.has_value()) {
            std::cout << serviceErrorOutput(connected.error()).dump(2) << std::endl;
            return 1;
        }
        auto hello = client.hello(token, "voyabon-cli");
        if (!hello.has_value()) {
            std::cout << serviceErrorOutput(hello.error()).dump(2) << std::endl;
            return 1;
        }
        auto result = client.call("code.execute", params);
        if (!result.has_value()) {
            std::cout << serviceErrorOutput(result.error()).dump(2) << std::endl;
            return 1;
        }
        const bool ok = result->value("ok", false);
        (*result)["valid"] = ok;
        std::cout << result->dump(2) << std::endl;
        return ok ? 0 : 1;
    }

    std::cout << "error: unknown code subcommand '" << subcommand << "'\n";
    return 2;
}

int skillsCommand(const std::string& subcommand, const std::string& name,
                  const std::string& projectPath, const std::string& root) {
    auto catalog = voyabon::skills::Catalog::load(cliSkillRoots(projectPath, root));
    if (!catalog.has_value()) {
        nlohmann::json output{{"valid", false}, {"error", catalog.error().toJSON()}};
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    if (subcommand == "list" || subcommand == "validate") {
        auto output = catalog->toJSON(false);
        output["valid"] = true;
        std::cout << output.dump(2) << std::endl;
        return 0;
    }
    if (subcommand == "get") {
        const auto* skill = catalog->find(name);
        if (skill == nullptr) {
            nlohmann::json output{
                {"valid", false},
                {"error",
                 {{"code", "skill-not-found"}, {"message", "skill not found: " + name}}}};
            std::cout << output.dump(2) << std::endl;
            return 1;
        }
        nlohmann::json output{{"valid", true}, {"skill", skill->toJSON(true)}};
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    std::cout << "error: unknown skills subcommand '" << subcommand << "'\n";
    printUsage();
    return 2;
}

int evalCommand(const std::string& subcommand, const std::string& suitePath,
                const std::map<std::string, std::string>& values) {
    auto suite = voyabon::eval::Suite::load(suitePath);
    if (!suite.has_value()) {
        nlohmann::json output{{"valid", false}, {"error", suite.error().toJSON()}};
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    if (subcommand == "list") {
        nlohmann::json tasks = nlohmann::json::array();
        for (const auto& task : suite->tasks) tasks.push_back(task.toJSON());
        nlohmann::json output{{"format_version", 1},
                              {"suite", suite->name},
                              {"version", suite->version},
                              {"transcripts", suite->transcripts},
                              {"tasks", std::move(tasks)}};
        std::cout << output.dump(2) << std::endl;
        return 0;
    }
    if (subcommand != "run") {
        std::cout << "error: unknown eval subcommand '" << subcommand << "'\n";
        printUsage();
        return 2;
    }

    const std::string projectPath =
        values.contains("project") ? values.at("project") : ".";
    const std::string skillsRoot =
        values.contains("skills-root") ? values.at("skills-root") : "";
    auto skills = voyabon::skills::Catalog::load(cliSkillRoots(projectPath, skillsRoot));
    if (!skills.has_value()) {
        nlohmann::json output{{"valid", false}, {"error", skills.error().toJSON()}};
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    voyabon::eval::EvaluateOptions options;
    options.tools = voyabon::eval::defaultToolCatalog();
    options.skills = &*skills;
    options.transcriptDirectory =
        values.contains("transcripts")
            ? std::filesystem::path(values.at("transcripts"))
            : std::filesystem::path(suitePath).parent_path() / suite->transcripts;

    auto report = voyabon::eval::evaluate(*suite, options);
    if (!report.has_value()) {
        nlohmann::json output{{"valid", false}, {"error", report.error().toJSON()}};
        std::cout << output.dump(2) << std::endl;
        return 1;
    }
    std::cout << report->toJSON().dump(2) << std::endl;
    return report->ok() && report->heldOutOk() ? 0 : 1;
}

int runCli(int argc, char** argv) {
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

    std::string command = argv[1];
    if (command == "--help" || command == "-h" || command == "help") {
        printUsage();
        return 0;
    }

    if (command == "schema") {
        std::string kind = "all";
        for (int i = 2; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--kind" && i + 1 < argc) {
                kind = argv[++i];
            } else {
                std::cout << "error: unknown schema option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        return schemaCommand(kind);
    }

    if (command == "validate") {
        if (argc < 3) {
            std::cout << "error: validate requires a project path\n";
            printUsage();
            return 2;
        }
        return validateCommand(argv[2]);
    }

    if (command == "init") {
        if (argc < 3) {
            std::cout << "error: init requires a target directory\n";
            printUsage();
            return 2;
        }
        std::string name;
        for (int i = 3; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--name" && i + 1 < argc) {
                name = argv[++i];
            } else {
                std::cout << "error: unknown init option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        return initCommand(argv[2], name);
    }

    if (command == "compile") {
        if (argc < 3) {
            std::cout << "error: compile requires a project path\n";
            printUsage();
            return 2;
        }
        return compileCommand(argv[2]);
    }

    if (command == "lsp") {
        std::string projectPath;
        for (int i = 2; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--project" && i + 1 < argc) {
                projectPath = argv[++i];
            } else {
                // stdout is the LSP transport; diagnostics for bad arguments
                // must stay on stderr.
                std::cerr << "error: unknown lsp option '" << arg << "'\n";
                return 2;
            }
        }
        return voyabon::lsp::runStdioServer(std::filesystem::path(projectPath));
    }

    if (command == "check") {
        if (argc < 3) {
            std::cout << "error: check requires a project path\n";
            printUsage();
            return 2;
        }
        bool compile = true;
        bool simulate = true;
        for (int i = 3; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--no-compile") {
                compile = false;
            } else if (arg == "--no-simulate") {
                simulate = false;
            } else {
                std::cout << "error: unknown check option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        return checkCommand(argv[2], compile, simulate);
    }

    if (command == "run") {
        if (argc < 3) {
            std::cout << "error: run requires a project path\n";
            printUsage();
            return 2;
        }
        return runCommand(argv[2]);
    }

    if (command == "build") {
        if (argc < 3) {
            std::cout << "error: build requires a project path\n";
            printUsage();
            return 2;
        }
        std::string playerPath;
        for (int i = 3; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--player" && i + 1 < argc) {
                playerPath = argv[++i];
            } else {
                std::cout << "error: unknown build option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        return buildCommand(argv[2], playerPath);
    }

    if (command == "archive") {
        if (argc < 3) {
            std::cout << "error: archive requires a project path\n";
            printUsage();
            return 2;
        }
        std::string logPath = defaultLogPath();
        for (int i = 3; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--log" && i + 1 < argc) {
                logPath = argv[++i];
            } else {
                std::cout << "error: unknown archive option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        return archiveCommand(argv[2], logPath);
    }

    if (command == "replay") {
        if (argc < 4) {
            std::cout << "error: replay requires a log path\n";
            printUsage();
            return 2;
        }
        std::string logPath = argv[2];
        std::string projectPath;
        std::string matchId;
        std::optional<std::uint64_t> toTick;
        for (int i = 3; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--project" && i + 1 < argc) {
                projectPath = argv[++i];
            } else if (arg == "--match" && i + 1 < argc) {
                matchId = argv[++i];
            } else if (arg == "--to-tick" && i + 1 < argc) {
                std::uint64_t tick = 0;
                if (!parseUint64(argv[++i], tick)) {
                    std::cout << "error: --to-tick must be an integer\n";
                    return 2;
                }
                toTick = tick;
            } else {
                std::cout << "error: unknown replay option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        if (projectPath.empty() || matchId.empty() || !toTick.has_value()) {
            std::cout << "error: replay requires --project, --match and --to-tick\n";
            printUsage();
            return 2;
        }
        return replayCommand(logPath, projectPath, matchId, *toTick);
    }

    if (command == "replay-verify") {
        if (argc < 3) {
            std::cout << "error: replay-verify requires a log path\n";
            printUsage();
            return 2;
        }
        const std::string logPath = argv[2];
        std::string projectPath;
        std::string matchId;
        for (int i = 3; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--project" && i + 1 < argc) {
                projectPath = argv[++i];
            } else if (arg == "--match" && i + 1 < argc) {
                matchId = argv[++i];
            } else {
                std::cout << "error: unknown replay-verify option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        if (projectPath.empty()) {
            std::cout << "error: replay-verify requires --project\n";
            printUsage();
            return 2;
        }
        return replayVerifyCommand(logPath, projectPath, matchId);
    }

    if (command == "replay-diff") {
        if (argc < 4) {
            std::cout << "error: replay-diff requires two log paths\n";
            printUsage();
            return 2;
        }
        const std::string logPath = argv[2];
        const std::string otherLogPath = argv[3];
        std::string projectPath;
        std::string matchId;
        std::string otherMatchId;
        for (int i = 4; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--project" && i + 1 < argc) {
                projectPath = argv[++i];
            } else if (arg == "--match-a" && i + 1 < argc) {
                matchId = argv[++i];
            } else if (arg == "--match-b" && i + 1 < argc) {
                otherMatchId = argv[++i];
            } else {
                std::cout << "error: unknown replay-diff option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        if (projectPath.empty()) {
            std::cout << "error: replay-diff requires --project\n";
            printUsage();
            return 2;
        }
        return replayDiffCommand(logPath, otherLogPath, projectPath, matchId, otherMatchId);
    }

    if (command == "simulate") {
        if (argc < 3) {
            std::cout << "error: simulate requires a project path\n";
            printUsage();
            return 2;
        }
        std::uint32_t matches = 0;
        std::uint32_t jobs = 0;
        std::string logPath;
        for (int i = 3; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--matches" && i + 1 < argc) {
                if (!parseUint32(argv[++i], matches)) {
                    std::cout << "error: --matches must be a positive integer\n";
                    return 2;
                }
            } else if (arg == "--jobs" && i + 1 < argc) {
                if (!parseUint32(argv[++i], jobs)) {
                    std::cout << "error: --jobs must be a positive integer\n";
                    return 2;
                }
            } else if (arg == "--log" && i + 1 < argc) {
                logPath = argv[++i];
            } else {
                std::cout << "error: unknown simulate option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        if (matches == 0) {
            std::cout << "error: simulate requires --matches (positive integer)\n";
            printUsage();
            return 2;
        }
        return simulateCommand(argv[2], matches, jobs, logPath);
    }

    if (command == "balance") {
        if (argc < 3) {
            std::cout << "error: balance requires a project path\n";
            printUsage();
            return 2;
        }
        std::uint32_t matches = 0;
        std::uint32_t jobs = 0;
        std::string baselinePath;
        std::string reportPath;
        std::string logPath;
        for (int i = 3; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--matches" && i + 1 < argc) {
                if (!parseUint32(argv[++i], matches)) {
                    std::cout << "error: --matches must be a positive integer\n";
                    return 2;
                }
            } else if (arg == "--jobs" && i + 1 < argc) {
                if (!parseUint32(argv[++i], jobs)) {
                    std::cout << "error: --jobs must be a positive integer\n";
                    return 2;
                }
            } else if (arg == "--baseline" && i + 1 < argc) {
                baselinePath = argv[++i];
            } else if (arg == "--report" && i + 1 < argc) {
                reportPath = argv[++i];
            } else if (arg == "--log" && i + 1 < argc) {
                logPath = argv[++i];
            } else {
                std::cout << "error: unknown balance option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        if (matches == 0) {
            std::cout << "error: balance requires --matches (positive integer)\n";
            printUsage();
            return 2;
        }
        return balanceCommand(argv[2], matches, jobs, baselinePath, reportPath, logPath);
    }

    if (command == "matchup") {
        if (argc < 3) {
            std::cout << "error: matchup requires a project path\n";
            printUsage();
            return 2;
        }
        std::uint32_t matches = 0;
        std::uint32_t jobs = 0;
        bool mirrors = false;
        std::string deckList;
        std::string reportPath;
        for (int i = 3; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--matches" && i + 1 < argc) {
                if (!parseUint32(argv[++i], matches)) {
                    std::cout << "error: --matches must be a positive integer\n";
                    return 2;
                }
            } else if (arg == "--jobs" && i + 1 < argc) {
                if (!parseUint32(argv[++i], jobs)) {
                    std::cout << "error: --jobs must be a positive integer\n";
                    return 2;
                }
            } else if (arg == "--mirrors") {
                mirrors = true;
            } else if (arg == "--decks" && i + 1 < argc) {
                deckList = argv[++i];
            } else if (arg == "--report" && i + 1 < argc) {
                reportPath = argv[++i];
            } else {
                std::cout << "error: unknown matchup option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        if (matches == 0) {
            std::cout << "error: matchup requires --matches (positive integer)\n";
            printUsage();
            return 2;
        }

        voyabon::balance::MatchupOptions options;
        options.matchesPerOrientation = matches;
        options.jobs = jobs;
        options.includeMirrors = mirrors;
        if (!deckList.empty() && deckList != "all") options.deckIds = splitTags(deckList);
        return matchupCommand(argv[2], options, reportPath);
    }

    if (command == "sensitivity") {
        if (argc < 3) {
            std::cout << "error: sensitivity requires a project path\n";
            printUsage();
            return 2;
        }
        std::uint32_t matches = 0;
        std::uint32_t jobs = 0;
        std::string cardList;
        for (int i = 3; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--matches" && i + 1 < argc) {
                if (!parseUint32(argv[++i], matches)) {
                    std::cout << "error: --matches must be a positive integer\n";
                    return 2;
                }
            } else if (arg == "--jobs" && i + 1 < argc) {
                if (!parseUint32(argv[++i], jobs)) {
                    std::cout << "error: --jobs must be a positive integer\n";
                    return 2;
                }
            } else if (arg == "--cards" && i + 1 < argc) {
                cardList = argv[++i];
            } else {
                std::cout << "error: unknown sensitivity option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        if (matches == 0) {
            std::cout << "error: sensitivity requires --matches (positive integer)\n";
            printUsage();
            return 2;
        }
        return sensitivityCommand(argv[2], matches, jobs, splitTags(cardList));
    }

    if (command == "index") {
        if (argc < 3) {
            std::cout << "error: index requires a project path\n";
            printUsage();
            return 2;
        }
        return indexCommand(argv[2]);
    }

    if (command == "asset") {
        if (argc < 4) {
            std::cout << "error: asset requires a subcommand and project path\n";
            printUsage();
            return 2;
        }
        const std::string subcommand = argv[2];
        const std::string projectPath = argv[3];
        std::map<std::string, std::string> values;
        bool force = false;
        for (int i = 4; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--force") {
                force = true;
            } else if (arg.size() > 2 && arg[0] == '-' && arg[1] == '-' && i + 1 < argc) {
                values[arg.substr(2)] = argv[++i];
            } else {
                std::cout << "error: unknown asset option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }

        std::vector<std::string> allowed;
        if (subcommand == "list") {
            allowed = {};
        } else if (subcommand == "get" || subcommand == "references") {
            allowed = {"id"};
        } else if (subcommand == "import") {
            allowed = {"source", "id", "tags", "license", "source-note"};
        } else if (subcommand == "update") {
            allowed = {"id", "tags", "license", "source-note", "etag"};
        } else if (subcommand == "reimport") {
            allowed = {"id", "source", "etag"};
        } else if (subcommand == "delete") {
            allowed = {"id", "etag"};
        } else if (subcommand == "thumbnail") {
            allowed = {"id", "size"};
        } else {
            std::cout << "error: unknown asset subcommand '" << subcommand << "'\n";
            printUsage();
            return 2;
        }
        if (force && subcommand != "delete") {
            std::cout << "error: --force is only valid for asset delete\n";
            return 2;
        }
        return assetCommand(projectPath, subcommand, values, force, allowed);
    }

    if (command == "template") {
        if (argc < 4) {
            std::cout << "error: template requires a subcommand and project path\n";
            printUsage();
            return 2;
        }
        const std::string subcommand = argv[2];
        const std::string projectPath = argv[3];
        std::map<std::string, std::string> values;
        bool force = false;
        for (int i = 4; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--force") {
                force = true;
            } else if (arg.size() > 2 && arg[0] == '-' && arg[1] == '-' && i + 1 < argc) {
                values[arg.substr(2)] = argv[++i];
            } else {
                std::cout << "error: unknown template option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }

        std::vector<std::string> allowed;
        if (subcommand == "list") {
            allowed = {};
        } else if (subcommand == "get" || subcommand == "references") {
            allowed = {"id"};
        } else if (subcommand == "create") {
            allowed = {"file"};
        } else if (subcommand == "update") {
            allowed = {"file", "etag"};
        } else if (subcommand == "delete") {
            allowed = {"id", "etag"};
        } else {
            std::cout << "error: unknown template subcommand '" << subcommand << "'\n";
            printUsage();
            return 2;
        }
        if (force && subcommand != "delete") {
            std::cout << "error: --force is only valid for template delete\n";
            return 2;
        }
        return templateCommand(projectPath, subcommand, values, force, allowed);
    }

    if (command == "merge") {
        if (argc < 3) {
            std::cout << "error: merge requires a project path\n";
            printUsage();
            return 2;
        }
        const std::string projectPath = argv[2];
        std::map<std::string, std::string> values;
        for (int i = 3; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg.size() > 2 && arg[0] == '-' && arg[1] == '-' && i + 1 < argc) {
                values[arg.substr(2)] = argv[++i];
            } else {
                std::cout << "error: unknown merge option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        return mergeCommand(projectPath, values);
    }

    if (command == "history") {
        if (argc < 3) {
            std::cout << "error: history requires a project path\n";
            printUsage();
            return 2;
        }
        const std::string projectPath = argv[2];
        std::map<std::string, std::string> values;
        for (int i = 3; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg.size() > 2 && arg[0] == '-' && arg[1] == '-' && i + 1 < argc) {
                values[arg.substr(2)] = argv[++i];
            } else {
                std::cout << "error: unknown history option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        return historyCommand(projectPath, values);
    }

    if (command == "diff") {
        if (argc < 3) {
            std::cout << "error: diff requires a project path\n";
            printUsage();
            return 2;
        }
        const std::string projectPath = argv[2];
        std::map<std::string, std::string> values;
        for (int i = 3; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg.size() > 2 && arg[0] == '-' && arg[1] == '-' && i + 1 < argc) {
                values[arg.substr(2)] = argv[++i];
            } else {
                std::cout << "error: unknown diff option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        return diffCommand(projectPath, values);
    }

    if (command == "export") {
        if (argc < 4 || std::string(argv[2]) != "--plaintext") {
            std::cout << "error: export requires --plaintext and a project path\n";
            printUsage();
            return 2;
        }
        const std::string projectPath = argv[3];
        std::map<std::string, std::string> values;
        for (int i = 4; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg.size() > 2 && arg[0] == '-' && arg[1] == '-' && i + 1 < argc) {
                values[arg.substr(2)] = argv[++i];
            } else {
                std::cout << "error: unknown export option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        return exportCommand(projectPath, values);
    }

    if (command == "token") {
        if (argc < 4) {
            std::cout << "error: token requires a subcommand and project path\n";
            printUsage();
            return 2;
        }
        const std::string subcommand = argv[2];
        const std::string projectPath = argv[3];
        std::map<std::string, std::string> values;
        for (int i = 4; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg.size() > 2 && arg[0] == '-' && arg[1] == '-' && i + 1 < argc) {
                values[arg.substr(2)] = argv[++i];
            } else {
                std::cout << "error: unknown token option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        return tokenCommand(projectPath, subcommand, values);
    }

    if (command == "service") {
        if (argc < 3) {
            std::cout << "error: service requires a subcommand\n";
            printUsage();
            return 2;
        }
        const std::string subcommand = argv[2];
        if (subcommand == "manifest") {
            if (argc != 3) {
                std::cout << "error: service manifest takes no arguments\n";
                return 2;
            }
            return serviceCommand("", subcommand, {});
        }
        if (argc < 4) {
            std::cout << "error: service " << subcommand << " requires a project path\n";
            printUsage();
            return 2;
        }
        const std::string projectPath = argv[3];
        std::map<std::string, std::string> values;
        for (int i = 4; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg.size() > 2 && arg[0] == '-' && arg[1] == '-' && i + 1 < argc) {
                values[arg.substr(2)] = argv[++i];
            } else {
                std::cout << "error: unknown service option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        return serviceCommand(projectPath, subcommand, values);
    }

    if (command == "approval") {
        if (argc < 4) {
            std::cout << "error: approval requires a subcommand and project path\n";
            printUsage();
            return 2;
        }
        const std::string subcommand = argv[2];
        const std::string projectPath = argv[3];
        std::string id;
        std::map<std::string, std::string> values;
        for (int i = 4; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg.size() > 2 && arg[0] == '-' && arg[1] == '-' && i + 1 < argc) {
                values[arg.substr(2)] = argv[++i];
            } else if (!arg.empty() && arg[0] != '-' && id.empty()) {
                id = arg;
            } else {
                std::cout << "error: unknown approval option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        return approvalCommand(projectPath, subcommand, id, values);
    }

    if (command == "handoff") {
        if (argc < 4) {
            std::cout << "error: handoff requires a subcommand and project path\n";
            printUsage();
            return 2;
        }
        const std::string subcommand = argv[2];
        const std::string projectPath = argv[3];
        std::string id;
        std::map<std::string, std::string> values;
        bool force = false;
        bool mine = false;
        for (int i = 4; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--force") {
                force = true;
            } else if (arg == "--mine") {
                mine = true;
            } else if (arg.size() > 2 && arg[0] == '-' && arg[1] == '-' && i + 1 < argc) {
                values[arg.substr(2)] = argv[++i];
            } else if (!arg.empty() && arg[0] != '-' && id.empty()) {
                id = arg;
            } else {
                std::cout << "error: unknown handoff option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        if (force) values["force"] = "true";
        if (mine) values["mine"] = "true";
        return handoffCommand(projectPath, subcommand, id, values);
    }

    if (command == "code") {
        if (argc < 3) {
            std::cout << "error: code requires a subcommand\n";
            printUsage();
            return 2;
        }
        const std::string subcommand = argv[2];
        if (subcommand != "search" && subcommand != "sdk" && subcommand != "run") {
            std::cout << "error: unknown code subcommand '" << subcommand << "'\n";
            printUsage();
            return 2;
        }
        if (subcommand == "sdk") {
            std::map<std::string, std::string> values;
            for (int i = 3; i < argc; ++i) {
                const std::string arg = argv[i];
                if (arg == "--format" && i + 1 < argc) {
                    values["format"] = argv[++i];
                } else {
                    std::cout << "error: unknown code sdk option '" << arg << "'\n";
                    return 2;
                }
            }
            return codeCommand(subcommand, "", values);
        }
        if (argc < 4) {
            std::cout << "error: code " << subcommand << " requires a project path\n";
            printUsage();
            return 2;
        }
        const std::string projectPath = argv[3];
        std::map<std::string, std::string> values;
        for (int i = 4; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg.size() > 2 && arg[0] == '-' && arg[1] == '-' && i + 1 < argc) {
                values[arg.substr(2)] = argv[++i];
            } else {
                std::cout << "error: unknown code " << subcommand << " option '" << arg
                          << "'\n";
                return 2;
            }
        }
        const std::vector<std::string> allowed =
            subcommand == "search"
                ? std::vector<std::string>{"query", "kinds", "limit", "docs"}
                : std::vector<std::string>{"script", "script-file", "token", "socket",
                                           "listen", "max-calls", "timeout-ms",
                                           "max-output-bytes"};
        for (const auto& [key, unused] : values) {
            (void)unused;
            if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) {
                std::cout << "error: unknown code " << subcommand << " option '--" << key
                          << "'\n";
                return 2;
            }
        }
        return codeCommand(subcommand, projectPath, values);
    }

    if (command == "skills") {
        if (argc < 3) {
            std::cout << "error: skills requires a subcommand\n";
            printUsage();
            return 2;
        }
        const std::string subcommand = argv[2];
        if (subcommand != "list" && subcommand != "get" && subcommand != "validate") {
            std::cout << "error: unknown skills subcommand '" << subcommand << "'\n";
            printUsage();
            return 2;
        }
        std::string name;
        std::string projectPath = ".";
        std::string root;
        for (int i = 3; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--project" && i + 1 < argc) {
                projectPath = argv[++i];
            } else if (arg == "--root" && i + 1 < argc) {
                root = argv[++i];
            } else if (subcommand == "get" && !arg.empty() && arg.front() != '-' && name.empty()) {
                name = arg;
            } else {
                std::cout << "error: unknown skills option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        if (subcommand == "get" && name.empty()) {
            std::cout << "error: skills get requires a skill name\n";
            printUsage();
            return 2;
        }
        if (subcommand != "get" && !name.empty()) {
            std::cout << "error: unexpected skills argument '" << name << "'\n";
            return 2;
        }
        return skillsCommand(subcommand, name, projectPath, root);
    }

    if (command == "eval") {
        if (argc < 4) {
            std::cout << "error: eval requires a subcommand and suite path\n";
            printUsage();
            return 2;
        }
        const std::string subcommand = argv[2];
        if (subcommand != "list" && subcommand != "run") {
            std::cout << "error: unknown eval subcommand '" << subcommand << "'\n";
            printUsage();
            return 2;
        }
        const std::string suitePath = argv[3];
        std::map<std::string, std::string> values;
        for (int i = 4; i < argc; ++i) {
            const std::string arg = argv[i];
            if (subcommand == "list") {
                std::cout << "error: eval list takes no options\n";
                return 2;
            }
            if (arg.size() > 2 && arg[0] == '-' && arg[1] == '-' && i + 1 < argc) {
                values[arg.substr(2)] = argv[++i];
            } else {
                std::cout << "error: unknown eval option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        for (const auto& [key, unused] : values) {
            (void)unused;
            if (key != "transcripts" && key != "project" && key != "skills-root") {
                std::cout << "error: unknown eval option '--" << key << "'\n";
                return 2;
            }
        }
        return evalCommand(subcommand, suitePath, values);
    }

    std::cout << "error: unknown command '" << command << "'\n";
    printUsage();
    return 2;
}

int main(int argc, char** argv) {
    try {
        return runCli(argc, argv);
    } catch (const std::exception&) {
        nlohmann::json output{{"valid", false},
                              {"error",
                               {{"code", "internal-error"},
                                {"message", "unexpected CLI error"}}}};
        std::cout << output.dump(2) << std::endl;
        return 1;
    } catch (...) {
        nlohmann::json output{{"valid", false},
                              {"error",
                               {{"code", "internal-error"},
                                {"message", "unexpected CLI error"}}}};
        std::cout << output.dump(2) << std::endl;
        return 1;
    }
}
