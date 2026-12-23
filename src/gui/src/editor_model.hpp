// voyabon-gui - headless card editor model (Phase 4, EV-49).
//
// The editor keeps one card draft, a baseline for dirty tracking, and a
// bounded snapshot history for undo/redo. It has no ImGui dependency, so the
// save/validate/undo behavior is unit-testable without a display.
//
// JSON is canonical for the GUI (EV-49): save writes cards/<id>.json only.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "voyabon/error_record.hpp"
#include "voyabon/project.hpp"
#include "voyabon/types.hpp"

namespace voyabon::gui {

/// Same safe alphabet as the DSL/MCP card id rule: a card id doubles as a
/// filename under cards/, so it must never escape that directory.
bool isValidCardId(const std::string& id);

inline constexpr std::size_t kMaxEditorEffects = 64;
inline constexpr std::size_t kMaxEditorHistory = 64;

struct EditorValidation {
    bool valid = false;
    std::vector<core::ErrorRecord> errors;
};

class CardEditor {
public:
    /// Start editing an existing card. Clears history.
    void begin(const core::CardDefinition& card);

    /// Start a new card draft. The id is fixed for the draft (the UI must ask
    /// for it before calling); save rejects an existing id or file.
    void beginNew(std::string id, std::string name);

    void clear();
    bool active() const { return draft_.has_value(); }
    bool isNew() const { return isNew_; }
    const core::CardDefinition& card() const { return *draft_; }

    bool dirty() const;
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    bool undo();
    bool redo();
    void discard();

    void setName(std::string name);
    void setCost(std::int32_t cost);
    void setTiming(std::string timing);
    void setKind(std::string kind);
    void setHealth(std::int32_t health);
    /// Set or clear (empty object/null) the card's optional alternative_cost object.
    void setAlternativeCost(nlohmann::json alternativeCost);
    void setVisual(core::CardVisual visual);

    /// Per-card template overrides, addressed by layer id. Keys are the
    /// composer's override fields (`color`, `background`, `text`, `asset`,
    /// `font`, `font_size`, `align`, `max_lines`, `corner_radius`, `fit`).
    bool hasVisualOverrides(const std::string& layerId) const;
    std::optional<nlohmann::json> visualOverride(const std::string& layerId,
                                                 const std::string& key) const;
    void setVisualOverride(const std::string& layerId, const std::string& key,
                           nlohmann::json value);
    void clearVisualOverride(const std::string& layerId, const std::string& key);
    void clearVisualOverrides(const std::string& layerId);
    void clearAllVisualOverrides();

    void addEffect();
    void removeEffect(std::size_t index);
    void setEffectType(std::size_t index, const std::string& type);
    void setEffectAmount(std::size_t index, std::int64_t amount);
    void setEffectTarget(std::size_t index, const std::string& target);

    /// Validate the draft against the core card shape and the duel effect
    /// parser (types, targets, amount bounds, per-card cumulative bounds).
    EditorValidation validate() const;

    /// Validate and atomically write <projectPath>/cards/<id>.json. On
    /// success the baseline becomes the draft and history is cleared. On
    /// failure no file is changed and the returned errors are non-empty.
    std::vector<core::ErrorRecord> save(const std::filesystem::path& projectPath,
                                        const core::Project& project);

private:
    void snapshot();
    void mutateEffect(std::size_t index, const std::function<void(core::EffectRecord&)>& mutate);

    std::optional<core::CardDefinition> draft_;
    core::CardDefinition baseline_;
    std::string expectedEtag_;  // ETag of the loaded card; sent on update
    bool isNew_ = false;
    std::vector<core::CardDefinition> undo_;
    std::vector<core::CardDefinition> redo_;
};

struct DeckValidation {
    bool valid = false;
    std::vector<core::ErrorRecord> errors;
};

/// Headless deck draft/save layer (EV-51). A new card is only playable once a
/// deck references it, so the IDE shell edits deck membership next to cards.
/// Save resolves the source file by the deck's JSON `id`, validates against the
/// loaded project, and writes atomically; JSON remains canonical.
class DeckEditor {
public:
    void begin(const core::Deck& deck);
    void clear();
    bool active() const { return draft_.has_value(); }
    const core::Deck& deck() const { return *draft_; }

    bool dirty() const;
    void discard();

    /// Add one copy of a card, or increment an existing entry (capped at the
    /// core deck-quantity bound). Unknown ids are kept and rejected by
    /// validate() so the UI can explain the problem.
    void addCard(std::string cardId);
    void removeCard(const std::string& cardId);
    void setQuantity(const std::string& cardId, std::uint32_t quantity);
    void setQuantityAt(std::size_t index, std::uint32_t quantity);
    void addSideboardCard(std::string cardId);
    void removeSideboardCard(const std::string& cardId);
    void setSideboardQuantity(const std::string& cardId, std::uint32_t quantity);

    DeckValidation validate(const core::Project& project) const;

    /// Validate and atomically write the matching decks/*.json file. On
    /// failure no file is changed and the returned errors are non-empty.
    std::vector<core::ErrorRecord> save(const std::filesystem::path& projectPath,
                                        const core::Project& project);

private:
    std::optional<core::Deck> draft_;
    core::Deck baseline_;
    std::string expectedEtag_;  // ETag of the loaded deck; sent on update
};

}  // namespace voyabon::gui
