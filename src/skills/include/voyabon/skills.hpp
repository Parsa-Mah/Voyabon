// voyabon-skills - Agent Skills discovery, parsing, and validation (P5.5).
//
// A skill is a directory under a skills root:
//
//   skills/card-design/
//     SKILL.md              # YAML frontmatter + Markdown instructions
//     references/*.md       # optional progressive-disclosure notes
//     scripts/*             # optional deterministic helpers (never auto-run)
//
// Skills are read-only teaching content. They never grant authority, mutate
// project state, or bypass the service/token scopes; `allowed-tools` is a hint
// that the MCP surface exposes, not an enforcement mechanism.
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace voyabon::skills {

inline constexpr std::size_t kMaxSkillBytes = 256 * 1024;
inline constexpr std::size_t kMaxReferenceBytes = 128 * 1024;
inline constexpr std::size_t kMaxReferences = 32;

/// One optional reference document shipped beside a SKILL.md.
struct SkillReference {
    std::string name;         // file name, for example "checklist.md"
    std::string title;        // first Markdown heading, or the file stem
    std::string relativePath; // "references/checklist.md"
    std::uint64_t bytes = 0;

    nlohmann::json toJSON() const;
};

/// One parsed skill.
struct Skill {
    std::string name;
    std::string description;
    std::string license;
    std::string compatibility;
    std::vector<std::string> allowedTools;
    std::string body;
    std::string source; // project, docs, explicit, cwd, or install
    std::filesystem::path directory;
    std::vector<SkillReference> references;

    /// Metadata only by default; `includeBody` adds the Markdown body.
    nlohmann::json toJSON(bool includeBody = false) const;
};

/// Structured skill error (never thrown across the library boundary).
struct SkillError {
    std::string code;
    std::string message;
    std::filesystem::path path;

    nlohmann::json toJSON() const;
};

/// A directory that contains skill directories (`<root>/<name>/SKILL.md`).
struct SkillRoot {
    std::filesystem::path path;
    std::string label; // project, docs, explicit, cwd, or install
};

/// Load and validate every skill visible through `roots`. Earlier roots win
/// when two roots define the same skill name, so a project skill can override
/// a shipped skill. Names are returned in lexicographic order.
class Catalog {
public:
    static std::expected<Catalog, SkillError> load(const std::vector<SkillRoot>& roots);

    const std::vector<Skill>& skills() const { return skills_; }
    const Skill* find(const std::string& name) const;

    /// Read one `references/<name>` document after containment and size checks.
    std::expected<std::string, SkillError> readReference(const std::string& name,
                                                         const std::string& reference) const;

    nlohmann::json toJSON(bool includeBodies = false) const;

private:
    std::vector<Skill> skills_;
};

/// Project, docs, current-directory, and installed skill roots (deduplicated).
std::vector<SkillRoot> defaultRoots(const std::filesystem::path& projectPath,
                                    const std::filesystem::path& docsRoot = {});

/// Best-effort `<exe-dir>/../share/doc/voyabon/skills` location.
std::filesystem::path installedSkillsRoot();

} // namespace voyabon::skills
