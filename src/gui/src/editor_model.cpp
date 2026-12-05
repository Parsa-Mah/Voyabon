// voyabon-gui - headless card editor model implementation (Phase 4, EV-49).
#include "editor_model.hpp"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <fstream>
#include <set>
#include <system_error>
#include <utility>
#include <vector>

#include "voyabon/effects.hpp"

namespace voyabon::gui {
namespace {

namespace fs = std::filesystem;

core::ErrorRecord editorError(std::string code, std::string message,
                              std::string field = {}, std::string file = {}) {
    nlohmann::json context = nlohmann::json::object();
    if (!field.empty()) context["field"] = std::move(field);
    if (!file.empty()) context["file"] = std::move(file);
    return core::ErrorRecord(std::move(code), std::move(message), std::move(context));
}

std::string defaultTarget(const std::string& type) {
    return type == "damage" ? "enemy" : "self";
}

nlohmann::json deckJson(const core::Deck& deck) {
    nlohmann::json cards = nlohmann::json::array();
    for (const auto& entry : deck.cards) {
        cards.push_back(
            nlohmann::json{{"card", entry.cardId}, {"quantity", entry.quantity}});
    }
    return nlohmann::json{{"id", deck.id}, {"cards", std::move(cards)}};
}

/// Deck ids are not filenames (the loader does not require a match), so find
/// the source by the `id` field rather than assuming decks/<id>.json.
std::vector<fs::path> findDeckFiles(const fs::path& projectPath,
                                    const std::string& deckId) {
    std::vector<fs::path> matches;
    const fs::path decksDir = projectPath / "decks";
    std::error_code error;
    if (!fs::is_directory(decksDir, error)) return matches;

    for (fs::directory_iterator it(decksDir, error), end; !error && it != end;
         it.increment(error)) {
        std::error_code entryError;
        if (!it->is_regular_file(entryError) || entryError) continue;
        if (it->path().extension() != ".json") continue;

        std::ifstream in(it->path(), std::ios::binary);
        if (!in.is_open()) continue;
        nlohmann::json json;
        try {
            in >> json;
        } catch (const std::exception&) {
            continue;  // the loader reports malformed deck files
        }
        const auto idIt = json.find("id");
        if (idIt != json.end() && idIt->is_string() &&
            idIt->get<std::string>() == deckId) {
            matches.push_back(it->path());
        }
    }
    return matches;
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
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ||
              c == '_' || c == '.')) {
            return false;
        }
    }
    return true;
}

void CardEditor::begin(const core::CardDefinition& card) {
    draft_ = card;
    baseline_ = card;
    isNew_ = false;
    undo_.clear();
    redo_.clear();
}

void CardEditor::beginNew(std::string id, std::string name) {
    draft_ = core::CardDefinition(std::move(id), std::move(name), 0, {});
    baseline_ = core::CardDefinition{};
    isNew_ = true;
    undo_.clear();
    redo_.clear();
}

void CardEditor::clear() {
    draft_.reset();
    baseline_ = core::CardDefinition{};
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

void CardEditor::addEffect() {
    if (!draft_.has_value() || draft_->effects.size() >= kMaxEditorEffects) return;
    snapshot();
    draft_->effects.emplace_back("damage", nlohmann::json{{"amount", 1}});
}

void CardEditor::removeEffect(std::size_t index) {
    if (!draft_.has_value() || index >= draft_->effects.size()) return;
    snapshot();
    draft_->effects.erase(draft_->effects.begin() +
                          static_cast<std::ptrdiff_t>(index));
}

void CardEditor::mutateEffect(
    std::size_t index, const std::function<void(core::EffectRecord&)>& mutate) {
    if (!draft_.has_value() || index >= draft_->effects.size()) return;
    snapshot();
    mutate(draft_->effects[index]);
}

void CardEditor::setEffectType(std::size_t index, const std::string& type) {
    mutateEffect(index, [&type](core::EffectRecord& effect) {
        effect.type = type;
        effect.payload.erase("target");  // use the new type's default target
        if (!effect.payload.contains("amount")) effect.payload["amount"] = 1;
    });
}

void CardEditor::setEffectAmount(std::size_t index, std::int64_t amount) {
    mutateEffect(index, [amount](core::EffectRecord& effect) {
        effect.payload["amount"] = amount;
    });
}

void CardEditor::setEffectTarget(std::size_t index, const std::string& target) {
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
        result.errors.push_back(
            editorError("no-card", "no card is being edited"));
        return result;
    }

    if (!isValidCardId(draft_->id)) {
        result.errors.push_back(editorError(
            "invalid-card-id",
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
        result.errors.push_back(
            editorError("invalid-argument", "card cost must be >= 0", "cost"));
    }
    if (draft_->effects.size() > kMaxEditorEffects) {
        result.errors.push_back(editorError(
            "too-many-effects",
            "a card may have at most " + std::to_string(kMaxEditorEffects) +
                " effects",
            "effects"));
    }

    auto coreRoundTrip = core::CardDefinition::fromJSON(draft_->toJSON());
    if (!coreRoundTrip.has_value()) result.errors.push_back(coreRoundTrip.error());

    auto effects = duel::parseCardEffects(*draft_);
    if (!effects.has_value()) result.errors.push_back(effects.error());

    result.valid = result.errors.empty();
    return result;
}

std::vector<core::ErrorRecord> CardEditor::save(
    const std::filesystem::path& projectPath, const core::Project& project) {
    auto validation = validate();
    if (!validation.valid) return validation.errors;

    const fs::path cardsDir = projectPath / "cards";
    if (!fs::exists(cardsDir) || !fs::is_directory(cardsDir)) {
        return {editorError("missing-directory", "cards/ directory does not exist",
                            {}, cardsDir.string())};
    }

    if (isNew_) {
        for (const auto& existing : project.cards) {
            if (existing.id == draft_->id) {
                return {editorError("duplicate-id",
                                    "duplicate card id: " + draft_->id, "id")};
            }
        }
    }

    const fs::path path = cardsDir / (draft_->id + ".json");
    if (isNew_ && fs::exists(path)) {
        return {editorError("duplicate-id",
                            "a card file already exists: " + path.string(), "id",
                            path.string())};
    }
    if (!isNew_ && !fs::exists(path)) {
        return {editorError("card-file-missing",
                            "card file does not exist: " + path.string(), "id",
                            path.string())};
    }

    std::string text;
    try {
        text = draft_->toJSON().dump(2) + "\n";
    } catch (const std::exception& e) {
        return {editorError("serialize-error",
                            std::string("cannot serialize card: ") + e.what())};
    }

    const fs::path temp = cardsDir / (draft_->id + ".json.tmp");
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            return {editorError("write-error", "cannot open temp file",
                                {}, temp.string())};
        }
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();
        if (!out.good()) {
            out.close();
            std::error_code ignored;
            fs::remove(temp, ignored);
            return {editorError("write-error", "cannot write temp file",
                                {}, temp.string())};
        }
    }

    std::error_code error;
    fs::rename(temp, path, error);
    if (error) {
        std::error_code ignored;
        fs::remove(temp, ignored);
        return {editorError("write-error",
                            "cannot replace card file: " + error.message(), {},
                            path.string())};
    }

    baseline_ = *draft_;
    isNew_ = false;
    undo_.clear();
    redo_.clear();
    return {};
}

