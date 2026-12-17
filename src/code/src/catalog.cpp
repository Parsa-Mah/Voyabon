// voyabon-code - generated SDK catalog and manifest/docs search (P5.6).
#include "voyabon/code.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <system_error>
#include <utility>

namespace voyabon::code {
namespace {

namespace fs = std::filesystem;

std::string lowerAscii(std::string text) {
    for (char& c : text) {
        const auto value = static_cast<unsigned char>(c);
        if (value >= 'A' && value <= 'Z') c = static_cast<char>(value - 'A' + 'a');
    }
    return text;
}

std::string trim(const std::string& text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) --end;
    return text.substr(begin, end - begin);
}

std::string collapseWhitespace(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    bool previousSpace = false;
    for (const char c : text) {
        const bool space = std::isspace(static_cast<unsigned char>(c)) != 0;
        if (space) {
            if (!previousSpace && !out.empty()) out.push_back(' ');
            previousSpace = true;
            continue;
        }
        out.push_back(c);
        previousSpace = false;
    }
    return trim(out);
}

std::vector<std::string> tokenize(const std::string& query) {
    std::vector<std::string> tokens;
    std::string current;
    for (const char c : lowerAscii(query)) {
        if (std::isspace(static_cast<unsigned char>(c)) != 0) {
            if (!current.empty()) tokens.push_back(current);
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    if (!current.empty()) tokens.push_back(current);
    return tokens;
}

std::size_t countOccurrences(const std::string& haystack, const std::string& needle) {
    if (needle.empty()) return 0;
    std::size_t count = 0;
    std::size_t position = haystack.find(needle);
    while (position != std::string::npos) {
        ++count;
        position = haystack.find(needle, position + needle.size());
    }
    return count;
}

std::string truncateUtf8(const std::string& text, std::size_t limit) {
    if (text.size() <= limit) return text;
    std::size_t cut = limit;
    while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) --cut;
    return text.substr(0, cut) + "...";
}

bool isIdentifier(const std::string& text) {
    if (text.empty()) return false;
    const auto first = static_cast<unsigned char>(text.front());
    if (std::isalpha(first) == 0 && text.front() != '_' && text.front() != '$') return false;
    for (const char c : text) {
        const auto value = static_cast<unsigned char>(c);
        if (std::isalnum(value) == 0 && c != '_' && c != '$') return false;
    }
    return true;
}

std::string jsString(const std::string& text) { return nlohmann::json(text).dump(); }

std::string jsMember(const std::string& object, const std::string& name) {
    if (isIdentifier(name)) return object + "." + name;
    return object + "[" + jsString(name) + "]";
}

std::string tsType(const std::string& type) {
    if (type == "string") return "string";
    if (type == "integer" || type == "number") return "number";
    if (type == "boolean") return "boolean";
    if (type == "array") return "unknown[]";
    if (type.empty() || type == "object") return "Record<string, unknown>";
    return "Record<string, unknown>";
}

std::string tsProperty(const std::string& name) {
    return isIdentifier(name) ? name + "?" : jsString(name) + "?";
}

std::string schemaProperties(const nlohmann::json& schema) {
    std::string text;
    if (!schema.is_object()) return text;
    if (const auto properties = schema.find("properties");
        properties != schema.end() && properties->is_object()) {
        for (const auto& [key, value] : properties->items()) {
            if (!text.empty()) text += " ";
            text += key;
            if (value.is_object()) {
                if (const auto description = value.find("description");
                    description != value.end() && description->is_string()) {
                    text += " " + description->get<std::string>();
                }
                if (const auto ref = value.find("$ref"); ref != value.end() && ref->is_string()) {
                    text += " " + ref->get<std::string>();
                }
            }
        }
    }
    return text;
}

std::string readFileCapped(const fs::path& path, std::size_t cap, bool& exceeded) {
    exceeded = false;
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::string text;
    text.resize(cap + 1);
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
    const auto read = static_cast<std::size_t>(in.gcount());
    if (read > cap) {
        exceeded = true;
        return {};
    }
    text.resize(read);
    return text;
}

struct ScoredResult {
    int facet = 0;
    std::size_t score = 0;
    nlohmann::json payload;
};

bool withinRoot(const fs::path& root, const fs::path& candidate) {
    std::error_code error;
    const auto canonicalRoot = fs::weakly_canonical(root, error);
    if (error) return false;
    const auto canonicalCandidate = fs::weakly_canonical(candidate, error);
    if (error) return false;
    auto rootIt = canonicalRoot.begin();
    auto candidateIt = canonicalCandidate.begin();
    for (; rootIt != canonicalRoot.end(); ++rootIt, ++candidateIt) {
        if (candidateIt == canonicalCandidate.end() || *rootIt != *candidateIt) return false;
    }
    return true;
}

void collectDocs(const fs::path& root, std::vector<fs::path>& files) {
    std::error_code error;
    if (!fs::is_directory(root, error)) return;
    fs::recursive_directory_iterator iterator(
        root, fs::directory_options::skip_permission_denied, error);
    const fs::recursive_directory_iterator end;
    while (!error && iterator != end && files.size() < kMaxDocsFiles) {
        const fs::path path = iterator->path();
        const std::string name = path.filename().string();
        if (iterator->is_directory(error)) {
            if (name.starts_with(".") || name.starts_with("build")) {
                iterator.disable_recursion_pending();
            }
            iterator.increment(error);
            continue;
        }
        if (error || !iterator->is_regular_file(error)) {
            iterator.increment(error);
            continue;
        }
        if (path.extension() != ".md" || name.starts_with(".")) {
            iterator.increment(error);
            continue;
        }
        if (withinRoot(root, path)) files.push_back(path);
        iterator.increment(error);
    }
    std::sort(files.begin(), files.end());
    if (files.size() > kMaxDocsFiles) files.resize(kMaxDocsFiles);
}

}  // namespace

HostResult HostResult::success(nlohmann::json value) {
    HostResult result;
    result.ok = true;
    result.value = std::move(value);
    return result;
}

HostResult HostResult::failure(std::string code, std::string message, nlohmann::json data) {
    HostResult result;
    result.ok = false;
    result.code = std::move(code);
    result.message = std::move(message);
    result.data = std::move(data);
    return result;
}

nlohmann::json ExecutionResult::toJSON() const {
    nlohmann::json output{{"ok", ok}, {"host_calls", hostCalls}, {"output_bytes", outputBytes}};
    if (ok) {
        output["value"] = value;
        return output;
    }
    output["value"] = nullptr;
    output["error"] = nlohmann::json{{"code", code}, {"message", message}};
    if (data.is_object() && !data.empty()) output["error"]["data"] = data;
    return output;
}

bool normalizeFacets(const std::vector<std::string>& input, std::vector<std::string>& output,
                     std::string& error) {
    static const std::set<std::string> known{kFacetMethods, kFacetSchemas, kFacetDocs};
    output.clear();
    if (input.empty()) {
        output = {kFacetMethods, kFacetSchemas, kFacetDocs};
        return true;
    }
    std::set<std::string> seen;
    for (const auto& facet : input) {
        if (!known.contains(facet)) {
            error = "unknown search facet '" + facet +
                    "' (expected methods, schemas, or docs)";
            return false;
        }
        if (seen.insert(facet).second) output.push_back(facet);
    }
    return true;
}

Catalog Catalog::fromDescribe(const nlohmann::json& describe) {
    Catalog catalog;
    catalog.describe_ = describe.is_object() ? describe : nlohmann::json::object();

    if (const auto methods = catalog.describe_.find("methods");
        methods != catalog.describe_.end() && methods->is_array()) {
        for (const auto& entry : *methods) {
            if (!entry.is_object()) continue;
            ApiMethod method;
            method.name = entry.value("name", "");
            method.access = entry.value("access", entry.value("permission", "read"));
            method.description = entry.value("description", "");
            if (method.name.empty()) continue;
            if (const auto params = entry.find("params");
                params != entry.end() && params->is_array()) {
                for (const auto& param : *params) {
                    if (!param.is_object()) continue;
                    ApiMethodParam info;
                    info.name = param.value("name", "");
                    info.type = param.value("type", "");
                    if (!info.name.empty()) method.params.push_back(std::move(info));
                }
            }
            if (const auto writeWhen = entry.find("write_when");
                writeWhen != entry.end() && writeWhen->is_array()) {
                for (const auto& trigger : *writeWhen) {
                    if (trigger.is_string() && !trigger.get<std::string>().empty()) {
                        method.writeWhen.push_back(trigger.get<std::string>());
                    }
                }
            }
            catalog.methods_.push_back(std::move(method));
        }
    }
    std::stable_sort(catalog.methods_.begin(), catalog.methods_.end(),
                     [](const ApiMethod& left, const ApiMethod& right) {
                         return left.name < right.name;
                     });

    // Generated JavaScript SDK.
    std::ostringstream sdk;
    sdk << "/* Generated by Voyabon from api::Client::describe(). Do not edit. */\n"
           "(function (global) {\n"
           "  \"use strict\";\n"
           "  const __schemas = ";
    nlohmann::json schemas = nlohmann::json::object();
    for (const auto& method : catalog.methods_) {
        nlohmann::json params = nlohmann::json::object();
        for (const auto& param : method.params) params[param.name] = param.type;
        schemas[method.name] = std::move(params);
    }
    sdk << schemas.dump() << ";\n";
    sdk << "  function __fail(code, message, extra) {\n"
           "    const error = new Error(message);\n"
           "    error.code = code;\n"
           "    if (extra) { if (extra.service_code) error.service_code = "
           "extra.service_code; if (extra.data) error.data = extra.data; }\n"
           "    return error;\n"
           "  }\n"
           "  function __check(method, params) {\n"
           "    if (params === null || typeof params !== \"object\" || "
           "Array.isArray(params)) {\n"
           "      throw __fail(\"invalid-params\", \"params for \" + method + \" "
           "must be an object\");\n"
           "    }\n"
           "    const spec = __schemas[method] || {};\n"
           "    for (const key of Object.keys(params)) {\n"
           "      if (!Object.prototype.hasOwnProperty.call(spec, key)) {\n"
           "        throw __fail(\"unknown-param\", \"unknown parameter '\" + key + "
           "\"' for \" + method, {data: {method: method, param: key, allowed: "
           "Object.keys(spec)}});\n"
           "      }\n"
           "    }\n"
           "    for (const key of Object.keys(spec)) {\n"
           "      if (!Object.prototype.hasOwnProperty.call(params, key) || "
           "params[key] === undefined) continue;\n"
           "      const value = params[key];\n"
           "      const type = spec[key];\n"
           "      let valid = true;\n"
           "      if (type === \"string\") valid = typeof value === \"string\";\n"
           "      else if (type === \"boolean\") valid = typeof value === "
           "\"boolean\";\n"
           "      else if (type === \"integer\") valid = typeof value === \"number\" "
           "&& Number.isInteger(value);\n"
           "      else if (type === \"number\") valid = typeof value === \"number\" "
           "&& Number.isFinite(value);\n"
           "      else if (type === \"array\") valid = Array.isArray(value);\n"
           "      else if (type === \"object\") valid = value !== null && typeof "
           "value === \"object\" && !Array.isArray(value);\n"
           "      else if (type) valid = value !== null && typeof value === "
           "\"object\" && !Array.isArray(value);\n"
           "      if (!valid) throw __fail(\"invalid-param\", \"parameter '\" + key + "
           "\"' for \" + method + \" must be \" + type, {data: {method: method, "
           "param: key, expected: type}});\n"
           "    }\n"
           "    return params;\n"
           "  }\n"
           "  function __call(method, params) {\n"
           "    if (typeof __voyabon_host !== \"function\") throw __fail("
           "\"runtime-unavailable\", \"code-mode host bridge is not available\");\n"
           "    if (params === undefined) params = {}; else params = "
           "__check(method, params);\n"
           "    const raw = __voyabon_host(method, JSON.stringify(params));\n"
           "    let envelope;\n"
           "    try { envelope = JSON.parse(raw); } catch (error) { throw __fail("
           "\"protocol-error\", \"invalid host response for \" + method); }\n"
           "    if (!envelope || envelope.ok !== true) {\n"
           "      const details = (envelope && envelope.error) || {};\n"
           "      const code = details.service_code || details.code || "
           "\"host-error\";\n"
           "      const message = (details.message || \"host call failed\") + \" [\" "
           "+ code + \"]\";\n"
           "      throw __fail(code, method + \": \" + message, details);\n"
           "    }\n"
           "    return envelope.value;\n"
           "  }\n"
           "  const voyabon = Object.create(null);\n";
    for (const auto& method : catalog.methods_) {
        const auto dot = method.name.find('.');
        if (dot == std::string::npos || dot == 0 || dot + 1 >= method.name.size()) continue;
        const std::string ns = method.name.substr(0, dot);
        const std::string fn = method.name.substr(dot + 1);
        const std::string nsRef = jsMember("voyabon", ns);
        const std::string assign = jsMember(nsRef, fn);
        sdk << "  if (!" << nsRef << ") " << nsRef << " = Object.create(null);\n";
        sdk << "  " << assign << " = function (params) { return __call("
            << jsString(method.name) << ", params); };\n";
    }
    sdk << "  for (const key of Object.keys(voyabon)) Object.freeze(voyabon[key]);\n"
           "  global.voyabon = Object.freeze(voyabon);\n"
           "})(globalThis);\n";
    catalog.sdkSource_ = sdk.str();

    // Generated TypeScript declarations.
    std::map<std::string, std::vector<const ApiMethod*>> namespaces;
    for (const auto& method : catalog.methods_) {
        const auto dot = method.name.find('.');
        if (dot == std::string::npos || dot + 1 >= method.name.size()) continue;
        namespaces[method.name.substr(0, dot)].push_back(&method);
    }
    std::ostringstream ts;
    ts << "// Generated by Voyabon from api::Client::describe(). Do not edit.\n"
          "// Parameter objects are optional; the service validates required fields.\n"
          "export interface VoyabonSdk {\n";
    for (const auto& [ns, methods] : namespaces) {
        ts << "  " << (isIdentifier(ns) ? ns : jsString(ns)) << ": {\n";
        for (const auto* method : methods) {
            const std::string fn = method->name.substr(method->name.find('.') + 1);
            ts << "    /** " << method->description << " (access: " << method->access;
            if (!method->writeWhen.empty()) {
                ts << "; writes when: ";
                for (std::size_t i = 0; i < method->writeWhen.size(); ++i) {
                    if (i != 0) ts << ", ";
                    ts << method->writeWhen[i];
                }
            }
            ts << ") */\n";
            ts << "    " << (isIdentifier(fn) ? fn : jsString(fn)) << "(params?: {";
            bool first = true;
            for (const auto& param : method->params) {
                if (!first) ts << "; ";
                first = false;
                ts << tsProperty(param.name) << ": " << tsType(param.type);
            }
            ts << "}): unknown;\n";
        }
        ts << "  };\n";
    }
    ts << "}\n\nexport declare const voyabon: VoyabonSdk;\n";
    catalog.typescript_ = ts.str();
    return catalog;
}

nlohmann::json Catalog::search(const SearchOptions& options) const {
    std::vector<std::string> facets;
    std::string facetError;
    if (!normalizeFacets(options.kinds, facets, facetError)) {
        return nlohmann::json{{"error", facetError}};
    }
    const std::size_t limit = std::clamp<std::size_t>(options.limit, 1, kMaxSearchLimit);
    const std::string query = lowerAscii(trim(options.query));
    const auto tokens = tokenize(query);

    auto scoreFor = [&](const std::string& haystack, std::size_t weight) {
        if (query.empty()) return weight;
        std::size_t score = 0;
        for (const auto& token : tokens) score += countOccurrences(haystack, token) * weight;
        return score;
    };

    std::vector<ScoredResult> results;

    if (std::find(facets.begin(), facets.end(), kFacetMethods) != facets.end()) {
        for (const auto& method : methods_) {
            const std::string name = lowerAscii(method.name);
            const std::string description = lowerAscii(method.description);
            std::string paramText;
            for (const auto& param : method.params) {
                paramText += " " + lowerAscii(param.name) + " " + lowerAscii(param.type);
            }
            std::size_t score = scoreFor(name, 4) + scoreFor(description, 2) +
                                scoreFor(paramText, 1);
            if (score == 0) continue;
            nlohmann::json params = nlohmann::json::array();
            for (const auto& param : method.params) {
                params.push_back(nlohmann::json{{"name", param.name}, {"type", param.type}});
            }
            nlohmann::json hit{{"kind", "method"},
                               {"name", method.name},
                               {"access", method.access},
                               {"description", method.description},
                               {"params", std::move(params)},
                               {"score", score}};
            if (!method.writeWhen.empty()) hit["write_when"] = method.writeWhen;
            results.push_back(ScoredResult{0, score, std::move(hit)});
        }
    }

    if (std::find(facets.begin(), facets.end(), kFacetSchemas) != facets.end()) {
        if (const auto defs = describe_.find("$defs");
            defs != describe_.end() && defs->is_object()) {
            for (const auto& [name, schema] : defs->items()) {
                const std::string haystack = lowerAscii(name) + " " +
                                             lowerAscii(schema.value("description", "")) + " " +
                                             lowerAscii(schemaProperties(schema));
                const std::size_t score = scoreFor(haystack, 2);
                if (score == 0) continue;
                nlohmann::json properties = nlohmann::json::array();
                if (schema.is_object()) {
                    if (const auto props = schema.find("properties");
                        props != schema.end() && props->is_object()) {
                        for (const auto& [key, unused] : props->items()) {
                            (void)unused;
                            properties.push_back(key);
                        }
                    }
                }
                nlohmann::json payload{{"kind", "schema"},
                                       {"name", name},
                                       {"description", schema.value("description", "")},
                                       {"properties", std::move(properties)},
                                       {"score", score}};
                const std::string serialized = schema.dump();
                if (serialized.size() <= 16 * 1024) payload["schema"] = schema;
                results.push_back(ScoredResult{1, score, std::move(payload)});
            }
        }
    }

    if (std::find(facets.begin(), facets.end(), kFacetDocs) != facets.end() &&
        !query.empty() && !options.docsRoot.empty()) {
        std::vector<fs::path> files;
        collectDocs(options.docsRoot, files);
        const fs::path root = options.docsRoot;
        for (const auto& file : files) {
            bool exceeded = false;
            const std::string text = readFileCapped(file, kMaxDocBytes, exceeded);
            if (exceeded || text.empty()) continue;
            const std::string relative =
                fs::relative(file, root).generic_string();
            std::istringstream lines(text);
            std::string line;
            std::size_t lineNumber = 0;
            std::size_t emitted = 0;
            while (std::getline(lines, line) && emitted < 3) {
                ++lineNumber;
                if (line.size() > kMaxSnippetLineBytes) line.resize(kMaxSnippetLineBytes);
                const std::string trimmed = collapseWhitespace(line);
                if (trimmed.empty()) continue;
                const std::string haystack = lowerAscii(trimmed);
                std::size_t score = 0;
                if (query.empty()) {
                    score = trimmed.starts_with("#") ? 3 : 1;
                } else {
                    for (const auto& token : tokens) {
                        if (haystack.find(token) != std::string::npos) ++score;
                    }
                    if (score == 0) continue;
                    if (haystack.find(query) != std::string::npos) score += 2;
                }
                results.push_back(ScoredResult{
                    2,
                    score,
                    nlohmann::json{{"kind", "docs"},
                                   {"path", relative},
                                   {"line", lineNumber},
                                   {"text", truncateUtf8(trimmed, kMaxSnippetBytes)},
                                   {"score", score}}});
                ++emitted;
            }
        }
    }

    std::stable_sort(results.begin(), results.end(),
                     [](const ScoredResult& left, const ScoredResult& right) {
                         if (left.score != right.score) return left.score > right.score;
                         if (left.facet != right.facet) return left.facet < right.facet;
                         const std::string leftKey =
                             left.payload.contains("name")
                                 ? left.payload.at("name").get<std::string>()
                                 : left.payload.value("path", "") + ":" +
                                       std::to_string(left.payload.value("line", 0));
                         const std::string rightKey =
                             right.payload.contains("name")
                                 ? right.payload.at("name").get<std::string>()
                                 : right.payload.value("path", "") + ":" +
                                       std::to_string(right.payload.value("line", 0));
                         return leftKey < rightKey;
                     });

    nlohmann::json hits = nlohmann::json::array();
    for (std::size_t index = 0; index < results.size() && hits.size() < limit; ++index) {
        hits.push_back(std::move(results[index].payload));
    }

    nlohmann::json kindsJson = nlohmann::json::array();
    for (const auto& facet : facets) kindsJson.push_back(facet);
    return nlohmann::json{{"query", options.query},
                          {"kinds", std::move(kindsJson)},
                          {"count", hits.size()},
                          {"results", std::move(hits)}};
}

}  // namespace voyabon::code
