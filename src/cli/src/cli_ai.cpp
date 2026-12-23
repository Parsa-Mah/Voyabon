// voyabon-cli - code mode, skills, and eval commands.
#include "cli_internal.hpp"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/api.hpp"
#include "voyabon/code.hpp"
#include "voyabon/eval.hpp"
#include "voyabon/platform.hpp"
#include "voyabon/skills.hpp"

namespace voyabon::cli {

std::vector<voyabon::skills::SkillRoot> cliSkillRoots(const std::string& projectPath,
                                                      const std::string& explicitRoot) {
    if (!explicitRoot.empty()) {
        return {voyabon::skills::SkillRoot{explicitRoot, "explicit"}};
    }
    return voyabon::skills::defaultRoots(projectPath.empty() ? "." : projectPath);
}

std::filesystem::path findDocsRoot(const std::string& projectPath) {
    std::error_code error;
    std::filesystem::path root = std::filesystem::absolute(projectPath, error);
    if (error) return {};
    for (int depth = 0; depth < 4; ++depth) {
        const auto candidate = root / "documents";
        if (std::filesystem::is_directory(candidate, error) &&
            std::filesystem::is_regular_file(candidate / "ai-context.md", error)) {
            return candidate;
        }
        if (!root.has_parent_path() || root.parent_path() == root) break;
        root = root.parent_path();
    }
    return {};
}

int codeCommand(const std::string& subcommand, const std::string& projectPath,
                const std::map<std::string, std::string>& values) {
    using namespace voyabon;
    const code::Catalog catalog = code::Catalog::fromDescribe(api::Client::describe());

    if (subcommand == "sdk") {
        const std::string format = values.contains("format") ? values.at("format") : "ts";
        if (format == "js" || format == "javascript") {
            std::cout << catalog.sdkSource();
            return 0;
        }
        if (format == "ts" || format == "typescript") {
            std::cout << catalog.typescriptDefinitions();
            return 0;
        }
        std::cout << "error: --format must be js or ts\n";
        return 2;
    }

    if (subcommand == "search") {
        code::SearchOptions options;
        options.query = values.contains("query") ? values.at("query") : "";
        if (values.contains("kinds") && !values.at("kinds").empty()) {
            options.kinds = splitTags(values.at("kinds"));
        }
        if (values.contains("docs")) {
            options.docsRoot = values.at("docs");
        } else {
            options.docsRoot = findDocsRoot(projectPath);
        }
        if (values.contains("limit")) {
            std::uint32_t limit = 0;
            if (!parseUint32(values.at("limit"), limit) || limit < 1 ||
                limit > code::kMaxSearchLimit) {
                std::cout << "error: --limit must be in [1, " << code::kMaxSearchLimit << "]\n";
                return 2;
            }
            options.limit = limit;
        }
        nlohmann::json result = catalog.search(options);
        if (result.contains("error")) {
            std::cout << nlohmann::json{{"valid", false}, {"error", result.at("error")}}.dump(2)
                      << std::endl;
            return 2;
        }
        result["valid"] = true;
        std::cout << result.dump(2) << std::endl;
        return 0;
    }

    if (subcommand == "run") {
        std::string script;
        if (values.contains("script-file")) {
            std::ifstream in(values.at("script-file"), std::ios::binary);
            if (!in) {
                std::cout << "error: cannot read script file '" << values.at("script-file")
                          << "'\n";
                return 2;
            }
            script.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        } else if (values.contains("script")) {
            script = values.at("script");
        } else {
            std::cout << "error: code run requires --script or --script-file\n";
            return 2;
        }
        if (script.empty() || script.size() > code::kMaxScriptBytes) {
            std::cout << "error: script must be non-empty and at most " << code::kMaxScriptBytes
                      << " bytes\n";
            return 2;
        }

        std::string token;
        if (const auto tokenIt = values.find("token"); tokenIt != values.end()) {
            token = tokenIt->second;
        } else if (const char* env = std::getenv("VOYABON_TOKEN"); env != nullptr) {
            token = env;
        }
        if (token.empty()) {
            std::cout << "error: code run requires --token or VOYABON_TOKEN\n";
            return 2;
        }

        nlohmann::json params{{"script", std::move(script)}};
        if (values.contains("max-calls")) {
            std::uint32_t count = 0;
            if (!parseUint32(values.at("max-calls"), count) || count < 1 ||
                count > code::kHardMaxCalls) {
                std::cout << "error: --max-calls must be in [1, " << code::kHardMaxCalls << "]\n";
                return 2;
            }
            params["maxCalls"] = count;
        }
        if (values.contains("timeout-ms")) {
            std::uint32_t timeout = 0;
            if (!parseUint32(values.at("timeout-ms"), timeout) || timeout < code::kMinTimeoutMs ||
                timeout > code::kHardMaxTimeoutMs) {
                std::cout << "error: --timeout-ms must be in [" << code::kMinTimeoutMs << ", "
                          << code::kHardMaxTimeoutMs << "]\n";
                return 2;
            }
            params["timeoutMs"] = timeout;
        }
        if (values.contains("max-output-bytes")) {
            std::uint32_t bytes = 0;
            if (!parseUint32(values.at("max-output-bytes"), bytes) ||
                bytes < code::kMinMaxOutputBytes || bytes > code::kHardMaxOutputBytes) {
                std::cout << "error: --max-output-bytes must be in [" << code::kMinMaxOutputBytes
                          << ", " << code::kHardMaxOutputBytes << "]\n";
                return 2;
            }
            params["maxOutputBytes"] = bytes;
        }

        const auto endpoint = endpointFor(projectPath, values);
        if (!endpoint.valid) {
            std::cout << "error: --listen must be HOST:PORT with a valid port\n";
            return 2;
        }
        service::ClientOptions options;
        options.socketPath = endpoint.socket;
        options.host = endpoint.host;
        options.port = endpoint.port;
        service::Client client(options);
        auto connected = client.connect();
        if (!connected.has_value()) {
            std::cout << serviceErrorOutput(connected.error()).dump(2) << std::endl;
            return 1;
        }
        auto hello = client.hello(token, "voyabon-cli");
        if (!hello.has_value()) {
            std::cout << serviceErrorOutput(hello.error()).dump(2) << std::endl;
            return 1;
        }
        auto result = client.call("code.execute", params);
        if (!result.has_value()) {
            std::cout << serviceErrorOutput(result.error()).dump(2) << std::endl;
            return 1;
        }
        const bool ok = result->value("ok", false);
        (*result)["valid"] = ok;
        std::cout << result->dump(2) << std::endl;
        return ok ? 0 : 1;
    }

    std::cout << "error: unknown code subcommand '" << subcommand << "'\n";
    return 2;
}

int skillsCommand(const std::string& subcommand, const std::string& name,
                  const std::string& projectPath, const std::string& root) {
    auto catalog = voyabon::skills::Catalog::load(cliSkillRoots(projectPath, root));
    if (!catalog.has_value()) {
        nlohmann::json output{{"valid", false}, {"error", catalog.error().toJSON()}};
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    if (subcommand == "list" || subcommand == "validate") {
        auto output = catalog->toJSON(false);
        output["valid"] = true;
        std::cout << output.dump(2) << std::endl;
        return 0;
    }
    if (subcommand == "get") {
        const auto* skill = catalog->find(name);
        if (skill == nullptr) {
            nlohmann::json output{
                {"valid", false},
                {"error", {{"code", "skill-not-found"}, {"message", "skill not found: " + name}}}};
            std::cout << output.dump(2) << std::endl;
            return 1;
        }
        nlohmann::json output{{"valid", true}, {"skill", skill->toJSON(true)}};
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    std::cout << "error: unknown skills subcommand '" << subcommand << "'\n";
    printUsage();
    return 2;
}

int evalCommand(const std::string& subcommand, const std::string& suitePath,
                const std::map<std::string, std::string>& values) {
    auto suite = voyabon::eval::Suite::load(suitePath);
    if (!suite.has_value()) {
        nlohmann::json output{{"valid", false}, {"error", suite.error().toJSON()}};
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    if (subcommand == "list") {
        nlohmann::json tasks = nlohmann::json::array();
        for (const auto& task : suite->tasks)
            tasks.push_back(task.toJSON());
        nlohmann::json output{{"format_version", 1},
                              {"suite", suite->name},
                              {"version", suite->version},
                              {"transcripts", suite->transcripts},
                              {"tasks", std::move(tasks)}};
        std::cout << output.dump(2) << std::endl;
        return 0;
    }
    if (subcommand != "run") {
        std::cout << "error: unknown eval subcommand '" << subcommand << "'\n";
        printUsage();
        return 2;
    }

    const std::string projectPath = values.contains("project") ? values.at("project") : ".";
    const std::string skillsRoot = values.contains("skills-root") ? values.at("skills-root") : "";
    auto skills = voyabon::skills::Catalog::load(cliSkillRoots(projectPath, skillsRoot));
    if (!skills.has_value()) {
        nlohmann::json output{{"valid", false}, {"error", skills.error().toJSON()}};
        std::cout << output.dump(2) << std::endl;
        return 1;
    }

    voyabon::eval::EvaluateOptions options;
    options.tools = voyabon::eval::defaultToolCatalog();
    options.skills = &*skills;
    options.transcriptDirectory =
        values.contains("transcripts")
            ? std::filesystem::path(values.at("transcripts"))
            : std::filesystem::path(suitePath).parent_path() / suite->transcripts;

    auto report = voyabon::eval::evaluate(*suite, options);
    if (!report.has_value()) {
        nlohmann::json output{{"valid", false}, {"error", report.error().toJSON()}};
        std::cout << output.dump(2) << std::endl;
        return 1;
    }
    std::cout << report->toJSON().dump(2) << std::endl;
    return report->ok() && report->heldOutOk() ? 0 : 1;
}

}  // namespace voyabon::cli
