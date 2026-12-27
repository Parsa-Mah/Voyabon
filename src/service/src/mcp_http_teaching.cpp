// voyabon-service - MCP teaching resources and prompts over the local service.
#include "mcp_http.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "internal.hpp"
#include "mcp_http_internal.hpp"
#include "voyabon/api.hpp"
#include "voyabon/mcp.hpp"
#include "voyabon/platform.hpp"
#include "voyabon/skills.hpp"
#include "voyabon/util.hpp"

namespace voyabon::service::detail {
namespace {

namespace fs = std::filesystem;
using nlohmann::json;

constexpr std::size_t kMaxResourceBytes = 2 * 1024 * 1024;

bool isSafeId(const std::string& id) {
    if (id.empty() || id.size() > 64) return false;
    if (id == "." || id == ".." || id.find("..") != std::string::npos) return false;
    return std::all_of(id.begin(), id.end(), [](unsigned char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
    });
}

std::optional<fs::path> resolveWithin(const fs::path& root, const fs::path& relative) {
    std::error_code error;
    const fs::path canonicalRoot = fs::weakly_canonical(root, error);
    if (error) return std::nullopt;
    const fs::path canonicalFile = fs::weakly_canonical(root / relative, error);
    if (error) return std::nullopt;
    const std::string rootText = canonicalRoot.generic_string();
    const std::string fileText = canonicalFile.generic_string();
    if (fileText == rootText) return canonicalFile;
    if (fileText.rfind(rootText + "/", 0) != 0) return std::nullopt;
    return canonicalFile;
}

std::expected<std::string, std::string>
readFileWithin(const fs::path& root, const fs::path& relative, std::size_t maximum) {
    const auto path = resolveWithin(root, relative);
    if (!path.has_value()) return std::unexpected("outside root");
    std::error_code error;
    if (!fs::is_regular_file(*path, error)) {
        return std::unexpected("not found");
    }
    const auto size = fs::file_size(*path, error);
    if (error || size > maximum) return std::unexpected("file too large");
    std::ifstream in(*path, std::ios::binary);
    if (!in.is_open()) return std::unexpected("cannot open file");
    std::string text(static_cast<std::size_t>(size), '\0');
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
    if (!in.good() && !in.eof()) return std::unexpected("cannot read file");
    return text;
}

const std::map<std::string, std::string>& docsTopics() {
    static const std::map<std::string, std::string> topics = {
        {"architecture", "documents/engine-design.md"},
        {"decisions", "documents/AIWorkflow.md"},
        {"glossary", "AIHelper.md"},
        {"blueprint", "documents/blueprint.md"},
        {"roadmap", "documents/roadmap.md"},
        {"known-issues", "documents/known-issues.md"},
        {"ai-context", "documents/ai-context.md"},
        {"mcp-conformance", "documents/mcp-conformance.md"},
        {"service-security", "documents/service-security.md"},
        {"fuzzing", "documents/fuzzing.md"},
        {"2d-renderer", "documents/2d-renderer.md"},
    };
    return topics;
}

const std::set<std::string>& schemaKinds() {
    static const std::set<std::string> kinds = {
        "all",   "project",  "card", "match_config", "deck",     "effect",
        "asset", "template", "duel", "duel_effect",  "campaign", "api",
    };
    return kinds;
}

void requireRead(const BridgeContext& context) {
    if (!service::hasScope(context.scopes, Scope::Read)) {
        throw mcp::NotFoundError("resource requires the read scope");
    }
}

std::string docsPathFor(const std::string& topic) {
    auto it = docsTopics().find(topic);
    if (it == docsTopics().end()) throw mcp::NotFoundError("unknown docs topic: " + topic);
    return it->second;
}

std::vector<mcp::ResourceContent> textContent(const std::string& uri, const std::string& mimeType,
                                              const std::string& text) {
    return {mcp::ResourceContent{.uri = uri, .mimeType = mimeType, .text = text}};
}

json promptLink(const std::string& uri, const std::string& name, const std::string& description,
                const std::string& mimeType) {
    return json{{"type", "resource_link"},
                {"uri", uri},
                {"name", name},
                {"description", description},
                {"mimeType", mimeType}};
}

json promptResult(const std::string& description, const std::string& text,
                  const std::vector<json>& links) {
    json messages = json::array();
    messages.push_back(json{{"role", "user"}, {"content", json{{"type", "text"}, {"text", text}}}});
    for (const auto& link : links) {
        messages.push_back(json{{"role", "user"}, {"content", link}});
    }
    return json{{"description", description}, {"messages", std::move(messages)}};
}

}  // namespace

void registerTeachingSurface(mcp::McpServer& server, const BridgeContext& context) {
    auto addStaticResource = [&](mcp::ResourceMetadata metadata, mcp::ResourceHandler handler) {
        server.addResource(std::move(metadata), std::move(handler));
    };

    addStaticResource(
        {.uri = "voyabon://manifest",
         .name = "manifest",
         .title = "Voyabon API manifest",
         .description = "Service methods, scopes, roles, and approval modes",
         .mimeType = "application/json",
         .annotations = json{{"audience", json::array({"assistant"})}, {"priority", 0.9}}},
        [&](const std::string& uri) {
            requireRead(context);
            if (!context.hasService) throw mcp::ToolExecutionError("service is unavailable");
            return textContent(
                uri, "application/json",
                callService(*context.client, "service.manifest", json::object()).dump(2));
        });

    addStaticResource(
        {.uri = "voyabon://schema/all",
         .name = "schema-all",
         .title = "All project JSON Schemas",
         .description = "JSON Schema 2020-12 bundle for project files",
         .mimeType = "application/schema+json",
         .annotations = json{{"audience", json::array({"assistant"})}, {"priority", 0.8}}},
        [&](const std::string& uri) {
            requireRead(context);
            if (!context.hasService) throw mcp::ToolExecutionError("service is unavailable");
            return textContent(
                uri, "application/schema+json",
                callService(*context.client, "project.schema", json{{"kind", "all"}}).dump(2));
        });

    addStaticResource(
        {.uri = "voyabon://project/summary",
         .name = "project-summary",
         .title = "Current project summary",
         .description = "Project name, version, counts, and validation state",
         .mimeType = "application/json",
         .annotations = json{{"audience", json::array({"assistant"})}, {"priority", 0.7}}},
        [&](const std::string& uri) {
            requireRead(context);
            if (!context.hasService) throw mcp::ToolExecutionError("service is unavailable");
            return textContent(
                uri, "application/json",
                callService(*context.client, "project.inspect", json::object()).dump(2));
        });

    if (context.hasDocs) {
        for (const auto& [topic, relative] : docsTopics()) {
            const auto resolved = resolveWithin(context.docsRoot, relative);
            if (!resolved.has_value()) continue;
            std::error_code error;
            if (!fs::is_regular_file(*resolved, error)) continue;
            addStaticResource(
                {.uri = "voyabon://docs/" + topic,
                 .name = topic,
                 .title = "Voyabon docs: " + topic,
                 .description = "Read-only project documentation",
                 .mimeType = "text/markdown",
                 .annotations = json{{"audience", json::array({"assistant"})}, {"priority", 0.7}}},
                [&, topic](const std::string& uri) {
                    requireRead(context);
                    const std::string relative = docsPathFor(topic);
                    auto text = readFileWithin(context.docsRoot, relative, kMaxResourceBytes);
                    if (!text.has_value()) throw mcp::NotFoundError("docs topic not available");
                    return textContent(uri, "text/markdown", *text);
                });
        }
    }

    // Agent Skills: concrete resources make skills discoverable through
    // resources/list; the templates below remain the fallback/read path.
    std::optional<skills::Catalog> skillCatalog;
    auto loadedSkills =
        skills::Catalog::load(skills::defaultRoots(context.projectPath, context.docsRoot));
    if (loadedSkills.has_value()) {
        skillCatalog = std::move(*loadedSkills);
        for (const auto& skill : skillCatalog->skills()) {
            addStaticResource(
                {.uri = "voyabon://skills/" + skill.name,
                 .name = skill.name,
                 .title = "Agent Skill: " + skill.name,
                 .description = skill.description,
                 .mimeType = "text/markdown",
                 .annotations = json{{"audience", json::array({"assistant"})}, {"priority", 0.8}}},
                [&, skill](const std::string& uri) {
                    requireRead(context);
                    return textContent(uri, "text/markdown", skill.body);
                });
        }
    }

    server.addResourceTemplate(
        {.uriTemplate = "voyabon://schema/{kind}",
         .name = "schema",
         .title = "Project JSON Schema",
         .description = "Schema kind: project, card, deck, effect, asset, template, duel, campaign, ...",
         .mimeType = "application/schema+json"},
        [&](const std::string& uri) {
            requireRead(context);
            if (!context.hasService) throw mcp::ToolExecutionError("service is unavailable");
            const std::string prefix = "voyabon://schema/";
            if (uri.rfind(prefix, 0) != 0) throw mcp::NotFoundError("unknown schema resource");
            const std::string kind = uri.substr(prefix.size());
            if (schemaKinds().find(kind) == schemaKinds().end()) {
                throw mcp::NotFoundError("unknown schema kind: " + kind);
            }
            return textContent(
                uri, "application/schema+json",
                callService(*context.client, "project.schema", json{{"kind", kind}}).dump(2));
        });

    server.addResourceTemplate(
        {.uriTemplate = "voyabon://docs/{topic}",
         .name = "docs",
         .title = "Voyabon documentation",
         .description = "Architecture, decisions, glossary, roadmap, known issues, ...",
         .mimeType = "text/markdown"},
        [&](const std::string& uri) {
            requireRead(context);
            if (!context.hasDocs) throw mcp::NotFoundError("docs root is not configured");
            const std::string prefix = "voyabon://docs/";
            if (uri.rfind(prefix, 0) != 0) throw mcp::NotFoundError("unknown docs resource");
            const std::string topic = uri.substr(prefix.size());
            const std::string relative = docsPathFor(topic);
            auto text = readFileWithin(context.docsRoot, relative, kMaxResourceBytes);
            if (!text.has_value()) throw mcp::NotFoundError("docs topic not available");
            return textContent(uri, "text/markdown", *text);
        });

    server.addResourceTemplate(
        {.uriTemplate = "voyabon://project/{kind}/{id}",
         .name = "project-object",
         .title = "Project object",
         .description = "Current card, deck, asset, or template by id",
         .mimeType = "application/json"},
        [&](const std::string& uri) {
            requireRead(context);
            if (!context.hasService) throw mcp::ToolExecutionError("service is unavailable");
            const std::string prefix = "voyabon://project/";
            if (uri.rfind(prefix, 0) != 0) throw mcp::NotFoundError("unknown project resource");
            const std::string rest = uri.substr(prefix.size());
            const auto slash = rest.find('/');
            if (slash == std::string::npos) throw mcp::NotFoundError("missing object id");
            const std::string kind = rest.substr(0, slash);
            const std::string id = rest.substr(slash + 1);
            if (!isSafeId(id)) throw mcp::NotFoundError("invalid object id");
            std::string method;
            if (kind == "card") {
                method = "card.get";
            } else if (kind == "deck") {
                method = "deck.get";
            } else if (kind == "asset") {
                method = "asset.get";
            } else if (kind == "template") {
                method = "template.get";
            } else {
                throw mcp::NotFoundError("unknown project object kind: " + kind);
            }
            return textContent(uri, "application/json",
                               callService(*context.client, method, json{{"id", id}}).dump(2));
        });

    server.addResourceTemplate(
        {.uriTemplate = "voyabon://examples/{kind}/{id}",
         .name = "example",
         .title = "Canonical example",
         .description = "Showcase card, deck, or template",
         .mimeType = "application/json"},
        [&](const std::string& uri) {
            requireRead(context);
            if (!context.hasExamples) {
                throw mcp::NotFoundError("examples project is not configured");
            }
            const std::string prefix = "voyabon://examples/";
            if (uri.rfind(prefix, 0) != 0) throw mcp::NotFoundError("unknown example resource");
            const std::string rest = uri.substr(prefix.size());
            const auto slash = rest.find('/');
            if (slash == std::string::npos) throw mcp::NotFoundError("missing example id");
            const std::string kind = rest.substr(0, slash);
            const std::string id = rest.substr(slash + 1);
            if (!isSafeId(id)) throw mcp::NotFoundError("invalid example id");
            api::Client examples(context.examplesRoot);
            if (kind == "card") {
                auto card = examples.getCard(id);
                if (!card.has_value()) throw mcp::NotFoundError("example card not found");
                return textContent(uri, "application/json", card->toJSON().dump(2));
            }
            if (kind == "deck") {
                auto deck = examples.getDeck(id);
                if (!deck.has_value()) throw mcp::NotFoundError("example deck not found");
                return textContent(uri, "application/json", deck->toJSON().dump(2));
            }
            if (kind == "template") {
                auto cardTemplate = examples.getTemplate(id);
                if (!cardTemplate.has_value()) {
                    throw mcp::NotFoundError("example template not found");
                }
                return textContent(uri, "application/json", cardTemplate->toJSON().dump(2));
            }
            throw mcp::NotFoundError("unknown example kind: " + kind);
        });

    server.addResourceTemplate({.uriTemplate = "voyabon://reports/{kind}",
                                .name = "report",
                                .title = "Balance or matchup report",
                                .description = "Reports/balance.json or reports/matchup.json",
                                .mimeType = "application/json"},
                               [&](const std::string& uri) {
                                   requireRead(context);
                                   const std::string prefix = "voyabon://reports/";
                                   if (uri.rfind(prefix, 0) != 0)
                                       throw mcp::NotFoundError("unknown report resource");
                                   const std::string kind = uri.substr(prefix.size());
                                   if (kind != "balance" && kind != "matchup") {
                                       throw mcp::NotFoundError("unknown report kind: " + kind);
                                   }
                                   auto text = readFileWithin(
                                       context.projectPath, fs::path("reports") / (kind + ".json"),
                                       kMaxResourceBytes);
                                   if (!text.has_value())
                                       throw mcp::NotFoundError("report not found: " + kind);
                                   return textContent(uri, "application/json", *text);
                               });

    server.addResourceTemplate({.uriTemplate = "voyabon://skills/{name}",
                                .name = "skill",
                                .title = "Agent Skill",
                                .description = "skills/<name>/SKILL.md instructions",
                                .mimeType = "text/markdown",
                                .annotations = json::object()},
                               [&, skillCatalog](const std::string& uri) {
                                   requireRead(context);
                                   const std::string prefix = "voyabon://skills/";
                                   if (uri.rfind(prefix, 0) != 0)
                                       throw mcp::NotFoundError("unknown skill resource");
                                   const std::string name = uri.substr(prefix.size());
                                   if (!isSafeId(name))
                                       throw mcp::NotFoundError("invalid skill name");
                                   if (!skillCatalog.has_value()) {
                                       throw mcp::NotFoundError("skills are not available");
                                   }
                                   const skills::Skill* skill = skillCatalog->find(name);
                                   if (skill == nullptr)
                                       throw mcp::NotFoundError("skill not found: " + name);
                                   return textContent(uri, "text/markdown", skill->body);
                               });

    server.addResourceTemplate({.uriTemplate = "voyabon://skills/{name}/references/{file}",
                                .name = "skill-reference",
                                .title = "Agent Skill reference",
                                .description = "One references/*.md document shipped with a skill",
                                .mimeType = "text/markdown",
                                .annotations = json::object()},
                               [&, skillCatalog](const std::string& uri) {
                                   requireRead(context);
                                   const std::string prefix = "voyabon://skills/";
                                   if (uri.rfind(prefix, 0) != 0)
                                       throw mcp::NotFoundError("unknown skill resource");
                                   const std::string rest = uri.substr(prefix.size());
                                   const std::string marker = "/references/";
                                   const auto split = rest.find(marker);
                                   if (split == std::string::npos) {
                                       throw mcp::NotFoundError("unknown skill reference");
                                   }
                                   const std::string name = rest.substr(0, split);
                                   const std::string file = rest.substr(split + marker.size());
                                   if (!isSafeId(name) || file.empty() ||
                                       file.find('/') != std::string::npos) {
                                       throw mcp::NotFoundError("invalid skill reference");
                                   }
                                   if (!skillCatalog.has_value()) {
                                       throw mcp::NotFoundError("skills are not available");
                                   }
                                   auto text = skillCatalog->readReference(name, file);
                                   if (!text.has_value())
                                       throw mcp::NotFoundError(text.error().message);
                                   return textContent(uri, "text/markdown", *text);
                               });

    server.addPrompt(
        {.name = "author-card",
         .title = "Author a card",
         .description = "Design, create, and validate one card",
         .arguments = {{.name = "role",
                        .description = "aggro, support, control, or finisher",
                        .required = true},
                       {.name = "maxCost", .description = "Maximum mana cost", .required = false},
                       {.name = "effectBudget",
                        .description = "Effect budget",
                        .required = false}}},
        [](const json& args) {
            const std::string role = args.value("role", "support");
            const std::string maxCost = args.value("maxCost", "6");
            const std::string budget = args.value("effectBudget", "8");
            const std::string text =
                "Design one " + role + " card for this project. Keep the cost at or below " +
                maxCost + " and the effect budget at or below " + budget +
                ". Read the card schema and architecture docs, then create the card with "
                "create_card, add effects with add_effect, and validate with check_project. "
                "Explain the role, cost/effect tradeoff, and expected counterplay.";
            return promptResult("Author a card", text,
                                {promptLink("voyabon://schema/card", "card schema",
                                            "Card JSON Schema", "application/schema+json"),
                                 promptLink("voyabon://docs/architecture", "architecture",
                                            "Engine architecture", "text/markdown"),
                                 promptLink("voyabon://examples/card/fireball", "fireball example",
                                            "Canonical aggro card", "application/json")});
        });

    server.addPrompt(
        {.name = "tune-deck",
         .title = "Tune a deck",
         .description = "Analyze a deck, propose changes, and measure the delta",
         .arguments = {{.name = "deckId", .description = "Deck id", .required = true}}},
        [](const json& args) {
            const std::string deckId = args.value("deckId", "");
            const std::string text =
                "Analyze deck '" + deckId +
                "'. Read the deck schema and balance guidance, run check_project and "
                "run_simulation, then propose a minimal change set with expected win-rate impact "
                "and risks. Do not write until the user approves.";
            return promptResult(
                "Tune a deck", text,
                {promptLink("voyabon://schema/deck", "deck schema", "Deck JSON Schema",
                            "application/schema+json"),
                 promptLink("voyabon://reports/balance", "balance report", "Latest balance report",
                            "application/json"),
                 promptLink("voyabon://docs/ai-context", "balance guidance",
                            "Teaching context and balance metrics", "text/markdown")});
        });

    server.addPrompt(
        {.name = "debug-replay",
         .title = "Debug a replay",
         .description = "Verify checksums or compare two matches and explain the divergence",
         .arguments = {{.name = "logPath", .description = "Replay JSONL path", .required = false},
                       {.name = "matchId", .description = "Match id", .required = false}}},
        [](const json& args) {
            const std::string logPath = args.value("logPath", "<log>");
            const std::string matchId = args.value("matchId", "<match>");
            const std::string text =
                "Investigate replay " + logPath + " (match " + matchId +
                "). Call diagnose_replay to verify per-tick checksums or compare two logs. "
                "If there is a divergence, report the first divergent tick, both states/actions, "
                "and a minimal fix. Do not modify project files.";
            return promptResult("Debug a replay", text,
                                {promptLink("voyabon://docs/known-issues", "known issues",
                                            "Known defects", "text/markdown"),
                                 promptLink("voyabon://docs/architecture", "architecture",
                                            "Engine architecture", "text/markdown")});
        });

    server.addPrompt(
        {.name = "review-change",
         .title = "Review a change",
         .description = "Summarize intent, risks, tests, and rollback",
         .arguments = {{.name = "changeSummary",
                        .description = "Proposed change",
                        .required = false}}},
        [](const json& args) {
            const std::string summary = args.value("changeSummary", "");
            const std::string text =
                "Review the proposed change" + (summary.empty() ? "" : ": " + summary) +
                ". Summarize the intent, affected objects, validation/tests run, risks, and "
                "rollback plan. Prefer the approval queue for any write and call out scope or "
                "determinism concerns.";
            return promptResult("Review a change", text,
                                {promptLink("voyabon://docs/decisions", "decisions",
                                            "Architecture decisions", "text/markdown"),
                                 promptLink("voyabon://manifest", "manifest",
                                            "API scopes and methods", "application/json")});
        });

    server.addPrompt(
        {.name = "explain-architecture",
         .title = "Explain architecture",
         .description = "Explain a module boundary or invariant",
         .arguments = {{.name = "topic", .description = "Topic", .required = false}}},
        [](const json& args) {
            const std::string topic = args.value("topic", "the module boundaries");
            const std::string text =
                "Explain " + topic +
                " for Voyabon. Name the relevant module boundary, the invariants it must "
                "preserve, and one anti-pattern to avoid. Link the decision log where useful.";
            return promptResult("Explain architecture", text,
                                {promptLink("voyabon://docs/architecture", "architecture",
                                            "Engine architecture", "text/markdown"),
                                 promptLink("voyabon://docs/decisions", "decisions", "Decision log",
                                            "text/markdown")});
        });

    server.addPrompt(
        {.name = "onboard-contributor",
         .title = "Onboard a contributor",
         .description = "Build/test commands, conventions, and where to start",
         .arguments = {}},
        [](const json&) {
            const std::string text =
                "Onboard a contributor to Voyabon: build/test commands (./verify.sh, ctest, "
                "sanitizers, determinism, install), the docs map, determinism rules, the typed "
                "API mutation path, the MCP/service trust boundaries, and the next roadmap "
                "slice. Keep it concise and link the canonical docs.";
            return promptResult(
                "Onboard a contributor", text,
                {promptLink("voyabon://docs/architecture", "architecture", "Engine architecture",
                            "text/markdown"),
                 promptLink("voyabon://docs/roadmap", "roadmap", "Forward-looking roadmap",
                            "text/markdown"),
                 promptLink("voyabon://manifest", "manifest", "API manifest", "application/json")});
        });
}

}  // namespace voyabon::service::detail
