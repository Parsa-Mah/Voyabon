// voyabon-api - card services (typed CRUD, validation, atomic writes).
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <system_error>
#include <utility>

#include "internal.hpp"
#include "voyabon/api.hpp"
#include "voyabon/effects.hpp"
#include "voyabon/hash.hpp"

namespace voyabon::api {
namespace {

namespace fs = std::filesystem;

fs::path cardPath(const fs::path& projectPath, const std::string& id) {
    return projectPath / "cards" / (id + ".json");
}

std::string cardEtag(const core::CardDefinition& card) {
    return contentEtag(card.toJSON());
}

CardView makeView(const fs::path& file, const core::CardDefinition& card) {
    return CardView{card, cardEtag(card), file};
}

Result<void> validateVisualReferences(const Client& client, const core::CardDefinition& card) {
    if (!card.visual.artAssetId.empty()) {
        auto asset = client.getAsset(card.visual.artAssetId);
        if (!asset.has_value()) {
            if (asset.error().first() != nullptr &&
                asset.error().first()->code == "asset-not-found") {
                return std::unexpected(ApiError::make(
                    "unresolvable-reference",
                    "card visual references unknown asset id: " + card.visual.artAssetId,
                    nlohmann::json{{"field", "visual.art"}, {"asset", card.visual.artAssetId}}));
            }
            return std::unexpected(asset.error());
        }
    }
    if (!card.visual.templateId.empty()) {
        auto cardTemplate = client.getTemplate(card.visual.templateId);
        if (!cardTemplate.has_value()) {
            if (cardTemplate.error().first() != nullptr &&
                cardTemplate.error().first()->code == "template-not-found") {
                return std::unexpected(ApiError::make(
                    "unresolvable-reference",
                    "card visual references unknown template id: " + card.visual.templateId,
                    nlohmann::json{{"field", "visual.template"},
                                   {"template", card.visual.templateId}}));
            }
            return std::unexpected(cardTemplate.error());
        }
    }

    if (!card.visual.overrides.is_object()) return {};
    for (const auto& [layerId, overrides] : card.visual.overrides.items()) {
        if (!overrides.is_object()) {
            return std::unexpected(ApiError::make(
                "invalid-type", "card visual override '" + layerId + "' must be an object",
                nlohmann::json{{"field", "visual.overrides." + layerId}}));
        }
        for (const auto& [key, expectedKind] :
             std::initializer_list<std::pair<const char*, AssetKind>>{{"asset", AssetKind::Image},
                                                                      {"font", AssetKind::Font}}) {
            const auto value = overrides.find(key);
            if (value == overrides.end()) continue;
            if (!value->is_string()) {
                return std::unexpected(ApiError::make(
                    "invalid-type",
                    "card visual override '" + layerId + "." + key + "' must be a string",
                    nlohmann::json{{"field", "visual.overrides." + layerId + "." + key}}));
            }
            const std::string assetId = value->get<std::string>();
            if (assetId.empty()) continue;
            auto asset = client.getAsset(assetId);
            if (!asset.has_value()) {
                if (asset.error().first() != nullptr &&
                    asset.error().first()->code == "asset-not-found") {
                    return std::unexpected(ApiError::make(
                        "unresolvable-reference",
                        "card visual override '" + layerId + "." + key +
                            "' references unknown asset id '" + assetId + "'",
                        nlohmann::json{{"field", "visual.overrides." + layerId + "." + key},
                                       {"asset", assetId}}));
                }
                return std::unexpected(asset.error());
            }
            if (asset->asset.kind != expectedKind) {
                return std::unexpected(ApiError::make(
                    "asset-kind-mismatch",
                    "card visual override '" + layerId + "." + key + "' expects an " +
                        assetKindName(expectedKind) + " asset",
                    nlohmann::json{{"field", "visual.overrides." + layerId + "." + key},
                                   {"asset", assetId}}));
            }
        }
    }
    return {};
}

Result<CardView> requireCardView(const fs::path& projectPath, const core::Project& project,
                                 const std::string& id) {
    if (!detail::isSafeFileId(id)) return std::unexpected(detail::invalidCardId(id));
    const auto* card = detail::findCard(project, id);
    if (card == nullptr) {
        return std::unexpected(ApiError::make("card-not-found",
                                              "card '" + id + "' not found in this project",
                                              nlohmann::json{{"id", id}}));
    }
    auto file = detail::findCardFile(projectPath, id);
    if (!file.has_value()) return std::unexpected(file.error());
    return makeView(*file, *card);
}

}  // namespace

Result<std::vector<CardView>> Client::listCards() const {
    auto loaded = detail::requireSession(projectPath_);
    if (!loaded.has_value()) return std::unexpected(loaded.error());

    std::vector<CardView> cards;
    cards.reserve(loaded->project->cards.size());
    for (const auto& card : loaded->project->cards) {
        auto file = detail::findCardFile(projectPath_, card.id);
        if (!file.has_value()) return std::unexpected(file.error());
        cards.push_back(makeView(*file, card));
    }
    std::sort(cards.begin(), cards.end(),
              [](const CardView& a, const CardView& b) { return a.card.id < b.card.id; });
    return cards;
}

Result<CardView> Client::getCard(const std::string& id) const {
    auto loaded = detail::requireSession(projectPath_);
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    return requireCardView(projectPath_, *loaded->project, id);
}

Result<CardView> Client::createCard(const core::CardDefinition& card) {
    auto loaded = detail::requireSession(projectPath_);
    if (!loaded.has_value()) return std::unexpected(loaded.error());

    const duel::DuelConfig* config = loaded->config.has_value() ? &*loaded->config : nullptr;
    auto validation = detail::validateCard(card, config);
    if (!validation.has_value()) return std::unexpected(validation.error());
    auto visual = validateVisualReferences(*this, card);
    if (!visual.has_value()) return std::unexpected(visual.error());

    if (detail::findCard(*loaded->project, card.id) != nullptr) {
        return std::unexpected(ApiError::make(
            "duplicate-id", "card id '" + card.id + "' already exists in this project",
            nlohmann::json{{"field", "id"}}));
    }

    const fs::path cardsDir = projectPath_ / "cards";
    std::error_code dirError;
    if (!fs::is_directory(cardsDir, dirError) || dirError) {
        return std::unexpected(ApiError::make("missing-directory",
                                              "cards/ directory does not exist",
                                              nlohmann::json{{"file", cardsDir.string()}}));
    }

    const fs::path path = cardPath(projectPath_, card.id);
    if (fs::exists(path)) {
        return std::unexpected(
            ApiError::make("duplicate-id", "a card file already exists: " + path.string(),
                           nlohmann::json{{"field", "id"}, {"file", path.string()}}));
    }

    std::string text;
    try {
        text = card.toJSON().dump(2) + "\n";
    } catch (const std::exception& e) {
        return std::unexpected(
            ApiError::make("serialize-error", std::string("cannot serialize card: ") + e.what()));
    }

    auto written = detail::writeFileAtomic(path, text);
    if (!written.has_value()) return std::unexpected(written.error());

    auto valid =
        detail::requireProjectValid(projectPath_, "project no longer validates after create_card");
    if (!valid.has_value()) return std::unexpected(valid.error());
    return requireCardView(projectPath_, *valid->project, card.id);
}

Result<CardView> Client::updateCard(const core::CardDefinition& card,
                                    const std::optional<std::string>& expectedEtag) {
    auto loaded = detail::requireSession(projectPath_);
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    if (!detail::isSafeFileId(card.id)) return std::unexpected(detail::invalidCardId(card.id));

    const auto* existing = detail::findCard(*loaded->project, card.id);
    if (existing == nullptr) {
        return std::unexpected(ApiError::make("card-not-found",
                                              "card '" + card.id + "' not found in this project",
                                              nlohmann::json{{"id", card.id}}));
    }
    if (expectedEtag.has_value()) {
        const std::string actual = cardEtag(*existing);
        if (*expectedEtag != actual) {
            return std::unexpected(detail::versionMismatch(*expectedEtag, actual));
        }
    }

    const duel::DuelConfig* config = loaded->config.has_value() ? &*loaded->config : nullptr;
    auto validation = detail::validateCard(card, config);
    if (!validation.has_value()) return std::unexpected(validation.error());
    auto visual = validateVisualReferences(*this, card);
    if (!visual.has_value()) return std::unexpected(visual.error());

    auto file = detail::findCardFile(projectPath_, card.id);
    if (!file.has_value()) return std::unexpected(file.error());
    const fs::path path = *file;
    std::error_code fileError;
    if (!fs::is_regular_file(path, fileError) || fileError) {
        return std::unexpected(
            ApiError::make("card-file-missing", "card file does not exist: " + path.string(),
                           nlohmann::json{{"id", card.id}, {"file", path.string()}}));
    }

    std::string text;
    try {
        text = card.toJSON().dump(2) + "\n";
    } catch (const std::exception& e) {
        return std::unexpected(
            ApiError::make("serialize-error", std::string("cannot serialize card: ") + e.what()));
    }

    auto written = detail::writeFileAtomic(path, text);
    if (!written.has_value()) return std::unexpected(written.error());

    auto valid =
        detail::requireProjectValid(projectPath_, "project no longer validates after update_card");
    if (!valid.has_value()) return std::unexpected(valid.error());
    return requireCardView(projectPath_, *valid->project, card.id);
}

Result<CardView> Client::addEffect(const std::string& cardId, const core::EffectRecord& effect,
                                   const std::optional<std::string>& expectedEtag) {
    auto existing = getCard(cardId);
    if (!existing.has_value()) return std::unexpected(existing.error());
    if (expectedEtag.has_value() && *expectedEtag != existing->etag) {
        return std::unexpected(detail::versionMismatch(*expectedEtag, existing->etag));
    }

    if (existing->card.effects.size() >= duel::kMaxCardEffects) {
        return std::unexpected(ApiError::make(
            "too-many-effects",
            "card '" + cardId + "' already has the maximum of " +
                std::to_string(duel::kMaxCardEffects) + " effects",
            nlohmann::json{{"id", cardId}, {"maximum", duel::kMaxCardEffects}}));
    }

    core::CardDefinition updated = existing->card;
    updated.effects.push_back(effect);
    return updateCard(updated, existing->etag);
}

Result<void> Client::deleteCard(const std::string& id, bool force,
                                const std::optional<std::string>& expectedEtag) {
    if (!detail::isSafeFileId(id)) return std::unexpected(detail::invalidCardId(id));
    auto loaded = detail::requireSession(projectPath_);
    if (!loaded.has_value()) return std::unexpected(loaded.error());

    const auto* existing = detail::findCard(*loaded->project, id);
    if (existing == nullptr) {
        return std::unexpected(ApiError::make("card-not-found",
                                              "card '" + id + "' not found in this project",
                                              nlohmann::json{{"id", id}}));
    }
    if (expectedEtag.has_value()) {
        const std::string actual = cardEtag(*existing);
        if (*expectedEtag != actual) {
            return std::unexpected(detail::versionMismatch(*expectedEtag, actual));
        }
    }

    std::vector<std::string> referencedBy;
    for (const auto& deck : loaded->project->decks) {
        bool referenced = false;
        for (const auto& entries : {deck.cards, deck.sideboard}) {
            for (const auto& entry : entries) {
                if (entry.cardId == id) {
                    referenced = true;
                    break;
                }
            }
            if (referenced) break;
        }
        if (referenced) referencedBy.push_back(deck.id);
    }
    if (!referencedBy.empty()) {
        const std::string hint =
            force ? "; remove the deck references before deleting (force does not bypass card "
                    "references)"
                  : "";
        return std::unexpected(
            ApiError::make("card-in-use",
                           "card '" + id + "' is referenced by one or more decks" + hint,
                           nlohmann::json{{"id", id}, {"decks", referencedBy}}));
    }

    auto file = detail::findCardFile(projectPath_, id);
    if (!file.has_value()) return std::unexpected(file.error());
    std::error_code error;
    const fs::path path = *file;
    if (!fs::remove(path, error) || error) {
        return std::unexpected(ApiError::make("delete-error",
                                              "cannot delete card file: " + path.string(),
                                              nlohmann::json{{"id", id}, {"file", path.string()}}));
    }
    return {};
}

}  // namespace voyabon::api
