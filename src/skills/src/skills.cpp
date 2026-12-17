#include "voyabon/skills.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <map>
#include <set>
#include <sstream>
#include <string_view>
#include <system_error>

#include "voyabon/platform.hpp"

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace voyabon::skills {

namespace fs = std::filesystem;

namespace {

constexpr std::size_t kMaxNameBytes = 64;
constexpr std::size_t kMaxDescriptionBytes = 1024;
constexpr std::size_t kMaxLicenseBytes = 256;
constexpr std::size_t kMaxAllowedTools = 32;
constexpr std::size_t kMaxAllowedToolBytes = 96;

std::string trim(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

bool isLowerAlpha(char c) { return c >= 'a' && c <= 'z'; }
bool isDigit(char c) { return c >= '0' && c <= '9'; }

bool isSkillName(const std::string& name) {
    if (name.empty() || name.size() > kMaxNameBytes) return false;
    bool previousHyphen = true;
    for (char c : name) {
        if (isLowerAlpha(c) || isDigit(c)) {
            previousHyphen = false;
            continue;
        }
        if (c == '-' && !previousHyphen) {
            previousHyphen = true;
            continue;
        }
        return false;
    }
    return !previousHyphen;
}

bool isReferenceName(const std::string& name) {
    if (name.size() < 4 || name.size() > 128) return false;
    if (name.find("..") != std::string::npos) return false;
    if (name.size() < 3 || name.compare(name.size() - 3, 3, ".md") != 0) return false;
    for (char c : name) {
        if (isLowerAlpha(c) || isDigit(c) || c == '-' || c == '_' || c == '.') continue;
        return false;
    }
    return true;
}

std::string unquote(std::string value) {
    if (value.size() >= 2) {
        const char first = value.front();
        const char last = value.back();
        if ((first == '"' && last == '"') || (first == '\'' && last == '\'')) {
            value = value.substr(1, value.size() - 2);
            if (first == '"') {
                std::string out;
                out.reserve(value.size());
                for (std::size_t i = 0; i < value.size(); ++i) {
                    if (value[i] == '\\' && i + 1 < value.size() &&
                        (value[i + 1] == '"' || value[i + 1] == '\\')) {
                        out.push_back(value[++i]);
                    } else {
                        out.push_back(value[i]);
                    }
                }
                value = std::move(out);
            }
        }
    }
    return value;
}

constexpr const char* kErrorRead = "skill-read-failed";
constexpr const char* kErrorTooLarge = "skill-too-large";
constexpr const char* kErrorFrontmatter = "skill-frontmatter-invalid";
constexpr const char* kErrorName = "skill-name-invalid";
constexpr const char* kErrorDescription = "skill-description-invalid";
constexpr const char* kErrorBody = "skill-body-invalid";
constexpr const char* kErrorReference = "skill-reference-invalid";
constexpr const char* kErrorRoot = "skill-root-invalid";
constexpr const char* kErrorPath = "skill-path-invalid";
constexpr const char* kErrorUtf8 = "skill-utf8-invalid";

bool isValidUtf8(std::string_view text) {
    std::size_t index = 0;
    while (index < text.size()) {
        const auto lead = static_cast<unsigned char>(text[index]);
        if (lead < 0x80) {
            ++index;
            continue;
        }
        std::size_t extra = 0;
        std::uint32_t codePoint = 0;
        if ((lead & 0xe0) == 0xc0) {
            extra = 1;
            codePoint = lead & 0x1f;
        } else if ((lead & 0xf0) == 0xe0) {
            extra = 2;
            codePoint = lead & 0x0f;
        } else if ((lead & 0xf8) == 0xf0) {
            extra = 3;
            codePoint = lead & 0x07;
        } else {
            return false;
        }
        if (index + extra >= text.size()) return false;
        for (std::size_t offset = 1; offset <= extra; ++offset) {
            const auto next = static_cast<unsigned char>(text[index + offset]);
            if ((next & 0xc0) != 0x80) return false;
            codePoint = (codePoint << 6) | (next & 0x3f);
        }
        if ((extra == 1 && codePoint < 0x80) || (extra == 2 && codePoint < 0x800) ||
            (extra == 3 && codePoint < 0x10000) || codePoint > 0x10ffff ||
            (codePoint >= 0xd800 && codePoint <= 0xdfff)) {
            return false;
        }
        index += extra + 1;
    }
    return true;
}

SkillError makeError(std::string code, std::string message, fs::path path) {
    return SkillError{std::move(code), std::move(message), std::move(path)};
}

bool readFileContained(const fs::path& root, const fs::path& relative, std::size_t maxBytes,
                       std::string& out, SkillError& error) {
    const fs::path path = root / relative;
    auto bytes = voyabon::platform::readFileContained(root, relative, maxBytes);
    if (!bytes.has_value()) {
        const auto& failure = bytes.error();
        if (failure.code == "too-large") {
            error = makeError(kErrorTooLarge,
                              "file exceeds " + std::to_string(maxBytes) + " bytes", path);
        } else if (failure.code == "symlink" || failure.code == "path-outside-root") {
            error = makeError(kErrorPath,
                              "skill content must not follow symlinks or escape its root", path);
        } else {
            error = makeError(kErrorRead, "cannot open file", path);
        }
        return false;
    }
    out.assign(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    if (!isValidUtf8(out)) {
        error = makeError(kErrorUtf8, "skill files must be valid UTF-8", path);
        return false;
    }
    return true;
}

void normalizeNewlines(std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\r') {
            if (i + 1 < text.size() && text[i + 1] == '\n') ++i;
            out.push_back('\n');
        } else {
            out.push_back(text[i]);
        }
    }
    text = std::move(out);
}

std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start <= text.size()) {
        const auto end = text.find('\n', start);
        if (end == std::string::npos) {
            lines.push_back(text.substr(start));
            break;
        }
        lines.push_back(text.substr(start, end - start));
        start = end + 1;
    }
    return lines;
}

