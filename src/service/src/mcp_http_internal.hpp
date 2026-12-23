// voyabon-service - internal helpers shared by the MCP HTTP implementation files.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/mcp.hpp"
#include "voyabon/service.hpp"

namespace voyabon::service::detail {

struct BridgeContext {
    service::Client* client = nullptr;
    std::filesystem::path projectPath;
    std::filesystem::path docsRoot;
    std::filesystem::path examplesRoot;
    std::vector<Scope> scopes;
    std::string serverVersion = "1.2.0";
    bool hasService = false;
    bool hasDocs = false;
    bool hasExamples = false;
};

nlohmann::json callService(service::Client& client, const std::string& method,
                           const nlohmann::json& params);
std::vector<mcp::ToolMetadata> codeModeToolCatalog();
nlohmann::json callTool(service::Client& client, const std::filesystem::path& project,
                        const std::filesystem::path& docsRoot, const std::vector<Scope>& scopes,
                        const std::string& name, const nlohmann::json& args);
void registerTeachingSurface(mcp::McpServer& server, const BridgeContext& context);

}  // namespace voyabon::service::detail
