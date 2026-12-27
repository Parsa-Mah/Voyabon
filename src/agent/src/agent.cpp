// voyabon-agent - in-process build-play-read-fix loop implementation (M6c).
#include "voyabon/agent.hpp"

#include <filesystem>
#include <string>
#include <utility>

#include "voyabon/dsl.hpp"
#include "voyabon/duel_config.hpp"
#include "voyabon/error_record.hpp"
#include "voyabon/project.hpp"
#include "voyabon/project_session.hpp"

namespace voyabon::agent {

namespace {

namespace fs = std::filesystem;

Diagnostic makeDiagnostic(std::string severity, CheckStage stage, std::string code,
                          std::string message, nlohmann::json context = nlohmann::json::object()) {
    Diagnostic diagnostic;
    diagnostic.severity = std::move(severity);
    diagnostic.stage = stage;
    diagnostic.code = std::move(code);
    diagnostic.message = std::move(message);
    diagnostic.context = std::move(context);
    return diagnostic;
}

void addError(std::vector<Diagnostic>& diagnostics, CheckStage stage,
              const core::ErrorRecord& error) {
    diagnostics.push_back(makeDiagnostic("error", stage, error.code, error.message, error.context));
}

void addInfo(std::vector<Diagnostic>& diagnostics, CheckStage stage, std::string code,
             std::string message, nlohmann::json context = nlohmann::json::object()) {
    diagnostics.push_back(
        makeDiagnostic("info", stage, std::move(code), std::move(message), std::move(context)));
}

void addWarning(std::vector<Diagnostic>& diagnostics, CheckStage stage, std::string code,
                std::string message, nlohmann::json context = nlohmann::json::object()) {
    diagnostics.push_back(
        makeDiagnostic("warning", stage, std::move(code), std::move(message), std::move(context)));
}

}  // namespace

const char* stageName(CheckStage stage) {
    switch (stage) {
        case CheckStage::Compile:
            return "compile";
        case CheckStage::Load:
            return "load";
        case CheckStage::Validate:
            return "validate";
        case CheckStage::Simulate:
            return "simulate";
    }
    return "unknown";
}

nlohmann::json Diagnostic::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["severity"] = severity;
    json["stage"] = stageName(stage);
    json["code"] = code;
    json["message"] = message;
    json["context"] = context;
    return json;
}

nlohmann::json StageResult::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["ran"] = ran;
    json["ok"] = ok;
    json["detail"] = detail;
    return json;
}

bool CheckReport::hasErrors() const {
    for (const auto& diagnostic : diagnostics) {
        if (diagnostic.severity == "error") return true;
    }
    return false;
}

nlohmann::json CheckReport::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["ok"] = ok;
    json["valid"] = valid;
    json["project"] = projectName;
    json["path"] = projectPath;
    json["stages"] = nlohmann::json{
        {"compile", compile.toJSON()},
        {"load", load.toJSON()},
        {"validate", validate.toJSON()},
        {"simulate", simulate.toJSON()},
    };
    json["diagnostics"] = nlohmann::json::array();
    for (const auto& diagnostic : diagnostics) {
        json["diagnostics"].push_back(diagnostic.toJSON());
    }
    if (summary.has_value()) {
        json["summary"] = summary->toJSON();
    }
    return json;
}

