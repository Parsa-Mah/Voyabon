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

namespace {

std::string shortJson(const nlohmann::json& value, std::size_t limit = 120) {
    if (value.is_null()) return "null";
    std::string text = value.dump();
    std::replace(text.begin(), text.end(), '\n', ' ');
    if (text.size() > limit) text = text.substr(0, limit) + "...";
    return text;
}

std::string boundedText(std::string text, std::size_t limit = 32 * 1024) {
    if (text.size() <= limit) return text;
    text.resize(limit);
    text += "\n... (truncated)";
    return text;
}

void drawTextBlock(const char* id, const std::string& text, float height) {
    ImGui::BeginChild(id, ImVec2(0.0f, height), ImGuiChildFlags_Borders);
    ImGui::TextUnformatted(boundedText(text).c_str());
    ImGui::EndChild();
}

void drawJsonBlock(const char* id, const nlohmann::json& value, float height = 220.0f) {
    drawTextBlock(id, value.is_null() ? "null" : value.dump(2), height);
}

bool auditMatches(const AiOpsAuditEntry& entry, const std::string& filter) {
    if (filter.empty()) return true;
    const std::string needle = core::toLowerAscii(filter);
    const auto matches = [&](const std::string& text) {
        return core::toLowerAscii(text).find(needle) != std::string::npos;
    };
    return matches(entry.client) || matches(entry.tokenName) || matches(entry.method) ||
           matches(entry.decision) || matches(entry.outcome) || matches(entry.errorCode) ||
           matches(entry.approvalId);
}

void drawDiffJson(const nlohmann::json& diff) {
    if (!diff.is_object()) {
        drawJsonBlock("aiops-diff-raw", diff);
        return;
    }

    const std::string target = core::jsonStringField(diff, "target");
    const std::string operation = core::jsonStringField(diff, "operation");
    if (!target.empty()) ImGui::Text("Target: %s", target.c_str());
    if (!operation.empty()) ImGui::Text("Operation: %s", operation.c_str());

    if (diff.contains("summary") && diff.at("summary").is_object()) {
        ImGui::TextDisabled("Summary");
        for (auto it = diff.at("summary").begin(); it != diff.at("summary").end(); ++it) {
            ImGui::Text("  %s: %s", it.key().c_str(), shortJson(it.value(), 80).c_str());
        }
    }

    if (diff.contains("actions") && diff.at("actions").is_array() && !diff.at("actions").empty()) {
        ImGui::TextDisabled("Changes");
        if (ImGui::BeginTable("aiops-approval-actions", 3,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Op");
            ImGui::TableSetupColumn("Path");
            ImGui::TableSetupColumn("Before -> after");
            ImGui::TableHeadersRow();
            for (const auto& action : diff.at("actions")) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(core::jsonStringField(action, "op").c_str());
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(core::jsonStringField(action, "path").c_str());
                ImGui::TableSetColumnIndex(2);
                std::string change;
                if (action.contains("before") && action.contains("after")) {
                    change = shortJson(action.at("before"), 60) + " -> " +
                             shortJson(action.at("after"), 60);
                } else if (action.contains("after")) {
                    change = shortJson(action.at("after"));
                } else if (action.contains("before")) {
                    change = shortJson(action.at("before"));
                }
                ImGui::TextUnformatted(change.c_str());
            }
            ImGui::EndTable();
        }
    }

    if (diff.contains("files") && diff.at("files").is_array() && !diff.at("files").empty()) {
        ImGui::TextDisabled("Files");
        if (ImGui::BeginTable("aiops-approval-files", 2,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Path");
            ImGui::TableSetupColumn("Status");
            ImGui::TableHeadersRow();
            for (const auto& file : diff.at("files")) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(core::jsonStringField(file, "path").c_str());
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(core::jsonStringField(file, "status").c_str());
            }
            ImGui::EndTable();
        }
        int nestedIndex = 0;
        for (const auto& file : diff.at("files")) {
            if (!file.contains("diff") || !file.at("diff").is_object()) continue;
            const std::string path = core::jsonStringField(file, "path");
            ImGui::PushID(nestedIndex++);
            if (ImGui::TreeNodeEx(path.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
                drawDiffJson(file.at("diff"));
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }

    if (!diff.contains("summary") && !diff.contains("actions") && !diff.contains("files")) {
        drawJsonBlock("aiops-diff-raw", diff);
    }
}

void drawApprovalDiff(const AiOpsApproval& approval) {
    if (approval.diff.is_null()) {
        ImGui::TextDisabled(
            "Diff redacted: an admin token with read scope is required to review content.");
        return;
    }
    drawDiffJson(approval.diff);
}

void drawAiOpsApprovals(AiOpsConsole& ai) {
    if (!service::hasScope(ai.session().scopes, service::Scope::Admin)) {
        ImGui::TextWrapped("Approvals require an admin token. Reconnect with a token created by "
                           "`voyabon token create <project> --role admin`.");
        return;
    }

    const auto& states = AiOpsConsole::approvalStates();
    ImGui::SetNextItemWidth(160.0f);
    if (ImGui::BeginCombo("State", ai.approvalStateFilter.c_str())) {
        for (const auto& state : states) {
            const bool selected = ai.approvalStateFilter == state;
            if (ImGui::Selectable(state.c_str(), selected)) {
                ai.approvalStateFilter = state;
                ai.refreshApprovals();
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (uiButton("Refresh approvals")) ai.refreshApprovals();
    ImGui::SameLine();
    ImGui::TextDisabled("%zu listed, %llu pending", ai.approvals().size(),
                        static_cast<unsigned long long>(ai.status().pendingApprovals));

    if (!ai.error().empty()) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s", ai.error().c_str());
    }

    ImGui::BeginChild("aiops-approval-list", ImVec2(360.0f, 0.0f), ImGuiChildFlags_Borders);
    for (const auto& approval : ai.approvals()) {
        const bool selected = ai.selectedApprovalId() == approval.id;
        const std::string label = approval.id + "  [" + approval.state + "]  " + approval.method +
                                  "  " + approval.tokenName;
        if (ImGui::Selectable(label.c_str(), selected)) ai.selectApproval(approval.id);
    }
    if (ai.approvals().empty()) ImGui::TextDisabled("(no approvals in this state)");
    ImGui::EndChild();
    ImGui::SameLine();

    ImGui::BeginChild("aiops-approval-detail", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
    const auto& detail = ai.approvalDetail();
    if (!detail.has_value()) {
        ImGui::TextDisabled("Select a queued write to review its diff.");
    } else {
        ImGui::Text("Approval: %s", detail->id.c_str());
        ImGui::Text("State: %s    Method: %s", detail->state.c_str(), detail->method.c_str());
        ImGui::Text("Client: %s %s    Token: %s (%s)", detail->clientName.c_str(),
                    detail->clientVersion.c_str(), detail->tokenName.c_str(),
                    detail->tokenRole.c_str());
        std::string scopes;
        for (const auto& scope : detail->requiredScopes) {
            if (!scopes.empty()) scopes += ", ";
            scopes += scope;
        }
        ImGui::Text("Required scopes: %s", scopes.c_str());
        ImGui::TextDisabled("Params hash: %s", detail->paramsHash.c_str());
        ImGui::Separator();
        drawApprovalDiff(*detail);

        if (detail->decision.is_object()) {
            ImGui::SeparatorText("Decision");
            ImGui::Text("Outcome: %s", core::jsonStringField(detail->decision, "outcome").c_str());
            const std::string reason = core::jsonStringField(detail->decision, "reason");
            if (!reason.empty()) ImGui::TextWrapped("Reason: %s", reason.c_str());
        }
        if (!detail->result.is_null()) {
            ImGui::SeparatorText("Result");
            drawJsonBlock("aiops-approval-result", detail->result, 120.0f);
        }
        if (!detail->error.is_null()) {
            ImGui::SeparatorText("Error");
            drawJsonBlock("aiops-approval-error", detail->error, 120.0f);
        }

        if (ai.requiresReReview()) {
            ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.30f, 1.0f),
                               "The project changed since this preview. Review the refreshed "
                               "diff, then approve again to execute the current snapshot.");
        }
        ImGui::Separator();
        ImGui::TextWrapped(
            "Approve executes this write exactly once through the service. Reject leaves the "
            "project unchanged.");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##aiops-reject-reason", "rejection reason (optional)",
                                 &ai.rejectReason);
        if (uiButton("Approve and execute")) {
            if (ai.approveSelected()) ai.rejectReason.clear();
        }
        ImGui::SameLine();
        if (uiButton("Reject")) {
            if (ai.rejectSelected(ai.rejectReason)) ai.rejectReason.clear();
        }
    }
    ImGui::EndChild();
}

void drawAiOpsAudit(AiOpsConsole& ai) {
    if (uiButton("Refresh audit")) ai.refreshAudit();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##aiops-audit-filter", "filter client, token, method, decision",
                             &ai.auditFilter);
    if (!ai.error().empty()) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s", ai.error().c_str());
    }
    ImGui::TextDisabled("Read-only tail of %s", ai.auditPath().string().c_str());
    if (ImGui::BeginTable("aiops-audit", 5,
                          ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                          ImVec2(0.0f, -1.0f))) {
        ImGui::TableSetupColumn("Seq", ImGuiTableColumnFlags_WidthFixed, 50.0f);
        ImGui::TableSetupColumn("Decision", ImGuiTableColumnFlags_WidthFixed, 90.0f);
        ImGui::TableSetupColumn("Method");
        ImGui::TableSetupColumn("Token / client");
        ImGui::TableSetupColumn("Approval", ImGuiTableColumnFlags_WidthFixed, 110.0f);
        ImGui::TableHeadersRow();
        for (auto it = ai.audit().rbegin(); it != ai.audit().rend(); ++it) {
            if (!auditMatches(*it, ai.auditFilter)) continue;
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Text("%llu", static_cast<unsigned long long>(it->seq));
            ImGui::TableSetColumnIndex(1);
            const bool bad = it->decision != "allowed" || it->outcome != "ok";
            if (bad) {
                ImGui::TextColored(ImVec4(0.95f, 0.55f, 0.40f, 1.0f), "%s/%s", it->decision.c_str(),
                                   it->outcome.c_str());
            } else {
                ImGui::Text("%s/%s", it->decision.c_str(), it->outcome.c_str());
            }
            ImGui::TableSetColumnIndex(2);
            ImGui::TextUnformatted(it->method.c_str());
            ImGui::TableSetColumnIndex(3);
            ImGui::Text("%s / %s", it->tokenName.c_str(), it->client.c_str());
            ImGui::TableSetColumnIndex(4);
            ImGui::TextUnformatted(it->approvalId.c_str());
        }
        ImGui::EndTable();
    }
}

void drawAiOpsSkills(AiOpsConsole& ai) {
    if (uiButton("Refresh skills")) ai.refreshSkills();
    ImGui::SameLine();
    ImGui::TextDisabled("%zu skill(s); read-only teaching content", ai.skills().size());
    if (!ai.error().empty()) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s", ai.error().c_str());
    }

    ImGui::BeginChild("aiops-skill-list", ImVec2(280.0f, 0.0f), ImGuiChildFlags_Borders);
    for (const auto& skill : ai.skills()) {
        const bool selected =
            ai.selectedSkill() != nullptr && ai.selectedSkill()->name == skill.name;
        const std::string label = skill.name + "  [" + skill.source + "]";
        if (ImGui::Selectable(label.c_str(), selected)) ai.selectSkill(skill.name);
    }
    if (ai.skills().empty()) ImGui::TextDisabled("(no skills found)");
    ImGui::EndChild();
    ImGui::SameLine();

    ImGui::BeginChild("aiops-skill-detail", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
    const auto* skill = ai.selectedSkill();
    if (skill == nullptr) {
        ImGui::TextDisabled("Select a skill to read its instructions.");
    } else {
        ImGui::Text("%s", skill->name.c_str());
        ImGui::TextWrapped("%s", skill->description.c_str());
        ImGui::TextDisabled("source: %s    license: %s", skill->source.c_str(),
                            skill->license.c_str());
        if (!skill->allowedTools.empty()) {
            std::string tools;
            for (const auto& tool : skill->allowedTools) {
                if (!tools.empty()) tools += ", ";
                tools += tool;
            }
            ImGui::TextDisabled("allowed-tools hint: %s", tools.c_str());
        }
        ImGui::Separator();
        drawTextBlock("aiops-skill-body", skill->body, 300.0f);
        if (!skill->references.empty()) {
            ImGui::SeparatorText("References");
            for (const auto& reference : skill->references) {
                const std::string label =
                    reference.name + " (" + std::to_string(reference.bytes) + " bytes)";
                if (ImGui::Button(label.c_str())) ai.loadReference(reference.name);
                ImGui::SameLine();
                ImGui::TextDisabled("%s", reference.title.c_str());
            }
        }
        if (!ai.referenceText().empty()) {
            ImGui::SeparatorText(ai.referenceName().c_str());
            drawTextBlock("aiops-skill-reference", ai.referenceText(), 220.0f);
        }
    }
    ImGui::EndChild();
}

void drawAiOpsEvals(AiOpsConsole& ai) {
    if (uiButton("Refresh suites")) ai.refreshEvalSuites();
    ImGui::SameLine();
    ImGui::TextDisabled("%zu suite(s); deterministic, no live model calls", ai.evalSuites().size());
    if (!ai.error().empty()) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s", ai.error().c_str());
    }

    ImGui::BeginChild("aiops-eval-list", ImVec2(320.0f, 0.0f), ImGuiChildFlags_Borders);
    for (const auto& suite : ai.evalSuites()) {
        const bool selected = suite.path.string() == ai.selectedEvalPath();
        const std::string label = suite.label() + "  (" + std::to_string(suite.tasks) + " tasks, " +
                                  std::to_string(suite.heldOut) + " held out)";
        if (ImGui::Selectable(label.c_str(), selected)) ai.selectEvalSuite(suite.path.string());
        if (!suite.error.empty()) {
            ImGui::TextColored(ImVec4(0.95f, 0.55f, 0.40f, 1.0f), "  %s", suite.error.c_str());
        }
    }
    if (ai.evalSuites().empty()) ImGui::TextDisabled("(no eval suites found)");
    ImGui::EndChild();
    ImGui::SameLine();

    ImGui::BeginChild("aiops-eval-detail", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
    if (uiButton("Run selected suite")) ai.runSelectedEval();
    ImGui::TextWrapped(
        "The harness validates recorded transcripts against the MCP tool schemas, required "
        "tools, budgets, and check expectations. Fixture transcripts validate the harness, "
        "not model quality.");
    ImGui::Separator();
    if (!ai.evalReport().has_value()) {
        ImGui::TextDisabled("Select a suite and run it.");
    } else {
        const auto& report = *ai.evalReport();
        const bool gate = ai.evalGatePassed();
        ImGui::Text("%s: %zu/%zu tasks passed, held-out %zu/%zu", report.suite.c_str(),
                    report.passed, report.total, report.heldOutPassed, report.heldOutTotal);
        ImGui::SameLine();
        if (gate) {
            ImGui::TextColored(ImVec4(0.45f, 0.90f, 0.55f, 1.0f), "GATE PASS");
        } else {
            ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "GATE FAIL");
        }
        if (ImGui::BeginTable("aiops-eval-tasks", 4,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_ScrollY,
                              ImVec2(0.0f, -1.0f))) {
            ImGui::TableSetupColumn("Task");
            ImGui::TableSetupColumn("Held out", ImGuiTableColumnFlags_WidthFixed, 70.0f);
            ImGui::TableSetupColumn("Result", ImGuiTableColumnFlags_WidthFixed, 70.0f);
            ImGui::TableSetupColumn("Failures");
            ImGui::TableHeadersRow();
            for (const auto& task : report.tasks) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(task.taskId.c_str());
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(task.heldOut ? "yes" : "no");
                ImGui::TableSetColumnIndex(2);
                if (task.passed) {
                    ImGui::TextColored(ImVec4(0.45f, 0.90f, 0.55f, 1.0f), "pass");
                } else {
                    ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "fail");
                }
                ImGui::TableSetColumnIndex(3);
                std::string failures;
                for (const auto& failure : task.failures) {
                    if (!failures.empty()) failures += "; ";
                    failures += failure;
                }
                ImGui::TextWrapped("%s", failures.c_str());
            }
            ImGui::EndTable();
        }
    }
    ImGui::EndChild();
}

