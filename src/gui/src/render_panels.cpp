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

void drawReplayState(const duel::DuelState& state, const core::Project& project) {
    ImGui::Text("tick %llu", static_cast<unsigned long long>(state.tickCount));
    if (state.winner >= 0 && static_cast<std::size_t>(state.winner) < state.players.size()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.45f, 1.0f), "winner: %s",
                           state.players[static_cast<std::size_t>(state.winner)].id.c_str());
    } else if (state.currentPlayer >= 0 &&
               static_cast<std::size_t>(state.currentPlayer) < state.players.size()) {
        ImGui::SameLine();
        ImGui::TextDisabled(
            "current: %s", state.players[static_cast<std::size_t>(state.currentPlayer)].id.c_str());
        if (!state.stack.empty() && state.priorityPlayer >= 0 &&
            static_cast<std::size_t>(state.priorityPlayer) < state.players.size()) {
            ImGui::SameLine();
            ImGui::TextDisabled(
                "priority: %s",
                state.players[static_cast<std::size_t>(state.priorityPlayer)].id.c_str());
        }
    }
    if (!state.stack.empty()) {
        std::string stackText = "stack " + std::to_string(state.stack.size()) + ":";
        for (auto it = state.stack.rbegin(); it != state.stack.rend(); ++it) {
            const auto* definition = findCard(project, it->cardId);
            stackText += " [" + (definition != nullptr ? definition->name : it->cardId) + "]";
        }
        ImGui::TextDisabled("%s", stackText.c_str());
    }

    for (const auto& player : state.players) {
        ImGui::SeparatorText(player.id.c_str());
        ImGui::Text("HP %d | mana %u/%u | hand %zu | deck %zu | played %zu", player.hp, player.mana,
                    player.maxMana, player.hand.size(), player.deck.size(), player.played.size());
        if (!player.board.empty() || !player.graveyard.empty() || !player.exile.empty() ||
            !player.discard.empty() || !player.sideboard.empty()) {
            ImGui::TextDisabled("board %zu | grave %zu | exile %zu | discard %zu | sideboard %zu",
                                player.board.size(), player.graveyard.size(), player.exile.size(),
                                player.discard.size(), player.sideboard.size());
        }
        for (const auto& entity : player.board) {
            const auto* definition = findCard(project, entity.cardId);
            std::string keywords;
            if (definition != nullptr) {
                for (const auto& effect : definition->effects) {
                    if (effect.type != "keyword") continue;
                    const std::string name = safeJsonString(effect.payload, "name", "");
                    if (name == "ward") {
                        keywords +=
                            " ward " + std::to_string(safeJsonInteger(effect.payload, "amount", 0));
                    } else if (!name.empty()) {
                        keywords += " " + name;
                    }
                }
            }
            ImGui::BulletText("entity %s (%u) hp %d%s",
                              definition != nullptr ? definition->name.c_str()
                                                    : entity.cardId.c_str(),
                              entity.instanceId, entity.health, keywords.c_str());
        }
        for (const auto& card : player.hand) {
            const auto* definition = findCard(project, card.cardId);
            ImGui::BulletText("%s", definition != nullptr ? definition->name.c_str()
                                                          : card.cardId.c_str());
        }
    }
}

