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

void drawCodePanel(ViewportState& viewport) {
    auto& code = viewport.codeWorkspace;
    if (!viewport.codeInitialized) {
        code.resolveEditorFromEnvironment();
        code.refreshFiles(viewport.projectPath);
        code.refreshApi();
        code.refreshDiagnostics(viewport.projectPath);
        viewport.codeInitialized = true;
    }
    code.poll();

    ImGui::TextDisabled("CODE - P5.4 external editor + DSL language server");
    ImGui::Separator();
    ImGui::Text("Project: %s", viewport.projectPath.c_str());
    ImGui::TextWrapped(
        "Edit cards/*.dsl in your editor and run `voyabon lsp` there for diagnostics, hover, and "
        "completion. This workspace uses the same compiler and typed API; there is no embedded "
        "editor and no second mutation path.");
    if (!code.status().empty()) ImGui::TextDisabled("%s", code.status().c_str());
    if (!code.error().empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "%s", code.error().c_str());
    }

    ImGui::SeparatorText("External editor");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##code-editor-command",
                             "editor command (VISUAL/EDITOR; use {} for the file path)",
                             &code.editorCommand);
    if (uiButton("Refresh workspace")) {
        code.refreshFiles(viewport.projectPath);
        code.refreshDiagnostics(viewport.projectPath);
        code.refreshApi();
    }
    ImGui::SameLine();
    if (uiButton("Open selected in editor")) code.openSelectedInEditor(viewport.projectPath);
    ImGui::SameLine();
    if (ImGui::Button("Open project root")) code.openInEditor(viewport.projectPath, "");
    if (code.selectedFile().empty()) {
        ImGui::TextDisabled("Select a file in the Files tab to open it.");
    } else {
        ImGui::TextDisabled("Selected: %s", code.selectedFile().c_str());
    }

    if (!ImGui::BeginTabBar("code-workspace-tabs")) return;

    if (ImGui::BeginTabItem("Files")) {
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##code-file-filter", "filter project files", &code.fileFilter);
        ImGui::BeginChild("code-file-list", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
        const auto files = code.filteredFiles();
        for (const auto* file : files) {
            const std::string label = file->relativePath + "  [" + file->category + "]";
            if (ImGui::Selectable(label.c_str(), code.selectedFile() == file->relativePath)) {
                code.selectFile(file->relativePath);
            }
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
                code.openInEditor(viewport.projectPath, file->relativePath);
            }
        }
        if (files.empty()) ImGui::TextDisabled("(no matching plaintext project files)");
        ImGui::EndChild();
        ImGui::TextDisabled(
            "Cards, decks, templates, and assets are read-only projections here; edits stay in "
            "the external editor and JSON remains canonical.");
        ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Diagnostics")) {
        if (uiButton("Refresh DSL diagnostics")) {
            code.refreshDiagnostics(viewport.projectPath);
        }
        ImGui::SameLine();
        if (!code.hasDiagnosticsRun()) {
            ImGui::TextDisabled("not run yet");
        } else if (code.errorCount() == 0) {
            ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.45f, 1.0f), "clean");
        } else {
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "%zu error(s)", code.errorCount());
        }
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##code-diagnostic-filter", "filter diagnostics",
                                 &code.diagnosticFilter);
        ImGui::BeginChild("code-diagnostic-list", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
        const auto diagnostics = code.filteredDiagnostics();
        for (const auto* diagnostic : diagnostics) {
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "[%s] %s:%u",
                               diagnostic->code.c_str(), diagnostic->file.c_str(),
                               diagnostic->line);
            ImGui::SameLine();
            ImGui::TextWrapped("%s", diagnostic->message.c_str());
        }
        if (diagnostics.empty()) {
            ImGui::TextDisabled(code.hasDiagnosticsRun()
                                    ? "(no matching diagnostics)"
                                    : "Refresh to run the DSL compiler read-only.");
        }
        ImGui::EndChild();
        ImGui::TextDisabled(
            "Unsaved buffers participate in project checks when edited through `voyabon lsp`; "
            "this panel reports the saved tree.");
        ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("API")) {
        if (uiButton("Refresh API manifest")) code.refreshApi();
        ImGui::SameLine();
        ImGui::TextDisabled("%zu method(s)", code.methods().size());
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##code-api-filter", "filter methods, permissions, descriptions",
                                 &code.apiFilter);

        ImGui::BeginChild("code-api-methods", ImVec2(360.0f, 240.0f), ImGuiChildFlags_Borders);
        const auto methods = code.filteredMethods();
        for (const auto* method : methods) {
            const std::string label = method->name + "  (" + method->permission + ")";
            if (ImGui::Selectable(label.c_str(), code.selectedMethodName == method->name)) {
                code.selectMethod(method->name);
            }
        }
        if (methods.empty()) ImGui::TextDisabled("(no matching methods)");
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("code-api-detail", ImVec2(0.0f, 240.0f), ImGuiChildFlags_Borders);
        if (const auto* method = code.selectedMethod()) {
            ImGui::Text("%s", method->name.c_str());
            ImGui::TextDisabled("permission: %s | parameters: %zu", method->permission.c_str(),
                                method->parameterCount);
            ImGui::TextWrapped("%s", method->description.c_str());
            ImGui::Separator();
            ImGui::BeginChild("code-api-json", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
            ImGui::TextUnformatted(code.selectedMethodJson().c_str());
            ImGui::EndChild();
        } else {
            ImGui::TextDisabled("Select a method.");
        }
        ImGui::EndChild();

        ImGui::SeparatorText("JSON Schema explorer");
        if (ImGui::BeginCombo("##code-schema-kind", code.schemaKind().empty()
                                                        ? "choose a kind"
                                                        : code.schemaKind().c_str())) {
            for (const auto& kind : CodeWorkspace::schemaKinds()) {
                if (ImGui::Selectable(kind.c_str(), code.schemaKind() == kind)) {
                    code.loadSchema(kind);
                }
            }
            ImGui::EndCombo();
        }
        if (!code.schemaError().empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "%s", code.schemaError().c_str());
        }
        if (!code.schemaJson().empty()) {
            ImGui::BeginChild("code-schema-json", ImVec2(0.0f, 240.0f), ImGuiChildFlags_Borders);
            ImGui::TextUnformatted(code.schemaJson().c_str());
            ImGui::EndChild();
        }
        ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Run")) {
        drawDiagnostics(viewport);

        ImGui::SeparatorText("Mass simulation");
        const bool busy = code.simulationBusy();
        ImGui::BeginDisabled(busy);
        int matches = static_cast<int>(code.simulationMatches);
        ImGui::SetNextItemWidth(120.0f);
        if (ImGui::InputInt("Matches", &matches)) {
            code.simulationMatches = static_cast<std::uint32_t>(
                std::clamp(matches, 1, static_cast<int>(kMaxCodeSimulationMatches)));
        }
        ImGui::SameLine();
        int jobs = static_cast<int>(code.simulationJobs);
        ImGui::SetNextItemWidth(100.0f);
        if (ImGui::InputInt("Jobs", &jobs)) {
            code.simulationJobs = static_cast<std::uint32_t>(std::clamp(jobs, 0, 256));
        }
        ImGui::SameLine();
        if (uiButton("Run simulation")) {
            code.startSimulation(viewport.projectPath, code.simulationMatches, code.simulationJobs,
                                 code.simulationWriteLog && !code.simulationLogPath.empty()
                                     ? std::optional<std::filesystem::path>(code.simulationLogPath)
                                     : std::nullopt);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(busy || code.simulation() == nullptr);
        if (ImGui::Button("Clear simulation")) code.clearSimulation();
        ImGui::EndDisabled();

        ImGui::Checkbox("Write replay log", &code.simulationWriteLog);
        if (code.simulationWriteLog) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::InputTextWithHint("##code-simulation-log", "replay log path",
                                     &code.simulationLogPath);
        }

        if (busy) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f), "running...");
        }
        if (!code.simulationStatus().empty()) {
            ImGui::TextDisabled("%s", code.simulationStatus().c_str());
        }
        if (!code.simulationError().empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "%s",
                               code.simulationError().c_str());
        }
        if (code.simulation() != nullptr) {
            const auto summary = code.simulationSummary();
            ImGui::Text("matches: %u | failures: %u | actions: %llu | ticks: %llu", summary.matches,
                        summary.failures, static_cast<unsigned long long>(summary.totalActions),
                        static_cast<unsigned long long>(summary.totalTicks));
            if (summary.matches > 0) {
                ImGui::SameLine();
                ImGui::TextDisabled("| avg ticks: %llu", static_cast<unsigned long long>(
                                                             summary.totalTicks / summary.matches));
            }
            if (!summary.winners.empty()) {
                ImGui::SeparatorText("Winners");
                for (const auto& [winner, count] : summary.winners) {
                    ImGui::BulletText("%s: %llu", winner.c_str(),
                                      static_cast<unsigned long long>(count));
                }
            }
            if (!summary.reasons.empty()) {
                ImGui::SeparatorText("Reasons");
                for (const auto& [reason, count] : summary.reasons) {
                    ImGui::BulletText("%s: %llu", reason.c_str(),
                                      static_cast<unsigned long long>(count));
                }
            }
        }
        ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Gates")) {
        ImGui::TextWrapped(
            "Gate shortcuts copy the command to the clipboard; run it in the WSL terminal. The "
            "GUI does not spawn builds, so long gates never block or mutate the editor process. "
            "Build/link gates may not be able to relink a running voyabon-gui on Linux (ETXTBSY); "
            "close the GUI or run those gates before launching it.");
        ImGui::Separator();
        for (const auto& gate : CodeWorkspace::gateCommands()) {
            ImGui::PushID(gate.command.c_str());
            ImGui::Text("%s", gate.name.c_str());
            ImGui::TextDisabled("%s", gate.description.c_str());
            ImGui::TextUnformatted(gate.command.c_str());
            if (ImGui::SmallButton("Copy command")) {
                ImGui::SetClipboardText(gate.command.c_str());
                code.recordInfo("gate", "copied: " + gate.command);
            }
            ImGui::Separator();
            ImGui::PopID();
        }
        ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Log")) {
        if (ImGui::Button("Clear log")) code.clearLog();
        ImGui::SameLine();
        ImGui::TextDisabled("%zu entr(y/ies)", code.log().size());
        ImGui::BeginChild("code-activity-log", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
        for (const auto& entry : code.log()) {
            ImGui::Text("#%llu [%s] %s", static_cast<unsigned long long>(entry.sequence),
                        entry.kind.c_str(), entry.message.c_str());
        }
        if (code.log().empty()) ImGui::TextDisabled("(no activity yet)");
        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1.0f);
        ImGui::EndChild();
        ImGui::EndTabItem();
    }

    ImGui::EndTabBar();
}

std::string formatActionOutcome(const LogEntry& entry) {
    std::string outcome;
    const auto add = [&](const std::string& text) {
        if (!outcome.empty()) outcome += ", ";
        outcome += text;
    };
    if (entry.damage > 0) add(std::to_string(entry.damage) + " damage");
    if (entry.heal > 0) add(std::to_string(entry.heal) + " heal");
    if (entry.draw > 0) add("draw " + std::to_string(entry.draw));
    if (entry.entityDamage > 0) add(std::to_string(entry.entityDamage) + " entity damage");
    if (entry.entityHeal > 0) add(std::to_string(entry.entityHeal) + " entity heal");
    if (entry.destroy > 0) add("destroy " + std::to_string(entry.destroy));
    if (entry.exile > 0) add("exile " + std::to_string(entry.exile));
    if (entry.discard > 0) add("discard " + std::to_string(entry.discard));
    if (entry.targetInstanceId != 0) {
        add("target #" + std::to_string(entry.targetInstanceId));
    }
    if (entry.alternativeCost) add("alt cost");
    return outcome.empty() ? std::string("no immediate effect") : outcome;
}

}  // namespace voyabon::gui