bool isIndented(const std::string& line) {
    return !line.empty() && (line.front() == ' ' || line.front() == '\t');
}

std::string stripIndent(const std::string& line, std::size_t indent) {
    if (line.size() <= indent) return {};
    return line.substr(indent);
}

std::size_t indentation(const std::string& line) {
    std::size_t count = 0;
    for (char c : line) {
        if (c == ' ') {
            ++count;
        } else if (c == '\t') {
            count += 4;
        } else {
            break;
        }
    }
    return count;
}

std::vector<std::string> parseToolList(std::string value) {
    value = trim(value);
    if (value.size() >= 2 && value.front() == '[' && value.back() == ']') {
        value = value.substr(1, value.size() - 2);
    }
    std::vector<std::string> tools;
    std::string current;
    const auto flush = [&] {
        std::string tool = trim(current);
        current.clear();
        if (tool.empty()) return;
        if (std::find(tools.begin(), tools.end(), tool) == tools.end()) {
            tools.push_back(std::move(tool));
        }
    };
    for (char c : value) {
        if (c == ',' || c == ' ' || c == '\t') {
            flush();
        } else {
            current.push_back(c);
        }
    }
    flush();
    return tools;
}

std::string referenceTitle(const std::string& text, const std::string& fallback) {
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        const auto value = trim(line);
        if (value.rfind("# ", 0) == 0) return trim(value.substr(2));
    }
    return fallback;
}

std::expected<std::vector<SkillReference>, SkillError>
loadReferences(const fs::path& root, const fs::path& skillDirectoryRelative,
               const fs::path& directory) {
    std::vector<SkillReference> references;
    const fs::path referenceRoot = directory / "references";
    std::error_code ec;
    const fs::file_status rootStatus = fs::symlink_status(referenceRoot, ec);
    if (ec || rootStatus.type() == fs::file_type::not_found) return references;
    if (fs::is_symlink(rootStatus)) {
        return std::unexpected(makeError(kErrorPath,
                                         "references directory must not be a symlink",
                                         referenceRoot));
    }
    if (!fs::is_directory(rootStatus)) return references;

    std::vector<fs::path> files;
    for (const auto& entry : fs::directory_iterator(referenceRoot, ec)) {
        if (ec) {
            return std::unexpected(
                makeError(kErrorRoot, "cannot read references", referenceRoot));
        }
        std::error_code entryError;
        const fs::file_status status = fs::symlink_status(entry.path(), entryError);
        if (entryError) {
            return std::unexpected(makeError(kErrorRoot, "cannot read references", referenceRoot));
        }
        const auto name = entry.path().filename().string();
        if (fs::is_symlink(status)) {
            if (isReferenceName(name)) {
                return std::unexpected(makeError(kErrorPath,
                                                 "reference files must not be symlinks",
                                                 entry.path()));
            }
            continue;
        }
        if (!fs::is_regular_file(status) || !isReferenceName(name)) continue;
        files.push_back(entry.path().filename());
    }
    if (ec) return std::unexpected(makeError(kErrorRoot, "cannot read references", referenceRoot));
    std::sort(files.begin(), files.end());
    if (files.size() > kMaxReferences) {
        return std::unexpected(makeError(
            kErrorReference,
            "too many references (maximum " + std::to_string(kMaxReferences) + ")",
            referenceRoot));
    }

    for (const auto& file : files) {
        std::string text;
        SkillError error;
        const fs::path relative = skillDirectoryRelative / "references" / file;
        if (!readFileContained(root, relative, kMaxReferenceBytes, text, error)) {
            return std::unexpected(error);
        }
        SkillReference reference;
        reference.name = file.string();
        reference.title = referenceTitle(text, file.stem().string());
        reference.relativePath = "references/" + reference.name;
        reference.bytes = text.size();
        references.push_back(std::move(reference));
    }
    return references;
}

