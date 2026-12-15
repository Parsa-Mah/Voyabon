// voyabon-skills - Agent Skills parsing/discovery tests (P5.5).
#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

#include "voyabon/skills.hpp"

namespace {

namespace fs = std::filesystem;
using voyabon::skills::Catalog;
using voyabon::skills::SkillRoot;

static int testCounter = 0;

fs::path uniqueRootDir(const std::string& tag) {
    return fs::temp_directory_path() /
           ("voyabon-skills-test-" + std::to_string(++testCounter) + "-" + tag);
}

void writeFile(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out << content;
}

std::string skillText(const std::string& name, const std::string& description,
                      const std::string& body = "# Instructions\n\nDo the task.\n") {
    return "---\nname: " + name + "\ndescription: " + description +
           "\nlicense: MIT\nallowed-tools: check_project get_skill\n---\n" + body;
}

fs::path makeSkillRoot(const std::string& tag) { return uniqueRootDir(tag); }

TEST(Skills, LoadsShippedCatalog) {
    const fs::path root = fs::path(VOYABON_SOURCE_DIR) / "skills";
    auto catalog = Catalog::load({SkillRoot{root, "repo"}});
    ASSERT_TRUE(catalog.has_value()) << catalog.error().message;

    const auto& skills = catalog->skills();
    ASSERT_EQ(skills.size(), 5u);
    std::vector<std::string> names;
    for (const auto& skill : skills) {
        names.push_back(skill.name);
        EXPECT_FALSE(skill.description.empty());
        EXPECT_FALSE(skill.body.empty());
        EXPECT_EQ(skill.source, "repo");
        EXPECT_TRUE(fs::is_directory(skill.directory));
    }
    EXPECT_TRUE(std::is_sorted(names.begin(), names.end()));
    EXPECT_NE(std::find(names.begin(), names.end(), "card-design"), names.end());
    EXPECT_NE(std::find(names.begin(), names.end(), "deck-tuning"), names.end());
    EXPECT_NE(std::find(names.begin(), names.end(), "replay-debugging"), names.end());
    EXPECT_NE(std::find(names.begin(), names.end(), "project-conventions"), names.end());
    EXPECT_NE(std::find(names.begin(), names.end(), "architecture-review"), names.end());
}

TEST(Skills, MetadataBodiesAndReferences) {
    auto catalog = Catalog::load({SkillRoot{fs::path(VOYABON_SOURCE_DIR) / "skills", "repo"}});
    ASSERT_TRUE(catalog.has_value()) << catalog.error().message;

    const auto* cardDesign = catalog->find("card-design");
    ASSERT_NE(cardDesign, nullptr);
    EXPECT_NE(std::find(cardDesign->allowedTools.begin(), cardDesign->allowedTools.end(),
                        "create_card"),
              cardDesign->allowedTools.end());
    EXPECT_NE(cardDesign->body.find("Hard constraints"), std::string::npos);
    ASSERT_EQ(cardDesign->references.size(), 1u);
    EXPECT_EQ(cardDesign->references.front().name, "cardforge-baseline.md");

    auto reference = catalog->readReference("card-design", "cardforge-baseline.md");
    ASSERT_TRUE(reference.has_value()) << reference.error().message;
    EXPECT_NE(reference->find("CardForge showcase baseline"), std::string::npos);

    const auto json = cardDesign->toJSON(true);
    EXPECT_EQ(json["name"], "card-design");
    EXPECT_TRUE(json.contains("body"));
    EXPECT_EQ(json["uri"], "voyabon://skills/card-design");
    EXPECT_EQ(json["references"].at(0)["uri"],
              "voyabon://skills/card-design/references/cardforge-baseline.md");
}

TEST(Skills, RejectsMissingFrontmatter) {
    const fs::path root = makeSkillRoot("missing-frontmatter");
    writeFile(root / "broken" / "SKILL.md", "# No frontmatter\n");

    auto catalog = Catalog::load({SkillRoot{root, "test"}});
    ASSERT_FALSE(catalog.has_value());
    EXPECT_EQ(catalog.error().code, "skill-frontmatter-invalid");
}

TEST(Skills, RejectsNameDirectoryMismatch) {
    const fs::path root = makeSkillRoot("name-mismatch");
    writeFile(root / "wrong" / "SKILL.md", skillText("right", "Mismatched name."));

    auto catalog = Catalog::load({SkillRoot{root, "test"}});
    ASSERT_FALSE(catalog.has_value());
    EXPECT_EQ(catalog.error().code, "skill-name-invalid");
}

TEST(Skills, EarlierRootWins) {
    const fs::path first = makeSkillRoot("override-first");
    const fs::path second = makeSkillRoot("override-second");
    writeFile(first / "shared" / "SKILL.md",
              skillText("shared", "First root.", "# First body\n"));
    writeFile(second / "shared" / "SKILL.md",
              skillText("shared", "Second root.", "# Second body\n"));

    auto catalog =
        Catalog::load({SkillRoot{first, "project"}, SkillRoot{second, "docs"}});
    ASSERT_TRUE(catalog.has_value()) << catalog.error().message;
    ASSERT_EQ(catalog->skills().size(), 1u);
    EXPECT_EQ(catalog->find("shared")->description, "First root.");
    EXPECT_NE(catalog->find("shared")->body.find("First body"), std::string::npos);
}

TEST(Skills, RejectsReferenceTraversal) {
    const fs::path root = makeSkillRoot("reference-traversal");
    const fs::path directory = root / "safe";
    writeFile(directory / "SKILL.md", skillText("safe", "Safe skill."));
    writeFile(directory / "references" / "checklist.md", "# Checklist\n\n- one\n");

    auto catalog = Catalog::load({SkillRoot{root, "test"}});
    ASSERT_TRUE(catalog.has_value()) << catalog.error().message;
    auto reference = catalog->readReference("safe", "../SKILL.md");
    ASSERT_FALSE(reference.has_value());
    EXPECT_EQ(reference.error().code, "skill-reference-invalid");
    auto unknown = catalog->readReference("safe", "missing.md");
    ASSERT_FALSE(unknown.has_value());
    EXPECT_EQ(unknown.error().code, "skill-reference-not-found");
}

TEST(Skills, RejectsOversizedSkill) {
    const fs::path root = makeSkillRoot("oversized");
    const std::string padding(voyabon::skills::kMaxSkillBytes + 1, 'x');
    writeFile(root / "big" / "SKILL.md", skillText("big", "Big skill.", padding));

    auto catalog = Catalog::load({SkillRoot{root, "test"}});
    ASSERT_FALSE(catalog.has_value());
    EXPECT_EQ(catalog.error().code, "skill-too-large");
}

TEST(Skills, ParsesBlockDescriptionAndToolList) {
    const fs::path root = makeSkillRoot("block-description");
    writeFile(root / "block" / "SKILL.md",
              "---\n"
              "name: block\n"
              "description: >\n"
              "  A folded description\n"
              "  across two lines.\n"
              "allowed-tools: [check_project, run_simulation]\n"
              "---\n"
              "# Body\n");

    auto catalog = Catalog::load({SkillRoot{root, "test"}});
    ASSERT_TRUE(catalog.has_value()) << catalog.error().message;
    const auto* skill = catalog->find("block");
    ASSERT_NE(skill, nullptr);
    EXPECT_NE(skill->description.find("across two lines"), std::string::npos);
    ASSERT_EQ(skill->allowedTools.size(), 2u);
    EXPECT_EQ(skill->allowedTools[0], "check_project");
    EXPECT_EQ(skill->allowedTools[1], "run_simulation");
}

#if !defined(_WIN32)
TEST(Skills, RejectsSymlinkedDirectoriesAndReferences) {
    const fs::path root = makeSkillRoot("symlink-skill");
    const fs::path outside = makeSkillRoot("symlink-outside");
    writeFile(outside / "linked" / "SKILL.md", skillText("linked", "Linked skill."));
    std::error_code error;
    fs::create_directories(root, error);
    ASSERT_FALSE(error) << error.message();
    fs::create_directory_symlink(outside / "linked", root / "linked", error);
    ASSERT_FALSE(error) << error.message();

    auto linkedCatalog = Catalog::load({SkillRoot{root, "test"}});
    ASSERT_FALSE(linkedCatalog.has_value());
    EXPECT_EQ(linkedCatalog.error().code, "skill-path-invalid");
    fs::remove_all(outside, error);
    fs::remove_all(root, error);

    const fs::path referenceRoot = makeSkillRoot("symlink-reference");
    const fs::path outsideReference = makeSkillRoot("symlink-reference-outside");
    writeFile(referenceRoot / "safe" / "SKILL.md", skillText("safe", "Safe skill."));
    writeFile(referenceRoot / "safe" / "references" / "ok.md", "# Ok\n");
    writeFile(outsideReference / "escaped.md", "# Escaped\n");
    fs::create_symlink(outsideReference / "escaped.md",
                       referenceRoot / "safe" / "references" / "escaped.md", error);
    ASSERT_FALSE(error) << error.message();

    auto referenceCatalog = Catalog::load({SkillRoot{referenceRoot, "test"}});
    ASSERT_FALSE(referenceCatalog.has_value());
    EXPECT_EQ(referenceCatalog.error().code, "skill-path-invalid");
    fs::remove_all(outsideReference, error);
    fs::remove_all(referenceRoot, error);
}
#endif

} // namespace
