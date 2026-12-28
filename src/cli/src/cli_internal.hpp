// voyabon-cli - internal declarations shared by the CLI command implementation files.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/api.hpp"
#include "voyabon/balance.hpp"
#include "voyabon/service.hpp"
#include "voyabon/skills.hpp"

namespace voyabon::cli {

void printUsage();

nlohmann::json errorOutput(const api::ApiError& error);
nlohmann::json serviceErrorOutput(const service::ServiceError& error);
std::vector<std::string> splitTags(const std::string& text);
bool parseUint32(const std::string& text, std::uint32_t& value);
bool parseUint64(const std::string& text, std::uint64_t& value);
bool parseSeedText(const std::string& text, std::optional<std::uint64_t>& value);
std::optional<nlohmann::json> readJsonFile(const std::string& path, std::string& error);
std::optional<api::CardTemplate> readTemplateFile(const std::string& path, std::string& error);
std::filesystem::path stateDirFor(const std::map<std::string, std::string>& values);
bool isSafeRelativePath(const std::string& value);
std::string serviceTokenFor(const std::map<std::string, std::string>& values);
std::string defaultLogPath();

struct ServiceEndpoint {
    std::filesystem::path socket;
    std::string host;
    std::uint16_t port = 0;
    bool valid = true;
};

ServiceEndpoint endpointFor(const std::string& projectPath,
                            const std::map<std::string, std::string>& values);

int schemaCommand(const std::string& kind);
int validateCommand(const std::string& projectPath);
int initCommand(const std::string& directory, const std::string& name);
int compileCommand(const std::string& projectPath);
int checkCommand(const std::string& projectPath, bool compile, bool simulate);
int runCommand(const std::string& projectPath);
int buildCommand(const std::string& projectPath, const std::string& playerPath);
int archiveCommand(const std::string& projectPath, const std::string& logPath);
int replayCommand(const std::string& logPath, const std::string& projectPath,
                  const std::string& matchId, std::uint64_t toTick);
int replayVerifyCommand(const std::string& logPath, const std::string& projectPath,
                        const std::string& matchId);
int replayDiffCommand(const std::string& logPath, const std::string& otherLogPath,
                      const std::string& projectPath, const std::string& matchA,
                      const std::string& matchB);
int simulateCommand(const std::string& projectPath, std::uint32_t matches, std::uint32_t jobs,
                    const std::string& logPath);
int balanceCommand(const std::string& projectPath, std::uint32_t matches, std::uint32_t jobs,
                   const std::string& baselinePath, const std::string& reportPath,
                   const std::string& logPath);
int matchupCommand(const std::string& projectPath, const voyabon::balance::MatchupOptions& options,
                   const std::string& reportPath);
int sensitivityCommand(const std::string& projectPath, std::uint32_t matches, std::uint32_t jobs,
                       const std::vector<std::string>& cards);
int indexCommand(const std::string& projectPath);
int formatCheckCommand(const std::string& projectPath, const std::string& deckId,
                       const std::string& rulesPath);
int seriesCommand(const std::string& projectPath, std::uint32_t bestOf,
                  std::optional<std::uint64_t> seed, const std::string& rulesPath,
                  const std::string& sideboardsPath);
int sealedCommand(const std::string& projectPath, const voyabon::duel::SealedOptions& options);
int draftCommand(const std::string& projectPath, const voyabon::duel::DraftOptions& options);
int tournamentCommand(const std::string& projectPath, std::uint32_t bestOf,
                      std::optional<std::uint64_t> seed, const std::string& rulesPath,
                      const std::vector<std::string>& deckIds);

int templateCommand(const std::string& projectPath, const std::string& subcommand,
                    const std::map<std::string, std::string>& values, bool force,
                    const std::vector<std::string>& allowedOptions);
int assetCommand(const std::string& projectPath, const std::string& subcommand,
                 const std::map<std::string, std::string>& values, bool force,
                 const std::vector<std::string>& allowedOptions);

int tokenCommand(const std::string& projectPath, const std::string& subcommand,
                 const std::map<std::string, std::string>& values);
int serviceCommand(const std::string& projectPath, const std::string& subcommand,
                   const std::map<std::string, std::string>& values);
int approvalCommand(const std::string& projectPath, const std::string& subcommand,
                    const std::string& id, const std::map<std::string, std::string>& values);
int handoffCommand(const std::string& projectPath, const std::string& subcommand,
                   const std::string& id, const std::map<std::string, std::string>& values);

int diffCommand(const std::string& projectPath, const std::map<std::string, std::string>& values);
int mergeCommand(const std::string& projectPath, const std::map<std::string, std::string>& values);
int historyCommand(const std::string& projectPath,
                   const std::map<std::string, std::string>& values);
int exportCommand(const std::string& projectPath, const std::map<std::string, std::string>& values);

std::vector<skills::SkillRoot> cliSkillRoots(const std::string& projectPath,
                                             const std::string& explicitRoot);
std::filesystem::path findDocsRoot(const std::string& projectPath);
int codeCommand(const std::string& subcommand, const std::string& projectPath,
                const std::map<std::string, std::string>& values);
int skillsCommand(const std::string& subcommand, const std::string& name,
                  const std::string& projectPath, const std::string& root);
int evalCommand(const std::string& subcommand, const std::string& suitePath,
                const std::map<std::string, std::string>& values);

int runCli(int argc, char** argv);

}  // namespace voyabon::cli
