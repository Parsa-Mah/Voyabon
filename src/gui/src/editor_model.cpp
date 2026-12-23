// voyabon-gui - headless card editor model implementation (Phase 4, EV-49).
#include "editor_model.hpp"

#include <cstddef>
#include <cstdint>
#include <set>
#include <utility>
#include <vector>

#include "voyabon/api.hpp"
#include "voyabon/effects.hpp"

namespace voyabon::gui {
namespace {

namespace fs = std::filesystem;

core::ErrorRecord editorError(std::string code, std::string message, std::string field = {},
                              std::string file = {}) {
    nlohmann::json context = nlohmann::json::object();
    if (!field.empty()) context["field"] = std::move(field);
    if (!file.empty()) context["file"] = std::move(file);
    return core::ErrorRecord(std::move(code), std::move(message), std::move(context));
}

std::string defaultTarget(const std::string& type) {
    if (type == "damage") return "enemy";
    if (type == "continuous") return "any";
    if (type == "destroy" || type == "exile") return "enemy_entity";
    if (type == "discard") return "enemy";
    return "self";
}

nlohmann::json deckJson(const core::Deck& deck) {
    return api::deckToJSON(deck);
}

bool projectHasCard(const core::Project& project, const std::string& cardId) {
    for (const auto& card : project.cards) {
        if (card.id == cardId) return true;
    }
    return false;
}

}  // namespace

bool isValidCardId(const std::string& id) {
    if (id.empty() || id.size() > 64) return false;
    if (id == "." || id == "..") return false;
    for (const char c : id) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
              c == '.')) {
            return false;
        }
    }
    return true;
}

void CardEditor::begin(const core::CardDefinition& card) {
    draft_ = card;
    baseline_ = card;
    expectedEtag_ = api::contentEtag(card.toJSON());
    isNew_ = false;
    undo_.clear();
    redo_.clear();
}

void CardEditor::beginNew(std::string id, std::string name) {
    draft_ = core::CardDefinition(std::move(id), std::move(name), 0, {});
    baseline_ = core::CardDefinition{};
    expectedEtag_.clear();
    isNew_ = true;
    undo_.clear();
    redo_.clear();
}

void CardEditor::clear() {
    draft_.reset();
    baseline_ = core::CardDefinition{};
    expectedEtag_.clear();
    isNew_ = false;
    undo_.clear();
    redo_.clear();
}

bool CardEditor::dirty() const {
    if (!draft_.has_value()) return false;
    if (isNew_) return true;
    return draft_->toJSON() != baseline_.toJSON();
}

void CardEditor::snapshot() {
    if (!draft_.has_value()) return;
    undo_.push_back(*draft_);
    if (undo_.size() > kMaxEditorHistory) undo_.erase(undo_.begin());
    redo_.clear();
}

bool CardEditor::undo() {
    if (!draft_.has_value() || undo_.empty()) return false;
    if (redo_.size() >= kMaxEditorHistory) redo_.erase(redo_.begin());
    redo_.push_back(*draft_);
    *draft_ = std::move(undo_.back());
    undo_.pop_back();
    return true;
}

bool CardEditor::redo() {
    if (!draft_.has_value() || redo_.empty()) return false;
    if (undo_.size() >= kMaxEditorHistory) undo_.erase(undo_.begin());
    undo_.push_back(*draft_);
    *draft_ = std::move(redo_.back());
    redo_.pop_back();
    return true;
}

void CardEditor::discard() {
    if (!draft_.has_value()) return;
    if (isNew_) {
        clear();
        return;
    }
    draft_ = baseline_;
    undo_.clear();
    redo_.clear();
}

void CardEditor::setName(std::string name) {
    if (!draft_.has_value()) return;
    snapshot();
    draft_->name = std::move(name);
}

void CardEditor::setCost(std::int32_t cost) {
    if (!draft_.has_value()) return;
    snapshot();
    draft_->cost = cost;
}

void CardEditor::setTiming(std::string timing) {
    if (!draft_.has_value()) return;
    snapshot();
    draft_->timing = std::move(timing);
}

void CardEditor::setKind(std::string kind) {
    if (!draft_.has_value() || draft_->kind == kind) return;
    snapshot();
    draft_->kind = std::move(kind);
    if (draft_->kind == "spell") {
        draft_->health = 0;
    } else if (draft_->kind == "entity" && draft_->health < 1) {
        draft_->health = 1;
    }
}

void CardEditor::setHealth(std::int32_t health) {
    if (!draft_.has_value() || draft_->health == health) return;
    snapshot();
    draft_->health = health;
}

void CardEditor::setAlternativeCost(nlohmann::json alternativeCost) {
    if (!draft_.has_value()) return;
    if (alternativeCost.is_null()) alternativeCost = nlohmann::json::object();
    if (alternativeCost == draft_->alternativeCost) return;
    snapshot();
    draft_->alternativeCost = std::move(alternativeCost);
}