CheckReport checkProject(const fs::path& projectPath, const CheckOptions& options) {
    CheckReport report;
    report.projectPath = projectPath.string();

    auto finalize = [&report, &options]() {
        report.valid = report.load.ok && report.validate.ok;
        report.ok = report.valid && (!report.compile.ran || report.compile.ok) &&
                    (!options.simulate || report.simulate.ok);
    };

    // --- Stage 1: compile the DSL authoring sources -------------------------
    // All-or-nothing, exactly like `voyabon compile`: a broken source means
    // the JSON on disk is stale, so the loop stops here.
    if (options.compile) {
        report.compile.ran = true;
        auto compiled = dsl::compileProject(projectPath);
        report.compile.ok = compiled.valid;
        report.compile.detail["cards"] = compiled.cards.size();
        report.compile.detail["files"] = compiled.files.size();
        for (const auto& error : compiled.errors) {
            addError(report.diagnostics, CheckStage::Compile, error);
        }
        if (!compiled.valid) {
            finalize();
            return report;
        }
        if (compiled.cards.empty()) {
            addInfo(report.diagnostics, CheckStage::Compile, "no-card-sources",
                    "no cards/*.dsl sources found; canonical JSON is used as-is");
        } else {
            addInfo(
                report.diagnostics, CheckStage::Compile, "compiled-dsl",
                "compiled " + std::to_string(compiled.cards.size()) + " card source(s) into " +
                    std::to_string(compiled.files.size()) + " JSON file(s)",
                nlohmann::json{{"cards", compiled.cards.size()}, {"files", compiled.files.size()}});
        }
    } else {
        report.compile.detail["skipped"] = true;
    }

    // --- Stage 2: load + validate the core project --------------------------
    report.load.ran = true;
    auto session = duel::loadProjectSession(projectPath);
    report.load.ok = session.coreValid;
    for (const auto& error : session.coreErrors) {
        addError(report.diagnostics, CheckStage::Load, error);
    }
    if (!session.coreValid) {
        finalize();
        return report;
    }

    report.projectName = session.project->name;
    report.load.detail["cards"] = session.project->cards.size();
    report.load.detail["decks"] = session.project->decks.size();
    report.load.detail["players"] = session.project->matchConfig.players;
    report.load.detail["max_ticks"] = session.project->matchConfig.maxTicks;
    addInfo(report.diagnostics, CheckStage::Load, "project-loaded",
            "loaded project '" + session.project->name + "' (" +
                std::to_string(session.project->cards.size()) + " card(s), " +
                std::to_string(session.project->decks.size()) + " deck(s))",
            nlohmann::json{{"cards", session.project->cards.size()},
                           {"decks", session.project->decks.size()}});

    // --- Stage 3: validate the duel configuration and campaign --------------
    report.validate.ran = true;
    std::optional<duel::DuelConfig> config;
    bool validateOk = true;
    if (session.hasDuel) {
        validateOk = session.duelValid;
        for (const auto& error : session.duelErrors) {
            addError(report.diagnostics, CheckStage::Validate, error);
        }
        if (session.duelValid && session.config.has_value()) {
            config = *session.config;
            report.validate.detail["hp"] = config->hp;
            report.validate.detail["starting_hand"] = config->startingHand;
            report.validate.detail["draw_per_turn"] = config->drawPerTurn;
            report.validate.detail["starting_mana"] = config->startingMana;
            report.validate.detail["mana_per_turn"] = config->manaPerTurn;
            report.validate.detail["mana_cap"] = config->manaCap;
            addInfo(report.diagnostics, CheckStage::Validate, "duel-validated",
                    "duel.json is valid (hp " + std::to_string(config->hp) + ", " +
                        std::to_string(config->deckIds.size()) + " deck assignment(s), mana " +
                        std::to_string(config->startingMana) + "+" +
                        std::to_string(config->manaPerTurn) + "/turn cap " +
                        std::to_string(config->manaCap) + ")");
        }
    } else if (options.simulate) {
        validateOk = false;
        addError(report.diagnostics, CheckStage::Validate,
                 core::ErrorRecord("missing-duel-config",
                                   "the check loop requires a duel.json (CardForge duel layer)",
                                   nlohmann::json{{"file", (projectPath / "duel.json").string()}}));
    } else {
        report.validate.detail["duel"] = false;
        addInfo(report.diagnostics, CheckStage::Validate, "no-duel-config",
                "no duel.json found; skipped duel validation and simulation");
    }
    if (session.hasCampaign) {
        validateOk = validateOk && session.campaignValid;
        for (const auto& error : session.campaignErrors) {
            addError(report.diagnostics, CheckStage::Validate, error);
        }
        if (session.campaignValid && session.campaign.has_value()) {
            report.validate.detail["campaign"] = true;
            report.validate.detail["campaign_stages"] = session.campaign->stages.size();
            addInfo(report.diagnostics, CheckStage::Validate, "campaign-validated",
                    "campaign.json is valid (" + std::to_string(session.campaign->stages.size()) +
                        " stage(s))");
        }
    }
    report.validate.ok = validateOk;

    if (!report.validate.ok) {
        finalize();
        return report;
    }

    // --- Stage 4: run one deterministic headless match ----------------------
    if (options.simulate && config.has_value()) {
        report.simulate.ran = true;
        auto summary = duel::runDuel(*session.project, *config);
        report.simulate.ok = summary.ok;
        if (!summary.ok) {
            addError(report.diagnostics, CheckStage::Simulate, summary.error);
            finalize();
            return report;
        }

        report.summary = summary;
        report.simulate.detail["winner"] = summary.winner;
        report.simulate.detail["reason"] = summary.reason;
        report.simulate.detail["tick_count"] = summary.state.tickCount;
        report.simulate.detail["actions"] = summary.replay.size();

        addInfo(report.diagnostics, CheckStage::Simulate, "match-complete",
                "match completed: " + summary.winner + " won (" + summary.reason + ") after " +
                    std::to_string(summary.state.tickCount) + " tick(s)",
                nlohmann::json{{"winner", summary.winner},
                               {"reason", summary.reason},
                               {"tick_count", summary.state.tickCount}});

        if (summary.reason == "max_ticks" || summary.reason == "stalemate") {
            addWarning(report.diagnostics, CheckStage::Simulate, "undecided-match",
                       "the match ended without an elimination (" + summary.reason +
                           "); consider tuning decks, costs or damage",
                       nlohmann::json{{"reason", summary.reason}});
        }
    } else {
        report.simulate.detail["skipped"] = true;
    }

    finalize();
    return report;
}

}  // namespace voyabon::agent
