// voyabon-cli - token, service, approval, and handoff commands.
#include "cli_internal.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/api.hpp"
#include "voyabon/service.hpp"

namespace voyabon::cli {

int tokenCommand(const std::string& projectPath, const std::string& subcommand,
                 const std::map<std::string, std::string>& values) {
    auto loaded = voyabon::service::TokenStore::load(projectPath, stateDirFor(values));
    if (!loaded.has_value()) {
        std::cout << serviceErrorOutput(loaded.error()).dump(2) << std::endl;
        return 1;
    }
    auto& store = *loaded;

    if (subcommand == "create") {
        const auto nameIt = values.find("name");
        const std::string name = nameIt == values.end() ? "token" : nameIt->second;
        const auto roleIt = values.find("role");
        const auto scopesIt = values.find("scopes");
        if (roleIt != values.end() && scopesIt != values.end()) {
            std::cout << "error: use either --role or --scopes, not both\n";
            return 2;
        }

        std::vector<voyabon::service::Scope> scopes;
        voyabon::service::ApprovalMode approval = voyabon::service::ApprovalMode::Auto;
        std::string role;
        if (roleIt != values.end()) {
            const auto preset = voyabon::service::RolePreset::find(roleIt->second);
            if (!preset.has_value()) {
                std::cout << "error: unknown role '" << roleIt->second
                          << "' (artist, designer, coder, agent, admin)\n";
                return 2;
            }
            scopes = preset->scopes;
            approval = preset->approval;
            role = preset->name;
        } else if (scopesIt != values.end()) {
            for (const auto& text : splitTags(scopesIt->second)) {
                const auto scope = voyabon::service::scopeFromString(text);
                if (!scope.has_value()) {
                    std::cout << "error: unknown scope '" << text
                              << "' (read, write, simulate, admin)\n";
                    return 2;
                }
                scopes.push_back(*scope);
            }
            if (scopes.empty()) {
                std::cout << "error: --scopes requires at least one scope\n";
                return 2;
            }
        } else {
            std::cout << "error: token create requires --role or --scopes\n";
            return 2;
        }

        if (const auto approvalIt = values.find("approval"); approvalIt != values.end()) {
            const auto parsed = voyabon::service::approvalFromString(approvalIt->second);
            if (!parsed.has_value()) {
                std::cout << "error: --approval must be auto or queue\n";
                return 2;
            }
            approval = *parsed;
        }

        auto token = store.create(name, scopes, approval, role);
        if (!token.has_value()) {
            std::cout << serviceErrorOutput(token.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true},
                                    {"token", token->toJSON(true)},
                                    {"store", store.path().string()}}
                         .dump(2)
                  << std::endl;
        return 0;
    }

    if (subcommand == "list") {
        auto tokens = store.tokens();
        std::sort(tokens.begin(), tokens.end(),
                  [](const auto& a, const auto& b) { return a.id < b.id; });
        nlohmann::json output{{"valid", true},
                              {"project", store.projectPath().string()},
                              {"store", store.path().string()},
                              {"tokens", nlohmann::json::array()}};
        for (const auto& token : tokens)
            output["tokens"].push_back(token.toJSON(false));
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    if (subcommand == "revoke") {
        const auto idIt = values.find("id");
        if (idIt == values.end() || idIt->second.empty()) {
            std::cout << "error: token revoke requires --id\n";
            return 2;
        }
        auto revoked = store.revoke(idIt->second);
        if (!revoked.has_value()) {
            std::cout << serviceErrorOutput(revoked.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true}, {"id", idIt->second}, {"revoked", true}}.dump(
                         2)
                  << std::endl;
        return 0;
    }

    std::cout << "error: unknown token subcommand '" << subcommand << "'\n";
    printUsage();
    return 2;
}

int serviceCommand(const std::string& projectPath, const std::string& subcommand,
                   const std::map<std::string, std::string>& values) {
    if (subcommand == "manifest") {
        std::cout << voyabon::service::serviceManifest().dump(2) << std::endl;
        return 0;
    }
    if (subcommand == "socket") {
        auto endpoint = endpointFor(projectPath, values);
        if (!endpoint.valid) {
            std::cout << "error: --listen must be HOST:PORT with a valid port\n";
            return 2;
        }
        if (!endpoint.host.empty()) {
            std::cout << "error: service socket reports a Unix socket; use --socket\n";
            return 2;
        }
        std::cout << nlohmann::json{{"valid", true},
                                    {"socket", endpoint.socket.string()},
                                    {"project", projectPath}}
                         .dump(2)
                  << std::endl;
        return 0;
    }
    if (subcommand != "status" && subcommand != "shutdown" && subcommand != "call") {
        std::cout << "error: unknown service subcommand '" << subcommand << "'\n";
        printUsage();
        return 2;
    }

    std::string token;
    if (const auto tokenIt = values.find("token"); tokenIt != values.end()) {
        token = tokenIt->second;
    } else if (const char* env = std::getenv("VOYABON_TOKEN"); env != nullptr) {
        token = env;
    }
    if (token.empty()) {
        std::cout << "error: service " << subcommand << " requires --token or VOYABON_TOKEN\n";
        return 2;
    }

    const auto endpoint = endpointFor(projectPath, values);
    if (!endpoint.valid) {
        std::cout << "error: --listen must be HOST:PORT with a valid port\n";
        return 2;
    }
    voyabon::service::ClientOptions options;
    options.socketPath = endpoint.socket;
    options.host = endpoint.host;
    options.port = endpoint.port;
    voyabon::service::Client client(options);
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

    if (subcommand == "call") {
        const auto methodIt = values.find("method");
        if (methodIt == values.end() || methodIt->second.empty()) {
            std::cout << "error: service call requires --method NAME\n";
            return 2;
        }
        std::string paramsText = "{}";
        if (const auto paramsIt = values.find("params"); paramsIt != values.end()) {
            paramsText = paramsIt->second;
        }
        if (const auto fileIt = values.find("params-file"); fileIt != values.end()) {
            std::ifstream in(fileIt->second);
            if (!in.is_open()) {
                std::cout << "error: cannot read --params-file '" << fileIt->second << "'\n";
                return 2;
            }
            paramsText.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
        nlohmann::json params;
        try {
            params = nlohmann::json::parse(paramsText);
        } catch (const std::exception&) {
            std::cout << "error: --params must be a JSON object\n";
            return 2;
        }
        if (!params.is_object()) {
            std::cout << "error: --params must be a JSON object\n";
            return 2;
        }
        auto result = client.call(methodIt->second, params);
        if (!result.has_value()) {
            std::cout << serviceErrorOutput(result.error()).dump(2) << std::endl;
            return 1;
        }
        nlohmann::json output = *result;
        output["command_ok"] = true;
        output["method"] = methodIt->second;
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    if (subcommand == "status") {
        auto status = client.status();
        if (!status.has_value()) {
            std::cout << serviceErrorOutput(status.error()).dump(2) << std::endl;
            return 1;
        }
        nlohmann::json output = *status;
        output["valid"] = true;
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    auto stopped = client.shutdown();
    if (!stopped.has_value()) {
        std::cout << serviceErrorOutput(stopped.error()).dump(2) << std::endl;
        return 1;
    }
    std::cout << nlohmann::json{{"valid", true}, {"stopping", true}}.dump(2) << std::endl;
    return 0;
}

int approvalCommand(const std::string& projectPath, const std::string& subcommand,
                    const std::string& id, const std::map<std::string, std::string>& values) {
    if (subcommand != "list" && subcommand != "get" && subcommand != "approve" &&
        subcommand != "reject") {
        std::cout << "error: unknown approval subcommand '" << subcommand << "'\n";
        printUsage();
        return 2;
    }
    if (subcommand != "list" && id.empty()) {
        std::cout << "error: approval " << subcommand << " requires an approval id\n";
        printUsage();
        return 2;
    }
    if (subcommand == "list" && !id.empty()) {
        std::cout << "error: approval list does not take an approval id\n";
        printUsage();
        return 2;
    }

    std::string token;
    if (const auto tokenIt = values.find("token"); tokenIt != values.end()) {
        token = tokenIt->second;
    } else if (const char* env = std::getenv("VOYABON_TOKEN"); env != nullptr) {
        token = env;
    }
    if (token.empty()) {
        std::cout << "error: approval " << subcommand << " requires --token or VOYABON_TOKEN\n";
        return 2;
    }

    const auto endpoint = endpointFor(projectPath, values);
    if (!endpoint.valid) {
        std::cout << "error: --listen must be HOST:PORT with a valid port\n";
        return 2;
    }
    voyabon::service::ClientOptions options;
    options.socketPath = endpoint.socket;
    options.host = endpoint.host;
    options.port = endpoint.port;
    voyabon::service::Client client(options);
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

    nlohmann::json params = nlohmann::json::object();
    if (subcommand == "list") {
        params["state"] = values.contains("state") ? values.at("state") : "all";
        if (values.contains("limit")) {
            std::uint32_t limit = 0;
            if (!parseUint32(values.at("limit"), limit) || limit == 0 || limit > 100) {
                std::cout << "error: --limit must be in [1, 100]\n";
                return 2;
            }
            params["limit"] = limit;
        }
    } else {
        params["id"] = id;
        if (subcommand == "reject" && values.contains("reason")) {
            params["reason"] = values.at("reason");
        }
    }

    const std::string method = "approval." + subcommand;
    auto result = client.call(method, params);
    if (!result.has_value()) {
        std::cout << serviceErrorOutput(result.error()).dump(2) << std::endl;
        return 1;
    }
    nlohmann::json output = *result;
    const bool executionFailed = subcommand == "approve" && output.contains("approval") &&
                                 output.at("approval").is_object() &&
                                 output.at("approval").value("state", "") == "failed";
    output["valid"] = !executionFailed;
    std::cout << output.dump(2) << std::endl;
    return executionFailed ? 1 : 0;
}

int handoffCommand(const std::string& projectPath, const std::string& subcommand,
                   const std::string& id, const std::map<std::string, std::string>& values) {
    static const std::set<std::string> kSubcommands = {"list",    "get",      "create", "accept",
                                                       "decline", "complete", "cancel"};
    if (kSubcommands.find(subcommand) == kSubcommands.end()) {
        std::cout << "error: unknown handoff subcommand '" << subcommand << "'\n";
        printUsage();
        return 2;
    }
    const bool wantsPositionalId = subcommand == "get" || subcommand == "accept" ||
                                   subcommand == "decline" || subcommand == "complete" ||
                                   subcommand == "cancel";
    if (wantsPositionalId && id.empty()) {
        std::cout << "error: handoff " << subcommand << " requires a handoff id\n";
        printUsage();
        return 2;
    }
    if (!wantsPositionalId && !id.empty()) {
        std::cout << "error: handoff " << subcommand << " does not take a handoff id\n";
        printUsage();
        return 2;
    }

    std::set<std::string> allowed = {"token", "socket", "listen"};
    if (subcommand == "list") {
        allowed.insert({"state", "to-role", "mine", "path", "asset", "limit", "before"});
    } else if (subcommand == "create") {
        allowed.insert({"kind", "id", "to-role", "note", "etag"});
    } else if (subcommand == "accept" || subcommand == "decline" || subcommand == "complete") {
        allowed.insert({"note", "force"});
    } else if (subcommand == "cancel") {
        allowed.insert("note");
    }
    for (const auto& [key, value] : values) {
        (void)value;
        if (allowed.find(key) == allowed.end()) {
            std::cout << "error: unknown handoff option '--" << key << "'\n";
            return 2;
        }
    }
    if (subcommand == "list" && values.contains("path") && values.contains("asset")) {
        std::cout << "error: handoff list accepts either --path or --asset, not both\n";
        return 2;
    }
    if (subcommand == "create") {
        if (!values.contains("kind") || !values.contains("id") || !values.contains("to-role")) {
            std::cout << "error: handoff create requires --kind, --id, and --to-role\n";
            return 2;
        }
    }

    std::string token;
    if (const auto tokenIt = values.find("token"); tokenIt != values.end()) {
        token = tokenIt->second;
    } else if (const char* env = std::getenv("VOYABON_TOKEN"); env != nullptr) {
        token = env;
    }
    if (token.empty()) {
        std::cout << "error: handoff " << subcommand << " requires --token or VOYABON_TOKEN\n";
        return 2;
    }

    const auto endpoint = endpointFor(projectPath, values);
    if (!endpoint.valid) {
        std::cout << "error: --listen must be HOST:PORT with a valid port\n";
        return 2;
    }
    voyabon::service::ClientOptions options;
    options.socketPath = endpoint.socket;
    options.host = endpoint.host;
    options.port = endpoint.port;
    voyabon::service::Client client(options);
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

    nlohmann::json params = nlohmann::json::object();
    if (subcommand == "list") {
        params["state"] = values.contains("state") ? values.at("state") : "all";
        if (values.contains("to-role")) params["to_role"] = values.at("to-role");
        if (values.contains("mine")) params["mine"] = true;
        if (values.contains("path")) params["path"] = values.at("path");
        if (values.contains("asset")) params["asset"] = values.at("asset");
        if (values.contains("limit")) {
            std::uint32_t limit = 0;
            if (!parseUint32(values.at("limit"), limit) || limit == 0 || limit > 500) {
                std::cout << "error: --limit must be in [1, 500]\n";
                return 2;
            }
            params["limit"] = limit;
        }
        if (values.contains("before")) {
            std::uint64_t before = 0;
            if (!parseUint64(values.at("before"), before) || before == 0) {
                std::cout << "error: --before must be a positive integer\n";
                return 2;
            }
            params["before"] = before;
        }
    } else if (subcommand == "create") {
        params["kind"] = values.at("kind");
        params["id"] = values.at("id");
        params["to_role"] = values.at("to-role");
        if (values.contains("note")) params["note"] = values.at("note");
        if (values.contains("etag")) params["etag"] = values.at("etag");
    } else {
        params["id"] = id;
        if (values.contains("note")) params["note"] = values.at("note");
        if (values.contains("force")) params["force"] = true;
    }

    const std::string method = "handoff." + subcommand;
    auto result = client.call(method, params);
    if (!result.has_value()) {
        std::cout << serviceErrorOutput(result.error()).dump(2) << std::endl;
        return 1;
    }
    nlohmann::json output = *result;
    output["valid"] = true;
    std::cout << output.dump(2) << std::endl;
    return 0;
}

}  // namespace voyabon::cli