void drawReplayTickControls(const char* id, ReplayViewer& viewer, bool comparison) {
    const auto* match = comparison ? viewer.comparisonMatch() : viewer.selectedMatch();
    if (match == nullptr) return;

    const std::uint64_t current = comparison ? viewer.comparisonTick() : viewer.tick();
    const auto intMax = static_cast<std::uint64_t>(std::numeric_limits<int>::max());
    const int maxTick = static_cast<int>(std::min<std::uint64_t>(match->endTick, intMax));
    int sliderTick = static_cast<int>(std::min<std::uint64_t>(current, intMax));

    ImGui::PushID(id);
    ImGui::SetNextItemWidth(220.0f);
    if (ImGui::SliderInt("##tick", &sliderTick, 0, std::max(1, maxTick))) {
        if (comparison) {
            viewer.seekComparison(static_cast<std::uint64_t>(sliderTick));
        } else {
            viewer.seek(static_cast<std::uint64_t>(sliderTick));
        }
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("-8")) {
        if (comparison)
            viewer.stepComparison(-8);
        else
            viewer.step(-8);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("-1")) {
        if (comparison)
            viewer.stepComparison(-1);
        else
            viewer.step(-1);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("+1")) {
        if (comparison)
            viewer.stepComparison(1);
        else
            viewer.step(1);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("+8")) {
        if (comparison)
            viewer.stepComparison(8);
        else
            viewer.step(8);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("End")) {
        if (comparison)
            viewer.seekComparison(match->endTick);
        else
            viewer.seek(match->endTick);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("tick %llu / %llu", static_cast<unsigned long long>(current),
                        static_cast<unsigned long long>(match->endTick));
    ImGui::PopID();
}

void drawReplayPanel(ViewportState& viewport) {
    auto& viewer = viewport.replayViewer;
    const auto& project = *viewport.project;

    ImGui::TextDisabled("REPLAY");
    ImGui::Separator();
    if (viewport.replayLogPath.empty()) {
        viewport.replayLogPath =
            (std::filesystem::path(viewport.projectPath) / "replays.jsonl").string();
    }

    ImGui::TextDisabled("Log path");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##replay-log-path", "JSONL archive path", &viewport.replayLogPath);
    if (ImGui::Button("Open replay log")) {
        if (viewer.open(project, viewport.replayLogPath) && !viewer.matches().empty()) {
            viewer.select(viewer.matches().front().matchId);
        }
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(a balance run can write reports/balance.jsonl)");
    if (!viewer.error().empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "%s", viewer.error().c_str());
    }
    if (!viewer.isOpen()) {
        ImGui::Separator();
        ImGui::TextDisabled("Open a JSONL archive to list and step through matches.");
        return;
    }

    ImGui::SeparatorText("Matches");
    ImGui::BeginChild("replay-match-list", ImVec2(0.0f, 96.0f), ImGuiChildFlags_Borders);
    for (const auto& match : viewer.matches()) {
        std::string label = match.matchId;
        if (!match.winner.empty())
            label += "  [" + match.winner + ", " + match.reason + "]";
        else
            label += "  [in progress]";
        label += "  end tick " + std::to_string(match.endTick);
        const bool selected =
            viewer.selectedMatch() != nullptr && viewer.selectedMatch()->matchId == match.matchId;
        if (ImGui::Selectable(label.c_str(), selected)) viewer.select(match.matchId);
    }
    ImGui::EndChild();

    const auto* comparison = viewer.comparisonMatch();
    ImGui::SetNextItemWidth(320.0f);
    if (ImGui::BeginCombo("Compare with",
                          comparison != nullptr ? comparison->matchId.c_str() : "(none)")) {
        if (ImGui::Selectable("(none)", comparison == nullptr)) viewer.clearComparison();
        for (const auto& match : viewer.matches()) {
            if (ImGui::Selectable(match.matchId.c_str(),
                                  comparison != nullptr && comparison->matchId == match.matchId)) {
                viewer.selectComparison(match.matchId);
            }
        }
        ImGui::EndCombo();
    }

    ImGui::SeparatorText("Primary");
    drawReplayTickControls("primary", viewer, false);
    if (comparison != nullptr) {
        ImGui::SeparatorText("Comparison");
        drawReplayTickControls("comparison", viewer, true);
    }

    ImGui::SeparatorText("State");
    if (viewer.comparisonState() != nullptr) {
        if (ImGui::BeginTable("replay-states", 2,
                              ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg)) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (viewer.state() != nullptr) drawReplayState(*viewer.state(), project);
            ImGui::TableNextColumn();
            drawReplayState(*viewer.comparisonState(), project);
            ImGui::EndTable();
        }

        const auto* primary = viewer.state();
        const auto* other = viewer.comparisonState();
        if (primary != nullptr && other != nullptr) {
            ImGui::TextDisabled("Delta (comparison - primary):");
            const std::size_t count = std::min(primary->players.size(), other->players.size());
            for (std::size_t i = 0; i < count; ++i) {
                const auto& left = primary->players[i];
                const auto& right = other->players[i];
                ImGui::BulletText("%s: HP %+d, mana %+d, hand %+lld, deck %+lld, played %+lld",
                                  left.id.c_str(), right.hp - left.hp,
                                  static_cast<int>(right.mana) - static_cast<int>(left.mana),
                                  static_cast<long long>(right.hand.size()) -
                                      static_cast<long long>(left.hand.size()),
                                  static_cast<long long>(right.deck.size()) -
                                      static_cast<long long>(left.deck.size()),
                                  static_cast<long long>(right.played.size()) -
                                      static_cast<long long>(left.played.size()));
            }
        }
    } else if (viewer.state() != nullptr) {
        drawReplayState(*viewer.state(), project);
    }

    ImGui::SeparatorText("Actions up to tick");
    const auto actions = viewer.actionsUpTo(viewer.tick());
    ImGui::BeginChild("replay-actions", ImVec2(0.0f, 150.0f), ImGuiChildFlags_Borders);
    const std::size_t first = actions.size() > 200 ? actions.size() - 200 : 0;
    for (std::size_t i = first; i < actions.size(); ++i) {
        const auto& action = actions[i];
        if (action.action == "play") {
            std::string text = "t" + std::to_string(action.tick) + "  " + action.player +
                               " plays " + action.cardId;
            if (action.targetInstanceId != 0) {
                text += "  -> #" + std::to_string(action.targetInstanceId);
            }
            if (action.alternativeCost) text += "  (alt cost)";
            if (action.damage != 0) text += "  " + std::to_string(action.damage) + " dmg";
            if (action.heal != 0) text += "  " + std::to_string(action.heal) + " heal";
            if (action.draw != 0) text += "  " + std::to_string(action.draw) + " draw";
            if (action.entityDamage != 0) {
                text += "  " + std::to_string(action.entityDamage) + " entity dmg";
            }
            if (action.entityHeal != 0) {
                text += "  " + std::to_string(action.entityHeal) + " entity heal";
            }
            if (action.destroy != 0) text += "  destroy " + std::to_string(action.destroy);
            if (action.exile != 0) text += "  exile " + std::to_string(action.exile);
            if (action.discard != 0) text += "  discard " + std::to_string(action.discard);
            ImGui::Text("%s", text.c_str());
        } else if (action.action == "pass") {
            ImGui::Text("t%llu  %s passes priority", static_cast<unsigned long long>(action.tick),
                        action.player.c_str());
        } else {
            ImGui::Text("t%llu  %s ends turn", static_cast<unsigned long long>(action.tick),
                        action.player.c_str());
        }
    }
    if (actions.empty()) ImGui::TextDisabled("(no actions yet)");
    ImGui::EndChild();
}

