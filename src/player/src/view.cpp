// voyabon-player - minimal windowed play view (SDL3 renderer + stb easy font).
//
// Deliberately lightweight: no ImGui, no editor model, no service or vault
// dependencies. It presents the rules-API duel state and routes clicks through
// applyPlayerAction(), which calls duel::applyAction().
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include "stb_easy_font.h"
#include "voyabon/duel_state.hpp"
#include "voyabon/platform.hpp"
#include "voyabon/player.hpp"

namespace voyabon::player {
namespace {

struct Color {
    std::uint8_t r = 255;
    std::uint8_t g = 255;
    std::uint8_t b = 255;
    std::uint8_t a = 255;
};

void setColor(SDL_Renderer* renderer, Color color) {
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
}

void fillRect(SDL_Renderer* renderer, float x, float y, float w, float h, Color color) {
    setColor(renderer, color);
    SDL_FRect rect{x, y, w, h};
    SDL_RenderFillRect(renderer, &rect);
}

void strokeRect(SDL_Renderer* renderer, float x, float y, float w, float h, Color color) {
    setColor(renderer, color);
    SDL_FRect rect{x, y, w, h};
    SDL_RenderRect(renderer, &rect);
}

// Draw ASCII text using stb_easy_font quads (scaled for a readable player UI).
float drawText(SDL_Renderer* renderer, float x, float y, const std::string& text, Color color,
               float scale = 2.0f) {
    if (text.empty()) return 0.0f;
    std::vector<char> source(text.begin(), text.end());
    source.push_back('\0');
    const int bufferSize = std::max<int>(1024, static_cast<int>(text.size()) * 320 + 256);
    std::vector<char> buffer(static_cast<std::size_t>(bufferSize), 0);
    unsigned char fontColor[4] = {color.r, color.g, color.b, color.a};
    const int quads =
        stb_easy_font_print(0.0f, 0.0f, source.data(), fontColor, buffer.data(), bufferSize);
    setColor(renderer, color);
    for (int i = 0; i < quads; ++i) {
        const char* vertexBase = buffer.data() + static_cast<std::size_t>(i) * 64;
        float minX = 0.0f;
        float minY = 0.0f;
        float maxX = 0.0f;
        float maxY = 0.0f;
        for (int v = 0; v < 4; ++v) {
            float vx = 0.0f;
            float vy = 0.0f;
            std::memcpy(&vx, vertexBase + v * 16, sizeof(float));
            std::memcpy(&vy, vertexBase + v * 16 + 4, sizeof(float));
            if (v == 0 || vx < minX) minX = vx;
            if (v == 0 || vy < minY) minY = vy;
            if (v == 0 || vx > maxX) maxX = vx;
            if (v == 0 || vy > maxY) maxY = vy;
        }
        SDL_FRect rect{x + minX * scale, y + minY * scale, (maxX - minX) * scale,
                       (maxY - minY) * scale};
        SDL_RenderFillRect(renderer, &rect);
    }
    const int width = stb_easy_font_width(source.data());
    return static_cast<float>(width) * scale;
}

struct HitTarget {
    SDL_FRect rect;
    enum class Kind { Card, EndTurn, Restart, Quit } kind = Kind::EndTurn;
    std::uint32_t instanceId = 0;
};

bool contains(const SDL_FRect& rect, float x, float y) {
    return x >= rect.x && x <= rect.x + rect.w && y >= rect.y && y <= rect.y + rect.h;
}

std::string outcomeText(const PlayerState& state) {
    if (!state.matchOver) return "in progress - click a card to play, or End Turn";
    if (state.duel.winner >= 0 && static_cast<std::size_t>(state.duel.winner) < state.duel.players.size()) {
        return "result: " + state.duel.players[static_cast<std::size_t>(state.duel.winner)].id + " wins";
    }
    if (state.duel.tickCount >= state.project.matchConfig.maxTicks) return "result: max_ticks";
    return "result: stalemate";
}

void drawBar(SDL_Renderer* renderer, float x, float y, float width, float fraction, Color fill,
             const std::string& label) {
    fillRect(renderer, x, y, width, 18.0f, Color{38, 44, 54, 255});
    const float clamped = std::max(0.0f, std::min(1.0f, fraction));
    fillRect(renderer, x, y, width * clamped, 18.0f, fill);
    strokeRect(renderer, x, y, width, 18.0f, Color{90, 100, 116, 255});
    drawText(renderer, x + 8.0f, y - 22.0f, label, Color{225, 232, 240, 255}, 1.5f);
}

const core::CardDefinition* findCard(const core::Project& project, const std::string& id) {
    for (const auto& card : project.cards) {
        if (card.id == id) return &card;
    }
    return nullptr;
}

}  // namespace

int runWindowed(const LoadedProject& loaded) {
    if (!loaded.valid || !loaded.project.has_value() || !loaded.config.has_value()) {
        nlohmann::json output = nlohmann::json::object();
        output["valid"] = false;
        output["errors"] = nlohmann::json::array();
        for (const auto& error : loaded.errors) output["errors"].push_back(error.toJSON());
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    PlayerState state;
    const std::uint64_t fixedSeed = fixedMatchSeed(*loaded.project);
    if (!beginMatch(state, *loaded.project, *loaded.config, fixedSeed)) {
        std::cerr << "error: " << state.error << "\n";
        return 1;
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << "error: SDL_Init: " << SDL_GetError() << "\n";
        return 1;
    }
    const std::string title = "Voyabon Player - " + loaded.project->name;
    SDL_Window* window =
        SDL_CreateWindow(title.c_str(), 1180, 760, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (window == nullptr) {
        std::cerr << "error: SDL_CreateWindow: " << SDL_GetError() << "\n";
        SDL_Quit();
        return 1;
    }
    SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
    if (renderer == nullptr) {
        std::cerr << "error: SDL_CreateRenderer: " << SDL_GetError() << "\n";
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    std::vector<HitTarget> hits;
    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                running = false;
            } else if (event.type == SDL_EVENT_KEY_DOWN) {
                if (event.key.key == SDLK_ESCAPE) running = false;
                if (event.key.key == SDLK_R) {
                    beginMatch(state, *loaded.project, *loaded.config, fixedSeed);
                }
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                       event.button.button == SDL_BUTTON_LEFT) {
                const float mx = event.button.x;
                const float my = event.button.y;
                for (const auto& hit : hits) {
                    if (!contains(hit.rect, mx, my)) continue;
                    if (hit.kind == HitTarget::Kind::Quit) {
                        running = false;
                    } else if (hit.kind == HitTarget::Kind::Restart) {
                        beginMatch(state, *loaded.project, *loaded.config, fixedSeed);
                    } else if (hit.kind == HitTarget::Kind::EndTurn) {
                        applyPlayerAction(state, duel::DuelAction{duel::DuelActionType::EndTurn,
                                                                  {}, 0});
                    } else if (hit.kind == HitTarget::Kind::Card) {
                        const auto actions = legalActions(state);
                        for (const auto& action : actions) {
                            if (action.type == duel::DuelActionType::PlayCard &&
                                action.instanceId == hit.instanceId) {
                                applyPlayerAction(state, action);
                                break;
                            }
                        }
                    }
                    break;
                }
            }
        }

        int outputWidth = 1180;
        int outputHeight = 760;
        SDL_GetRenderOutputSize(renderer, &outputWidth, &outputHeight);
        const float width = static_cast<float>(std::max(outputWidth, 640));
        const float height = static_cast<float>(std::max(outputHeight, 480));
        hits.clear();

        setColor(renderer, Color{18, 22, 29, 255});
        SDL_RenderClear(renderer);
        drawText(renderer, 24.0f, 18.0f,
                 state.project.name + " " + state.project.version + "  |  tick " +
                     std::to_string(state.duel.tickCount),
                 Color{235, 240, 247, 255}, 2.2f);
        drawText(renderer, 24.0f, 52.0f, outcomeText(state), Color{165, 190, 220, 255}, 1.8f);

        const auto& config = *loaded.config;
        const float panelWidth = (width - 72.0f) * 0.5f;
        for (std::size_t i = 0; i < state.duel.players.size() && i < 2; ++i) {
            const auto& player = state.duel.players[i];
            const float px = 24.0f + static_cast<float>(i) * (panelWidth + 24.0f);
            const float py = 92.0f;
            const bool current =
                !state.matchOver && static_cast<std::int32_t>(i) == state.duel.currentPlayer;
            fillRect(renderer, px, py, panelWidth, 190.0f,
                     current ? Color{31, 43, 58, 255} : Color{24, 30, 39, 255});
            strokeRect(renderer, px, py, panelWidth, 190.0f,
                       current ? Color{95, 165, 235, 255} : Color{52, 62, 76, 255});
            drawText(renderer, px + 14.0f, py + 12.0f,
                     player.id + (current ? "  <- turn" : ""),
                     Color{235, 240, 247, 255}, 2.0f);
            const float hpFraction =
                config.hp == 0 ? 0.0f
                               : static_cast<float>(player.hp) / static_cast<float>(config.hp);
            drawBar(renderer, px + 14.0f, py + 70.0f, panelWidth - 28.0f, hpFraction,
                    Color{196, 70, 76, 255},
                    "HP " + std::to_string(player.hp) + " / " + std::to_string(config.hp));
            const float manaFraction =
                player.maxMana == 0 ? 0.0f
                                    : static_cast<float>(player.mana) /
                                          static_cast<float>(player.maxMana);
            drawBar(renderer, px + 14.0f, py + 128.0f, panelWidth - 28.0f, manaFraction,
                    Color{64, 125, 210, 255},
                    "Mana " + std::to_string(player.mana) + " / " +
                        std::to_string(player.maxMana));
            drawText(renderer, px + 14.0f, py + 152.0f,
                     "hand " + std::to_string(player.hand.size()) + "   deck " +
                         std::to_string(player.deck.size()) + "   played " +
                         std::to_string(player.played.size()),
                     Color{160, 174, 194, 255}, 1.5f);
        }

        // Current player's hand cards (clickable legal actions only).
        const float handY = 312.0f;
        drawText(renderer, 24.0f, handY - 30.0f, "Hand", Color{190, 204, 222, 255}, 1.8f);
        const auto actions = legalActions(state);
        if (!state.matchOver && state.duel.currentPlayer >= 0 &&
            static_cast<std::size_t>(state.duel.currentPlayer) < state.duel.players.size()) {
            const auto& player = state.duel.players[static_cast<std::size_t>(state.duel.currentPlayer)];
            const float cardWidth = 150.0f;
            const float cardHeight = 190.0f;
            const float gap = 12.0f;
            for (std::size_t i = 0; i < player.hand.size(); ++i) {
                const auto& instance = player.hand[i];
                const float cx = 24.0f + static_cast<float>(i) * (cardWidth + gap);
                if (cx + cardWidth > width - 24.0f) break;
                bool playable = false;
                for (const auto& action : actions) {
                    if (action.type == duel::DuelActionType::PlayCard &&
                        action.instanceId == instance.instanceId) {
                        playable = true;
                        break;
                    }
                }
                fillRect(renderer, cx, handY, cardWidth, cardHeight,
                         playable ? Color{45, 68, 96, 255} : Color{32, 38, 48, 255});
                strokeRect(renderer, cx, handY, cardWidth, cardHeight,
                           playable ? Color{120, 190, 250, 255} : Color{64, 74, 88, 255});
                const auto* card = findCard(*loaded.project, instance.cardId);
                if (card != nullptr) {
                    drawText(renderer, cx + 10.0f, handY + 12.0f, card->name,
                             playable ? Color{240, 246, 255, 255} : Color{150, 160, 174, 255},
                             1.6f);
                    drawText(renderer, cx + 10.0f, handY + 40.0f,
                             "cost " + std::to_string(card->cost),
                             Color{170, 195, 225, 255}, 1.4f);
                    for (std::size_t e = 0; e < card->effects.size() && e < 5; ++e) {
                        const auto& effect = card->effects[e];
                        std::string line = effect.type;
                        const auto amountIt = effect.payload.find("amount");
                        if (amountIt != effect.payload.end() && amountIt->is_number_integer()) {
                            line += " " + std::to_string(amountIt->get<std::int64_t>());
                        }
                        drawText(renderer, cx + 10.0f, handY + 70.0f + static_cast<float>(e) * 22.0f,
                                 line, Color{185, 198, 214, 255}, 1.4f);
                    }
                } else {
                    drawText(renderer, cx + 10.0f, handY + 12.0f, instance.cardId,
                             Color{190, 190, 190, 255}, 1.4f);
                }
                if (playable) {
                    hits.push_back(HitTarget{SDL_FRect{cx, handY, cardWidth, cardHeight},
                                             HitTarget::Kind::Card, instance.instanceId});
                }
            }
        }

        // Footer buttons.
        const float buttonY = height - 74.0f;
        const bool canPlay = !state.matchOver;
        auto drawButton = [&](float x, float w, const std::string& label, HitTarget::Kind kind,
                              Color color, bool enabled) {
            fillRect(renderer, x, buttonY, w, 42.0f, enabled ? color : Color{38, 42, 50, 255});
            strokeRect(renderer, x, buttonY, w, 42.0f, Color{100, 112, 130, 255});
            drawText(renderer, x + 14.0f, buttonY + 11.0f, label,
                     enabled ? Color{240, 246, 255, 255} : Color{120, 128, 140, 255}, 1.6f);
            hits.push_back(HitTarget{SDL_FRect{x, buttonY, w, 42.0f}, kind, 0});
        };
        drawButton(24.0f, 180.0f, "End Turn", HitTarget::Kind::EndTurn, Color{52, 86, 128, 255},
                   canPlay);
        drawButton(220.0f, 150.0f, "Restart", HitTarget::Kind::Restart, Color{60, 84, 72, 255},
                   true);
        drawButton(386.0f, 120.0f, "Quit", HitTarget::Kind::Quit, Color{92, 58, 62, 255}, true);

        // Action log summary.
        float logY = height - 210.0f;
        drawText(renderer, 24.0f, logY, "Recent actions", Color{160, 174, 194, 255}, 1.5f);
        logY += 26.0f;
        const std::size_t maxLines = 6;
        const std::size_t start = state.log.size() > maxLines ? state.log.size() - maxLines : 0;
        for (std::size_t i = start; i < state.log.size(); ++i) {
            const auto& entry = state.log[i];
            std::string line = "t" + std::to_string(entry.tick) + "  " + entry.player + "  " +
                               (entry.action == "play" ? "plays " + entry.cardId : "ends turn");
            if (entry.action == "play") {
                line += "  (" + std::to_string(entry.damage) + " dmg";
                if (entry.heal > 0) line += ", " + std::to_string(entry.heal) + " heal";
                if (entry.draw > 0) line += ", draw " + std::to_string(entry.draw);
                line += ")";
            }
            drawText(renderer, 24.0f, logY, line, Color{180, 190, 204, 255}, 1.4f);
            logY += 22.0f;
        }
        if (!state.error.empty()) {
            drawText(renderer, 24.0f, height - 96.0f, "error: " + state.error,
                     Color{240, 120, 120, 255}, 1.3f);
        }

        SDL_RenderPresent(renderer);
    }

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}

}  // namespace voyabon::player
