// voyabon-gui - headless smoke check implementation (D-08 split).
#include "smoke.hpp"

#include <iostream>

#include <nlohmann/json.hpp>

#include "project_io.hpp"
#include "voyabon/duel_state.hpp"

namespace voyabon::gui {

int runSmoke(const std::string& projectPath) {
    auto loaded = loadAndValidate(projectPath);

    nlohmann::json output = nlohmann::json::object();
    output["valid"] = loaded.valid;
    output["errors"] = nlohmann::json::array();
    for (const auto& error : loaded.errors) {
        output["errors"].push_back(error.toJSON());
    }
    output["ok"] = false;

    if (!loaded.valid || !loaded.project.has_value() || !loaded.config.has_value()) {
        if (loaded.valid && !loaded.config.has_value()) {
            output["errors"].push_back(nlohmann::json{
                {"code", "missing-duel-config"},
                {"message", "the viewport requires a duel.json (CardForge duel layer)"},
                {"context", nlohmann::json::object()}});
        }
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    auto duel = duel::createDuel(*loaded.project, *loaded.config);
    if (!duel) {
        output["error"] = duel.error().toJSON();
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    const auto actions = duel::getLegalActions(*duel, *loaded.project);
    output["legal_actions"] = actions.size();
    if (actions.empty()) {
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    auto applied = duel::applyAction(*duel, actions.front(), *loaded.project);
    if (!applied) {
        output["error"] = applied.error().toJSON();
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    output["ok"] = true;
    output["tick"] = applied->tickCount;
    output["current_player"] = applied->players[applied->currentPlayer].id;
    std::cout << output.dump(2) << std::endl;
    return 0;
}

}  // namespace voyabon::gui
