// voyabon-gui - headless card editor model implementation (Phase 4, EV-49).
#include "editor_model.hpp"

#include <cstddef>
#include <exception>
#include <fstream>
#include <system_error>
#include <utility>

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

}  // namespace voyabon::gui
