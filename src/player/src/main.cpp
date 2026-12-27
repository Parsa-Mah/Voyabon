// voyabon-player - standalone minimal player over the deterministic duel loop.
//
// Usage:
//   voyabon-player <project-or-package-path>            open the SDL_GPU
//                                                       direct-swapchain Play window
//   voyabon-player <project-or-package-path> --render2d explicit render2d Play
//                                                       view (default; compatibility flag)
//   voyabon-player <project-or-package-path> --smoke    headless fixed-seed
//                                                       fixed-step playthrough
//   voyabon-player <project-or-package-path> --seed N   deterministic override
//                                                       (decimal or 0x hex)
//   voyabon-player --help
//
// A package directory produced by `voyabon build` contains build-manifest.json
// and project/; the player auto-detects it. The player only reads project
// documents and never mutates project state.
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#if defined(__ANDROID__) || (defined(TARGET_OS_IOS) && TARGET_OS_IOS)
// SDL3 mobile entry point: Android's SDLActivity resolves SDL_main from
// libmain.so; iOS/SDL's UIApplicationMain path needs the header-only glue.
#include <SDL3/SDL_main.h>
#endif

#include "voyabon/platform.hpp"
#include "voyabon/player.hpp"

namespace {

void printUsage() {
    std::cout << "voyabon-player - minimal CardForge player\n";
    std::cout << "Usage:\n";
    std::cout << "  voyabon-player <project-or-package-path>\n";
    std::cout << "                                       Open the SDL_GPU Play window\n";
    std::cout << "  voyabon-player <project-or-package-path> --render2d\n";
    std::cout << "                                       Explicit render2d Play view (default)\n";
    std::cout << "  voyabon-player <project-or-package-path> --smoke [--seed N]\n";
    std::cout << "                                       Headless fixed-seed playthrough (JSON)\n";
    std::cout << "  voyabon-player <project-or-package-path> [--data-dir DIR]\n";
    std::cout << "                                       Player data root for profile/saves\n";
    std::cout << "                                       (default: per-user config dir)\n";
    std::cout << "  voyabon-player --help                Show this help\n";
}

bool parseSeed(const std::string& text, std::uint64_t& value) {
    if (text.empty()) return false;
    int base = 10;
    const char* begin = text.data();
    const char* end = text.data() + text.size();
    if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        base = 16;
        begin += 2;
    }
    auto result = std::from_chars(begin, end, value, base);
    return result.ec == std::errc() && result.ptr == end;
}

}  // namespace

int main(int argc, char** argv) {
    voyabon::platform::configureStandardStreams();
    std::vector<std::string> arguments = voyabon::platform::commandLineArguments(argc, argv);

    std::string path;
    bool smoke = false;
    std::optional<std::uint64_t> seed;
    std::optional<std::string> dataDir;
    for (std::size_t i = 1; i < arguments.size(); ++i) {
        const std::string& arg = arguments[i];
        if (arg == "--help" || arg == "-h") {
            printUsage();
            return 0;
        }
        if (arg == "--smoke") {
            smoke = true;
        } else if (arg == "--render2d") {
            // The SDL_GPU render2d Play view is the default windowed view (M8.3);
            // keep accepting the flag for scripts and documented compatibility.
        } else if (arg == "--data-dir" && i + 1 < arguments.size()) {
            dataDir = arguments[++i];
        } else if (arg == "--seed" && i + 1 < arguments.size()) {
            std::uint64_t value = 0;
            if (!parseSeed(arguments[++i], value)) {
                std::cerr << "error: --seed requires an unsigned decimal or 0x hex integer\n";
                return 2;
            }
            seed = value;
        } else if (!arg.empty() && arg[0] == '-') {
            std::cerr << "error: unknown option '" << arg << "'\n";
            return 2;
        } else if (path.empty()) {
            path = arg;
        } else {
            std::cerr << "error: multiple project or package paths given\n";
            return 2;
        }
    }
    if (path.empty()) {
        printUsage();
        return 2;
    }

    if (smoke) {
        return voyabon::player::runSmoke(path, seed);
    }
    auto loaded = voyabon::player::loadPlayerProject(path);
    if (!loaded.valid) {
        nlohmann::json output = nlohmann::json::object();
        output["valid"] = false;
        output["errors"] = nlohmann::json::array();
        for (const auto& error : loaded.errors)
            output["errors"].push_back(error.toJSON());
        std::cout << output.dump(2) << std::endl;
        return 1;
    }
    std::string renderError;
    voyabon::player::PlayerRunOptions runOptions;
    if (dataDir.has_value()) runOptions.dataRoot = std::filesystem::path(*dataDir);
    if (std::optional<int> result =
            voyabon::player::runRender2dWindowed(loaded, runOptions, &renderError)) {
        return *result;
    }
    std::cerr << "error: SDL_GPU Play view unavailable: " << renderError << "\n";
    return 1;
}
