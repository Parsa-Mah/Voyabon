// voyabon-play-scene - read-only Play table/card scene builder (M8.2 Section E).
#include "voyabon/play_scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "draw_util.hpp"
#include "text_layout.hpp"
#include "voyabon/render2d/font.hpp"
#include "voyabon/runtime_ui.hpp"

namespace voyabon::play {
namespace {

using render2d::Color;
using render2d::Rect;

constexpr float kDesignWidth = 640.0f;
constexpr float kDesignHeight = 360.0f;
constexpr std::uint32_t kLayerBackground = 0;
constexpr std::uint32_t kLayerPanels = 1;
constexpr std::uint32_t kLayerCards = 2;
constexpr std::uint32_t kLayerOverlays = 3;
constexpr std::uint32_t kLayerHud = 4;
constexpr std::uint32_t kLayerPicker = 5;

constexpr Color kBackground = Color::rgba(18, 22, 29);
constexpr Color kTableBackground = Color::rgba(22, 32, 38);
constexpr Color kTableBorder = Color::rgba(44, 58, 70);
constexpr Color kTextBright = Color::rgba(235, 240, 247);
constexpr Color kTextNormal = Color::rgba(214, 222, 232);
constexpr Color kTextDim = Color::rgba(160, 174, 194);

struct Layout {
    float scale = 1.0f;
    float offsetX = 0.0f;
    float offsetY = 0.0f;

