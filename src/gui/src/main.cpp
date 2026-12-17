// voyabon-gui - viewport entry point (Dear ImGui + SDL3).
//
// D-08 split: this file owns only argument parsing and dispatch. The viewport
// state and rules-API boundary live in viewport.*, rendering in render.*,
// project loading in project_io.*, the headless check in smoke.*, and the
// SDL/ImGui bootstrap in window.*.
//
// The viewport is a human-facing viewer over the same deterministic core. It
// READS DuelState and WRITES only through the duel rules API
// (getLegalActions() -> applyAction()) - no raw state mutation behind the
// engine's back. The diagnostics pane renders the voyabon-agent check report
// and can re-run the loop (optionally compiling cards/*.dsl first).
//
// Usage:
//   voyabon-gui <project-path>          open the windowed viewport
//   voyabon-gui <project-path> --smoke  headless check: load + validate, create
//                                       a duel, apply one legal action, print a
//                                       JSON result, exit 0/1 (no display needed)
//
// Windowed mode needs a display (WSLg / X11). Smoke mode is the dev-loop gate
// for this target - it exercises the same core/duel wiring without SDL video.
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <SDL3/SDL_main.h>

#include "project_io.hpp"
#include "smoke.hpp"
#include "voyabon/platform.hpp"
#include "window.hpp"

namespace {

void printUsage() {
    std::cout << "voyabon-gui - viewport (Dear ImGui + SDL3)\n";
    std::cout << "Usage:\n";
    std::cout << "  voyabon-gui <project-path>           Open the windowed viewport\n";
    std::cout << "  voyabon-gui <project-path> --play    Open the Play workspace directly\n";
    std::cout << "  voyabon-gui <project-path> --workspace NAME\n";
    std::cout << "                                       home|art|design|code|ai-ops|play\n";
    std::cout << "  voyabon-gui <project-path> --smoke   Headless check (no display needed)\n";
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
    std::string projectPath;
    std::string initialWorkspace;
    bool smoke = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--smoke") {
            smoke = true;
        } else if (arg == "--play") {
            initialWorkspace = "play";
        } else if (arg == "--workspace" && i + 1 < argc) {
            initialWorkspace = argv[++i];
        } else if (arg == "--help" || arg == "-h") {
            printUsage();
            return 0;
        } else if (!arg.empty() && arg[0] == '-') {
            std::cerr << "error: unknown option '" << arg << "'\n";
            return 2;
        } else if (projectPath.empty()) {
            projectPath = arg;
        } else {
            std::cerr << "error: multiple project paths given\n";
            return 2;
        }
    }
    if (projectPath.empty()) {
        printUsage();
        return 2;
    }

    if (smoke) {
        return voyabon::gui::runSmoke(projectPath);
    }

    auto loaded = voyabon::gui::loadAndValidate(projectPath);
    if (!loaded.valid || !loaded.project.has_value() || !loaded.config.has_value()) {
        nlohmann::json output = nlohmann::json::object();
        output["valid"] = false;
        output["errors"] = nlohmann::json::array();
        for (const auto& error : loaded.errors) {
            output["errors"].push_back(error.toJSON());
        }
        if (loaded.valid && !loaded.config.has_value()) {
            output["errors"].push_back(nlohmann::json{
                {"code", "missing-duel-config"},
                {"message", "the viewport requires a duel.json (CardForge duel layer)"},
                {"context", nlohmann::json::object()}});
        }
        std::cout << output.dump(2) << std::endl;
        return 1;
    }
    return voyabon::gui::runWindowed(std::move(loaded), initialWorkspace);
}
