// voyabon-player - project/package loading, rules-API play state, and headless
// deterministic smoke model.
#include "voyabon/player.hpp"

#include <algorithm>
#include <cctype>
#include <iostream>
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

std::optional<nlohmann::json> readJson(const fs::path& file, std::uint64_t maxBytes) {
    auto bytes = platform::readFileBounded(file, maxBytes);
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
    if (fs::is_directory(assetsDir, error) && !error) {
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
            auto json = readJson(it->path(), kMaxPackageJsonBytes);
            if (!json.has_value() || !json->is_object()) {
                loaded.errors.emplace_back(
                    "invalid-asset-metadata", "asset sidecar is not valid JSON: " +
                                                  it->path().generic_string(),
                    nlohmann::json{{"file", it->path().string()}});
                continue;
            }
            const auto idIt = json->find("id");
            const auto fileIt = json->find("file");
            if (idIt == json->end() || !idIt->is_string() || idIt->get<std::string>().empty()) {
                loaded.errors.emplace_back(
                    "invalid-asset-metadata", "asset sidecar has no string 'id'",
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
    if (fs::is_directory(templatesDir, error) && !error) {
        for (fs::directory_iterator it(templatesDir, error), end; !error && it != end;
             it.increment(error)) {
            std::error_code entryError;
            const fs::file_status status = fs::symlink_status(it->path(), entryError);
            if (entryError || !fs::is_regular_file(status)) continue;
            if (it->path().extension() != ".json") continue;
            auto json = readJson(it->path(), kMaxPackageJsonBytes);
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
                "card '" + card.id + "' references missing asset '" + card.visual.artAssetId +
                    "'",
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
        auto manifest = readJson(path / "build-manifest.json", kMaxPackageJsonBytes);
        if (manifest.has_value() && manifest->is_object()) {
            const auto layoutIt = manifest->find("layout");
            if (layoutIt != manifest->end() && layoutIt->is_object()) {
                const auto projectIt = layoutIt->find("project");
                if (projectIt != layoutIt->end() && projectIt->is_string()) {
                    const fs::path relative(projectIt->get<std::string>());
                    if (isSafeRelativePath(relative)) return path / relative;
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
        loaded.errors.push_back(pathError("project-not-found", "project or package path does not exist", path));
        return loaded;
    }
    if (!fs::is_directory(rootStatus)) {
        loaded.path = path;
        loaded.errors.push_back(pathError("invalid-path", "project or package path is not a directory", path));
        return loaded;
    }

    // A package directory carries build-manifest.json and a project subdir.
    const fs::path manifestPath = path / "build-manifest.json";
    const bool isPackage = fs::is_regular_file(manifestPath, error) && !error;
    if (isPackage) {
        loaded.packageRoot = path;
        auto manifest = readJson(manifestPath, kMaxPackageJsonBytes);
        if (!manifest.has_value() || !manifest->is_object()) {
            loaded.errors.push_back(pathError("invalid-package-manifest",
                                              "build-manifest.json is not valid JSON",
                                              manifestPath));
        } else {
            const auto versionIt = manifest->find("format_version");
            if (versionIt == manifest->end() || !versionIt->is_number_integer() ||
                versionIt->get<std::int64_t>() != 1) {
                loaded.errors.emplace_back(
                    "invalid-package-manifest",
                    "build-manifest.json requires integer format_version 1",
                    nlohmann::json{{"file", manifestPath.string()}, {"field", "format_version"}});
            }
        }
        loaded.path = resolveProjectRoot(path);
    } else {
        loaded.path = path;
    }

    auto session = duel::loadProjectSession(loaded.path);
    loaded.project = std::move(session.project);
    loaded.config = std::move(session.config);
    loaded.errors.insert(loaded.errors.end(), session.errors.begin(), session.errors.end());

    if (session.coreValid && !session.project.has_value()) {
        // Defensive: a valid core load always provides the project.
        loaded.errors.emplace_back("project-invalid", "project failed to load");
    }
    if (session.coreValid && loaded.project.has_value() && !session.hasDuel) {
        loaded.errors.emplace_back(
            "missing-duel-config",
            "player requires a duel.json (CardForge duel layer)",
            nlohmann::json{{"file", (loaded.path / "duel.json").string()}});
    }

    if (loaded.project.has_value()) {
        checkAssetsAndTemplates(loaded, loaded.path);
    }

    loaded.valid = loaded.errors.empty() && loaded.project.has_value() &&
                   loaded.config.has_value();
    return loaded;
}

bool beginMatch(PlayerState& state, const core::Project& project, const duel::DuelConfig& config,
                std::optional<std::uint64_t> seedHashOverride) {
    state.project = project;
    state.config = config;
    state.log.clear();
    state.error.clear();
    auto created = duel::createDuel(project, config, seedHashOverride);
    if (!created.has_value()) {
        state.active = false;
        state.matchOver = true;
        state.error = created.error().toJSON().dump();
        return false;
    }
    state.duel = *created;
    state.active = true;
    state.matchOver = false;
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
    if (state.duel.winner >= 0 || state.duel.tickCount >= state.project.matchConfig.maxTicks) {
        state.matchOver = true;
    } else {
        bool bothEmpty = true;
        for (const auto& player : state.duel.players) {
            if (!player.hand.empty() || !player.deck.empty()) {
                bothEmpty = false;
                break;
            }
        }
        if (bothEmpty && state.duel.stack.empty()) state.matchOver = true;
    }
    return true;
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
    for (const auto& error : loaded.errors) output["errors"].push_back(error.toJSON());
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

}  // namespace voyabon::player
