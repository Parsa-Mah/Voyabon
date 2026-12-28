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

#include "cli_internal.hpp"

namespace voyabon::cli {

int runCli(int argc, char** argv) {
    voyabon::platform::configureStandardStreams();
    std::vector<std::string> arguments = voyabon::platform::commandLineArguments(argc, argv);
    std::vector<char*> argumentPointers;
    argumentPointers.reserve(arguments.size());
    for (std::string& argument : arguments)
        argumentPointers.push_back(argument.data());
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

    if (command == "format-check") {
        if (argc < 3) {
            std::cout << "error: format-check requires a project path\n";
            printUsage();
            return 2;
        }
        std::string deckId;
        std::string rulesPath;
        for (int i = 3; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--deck" && i + 1 < argc) {
                deckId = argv[++i];
            } else if (arg == "--format" && i + 1 < argc) {
                rulesPath = argv[++i];
            } else {
                std::cout << "error: unknown format-check option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        if (deckId.empty()) {
            std::cout << "error: format-check requires --deck\n";
            printUsage();
            return 2;
        }
        return formatCheckCommand(argv[2], deckId, rulesPath);
    }

    if (command == "series") {
        if (argc < 3) {
            std::cout << "error: series requires a project path\n";
            printUsage();
            return 2;
        }
        std::uint32_t bestOf = 1;
        std::optional<std::uint64_t> seed;
        std::string rulesPath;
        std::string sideboardsPath;
        for (int i = 3; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--best-of" && i + 1 < argc) {
                if (!parseUint32(argv[++i], bestOf) || bestOf == 0) {
                    std::cout << "error: --best-of must be a positive integer\n";
                    return 2;
                }
            } else if (arg == "--seed" && i + 1 < argc) {
                if (!parseSeedText(argv[++i], seed)) {
                    std::cout << "error: --seed must be a 64-bit hex or decimal integer\n";
                    return 2;
                }
            } else if (arg == "--format" && i + 1 < argc) {
                rulesPath = argv[++i];
            } else if (arg == "--sideboards" && i + 1 < argc) {
                sideboardsPath = argv[++i];
            } else {
                std::cout << "error: unknown series option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        return seriesCommand(argv[2], bestOf, seed, rulesPath, sideboardsPath);
    }

    if (command == "sealed") {
        if (argc < 3) {
            std::cout << "error: sealed requires a project path\n";
            printUsage();
            return 2;
        }
        voyabon::duel::SealedOptions options;
        for (int i = 3; i < argc; ++i) {
            std::string arg = argv[i];
            std::uint32_t value = 0;
            if (arg == "--seats" && i + 1 < argc) {
                if (!parseUint32(argv[++i], value)) {
                    std::cout << "error: --seats must be a positive integer\n";
                    return 2;
                }
                options.seats = value;
            } else if (arg == "--packs" && i + 1 < argc) {
                if (!parseUint32(argv[++i], value)) {
                    std::cout << "error: --packs must be a positive integer\n";
                    return 2;
                }
                options.packsPerSeat = value;
            } else if (arg == "--cards" && i + 1 < argc) {
                if (!parseUint32(argv[++i], value)) {
                    std::cout << "error: --cards must be a positive integer\n";
                    return 2;
                }
                options.cardsPerPack = value;
            } else if (arg == "--copies" && i + 1 < argc) {
                if (!parseUint32(argv[++i], value)) {
                    std::cout << "error: --copies must be a positive integer\n";
                    return 2;
                }
                options.cardCopiesPerPack = value;
            } else if (arg == "--seed" && i + 1 < argc) {
                if (!parseSeedText(argv[++i], options.seed)) {
                    std::cout << "error: --seed must be a 64-bit hex or decimal integer\n";
                    return 2;
                }
            } else {
                std::cout << "error: unknown sealed option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        return sealedCommand(argv[2], options);
    }

    if (command == "draft") {
        if (argc < 3) {
            std::cout << "error: draft requires a project path\n";
            printUsage();
            return 2;
        }
        voyabon::duel::DraftOptions options;
        for (int i = 3; i < argc; ++i) {
            std::string arg = argv[i];
            std::uint32_t value = 0;
            if (arg == "--seats" && i + 1 < argc) {
                if (!parseUint32(argv[++i], value)) {
                    std::cout << "error: --seats must be a positive integer\n";
                    return 2;
                }
                options.seats = value;
            } else if (arg == "--packs" && i + 1 < argc) {
                if (!parseUint32(argv[++i], value)) {
                    std::cout << "error: --packs must be a positive integer\n";
                    return 2;
                }
                options.packsPerSeat = value;
            } else if (arg == "--cards" && i + 1 < argc) {
                if (!parseUint32(argv[++i], value)) {
                    std::cout << "error: --cards must be a positive integer\n";
                    return 2;
                }
                options.cardsPerPack = value;
            } else if (arg == "--copies" && i + 1 < argc) {
                if (!parseUint32(argv[++i], value)) {
                    std::cout << "error: --copies must be a positive integer\n";
                    return 2;
                }
                options.cardCopiesPerPack = value;
            } else if (arg == "--seed" && i + 1 < argc) {
                if (!parseSeedText(argv[++i], options.seed)) {
                    std::cout << "error: --seed must be a 64-bit hex or decimal integer\n";
                    return 2;
                }
            } else {
                std::cout << "error: unknown draft option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        return draftCommand(argv[2], options);
    }

    if (command == "tournament") {
        if (argc < 3) {
            std::cout << "error: tournament requires a project path\n";
            printUsage();
            return 2;
        }
        std::uint32_t bestOf = 1;
        std::optional<std::uint64_t> seed;
        std::string rulesPath;
        std::vector<std::string> deckIds;
        for (int i = 3; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--best-of" && i + 1 < argc) {
                if (!parseUint32(argv[++i], bestOf) || bestOf == 0) {
                    std::cout << "error: --best-of must be a positive integer\n";
                    return 2;
                }
            } else if (arg == "--seed" && i + 1 < argc) {
                if (!parseSeedText(argv[++i], seed)) {
                    std::cout << "error: --seed must be a 64-bit hex or decimal integer\n";
                    return 2;
                }
            } else if (arg == "--format" && i + 1 < argc) {
                rulesPath = argv[++i];
            } else if (arg == "--decks" && i + 1 < argc) {
                std::string deckList = argv[++i];
                if (deckList != "all") deckIds = splitTags(deckList);
            } else {
                std::cout << "error: unknown tournament option '" << arg << "'\n";
                printUsage();
                return 2;
            }
        }
        return tournamentCommand(argv[2], bestOf, seed, rulesPath, deckIds);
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
                std::cout << "error: unknown code " << subcommand << " option '" << arg << "'\n";
                return 2;
            }
        }
        const std::vector<std::string> allowed =
            subcommand == "search"
                ? std::vector<std::string>{"query", "kinds", "limit", "docs"}
                : std::vector<std::string>{"script",     "script-file",     "token",
                                           "socket",     "listen",          "max-calls",
                                           "timeout-ms", "max-output-bytes"};
        for (const auto& [key, unused] : values) {
            (void)unused;
            if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) {
                std::cout << "error: unknown code " << subcommand << " option '--" << key << "'\n";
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

}  // namespace voyabon::cli

int main(int argc, char** argv) {
    try {
        return voyabon::cli::runCli(argc, argv);
    } catch (const std::exception&) {
        nlohmann::json output{
            {"valid", false},
            {"error", {{"code", "internal-error"}, {"message", "unexpected CLI error"}}}};
        std::cout << output.dump(2) << std::endl;
        return 1;
    } catch (...) {
        nlohmann::json output{
            {"valid", false},
            {"error", {{"code", "internal-error"}, {"message", "unexpected CLI error"}}}};
        std::cout << output.dump(2) << std::endl;
        return 1;
    }
}
