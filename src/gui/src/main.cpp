// voyabon-gui - viewport (Dear ImGui + SDL3) - M6a: render + play mode,
// M6c: build-play-read-fix diagnostics pane.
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

#include <SDL3/SDL.h>

#include <cstdint>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include "voyabon/agent.hpp"
#include "voyabon/duel_config.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/project_session.hpp"

namespace {

// --- Project loading (same contract as the CLI: core + optional duel.json) ---

struct LoadedProject {
    std::string path;
    std::optional<voyabon::core::Project> project;
    std::optional<voyabon::duel::DuelConfig> config;
    std::vector<voyabon::core::ErrorRecord> errors;
    bool valid = false;
};

LoadedProject loadAndValidate(const std::string& projectPath) {
    LoadedProject result;
    result.path = projectPath;
    auto session = voyabon::duel::loadProjectSession(projectPath);
    result.project = std::move(session.project);
    result.config = std::move(session.config);
    result.errors = std::move(session.errors);
    result.valid = session.valid;
    return result;
}

const voyabon::core::CardDefinition* findCard(const voyabon::core::Project& project,
                                              const std::string& cardId) {
    for (const auto& card : project.cards) {
        if (card.id == cardId) return &card;
    }
    return nullptr;
}

// --- Match-end conditions (mirrors the duel run loop; UI-level only) --------

enum class MatchOutcome { InProgress, Eliminated, MaxTicks, Stalemate };

MatchOutcome matchOutcome(const voyabon::duel::DuelState& state,
                          const voyabon::core::Project& project) {
    if (state.winner >= 0) return MatchOutcome::Eliminated;
    if (state.tickCount >= project.matchConfig.maxTicks) return MatchOutcome::MaxTicks;
    bool bothEmpty = true;
    for (const auto& player : state.players) {
        if (!player.hand.empty() || !player.deck.empty()) {
            bothEmpty = false;
            break;
        }
    }
    if (bothEmpty) return MatchOutcome::Stalemate;
    return MatchOutcome::InProgress;
}

const char* outcomeLabel(MatchOutcome outcome) {
    switch (outcome) {
        case MatchOutcome::Eliminated: return "eliminated";
        case MatchOutcome::MaxTicks:   return "max_ticks";
        case MatchOutcome::Stalemate:  return "stalemate";
        default:                       return "in_progress";
    }
}

// --- Viewport state (deterministic state + UI-only bookkeeping) -------------

struct LogEntry {
    std::uint64_t tick = 0;  // tick of the applied action
    std::string player;
    std::string action;      // "play" | "end_turn"
    std::string cardId;
    std::int32_t damage = 0;
    std::int32_t heal = 0;
    std::int32_t draw = 0;
};

struct ViewportState {
    // Owned so a successful compile can swap in the regenerated cards.
    std::optional<voyabon::core::Project> project;
    std::optional<voyabon::duel::DuelConfig> config;
    voyabon::duel::DuelState duel;
    std::vector<LogEntry> log;
    std::string error;       // last rules-API error (UI only)
    std::string projectPath;
    voyabon::agent::CheckReport check;  // last build-play-read-fix report
    bool hasCheck = false;
};

void restart(ViewportState& viewport) {
    auto fresh = voyabon::duel::createDuel(*viewport.project, *viewport.config);
    if (fresh) {
        viewport.duel = *fresh;
        viewport.log.clear();
        viewport.error.clear();
    } else {
        viewport.error = fresh.error().toJSON().dump();
    }
}

bool applyDuelAction(ViewportState& viewport, const voyabon::core::Project& project,
                     const voyabon::duel::DuelAction& action) {
    const std::uint64_t nextTick = viewport.duel.tickCount + 1;
    const std::string actor = viewport.duel.players[viewport.duel.currentPlayer].id;

    auto result = voyabon::duel::applyAction(viewport.duel, action, project);
    if (!result) {
        viewport.error = result.error().toJSON().dump();
        return false;
    }

    LogEntry entry;
    entry.tick = nextTick;
    entry.player = actor;
    if (action.type == voyabon::duel::DuelActionType::PlayCard) {
        const auto effects = voyabon::duel::cardEffectSummary(project, action.cardId);
        entry.action = "play";
        entry.cardId = action.cardId;
        entry.damage = effects.damage;
        entry.heal = effects.heal;
        entry.draw = effects.draw;
    } else {
        entry.action = "end_turn";
    }
    viewport.log.push_back(std::move(entry));
    viewport.duel = *result;
    viewport.error.clear();
    return true;
}

// --- Diagnostics (M6c build-play-read-fix loop) ------------------------------

// Reload the project from disk after a successful compile and restart the duel
// on the regenerated cards. Returns false (and sets viewport.error) if the
// on-disk project no longer validates.
bool reloadProject(ViewportState& viewport) {
    auto loaded = loadAndValidate(viewport.projectPath);
    if (!loaded.valid || !loaded.project.has_value() || !loaded.config.has_value()) {
        viewport.error = "reload failed: the compiled project no longer validates";
        return false;
    }
    viewport.project = std::move(*loaded.project);
    viewport.config = std::move(*loaded.config);
    restart(viewport);
    return viewport.error.empty();
}

void runCheck(ViewportState& viewport, bool compile) {
    voyabon::agent::CheckOptions options;
    options.compile = compile;
    options.simulate = true;
    viewport.check = voyabon::agent::checkProject(viewport.projectPath, options);
    viewport.hasCheck = true;
    // A successful compile rewrites cards/*.json; reload so the viewport plays
    // the newly generated cards instead of the stale in-memory project.
    if (compile && viewport.check.compile.ok) {
        reloadProject(viewport);
    }
}

ImVec4 severityColor(const std::string& severity) {
    if (severity == "error") return ImVec4(1.0f, 0.45f, 0.40f, 1.0f);
    if (severity == "warning") return ImVec4(0.95f, 0.80f, 0.30f, 1.0f);
    return ImVec4(0.55f, 0.75f, 0.95f, 1.0f);
}

void drawDiagnostics(ViewportState& viewport) {
    if (!ImGui::CollapsingHeader("Diagnostics - build-play-read-fix (M6c)",
                                 ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }

    if (ImGui::Button("Run check")) {
        runCheck(viewport, /*compile=*/false);
    }
    ImGui::SameLine();
    if (ImGui::Button("Compile + check")) {
        runCheck(viewport, /*compile=*/true);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(compile writes cards/*.json; the viewport reloads on success)");

    if (!viewport.hasCheck) {
        ImGui::TextDisabled("not run yet");
        return;
    }

    const auto& report = viewport.check;
    ImGui::TextColored(report.ok ? ImVec4(0.35f, 0.90f, 0.45f, 1.0f)
                                 : ImVec4(1.0f, 0.45f, 0.40f, 1.0f),
                       "%s", report.ok ? "ok" : "errors");
    ImGui::SameLine();
    ImGui::TextDisabled("| compile %s | load %s | validate %s | simulate %s",
                        report.compile.ran ? (report.compile.ok ? "ok" : "fail") : "skip",
                        report.load.ran ? (report.load.ok ? "ok" : "fail") : "skip",
                        report.validate.ran ? (report.validate.ok ? "ok" : "fail") : "skip",
                        report.simulate.ran ? (report.simulate.ok ? "ok" : "fail") : "skip");

    if (report.summary.has_value()) {
        ImGui::Text("match: winner %s (%s) after %llu tick(s)",
                    report.summary->winner.c_str(), report.summary->reason.c_str(),
                    static_cast<unsigned long long>(report.summary->state.tickCount));
    }

    ImGui::BeginChild("diagnostics-log", ImVec2(0.0f, 150.0f), ImGuiChildFlags_Borders);
    for (const auto& diagnostic : report.diagnostics) {
        ImGui::TextColored(severityColor(diagnostic.severity), "[%s/%s] %s: %s",
                           diagnostic.severity.c_str(),
                           voyabon::agent::stageName(diagnostic.stage),
                           diagnostic.code.c_str(), diagnostic.message.c_str());
    }
    ImGui::EndChild();
}

// --- Rendering ---------------------------------------------------------------

/// Short human-readable effect line for a card button/log (UI only).
std::string cardEffectText(const voyabon::core::CardDefinition& card) {
    std::string text;
    for (const auto& effect : card.effects) {
        const std::int64_t amount = effect.payload.value("amount", std::int64_t{0});
        const std::string target =
            effect.payload.value("target", effect.type == "damage" ? "enemy" : "self");
        if (!text.empty()) text += ", ";
        text += std::to_string(amount) + " " + effect.type;
        if (effect.type == "draw") {
            if (target != "self") text += " for " + target;
        } else {
            text += " to " + target;
        }
    }
    return text;
}

void drawCardButton(ViewportState& viewport, const voyabon::core::Project& project,
                    const voyabon::core::CardInstance& instance, bool canPlay) {
    const auto* card = findCard(project, instance.cardId);
    std::string label = card != nullptr
        ? card->name + "  (cost " + std::to_string(card->cost) + ")"
        : instance.cardId;
    if (card != nullptr && !card->effects.empty()) {
        label += "\n" + cardEffectText(*card);
    }

    ImGui::PushID(static_cast<int>(instance.instanceId));
    if (canPlay) {
        if (ImGui::Button(label.c_str())) {
            applyDuelAction(viewport, project,
                voyabon::duel::DuelAction{voyabon::duel::DuelActionType::PlayCard,
                                          instance.cardId, instance.instanceId});
        }
    } else {
        ImGui::TextDisabled("%s", label.c_str());
    }
    ImGui::PopID();
}

void drawPlayerPanel(ViewportState& viewport, const voyabon::core::Project& project,
                     const voyabon::duel::DuelConfig& config, std::size_t index,
                     bool matchOver) {
    auto& player = viewport.duel.players[index];
    const bool isCurrent = !matchOver &&
        static_cast<std::int32_t>(index) == viewport.duel.currentPlayer;

    ImGui::BeginGroup();
    ImGui::Text("%s%s", player.id.c_str(), isCurrent ? "   <- current turn" : "");
    ImGui::Separator();

    const float hpFraction = config.hp == 0
        ? 0.0f
        : static_cast<float>(player.hp) / static_cast<float>(config.hp);
    const std::string hpLabel =
        std::to_string(player.hp) + " / " + std::to_string(config.hp) + " HP";
    ImGui::ProgressBar(hpFraction, ImVec2(-1.0f, 0.0f), hpLabel.c_str());

    const float manaFraction = player.maxMana == 0
        ? 0.0f
        : static_cast<float>(player.mana) / static_cast<float>(player.maxMana);
    const std::string manaLabel =
        std::to_string(player.mana) + " / " + std::to_string(player.maxMana) + " mana";
    ImGui::ProgressBar(manaFraction, ImVec2(-1.0f, 0.0f), manaLabel.c_str());

    ImGui::Text("deck: %zu card(s)   played: %zu card(s)",
                player.deck.size(), player.played.size());
    ImGui::Separator();
    ImGui::Text("hand (%zu):", player.hand.size());
    for (const auto& instance : player.hand) {
        const auto* card = findCard(project, instance.cardId);
        const bool affordable = card != nullptr &&
            static_cast<std::int64_t>(card->cost) <=
                static_cast<std::int64_t>(player.mana);
        drawCardButton(viewport, project, instance, isCurrent && affordable);
    }
    if (player.hand.empty()) {
        ImGui::TextDisabled("(empty)");
    }
    ImGui::EndGroup();
}

void drawViewport(ViewportState& viewport) {
    const auto& project = *viewport.project;
    const auto& config = *viewport.config;
    const MatchOutcome outcome = matchOutcome(viewport.duel, project);
    const bool matchOver = outcome != MatchOutcome::InProgress;

    const ImGuiViewport* mainViewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(mainViewport->WorkPos);
    ImGui::SetNextWindowSize(mainViewport->WorkSize);
    const ImGuiWindowFlags windowFlags =
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("Voyabon viewport", nullptr, windowFlags);

    // Header: project identity + tick + turn/result.
    ImGui::Text("%s  %s", project.name.c_str(), project.version.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("| tick %llu | %s",
                        static_cast<unsigned long long>(viewport.duel.tickCount),
                        matchOver ? outcomeLabel(outcome) : "in progress");
    if (matchOver) {
        ImGui::SameLine();
        if (outcome == MatchOutcome::Eliminated) {
            ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.45f, 1.0f), "| winner: %s",
                               viewport.duel.players[viewport.duel.winner].id.c_str());
        } else {
            ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f), "| result: %s",
                               outcomeLabel(outcome));
        }
    } else {
        ImGui::SameLine();
        ImGui::Text("| turn: %s",
                    viewport.duel.players[viewport.duel.currentPlayer].id.c_str());
    }
    ImGui::Separator();

    // Two player panels side by side.
    if (ImGui::BeginTable("players", 2,
                          ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_BordersInnerV)) {
        for (std::size_t i = 0; i < viewport.duel.players.size(); ++i) {
            ImGui::TableNextColumn();
            drawPlayerPanel(viewport, project, config, i, matchOver);
        }
        ImGui::EndTable();
    }

    ImGui::Separator();

    // Play-mode controls: every change goes through the rules API.
    if (!matchOver) {
        if (ImGui::Button("End turn")) {
            applyDuelAction(viewport, project, voyabon::duel::DuelAction{});
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(click a hand card above to play it)");
    } else {
        ImGui::TextDisabled("match over");
    }
    ImGui::SameLine();
    if (ImGui::Button("Restart")) {
        restart(viewport);
    }
    if (!viewport.error.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "rules error: %s",
                           viewport.error.c_str());
    }

    ImGui::Separator();
    drawDiagnostics(viewport);

    ImGui::Separator();
    ImGui::TextDisabled("action log (UI-only; game state changes only through applyAction)");
    ImGui::BeginChild("action-log", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
    for (const auto& entry : viewport.log) {
        if (entry.action == "play") {
            std::string outcome = std::to_string(entry.damage) + " damage";
            if (entry.heal > 0) outcome += ", " + std::to_string(entry.heal) + " heal";
            if (entry.draw > 0) outcome += ", draw " + std::to_string(entry.draw);
            ImGui::Text("t%llu  %s  plays %s (%s)",
                        static_cast<unsigned long long>(entry.tick), entry.player.c_str(),
                        entry.cardId.c_str(), outcome.c_str());
        } else {
            ImGui::Text("t%llu  %s  ends turn",
                        static_cast<unsigned long long>(entry.tick), entry.player.c_str());
        }
    }
    if (viewport.log.empty()) {
        ImGui::TextDisabled("(no actions yet)");
    }
    // Keep the log pinned to the newest entry unless the user scrolled up.
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f) {
        ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();

    ImGui::End();
}

// --- Entry points ------------------------------------------------------------

void printUsage() {
    std::cout << "voyabon-gui - viewport (Dear ImGui + SDL3)\n";
    std::cout << "Usage:\n";
    std::cout << "  voyabon-gui <project-path>           Open the windowed viewport\n";
    std::cout << "  voyabon-gui <project-path> --smoke   Headless check (no display needed)\n";
}

int runSmoke(const std::string& projectPath) {
    auto loaded = loadAndValidate(projectPath);

    nlohmann::json output = nlohmann::json::object();
    output["valid"] = loaded.valid;
    output["errors"] = nlohmann::json::array();
    for (const auto& error : loaded.errors) {
        output["errors"].push_back(error.toJSON());
    }
    output["ok"] = false;

    if (!loaded.valid || !loaded.project.has_value() || !loaded.config.has_value()) {
        if (loaded.valid && !loaded.config.has_value()) {
            output["errors"].push_back(nlohmann::json{
                {"code", "missing-duel-config"},
                {"message", "the viewport requires a duel.json (CardForge duel layer)"},
                {"context", nlohmann::json::object()}});
        }
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    auto duel = voyabon::duel::createDuel(*loaded.project, *loaded.config);
    if (!duel) {
        output["error"] = duel.error().toJSON();
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    const auto actions = voyabon::duel::getLegalActions(*duel, *loaded.project);
    output["legal_actions"] = actions.size();
    if (actions.empty()) {
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    auto applied = voyabon::duel::applyAction(*duel, actions.front(), *loaded.project);
    if (!applied) {
        output["error"] = applied.error().toJSON();
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    output["ok"] = true;
    output["tick"] = applied->tickCount;
    output["current_player"] = applied->players[applied->currentPlayer].id;
    std::cout << output.dump(2) << std::endl;
    return 0;
}

int runWindowed(LoadedProject loaded) {
    ViewportState viewport;
    viewport.projectPath = loaded.path;
    viewport.project = std::move(*loaded.project);
    viewport.config = std::move(*loaded.config);
    restart(viewport);
    if (!viewport.error.empty()) {
        std::cerr << "error: " << viewport.error << "\n";
        return 1;
    }
    // Populate the diagnostics pane once (read-only: no DSL compile on open).
    runCheck(viewport, /*compile=*/false);

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << "error: SDL_Init: " << SDL_GetError() << "\n";
        return 1;
    }

    const float scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    SDL_Window* window = SDL_CreateWindow(
        "Voyabon - CardForge Duel",
        static_cast<int>(1100 * scale), static_cast<int>(760 * scale),
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (window == nullptr) {
        std::cerr << "error: SDL_CreateWindow: " << SDL_GetError() << "\n";
        SDL_Quit();
        return 1;
    }
    SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
    if (renderer == nullptr) {
        std::cerr << "error: SDL_CreateRenderer: " << SDL_GetError() << "\n";
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderVSync(renderer, 1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;  // no layout persistence: keep the working tree clean
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.ScaleAllSizes(scale);
    style.FontScaleDpi = scale;

    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT) {
                running = false;
            }
            if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                event.window.windowID == SDL_GetWindowID(window)) {
                running = false;
            }
        }
        if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) {
            SDL_Delay(10);
            continue;
        }

        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        drawViewport(viewport);

        ImGui::Render();
        SDL_SetRenderScale(renderer, io.DisplayFramebufferScale.x,
                           io.DisplayFramebufferScale.y);
        SDL_SetRenderDrawColorFloat(renderer, 0.08f, 0.09f, 0.11f, 1.0f);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);
    }

    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::string projectPath;
    bool smoke = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--smoke") {
            smoke = true;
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
        return runSmoke(projectPath);
    }

    auto loaded = loadAndValidate(projectPath);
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
    return runWindowed(loaded);
}
