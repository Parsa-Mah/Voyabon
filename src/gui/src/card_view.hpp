// voyabon-gui - draw-list card widget (Phase 4a, EV-48).
//
// CardView is pure UI: it draws one card with ImGui draw lists (rounded rect,
// name, cost, effect/target text) and reports a click. It never mutates
// deterministic state; the caller applies the action through the viewport
// boundary (duel::applyAction).
#pragma once

#include "voyabon/types.hpp"

namespace voyabon::gui {

struct CardViewMetrics {
    float width = 0.0f;
    float height = 0.0f;
};

/// Current card size in pixels, scaled from the active ImGui font.
CardViewMetrics cardViewMetrics();

/// Draw one hand card. Returns true when the card was clicked and `canPlay`
/// is true; the caller is responsible for applying the play action.
bool drawCardView(const core::CardDefinition& card,
                  const core::CardInstance& instance,
                  bool isCurrentPlayer, bool affordable);

}  // namespace voyabon::gui
