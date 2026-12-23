// voyabon-gui - viewport rendering implementation (D-08 split).
#include "render.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include "asset_fonts.hpp"
#include "asset_textures.hpp"
#include "voyabon/gui/card_composer.hpp"
#include "card_view.hpp"
#include "code_workspace.hpp"
#include "play_view.hpp"
#include "viewport.hpp"
#include "voyabon/api.hpp"
#include "voyabon/balance.hpp"
#include "voyabon/editor.hpp"
#include "voyabon/play_scene.hpp"

#include "render_internal.hpp"
#include "voyabon/util.hpp"

namespace voyabon::gui {

void drawConsolePanel(ViewportState& viewport) {
    ImGui::TextDisabled("CONSOLE");
    if (!viewport.uiMessage.empty()) {
        ImGui::TextWrapped("%s", viewport.uiMessage.c_str());
    } else {
        ImGui::TextDisabled("(no messages)");
    }
    if (!viewport.error.empty()) {
        ImGui::Separator();
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "rules error: %s",
                           viewport.error.c_str());
    }
    ImGui::Separator();
    ImGui::TextDisabled("Action log");
    ImGui::BeginChild("console-log", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
    for (const auto& entry : viewport.log) {
        if (entry.action == "pass") {
            ImGui::Text("t%llu  %s  passes priority", static_cast<unsigned long long>(entry.tick),
                        entry.player.c_str());
        } else if (entry.action == "play") {
            const std::string outcome = formatActionOutcome(entry);
            ImGui::Text("t%llu  %s  plays %s (%s)", static_cast<unsigned long long>(entry.tick),
                        entry.player.c_str(), entry.cardId.c_str(), outcome.c_str());
        } else {
            ImGui::Text("t%llu  %s  ends turn", static_cast<unsigned long long>(entry.tick),
                        entry.player.c_str());
        }
    }
    if (viewport.log.empty()) ImGui::TextDisabled("(no actions yet)");
    ImGui::EndChild();
}

void drawBalancePanel(ViewportState& viewport) {
    auto& dashboard = viewport.balanceDashboard;
    dashboard.poll();

    ImGui::TextDisabled("BALANCE");
    ImGui::Separator();
    ImGui::TextWrapped("Runs against the saved project. Save card/deck edits before running.");

    if (dashboard.reportPath.empty()) {
        dashboard.reportPath =
            (std::filesystem::path(viewport.projectPath) / "reports" / "balance.json").string();
    }
    if (dashboard.logPath.empty()) {
        dashboard.logPath =
            (std::filesystem::path(viewport.projectPath) / "reports" / "balance.jsonl").string();
    }
    if (dashboard.matchupReportPath.empty()) {
        dashboard.matchupReportPath =
            (std::filesystem::path(viewport.projectPath) / "reports" / "matchup.json").string();
    }

    const bool busy = dashboard.busy();
    ImGui::BeginDisabled(busy);
    int matches = static_cast<int>(dashboard.matches);
    ImGui::SetNextItemWidth(110.0f);
    if (ImGui::InputInt("Matches", &matches)) {
        dashboard.matches = static_cast<std::uint32_t>(
            std::clamp(matches, 1, static_cast<int>(kMaxDashboardMatches)));
    }
    ImGui::SameLine();
    int jobs = static_cast<int>(dashboard.jobs);
    ImGui::SetNextItemWidth(90.0f);
    if (ImGui::InputInt("Jobs", &jobs)) {
        dashboard.jobs = static_cast<std::uint32_t>(std::clamp(jobs, 0, 256));
    }
    ImGui::SameLine();
    if (ImGui::Button("Run balance")) {
        dashboard.start(viewport.projectPath, dashboard.matches, dashboard.jobs,
                        dashboard.writeLog ? std::optional<std::filesystem::path>(dashboard.logPath)
                                           : std::nullopt);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(busy || !dashboard.hasReport());
    if (ImGui::Button("Clear report")) dashboard.clearReport();
    ImGui::EndDisabled();

    ImGui::Checkbox("Write replay log", &dashboard.writeLog);
    if (dashboard.writeLog) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##balance-log", "replay log path", &dashboard.logPath);
    }

    ImGui::TextDisabled("Report path");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("##balance-report-path", &dashboard.reportPath);
    ImGui::TextDisabled("Baseline path");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("##balance-baseline-path", &dashboard.baselinePath);
    ImGui::BeginDisabled(dashboard.baselinePath.empty());
    if (ImGui::Button("Load baseline")) dashboard.loadBaseline(dashboard.baselinePath);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!dashboard.hasReport() || dashboard.reportPath.empty());
    if (ImGui::Button("Export report")) dashboard.exportReport(dashboard.reportPath);
    ImGui::EndDisabled();