std::optional<SkillError> parseFrontmatter(const fs::path& path, const std::string& text,
                                          Skill& skill) {
    const auto lines = splitLines(text);
    if (lines.empty() || trim(lines.front()) != "---") {
        return makeError(kErrorFrontmatter, "SKILL.md must start with a '---' frontmatter block",
                         path);
    }

    std::size_t closing = 0;
    for (std::size_t i = 1; i < lines.size(); ++i) {
        if (trim(lines[i]) == "---") {
            closing = i;
            break;
        }
    }
    if (closing == 0) {
        return makeError(kErrorFrontmatter, "frontmatter block is not closed", path);
    }

    std::map<std::string, std::string> values;
    for (std::size_t i = 1; i < closing; ++i) {
        const std::string& line = lines[i];
        if (trim(line).empty() || trim(line).front() == '#') continue;
        if (isIndented(line)) continue; // nested metadata is ignored
        const auto colon = line.find(':');
        if (colon == std::string::npos) {
            return makeError(kErrorFrontmatter, "invalid frontmatter line: " + line, path);
        }
        const std::string key = trim(line.substr(0, colon));
        std::string value = trim(line.substr(colon + 1));
        if (key.empty()) {
            return makeError(kErrorFrontmatter, "frontmatter key is empty", path);
        }

        if (value == "|" || value == ">") {
            const bool literal = value == "|";
            std::vector<std::string> block;
            std::size_t next = i + 1;
            std::size_t minIndent = std::string::npos;
            for (; next < closing; ++next) {
                const std::string& blockLine = lines[next];
                if (trim(blockLine).empty()) {
                    block.push_back({});
                    continue;
                }
                if (!isIndented(blockLine)) break;
                minIndent = std::min(minIndent, indentation(blockLine));
                block.push_back(blockLine);
            }
            if (minIndent == std::string::npos) minIndent = 0;
            std::string joined;
            for (std::size_t b = 0; b < block.size(); ++b) {
                if (b > 0) joined.push_back(literal ? '\n' : ' ');
                joined += trim(stripIndent(block[b], minIndent));
            }
            value = trim(joined);
            i = next - 1;
        } else {
            value = unquote(std::move(value));
        }
        values[key] = value;
    }

    const auto require = [&](const char* key) -> std::optional<SkillError> {
        if (!values.contains(key) || values[key].empty()) {
            return makeError(kErrorFrontmatter,
                             std::string("frontmatter is missing '") + key + "'", path);
        }
        return std::nullopt;
    };
    if (auto error = require("name")) return error;
    if (auto error = require("description")) return error;

    skill.name = values["name"];
    skill.description = values["description"];
    skill.license = values["license"];
    skill.compatibility = values["compatibility"];
    if (values.contains("allowed-tools")) {
        skill.allowedTools = parseToolList(values["allowed-tools"]);
    }

    if (!isSkillName(skill.name)) {
        return makeError(kErrorName, "invalid skill name: " + skill.name, path);
    }
    if (skill.description.size() > kMaxDescriptionBytes) {
        return makeError(kErrorDescription,
                         "description exceeds " + std::to_string(kMaxDescriptionBytes) + " bytes",
                         path);
    }
    if (skill.license.size() > kMaxLicenseBytes ||
        skill.compatibility.size() > kMaxLicenseBytes) {
        return makeError(kErrorDescription, "license/compatibility value is too long", path);
    }
    if (skill.allowedTools.size() > kMaxAllowedTools) {
        return makeError(kErrorDescription, "too many allowed-tools entries", path);
    }
    for (const auto& tool : skill.allowedTools) {
        if (tool.size() > kMaxAllowedToolBytes) {
            return makeError(kErrorDescription, "allowed-tools entry is too long", path);
        }
    }

    std::string body;
    for (std::size_t i = closing + 1; i < lines.size(); ++i) {
        if (i > closing + 1) body.push_back('\n');
        body += lines[i];
    }
    body = trim(body);
    if (body.empty()) return makeError(kErrorBody, "SKILL.md body is empty", path);
    skill.body = std::move(body);
    return std::nullopt;
}

} // namespace

