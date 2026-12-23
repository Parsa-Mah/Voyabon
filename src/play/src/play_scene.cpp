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

void drawBar(render2d::DrawList& list, const Layout& layout, const Rect& designRect, float fraction,
             Color fill, Color background, Color border) {
    const Rect rect = layout.map(designRect);
    detail::addQuad(list, rect, background, kLayerPanels);
    const float clamped = std::isfinite(fraction) ? std::clamp(fraction, 0.0f, 1.0f) : 0.0f;
    if (clamped > 0.0f) {
        Rect filled = rect;
        filled.width = rect.width * clamped;
        detail::addQuad(list, filled, fill, kLayerPanels);
    }
    detail::addRectOutline(list, rect, std::max(1.0f, layout.scale), border, kLayerPanels);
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
                      const core::CardDefinition* card, const PlaySceneCard& sceneCard,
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
        result.diagnostics.push_back("missing-card: '" + sceneCard.cardId + "'");
        const std::string label = detail::truncateText(font, sceneCard.cardId, 1.0f,
                                                       std::max(1.0f, designRect.width - 12.0f));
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

std::string outcomeLabel(const core::Project& project, const duel::DuelState& duel) {
    if (duel.winner >= 0) {
        if (static_cast<std::size_t>(duel.winner) < duel.players.size()) {
            return duel.players[static_cast<std::size_t>(duel.winner)].id + " wins";
        }
        return "eliminated";
    }
    if (duel.tickCount >= project.matchConfig.maxTicks) {
        return "max_ticks";
    }
    return "stalemate";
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

    bool matchOver = false;
    if (duel.winner >= 0 || duel.tickCount >= project.matchConfig.maxTicks) {
        matchOver = true;
    } else {
        bool allEmpty = true;
        for (const auto& player : duel.players) {
            if (!player.hand.empty() || !player.deck.empty()) {
                allEmpty = false;
                break;
            }
        }
        matchOver = allEmpty && duel.stack.empty();
    }
    snapshot.matchOver = matchOver;
    if (matchOver) {
        snapshot.outcome = outcomeLabel(project, duel);
    }

    std::vector<std::uint32_t> playableIds;
    if (!matchOver) {
        for (const auto& action : duel::getLegalActions(duel, project)) {
            if (action.type == duel::DuelActionType::PlayCard) {
                playableIds.push_back(action.instanceId);
            }
        }
    }
    const auto isPlayable = [&playableIds](std::uint32_t instanceId) {
        return std::find(playableIds.begin(), playableIds.end(), instanceId) != playableIds.end();
    };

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
        const bool current =
            !matchOver && static_cast<std::int32_t>(playerIndex) == duel::actingPlayerIndex(duel);
        captured.hand.reserve(player.hand.size());
        for (const auto& instance : player.hand) {
            PlaySceneCard card;
            card.instanceId = instance.instanceId;
            card.cardId = instance.cardId;
            card.playable = current && isPlayable(instance.instanceId);
            captured.hand.push_back(std::move(card));
        }
        snapshot.players.push_back(std::move(captured));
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

    // Background and table surface.
    detail::addQuad(list, {0.0f, 0.0f, sceneWidth, sceneHeight}, kBackground, kLayerBackground);
    const Rect tableDesign{6.0f, 24.0f, kDesignWidth - 12.0f, kDesignHeight - 30.0f};
    detail::addQuad(list, layout.map(tableDesign), kTableBackground, kLayerBackground);
    detail::addRectOutline(list, layout.map(tableDesign), std::max(1.0f, layout.scale),
                           kTableBorder, kLayerBackground);

    // Header: project name/version left, tick right.
    const std::string title = snapshot.projectName + " " + snapshot.projectVersion;
    const std::string tickText = "tick " + std::to_string(snapshot.tick);
    const float tickWidth = designTextWidth(font, tickText, 1.0f);
    const std::string fittedTitle = detail::truncateText(
        font, title, 1.5f, std::max(1.0f, kDesignWidth - 20.0f - tickWidth - 16.0f));
    addText(list, layout, fittedTitle, 10.0f, 5.0f, kTextBright, 1.5f, kLayerHud);
    addText(list, layout, tickText, kDesignWidth - 10.0f - tickWidth, 8.0f, kTextDim, 1.0f,
            kLayerHud);

    // Player panels.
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
                detail::addQuad(list, layout.map(panelDesign),
                                current ? Color::rgba(31, 43, 58) : Color::rgba(24, 30, 39),
                                kLayerPanels);
                detail::addRectOutline(
                    list, layout.map(panelDesign), std::max(1.0f, layout.scale),
                    current ? Color::rgba(95, 165, 235) : Color::rgba(52, 62, 76), kLayerPanels);

                const float nameWidth = panelWidth - 16.0f - markerWidth;
                const std::string name =
                    detail::truncateText(font, player.id, 1.0f, std::max(1.0f, nameWidth));
                addText(list, layout, name, x + 8.0f, top + 6.0f, kTextBright, 1.0f, kLayerPanels);
                if (!marker.empty()) {
                    addText(list, layout, marker,
                            x + panelWidth - 8.0f - designTextWidth(font, marker, 1.0f), top + 6.0f,
                            active ? Color::rgba(120, 190, 250) : Color::rgba(242, 209, 115), 1.0f,
                            kLayerPanels);
                }

                const auto drawStatRow = [&](float rowY, const std::string& label, float fraction,
                                             Color fill) {
                    const float labelWidth = designTextWidth(font, label, 1.0f);
                    const float barWidth = panelWidth - 16.0f - labelWidth - 6.0f;
                    if (barWidth > 0.0f) {
                        drawBar(list, layout, {x + 8.0f, rowY, barWidth, 8.0f}, fraction, fill,
                                Color::rgba(38, 44, 54), Color::rgba(90, 100, 116));
                        addText(list, layout, label, x + 8.0f + barWidth + 6.0f, rowY, kTextNormal,
                                1.0f, kLayerPanels);
                    } else {
                        const std::string fitted = detail::truncateText(
                            font, label, 1.0f, std::max(1.0f, panelWidth - 16.0f));
                        addText(list, layout, fitted, x + 8.0f, rowY, kTextNormal, 1.0f,
                                kLayerPanels);
                    }
                };

                const std::string hpLabel =
                    "HP " + std::to_string(player.hp) + "/" + std::to_string(player.maxHp);
                drawStatRow(top + 20.0f, hpLabel,
                            player.maxHp > 0
                                ? static_cast<float>(player.hp) / static_cast<float>(player.maxHp)
                                : 0.0f,
                            Color::rgba(196, 70, 76));
                const std::string manalabel =
                    "Mana " + std::to_string(player.mana) + "/" + std::to_string(player.maxMana);
                drawStatRow(top + 34.0f, manalabel,
                            player.maxMana > 0 ? static_cast<float>(player.mana) /
                                                     static_cast<float>(player.maxMana)
                                               : 0.0f,
                            Color::rgba(64, 125, 210));
                std::string counts = "hand " + std::to_string(player.hand.size()) +
                                     "  deck " + std::to_string(player.deckSize) +
                                     "  played " + std::to_string(player.playedSize);
                if (player.boardSize > 0 || player.graveyardSize > 0 || player.exileSize > 0 ||
                    player.discardSize > 0 || player.sideboardSize > 0) {
                    counts += "  board " + std::to_string(player.boardSize) +
                              "  grave " + std::to_string(player.graveyardSize) +
                              "  exile " + std::to_string(player.exileSize) +
                              "  discard " + std::to_string(player.discardSize) +
                              "  sb " + std::to_string(player.sideboardSize);
                }
                const std::string fittedCounts =
                    detail::truncateText(font, counts, 1.0f, std::max(1.0f, panelWidth - 16.0f));
                addText(list, layout, fittedCounts, x + 8.0f, top + 48.0f, kTextDim, 1.0f,
                        kLayerPanels);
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
        addCenteredText(list, font, layout, "result: " + outcome, kDesignWidth * 0.5f, 100.0f,
                        Color::rgba(245, 206, 120), 1.0f, kLayerHud);
    } else if (hasCurrent) {
        std::string status =
            "turn: " + snapshot.players[static_cast<std::size_t>(snapshot.currentPlayer)].id;
        if (snapshot.stackSize > 0 && hasActing) {
            status += " | priority: " +
                      snapshot.players[static_cast<std::size_t>(actingIndex)].id +
                      " | stack " + std::to_string(snapshot.stackSize);
        }
        status = detail::truncateText(font, status, 1.0f, kDesignWidth - 20.0f);
        addCenteredText(list, font, layout, status, kDesignWidth * 0.5f, 100.0f,
                        Color::rgba(150, 200, 250), 1.0f, kLayerHud);
    }

    // Acting (priority) player's hand cards.
    if (!hasActing) {
        addCenteredText(list, font, layout, "(no active player)", kDesignWidth * 0.5f, 190.0f,
                        kTextDim, 1.0f, kLayerHud);
    } else {
        const PlayScenePlayer& active =
            snapshot.players[static_cast<std::size_t>(actingIndex)];
        if (active.hand.empty()) {
            addCenteredText(list, font, layout, "(no cards in hand)", kDesignWidth * 0.5f, 190.0f,
                            kTextDim, 1.0f, kLayerHud);
        } else {
            const float areaLeft = 14.0f;
            const float areaWidth = kDesignWidth - 28.0f;
            const float areaTop = 116.0f;
            const float areaHeight = 190.0f;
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
                    const Rect actualRect = layout.map(designRect);
                    const core::CardDefinition* card =
                        content.project != nullptr ? findCard(*content.project, sceneCard.cardId)
                                                   : nullptr;
                    bool composed = false;
                    if (card != nullptr && content.templates != nullptr &&
                        !card->visual.templateId.empty()) {
                        const api::CardTemplate* cardTemplate =
                            findTemplate(*content.templates, card->visual.templateId);
                        if (cardTemplate != nullptr) {
                            const auto resolver = [&content](const std::string& assetId) {
                                if (!content.resolveAsset || assetId.empty()) {
                                    return std::string{};
                                }
                                return content.resolveAsset(assetId);
                            };
                            const gui::CardRenderPlan plan =
                                gui::composeCard(*cardTemplate, *card, resolver);
                            for (const auto& diagnostic : plan.diagnostics) {
                                result.diagnostics.push_back("card '" + sceneCard.cardId +
                                                             "': " + diagnostic);
                            }
                            const CardPlanDrawResult drawn =
                                appendCardPlan(list, plan, actualRect, textures, kLayerCards);
                            result.sprites += drawn.sprites;
                            result.textDraws += drawn.textDraws;
                            for (const auto& diagnostic : drawn.diagnostics) {
                                result.diagnostics.push_back("card '" + sceneCard.cardId +
                                                             "': " + diagnostic);
                            }
                            composed = true;
                        } else {
                            result.diagnostics.push_back("missing-template: card '" +
                                                         sceneCard.cardId + "' template '" +
                                                         card->visual.templateId + "'");
                        }
                    }
                    if (!composed) {
                        drawFallbackCard(list, layout, card, sceneCard, designRect,
                                         sceneCard.playable, result);
                    }
                    ++result.cardsDrawn;
                    if (!sceneCard.playable) {
                        detail::addQuad(list, actualRect, Color::rgba(0, 0, 0, 120),
                                        kLayerOverlays);
                    } else {
                        detail::addRectOutline(list, actualRect,
                                               std::max(1.0f, 2.0f * layout.scale),
                                               Color::rgba(150, 200, 255, 220), kLayerOverlays);
                        result.hitTargets.push_back(PlaySceneHitTarget{
                            actualRect, PlaySceneHitKind::Card, sceneCard.instanceId});
                    }
                }
            }
        }
    }

    // End Turn / Pass Priority button.
    const bool endTurnEnabled = !snapshot.matchOver;
    const Rect endTurnDesign{14.0f, 312.0f, 112.0f, 26.0f};
    const Rect endTurnRect = layout.map(endTurnDesign);
    detail::addQuad(list, endTurnRect,
                    endTurnEnabled ? Color::rgba(52, 86, 128) : Color::rgba(38, 42, 50), kLayerHud);
    detail::addRectOutline(list, endTurnRect, std::max(1.0f, layout.scale),
                           Color::rgba(100, 112, 130), kLayerHud);
    const std::string buttonLabel =
        snapshot.stackSize > 0 ? "Pass Priority" : "End Turn";
    addCenteredText(list, font, layout, buttonLabel,
                    endTurnDesign.x + endTurnDesign.width * 0.5f, endTurnDesign.y + 9.0f,
                    endTurnEnabled ? kTextBright : Color::rgba(120, 128, 140), 1.0f, kLayerHud);
    if (endTurnEnabled) {
        result.hitTargets.push_back(PlaySceneHitTarget{endTurnRect, PlaySceneHitKind::EndTurn, 0});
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

}  // namespace voyabon::play