void drawInspectorPanel(ViewportState& viewport) {
    ImGui::TextDisabled("INSPECTOR");
    ImGui::Separator();
    const auto& project = *viewport.project;
    if (const auto* card = findCard(project, viewport.selectedCardId)) {
        ImGui::Text("%s", card->name.c_str());
        ImGui::TextDisabled("id: %s", card->id.c_str());
        ImGui::Text("cost: %d    timing: %s", card->cost, card->timing.c_str());
        const std::vector<std::string> lines = effectLines(*card);
        ImGui::Text("effects: %zu", lines.size() > (card->timing != "sorcery" ? 1u : 0u)
                                        ? card->effects.size()
                                        : 0u);
        for (const auto& line : lines) {
            ImGui::BulletText("%s", line.c_str());
        }
        if (const auto* doc = viewport.documents.find(cardDocumentId(card->id))) {
            ImGui::Separator();
            ImGui::TextDisabled("document: %s", doc->dirty ? "dirty" : "clean");
            ImGui::TextDisabled("etag: %s", doc->etag.c_str());
        }
    } else if (const auto* deck = findDeck(project, viewport.selectedDeckId)) {
        std::uint64_t total = 0;
        for (const auto& entry : deck->cards)
            total += entry.quantity;
        ImGui::Text("Deck: %s", deck->id.c_str());
        ImGui::Text("entries: %zu    cards: %llu", deck->cards.size(),
                    static_cast<unsigned long long>(total));
        const auto analysis = balance::analyzeDeck(project, *deck);
        ImGui::Text("avg cost: %.2f", static_cast<double>(analysis.averageCostMilli) / 1000.0);
        ImGui::Text("enemy dmg: %lld    heal: %lld    draw: %lld",
                    static_cast<long long>(analysis.damage), static_cast<long long>(analysis.heal),
                    static_cast<long long>(analysis.draw));
        if (analysis.entityCards > 0 || analysis.entityDamage > 0 || analysis.entityHeal > 0 ||
            analysis.destroy > 0 || analysis.exile > 0 || analysis.discard > 0) {
            ImGui::Text("entities: %llu (hp %lld)  entity dmg/heal: %lld/%lld",
                        static_cast<unsigned long long>(analysis.entityCards),
                        static_cast<long long>(analysis.entityHealth),
                        static_cast<long long>(analysis.entityDamage),
                        static_cast<long long>(analysis.entityHeal));
            ImGui::Text("destroy: %lld  exile: %lld  discard: %lld",
                        static_cast<long long>(analysis.destroy),
                        static_cast<long long>(analysis.exile),
                        static_cast<long long>(analysis.discard));
        }
        ImGui::Separator();
        for (const auto& entry : deck->cards) {
            ImGui::BulletText("%s x%u", entry.cardId.c_str(), entry.quantity);
        }
        if (!deck->sideboard.empty()) {
            ImGui::SeparatorText("Sideboard");
            for (const auto& entry : deck->sideboard) {
                ImGui::BulletText("%s x%u", entry.cardId.c_str(), entry.quantity);
            }
        }
        if (const auto* doc = viewport.documents.find(deckDocumentId(deck->id))) {
            ImGui::Separator();
            ImGui::TextDisabled("document: %s", doc->dirty ? "dirty" : "clean");
        }
    } else {
        ImGui::TextDisabled("Select a card or deck.");
    }
    ImGui::Separator();
    ImGui::TextDisabled("Workspace: %s", workspaceName(viewport.workspace));
}