void DeckEditor::begin(const core::Deck& deck) {
    draft_ = deck;
    baseline_ = deck;
}

void DeckEditor::clear() {
    draft_.reset();
    baseline_ = core::Deck{};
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

DeckValidation DeckEditor::validate(const core::Project& project) const {
    DeckValidation result;
    if (!draft_.has_value()) {
        result.errors.push_back(
            editorError("no-deck", "no deck is being edited"));
        return result;
    }

    if (draft_->id.empty()) {
        result.errors.push_back(editorError(
            "missing-required-field", "deck id must not be empty", "id"));
    }
    if (draft_->cards.empty()) {
        result.errors.push_back(editorError(
            "missing-required-field",
            "deck requires at least one card entry", "cards"));
    }

    std::set<std::string> seen;
    std::uint64_t totalCards = 0;
    for (const auto& entry : draft_->cards) {
        if (!projectHasCard(project, entry.cardId)) {
            result.errors.push_back(editorError(
                "unresolvable-reference",
                "deck references unknown card id: " + entry.cardId, "cards"));
        }
        if (entry.quantity < 1 || entry.quantity > core::kMaxDeckQuantity) {
            result.errors.push_back(editorError(
                "out-of-range",
                "deck quantity must be in [1, " +
                    std::to_string(core::kMaxDeckQuantity) + "] for card " +
                    entry.cardId,
                "cards"));
        }
        if (!seen.insert(entry.cardId).second) {
            result.errors.push_back(editorError(
                "duplicate-id", "duplicate card entry in deck: " + entry.cardId,
                "cards"));
        }
        totalCards += entry.quantity;
        if (totalCards > core::kMaxDeckSize) {
            result.errors.push_back(editorError(
                "out-of-range",
                "deck exceeds the maximum size of " +
                    std::to_string(core::kMaxDeckSize) + " cards",
                "cards"));
            break;
        }
    }

    result.valid = result.errors.empty();
    return result;
}

std::vector<core::ErrorRecord> DeckEditor::save(
    const std::filesystem::path& projectPath, const core::Project& project) {
    auto validation = validate(project);
    if (!validation.valid) return validation.errors;

    const fs::path decksDir = projectPath / "decks";
    if (!fs::exists(decksDir) || !fs::is_directory(decksDir)) {
        return {editorError("missing-directory", "decks/ directory does not exist",
                            {}, decksDir.string())};
    }

    auto matches = findDeckFiles(projectPath, draft_->id);
    if (matches.empty()) {
        return {editorError("deck-file-missing",
                            "no deck file has id: " + draft_->id, "id",
                            decksDir.string())};
    }
    if (matches.size() > 1) {
        return {editorError("duplicate-id",
                            "multiple deck files have id: " + draft_->id, "id",
                            decksDir.string())};
    }
    const fs::path path = matches.front();

    std::string text;
    try {
        text = deckJson(*draft_).dump(2) + "\n";
    } catch (const std::exception& e) {
        return {editorError("serialize-error",
                            std::string("cannot serialize deck: ") + e.what())};
    }

    const fs::path temp = path.string() + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            return {editorError("write-error", "cannot open temp file",
                                {}, temp.string())};
        }
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();
        if (!out.good()) {
            out.close();
            std::error_code ignored;
            fs::remove(temp, ignored);
            return {editorError("write-error", "cannot write temp file",
                                {}, temp.string())};
        }
    }

    std::error_code error;
    fs::rename(temp, path, error);
    if (error) {
        std::error_code ignored;
        fs::remove(temp, ignored);
        return {editorError("write-error",
                            "cannot replace deck file: " + error.message(), {},
                            path.string())};
    }

    baseline_ = *draft_;
    return {};
}

}  // namespace voyabon::gui
