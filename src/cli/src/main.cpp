// voyabon-cli - Voyabon headless runner.
// Milestone 1: `voyabon validate <project>` (machine-readable JSON output).
#include <iostream>
#include <string>

#include "voyabon/loader.hpp"

namespace {

void printUsage() {
    std::cout << "voyabon - headless runner (AI-first, machine-readable output)\n";
    std::cout << "Usage:\n";
    std::cout << "  voyabon validate <project-path>   Validate a project tree against the schema\n";
    std::cout << "  voyabon --help                    Show this help\n";
}

int validateCommand(const std::string& projectPath) {
    auto result = voyabon::core::loadProject(std::filesystem::path(projectPath));

    // Machine-readable output: a single structured JSON record.
    nlohmann::json output = nlohmann::json({});
    output["errors"] = nlohmann::json::array();
    for (const auto& error : result.errors) {
        output["errors"].push_back(error.toJSON());
    }
    output["valid"] = result.valid;
    std::cout << output.dump(2) << std::endl;

    return result.valid ? 0 : 1;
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

    std::cout << "error: unknown command '" << command << "'\n";
    printUsage();
    return 2;
}