void drawPreviewPanel(ViewportState& viewport, AssetTextureCache& textures, AssetFontCache& fonts) {
    ImGui::TextDisabled("PREVIEW");
    ImGui::Separator();
    ensureAssetCatalog(viewport);
    ensureTemplateCatalog(viewport);
    const auto& project = *viewport.project;

    const core::CardDefinition* card = nullptr;
    const std::string cardId =
        !viewport.previewCardId.empty() ? viewport.previewCardId : viewport.selectedCardId;
    if (!cardId.empty()) card = findCard(project, cardId);
    if (card == nullptr && !project.cards.empty()) card = &project.cards.front();

    if (!project.cards.empty()) {
        const std::string label = card != nullptr ? card->name + " (" + card->id + ")" : "(none)";
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::BeginCombo("##preview-card", label.c_str())) {
            for (const auto& candidate : project.cards) {
                const std::string option = candidate.name + " (" + candidate.id + ")";
                if (ImGui::Selectable(option.c_str(),
                                      card != nullptr && candidate.id == card->id)) {
                    viewport.previewCardId = candidate.id;
                    card = &candidate;
                }
            }
            ImGui::EndCombo();
        }
    }

    if (card != nullptr) {
        const api::CardTemplate* cardTemplate = nullptr;
        const std::string templateId = !viewport.previewTemplateId.empty()
                                           ? viewport.previewTemplateId
                                           : card->visual.templateId;
        if (viewport.templateEditor.active() &&
            viewport.templateEditor.cardTemplate().id == templateId) {
            cardTemplate = &viewport.templateEditor.cardTemplate();
        } else if (!templateId.empty()) {
            if (const auto* view = findTemplateView(viewport, templateId)) {
                cardTemplate = &view->cardTemplate;
            }
        }

        const std::string templateLabel = templateId.empty() ? "(auto from card)" : templateId;
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::BeginCombo("##preview-template", templateLabel.c_str())) {
            if (ImGui::Selectable("(auto from card)", viewport.previewTemplateId.empty())) {
                viewport.previewTemplateId.clear();
            }
            for (const auto& view : viewport.templates) {
                const std::string option =
                    view.cardTemplate.name + " (" + view.cardTemplate.id + ")";
                if (ImGui::Selectable(option.c_str(),
                                      viewport.previewTemplateId == view.cardTemplate.id)) {
                    viewport.previewTemplateId = view.cardTemplate.id;
                }
            }
            ImGui::EndCombo();
        }

        ImGui::Separator();
        if (cardTemplate != nullptr) {
            drawComposedCard(viewport, *cardTemplate, *card, textures, fonts, 320.0f, 448.0f,
                             "preview-card");
        } else {
            drawCardPreview(*card);
            ImGui::TextDisabled("No card template bound; using the draw-list preview.");
        }
    } else if (const auto* deck = findDeck(project, viewport.selectedDeckId)) {
        ImGui::Text("Deck: %s", deck->id.c_str());
        for (const auto& entry : deck->cards) {
            const auto* deckCard = findCard(project, entry.cardId);
            ImGui::Text("%s x%u",
                        deckCard != nullptr ? deckCard->name.c_str() : entry.cardId.c_str(),
                        entry.quantity);
        }
        if (!deck->sideboard.empty()) {
            ImGui::SeparatorText("Sideboard");
            for (const auto& entry : deck->sideboard) {
                const auto* deckCard = findCard(project, entry.cardId);
                ImGui::Text("%s x%u",
                            deckCard != nullptr ? deckCard->name.c_str() : entry.cardId.c_str(),
                            entry.quantity);
            }
        }
    } else {
        ImGui::TextDisabled("Select a card or deck to preview it.");
    }
}