nlohmann::json SkillReference::toJSON() const {
    return nlohmann::json{
        {"name", name}, {"title", title}, {"path", relativePath}, {"bytes", bytes}};
}

nlohmann::json Skill::toJSON(bool includeBody) const {
    nlohmann::json referenceArray = nlohmann::json::array();
    for (const auto& reference : references) {
        auto entry = reference.toJSON();
        entry["uri"] = "voyabon://skills/" + name + "/" + reference.relativePath;
        referenceArray.push_back(std::move(entry));
    }

    nlohmann::json output{{"name", name},
                          {"description", description},
                          {"source", source},
                          {"uri", "voyabon://skills/" + name},
                          {"allowedTools", allowedTools},
                          {"references", std::move(referenceArray)}};
    if (!license.empty()) output["license"] = license;
    if (!compatibility.empty()) output["compatibility"] = compatibility;
    if (includeBody) output["body"] = body;
    return output;
}

nlohmann::json SkillError::toJSON() const {
    nlohmann::json output{{"code", code}, {"message", message}};
    if (!path.empty()) output["path"] = path.string();
    return output;
}

std::expected<Catalog, SkillError> Catalog::load(const std::vector<SkillRoot>& roots) {
    Catalog catalog;
    std::set<std::string> names;

    for (const auto& root : roots) {
        if (root.path.empty()) continue;
        std::error_code ec;
        const auto directory = fs::weakly_canonical(root.path, ec);
        if (ec || !fs::is_directory(directory, ec)) continue;

        std::vector<fs::path> candidates;
        for (const auto& entry : fs::directory_iterator(directory, ec)) {
            if (ec) {
                return std::unexpected(makeError(kErrorRoot, "cannot read skills root",
                                                 directory));
            }
            std::error_code entryError;
            const fs::file_status entryStatus = fs::symlink_status(entry.path(), entryError);
            if (entryError) {
                return std::unexpected(makeError(kErrorRoot, "cannot read skills root",
                                                 directory));
            }
            if (fs::is_symlink(entryStatus)) {
                return std::unexpected(makeError(kErrorPath,
                                                 "skill directories must not be symlinks",
                                                 entry.path()));
            }
            if (!fs::is_directory(entryStatus)) continue;
            const fs::path skillFile = entry.path() / "SKILL.md";
            std::error_code skillError;
            const fs::file_status skillStatus = fs::symlink_status(skillFile, skillError);
            if (skillError || skillStatus.type() == fs::file_type::not_found) continue;
            if (fs::is_symlink(skillStatus)) {
                return std::unexpected(makeError(kErrorPath,
                                                 "SKILL.md must not be a symlink", skillFile));
            }
            if (!fs::is_regular_file(skillStatus)) continue;
            candidates.push_back(entry.path());
        }
        if (ec) {
            return std::unexpected(
                makeError(kErrorRoot, "cannot read skills root", directory));
        }
        std::sort(candidates.begin(), candidates.end());

        for (const auto& candidate : candidates) {
            const std::string directoryName = candidate.filename().string();
            if (names.contains(directoryName)) continue;

            const fs::path skillDirectoryRelative = candidate.filename();
            Skill skill;
            skill.source = root.label.empty() ? "unknown" : root.label;
            skill.directory = candidate;
            std::string text;
            SkillError error;
            if (!readFileContained(directory, skillDirectoryRelative / "SKILL.md",
                                   kMaxSkillBytes, text, error)) {
                return std::unexpected(error);
            }
            normalizeNewlines(text);
            if (auto parseError = parseFrontmatter(candidate / "SKILL.md", text, skill)) {
                return std::unexpected(*parseError);
            }
            if (skill.name != directoryName) {
                return std::unexpected(makeError(
                    kErrorName,
                    "frontmatter name '" + skill.name + "' does not match directory '" +
                        directoryName + "'",
                    candidate / "SKILL.md"));
            }
            auto references = loadReferences(directory, skillDirectoryRelative, candidate);
            if (!references.has_value()) return std::unexpected(references.error());
            skill.references = std::move(*references);
            names.insert(skill.name);
            catalog.skills_.push_back(std::move(skill));
        }
    }

    std::sort(catalog.skills_.begin(), catalog.skills_.end(),
              [](const Skill& left, const Skill& right) { return left.name < right.name; });
    return catalog;
}