    if (busy) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f), "running...");
    }
    if (!dashboard.status().empty()) ImGui::TextDisabled("%s", dashboard.status().c_str());
    if (!dashboard.error().empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "%s", dashboard.error().c_str());
    }

    ImGui::SeparatorText("Matchup matrix");
    int matchupMatches = static_cast<int>(dashboard.matchupMatches);
    ImGui::SetNextItemWidth(110.0f);
    if (ImGui::InputInt("Per seat", &matchupMatches)) {
        dashboard.matchupMatches = static_cast<std::uint32_t>(std::clamp(
            matchupMatches, 1, static_cast<int>(balance::kMaxMatchupMatchesPerOrientation)));
    }
    ImGui::SameLine();
    ImGui::Checkbox("Mirrors", &dashboard.matchupMirrors);
    ImGui::SameLine();
    ImGui::BeginDisabled(busy);
    if (ImGui::Button("Run matrix")) {
        balance::MatchupOptions options;
        options.matchesPerOrientation = dashboard.matchupMatches;
        options.jobs = dashboard.jobs;
        options.includeMirrors = dashboard.matchupMirrors;
        dashboard.startMatchup(viewport.projectPath, options);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(dashboard.matchupBusy() || !dashboard.hasMatchup());
    if (ImGui::Button("Clear matrix")) dashboard.clearMatchup();
    ImGui::EndDisabled();

    ImGui::TextDisabled("Matrix report path");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("##matchup-report-path", &dashboard.matchupReportPath);
    ImGui::BeginDisabled(!dashboard.hasMatchup() || dashboard.matchupReportPath.empty());
    if (ImGui::Button("Export matrix")) dashboard.exportMatchup(dashboard.matchupReportPath);
    ImGui::EndDisabled();
    if (dashboard.matchupBusy()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f), "running matrix...");
    }
    if (!dashboard.matchupStatus().empty()) {
        ImGui::TextDisabled("%s", dashboard.matchupStatus().c_str());
    }
    if (!dashboard.matchupError().empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "%s",
                           dashboard.matchupError().c_str());
    }

    if (const auto* matchup = dashboard.matchupReport()) {
        ImGui::TextWrapped("%s", matchup->summary.c_str());
        std::map<std::pair<std::string, std::string>, const balance::MatchupCell*> cells;
        for (const auto& cell : matchup->cells) {
            cells[{cell.rowDeck, cell.columnDeck}] = &cell;
        }
        const int columns = static_cast<int>(matchup->decks.size()) + 1;
        if (ImGui::BeginTable("matchup-matrix", columns,
                              ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_ScrollX)) {
            ImGui::TableSetupColumn("Deck");
            for (const auto& deck : matchup->decks) {
                ImGui::TableSetupColumn(deck.c_str());
            }
            ImGui::TableHeadersRow();
            for (const auto& row : matchup->decks) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("%s", row.c_str());
                for (const auto& column : matchup->decks) {
                    ImGui::TableNextColumn();
                    const auto found = cells.find({row, column});
                    if (found == cells.end()) {
                        ImGui::TextDisabled(row == column ? "mirror" : "-");
                        continue;
                    }
                    const auto& cell = *found->second;
                    if (cell.matches == 0) {
                        ImGui::TextDisabled("n/a");
                        continue;
                    }
                    const double share = 100.0 * static_cast<double>(cell.rowWins) /
                                         static_cast<double>(cell.matches);
                    ImGui::Text("%.1f%%", share);
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip(
                            "%s %llu - %llu %s, %llu timeouts, avg %.3f ticks", row.c_str(),
                            static_cast<unsigned long long>(cell.rowWins),
                            static_cast<unsigned long long>(cell.columnWins), column.c_str(),
                            static_cast<unsigned long long>(cell.timeouts),
                            static_cast<double>(cell.averageTicksMilli) / 1000.0);
                    }
                }
            }
            ImGui::EndTable();
        }
        if (matchup->failedMatches > 0) {
            ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f), "%llu failed matches",
                               static_cast<unsigned long long>(matchup->failedMatches));
        }
    }

    const auto* report = dashboard.report();
    if (report == nullptr) {
        ImGui::Separator();
        ImGui::TextDisabled("No balance report yet.");
        return;
    }

    ImGui::Separator();
    ImGui::TextWrapped("%s", report->summary.c_str());
    ImGui::TextDisabled("project %s %s | %u matches | %u jobs | %llu actions | avg %.3f ticks",
                        report->project.c_str(), report->projectVersion.c_str(), report->matches,
                        report->jobs, static_cast<unsigned long long>(report->totalActions),
                        static_cast<double>(report->averageTicksMilli) / 1000.0);

    ImGui::SeparatorText("Winners");
    drawDistributionBars(report->winners, report->matches);

    if (!report->reasons.empty()) {
        ImGui::SeparatorText("Reasons");
        if (ImGui::BeginTable("balance-reasons", 2,
                              ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("Reason");
            ImGui::TableSetupColumn("Count");
            ImGui::TableHeadersRow();
            for (const auto& [reason, count] : report->reasons) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("%s", reason.c_str());
                ImGui::TableNextColumn();
                ImGui::Text("%llu", static_cast<unsigned long long>(count));
            }
            ImGui::EndTable();
        }
    }

    ImGui::SeparatorText("Players");
    if (ImGui::BeginTable("balance-players", 7,
                          ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("Player");
        ImGui::TableSetupColumn("Deck");
        ImGui::TableSetupColumn("Wins");
        ImGui::TableSetupColumn("Matches");
        ImGui::TableSetupColumn("Damage");
        ImGui::TableSetupColumn("Heal");
        ImGui::TableSetupColumn("Draw");
        ImGui::TableHeadersRow();
        for (const auto& [id, stats] : report->players) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("%s", id.c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%s", stats.deckId.c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%llu", static_cast<unsigned long long>(stats.wins));
            ImGui::TableNextColumn();
            ImGui::Text("%llu", static_cast<unsigned long long>(stats.matches));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(stats.damage));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(stats.heal));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(stats.draw));
        }
        ImGui::EndTable();
    }

    ImGui::SeparatorText("Cards");
    std::vector<const balance::CardBalance*> cardRows;
    cardRows.reserve(report->cards.size());
    for (const auto& [id, stats] : report->cards)
        cardRows.push_back(&stats);
    std::sort(cardRows.begin(), cardRows.end(),
              [](const balance::CardBalance* left, const balance::CardBalance* right) {
                  if (left->plays != right->plays) return left->plays > right->plays;
                  return left->cardId < right->cardId;
              });
    const std::size_t shownCards = std::min<std::size_t>(cardRows.size(), 50);
    if (ImGui::BeginTable("balance-cards", 5,
                          ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("Card");
        ImGui::TableSetupColumn("Plays");
        ImGui::TableSetupColumn("Damage");
        ImGui::TableSetupColumn("Heal");
        ImGui::TableSetupColumn("Draw");
        ImGui::TableHeadersRow();
        for (std::size_t i = 0; i < shownCards; ++i) {
            const auto& stats = *cardRows[i];
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("%s", stats.cardId.c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%llu", static_cast<unsigned long long>(stats.plays));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(stats.damage));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(stats.heal));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(stats.draw));
        }
        ImGui::EndTable();
    }
    if (cardRows.size() > shownCards) {
        ImGui::TextDisabled("... %zu more cards", cardRows.size() - shownCards);
    }

    if (const auto* delta = dashboard.delta()) {
        ImGui::SeparatorText("vs baseline");
        if (const auto* baseline = dashboard.comparisonBaseline()) {
            ImGui::TextDisabled("baseline: %u matches (%s)", baseline->matches,
                                dashboard.baseline() != nullptr ? "loaded file" : "previous run");
        }
        if (!delta->comparable) {
            ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f),
                               "Project or version differs from the baseline.");
        }
        ImGui::Text("average ticks: %+.3f",
                    static_cast<double>(delta->averageTicksDeltaMilli) / 1000.0);
        ImGui::Text("total actions: %+lld", static_cast<long long>(delta->totalActionsDelta));
        if (ImGui::BeginTable("balance-delta", 2,
                              ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("Key");
            ImGui::TableSetupColumn("Delta");
            ImGui::TableHeadersRow();
            for (const auto& [key, value] : delta->winnerDeltas) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("winner %s", key.c_str());
                ImGui::TableNextColumn();
                ImGui::Text("%+lld", static_cast<long long>(value));
            }
            for (const auto& [key, value] : delta->playerWinDeltas) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("wins %s", key.c_str());
                ImGui::TableNextColumn();
                ImGui::Text("%+lld", static_cast<long long>(value));
            }
            ImGui::EndTable();
        }
    }
}

}  // namespace voyabon::gui
