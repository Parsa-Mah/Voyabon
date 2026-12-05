// voyabon-gui - viewport rendering implementation (D-08 split).
#include "render.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include <imgui.h>

#include "card_view.hpp"
#include "viewport.hpp"

namespace voyabon::gui {
namespace {

const core::CardDefinition* findCard(const core::Project& project,
                                     const std::string& cardId) {
    for (const auto& card : project.cards) {
        if (card.id == cardId) return &card;
    }
    return nullptr;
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
                           agent::stageName(diagnostic.stage),
                           diagnostic.code.c_str(), diagnostic.message.c_str());
    }
    ImGui::EndChild();
}

std::optional<duel::DuelAction> drawPlayerPanel(
    ViewportState& viewport, const core::Project& project,
    const duel::DuelConfig& config, std::size_t index, bool matchOver) {
    std::optional<duel::DuelAction> pendingAction;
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
    const CardViewMetrics metrics = cardViewMetrics();
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float available = ImGui::GetContentRegionAvail().x;
    const int perRow = std::max(
        1, static_cast<int>((available + spacing) / (metrics.width + spacing)));
    for (std::size_t i = 0; i < player.hand.size(); ++i) {
        if (i % static_cast<std::size_t>(perRow) != 0) ImGui::SameLine();
        const auto& instance = player.hand[i];
        const auto* card = findCard(project, instance.cardId);
        if (card == nullptr) {
            ImGui::TextDisabled("%s (missing card)", instance.cardId.c_str());
            continue;
        }
        const bool affordable =
            static_cast<std::int64_t>(card->cost) <=
            static_cast<std::int64_t>(player.mana);
        if (!pendingAction &&
            drawCardView(*card, instance, isCurrent, affordable)) {
            pendingAction = duel::DuelAction{
                duel::DuelActionType::PlayCard, instance.cardId,
                instance.instanceId};
        }
    }
    if (player.hand.empty()) {
        ImGui::TextDisabled("(empty)");
    }
    ImGui::EndGroup();
    return pendingAction;
}

}  // namespace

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

    // Two player panels side by side. A clicked card is applied after the
    // table is laid out: applying it mid-loop would replace DuelState while
    // the panel still holds references into it.
    std::optional<duel::DuelAction> pendingAction;
    if (ImGui::BeginTable("players", 2,
                          ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_BordersInnerV)) {
        for (std::size_t i = 0; i < viewport.duel.players.size(); ++i) {
            ImGui::TableNextColumn();
            if (auto action = drawPlayerPanel(viewport, project, config, i, matchOver)) {
                pendingAction = std::move(*action);
            }
        }
        ImGui::EndTable();
    }
    if (pendingAction.has_value()) {
        applyDuelAction(viewport, project, *pendingAction);
    }

    ImGui::Separator();

    // Play-mode controls: every change goes through the rules API.
    if (!matchOver) {
        if (ImGui::Button("End turn")) {
            applyDuelAction(viewport, project, duel::DuelAction{});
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

}  // namespace voyabon::gui