const Skill* Catalog::find(const std::string& name) const {
    for (const auto& skill : skills_) {
        if (skill.name == name) return &skill;
    }
    return nullptr;
}

std::expected<std::string, SkillError>
Catalog::readReference(const std::string& name, const std::string& reference) const {
    const Skill* skill = find(name);
    if (skill == nullptr) {
        return std::unexpected(makeError("skill-not-found", "skill not found: " + name, {}));
    }
    if (!isReferenceName(reference)) {
        return std::unexpected(makeError(kErrorReference, "invalid reference name", {}));
    }
    const auto known = std::find_if(
        skill->references.begin(), skill->references.end(),
        [&](const SkillReference& candidate) { return candidate.name == reference; });
    if (known == skill->references.end()) {
        return std::unexpected(
            makeError("skill-reference-not-found", "reference not found: " + reference, {}));
    }

    std::string text;
    SkillError error;
    const fs::path relative = fs::path("references") / reference;
    if (!readFileContained(skill->directory, relative, kMaxReferenceBytes, text, error)) {
        return std::unexpected(error);
    }
    return text;
}

nlohmann::json Catalog::toJSON(bool includeBodies) const {
    nlohmann::json array = nlohmann::json::array();
    for (const auto& skill : skills_) array.push_back(skill.toJSON(includeBodies));
    return nlohmann::json{{"skills", std::move(array)}, {"total", skills_.size()}};
}

std::vector<SkillRoot> defaultRoots(const fs::path& projectPath, const fs::path& docsRoot) {
    std::vector<SkillRoot> roots;
    std::set<std::string> seen;

    const auto add = [&](const fs::path& path, const std::string& label) {
        if (path.empty()) return;
        std::error_code ec;
        const auto canonical = fs::weakly_canonical(path, ec);
        if (ec || !fs::is_directory(canonical, ec)) return;
        const std::string key = canonical.string();
        if (!seen.insert(key).second) return;
        roots.push_back(SkillRoot{canonical, label});
    };

    if (!projectPath.empty()) add(projectPath / "skills", "project");
    if (!docsRoot.empty()) add(docsRoot / "skills", "docs");
    std::error_code ec;
    const auto cwd = fs::current_path(ec);
    if (!ec) add(cwd / "skills", "cwd");
    add(installedSkillsRoot(), "install");
    return roots;
}

fs::path installedSkillsRoot() {
#if defined(__linux__) || defined(__APPLE__)
    std::error_code ec;
    fs::path executable;
#if defined(__linux__)
    executable = fs::read_symlink("/proc/self/exe", ec);
#else
    // macOS has no /proc; _NSGetExecutablePath returns the current image path
    // (possibly with symlinks) and requires a caller-sized buffer.
    std::uint32_t length = 0;
    (void)_NSGetExecutablePath(nullptr, &length);
    std::string buffer(length, '\0');
    if (_NSGetExecutablePath(buffer.data(), &length) == 0) {
        executable = fs::path(buffer.c_str());
        const fs::path resolved = fs::canonical(executable, ec);
        if (!ec && !resolved.empty()) {
            executable = resolved;
        } else {
            ec.clear();  // fall back to the unresolved image path
        }
    } else {
        ec = std::make_error_code(std::errc::no_such_file_or_directory);
    }
#endif
    if (!ec && !executable.empty()) {
        return executable.parent_path().parent_path() / "share" / "doc" / "voyabon" / "skills";
    }
#endif
    return {};
}

} // namespace voyabon::skills