    Rect map(const Rect& rect) const {
        return {offsetX + rect.x * scale, offsetY + rect.y * scale, rect.width * scale,
                rect.height * scale};
    }
    render2d::Vec2 point(float x, float y) const {
        return {offsetX + x * scale, offsetY + y * scale};
    }
};

Layout makeLayout(std::uint32_t width, std::uint32_t height) {
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float scale = std::min(w / kDesignWidth, h / kDesignHeight);
    return Layout{scale, (w - kDesignWidth * scale) * 0.5f, (h - kDesignHeight * scale) * 0.5f};
}

const core::CardDefinition* findCard(const core::Project& project, const std::string& id) {
    for (const auto& card : project.cards) {
        if (card.id == id) {
            return &card;
        }
    }
    return nullptr;
}

const api::CardTemplate* findTemplate(const std::vector<api::TemplateView>& templates,
                                      const std::string& id) {
    for (const auto& view : templates) {
        if (view.cardTemplate.id == id) {
            return &view.cardTemplate;
        }
    }
    return nullptr;
}

void addText(render2d::DrawList& list, const Layout& layout, const std::string& text, float x,
             float y, Color color, float designScale, std::uint32_t layer) {
    if (text.empty() || designScale <= 0.0f) {
        return;
    }
    render2d::TextDraw draw;
    draw.font = render2d::kEmbeddedPixelFont;
    draw.text = text;
    draw.position = layout.point(x, y);
    draw.color = color;
    draw.scale = designScale * layout.scale;
    draw.layer = layer;
    list.addText(std::move(draw));
}

float designTextWidth(const render2d::BitmapFont& font, const std::string& text,
                      float designScale) {
    return detail::textWidth(font, text, designScale);
}

void addCenteredText(render2d::DrawList& list, const render2d::BitmapFont& font,
                     const Layout& layout, const std::string& text, float centerX, float y,
                     Color color, float designScale, std::uint32_t layer) {
    if (text.empty()) {
        return;
    }
    const float width = designTextWidth(font, text, designScale);
    addText(list, layout, text, centerX - width * 0.5f, y, color, designScale, layer);
}

Color effectAccent(const core::CardDefinition* card) {
    if (card != nullptr) {
        for (const auto& effect : card->effects) {
            if (effect.type == "damage") {
                return Color::rgba(242, 122, 107);
            }
            if (effect.type == "heal") {
                return Color::rgba(107, 217, 140);
            }
            if (effect.type == "draw") {
                return Color::rgba(115, 184, 250);
            }
            if (effect.type == "destroy") {
                return Color::rgba(250, 92, 87);
            }
            if (effect.type == "exile") {
                return Color::rgba(191, 128, 242);
            }
            if (effect.type == "discard") {
                return Color::rgba(235, 158, 89);
            }
            if (effect.type == "trigger") {
                return Color::rgba(219, 184, 250);
            }
            if (effect.type == "continuous") {
                return Color::rgba(242, 209, 115);
            }
            if (effect.type == "condition") {
                return Color::rgba(140, 224, 209);
            }
            if (effect.type == "keyword") {
                return Color::rgba(250, 219, 140);
            }
        }
    }
    return Color::rgba(128, 143, 168);
}

void drawFallbackCard(render2d::DrawList& list, const Layout& layout,
                      const core::CardDefinition* card, const std::string& cardId,
                      const Rect& designRect, bool playable, PlaySceneResult& result) {
    if (!designRect.valid()) {
        return;
    }
    const render2d::BitmapFont& font = render2d::embeddedPixelFont();
    const Rect cardRect = layout.map(designRect);
    const float borderWidth = std::max(1.0f, layout.scale);
    detail::addQuad(list, cardRect, playable ? Color::rgba(45, 68, 96) : Color::rgba(32, 38, 48),
                    kLayerCards);
    detail::addRectOutline(list, cardRect, borderWidth,
                           playable ? Color::rgba(120, 190, 250) : Color::rgba(64, 74, 88),
                           kLayerCards);

    if (card == nullptr) {
        result.diagnostics.push_back("missing-card: '" + cardId + "'");
        const std::string label =
            detail::truncateText(font, cardId, 1.0f, std::max(1.0f, designRect.width - 12.0f));
        addText(list, layout, label, designRect.x + 6.0f, designRect.y + 10.0f, kTextBright, 1.0f,
                kLayerCards);
        return;
    }

    detail::addQuad(list,
                    layout.map({designRect.x, designRect.y, designRect.width,
                                std::min(3.0f, designRect.height)}),
                    effectAccent(card), kLayerCards);

    const float nameScale = 1.25f;
    const Rect costBoxDesign{designRect.right() - 26.0f, designRect.y + 6.0f, 20.0f, 16.0f};
    const float nameWidth = std::max(1.0f, designRect.width - 38.0f);
    const std::string name = detail::truncateText(font, card->name.empty() ? card->id : card->name,
                                                  nameScale, nameWidth);
    addText(list, layout, name, designRect.x + 6.0f, designRect.y + 7.0f, kTextBright, nameScale,
            kLayerCards);

    const Rect costBox = layout.map(costBoxDesign);
    detail::addQuad(list, costBox, Color::rgba(34, 58, 105), kLayerCards);
    detail::addRectOutline(list, costBox, std::max(1.0f, layout.scale), Color::rgba(90, 125, 175),
                           kLayerCards);
    const std::string costText = detail::truncateText(font, std::to_string(card->cost), 1.0f,
                                                      std::max(1.0f, costBoxDesign.width - 2.0f));
    const float costWidth = designTextWidth(font, costText, 1.0f);
    addText(list, layout, costText, costBoxDesign.x + (costBoxDesign.width - costWidth) * 0.5f,
            costBoxDesign.y + 4.0f, kTextBright, 1.0f, kLayerCards);

    detail::addQuad(
        list,
        layout.map({designRect.x + 6.0f, designRect.y + 25.0f, designRect.width - 12.0f, 1.0f}),
        Color::rgba(64, 78, 96), kLayerCards);

    std::vector<std::string> lines = gui::effectLines(*card);
    if (lines.empty()) {
        lines.push_back("no effects");
    }
    const float startY = designRect.y + 31.0f;
    const float available = std::max(0.0f, designRect.bottom() - 6.0f - startY);
    const std::size_t maxLines = static_cast<std::size_t>(available / 10.0f);
    const std::size_t drawnLines = std::min({lines.size(), maxLines, std::size_t{8}});
    for (std::size_t index = 0; index < drawnLines; ++index) {
        const std::string line = detail::truncateText(font, lines[index], 1.0f,
                                                      std::max(1.0f, designRect.width - 12.0f));
        addText(list, layout, line, designRect.x + 6.0f, startY + static_cast<float>(index) * 10.0f,
                lines.size() == 1 && lines[0] == "no effects" ? kTextDim : kTextNormal, 1.0f,
                kLayerCards);
    }
}

std::string displayCardName(const core::Project* project, const std::string& cardId) {
    if (project != nullptr) {
        const core::CardDefinition* card = findCard(*project, cardId);
        if (card != nullptr && !card->name.empty()) {
            return card->name;
        }
    }
    return cardId;
}

void drawPickerButton(render2d::DrawList& list, const Layout& layout,
                      const render2d::BitmapFont& font, const Rect& designRect,
                      const std::string& label, bool enabled) {
    const Rect actual = layout.map(designRect);
    detail::addQuad(list, actual, enabled ? Color::rgba(44, 74, 108) : Color::rgba(32, 38, 46),
                    kLayerPicker);
    detail::addRectOutline(list, actual, std::max(1.0f, layout.scale),
                           enabled ? Color::rgba(120, 170, 220) : Color::rgba(68, 78, 90),
                           kLayerPicker);
    const std::string fitted =
        detail::truncateText(font, label, 1.0f, std::max(1.0f, designRect.width - 8.0f));
    const float width = designTextWidth(font, fitted, 1.0f);
    addText(list, layout, fitted, designRect.x + (designRect.width - width) * 0.5f,
            designRect.y + (designRect.height - 8.0f) * 0.5f,
            enabled ? kTextBright : Color::rgba(130, 138, 150), 1.0f, kLayerPicker);
}

void drawBoardFallbackCard(render2d::DrawList& list, const Layout& layout,
                           const core::CardDefinition* card, const std::string& cardId,
                           const Rect& designRect, PlaySceneResult& result) {
    if (!designRect.valid()) {
        return;
    }
    const render2d::BitmapFont& font = render2d::embeddedPixelFont();
    const Rect cardRect = layout.map(designRect);
    detail::addQuad(list, cardRect, Color::rgba(32, 38, 48), kLayerCards);
    detail::addRectOutline(list, cardRect, std::max(1.0f, layout.scale), Color::rgba(64, 74, 88),
                           kLayerCards);
    if (card == nullptr) {
        result.diagnostics.push_back("missing-card: '" + cardId + "'");
    }
    detail::addQuad(list,
                    layout.map({designRect.x, designRect.y, designRect.width,
                                std::min(3.0f, designRect.height)}),
                    effectAccent(card), kLayerCards);

    const std::string name =
        card != nullptr ? (card->name.empty() ? card->id : card->name) : cardId;
    const float maxWidth = std::max(1.0f, designRect.width - 8.0f);
    float textScale = 1.0f;
    const float naturalWidth = designTextWidth(font, name, 1.0f);
    if (naturalWidth > maxWidth && naturalWidth > 0.0f) {
        textScale = std::max(0.6f, maxWidth / naturalWidth);
    }
    const std::string fitted = detail::truncateText(font, name, textScale, maxWidth);
    addText(list, layout, fitted, designRect.x + 4.0f, designRect.y + 8.0f, kTextBright, textScale,
            kLayerCards);
}

void drawEntityHealthBadge(render2d::DrawList& list, const Layout& layout,
                           const render2d::BitmapFont& font, const Rect& designRect,
                           const PlaySceneBoardEntity& entity) {
    const std::string full =
        "HP " + std::to_string(entity.health) + "/" + std::to_string(entity.maxHealth);
    const std::string compact =
        std::to_string(entity.health) + "/" + std::to_string(entity.maxHealth);
    const float maxWidth = std::max(1.0f, designRect.width - 8.0f);
    std::string text = designTextWidth(font, full, 1.0f) <= maxWidth ? full : compact;
    float textScale = 1.0f;
    const float naturalWidth = designTextWidth(font, text, 1.0f);
    if (naturalWidth > maxWidth && naturalWidth > 0.0f) {
        textScale = std::max(0.35f, maxWidth / naturalWidth);
    }
    if (designTextWidth(font, text, textScale) > maxWidth) {
        text = detail::truncateText(font, text, textScale, maxWidth);
    }
    const float badgeWidth = std::min(
        designRect.width - 4.0f, std::max(12.0f, designTextWidth(font, text, textScale) + 4.0f));
    const Rect badgeDesign{designRect.x + 2.0f, designRect.bottom() - 11.0f, badgeWidth, 10.0f};
    detail::addQuad(list, layout.map(badgeDesign), Color::rgba(10, 14, 18, 210), kLayerOverlays);
    addText(list, layout, text, badgeDesign.x + 2.0f,
            badgeDesign.y + 1.0f + (1.0f - textScale) * 4.0f, kTextBright, textScale,
            kLayerOverlays);
}

/// Draws one card face (composed template when available, built-in fallback
/// otherwise) at `designRect`; returns the mapped virtual-screen rectangle.
/// `compactFallback` renders the small board-entity fallback tile (full-width
/// name, no cost box/effect lines) instead of the hand-card fallback.
Rect drawSceneCard(render2d::DrawList& list, const Layout& layout, const std::string& cardId,
                   const Rect& designRect, bool playable, const PlaySceneContent& content,
                   ImageTextureCache& textures, PlaySceneResult& result,
                   bool compactFallback = false) {
    const Rect actualRect = layout.map(designRect);
    const core::CardDefinition* card =
        content.project != nullptr ? findCard(*content.project, cardId) : nullptr;
    bool composed = false;
    if (card != nullptr && content.templates != nullptr && !card->visual.templateId.empty()) {
        const api::CardTemplate* cardTemplate =
            findTemplate(*content.templates, card->visual.templateId);
        if (cardTemplate != nullptr) {
            const auto resolver = [&content](const std::string& assetId) {
                if (!content.resolveAsset || assetId.empty()) {
                    return std::string{};
                }
                return content.resolveAsset(assetId);
            };
            const gui::CardRenderPlan plan = gui::composeCard(*cardTemplate, *card, resolver);
            for (const auto& diagnostic : plan.diagnostics) {
                result.diagnostics.push_back("card '" + cardId + "': " + diagnostic);
            }
            const CardPlanDrawResult drawn =
                appendCardPlan(list, plan, actualRect, textures, kLayerCards);
            result.sprites += drawn.sprites;
            result.textDraws += drawn.textDraws;
            for (const auto& diagnostic : drawn.diagnostics) {
                result.diagnostics.push_back("card '" + cardId + "': " + diagnostic);
            }
            composed = true;
        } else {
            result.diagnostics.push_back("missing-template: card '" + cardId + "' template '" +
                                         card->visual.templateId + "'");
        }
    }
    if (!composed) {
        if (compactFallback) {
            drawBoardFallbackCard(list, layout, card, cardId, designRect, result);
        } else {
            drawFallbackCard(list, layout, card, cardId, designRect, playable, result);
        }
    }
    return actualRect;
}

std::string outcomeLabel(const core::Project& project, const duel::DuelState& duel) {
    switch (duel::matchOutcome(duel, project)) {
        case duel::MatchOutcome::Eliminated:
            if (duel.winner >= 0 && static_cast<std::size_t>(duel.winner) < duel.players.size()) {
                return duel.players[static_cast<std::size_t>(duel.winner)].id + " wins";
            }
            return "eliminated";
        case duel::MatchOutcome::MaxTicks:
            return "max_ticks";
        case duel::MatchOutcome::Stalemate:
            return "stalemate";
        case duel::MatchOutcome::InProgress:
            return "";
    }
    return "";
}

std::uint32_t controlId(PlayUiControl control) {
    return static_cast<std::uint32_t>(control);
}

void appendRuntimeHits(PlaySceneResult& result, const std::vector<ui::UiHitTarget>& hits) {
    for (const ui::UiHitTarget& hit : hits) {
        PlaySceneHitTarget target;
        target.rect = hit.rect;
        target.kind = PlaySceneHitKind::RuntimeUi;
        target.uiControl = static_cast<PlayUiControl>(hit.id);
        target.uiValue = hit.value;
        result.hitTargets.push_back(target);
    }
}

std::string deckSelectionText(const std::string& id) {
    return id.empty() ? std::string{"-"} : id;
}

bool snapshotHasPlayableDeck(const PlaySceneSnapshot& snapshot, const PlayUiState& ui) {
    for (const auto& deck : snapshot.decks) {
        if (!deck.id.empty() && !isDeckLocked(ui, deck.id)) return true;
    }
    return false;
}

void drawMainMenuScreen(render2d::DrawList& list, const Layout& layout,
                        const PlaySceneSnapshot& snapshot, const PlaySceneOptions& options,
                        PlaySceneResult& result) {
    ui::UiCanvas canvas(list, layout.scale, layout.offsetX, layout.offsetY, kLayerHud);
    const ui::UiTheme& theme = canvas.theme();
    const PlayUiProgress& progress = options.ui.progress;
    canvas.surface({110.0f, 6.0f, 420.0f, 348.0f}, true, true);
    canvas.label({126.0f, 16.0f, 388.0f, 28.0f}, "Voyabon", theme.text, 2.75f, ui::UiAlign::Center);
    const std::string projectLine = snapshot.projectName + " " + snapshot.projectVersion;
    canvas.label({126.0f, 48.0f, 388.0f, 10.0f}, projectLine, theme.textDim, 1.0f,
                 ui::UiAlign::Center);
    const std::string deckLine = "Decks: " + deckSelectionText(options.ui.playerDeckId) + " vs " +
                                 deckSelectionText(options.ui.opponentDeckId);
    canvas.label({126.0f, 62.0f, 388.0f, 10.0f}, deckLine, theme.textNormal, 1.0f,
                 ui::UiAlign::Center);

    const bool profileVisible = !progress.playerName.empty() || progress.matchesPlayed > 0 ||
                                progress.totalCards > 0 || progress.hasCampaign;
    if (profileVisible) {
        const std::string profileLine =
            (progress.playerName.empty() ? std::string{"Player"} : progress.playerName) +
            "  matches " + std::to_string(progress.matchesPlayed) + "  wins " +
            std::to_string(progress.matchesWon);
        canvas.label({126.0f, 78.0f, 388.0f, 10.0f}, profileLine, theme.textNormal, 1.0f,
                     ui::UiAlign::Center);
        std::string collectionLine = "Cards " + std::to_string(progress.unlockedCards) + "/" +
                                     std::to_string(progress.totalCards) + "  Decks " +
                                     std::to_string(progress.unlockedDecks) + "/" +
                                     std::to_string(progress.totalDecks);
        if (progress.hasCampaign) {
            std::size_t completed = 0;
            for (const auto& stage : progress.stages) {
                if (stage.completed) ++completed;
            }
            collectionLine += "  Campaign " + std::to_string(completed) + "/" +
                              std::to_string(progress.stages.size());
        }
        canvas.label({126.0f, 92.0f, 388.0f, 10.0f}, collectionLine, theme.textDim, 1.0f,
                     ui::UiAlign::Center);
    }

    struct MenuButton {
        const char* label;
        PlayUiControl control;
        bool enabled;
    };
    std::vector<MenuButton> buttons;
    if (progress.hasSave) {
        buttons.push_back({"Continue", PlayUiControl::ContinueMatch, true});
    }
    const bool playable = snapshotHasPlayableDeck(snapshot, options.ui);
    buttons.push_back({"Start Match", PlayUiControl::StartMatch, playable});
    buttons.push_back({"Tutorial", PlayUiControl::OpenTutorial, true});
    buttons.push_back({"Deck Select", PlayUiControl::OpenDeckSelect, true});
    if (progress.hasCampaign) {
        buttons.push_back({"Campaign", PlayUiControl::OpenCampaign, true});
    }
    if (!progress.collection.empty()) {
        buttons.push_back({"Collection", PlayUiControl::OpenCollection, true});
    }
    buttons.push_back({"Settings", PlayUiControl::OpenSettings, true});
    buttons.push_back({"Quit", PlayUiControl::Quit, true});

    std::vector<ui::UiHitTarget> hits;
    const float buttonHeight = 22.0f;
    const float buttonGap = 3.0f;
    float y = profileVisible ? 106.0f : 104.0f;
    for (const MenuButton& button : buttons) {
        canvas.button({150.0f, y, 340.0f, buttonHeight}, button.label,
                      button.enabled ? ui::UiButtonState::Normal : ui::UiButtonState::Disabled,
                      controlId(button.control), 0, hits);
        y += buttonHeight + buttonGap;
    }
    if (!progress.notice.empty()) {
        canvas.label({126.0f, 306.0f, 388.0f, 20.0f}, progress.notice, theme.textNormal, 1.0f,
                     ui::UiAlign::Center, true);
    }
    if (!options.ui.tutorial.completed) {
        canvas.label({126.0f, 334.0f, 388.0f, 10.0f},
                     "New here? Open Tutorial to learn the basics.", theme.textNormal, 1.0f,
                     ui::UiAlign::Center);
    } else {
        canvas.label({126.0f, 334.0f, 388.0f, 10.0f}, "runtime UI: menu / HUD / profile / campaign",
                     theme.textDim, 1.0f, ui::UiAlign::Center);
    }
    appendRuntimeHits(result, hits);
}

void drawDeckSelectScreen(render2d::DrawList& list, const Layout& layout,
                          const PlaySceneSnapshot& snapshot, const PlaySceneOptions& options,
                          PlaySceneResult& result) {
    ui::UiCanvas canvas(list, layout.scale, layout.offsetX, layout.offsetY, kLayerHud);
    const ui::UiTheme& theme = canvas.theme();
    canvas.label({14.0f, 6.0f, 300.0f, 18.0f}, "Deck Select", theme.text, 1.75f);
    canvas.label({320.0f, 10.0f, 306.0f, 10.0f}, "pick a deck per player slot", theme.textDim, 1.0f,
                 ui::UiAlign::Right);

    std::vector<ui::UiHitTarget> hits;
    const std::vector<Rect> columns =
        ui::UiLayout::columns({14.0f, 28.0f, 612.0f, 254.0f}, 2, 12.0f);
    const PlayUiControl deckControls[2] = {PlayUiControl::DeckPlayer, PlayUiControl::DeckOpponent};
    const std::string* selected[2] = {&options.ui.playerDeckId, &options.ui.opponentDeckId};
    const char* headers[2] = {"Player 1 deck", "Player 2 deck"};
    const std::size_t page = clampDeckPage(options.ui.deckPage, snapshot.decks.size());
    const std::size_t pages = deckOptionPageCount(snapshot.decks.size());
    const std::size_t first = page * kDeckOptionsPerPage;
    for (std::size_t slot = 0; slot < 2 && slot < columns.size(); ++slot) {
        const Rect& column = columns[slot];
        canvas.surface(column, false, false);
        const std::string header =
            std::string(headers[slot]) + ": " + deckSelectionText(*selected[slot]);
        canvas.label(
            {column.x + 10.0f, column.y + 6.0f, std::max(1.0f, column.width - 20.0f), 10.0f},
            header, theme.text, 1.25f);
        if (snapshot.decks.empty()) {
            canvas.label(
                {column.x + 10.0f, column.y + 44.0f, std::max(1.0f, column.width - 20.0f), 10.0f},
                "(no decks)", theme.textDim, 1.0f, ui::UiAlign::Center);
            continue;
        }
        for (std::size_t row = 0; row < kDeckOptionsPerPage; ++row) {
            const std::size_t index = first + row;
            if (index >= snapshot.decks.size()) {
                break;
            }
            const PlaySceneDeck& deck = snapshot.decks[index];
            const bool locked = isDeckLocked(options.ui, deck.id);
            const bool isSelected = !deck.id.empty() && *selected[slot] == deck.id;
            const Rect rowRect{column.x + 10.0f, column.y + 28.0f + static_cast<float>(row) * 44.0f,
                               std::max(1.0f, column.width - 20.0f), 40.0f};
            const std::string label =
                deckSummaryLabel(deck.id, deck.cardCount, deck.sideboardCount) +
                (locked ? " [locked]" : "");
            if (locked) {
                canvas.button(rowRect, label, ui::UiButtonState::Disabled,
                              controlId(deckControls[slot]), static_cast<std::uint32_t>(index),
                              hits);
            } else {
                canvas.button(rowRect, label,
                              isSelected ? ui::UiButtonState::Selected : ui::UiButtonState::Normal,
                              controlId(deckControls[slot]), static_cast<std::uint32_t>(index),
                              hits);
            }
        }
    }

    const bool hasDecks = snapshotHasPlayableDeck(snapshot, options.ui);
    const bool hasPrev = page > 0;
    const bool hasNext = page + 1 < pages;
    canvas.button({14.0f, 296.0f, 90.0f, 26.0f}, "Back", ui::UiButtonState::Normal,
                  controlId(PlayUiControl::Back), 0, hits);
    canvas.button({526.0f, 296.0f, 100.0f, 26.0f}, "Start Match",
                  hasDecks ? ui::UiButtonState::Normal : ui::UiButtonState::Disabled,
                  controlId(PlayUiControl::StartMatch), 0, hits);
    canvas.button({244.0f, 296.0f, 64.0f, 26.0f}, "< Prev",
                  hasPrev ? ui::UiButtonState::Normal : ui::UiButtonState::Disabled,
                  controlId(PlayUiControl::DeckPrevPage), 0, hits);
    canvas.button({380.0f, 296.0f, 64.0f, 26.0f}, "Next >",
                  hasNext ? ui::UiButtonState::Normal : ui::UiButtonState::Disabled,
                  controlId(PlayUiControl::DeckNextPage), 0, hits);
    canvas.label({308.0f, 303.0f, 72.0f, 10.0f},
                 "page " + std::to_string(page + 1) + "/" + std::to_string(pages), theme.textDim,
                 1.0f, ui::UiAlign::Center);
    appendRuntimeHits(result, hits);
}

void drawCampaignScreen(render2d::DrawList& list, const Layout& layout,
                        const PlaySceneSnapshot& snapshot, const PlaySceneOptions& options,
                        PlaySceneResult& result) {
    ui::UiCanvas canvas(list, layout.scale, layout.offsetX, layout.offsetY, kLayerHud);
    const ui::UiTheme& theme = canvas.theme();
    const std::vector<PlayUiStage>& stages = options.ui.progress.stages;
    canvas.label({14.0f, 6.0f, 300.0f, 18.0f}, "Campaign", theme.text, 1.75f);
    canvas.label({320.0f, 10.0f, 306.0f, 10.0f}, "clear stages in order to unlock rewards",
                 theme.textDim, 1.0f, ui::UiAlign::Right);

    std::vector<ui::UiHitTarget> hits;
    if (stages.empty()) {
        canvas.label({14.0f, 120.0f, 612.0f, 14.0f}, "(no campaign stages)", theme.textDim, 1.25f,
                     ui::UiAlign::Center);
    }
    const std::size_t page = clampStagePage(options.ui.stagePage, stages.size());
    const std::size_t pages = campaignStagePageCount(stages.size());
    const std::size_t first = page * kCampaignStagesPerPage;
    for (std::size_t row = 0; row < kCampaignStagesPerPage; ++row) {
        const std::size_t index = first + row;
        if (index >= stages.size()) break;
        const PlayUiStage& stage = stages[index];
        bool deckAvailable = false;
        if (!stage.playerDeckId.empty()) {
            for (const auto& deck : snapshot.decks) {
                if (!deck.id.empty() && deck.id == stage.playerDeckId) {
                    deckAvailable = !isDeckLocked(options.ui, deck.id);
                    break;
                }
            }
        } else {
            deckAvailable = snapshotHasPlayableDeck(snapshot, options.ui);
        }
        const bool enabled = (stage.completed || stage.available) && deckAvailable;
        const char* status =
            stage.completed ? "completed" : (stage.available ? "available" : "locked");
        const Rect rowRect{14.0f, 28.0f + static_cast<float>(row) * 52.0f, 612.0f, 48.0f};
        canvas.surface(rowRect, stage.available, stage.completed);
        const std::string title = stage.name + " [" + status + "]";
        canvas.label(
            {rowRect.x + 10.0f, rowRect.y + 4.0f, std::max(1.0f, rowRect.width - 136.0f), 12.0f},
            title, enabled ? theme.text : theme.textDim, 1.25f);
        std::string detail = "vs " + stage.opponentDeckId;
        if (!stage.playerDeckId.empty()) detail += " | deck " + stage.playerDeckId;
        if (!stage.rewardsLabel.empty()) detail += " | " + stage.rewardsLabel;
        canvas.label(
            {rowRect.x + 10.0f, rowRect.y + 20.0f, std::max(1.0f, rowRect.width - 136.0f), 22.0f},
            detail, enabled ? theme.textNormal : theme.textDisabled, 1.0f, ui::UiAlign::Left, true);
        const char* action =
            !deckAvailable ? "No Deck"
                           : (stage.completed ? "Replay" : (stage.available ? "Play" : "Locked"));
        const ui::UiButtonState actionState =
            enabled ? ui::UiButtonState::Normal : ui::UiButtonState::Disabled;
        canvas.button({rowRect.x + rowRect.width - 118.0f, rowRect.y + 10.0f, 108.0f, 28.0f},
                      action, actionState, controlId(PlayUiControl::CampaignStage),
                      static_cast<std::uint32_t>(index), hits);
    }

    const bool hasPrev = page > 0;
    const bool hasNext = page + 1 < pages;
    canvas.button({14.0f, 296.0f, 90.0f, 26.0f}, "Back", ui::UiButtonState::Normal,
                  controlId(PlayUiControl::Back), 0, hits);
    if (pages > 1) {
        canvas.button({244.0f, 296.0f, 64.0f, 26.0f}, "< Prev",
                      hasPrev ? ui::UiButtonState::Normal : ui::UiButtonState::Disabled,
                      controlId(PlayUiControl::CampaignPrevPage), 0, hits);
        canvas.button({380.0f, 296.0f, 64.0f, 26.0f}, "Next >",
                      hasNext ? ui::UiButtonState::Normal : ui::UiButtonState::Disabled,
                      controlId(PlayUiControl::CampaignNextPage), 0, hits);
        canvas.label({308.0f, 303.0f, 72.0f, 10.0f},
                     "page " + std::to_string(page + 1) + "/" + std::to_string(pages),
                     theme.textDim, 1.0f, ui::UiAlign::Center);
    }
    if (!options.ui.progress.notice.empty()) {
        canvas.label({14.0f, 328.0f, 612.0f, 22.0f}, options.ui.progress.notice, theme.textNormal,
                     1.0f, ui::UiAlign::Center, true);
    }
    appendRuntimeHits(result, hits);
}

void drawCollectionScreen(render2d::DrawList& list, const Layout& layout,
                          const PlaySceneOptions& options, PlaySceneResult& result) {
    ui::UiCanvas canvas(list, layout.scale, layout.offsetX, layout.offsetY, kLayerHud);
    const ui::UiTheme& theme = canvas.theme();
    const PlayUiProgress& progress = options.ui.progress;
    canvas.label({14.0f, 6.0f, 300.0f, 18.0f}, "Collection", theme.text, 1.75f);
    const std::string countLine = std::to_string(progress.unlockedCards) + "/" +
                                  std::to_string(progress.totalCards) + " cards unlocked";
    canvas.label({320.0f, 10.0f, 306.0f, 10.0f}, countLine, theme.textDim, 1.0f,
                 ui::UiAlign::Right);

    std::vector<ui::UiHitTarget> hits;
    const auto& entries = progress.collection;
    if (entries.empty()) {
        canvas.label({14.0f, 120.0f, 612.0f, 14.0f}, "(no cards)", theme.textDim, 1.25f,
                     ui::UiAlign::Center);
    }
    const std::size_t page = clampCollectionPage(options.ui.collectionPage, entries.size());
    const std::size_t pages = collectionPageCount(entries.size());
    const std::size_t first = page * kCollectionCardsPerPage;
    for (std::size_t slot = 0; slot < kCollectionCardsPerPage; ++slot) {
        const std::size_t index = first + slot;
        if (index >= entries.size()) break;
        const std::size_t column = slot % 2;
        const std::size_t row = slot / 2;
        const Rect cell{14.0f + static_cast<float>(column) * 312.0f,
                        28.0f + static_cast<float>(row) * 62.0f, 300.0f, 58.0f};
        const PlayUiCollectionEntry& entry = entries[index];
        canvas.surface(cell, entry.unlocked, false);
        const std::string label =
            (entry.name.empty() ? entry.id : entry.name) + " (" + entry.id + ")";
        canvas.label({cell.x + 10.0f, cell.y + 8.0f, cell.width - 20.0f, 14.0f}, label,
                     entry.unlocked ? theme.text : theme.textDim, 1.25f);
        canvas.label({cell.x + 10.0f, cell.y + 30.0f, cell.width - 20.0f, 10.0f},
                     entry.unlocked ? "unlocked" : "locked",
                     entry.unlocked ? theme.textNormal : theme.textDisabled, 1.0f);
    }

    const bool hasPrev = page > 0;
    const bool hasNext = page + 1 < pages;
    canvas.button({14.0f, 296.0f, 90.0f, 26.0f}, "Back", ui::UiButtonState::Normal,
                  controlId(PlayUiControl::Back), 0, hits);
    if (pages > 1) {
        canvas.button({244.0f, 296.0f, 64.0f, 26.0f}, "< Prev",
                      hasPrev ? ui::UiButtonState::Normal : ui::UiButtonState::Disabled,
                      controlId(PlayUiControl::CollectionPrevPage), 0, hits);
        canvas.button({380.0f, 296.0f, 64.0f, 26.0f}, "Next >",
                      hasNext ? ui::UiButtonState::Normal : ui::UiButtonState::Disabled,
                      controlId(PlayUiControl::CollectionNextPage), 0, hits);
        canvas.label({308.0f, 303.0f, 72.0f, 10.0f},
                     "page " + std::to_string(page + 1) + "/" + std::to_string(pages),
                     theme.textDim, 1.0f, ui::UiAlign::Center);
    }
    appendRuntimeHits(result, hits);
}

void drawSettingsScreen(render2d::DrawList& list, const Layout& layout,
                        const PlaySceneOptions& options, PlaySceneResult& result) {
    ui::UiCanvas canvas(list, layout.scale, layout.offsetX, layout.offsetY, kLayerHud);
    const ui::UiTheme& theme = canvas.theme();
    canvas.label({14.0f, 6.0f, 300.0f, 18.0f}, "Settings", theme.text, 1.75f);
    canvas.surface({80.0f, 30.0f, 480.0f, 252.0f}, true, false);

    std::vector<ui::UiHitTarget> hits;
    const auto optionRow = [&](float y, const char* label, PlayUiControl control,
                               const char* const names[3], std::uint32_t selected) {
        canvas.label({96.0f, y + 4.0f, 128.0f, 12.0f}, label, theme.text, 1.25f);
        const std::vector<Rect> columns =
            ui::UiLayout::columns({232.0f, y, 312.0f, 24.0f}, 3, 6.0f);
        for (std::size_t index = 0; index < columns.size() && index < 3; ++index) {
            canvas.button(columns[index], names[index],
                          selected == index ? ui::UiButtonState::Selected
                                            : ui::UiButtonState::Normal,
                          controlId(control), static_cast<std::uint32_t>(index), hits);
        }
    };
    const char* tierNames[3] = {"Low", "Medium", "High"};
    optionRow(38.0f, "Quality", PlayUiControl::QualityOption, tierNames,
              static_cast<std::uint32_t>(options.ui.settings.qualityTier));

    canvas.label({96.0f, 72.0f, 128.0f, 12.0f}, "HUD hints", theme.text, 1.25f);
    const std::vector<Rect> hints = ui::UiLayout::columns({232.0f, 68.0f, 312.0f, 24.0f}, 2, 6.0f);
    const bool hintsOn = options.ui.settings.showHudHints;
    if (hints.size() == 2) {
        canvas.button(hints[0], "On",
                      hintsOn ? ui::UiButtonState::Selected : ui::UiButtonState::Normal,
                      controlId(PlayUiControl::HintsOption), 1, hits);
        canvas.button(hints[1], "Off",
                      hintsOn ? ui::UiButtonState::Normal : ui::UiButtonState::Selected,
                      controlId(PlayUiControl::HintsOption), 0, hits);
    }

    const duel::AiPolicy& ai = options.ui.settings.opponentAi;
    const char* difficultyNames[3] = {"Easy", "Normal", "Hard"};
    optionRow(100.0f, "AI difficulty", PlayUiControl::DifficultyOption, difficultyNames,
              static_cast<std::uint32_t>(ai.difficulty));
    const char* personalityNames[3] = {"Aggressive", "Balanced", "Defensive"};
    optionRow(132.0f, "AI personality", PlayUiControl::PersonalityOption, personalityNames,
              static_cast<std::uint32_t>(ai.personality));
    const char* archetypeNames[3] = {"Aggro", "Midrange", "Control"};
    optionRow(164.0f, "AI archetype", PlayUiControl::ArchetypeOption, archetypeNames,
              static_cast<std::uint32_t>(ai.archetype));

    canvas.label({96.0f, 200.0f, 448.0f, 64.0f},
                 "AI opponent: difficulty shapes lookahead, personality shapes effect weights, "
                 "archetype shapes the deck plan. Presentation-only settings save to the "
                 "standalone player profile; editor Play keeps them for the session.",
                 theme.textDim, 1.0f, ui::UiAlign::Left, true);
    canvas.button({14.0f, 296.0f, 90.0f, 26.0f}, "Back", ui::UiButtonState::Normal,
                  controlId(PlayUiControl::Back), 0, hits);
    appendRuntimeHits(result, hits);
}

void drawTutorialScreen(render2d::DrawList& list, const Layout& layout,
                        const PlaySceneSnapshot& snapshot, const PlaySceneOptions& options,
                        PlaySceneResult& result) {
    ui::UiCanvas canvas(list, layout.scale, layout.offsetX, layout.offsetY, kLayerHud);
    const ui::UiTheme& theme = canvas.theme();
    canvas.label({14.0f, 6.0f, 300.0f, 18.0f}, "Tutorial", theme.text, 1.75f);
    const std::string status =
        options.ui.tutorial.completed ? "onboarding complete" : "onboarding in progress";
    canvas.label({320.0f, 10.0f, 306.0f, 10.0f}, status, theme.textDim, 1.0f, ui::UiAlign::Right);

    const std::size_t page = std::min(options.ui.tutorial.page, kTutorialPageCount - 1);
    canvas.surface({14.0f, 28.0f, 612.0f, 254.0f}, true, false);
    canvas.label({34.0f, 42.0f, 572.0f, 16.0f}, tutorialPageTitle(page), theme.text, 1.5f);
    canvas.label({34.0f, 66.0f, 572.0f, 190.0f}, tutorialPageBody(page), theme.textNormal, 1.0f,
                 ui::UiAlign::Left, true);
    if (!options.ui.progress.notice.empty()) {
        canvas.label({34.0f, 258.0f, 572.0f, 18.0f}, options.ui.progress.notice, theme.textDim,
                     1.0f, ui::UiAlign::Left, true);
    }

    std::vector<ui::UiHitTarget> hits;
    const bool hasDecks = snapshotHasPlayableDeck(snapshot, options.ui);
    canvas.button({14.0f, 296.0f, 90.0f, 26.0f}, "Back", ui::UiButtonState::Normal,
                  controlId(PlayUiControl::Back), 0, hits);
    canvas.button({120.0f, 296.0f, 60.0f, 26.0f}, "< Prev",
                  page > 0 ? ui::UiButtonState::Normal : ui::UiButtonState::Disabled,
                  controlId(PlayUiControl::TutorialPrevPage), 0, hits);
    canvas.button({186.0f, 296.0f, 60.0f, 26.0f}, "Next >",
                  page + 1 < kTutorialPageCount ? ui::UiButtonState::Normal
                                                : ui::UiButtonState::Disabled,
                  controlId(PlayUiControl::TutorialNextPage), 0, hits);
    canvas.button({252.0f, 296.0f, 76.0f, 26.0f}, "Done", ui::UiButtonState::Normal,
                  controlId(PlayUiControl::FinishTutorial), 0, hits);
    canvas.button({470.0f, 296.0f, 156.0f, 26.0f}, "Start Practice",
                  hasDecks ? ui::UiButtonState::Normal : ui::UiButtonState::Disabled,
                  controlId(PlayUiControl::StartTutorialMatch), 0, hits);
    canvas.label({334.0f, 303.0f, 130.0f, 10.0f},
                 "page " + std::to_string(page + 1) + "/" + std::to_string(kTutorialPageCount),
                 theme.textDim, 1.0f, ui::UiAlign::Center);
    appendRuntimeHits(result, hits);
}

}  // namespace

PlaySceneSnapshot capturePlayScene(const core::Project& project, const duel::DuelState& duel) {
    PlaySceneSnapshot snapshot;
    snapshot.projectName = project.name;
    snapshot.projectVersion = project.version;
    snapshot.tick = duel.tickCount;
    snapshot.currentPlayer = duel.currentPlayer;
    snapshot.actingPlayer = duel::actingPlayerIndex(duel);
    snapshot.stackSize = duel.stack.size();

    const duel::MatchOutcome outcome = duel::matchOutcome(duel, project);
    const bool matchOver = outcome != duel::MatchOutcome::InProgress;
    snapshot.matchOver = matchOver;
    if (matchOver) {
        snapshot.outcome = outcomeLabel(project, duel);
    }

    const std::vector<PlayActionChoice> choices =
        matchOver ? std::vector<PlayActionChoice>{} : legalPlayChoices(project, duel);
    const int actingIndex = duel::actingPlayerIndex(duel);

    snapshot.players.reserve(duel.players.size());
    for (std::size_t playerIndex = 0; playerIndex < duel.players.size(); ++playerIndex) {
        const duel::DuelPlayer& player = duel.players[playerIndex];
        PlayScenePlayer captured;
        captured.id = player.id;
        captured.hp = player.hp;
        captured.maxHp = duel.maxHp;
        captured.mana = player.mana;
        captured.maxMana = player.maxMana;
        captured.deckSize = player.deck.size();
        captured.playedSize = player.played.size();
        captured.boardSize = player.board.size();
        captured.graveyardSize = player.graveyard.size();
        captured.exileSize = player.exile.size();
        captured.discardSize = player.discard.size();
        captured.sideboardSize = player.sideboard.size();
        captured.board.reserve(player.board.size());
        for (const auto& entity : player.board) {
            PlaySceneBoardEntity sceneEntity;
            sceneEntity.instanceId = entity.instanceId;
            sceneEntity.cardId = entity.cardId;
            sceneEntity.health = entity.health;
            const core::CardDefinition* card = findCard(project, entity.cardId);
            sceneEntity.maxHealth =
                card != nullptr && card->health > 0 ? card->health : entity.health;
            captured.board.push_back(std::move(sceneEntity));
        }
        const bool current = !matchOver && static_cast<std::int32_t>(playerIndex) == actingIndex;
        captured.hand.reserve(player.hand.size());
        for (const auto& instance : player.hand) {
            PlaySceneCard card;
            card.instanceId = instance.instanceId;
            card.cardId = instance.cardId;
            if (current) {
                for (const PlayActionChoice& choice : choices) {
                    if (choice.action.instanceId == instance.instanceId) {
                        card.playOptions.push_back(choice);
                    }
                }
                card.playable = !card.playOptions.empty();
            }
            captured.hand.push_back(std::move(card));
        }
        snapshot.players.push_back(std::move(captured));
    }
    snapshot.decks.reserve(project.decks.size());
    for (const core::Deck& deck : project.decks) {
        PlaySceneDeck captured;
        captured.id = deck.id;
        for (const auto& entry : deck.cards) {
            captured.cardCount += entry.quantity;
        }
        for (const auto& entry : deck.sideboard) {
            captured.sideboardCount += entry.quantity;
        }
        snapshot.decks.push_back(std::move(captured));
    }
    return snapshot;
}

PlaySceneResult buildPlayScene(const PlaySceneSnapshot& snapshot, const PlaySceneContent& content,
                               ImageTextureCache& textures, render2d::DrawList& list,
                               const PlaySceneOptions& options) {
    PlaySceneResult result;
    list.clear();
    if (options.virtualWidth == 0 || options.virtualHeight == 0) {
        result.diagnostics.emplace_back("invalid-scene-size: virtual dimensions must be positive");
        return result;
    }

    const float sceneWidth = static_cast<float>(options.virtualWidth);
    const float sceneHeight = static_cast<float>(options.virtualHeight);
    render2d::Camera2D camera;
    camera.position = render2d::Vec2{sceneWidth * 0.5f, sceneHeight * 0.5f};
    camera.viewport = render2d::Vec2{sceneWidth, sceneHeight};
    camera.zoom = 1.0f;
    camera.pixelPerfect = true;
    list.setCamera(camera);

    const Layout layout = makeLayout(options.virtualWidth, options.virtualHeight);
    const render2d::BitmapFont& font = render2d::embeddedPixelFont();

    // Full-scene background shared by runtime screens and the table scene.
    detail::addQuad(list, {0.0f, 0.0f, sceneWidth, sceneHeight}, kBackground, kLayerBackground);

    // Runtime UI screens are drawn through the toolkit; Playing renders the
    // match table/HUD below.
    if (options.ui.screen != PlayUiScreen::Playing) {
        switch (options.ui.screen) {
            case PlayUiScreen::MainMenu:
                drawMainMenuScreen(list, layout, snapshot, options, result);
                break;
            case PlayUiScreen::DeckSelect:
                drawDeckSelectScreen(list, layout, snapshot, options, result);
                break;
            case PlayUiScreen::Campaign:
                drawCampaignScreen(list, layout, snapshot, options, result);
                break;
            case PlayUiScreen::Collection:
                drawCollectionScreen(list, layout, options, result);
                break;
            case PlayUiScreen::Settings:
                drawSettingsScreen(list, layout, options, result);
                break;
            case PlayUiScreen::Tutorial:
                drawTutorialScreen(list, layout, snapshot, options, result);
                break;
            case PlayUiScreen::Playing:
                break;
        }
        result.sprites = 0;
        result.textDraws = 0;
        for (const render2d::DrawItem& item : list.items()) {
            if (std::holds_alternative<render2d::SpriteDraw>(item.draw)) {
                ++result.sprites;
            } else if (std::holds_alternative<render2d::TextDraw>(item.draw)) {
                ++result.textDraws;
            }
        }
        return result;
    }

    // Table surface.
    const Rect tableDesign{6.0f, 24.0f, kDesignWidth - 12.0f, kDesignHeight - 30.0f};
    detail::addQuad(list, layout.map(tableDesign), kTableBackground, kLayerBackground);
    detail::addRectOutline(list, layout.map(tableDesign), std::max(1.0f, layout.scale),
                           kTableBorder, kLayerBackground);

    // In-match HUD drawn through the runtime UI toolkit.
    ui::UiCanvas hudCanvas(list, layout.scale, layout.offsetX, layout.offsetY, kLayerHud);
    ui::UiCanvas panelCanvas(list, layout.scale, layout.offsetX, layout.offsetY, kLayerPanels);
    const ui::UiTheme& theme = hudCanvas.theme();
    std::vector<ui::UiHitTarget> runtimeHits;

    // Header: project name/version left; tick and Menu button right.
    const std::string title = snapshot.projectName + " " + snapshot.projectVersion;
    const std::string tickText = "tick " + std::to_string(snapshot.tick);
    hudCanvas.label({10.0f, 4.0f, 462.0f, 14.0f}, title, theme.text, 1.5f);
    hudCanvas.label({474.0f, 8.0f, 74.0f, 10.0f}, tickText, theme.textDim, 1.0f,
                    ui::UiAlign::Right);
    hudCanvas.button({556.0f, 3.0f, 74.0f, 16.0f}, "Menu", ui::UiButtonState::Normal,
                     controlId(PlayUiControl::Menu), 0, runtimeHits);

    // Player HUD panels.
    const std::size_t playerCount = snapshot.players.size();
    if (playerCount > 0) {
        const float sideMargin = 14.0f;
        const float gap = 12.0f;
        const float top = 32.0f;
        const float height = 62.0f;
        const float panelWidth =
            (kDesignWidth - sideMargin * 2.0f - gap * static_cast<float>(playerCount - 1)) /
            static_cast<float>(playerCount);
        if (panelWidth > 8.0f) {
            for (std::size_t index = 0; index < playerCount; ++index) {
                const PlayScenePlayer& player = snapshot.players[index];
                const float x = sideMargin + static_cast<float>(index) * (panelWidth + gap);
                const Rect panelDesign{x, top, panelWidth, height};
                const bool active = !snapshot.matchOver &&
                                    static_cast<std::int32_t>(index) == snapshot.currentPlayer;
                const bool priority = !snapshot.matchOver &&
                                      static_cast<std::int32_t>(index) == snapshot.actingPlayer;
                const bool current = active || priority;
                const std::string marker = active ? "TURN" : (priority ? "PRIORITY" : "");
                const float markerWidth =
                    marker.empty() ? 0.0f : designTextWidth(font, marker, 1.0f) + 6.0f;
                panelCanvas.panel(panelDesign, current ? theme.surfaceRaised : theme.surface,
                                  current ? theme.accentBorder : theme.surfaceBorder);

                const float nameWidth = std::max(1.0f, panelWidth - 16.0f - markerWidth);
                panelCanvas.label({x + 8.0f, top + 6.0f, nameWidth, 10.0f}, player.id, theme.text,
                                  1.0f);
                if (!marker.empty()) {
                    panelCanvas.label(
                        {x + 8.0f, top + 6.0f, std::max(1.0f, panelWidth - 16.0f), 10.0f}, marker,
                        active ? Color::rgba(120, 190, 250) : Color::rgba(242, 209, 115), 1.0f,
                        ui::UiAlign::Right);
                }

                const auto drawStatRow = [&](float rowY, const std::string& label, float fraction,
                                             Color fill) {
                    const float labelWidth = designTextWidth(font, label, 1.0f);
                    const float barWidth = panelWidth - 16.0f - labelWidth - 6.0f;
                    if (barWidth > 0.0f) {
                        panelCanvas.bar({x + 8.0f, rowY, barWidth, 8.0f}, fraction, fill);
                        panelCanvas.label({x + 8.0f + barWidth + 6.0f, rowY, labelWidth, 10.0f},
                                          label, theme.textNormal, 1.0f);
                    } else {
                        panelCanvas.label(
                            {x + 8.0f, rowY, std::max(1.0f, panelWidth - 16.0f), 10.0f}, label,
                            theme.textNormal, 1.0f);
                    }
                };

                const std::string hpLabel =
                    "HP " + std::to_string(player.hp) + "/" + std::to_string(player.maxHp);
                drawStatRow(top + 20.0f, hpLabel,
                            player.maxHp > 0
                                ? static_cast<float>(player.hp) / static_cast<float>(player.maxHp)
                                : 0.0f,
                            theme.hpFill);
                const std::string manalabel =
                    "Mana " + std::to_string(player.mana) + "/" + std::to_string(player.maxMana);
                drawStatRow(top + 34.0f, manalabel,
                            player.maxMana > 0 ? static_cast<float>(player.mana) /
                                                     static_cast<float>(player.maxMana)
                                               : 0.0f,
                            theme.manaFill);
                std::string counts = "hand " + std::to_string(player.hand.size()) + "  deck " +
                                     std::to_string(player.deckSize) + "  played " +
                                     std::to_string(player.playedSize);
                if (player.boardSize > 0 || player.graveyardSize > 0 || player.exileSize > 0 ||
                    player.discardSize > 0 || player.sideboardSize > 0) {
                    counts += "  board " + std::to_string(player.boardSize) + "  grave " +
                              std::to_string(player.graveyardSize) + "  exile " +
                              std::to_string(player.exileSize) + "  discard " +
                              std::to_string(player.discardSize) + "  sb " +
                              std::to_string(player.sideboardSize);
                }
                panelCanvas.label(
                    {x + 8.0f, top + 44.0f, std::max(1.0f, panelWidth - 16.0f), 18.0f}, counts,
                    theme.textDim, 1.0f, ui::UiAlign::Left, true);
            }
        }
    }

    // Turn/priority/outcome status line.
    const auto validPlayerIndex = [&snapshot](std::int32_t index) {
        return index >= 0 && static_cast<std::size_t>(index) < snapshot.players.size();
    };
    const bool hasCurrent = validPlayerIndex(snapshot.currentPlayer);
    const std::int32_t actingIndex =
        validPlayerIndex(snapshot.actingPlayer) ? snapshot.actingPlayer : snapshot.currentPlayer;
    const bool hasActing = validPlayerIndex(actingIndex);
    if (snapshot.matchOver) {
        const std::string outcome =
            snapshot.outcome.empty() ? std::string("finished") : snapshot.outcome;
        hudCanvas.label({10.0f, 100.0f, kDesignWidth - 20.0f, 10.0f}, "result: " + outcome,
                        Color::rgba(245, 206, 120), 1.0f, ui::UiAlign::Center);
    } else if (hasCurrent) {
        std::string status =
            "turn: " + snapshot.players[static_cast<std::size_t>(snapshot.currentPlayer)].id;
        if (snapshot.stackSize > 0 && hasActing) {
            status += " | priority: " + snapshot.players[static_cast<std::size_t>(actingIndex)].id +
                      " | stack " + std::to_string(snapshot.stackSize);
        }
        hudCanvas.label({10.0f, 100.0f, kDesignWidth - 20.0f, 10.0f}, status,
                        Color::rgba(150, 200, 250), 1.0f, ui::UiAlign::Center);
    }

    // Board entities as selectable cards, one row per player.
    const PlayPicker& picker = options.picker;
    const PlaySceneCard* pickerCard = nullptr;
    if (!snapshot.matchOver && picker.active() && hasActing) {
        for (const PlaySceneCard& card :
             snapshot.players[static_cast<std::size_t>(actingIndex)].hand) {
            if (card.instanceId == picker.cardInstanceId) {
                pickerCard = &card;
                break;
            }
        }
    }
    const bool pickerActive =
        pickerCard != nullptr && !pickerCard->playOptions.empty() && picker.active();
    std::vector<std::uint32_t> visibleEntityIds;
    for (const PlayScenePlayer& player : snapshot.players) {
        const std::size_t limit = std::min(player.board.size(), kVisibleBoardCardsPerPlayer);
        for (std::size_t index = 0; index < limit; ++index) {
            visibleEntityIds.push_back(player.board[index].instanceId);
        }
    }
    std::vector<std::uint32_t> targetableIds;
    if (pickerActive && picker.stage == PlayPickerStage::ChoosingTarget) {
        for (const PlayActionChoice& option : pickerCard->playOptions) {
            if (option.action.alternativeCost == picker.alternativeCost &&
                option.action.targetInstanceId != 0 &&
                std::find(visibleEntityIds.begin(), visibleEntityIds.end(),
                          option.action.targetInstanceId) != visibleEntityIds.end() &&
                std::find(targetableIds.begin(), targetableIds.end(),
                          option.action.targetInstanceId) == targetableIds.end()) {
                targetableIds.push_back(option.action.targetInstanceId);
            }
        }
    }

    const float boardSideMargin = 14.0f;
    const float boardGap = 12.0f;
    const float boardWidth = kDesignWidth - boardSideMargin * 2.0f;
    const float boardColumnWidth =
        playerCount > 1 ? (boardWidth - boardGap * static_cast<float>(playerCount - 1)) /
                              static_cast<float>(playerCount)
                        : boardWidth;
    const float boardTop = 108.0f;
    const float boardBottom = 194.0f;
    const float maxBoardCardHeight = 76.0f;
    const float boardCardRatio = 400.0f / 560.0f;
    const bool anyBoard =
        std::any_of(snapshot.players.begin(), snapshot.players.end(),
                    [](const PlayScenePlayer& player) { return !player.board.empty(); });
    if (anyBoard && boardColumnWidth > 8.0f) {
        for (std::size_t playerIndex = 0; playerIndex < playerCount; ++playerIndex) {
            const PlayScenePlayer& player = snapshot.players[playerIndex];
            const float columnX =
                boardSideMargin + static_cast<float>(playerIndex) * (boardColumnWidth + boardGap);
            if (player.board.empty()) {
                addCenteredText(list, font, layout, "(no entities)",
                                columnX + boardColumnWidth * 0.5f, boardTop + 34.0f, kTextDim, 1.0f,
                                kLayerPanels);
                continue;
            }
            const std::size_t visibleCount =
                std::min(player.board.size(), kVisibleBoardCardsPerPlayer);
            const bool overflow = player.board.size() > visibleCount;
            const float overflowWidth = overflow ? 20.0f : 0.0f;
            const float cardGap = 5.0f;
            const float rowWidth = boardColumnWidth - overflowWidth;
            float cardWidth = (rowWidth - cardGap * static_cast<float>(visibleCount - 1)) /
                              static_cast<float>(visibleCount);
            cardWidth = std::min(cardWidth, maxBoardCardHeight * boardCardRatio);
            const float cardHeight = cardWidth / boardCardRatio;
            if (cardHeight > 1.0f) {
                const float totalWidth =
                    visibleCount * cardWidth + static_cast<float>(visibleCount - 1) * cardGap;
                const float startX =
                    columnX + (boardColumnWidth - totalWidth - overflowWidth) * 0.5f;
                const float cardY = boardBottom - cardHeight;
                for (std::size_t index = 0; index < visibleCount; ++index) {
                    const PlaySceneBoardEntity& entity = player.board[index];
                    const Rect designRect{startX +
                                              static_cast<float>(index) * (cardWidth + cardGap),
                                          cardY, cardWidth, cardHeight};
                    const Rect actualRect = drawSceneCard(list, layout, entity.cardId, designRect,
                                                          false, content, textures, result, true);
                    ++result.cardsDrawn;
                    ++result.boardCardsDrawn;
                    drawEntityHealthBadge(list, layout, font, designRect, entity);
                    const bool targetable = std::find(targetableIds.begin(), targetableIds.end(),
                                                      entity.instanceId) != targetableIds.end();
                    if (targetable) {
                        detail::addRectOutline(list, actualRect,
                                               std::max(2.0f, 2.0f * layout.scale),
                                               Color::rgba(152, 236, 156, 255), kLayerOverlays);
                        result.hitTargets.push_back(PlaySceneHitTarget{
                            actualRect, PlaySceneHitKind::BoardEntity, entity.instanceId});
                    }
                }
                if (overflow) {
                    addText(list, layout, "+" + std::to_string(player.board.size() - visibleCount),
                            startX + totalWidth + 4.0f, cardY + cardHeight * 0.5f - 4.0f, kTextDim,
                            1.0f, kLayerHud);
                }
            }
        }
    }

    // Acting (priority) player's hand cards.
    if (!hasActing) {
        addCenteredText(list, font, layout, "(no active player)", kDesignWidth * 0.5f, 190.0f,
                        kTextDim, 1.0f, kLayerHud);
    } else {
        const PlayScenePlayer& active = snapshot.players[static_cast<std::size_t>(actingIndex)];
        if (active.hand.empty()) {
            addCenteredText(list, font, layout, "(no cards in hand)", kDesignWidth * 0.5f,
                            anyBoard ? 250.0f : 190.0f, kTextDim, 1.0f, kLayerHud);
        } else {
            const float areaLeft = 14.0f;
            const float areaWidth = kDesignWidth - 28.0f;
            const float areaTop = anyBoard ? 198.0f : 116.0f;
            const float areaHeight = anyBoard ? 106.0f : 190.0f;
            const float gap = 8.0f;
            const float count = static_cast<float>(active.hand.size());
            float cardWidth = std::min(136.0f, (areaWidth - gap * (count - 1.0f)) / count);
            float cardHeight = cardWidth * (560.0f / 400.0f);
            if (cardHeight > areaHeight) {
                cardHeight = areaHeight;
                cardWidth = cardHeight * (400.0f / 560.0f);
            }
            if (cardWidth > 1.0f) {
                const float totalWidth = count * cardWidth + gap * (count - 1.0f);
                const float startX = areaLeft + (areaWidth - totalWidth) * 0.5f;
                const float cardY = areaTop + areaHeight - cardHeight;
                for (std::size_t index = 0; index < active.hand.size(); ++index) {
                    const PlaySceneCard& sceneCard = active.hand[index];
                    const Rect designRect{startX + static_cast<float>(index) * (cardWidth + gap),
                                          cardY, cardWidth, cardHeight};
                    const Rect actualRect =
                        drawSceneCard(list, layout, sceneCard.cardId, designRect,
                                      sceneCard.playable, content, textures, result);
                    ++result.cardsDrawn;
                    if (!sceneCard.playable) {
                        detail::addQuad(list, actualRect, Color::rgba(0, 0, 0, 120),
                                        kLayerOverlays);
                    } else {
                        const bool selected =
                            pickerActive && picker.cardInstanceId == sceneCard.instanceId;
                        detail::addRectOutline(list, actualRect,
                                               std::max(1.0f, 2.0f * layout.scale),
                                               selected ? Color::rgba(250, 219, 140, 255)
                                                        : Color::rgba(150, 200, 255, 220),
                                               kLayerOverlays);
                        result.hitTargets.push_back(PlaySceneHitTarget{
                            actualRect, PlaySceneHitKind::Card, sceneCard.instanceId});
                    }
                }
            }
        }
    }

    // HUD action buttons: End Turn / Pass Priority during play, or New Match /
    // Main Menu once the match is over. Tutorial practice replaces the notice
    // box with the coach bar and an Exit control.
    const auto drawTutorialCoach = [&]() {
        hudCanvas.surface({232.0f, 304.0f, 322.0f, 34.0f}, true, true);
        const std::string coach =
            options.ui.progress.notice.empty()
                ? "Tutorial: " + std::string(tutorialCoachText(options.ui.tutorial.step))
                : options.ui.progress.notice;
        hudCanvas.label({238.0f, 308.0f, 310.0f, 26.0f}, coach, theme.textNormal, 1.0f,
                        ui::UiAlign::Left, true);
        hudCanvas.button({560.0f, 308.0f, 66.0f, 26.0f}, "Exit", ui::UiButtonState::Normal,
                         controlId(PlayUiControl::TutorialExit), 0, runtimeHits);
    };
    if (snapshot.matchOver) {
        hudCanvas.button({14.0f, 312.0f, 100.0f, 26.0f}, "New Match",
                         snapshotHasPlayableDeck(snapshot, options.ui)
                             ? ui::UiButtonState::Normal
                             : ui::UiButtonState::Disabled,
                         controlId(PlayUiControl::NewMatch), 0, runtimeHits);
        hudCanvas.button({122.0f, 312.0f, 100.0f, 26.0f}, "Main Menu", ui::UiButtonState::Normal,
                         controlId(PlayUiControl::MainMenu), 0, runtimeHits);
        if (options.ui.tutorial.active) {
            if (!pickerActive) drawTutorialCoach();
        } else if (!options.ui.progress.notice.empty()) {
            hudCanvas.surface({232.0f, 304.0f, 394.0f, 34.0f}, true, false);
            hudCanvas.label({238.0f, 308.0f, 382.0f, 26.0f}, options.ui.progress.notice,
                            theme.textNormal, 1.0f, ui::UiAlign::Left, true);
        }
    } else {
        const std::string buttonLabel = snapshot.stackSize > 0 ? "Pass Priority" : "End Turn";
        std::vector<ui::UiHitTarget> endTurnHits;
        hudCanvas.button({14.0f, 312.0f, 112.0f, 26.0f}, buttonLabel, ui::UiButtonState::Normal, 0,
                         0, endTurnHits);
        for (const ui::UiHitTarget& hit : endTurnHits) {
            result.hitTargets.push_back(PlaySceneHitTarget{hit.rect, PlaySceneHitKind::EndTurn, 0});
        }
        if (options.ui.tutorial.active) {
            if (!pickerActive) drawTutorialCoach();
        } else if (!options.ui.progress.notice.empty()) {
            hudCanvas.surface({232.0f, 304.0f, 394.0f, 34.0f}, true, false);
            hudCanvas.label({238.0f, 308.0f, 382.0f, 26.0f}, options.ui.progress.notice,
                            theme.textNormal, 1.0f, ui::UiAlign::Left, true);
        }
    }
    appendRuntimeHits(result, runtimeHits);
    if (options.ui.settings.showHudHints) {
        hudCanvas.label({14.0f, 344.0f, kDesignWidth - 28.0f, 10.0f},
                        "Click a card to play; multi-cost or multi-target cards open a picker",
                        theme.textDim, 1.0f, ui::UiAlign::Center);
    }

    // Picker overlays: mode selection and explicit target selection.
    if (pickerActive) {
        const std::string cardName = displayCardName(content.project, pickerCard->cardId);
        if (picker.stage == PlayPickerStage::ChoosingMode) {
            const std::vector<PlayModeChoice> modes =
                playModeChoices(pickerCard->playOptions, picker.cardInstanceId);
            if (!modes.empty()) {
                const float panelWidth = 300.0f;
                const float pad = 8.0f;
                const float buttonHeight = 24.0f;
                const float buttonGap = 4.0f;
                const float rowsHeight = static_cast<float>(modes.size()) * buttonHeight +
                                         static_cast<float>(modes.size() - 1) * buttonGap;
                const float panelHeight = pad + 14.0f + 4.0f + rowsHeight + 8.0f + 24.0f + pad;
                const float panelX = (kDesignWidth - panelWidth) * 0.5f;
                const float panelY = std::max(92.0f, (kDesignHeight - panelHeight) * 0.5f);
                const Rect panelDesign{panelX, panelY, panelWidth, panelHeight};
                detail::addQuad(list, layout.map(panelDesign), Color::rgba(16, 22, 30, 246),
                                kLayerPicker);
                detail::addRectOutline(list, layout.map(panelDesign), std::max(1.0f, layout.scale),
                                       Color::rgba(150, 200, 250), kLayerPicker);
                const std::string header = "Play " + cardName + " - choose cost";
                addText(list, layout,
                        detail::truncateText(font, header, 1.0f, panelWidth - pad * 2.0f),
                        panelX + pad, panelY + pad, kTextBright, 1.0f, kLayerPicker);
                // Modal background blocks click-through to cards underneath;
                // appended before the buttons so reverse hit testing prefers them.
                result.hitTargets.push_back(PlaySceneHitTarget{
                    layout.map(panelDesign), PlaySceneHitKind::PlayPickerBlock, 0});
                float y = panelY + pad + 14.0f + 4.0f;
                for (const PlayModeChoice& mode : modes) {
                    const Rect buttonDesign{panelX + pad, y, panelWidth - pad * 2.0f, buttonHeight};
                    drawPickerButton(list, layout, font, buttonDesign, mode.label, true);
                    result.hitTargets.push_back(
                        PlaySceneHitTarget{layout.map(buttonDesign), PlaySceneHitKind::PlayMode,
                                           picker.cardInstanceId, mode.alternativeCost});
                    y += buttonHeight + buttonGap;
                }
                y += 8.0f - buttonGap;
                const Rect cancelDesign{panelX + pad, y, panelWidth - pad * 2.0f, 24.0f};
                drawPickerButton(list, layout, font, cancelDesign, "Cancel", true);
                result.hitTargets.push_back(
                    PlaySceneHitTarget{layout.map(cancelDesign), PlaySceneHitKind::PlayCancel, 0});
            }
        } else if (picker.stage == PlayPickerStage::ChoosingTarget) {
            std::string modeText;
            for (const PlayActionChoice& option : pickerCard->playOptions) {
                if (option.action.alternativeCost == picker.alternativeCost) {
                    modeText = option.modeLabel;
                    break;
                }
            }
            const Rect promptDesign{132.0f, 312.0f, 416.0f, 26.0f};
            const Rect cancelDesign{554.0f, 312.0f, 72.0f, 26.0f};
            detail::addQuad(list, layout.map(promptDesign), Color::rgba(28, 40, 54, 242),
                            kLayerPicker);
            detail::addRectOutline(list, layout.map(promptDesign), std::max(1.0f, layout.scale),
                                   Color::rgba(95, 165, 235), kLayerPicker);
            const std::string prompt = "Choose target for " + cardName + " (" + modeText + ")";
            addText(list, layout,
                    detail::truncateText(font, prompt, 1.0f, promptDesign.width - 12.0f),
                    promptDesign.x + 6.0f, promptDesign.y + 9.0f, kTextBright, 1.0f, kLayerPicker);
            drawPickerButton(list, layout, font, cancelDesign, "Cancel", true);
            result.hitTargets.push_back(
                PlaySceneHitTarget{layout.map(cancelDesign), PlaySceneHitKind::PlayCancel, 0});

            const std::vector<PlayTargetChoice> hidden =
                hiddenPlayTargets(pickerCard->playOptions, visibleEntityIds, picker.cardInstanceId,
                                  picker.alternativeCost);
            if (!hidden.empty()) {
                const std::size_t pageSize = kHiddenTargetPageSize;
                const std::size_t pageCount = (hidden.size() + pageSize - 1) / pageSize;
                const std::size_t page =
                    std::min(picker.page, pageCount > 0 ? pageCount - 1 : std::size_t{0});
                const std::size_t first = page * pageSize;
                const std::size_t pageItems = std::min(hidden.size() - first, pageSize);
                const std::size_t columns = 3;
                const std::size_t rows = (pageItems + columns - 1) / columns;
                const bool paged = pageCount > 1;
                const float panelWidth = 320.0f;
                const float pad = 8.0f;
                const float gap = 6.0f;
                const float buttonHeight = 26.0f;
                const float buttonGap = 4.0f;
                const float rowsHeight =
                    static_cast<float>(rows) * buttonHeight +
                    (rows > 0 ? static_cast<float>(rows - 1) * buttonGap : 0.0f);
                const float navHeight = paged ? 24.0f + 4.0f : 0.0f;
                const float panelHeight = pad + 14.0f + 4.0f + rowsHeight + navHeight + pad;
                const float panelX = (kDesignWidth - panelWidth) * 0.5f;
                // Anchor in the hand band below the board row (cards end at
                // y=194) so visible selectable board entity cards remain
                // unobstructed; ends at or above the bottom prompt/buttons.
                const float panelY = 194.0f;
                const Rect panelDesign{panelX, panelY, panelWidth, panelHeight};
                detail::addQuad(list, layout.map(panelDesign), Color::rgba(16, 22, 30, 248),
                                kLayerPicker);
                detail::addRectOutline(list, layout.map(panelDesign), std::max(1.0f, layout.scale),
                                       Color::rgba(152, 236, 156), kLayerPicker);
                const std::string header =
                    "Hidden targets" +
                    (paged ? " (" + std::to_string(page + 1) + "/" + std::to_string(pageCount) + ")"
                           : std::string{});
                addText(list, layout,
                        detail::truncateText(font, header, 1.0f, panelWidth - pad * 2.0f),
                        panelX + pad, panelY + pad, kTextBright, 1.0f, kLayerPicker);
                result.hitTargets.push_back(PlaySceneHitTarget{
                    layout.map(panelDesign), PlaySceneHitKind::PlayPickerBlock, 0});
                const float buttonWidth =
                    (panelWidth - pad * 2.0f - gap * static_cast<float>(columns - 1)) /
                    static_cast<float>(columns);
                const float gridTop = panelY + pad + 14.0f + 4.0f;
                for (std::size_t index = 0; index < pageItems; ++index) {
                    const PlayTargetChoice& target = hidden[first + index];
                    const std::size_t column = index % columns;
                    const std::size_t row = index / columns;
                    const Rect buttonDesign{
                        panelX + pad + static_cast<float>(column) * (buttonWidth + gap),
                        gridTop + static_cast<float>(row) * (buttonHeight + buttonGap), buttonWidth,
                        buttonHeight};
                    drawPickerButton(list, layout, font, buttonDesign, target.label, true);
                    result.hitTargets.push_back(PlaySceneHitTarget{
                        layout.map(buttonDesign), PlaySceneHitKind::PlayTarget, target.instanceId});
                }
                if (paged) {
                    const float navY = gridTop + rowsHeight + 4.0f;
                    const Rect prevDesign{panelX + pad, navY, 64.0f, 24.0f};
                    const Rect nextDesign{panelX + panelWidth - pad - 64.0f, navY, 64.0f, 24.0f};
                    const bool hasPrev = page > 0;
                    const bool hasNext = page + 1 < pageCount;
                    drawPickerButton(list, layout, font, prevDesign, "< Prev", hasPrev);
                    drawPickerButton(list, layout, font, nextDesign, "Next >", hasNext);
                    if (hasPrev) {
                        result.hitTargets.push_back(
                            PlaySceneHitTarget{layout.map(prevDesign),
                                               PlaySceneHitKind::PlayTargetPage, 0, false, -1});
                    }
                    if (hasNext) {
                        result.hitTargets.push_back(PlaySceneHitTarget{
                            layout.map(nextDesign), PlaySceneHitKind::PlayTargetPage, 0, false, 1});
                    }
                    addCenteredText(
                        list, font, layout,
                        "page " + std::to_string(page + 1) + "/" + std::to_string(pageCount),
                        panelX + panelWidth * 0.5f, navY + 7.0f, kTextDim, 1.0f, kLayerPicker);
                }
            }
        }
    }

    // Report accurate item totals for diagnostics/tests and make the counters
    // independent of which card path (composed or fallback) was used.
    result.sprites = 0;
    result.textDraws = 0;
    for (const render2d::DrawItem& item : list.items()) {
        if (std::holds_alternative<render2d::SpriteDraw>(item.draw)) {
            ++result.sprites;
        } else if (std::holds_alternative<render2d::TextDraw>(item.draw)) {
            ++result.textDraws;
        }
    }
    return result;
}

const PlaySceneHitTarget* playSceneHitAt(const std::vector<PlaySceneHitTarget>& hits,
                                         render2d::Vec2 scenePoint) {
    for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
        if (it->rect.contains(scenePoint)) {
            return &*it;
        }
    }
    return nullptr;
}

PlayPickerStep routePlaySceneHit(const core::Project& project, const duel::DuelState& duel,
                                 PlayPicker& picker, const PlaySceneHitTarget& hit) {
    PlayPickerStep step;
    switch (hit.kind) {
        case PlaySceneHitKind::EndTurn:
            break;
        case PlaySceneHitKind::Card:
            return clickPlayCard(project, duel, picker, hit.instanceId);
        case PlaySceneHitKind::BoardEntity:
        case PlaySceneHitKind::PlayTarget:
            return choosePlayTarget(project, duel, picker, hit.instanceId);
        case PlaySceneHitKind::PlayMode:
            if (hit.instanceId != picker.cardInstanceId) {
                break;
            }
            return choosePlayMode(project, duel, picker, hit.alternativeCost);
        case PlaySceneHitKind::PlayTargetPage:
            step.handled = scrollPlayTargets(project, duel, picker, hit.pageDelta);
            return step;
        case PlaySceneHitKind::PlayPickerBlock:
            step.handled = true;
            return step;
        case PlaySceneHitKind::PlayCancel:
            picker.cancel();
            step.handled = true;
            return step;
        case PlaySceneHitKind::RuntimeUi:
            break;
    }
    return step;
}

}  // namespace voyabon::play
