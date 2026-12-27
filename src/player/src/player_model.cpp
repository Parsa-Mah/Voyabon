// voyabon-player - project/package loading, rules-API play state, and headless
// deterministic smoke model.
#include "voyabon/player.hpp"

#include <algorithm>
#include <cctype>
#include <iostream>
#include <iterator>
#include <set>
#include <system_error>
#include <utility>

#include "voyabon/hash.hpp"
#include "voyabon/platform.hpp"
#include "voyabon/project_session.hpp"
#include "voyabon/replay.hpp"
#include "voyabon/version.hpp"

namespace voyabon::player {
namespace {

namespace fs = std::filesystem;

constexpr std::uint64_t kMaxPackageJsonBytes = 4ull << 20;
constexpr std::uint64_t kMaxAssetBytes = 64ull << 20;

core::ErrorRecord pathError(std::string code, std::string message, const fs::path& path) {
    return core::ErrorRecord(std::move(code), std::move(message),
                             nlohmann::json{{"path", path.string()}});
}

bool isSafeRelativePath(const fs::path& path) {
    if (path.empty() || path.is_absolute() || path.has_root_name() || path.has_root_directory())
        return false;
    for (const auto& component : path) {
        const std::string text = component.string();
        if (text.empty() || text == "." || text == "..") return false;
    }
    return true;
}

std::optional<nlohmann::json> readJsonContained(const fs::path& root, const fs::path& file,
                                                std::uint64_t maxBytes) {
    const fs::path relative = file.lexically_relative(root);
    if (!isSafeRelativePath(relative)) return std::nullopt;
    auto bytes = platform::readFileContained(root, relative, maxBytes);
    if (!bytes.has_value()) return std::nullopt;
    try {
        return nlohmann::json::parse(
            std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size()));
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

void checkAssetsAndTemplates(LoadedProject& loaded, const fs::path& projectRoot) {
    const auto& project = *loaded.project;
    std::set<std::string> assetIds;
    std::set<std::string> templateIds;

    const fs::path assetsDir = projectRoot / "assets";
    std::error_code error;
    const fs::file_status assetsStatus = fs::symlink_status(assetsDir, error);
    if (error == std::errc::no_such_file_or_directory ||
        assetsStatus.type() == fs::file_type::not_found) {
        error.clear();
    } else if (error) {
        loaded.errors.emplace_back("read-error",
                                   "cannot inspect assets/ directory: " + error.message(),
                                   nlohmann::json{{"file", assetsDir.string()}});
    } else if (fs::is_symlink(assetsStatus)) {
        loaded.errors.emplace_back("symlink-not-allowed", "assets/ directory must not be a symlink",
                                   nlohmann::json{{"dir", assetsDir.string()}});
    } else if (fs::is_directory(assetsStatus)) {
        for (fs::recursive_directory_iterator
                 it(assetsDir, fs::directory_options::skip_permission_denied, error),
             end;
             !error && it != end; it.increment(error)) {
            std::error_code entryError;
            const fs::file_status status = fs::symlink_status(it->path(), entryError);
            if (entryError) continue;
            if (fs::is_directory(status)) {
                if (it->path().filename() == ".cache") it.disable_recursion_pending();
                continue;
            }
            if (!fs::is_regular_file(status)) continue;
            const std::string filename = it->path().filename().string();
            constexpr std::string_view kMetaSuffix = ".meta.json";
            if (filename.size() <= kMetaSuffix.size() ||
                filename.compare(filename.size() - kMetaSuffix.size(), kMetaSuffix.size(),
                                 kMetaSuffix) != 0) {
                continue;
            }
            auto json = readJsonContained(projectRoot, it->path(), kMaxPackageJsonBytes);
            if (!json.has_value() || !json->is_object()) {
                loaded.errors.emplace_back("invalid-asset-metadata",
                                           "asset sidecar is not valid JSON: " +
                                               it->path().generic_string(),
                                           nlohmann::json{{"file", it->path().string()}});
                continue;
            }
            const auto idIt = json->find("id");
            const auto fileIt = json->find("file");
            if (idIt == json->end() || !idIt->is_string() || idIt->get<std::string>().empty()) {
                loaded.errors.emplace_back("invalid-asset-metadata",
                                           "asset sidecar has no string 'id'",
                                           nlohmann::json{{"file", it->path().string()}});
                continue;
            }
            const std::string id = idIt->get<std::string>();
            assetIds.insert(id);
            if (fileIt == json->end() || !fileIt->is_string()) {
                loaded.errors.emplace_back(
                    "missing-asset", "asset '" + id + "' has no binary path in its sidecar",
                    nlohmann::json{{"asset", id}, {"file", it->path().string()}});
                continue;
            }
            const fs::path relative(fileIt->get<std::string>());
            if (!isSafeRelativePath(relative)) {
                loaded.errors.emplace_back(
                    "missing-asset", "asset '" + id + "' binary path is invalid",
                    nlohmann::json{{"asset", id}, {"file", relative.string()}});
                continue;
            }
            auto size = platform::fileSizeContained(projectRoot, relative);
            if (!size.has_value()) {
                loaded.errors.emplace_back(
                    "missing-asset", "asset binary is missing for id '" + id + "'",
                    nlohmann::json{{"asset", id}, {"file", relative.string()}});
            }
        }
    }

    const fs::path templatesDir = projectRoot / "templates";
    error.clear();
    const fs::file_status templatesStatus = fs::symlink_status(templatesDir, error);
    if (error == std::errc::no_such_file_or_directory ||
        templatesStatus.type() == fs::file_type::not_found) {
        error.clear();
    } else if (error) {
        loaded.errors.emplace_back("read-error",
                                   "cannot inspect templates/ directory: " + error.message(),
                                   nlohmann::json{{"file", templatesDir.string()}});
    } else if (fs::is_symlink(templatesStatus)) {
        loaded.errors.emplace_back("symlink-not-allowed",
                                   "templates/ directory must not be a symlink",
                                   nlohmann::json{{"dir", templatesDir.string()}});
    } else if (fs::is_directory(templatesStatus)) {
        for (fs::directory_iterator it(templatesDir, error), end; !error && it != end;
             it.increment(error)) {
            std::error_code entryError;
            const fs::file_status status = fs::symlink_status(it->path(), entryError);
            if (entryError || !fs::is_regular_file(status)) continue;
            if (it->path().extension() != ".json") continue;
            auto json = readJsonContained(projectRoot, it->path(), kMaxPackageJsonBytes);
            if (!json.has_value() || !json->is_object()) continue;
            const auto idIt = json->find("id");
            if (idIt != json->end() && idIt->is_string() && !idIt->get<std::string>().empty()) {
                templateIds.insert(idIt->get<std::string>());
            }
        }
    }

    for (const auto& card : project.cards) {
        if (!card.visual.artAssetId.empty() && assetIds.count(card.visual.artAssetId) == 0) {
            loaded.errors.emplace_back(
                "missing-asset",
                "card '" + card.id + "' references missing asset '" + card.visual.artAssetId + "'",
                nlohmann::json{{"card", card.id}, {"asset", card.visual.artAssetId}});
        }
        if (!card.visual.templateId.empty() && templateIds.count(card.visual.templateId) == 0) {
            loaded.errors.emplace_back(
                "missing-template",
                "card '" + card.id + "' references missing template '" + card.visual.templateId +
                    "'",
                nlohmann::json{{"card", card.id}, {"template", card.visual.templateId}});
        }
    }
}

}  // namespace

fs::path resolveProjectRoot(const fs::path& path) {
    std::error_code error;
    if (fs::is_regular_file(path / "build-manifest.json", error) && !error) {
        auto manifest = readJsonContained(path, path / "build-manifest.json", kMaxPackageJsonBytes);
        if (manifest.has_value() && manifest->is_object()) {
            const auto layoutIt = manifest->find("layout");
            if (layoutIt != manifest->end() && layoutIt->is_object()) {
                const auto projectIt = layoutIt->find("project");
                if (projectIt != layoutIt->end() && projectIt->is_string()) {
                    const fs::path relative(projectIt->get<std::string>());
                    if (isSafeRelativePath(relative)) {
                        auto resolved =
                            platform::resolveContainedPathNoFollow(path, relative, false);
                        if (resolved.has_value()) return *resolved;
                        return path / relative;
                    }
                }
            }
        }
        return path / "project";
    }
    return path;
}

LoadedProject loadPlayerProject(const fs::path& path) {
    LoadedProject loaded;
    std::error_code error;
    const fs::file_status rootStatus = fs::symlink_status(path, error);
    if (error || rootStatus.type() == fs::file_type::not_found) {
        loaded.path = path;
        loaded.errors.push_back(
            pathError("project-not-found", "project or package path does not exist", path));
        return loaded;
    }
    if (!fs::is_directory(rootStatus)) {
        loaded.path = path;
        loaded.errors.push_back(
            pathError("invalid-path", "project or package path is not a directory", path));
        return loaded;
    }

    // A package directory carries build-manifest.json and a project subdir.
    const fs::path manifestPath = path / "build-manifest.json";
    const bool isPackage = fs::is_regular_file(manifestPath, error) && !error;
    if (isPackage) {
        loaded.packageRoot = path;
        auto manifest = readJsonContained(path, manifestPath, kMaxPackageJsonBytes);
        fs::path projectRelative("project");
        bool layoutValid = true;
        if (!manifest.has_value() || !manifest->is_object()) {
            loaded.errors.push_back(pathError(
                "invalid-package-manifest", "build-manifest.json is not valid JSON", manifestPath));
        } else {
            const auto versionIt = manifest->find("format_version");
            if (versionIt == manifest->end() || !versionIt->is_number_integer() ||
                versionIt->get<std::int64_t>() != 1) {
                loaded.errors.emplace_back(
                    "invalid-package-manifest",
                    "build-manifest.json requires integer format_version 1",
                    nlohmann::json{{"file", manifestPath.string()}, {"field", "format_version"}});
            }
            const auto layoutIt = manifest->find("layout");
            if (layoutIt != manifest->end() && layoutIt->is_object()) {
                const auto projectIt = layoutIt->find("project");
                if (projectIt != layoutIt->end()) {
                    if (!projectIt->is_string() ||
                        !isSafeRelativePath(fs::path(projectIt->get<std::string>()))) {
                        loaded.errors.emplace_back(
                            "invalid-package-manifest",
                            "build-manifest.json layout.project must be a safe relative path",
                            nlohmann::json{{"file", manifestPath.string()},
                                           {"field", "layout.project"}});
                        layoutValid = false;
                    } else {
                        projectRelative = projectIt->get<std::string>();
                    }
                }
            }
        }
        if (!layoutValid) {
            loaded.valid = false;
            return loaded;
        }
        auto resolvedProject = platform::resolveContainedPathNoFollow(path, projectRelative, false);
        if (!resolvedProject.has_value()) {
            loaded.errors.emplace_back(
                "invalid-package-manifest",
                "package layout.project cannot be resolved inside the package: " +
                    resolvedProject.error().message,
                nlohmann::json{{"file", manifestPath.string()}, {"field", "layout.project"}});
            loaded.valid = false;
            return loaded;
        }
        loaded.path = *resolvedProject;
    } else {
        loaded.path = path;
    }

    auto session = duel::loadProjectSession(loaded.path);
    loaded.project = std::move(session.project);
    loaded.config = std::move(session.config);
    loaded.campaign = std::move(session.campaign);
    loaded.errors.insert(loaded.errors.end(), session.errors.begin(), session.errors.end());

    if (session.coreValid && !session.project.has_value()) {
        // Defensive: a valid core load always provides the project.
        loaded.errors.emplace_back("project-invalid", "project failed to load");
    }
    if (session.coreValid && loaded.project.has_value() && !session.hasDuel) {
        loaded.errors.emplace_back("missing-duel-config",
                                   "player requires a duel.json (CardForge duel layer)",
                                   nlohmann::json{{"file", (loaded.path / "duel.json").string()}});
    }

    if (loaded.project.has_value()) {
        checkAssetsAndTemplates(loaded, loaded.path);
    }

    loaded.valid = loaded.errors.empty() && loaded.project.has_value() && loaded.config.has_value();
    return loaded;
}

bool beginMatch(PlayerState& state, const core::Project& project, const duel::DuelConfig& config,
                std::optional<std::uint64_t> seedHashOverride) {
    state.project = project;
    state.config = config;
    state.log.clear();
    state.error.clear();
    state.campaignStageId.clear();
    auto created = duel::createDuel(project, config, seedHashOverride);
    if (!created.has_value()) {
        state.active = false;
        state.matchOver = true;
        state.error = created.error().toJSON().dump();
        return false;
    }
    state.duel = *created;
    state.active = true;
    state.matchOver =
        duel::matchOutcome(state.duel, state.project) != duel::MatchOutcome::InProgress;
    return true;
}

std::vector<duel::DuelAction> legalActions(const PlayerState& state) {
    if (!state.active || state.matchOver) return {};
    return duel::getLegalActions(state.duel, state.project);
}

bool applyPlayerAction(PlayerState& state, const duel::DuelAction& action) {
    if (!state.active) {
        state.error = "no active match";
        return false;
    }
    if (state.matchOver) {
        state.error = "match is already over";
        return false;
    }
    const std::uint64_t nextTick = state.duel.tickCount + 1;
    const int actorIndex = duel::actingPlayerIndex(state.duel);
    const std::string actor =
        (actorIndex >= 0 && actorIndex < static_cast<int>(state.duel.players.size()))
            ? state.duel.players[actorIndex].id
            : std::string{"<unknown>"};
    auto result = duel::applyAction(state.duel, action, state.project);
    if (!result.has_value()) {
        state.error = result.error().toJSON().dump();
        return false;
    }
    duel::ReplayEntry entry;
    entry.tick = nextTick;
    entry.player = actor;
    if (action.type == duel::DuelActionType::PlayCard) {
        const auto effects = duel::cardEffectSummary(state.project, action.cardId);
        entry.action = "play";
        entry.cardId = action.cardId;
        entry.damage = effects.damage;
        entry.heal = effects.heal;
        entry.draw = effects.draw;
        entry.entityDamage = effects.entityDamage;
        entry.entityHeal = effects.entityHeal;
        entry.destroy = effects.destroy;
        entry.exile = effects.exile;
        entry.discard = effects.discard;
        entry.targetInstanceId = action.targetInstanceId;
        entry.alternativeCost = action.alternativeCost;
    } else if (action.type == duel::DuelActionType::PassPriority) {
        entry.action = "pass";
    } else {
        entry.action = "end_turn";
    }
    state.log.push_back(std::move(entry));
    state.duel = *result;
    state.error.clear();
    state.matchOver =
        duel::matchOutcome(state.duel, state.project) != duel::MatchOutcome::InProgress;
    return true;
}

AiOpponentRun runOpponentAi(PlayerState& state, const duel::AiPolicy& policy,
                            std::size_t maxActions) {
    AiOpponentRun result;
    if (!state.active) {
        result.ok = false;
        result.error = "no active match";
        return result;
    }
    result.matchOver = state.matchOver;
    while (result.ok && !state.matchOver) {
        const int actor = duel::actingPlayerIndex(state.duel);
        if (actor != kOpponentSeat) break;
        if (result.actionsApplied >= maxActions) {
            result.ok = false;
            result.error = "ai-action-limit";
            break;
        }
        const duel::DuelAction action = duel::chooseAiAction(state.duel, state.project, policy);
        if (!applyPlayerAction(state, action)) {
            result.ok = false;
            result.error = state.error;
            break;
        }
        ++result.actionsApplied;
        result.matchOver = state.matchOver;
    }
    return result;
}

std::uint64_t fixedMatchSeed(const core::Project& project, std::uint32_t matchIndex) {
    return replay::deriveMatchSeed(replay::projectSeedHash(project), matchIndex);
}

nlohmann::json DeterministicRun::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["ok"] = ok;
    json["project"] = projectName;
    json["seed_hash"] = core::formatHashHex(seedHash);
    if (!ok) {
        json["errors"] = nlohmann::json::array({error.toJSON()});
        return json;
    }
    json["match_checksum"] = core::formatHashHex(matchChecksum);
    json["match_checksum_decimal"] = std::to_string(matchChecksum);
    json["final_state_checksum"] = duel::stateChecksumHex(summary.state);
    json["winner"] = summary.winner;
    json["reason"] = summary.reason;
    json["turns"] = summary.state.tickCount;
    json["total_actions"] = summary.replay.size();
    return json;
}

DeterministicRun runDeterministic(const core::Project& project, const duel::DuelConfig& config,
                                  std::optional<std::uint64_t> seedHashOverride) {
    DeterministicRun run;
    run.projectName = project.name;
    run.seedHash = seedHashOverride ? *seedHashOverride : fixedMatchSeed(project);
    run.summary = duel::runDuel(project, config, duel::DuelRunHook{}, run.seedHash);
    run.ok = run.summary.ok;
    if (!run.ok) {
        run.error = run.summary.error;
        return run;
    }
    run.matchChecksum = core::fnv1a64(run.summary.toJSON().dump());
    return run;
}

nlohmann::json smokeReport(const fs::path& path, std::optional<std::uint64_t> seedHashOverride) {
    const LoadedProject loaded = loadPlayerProject(path);
    nlohmann::json output = nlohmann::json::object();
    output["valid"] = loaded.valid;
    output["ok"] = false;
    output["errors"] = nlohmann::json::array();
    for (const auto& error : loaded.errors)
        output["errors"].push_back(error.toJSON());
    if (!loaded.valid || !loaded.project.has_value() || !loaded.config.has_value()) {
        return output;
    }
    DeterministicRun run = runDeterministic(*loaded.project, *loaded.config, seedHashOverride);
    output = run.toJSON();
    output["valid"] = run.ok;
    output["project"] = loaded.project->name;
    return output;
}

int runSmoke(const fs::path& path, std::optional<std::uint64_t> seedHashOverride) {
    const nlohmann::json output = smokeReport(path, seedHashOverride);
    std::cout << output.dump(2) << std::endl;
    return output.value("ok", false) && output.value("valid", false) ? 0 : 1;
}

std::expected<MatchSave, core::ErrorRecord> captureMatchSave(const PlayerState& state,
                                                             const std::string& slot) {
    if (!state.active) {
        return std::unexpected(core::ErrorRecord(
            "no-active-match", "cannot save match: no active match", nlohmann::json::object()));
    }
    if (state.matchOver) {
        return std::unexpected(core::ErrorRecord("match-finished", "cannot save a finished match",
                                                 nlohmann::json::object()));
    }
    if (!core::isSafeFileId(slot)) {
        return std::unexpected(core::ErrorRecord(
            "invalid-slot", "match save slot must be a safe filename id (max 64 chars)",
            nlohmann::json{{"field", "slot"}}));
    }
    MatchSave save;
    save.formatVersion = kMatchSaveFormatVersion;
    save.slot = slot;
    save.projectName = state.project.name;
    save.projectVersion = state.project.version;
    save.projectHash = projectFingerprintHex(state.project);
    save.campaignStageId = state.campaignStageId;
    save.config = state.config;
    save.duel = state.duel;
    save.log = state.log;
    auto normalized = MatchSave::fromJSON(save.toJSON());
    if (!normalized.has_value()) {
        return std::unexpected(normalized.error());
    }
    return *normalized;
}

std::expected<PlayerState, core::ErrorRecord> restoreMatchSave(const core::Project& project,
                                                               const MatchSave& save) {
    auto normalized = MatchSave::fromJSON(save.toJSON());
    if (!normalized.has_value()) {
        return std::unexpected(normalized.error());
    }
    const MatchSave& valid = *normalized;
    if (valid.projectName != project.name || valid.projectVersion != project.version ||
        valid.projectHash != projectFingerprintHex(project)) {
        return std::unexpected(core::ErrorRecord(
            "project-mismatch", "match save was created for an incompatible project",
            nlohmann::json{{"saved_project", valid.projectName},
                           {"current_project", project.name},
                           {"saved_version", valid.projectVersion},
                           {"current_version", project.version}}));
    }
    const auto errors = duel::validateDuelConfig(project, valid.config);
    if (!errors.empty()) {
        return std::unexpected(errors.front());
    }
    if (valid.config.deckIds.size() != valid.duel.players.size() ||
        valid.duel.players.size() != project.matchConfig.players) {
        return std::unexpected(
            core::ErrorRecord("invalid-save", "match save player count does not match the project",
                              nlohmann::json{{"players", valid.duel.players.size()},
                                             {"project_players", project.matchConfig.players}}));
    }
    PlayerState state;
    state.project = project;
    state.config = valid.config;
    state.duel = valid.duel;
    state.log = valid.log;
    state.campaignStageId = valid.campaignStageId;
    state.error.clear();
    state.active = true;
    state.matchOver =
        duel::matchOutcome(state.duel, state.project) != duel::MatchOutcome::InProgress;
    if (state.matchOver) {
        return std::unexpected(core::ErrorRecord(
            "match-finished", "match save contains a finished match, not an in-progress match",
            nlohmann::json::object()));
    }
    return state;
}

bool isMatchSaveLoadable(const PlayerStore& store, const core::Project& project,
                         const duel::CampaignDefinition* campaign, const PlayerProfile& profile,
                         const std::string& slot) {
    auto save = store.loadMatch(slot);
    if (!save.has_value()) return false;
    if (!save->campaignStageId.empty()) {
        if (campaign == nullptr) return false;
        const auto found = std::find_if(
            campaign->stages.begin(), campaign->stages.end(),
            [&](const duel::CampaignStage& stage) { return stage.id == save->campaignStageId; });
        if (found == campaign->stages.end()) return false;
        const std::size_t index =
            static_cast<std::size_t>(std::distance(campaign->stages.begin(), found));
        if (!isStageUnlocked(*campaign, profile, index)) return false;
    }
    return restoreMatchSave(project, *save).has_value();
}

}  // namespace voyabon::player