void drawAiOpsOverview(AiOpsConsole& ai) {
    ImGui::Text("Project: %s", ai.status().project.c_str());
    ImGui::Text("Endpoint: %s", ai.status().endpoint.c_str());
    ImGui::Text("MCP HTTP: %s", ai.status().mcpHttpEndpoint.empty()
                                    ? "disabled (start the service with --mcp-http)"
                                    : ai.status().mcpHttpEndpoint.c_str());
    ImGui::Text("Audit sequence: %llu", static_cast<unsigned long long>(ai.status().auditSeq));
    ImGui::TextDisabled(
        "Live per-client sessions are not exposed by the service; the audit tail shows client "
        "names and token identities.");
    ImGui::SeparatorText("Authority");
    ImGui::TextWrapped(
        "Scopes and approvals are enforced inside the service. Skills and resources are "
        "untrusted teaching content and can never grant a capability. Token creation and "
        "revocation remain in `voyabon token`; this panel never displays secrets.");
    ImGui::SeparatorText("Code mode");
    ImGui::TextWrapped(
        "Not implemented (P5.6). The planned runtime is server-side, capability-bound, and "
        "not a sandbox; the GUI will only show session status, never execute agent code.");
    ImGui::SeparatorText("Recent audit");
    for (auto it = ai.audit().rbegin(); it != ai.audit().rend(); ++it) {
        ImGui::Text("%llu  %s/%s  %s  %s", static_cast<unsigned long long>(it->seq),
                    it->decision.c_str(), it->outcome.c_str(), it->method.c_str(),
                    it->tokenName.c_str());
        if (it->seq + 5 < ai.audit().rbegin()->seq) break;
    }
}

}  // namespace

