// voyabon-cli - Voyabon headless runner.
// Milestones 1-4: `validate`, `run` (play a duel match, print replay + result),
// `archive` (write an append-only replay log), `replay` (seek a past tick),
// `simulate` (headless mass-simulation). M6b adds `compile` (cards/*.dsl ->
// cards/*.json). M6c adds `check` (in-process build-play-read-fix loop:
// compile -> validate -> run -> structured diagnostics). Machine-readable JSON.
#include <chrono>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "voyabon/agent.hpp"
#include "voyabon/dsl.hpp"
#include "voyabon/duel_config.hpp"
#include "voyabon/duel_schema.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/project_session.hpp"
#include "voyabon/replay.hpp"
#include "voyabon/schema.hpp"

namespace {

void printUsage() {
    std::cout << "voyabon - headless runner (AI-first, machine-readable output)\n";
    std::cout << "Usage:\n";
    std::cout << "  voyabon validate <project-path>                  Validate a project tree "
                 "against the schema\n";
    std::cout << "  voyabon schema [--kind K]                        Export JSON Schema "
                 "(project|card|match_config|deck|effect|duel|duel_effect|all)\n";
    std::cout << "  voyabon compile <project-path>                   Compile cards/*.dsl into "
                 "cards/*.json\n";
    std::cout << "  voyabon check <project-path> [--no-compile] [--no-simulate]\n";
    std::cout << "                                                   Build-play-read-fix loop: "
                 "compile, validate, run, diagnose\n";
    std::cout << "  voyabon run <project-path>                      Play the CardForge duel and "
                 "print the replay\n";
    std::cout
        << "  voyabon archive <project-path> [--log PATH]     Archive one match to a JSONL log\n";
    std::cout << "  voyabon replay <log-path> --project <path> --match <id> --to-tick <N>\n";
    std::cout << "                                                   Seek a past tick by "
                 "checkpoint + tail replay\n";
    std::cout << "  voyabon simulate <project-path> --matches <N> [--jobs <J>] [--log PATH]\n";
    std::cout << "                                                   Headless mass-simulation (J = "
                 "0 = hardware)\n";
    std::cout << "  voyabon --help                                   Show this help\n";
}

int schemaCommand(const std::string& kind) {
    nlohmann::json schema;
    if (kind == "all") {
        schema = voyabon::duel::schema::projectBundle();
    } else if (kind == "project") {
        schema = voyabon::core::schema::projectFile();
    } else if (kind == "card") {
        schema = voyabon::core::schema::cardFile();
    } else if (kind == "match_config") {
        schema = voyabon::core::schema::matchConfigFile();
    } else if (kind == "deck") {
        schema = voyabon::core::schema::deckFile();
    } else if (kind == "effect") {
        schema = voyabon::core::schema::effectRecord();
    } else if (kind == "duel") {
        schema = voyabon::duel::schema::duelFile();
    } else if (kind == "duel_effect") {
        schema = voyabon::duel::schema::duelEffect();
    } else {
        std::cout << "error: unknown schema kind '" << kind
                  << "' (expected project|card|match_config|deck|effect|duel|duel_effect|all)\n";
        return 2;
    }
    std::cout << schema.dump(2) << std::endl;
    return 0;
}

int validateCommand(const std::string& projectPath) {
    auto loaded = voyabon::duel::loadProjectSession(projectPath);

    nlohmann::json output = nlohmann::json({});
    output["errors"] = nlohmann::json::array();
    for (const auto& error : loaded.errors) {
        output["errors"].push_back(error.toJSON());
    }
    output["valid"] = loaded.valid;
    std::cout << output.dump(2) << std::endl;

    return loaded.valid ? 0 : 1;
}

int compileCommand(const std::string& projectPath) {
    auto result = voyabon::dsl::compileProject(std::filesystem::path(projectPath));
    std::cout << result.toJSON().dump(2) << std::endl;
    return result.valid ? 0 : 1;
}

int checkCommand(const std::string& projectPath, bool compile, bool simulate) {
    voyabon::agent::CheckOptions options;
    options.compile = compile;
    options.simulate = simulate;

    auto report = voyabon::agent::checkProject(projectPath, options);
    std::cout << report.toJSON().dump(2) << std::endl;
    return report.ok ? 0 : 1;
}

int runCommand(const std::string& projectPath) {
    auto loaded = voyabon::duel::loadProjectSession(projectPath);
    if (!loaded.valid) {
        nlohmann::json output = nlohmann::json({});
        output["valid"] = false;
        output["errors"] = nlohmann::json::array();
        for (const auto& error : loaded.errors) {
            output["errors"].push_back(error.toJSON());
        }
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    auto summary = voyabon::duel::runDuel(*loaded.project, *loaded.config);
    std::cout << summary.toJSON().dump(2) << std::endl;
    return summary.ok ? 0 : 1;
}

std::string defaultLogPath() {
    return "replays.jsonl";
}

int archiveCommand(const std::string& projectPath, const std::string& logPath) {
    auto loaded = voyabon::duel::loadProjectSession(projectPath);
    if (!loaded.valid) {
        nlohmann::json output = nlohmann::json({});
        output["valid"] = false;
        output["errors"] = nlohmann::json::array();
        for (const auto& error : loaded.errors) {
            output["errors"].push_back(error.toJSON());
        }
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    auto outcome = voyabon::replay::archiveMatch(*loaded.project, *loaded.config, logPath);
    auto& summary = outcome.summary;

    nlohmann::json output = nlohmann::json({});
    output["valid"] = summary.ok;
    output["match_id"] = outcome.matchId;
    output["archive"] = logPath;
    if (!summary.ok) {
        output["errors"] = nlohmann::json::array({summary.error.toJSON()});
    } else {
        output["winner"] = summary.winner;
        output["reason"] = summary.reason;
        output["turn_count"] = summary.state.tickCount;
    }
    std::cout << output.dump(2) << std::endl;
    return summary.ok ? 0 : 1;
}

int replayCommand(const std::string& logPath, const std::string& projectPath,
                  const std::string& matchId, std::uint64_t toTick) {
    auto loaded = voyabon::duel::loadProjectSession(projectPath);
    if (!loaded.valid) {
        nlohmann::json output = nlohmann::json({});
        output["valid"] = false;
        output["errors"] = nlohmann::json::array();
        for (const auto& error : loaded.errors) {
            output["errors"].push_back(error.toJSON());
        }
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    auto events = voyabon::replay::readLog(std::filesystem::path(logPath));
    if (!events.has_value()) {
        nlohmann::json output = nlohmann::json({});
        output["valid"] = false;
        output["errors"] = nlohmann::json::array({events.error().toJSON()});
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    auto state = voyabon::replay::seekTo(*events, *loaded.project, matchId, toTick);
    if (!state.has_value()) {
        nlohmann::json output = nlohmann::json({});
        output["valid"] = false;
        output["errors"] = nlohmann::json::array({state.error().toJSON()});
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    nlohmann::json output = nlohmann::json({});
    output["valid"] = true;
    output["match_id"] = matchId;
    output["to_tick"] = toTick;
    output["state"] = state->toJSON();
    std::cout << output.dump(2) << std::endl;
    return 0;
}

int simulateCommand(const std::string& projectPath, std::uint32_t matches, std::uint32_t jobs,
                    const std::string& logPath) {
    auto loaded = voyabon::duel::loadProjectSession(projectPath);
    if (!loaded.valid) {
        nlohmann::json output = nlohmann::json({});
        output["valid"] = false;
        output["errors"] = nlohmann::json::array();
        for (const auto& error : loaded.errors) {
            output["errors"].push_back(error.toJSON());
        }
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    const auto logOption =
        logPath.empty() ? std::nullopt : std::optional<std::filesystem::path>(logPath);
    auto started = std::chrono::steady_clock::now();
    auto result =
        voyabon::replay::runSimulation(*loaded.project, *loaded.config, matches, jobs, logOption);
    auto elapsed = std::chrono::steady_clock::now() - started;

    nlohmann::json output = result.toJSON();
    output["valid"] = result.allOk;
    std::cout << output.dump(2) << std::endl;

    const double seconds = std::chrono::duration<double>(elapsed).count();
    if (result.matches > 0 && seconds > 0.0) {
        std::cerr << "throughput: " << (result.matches / seconds) << " matches/sec "
                  << "(" << result.totalActions << " actions in " << seconds << "s)" << std::endl;
    }
    return result.allOk ? 0 : 1;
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
