// voyabon-cli - Voyabon headless runner.
// Milestones 1-2: `voyabon validate <project>` (machine-readable JSON output)
// and `voyabon run <project>` (play a duel match, print replay + result).
#include <filesystem>
#include <iostream>
#include <string>

#include "voyabon/duel_config.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/loader.hpp"

namespace {

void printUsage() {
    std::cout << "voyabon - headless runner (AI-first, machine-readable output)\n";
    std::cout << "Usage:\n";
    std::cout << "  voyabon validate <project-path>   Validate a project tree against the schema\n";
    std::cout << "  voyabon run <project-path>      Play the CardForge duel and print the replay\n";
    std::cout << "  voyabon --help                   Show this help\n";
}

int validateCommand(const std::string& projectPath) {
    auto result = voyabon::core::loadProject(std::filesystem::path(projectPath));

    // If the project carries a duel config (CardForge), validate it too.
    // A project without duel.json is valid as a core-only project. The duel
    // layer needs the parsed project, so this stage only runs when the core
    // validates cleanly.
    std::vector<voyabon::core::ErrorRecord> duelErrors;
    bool duelValid = true;
    const auto duelPath = std::filesystem::path(projectPath) / "duel.json";
    if (result.valid && std::filesystem::exists(duelPath)) {
        auto duelResult = voyabon::duel::loadDuelConfig(duelPath, *result.project);
        duelValid = duelResult.valid;
        duelErrors = duelResult.errors;
    }

    // Machine-readable output: a single structured JSON record.
    nlohmann::json output = nlohmann::json({});
    output["errors"] = nlohmann::json::array();
    for (const auto& error : result.errors) {
        output["errors"].push_back(error.toJSON());
    }
    for (const auto& error : duelErrors) {
        output["errors"].push_back(error.toJSON());
    }
    output["valid"] = result.valid && duelValid;
    std::cout << output.dump(2) << std::endl;

    return output["valid"].get<bool>() ? 0 : 1;
}

int runCommand(const std::string& projectPath) {
    auto result = voyabon::core::loadProject(std::filesystem::path(projectPath));
    if (!result.valid) {
        nlohmann::json output = nlohmann::json({});
        output["valid"] = false;
        output["errors"] = nlohmann::json::array();
        for (const auto& error : result.errors) {
            output["errors"].push_back(error.toJSON());
        }
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    const auto duelPath = std::filesystem::path(projectPath) / "duel.json";
    auto duelResult = voyabon::duel::loadDuelConfig(duelPath, *result.project);
    if (!duelResult.valid) {
        nlohmann::json output = nlohmann::json({});
        output["valid"] = false;
        output["errors"] = nlohmann::json::array();
        for (const auto& error : duelResult.errors) {
            output["errors"].push_back(error.toJSON());
        }
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    auto summary = voyabon::duel::runDuel(*result.project, *duelResult.config);
    std::cout << summary.toJSON().dump(2) << std::endl;
    return summary.ok ? 0 : 1;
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

    if (command == "validate") {
        if (argc < 3) {
            std::cout << "error: validate requires a project path\n";
            printUsage();
            return 2;
        }
        return validateCommand(argv[2]);
    }

    if (command == "run") {
        if (argc < 3) {
            std::cout << "error: run requires a project path\n";
            printUsage();
            return 2;
        }
        return runCommand(argv[2]);
    }

    std::cout << "error: unknown command '" << command << "'\n";
    printUsage();
    return 2;
}