void drawAiOpsPanel(ViewportState& viewport) {
    auto& ai = viewport.aiOps;
    if (!viewport.aiOpsInitialized) {
        ai.initialize(viewport.projectPath);
        viewport.aiOpsInitialized = true;
    }

    ImGui::TextDisabled("AI OPERATIONS - P5.5 control plane");
    ImGui::Separator();
    ImGui::Text("Project: %s", viewport.projectPath.c_str());
    if (!ai.error().empty()) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s", ai.error().c_str());
    } else if (!ai.statusMessage().empty()) {
        ImGui::TextDisabled("%s", ai.statusMessage().c_str());
    }

    if (!ai.connected()) {
        ImGui::TextWrapped(
            "AI clients use the typed API and MCP. This panel is the human review surface for "
            "the authenticated local service; it never runs agent code, embeds a model, or "
            "opens a second mutation path.");
        ImGui::SeparatorText("Connect to voyabon-service");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##aiops-socket", "service socket path", &ai.socketPath);
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##aiops-token", "service token (never persisted)", &ai.tokenInput,
                                 ImGuiInputTextFlags_Password);
        const char* envToken = std::getenv("VOYABON_TOKEN");
        if (envToken != nullptr && uiButton("Use VOYABON_TOKEN")) {
            ai.tokenInput = envToken;
        }
        if (envToken != nullptr) ImGui::SameLine();
        ImGui::BeginDisabled(ai.tokenInput.empty());
        if (uiButton("Connect")) ai.connect();
        ImGui::EndDisabled();
        ImGui::TextDisabled(
            "The approval queue needs an admin token. Create tokens with `voyabon token "
            "create`; the secret is shown once and is not stored by this panel.");
        ImGui::Separator();
        ImGui::TextDisabled(
            "External remote MCP/OAuth (P5.7) is deferred; server-side code mode (P5.6) is "
            "available through the service-hosted tools.");
        return;
    }

    ImGui::Text("Service %s  API %s  protocol %u  clients %llu  tokens %llu  pending %llu",
                ai.status().serviceVersion.c_str(), ai.status().apiVersion.c_str(),
                ai.status().protocolVersion,
                static_cast<unsigned long long>(ai.status().activeClients),
                static_cast<unsigned long long>(ai.status().tokens),
                static_cast<unsigned long long>(ai.status().pendingApprovals));
    std::string scopes;
    for (const auto scope : ai.session().scopes) {
        if (!scopes.empty()) scopes += ", ";
        scopes += service::scopeName(scope);
    }
    ImGui::Text("Token: %s  scopes: %s  approvals: %s", ai.session().tokenId.c_str(),
                scopes.c_str(), ai.session().approvalMode.c_str());
    if (uiButton("Refresh status")) ai.refreshStatus();
    ImGui::SameLine();
    if (uiButton("Disconnect")) ai.disconnect();
    ImGui::SameLine();
    ImGui::TextDisabled("%s", ai.status().endpoint.c_str());

    if (!ImGui::BeginTabBar("aiops-tabs")) return;

    if (ImGui::BeginTabItem("Overview")) {
        drawAiOpsOverview(ai);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Approvals")) {
        drawAiOpsApprovals(ai);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Audit")) {
        drawAiOpsAudit(ai);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Skills")) {
        drawAiOpsSkills(ai);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Evals")) {
        drawAiOpsEvals(ai);
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}

void drawAiOpsTabForTest(ViewportState& viewport, const std::string& tab) {
    auto& ai = viewport.aiOps;
    if (!viewport.aiOpsInitialized) {
        ai.initialize(viewport.projectPath);
        viewport.aiOpsInitialized = true;
    }
    if (tab == "overview") {
        drawAiOpsOverview(ai);
    } else if (tab == "approvals") {
        drawAiOpsApprovals(ai);
    } else if (tab == "audit") {
        drawAiOpsAudit(ai);
    } else if (tab == "skills") {
        drawAiOpsSkills(ai);
    } else if (tab == "evals") {
        drawAiOpsEvals(ai);
    }
}

}  // namespace voyabon::gui