void CardEditor::setVisual(core::CardVisual visual) {
    if (!draft_.has_value()) return;
    snapshot();
    draft_->visual = std::move(visual);
}

bool CardEditor::hasVisualOverrides(const std::string& layerId) const {
    if (!draft_.has_value() || !draft_->visual.overrides.is_object()) return false;
    const auto it = draft_->visual.overrides.find(layerId);
    return it != draft_->visual.overrides.end() && it->is_object() && !it->empty();
}

std::optional<nlohmann::json> CardEditor::visualOverride(const std::string& layerId,
                                                         const std::string& key) const {
    if (!draft_.has_value() || !draft_->visual.overrides.is_object()) return std::nullopt;
    const auto layer = draft_->visual.overrides.find(layerId);
    if (layer == draft_->visual.overrides.end() || !layer->is_object()) return std::nullopt;
    const auto value = layer->find(key);
    if (value == layer->end()) return std::nullopt;
    return *value;
}

void CardEditor::setVisualOverride(const std::string& layerId, const std::string& key,
                                   nlohmann::json value) {
    if (!draft_.has_value() || layerId.empty() || key.empty()) return;
    if (value.is_null()) {
        clearVisualOverride(layerId, key);
        return;
    }

    nlohmann::json overrides =
        draft_->visual.overrides.is_object() ? draft_->visual.overrides : nlohmann::json::object();
    if (!overrides[layerId].is_object()) overrides[layerId] = nlohmann::json::object();
    overrides[layerId][key] = std::move(value);
    if (overrides == draft_->visual.overrides) return;
    snapshot();
    draft_->visual.overrides = std::move(overrides);
}

void CardEditor::clearVisualOverride(const std::string& layerId, const std::string& key) {
    if (!draft_.has_value() || !draft_->visual.overrides.is_object()) return;
    nlohmann::json overrides = draft_->visual.overrides;
    const auto layer = overrides.find(layerId);
    if (layer == overrides.end() || !layer->is_object()) return;
    layer->erase(key);
    if (layer->empty()) overrides.erase(layerId);
    if (overrides == draft_->visual.overrides) return;
    snapshot();
    draft_->visual.overrides = std::move(overrides);
}

void CardEditor::clearVisualOverrides(const std::string& layerId) {
    if (!draft_.has_value() || !draft_->visual.overrides.is_object()) return;
    if (!draft_->visual.overrides.contains(layerId)) return;
    nlohmann::json overrides = draft_->visual.overrides;
    overrides.erase(layerId);
    snapshot();
    draft_->visual.overrides = std::move(overrides);
}

void CardEditor::clearAllVisualOverrides() {
    if (!draft_.has_value() || draft_->visual.overrides.empty()) return;
    snapshot();
    draft_->visual.overrides = nlohmann::json::object();
}

void CardEditor::addEffect() {
    if (!draft_.has_value() || draft_->effects.size() >= kMaxEditorEffects) return;
    snapshot();
    draft_->effects.emplace_back("damage", nlohmann::json{{"amount", 1}});
}

void CardEditor::removeEffect(std::size_t index) {
    if (!draft_.has_value() || index >= draft_->effects.size()) return;
    snapshot();
    draft_->effects.erase(draft_->effects.begin() + static_cast<std::ptrdiff_t>(index));
}

void CardEditor::mutateEffect(std::size_t index,
                              const std::function<void(core::EffectRecord&)>& mutate) {
    if (!draft_.has_value() || index >= draft_->effects.size()) return;
    snapshot();
    mutate(draft_->effects[index]);
}

void CardEditor::setEffectType(std::size_t index, const std::string& type) {
    if (!draft_.has_value() || index >= draft_->effects.size()) return;
    if (type != "damage" && type != "heal" && type != "draw" && type != "destroy" &&
        type != "exile" && type != "discard" && type != "trigger" && type != "continuous" &&
        type != "condition" && type != "keyword") {
        return;
    }
    if (draft_->effects[index].type == type) return;
    mutateEffect(index, [&type](core::EffectRecord& effect) {
        effect.type = type;
        if (type == "trigger") {
            core::EffectRecord nested("draw", nlohmann::json{{"amount", 1}});
            effect.payload = nlohmann::json{
                {"when", "turn_start"},
                {"effects", nlohmann::json::array({nested.toJSON()})}};
            return;
        }
        if (type == "continuous") {
            effect.payload = nlohmann::json{{"stat", "damage"}, {"amount", 1}};
            return;
        }
        if (type == "condition") {
            core::EffectRecord nested("damage", nlohmann::json{{"amount", 1}});
            effect.payload = nlohmann::json{{"check", "self_hp_at_most"},
                                            {"value", 10},
                                            {"effects", nlohmann::json::array({nested.toJSON()})}};
            return;
        }
        if (type == "keyword") {
            effect.payload = nlohmann::json{{"name", "lifesteal"}};
            return;
        }
        if (type == "destroy" || type == "exile") {
            effect.payload = nlohmann::json::object();
            return;
        }
        // Immediate amount-bearing types: preserve an existing amount, reset
        // the payload to a valid immediate shape, and use the new type's
        // default target.
        nlohmann::json amount = 1;
        if (effect.payload.is_object() && effect.payload.contains("amount") &&
            effect.payload["amount"].is_number_integer()) {
            amount = effect.payload["amount"];
        }
        effect.payload = nlohmann::json{{"amount", amount}};
    });
}

