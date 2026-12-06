// voyabon-cli - Voyabon headless runner over the typed API.
//
// Commands are thin adapters: argument parsing and JSON rendering live here;
// project loading, validation, writes, and simulation live in voyabon-api.
// Machine-readable JSON remains the default.
#include <chrono>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "voyabon/api.hpp"

namespace {

void printUsage() {
    std::cout << "voyabon - headless runner (AI-first, machine-readable output)\n";
    std::cout << "Usage:\n";
    std::cout << "  voyabon validate <project-path>                  Validate a project tree\n";
    std::cout << "  voyabon schema [--kind K]                        Export JSON Schema\n";
    std::cout
        << "                                                   (api|project|card|match_config|"
           "deck|effect|duel|duel_effect|all)\n";
    std::cout << "  voyabon compile <project-path>                   Compile cards/*.dsl into "
                 "cards/*.json\n";
    std::cout << "  voyabon check <project-path> [--no-compile] [--no-simulate]\n";
    std::cout << "                                                   Build-play-read-fix loop\n";
    std::cout << "  voyabon run <project-path>                      Play the CardForge duel\n";
    std::cout << "  voyabon archive <project-path> [--log PATH]     Archive one match to JSONL\n";
    std::cout << "  voyabon replay <log-path> --project <path> --match <id> --to-tick <N>\n";
    std::cout << "                                                   Seek a past tick\n";
    std::cout << "  voyabon simulate <project-path> --matches <N> [--jobs <J>] [--log PATH]\n";
    std::cout << "                                                   Headless mass-simulation\n";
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

}  // namespace

int main(int argc, char** argv) {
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

    if (command == "compile") {
        if (argc < 3) {
            std::cout << "error: compile requires a project path\n";
            printUsage();
            return 2;
        }
        return compileCommand(argv[2]);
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
                try {
                    toTick = std::stoull(argv[++i]);
                } catch (...) {
                    std::cout << "error: --to-tick must be an integer\n";
                    return 2;
                }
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
                try {
                    matches = static_cast<std::uint32_t>(std::stoul(argv[++i]));
                } catch (...) {
                    std::cout << "error: --matches must be a positive integer\n";
                    return 2;
                }
            } else if (arg == "--jobs" && i + 1 < argc) {
                try {
                    jobs = static_cast<std::uint32_t>(std::stoul(argv[++i]));
                } catch (...) {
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

    std::cout << "error: unknown command '" << command << "'\n";
    printUsage();
    return 2;
}
