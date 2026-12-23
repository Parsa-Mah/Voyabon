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

void drawProjectPanel(ViewportState& viewport) {
    const auto& project = *viewport.project;

    ImGui::TextDisabled("PROJECT");
    ImGui::Text("%s", project.name.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("%s", project.version.c_str());
    ImGui::Separator();

    if (ImGui::Button("New card")) {
        viewport.newCardId = "new-card";
        viewport.newCardName = "New Card";
        ImGui::OpenPopup("New card");
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(viewport.editor.dirty());
    if (ImGui::Button("Reload")) {
        if (reloadProject(viewport)) {
            viewport.uiMessage = "project reloaded";
            runCheck(viewport, /*compile=*/false);
        }
    }
    ImGui::EndDisabled();

    if (ImGui::BeginPopupModal("New card", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::InputText("Id", &viewport.newCardId);
        ImGui::InputText("Name", &viewport.newCardName);

        bool duplicate = false;
        for (const auto& card : project.cards) {
            if (card.id == viewport.newCardId) duplicate = true;
        }
        if (!isValidCardId(viewport.newCardId)) {
            ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f),
                               "id must use lowercase letters, digits, '-', '_', "
                               "'.'; max 64 chars");
        } else if (duplicate) {
            ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "id already exists");
        }

        ImGui::BeginDisabled(!isValidCardId(viewport.newCardId) || duplicate);
        if (ImGui::Button("Create")) {
            viewport.editor.beginNew(viewport.newCardId, viewport.newCardName.empty()
                                                             ? viewport.newCardId
                                                             : viewport.newCardName);
            viewport.selectedCardId = viewport.newCardId;
            viewport.uiMessage.clear();
            openCardDocument(viewport, viewport.editor.card(), /*isNew=*/true);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::Separator();
    ImGui::Text("Cards (%zu)", project.cards.size());
    if (viewport.editor.active() && viewport.editor.isNew()) {
        const std::string label = viewport.editor.card().name + "  (new)";
        ImGui::Selectable(label.c_str(), true);
    }
    for (const auto& card : project.cards) {
        const bool selected = card.id == viewport.selectedCardId;
        std::string label = card.name + "  (" + card.id + ")";
        if (viewport.editor.active() && viewport.editor.dirty() &&
            viewport.editor.card().id == card.id) {
            label += " *";
        }
        if (ImGui::Selectable(label.c_str(), selected)) selectCard(viewport, card);
    }

    ImGui::Separator();
    ImGui::Text("Decks (%zu)", project.decks.size());
    for (const auto& deck : project.decks) {
        std::uint64_t total = 0;
        for (const auto& entry : deck.cards)
            total += entry.quantity;
        std::string label = deck.id + "  (" + std::to_string(total) + " cards)";
        if (viewport.deckEditor.active() && viewport.deckEditor.dirty() &&
            viewport.deckEditor.deck().id == deck.id) {
            label += " *";
        }
        if (ImGui::Selectable(label.c_str(), deck.id == viewport.selectedDeckId)) {
            selectDeck(viewport, deck);
        }
    }

    if (!viewport.uiMessage.empty()) {
        ImGui::Separator();
        ImGui::TextWrapped("%s", viewport.uiMessage.c_str());
    }
}

void drawEditorPanel(ViewportState& viewport) {
    if (!viewport.editor.active()) {
        if (ImGui::CollapsingHeader("Card editor")) {
            ImGui::TextDisabled("Select a card in the project tree.");
        }
        return;
    }
    if (!ImGui::CollapsingHeader("Card editor", ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }

    auto& editor = viewport.editor;

    ImGui::Text("id: %s", editor.card().id.c_str());
    if (editor.isNew()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.50f, 0.80f, 1.0f, 1.0f), "(new)");
    }
    if (editor.dirty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f), "unsaved changes");
    }

    std::string name = editor.card().name;
    if (ImGui::InputText("Name", &name)) editor.setName(name);

    int cost = editor.card().cost;
    if (ImGui::InputInt("Cost", &cost)) {
        editor.setCost(std::clamp(cost, 0, std::numeric_limits<std::int32_t>::max()));
    }

    const std::string timing = editor.card().timing;
    if (ImGui::BeginCombo("Timing", timing.c_str())) {
        for (const char* option : {"sorcery", "instant"}) {
            if (ImGui::Selectable(option, timing == option)) {
                editor.setTiming(option);
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndCombo();
    }

    const std::string kind = editor.card().kind;
    if (ImGui::BeginCombo("Kind", kind.c_str())) {
        for (const char* option : {"spell", "entity"}) {
            if (ImGui::Selectable(option, kind == option)) {
                editor.setKind(option);
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndCombo();
    }
    if (editor.card().kind == "entity") {
        int health = editor.card().health;
        if (ImGui::InputInt("Health", &health)) {
            editor.setHealth(std::clamp(health, 1, 1'000'000));
        }
    }
    if (editor.card().alternativeCost.is_object() && !editor.card().alternativeCost.empty()) {
        const std::string costType = safeJsonString(editor.card().alternativeCost, "type", "cost");
        const std::int64_t costAmount = safeJsonInteger(editor.card().alternativeCost, "amount", 0);
        ImGui::Text("Alternative cost: %s %lld", costType.c_str(),
                    static_cast<long long>(costAmount));
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove alt cost"))
            editor.setAlternativeCost(nlohmann::json::object());
    } else if (ImGui::SmallButton("Add life alt cost (2)")) {
        editor.setAlternativeCost(nlohmann::json{{"type", "life"}, {"amount", 2}});
    }

    ImGui::Separator();
    ImGui::Text("Effects (%zu)", editor.card().effects.size());
    std::optional<std::size_t> removeIndex;
    for (std::size_t i = 0; i < editor.card().effects.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        const std::string type = editor.card().effects[i].type;
        const bool immediate = type == "damage" || type == "heal" || type == "draw" ||
                               type == "destroy" || type == "exile" || type == "discard";
        if (!immediate) {
            // Trigger/continuous/condition/keyword payloads are structured
            // (nested effects, stat/scope, checks, keyword names); edit them in
            // JSON/DSL or convert via the type combo only for immediate rows. Keep the payload
            // untouched here so the GUI never writes stray amount/target keys that the parser
            // ignores.
            core::CardDefinition single;
            single.effects.push_back(editor.card().effects[i]);
            const std::vector<std::string> lines = effectLines(single);
            const std::string summary = lines.empty() ? type : lines.front();
            ImGui::TextUnformatted(summary.c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("Remove")) removeIndex = i;
            ImGui::PopID();
            continue;
        }
        const bool hasAmount =
            type == "damage" || type == "heal" || type == "draw" || type == "discard";
        const int amount = editor.card().effects[i].payload.value("amount", 1);
        const std::string defaultTarget = (type == "damage" || type == "discard")  ? "enemy"
                                          : (type == "destroy" || type == "exile") ? "enemy_entity"
                                                                                   : "self";
        const std::string target = editor.card().effects[i].payload.value("target", defaultTarget);

        ImGui::SetNextItemWidth(100.0f);
        if (ImGui::BeginCombo("Type", type.c_str())) {
            for (const char* option : {"damage", "heal", "draw", "destroy", "exile", "discard"}) {
                if (ImGui::Selectable(option, type == option)) {
                    editor.setEffectType(i, option);
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (hasAmount) {
            ImGui::SetNextItemWidth(80.0f);
            int editAmount = amount;
            if (ImGui::InputInt("Amount", &editAmount)) {
                editor.setEffectAmount(i, editAmount);
            }
            ImGui::SameLine();
        }
        ImGui::SetNextItemWidth(110.0f);
        if (ImGui::BeginCombo("Target", target.c_str())) {
            const std::vector<const char*> targets =
                (type == "damage" || type == "heal")
                    ? std::vector<const char*>{"self", "enemy", "self_entity", "enemy_entity"}
                : (type == "destroy" || type == "exile")
                    ? std::vector<const char*>{"self_entity", "enemy_entity"}
                    : std::vector<const char*>{"self", "enemy"};
            for (const char* option : targets) {
                if (ImGui::Selectable(option, target == option)) {
                    editor.setEffectTarget(i, option);
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove")) removeIndex = i;
        ImGui::PopID();
    }
    if (removeIndex.has_value()) editor.removeEffect(*removeIndex);

    ImGui::BeginDisabled(editor.card().effects.size() >= kMaxEditorEffects);
    if (ImGui::Button("Add effect")) editor.addEffect();
    ImGui::EndDisabled();

    ImGui::SeparatorText("Visual bindings");
    ensureAssetCatalog(viewport);
    ensureTemplateCatalog(viewport);
    core::CardVisual visual = editor.card().visual;
    bool visualChanged = false;

    const api::TemplateView* boundTemplate =
        visual.templateId.empty() ? nullptr : findTemplateView(viewport, visual.templateId);
    const std::string templateLabel =
        visual.templateId.empty()
            ? "template: (none)"
            : "template: " + (boundTemplate != nullptr ? boundTemplate->cardTemplate.name + " (" +
                                                             visual.templateId + ")"
                                                       : visual.templateId + " (missing)");
    if (ImGui::BeginCombo("##card-template", templateLabel.c_str())) {
        if (ImGui::Selectable("(none)", visual.templateId.empty())) {
            visual.templateId.clear();
            visualChanged = true;
        }
        for (const auto& view : viewport.templates) {
            const std::string label = view.cardTemplate.name + " (" + view.cardTemplate.id + ")";
            if (ImGui::Selectable(label.c_str(), visual.templateId == view.cardTemplate.id)) {
                visual.templateId = view.cardTemplate.id;
                visualChanged = true;
            }
        }
        ImGui::EndCombo();
    }

    const api::AssetView* boundArt = nullptr;
    for (const auto& view : viewport.assetBrowser.assets()) {
        if (view.asset.id == visual.artAssetId) {
            boundArt = &view;
            break;
        }
    }
    const std::string artLabel =
        visual.artAssetId.empty()
            ? "art: (none)"
            : "art: " +
                  (boundArt != nullptr ? boundArt->asset.id : visual.artAssetId + " (missing)");
    if (ImGui::BeginCombo("##card-art", artLabel.c_str())) {
        if (ImGui::Selectable("(none)", visual.artAssetId.empty())) {
            visual.artAssetId.clear();
            visualChanged = true;
        }
        for (const auto& view : viewport.assetBrowser.assets()) {
            if (view.asset.kind != api::AssetKind::Image) continue;
            const std::string label = view.asset.id;
            if (ImGui::Selectable(label.c_str(), visual.artAssetId == view.asset.id)) {
                visual.artAssetId = view.asset.id;
                visualChanged = true;
            }
        }
        ImGui::EndCombo();
    }
    if (visualChanged) editor.setVisual(std::move(visual));
    ImGui::TextDisabled(
        "Visual bindings must reference imported assets/templates; save validates.");

    const std::string boundTemplateId = editor.card().visual.templateId;
    if (const auto* currentTemplate = findTemplateView(viewport, boundTemplateId)) {
        drawCardOverrideEditor(viewport, editor, *currentTemplate);
    } else if (boundTemplateId.empty()) {
        ImGui::TextDisabled("Bind a template to edit per-card overrides.");
    } else {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f),
                           "Template '%s' is missing; fix the binding to edit overrides.",
                           boundTemplateId.c_str());
    }

    ImGui::Separator();
    const auto currentValidation = editor.validate();
    ImGui::BeginDisabled(!editor.dirty() || !currentValidation.valid);
    if (uiButton("Save card")) saveEditor(viewport);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!editor.dirty());
    if (ImGui::Button("Discard")) {
        editor.discard();
        if (!editor.active()) viewport.selectedCardId.clear();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!editor.canUndo());
    if (ImGui::Button("Undo")) editor.undo();
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!editor.canRedo());
    if (ImGui::Button("Redo")) editor.redo();
    ImGui::EndDisabled();

    if (!ImGui::GetIO().WantTextInput && ImGui::GetIO().KeyCtrl) {
        if (ImGui::IsKeyPressed(ImGuiKey_Z)) editor.undo();
        if (ImGui::IsKeyPressed(ImGuiKey_Y)) editor.redo();
        if (ImGui::IsKeyPressed(ImGuiKey_S) && editor.dirty() && currentValidation.valid) {
            saveEditor(viewport);
        }
    }

    for (std::size_t i = 0; i < currentValidation.errors.size() && i < 3; ++i) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s: %s",
                           currentValidation.errors[i].code.c_str(),
                           currentValidation.errors[i].message.c_str());
    }
}

bool cardMatchesFilter(const core::CardDefinition& card, const std::string& filter) {
    if (filter.empty()) return true;
    const std::string needle = core::toLowerAscii(filter);
    return core::toLowerAscii(card.id).find(needle) != std::string::npos ||
           core::toLowerAscii(card.name).find(needle) != std::string::npos;
}

/// Quantity-weighted mana curve, drawn with the ImGui draw list (no chart
/// dependency). Cost buckets above 15 collapse into one "15+" bar.
void drawManaCurve(const balance::DeckAnalysis& analysis) {
    ImGui::TextDisabled("Mana curve");
    if (analysis.costHistogram.empty()) {
        ImGui::TextDisabled("(no resolvable cards)");
        return;
    }

    constexpr int kMaxBucket = 15;
    std::array<std::uint64_t, kMaxBucket + 1> counts{};
    for (const auto& [cost, quantity] : analysis.costHistogram) {
        const int bucket = std::clamp(static_cast<int>(cost), 0, kMaxBucket);
        counts[static_cast<std::size_t>(bucket)] += quantity;
    }
    std::uint64_t peak = 0;
    for (const auto count : counts)
        peak = std::max(peak, count);

    const float barAreaHeight = 76.0f;
    const float labelHeight = 18.0f;
    const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(width, barAreaHeight + labelHeight));

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float slotWidth = width / static_cast<float>(kMaxBucket + 1);
    const ImU32 barColor = ImGui::GetColorU32(ImGuiCol_PlotHistogram);
    const ImU32 textColor = ImGui::GetColorU32(ImGuiCol_Text);
    const ImU32 axisColor = ImGui::GetColorU32(ImGuiCol_Separator);
    const float baseline = origin.y + barAreaHeight;
    draw->AddLine(ImVec2(origin.x, baseline), ImVec2(origin.x + width, baseline), axisColor);

    for (int bucket = 0; bucket <= kMaxBucket; ++bucket) {
        const auto count = counts[static_cast<std::size_t>(bucket)];
        const float height =
            peak == 0 ? 0.0f : barAreaHeight * static_cast<float>(count) / static_cast<float>(peak);
        const float left = origin.x + slotWidth * static_cast<float>(bucket) + 1.0f;
        const float right = origin.x + slotWidth * static_cast<float>(bucket + 1) - 1.0f;
        if (height > 0.0f) {
            draw->AddRectFilled(ImVec2(left, baseline - height), ImVec2(right, baseline), barColor,
                                2.0f);
        }
        if (count > 0 && slotWidth >= 18.0f) {
            const std::string label = std::to_string(count);
            const float textWidth = ImGui::CalcTextSize(label.c_str()).x;
            const float labelY = std::max(origin.y, baseline - height - 15.0f);
            draw->AddText(ImVec2((left + right - textWidth) * 0.5f, labelY), textColor,
                          label.c_str());
        }
        if (slotWidth >= 14.0f || bucket % 2 == 0) {
            const std::string label = bucket == kMaxBucket ? "15+" : std::to_string(bucket);
            const float textWidth = ImGui::CalcTextSize(label.c_str()).x;
            draw->AddText(ImVec2((left + right - textWidth) * 0.5f, baseline + 2.0f), textColor,
                          label.c_str());
        }
    }
}

void drawDistributionBars(const std::map<std::string, std::uint64_t>& counts, std::uint64_t total) {
    if (counts.empty()) {
        ImGui::TextDisabled("(none)");
        return;
    }
    for (const auto& [label, count] : counts) {
        ImGui::PushID(label.c_str());
        ImGui::Text("%s", label.c_str());
        ImGui::SameLine(150.0f);
        const float fraction =
            total == 0 ? 0.0f : static_cast<float>(count) / static_cast<float>(total);
        char overlay[64];
        std::snprintf(overlay, sizeof(overlay), "%llu (%.1f%%)",
                      static_cast<unsigned long long>(count),
                      static_cast<double>(fraction) * 100.0);
        ImGui::ProgressBar(fraction, ImVec2(-1.0f, 16.0f), overlay);
        ImGui::PopID();
    }
}

void drawDeckPanel(ViewportState& viewport) {
    if (!viewport.deckEditor.active()) {
        if (ImGui::CollapsingHeader("Deck editor")) {
            ImGui::TextDisabled("Select a deck in the project tree to add or remove cards.");
        }
        return;
    }
    if (!ImGui::CollapsingHeader("Deck editor", ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }

    auto& editor = viewport.deckEditor;
    const auto& project = *viewport.project;
    const auto analysis = balance::analyzeDeck(project, editor.deck());

    ImGui::Text("id: %s", editor.deck().id.c_str());
    if (editor.dirty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f), "unsaved changes");
    }

    ImGui::Text("cards: %llu (%llu unique, %llu resolved)   avg cost: %.2f",
                static_cast<unsigned long long>(analysis.totalCards),
                static_cast<unsigned long long>(analysis.uniqueCards),
                static_cast<unsigned long long>(analysis.resolvedCards),
                static_cast<double>(analysis.averageCostMilli) / 1000.0);
    ImGui::Text("declared per deck: %lld enemy damage, %lld heal, %lld draw",
                static_cast<long long>(analysis.damage), static_cast<long long>(analysis.heal),
                static_cast<long long>(analysis.draw));
    if (analysis.entityCards > 0 || analysis.entityDamage > 0 || analysis.entityHeal > 0 ||
        analysis.destroy > 0 || analysis.exile > 0 || analysis.discard > 0) {
        ImGui::Text("entities: %llu (hp %lld)  entity dmg: %lld  entity heal: %lld",
                    static_cast<unsigned long long>(analysis.entityCards),
                    static_cast<long long>(analysis.entityHealth),
                    static_cast<long long>(analysis.entityDamage),
                    static_cast<long long>(analysis.entityHeal));
        ImGui::Text("zone effects: destroy %lld, exile %lld, discard %lld",
                    static_cast<long long>(analysis.destroy),
                    static_cast<long long>(analysis.exile),
                    static_cast<long long>(analysis.discard));
    }
    ImGui::Spacing();
    drawManaCurve(analysis);
    if (!analysis.missingCards.empty()) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "missing card ids: %zu",
                           analysis.missingCards.size());
        for (std::size_t i = 0; i < analysis.missingCards.size() && i < 5; ++i) {
            ImGui::BulletText("%s", analysis.missingCards[i].c_str());
        }
    }

    ImGui::Separator();
    ImGui::TextDisabled("Contents");
    std::optional<std::size_t> removeIndex;
    for (std::size_t i = 0; i < editor.deck().cards.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        const auto& entry = editor.deck().cards[i];
        const auto* card = findCard(project, entry.cardId);
        ImGui::Text("%s (%s)", card != nullptr ? card->name.c_str() : "(missing)",
                    entry.cardId.c_str());
        if (card != nullptr) {
            ImGui::SameLine();
            ImGui::TextDisabled("cost %d", card->cost);
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(80.0f);
        int quantity = static_cast<int>(entry.quantity);
        if (ImGui::InputInt("Qty", &quantity)) {
            const int clamped = std::clamp(quantity, 1, static_cast<int>(core::kMaxDeckQuantity));
            editor.setQuantityAt(i, static_cast<std::uint32_t>(clamped));
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove")) removeIndex = i;
        ImGui::PopID();
    }
    if (removeIndex.has_value()) {
        const std::string cardId = editor.deck().cards[*removeIndex].cardId;
        editor.removeCard(cardId);
    }
    if (editor.deck().cards.empty()) {
        ImGui::TextDisabled("(empty - a deck needs at least one card entry)");
    }

    ImGui::SeparatorText("Sideboard");
    std::optional<std::string> removeSideboardCardId;
    for (std::size_t i = 0; i < editor.deck().sideboard.size(); ++i) {
        ImGui::PushID(static_cast<int>(1000 + i));
        const auto& entry = editor.deck().sideboard[i];
        const auto* card = findCard(project, entry.cardId);
        ImGui::Text("%s (%s)", card != nullptr ? card->name.c_str() : "(missing)",
                    entry.cardId.c_str());
        ImGui::SameLine();
        ImGui::SetNextItemWidth(80.0f);
        int quantity = static_cast<int>(entry.quantity);
        if (ImGui::InputInt("Qty", &quantity)) {
            const int clamped = std::clamp(quantity, 1, static_cast<int>(core::kMaxDeckQuantity));
            editor.setSideboardQuantity(entry.cardId, static_cast<std::uint32_t>(clamped));
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove")) removeSideboardCardId = entry.cardId;
        ImGui::PopID();
    }
    if (removeSideboardCardId.has_value()) {
        editor.removeSideboardCard(*removeSideboardCardId);
    }
    if (editor.deck().sideboard.empty()) {
        ImGui::TextDisabled("(no sideboard cards)");
    }

    ImGui::SeparatorText("Add card");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##deck-card-filter", "Search by name or id...",
                             &viewport.deckCardFilter);

    if (ImGui::BeginChild("deck-card-list", ImVec2(0.0f, 120.0f), ImGuiChildFlags_Borders)) {
        bool anyMatch = false;
        for (const auto& card : project.cards) {
            if (!cardMatchesFilter(card, viewport.deckCardFilter)) continue;
            anyMatch = true;
            const std::string label =
                card.name + " [" + card.id + "]  cost " + std::to_string(card.cost);
            if (ImGui::Selectable(label.c_str(), card.id == viewport.deckAddCardId,
                                  ImGuiSelectableFlags_AllowDoubleClick)) {
                viewport.deckAddCardId = card.id;
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                    editor.addCard(card.id);
                }
            }
        }
        if (!anyMatch) ImGui::TextDisabled("No cards match the filter.");
    }
    ImGui::EndChild();

    const auto* addCard = findCard(project, viewport.deckAddCardId);
    ImGui::TextDisabled("selected: %s", addCard != nullptr
                                            ? (addCard->name + " (" + addCard->id + ")").c_str()
                                            : "(none)");
    ImGui::SameLine();
    ImGui::BeginDisabled(addCard == nullptr);
    if (ImGui::Button("Add")) editor.addCard(viewport.deckAddCardId);
    ImGui::SameLine();
    if (ImGui::Button("Add to sideboard")) editor.addSideboardCard(viewport.deckAddCardId);
    ImGui::EndDisabled();

    ImGui::Separator();
    const auto validation = editor.validate(project);
    ImGui::BeginDisabled(!editor.dirty() || !validation.valid);
    if (ImGui::Button("Save deck")) saveDeck(viewport);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!editor.dirty());
    if (ImGui::Button("Discard deck")) editor.discard();
    ImGui::EndDisabled();

    for (std::size_t i = 0; i < validation.errors.size() && i < 3; ++i) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s: %s",
                           validation.errors[i].code.c_str(), validation.errors[i].message.c_str());
    }
}

}  // namespace voyabon::gui