void CardEditor::setEffectAmount(std::size_t index, std::int64_t amount) {
    if (!draft_.has_value() || index >= draft_->effects.size()) return;
    const std::string& type = draft_->effects[index].type;
    if (type == "trigger" || type == "destroy" || type == "exile" || type == "condition" ||
        type == "keyword") {
        return;
    }
    mutateEffect(index,
                 [amount](core::EffectRecord& effect) { effect.payload["amount"] = amount; });
}

void CardEditor::setEffectTarget(std::size_t index, const std::string& target) {
    if (!draft_.has_value() || index >= draft_->effects.size()) return;
    const std::string type = draft_->effects[index].type;
    if (type == "trigger" || type == "condition" || type == "keyword") return;
    const bool validTarget =
        (type == "continuous" && (target == "self" || target == "enemy" || target == "any")) ||
        ((type == "destroy" || type == "exile") &&
         (target == "self_entity" || target == "enemy_entity")) ||
        ((type == "draw" || type == "discard") && (target == "self" || target == "enemy")) ||
        ((type == "damage" || type == "heal") &&
         (target == "self" || target == "enemy" || target == "self_entity" ||
          target == "enemy_entity"));
    if (!validTarget) return;
    mutateEffect(index, [&target](core::EffectRecord& effect) {
        if (target == defaultTarget(effect.type)) {
            effect.payload.erase("target");
        } else {
            effect.payload["target"] = target;
        }
    });
}

EditorValidation CardEditor::validate() const {
    EditorValidation result;
    if (!draft_.has_value()) {
        result.errors.push_back(editorError("no-card", "no card is being edited"));
        return result;
    }

    if (!isValidCardId(draft_->id)) {
        result.errors.push_back(
            editorError("invalid-card-id",
                        "'" + draft_->id +
                            "' is not a safe card id (lowercase letters, digits, '-', '_', "
                            "'.'; max 64 chars)",
                        "id"));
    }
    if (draft_->name.empty()) {
        result.errors.push_back(
            editorError("missing-required-field", "card name must not be empty", "name"));
    }
    if (draft_->cost < 0) {
        result.errors.push_back(editorError("invalid-argument", "card cost must be >= 0", "cost"));
    }
    if (draft_->effects.size() > kMaxEditorEffects) {
        result.errors.push_back(
            editorError("too-many-effects",
                        "a card may have at most " + std::to_string(kMaxEditorEffects) + " effects",
                        "effects"));
    }

    auto coreRoundTrip = core::CardDefinition::fromJSON(draft_->toJSON());
    if (!coreRoundTrip.has_value()) result.errors.push_back(coreRoundTrip.error());

    auto effects = duel::parseCardEffects(*draft_);
    if (!effects.has_value()) result.errors.push_back(effects.error());

    result.valid = result.errors.empty();
    return result;
}

std::vector<core::ErrorRecord> CardEditor::save(const std::filesystem::path& projectPath,
                                                const core::Project& project) {
    (void)project;  // the API reloads and validates the project it writes
    auto validation = validate();
    if (!validation.valid) return validation.errors;

    api::Client client(projectPath);
    api::Result<api::CardView> saved =
        isNew_ ? client.createCard(*draft_) : client.updateCard(*draft_, expectedEtag_);
    if (!saved.has_value()) return saved.error().errors;

    baseline_ = saved->card;
    expectedEtag_ = saved->etag;
    isNew_ = false;
    undo_.clear();
    redo_.clear();
    return {};
}

void DeckEditor::begin(const core::Deck& deck) {
    draft_ = deck;
    baseline_ = deck;
    expectedEtag_ = api::contentEtag(api::deckToJSON(deck));
}

void DeckEditor::clear() {
    draft_.reset();
    baseline_ = core::Deck{};
    expectedEtag_.clear();
}

bool DeckEditor::dirty() const {
    if (!draft_.has_value()) return false;
    return deckJson(*draft_) != deckJson(baseline_);
}