void drawDuelPanel(ViewportState& viewport, PlayView* playView) {
    const auto& project = *viewport.project;
    const MatchOutcome outcome = ::voyabon::gui::matchOutcome(viewport.duel, project);
    const bool matchOver = outcome != MatchOutcome::InProgress;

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
        ImGui::Text("| turn: %s", viewport.duel.players[viewport.duel.currentPlayer].id.c_str());
        if (!viewport.duel.stack.empty()) {
            ImGui::SameLine();
            const int priority = duel::actingPlayerIndex(viewport.duel);
            if (priority >= 0 && priority < static_cast<int>(viewport.duel.players.size())) {
                ImGui::Text("| priority: %s | stack %zu",
                            viewport.duel.players[priority].id.c_str(), viewport.duel.stack.size());
            }
        }
    }
    ImGui::Separator();

    // Play workspace game content: the read-only Play scene rendered by
    // voyabon-render2d into an offscreen RGBA8 texture, presented nearest-
    // sampled through ImGui. Clicks route back through the rules API.
    if (playView != nullptr) {
        ensureAssetCatalog(viewport);
        ensureTemplateCatalog(viewport);
        play::PlaySceneContent content;
        content.project = &project;
        content.templates = &viewport.templates;
        content.resolveAsset = [&viewport](const std::string& assetId) {
            return resolveAssetPath(viewport, assetId);
        };
        const play::PlaySceneSnapshot snapshot = play::capturePlayScene(project, viewport.duel);
        play::PlaySceneOptions sceneOptions;
        sceneOptions.picker = viewport.playPicker;
        sceneOptions.ui = viewport.playUi;
        const PlayViewFrame frame = playView->render(snapshot, content, sceneOptions);
        if (frame.ok && frame.textureId != 0) {
            const ImVec2 available = ImGui::GetContentRegionAvail();
            const PlayImageViewport layout =
                computePlayImageViewport(available.x, available.y, static_cast<float>(frame.width),
                                         static_cast<float>(frame.height));
            if (layout.valid()) {
                ImGui::PushID("play-scene");
                const bool clicked =
                    ImGui::InvisibleButton("##play-scene", ImVec2(layout.width, layout.height));
                const bool hovered = ImGui::IsItemHovered();
                ImGui::PopID();
                const ImVec2 origin = ImGui::GetItemRectMin();
                const ImVec2 corner(origin.x + layout.width, origin.y + layout.height);
                const ImVec2 mouse = ImGui::GetIO().MousePos;
                const std::optional<render2d::Vec2> scenePoint =
                    hovered || clicked
                        ? mapPlayImagePoint(
                              layout, render2d::Vec2{mouse.x - origin.x, mouse.y - origin.y},
                              static_cast<float>(frame.width), static_cast<float>(frame.height))
                        : std::nullopt;
                const play::PlaySceneHitTarget* hoverHit =
                    scenePoint.has_value() ? gui::playSceneHitAt(frame.hitTargets, *scenePoint)
                                           : nullptr;
                if (hoverHit != nullptr) {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                }
                ImDrawList* draw = ImGui::GetWindowDrawList();
                draw->AddCallback(ImGui::GetPlatformIO().DrawCallback_SetSamplerNearest, nullptr);
                draw->AddImage(static_cast<ImTextureID>(frame.textureId), origin, corner);
                draw->AddCallback(ImGui::GetPlatformIO().DrawCallback_ResetRenderState, nullptr);
                draw->AddRect(origin, corner, IM_COL32(255, 255, 255, 40));
                if (clicked) {
                    const bool humanTurn =
                        !matchOver && duel::actingPlayerIndex(viewport.duel) == duel::kHumanSeat;
                    if (hoverHit == nullptr) {
                        // No hit under the pointer.
                    } else if (hoverHit->kind == play::PlaySceneHitKind::EndTurn) {
                        if (viewport.playUi.screen == play::PlayUiScreen::Playing && humanTurn) {
                            duel::DuelAction action{};
                            if (!viewport.duel.stack.empty()) {
                                action.type = duel::DuelActionType::PassPriority;
                            }
                            applyDuelAction(viewport, project, action);
                        }
                    } else if (hoverHit->kind == play::PlaySceneHitKind::RuntimeUi) {
                        const play::PlayUiStep uiStep = play::routePlayUiControl(
                            project, viewport.playUi, hoverHit->uiControl, hoverHit->uiValue);
                        if (uiStep.handled) {
                            viewport.playPicker.cancel();
                            if (uiStep.effect == play::PlayUiEffect::StartMatch) {
                                restart(viewport);
                                if (viewport.error.empty()) {
                                    viewport.playUi.screen = play::PlayUiScreen::Playing;
                                }
                            } else if (uiStep.effect == play::PlayUiEffect::StartTutorialMatch) {
                                restart(viewport);
                                if (viewport.error.empty()) {
                                    play::beginPlayUiTutorialPractice(viewport.playUi);
                                }
                            } else if (uiStep.effect == play::PlayUiEffect::ContinueMatch ||
                                       uiStep.effect == play::PlayUiEffect::StartCampaignStage) {
                                // GUI Play has no profile/save store; these profile-only
                                // effects never originate from the default (profile-less)
                                // PlayUiState, so ignore stale controls defensively.
                            } else if (uiStep.effect == play::PlayUiEffect::Quit) {
                                // The embedded editor preview's Quit returns to the
                                // Design workspace instead of closing the editor.
                                setWorkspace(viewport, Workspace::Design);
                            }
                        }
                    } else if (viewport.playUi.screen == play::PlayUiScreen::Playing && humanTurn) {
                        const play::PlayPickerStep step = play::routePlaySceneHit(
                            project, viewport.duel, viewport.playPicker, *hoverHit);
                        if (step.action.has_value()) {
                            applyDuelAction(viewport, project, *step.action);
                        }
                    }
                }
            }
        } else {
            ImGui::TextDisabled("render2d Play view unavailable%s%s",
                                frame.error.empty() ? "" : ": ", frame.error.c_str());
        }
    } else {
        ImGui::TextDisabled("render2d Play view unavailable (no GPU device)");
    }

    ImGui::Separator();
    if (viewport.playUi.screen == play::PlayUiScreen::Playing) {
        if (!matchOver) {
            const bool humanTurn = duel::actingPlayerIndex(viewport.duel) == duel::kHumanSeat;
            if (humanTurn) {
                if (ImGui::Button(viewport.duel.stack.empty() ? "End turn" : "Pass priority")) {
                    duel::DuelAction action{};
                    if (!viewport.duel.stack.empty()) {
                        action.type = duel::DuelActionType::PassPriority;
                    }
                    applyDuelAction(viewport, project, action);
                }
                ImGui::SameLine();
                ImGui::TextDisabled("(or use the runtime HUD buttons/menu in the Play view)");
            } else {
                ImGui::TextDisabled("(waiting for the AI opponent)");
            }
        } else {
            ImGui::TextDisabled("match over (runtime HUD offers New Match / Main Menu)");
        }
        ImGui::SameLine();
    } else {
        ImGui::TextDisabled(
            "runtime UI screen: %s",
            viewport.playUi.screen == play::PlayUiScreen::MainMenu
                ? "Main Menu"
                : (viewport.playUi.screen == play::PlayUiScreen::DeckSelect
                       ? "Deck Select"
                       : (viewport.playUi.screen == play::PlayUiScreen::Campaign
                              ? "Campaign"
                              : (viewport.playUi.screen == play::PlayUiScreen::Collection
                                     ? "Collection"
                                     : (viewport.playUi.screen == play::PlayUiScreen::Tutorial
                                            ? "Tutorial"
                                            : "Settings")))));
        ImGui::SameLine();
    }
    if (ImGui::Button("Restart")) restart(viewport);
    if (!viewport.error.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "rules error: %s",
                           viewport.error.c_str());
    }
    ImGui::Separator();
    ImGui::TextDisabled("action log (UI-only; game state changes only through applyAction)");
    ImGui::BeginChild("action-log", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
    for (const auto& entry : viewport.log) {
        if (entry.action == "pass") {
            ImGui::Text("t%llu  %s  passes priority", static_cast<unsigned long long>(entry.tick),
                        entry.player.c_str());
        } else if (entry.action == "play") {
            const std::string outcomeText = formatActionOutcome(entry);
            ImGui::Text("t%llu  %s  plays %s (%s)", static_cast<unsigned long long>(entry.tick),
                        entry.player.c_str(), entry.cardId.c_str(), outcomeText.c_str());
        } else {
            ImGui::Text("t%llu  %s  ends turn", static_cast<unsigned long long>(entry.tick),
                        entry.player.c_str());
        }
    }
    if (viewport.log.empty()) ImGui::TextDisabled("(no actions yet)");
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f) ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
}

}  // namespace voyabon::gui