void DeckEditor::discard() {
    if (!draft_.has_value()) return;
    draft_ = baseline_;
}

void DeckEditor::addCard(std::string cardId) {
    if (!draft_.has_value() || cardId.empty()) return;
    for (auto& entry : draft_->cards) {
        if (entry.cardId == cardId) {
            if (entry.quantity < core::kMaxDeckQuantity) ++entry.quantity;
            return;
        }
    }
    draft_->cards.emplace_back(std::move(cardId), 1);
}

void DeckEditor::removeCard(const std::string& cardId) {
    if (!draft_.has_value()) return;
    for (auto it = draft_->cards.begin(); it != draft_->cards.end(); ++it) {
        if (it->cardId == cardId) {
            draft_->cards.erase(it);
            return;
        }
    }
}

void DeckEditor::setQuantity(const std::string& cardId, std::uint32_t quantity) {
    if (!draft_.has_value()) return;
    for (auto& entry : draft_->cards) {
        if (entry.cardId == cardId) {
            entry.quantity = quantity;
            return;
        }
    }
}

void DeckEditor::setQuantityAt(std::size_t index, std::uint32_t quantity) {
    if (!draft_.has_value() || index >= draft_->cards.size()) return;
    draft_->cards[index].quantity = quantity;
}

void DeckEditor::addSideboardCard(std::string cardId) {
    if (!draft_.has_value() || cardId.empty()) return;
    for (auto& entry : draft_->sideboard) {
        if (entry.cardId == cardId) {
            if (entry.quantity < core::kMaxDeckQuantity) ++entry.quantity;
            return;
        }
    }
    draft_->sideboard.emplace_back(std::move(cardId), 1);
}

void DeckEditor::removeSideboardCard(const std::string& cardId) {
    if (!draft_.has_value()) return;
    for (auto it = draft_->sideboard.begin(); it != draft_->sideboard.end(); ++it) {
        if (it->cardId == cardId) {
            draft_->sideboard.erase(it);
            return;
        }
    }
}

void DeckEditor::setSideboardQuantity(const std::string& cardId, std::uint32_t quantity) {
    if (!draft_.has_value()) return;
    for (auto& entry : draft_->sideboard) {
        if (entry.cardId == cardId) {
            entry.quantity = quantity;
            return;
        }
    }
}

DeckValidation DeckEditor::validate(const core::Project& project) const {
    DeckValidation result;
    if (!draft_.has_value()) {
        result.errors.push_back(editorError("no-deck", "no deck is being edited"));
        return result;
    }

    if (draft_->id.empty()) {
        result.errors.push_back(
            editorError("missing-required-field", "deck id must not be empty", "id"));
    }
    if (draft_->cards.empty()) {
        result.errors.push_back(editorError("missing-required-field",
                                            "deck requires at least one card entry", "cards"));
    }

    const auto validateEntries = [&](const std::vector<core::Deck::Entry>& entries,
                                     const char* field) {
        std::set<std::string> seen;
        std::uint64_t totalCards = 0;
        for (const auto& entry : entries) {
            if (!projectHasCard(project, entry.cardId)) {
                result.errors.push_back(editorError(
                    "unresolvable-reference", "deck references unknown card id: " + entry.cardId,
                    field));
            }
            if (entry.quantity < 1 || entry.quantity > core::kMaxDeckQuantity) {
                result.errors.push_back(editorError(
                    "out-of-range",
                    "deck quantity must be in [1, " + std::to_string(core::kMaxDeckQuantity) +
                        "] for card " + entry.cardId,
                    field));
            }
            if (!seen.insert(entry.cardId).second) {
                result.errors.push_back(editorError(
                    "duplicate-id", "duplicate card entry in deck: " + entry.cardId, field));
            }
            totalCards += entry.quantity;
            if (totalCards > core::kMaxDeckSize) {
                result.errors.push_back(editorError(
                    "out-of-range",
                    std::string("deck ") + field + " exceeds the maximum size of " +
                        std::to_string(core::kMaxDeckSize) + " cards",
                    field));
                break;
            }
        }
    };
    validateEntries(draft_->cards, "cards");
    validateEntries(draft_->sideboard, "sideboard");

    result.valid = result.errors.empty();
    return result;
}

std::vector<core::ErrorRecord> DeckEditor::save(const std::filesystem::path& projectPath,
                                                const core::Project& project) {
    auto validation = validate(project);
    if (!validation.valid) return validation.errors;

    api::Client client(projectPath);
    auto saved = client.updateDeck(*draft_, expectedEtag_);
    if (!saved.has_value()) return saved.error().errors;

    baseline_ = saved->deck;
    expectedEtag_ = saved->etag;
    return {};
}

}  // namespace voyabon::gui
