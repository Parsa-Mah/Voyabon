// voyabon-gui - headless ImGui interaction coverage (Phase 3 completion).
//
// Draws the real role-workspace panels into an ImGui context with no backend,
// then drives pointer events against instrumented widgets. This exercises the
// actual panel layout and callbacks (card editor -> per-card overrides -> save)
// without opening a window, so it runs in the normal and sanitizer gates.
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include <imgui.h>
#include <nlohmann/json.hpp>

#include "asset_fonts.hpp"
#include "asset_textures.hpp"
#include "render.hpp"
#include "viewport.hpp"
#include "voyabon/api.hpp"

namespace {

namespace fs = std::filesystem;

static int testCounter = 0;

fs::path uniqueRootDir(const std::string& tag) {
    return fs::temp_directory_path() /
           ("voyabon-gui-interaction-" + std::to_string(++testCounter) + "-" + tag);
}

void writeFile(const fs::path& path, const std::string& content) {
    std::ofstream out(path);
    out << content;
}

fs::path makeProject(const std::string& tag) {
    const auto root = uniqueRootDir(tag);
    fs::create_directories(root / "cards");
    fs::create_directories(root / "decks");
    writeFile(root / "project.json", R"({ "name": "GuiInteraction", "version": "0.1.0" })");
    writeFile(root / "match_config.json", R"({ "players": 2, "max_ticks": 32 })");
    writeFile(root / "duel.json",
              R"({ "hp": 20, "starting_hand": 2, "draw_per_turn": 1,
                   "deck_ids": ["aggro", "aggro"] })");
    writeFile(root / "cards" / "spark.json",
              R"({ "id": "spark", "name": "Spark", "cost": 1,
                   "effects": [ { "type": "damage", "payload": { "amount": 2 } } ] })");
    writeFile(root / "decks" / "aggro.json",
              R"({ "id": "aggro", "cards": [ { "card": "spark", "quantity": 4 } ] })");
    return root;
}

const voyabon::core::CardDefinition* findCard(const voyabon::core::Project& project,
                                              const std::string& id) {
    for (const auto& card : project.cards) {
        if (card.id == id) return &card;
    }
    return nullptr;
}

voyabon::api::CardTemplate makeTemplate() {
    voyabon::api::CardTemplate cardTemplate;
    cardTemplate.id = "standard";
    cardTemplate.name = "Standard";
    cardTemplate.canvasWidth = 400;
    cardTemplate.canvasHeight = 560;
    cardTemplate.background = "#101820";

    voyabon::api::TemplateLayer title;
    title.id = "title";
    title.kind = voyabon::api::TemplateLayerKind::Title;
    title.rect = {16, 24, 368, 48};
    title.fontSize = 28;
    title.color = "#ffffff";
    cardTemplate.layers.push_back(title);
    return cardTemplate;
}

class GuiHarness {
public:
    explicit GuiHarness(const fs::path& root) : textures_(nullptr) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(1600.0f, 1400.0f);
        io.DeltaTime = 1.0f / 60.0f;
        io.IniFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
        io.Fonts->AddFontDefault();
        unsigned char* pixels = nullptr;
        int width = 0;
        int height = 0;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
        io.Fonts->SetTexID(static_cast<ImTextureID>(1));
        ImGui::StyleColorsDark();

        voyabon::api::Client client(root);
        auto session = client.load();
        EXPECT_TRUE(session.valid) << (session.errors.empty() ? "" : session.errors[0].message);
        EXPECT_TRUE(session.project.has_value());
        EXPECT_TRUE(session.config.has_value());
        viewport_.projectPath = root.string();
        viewport_.project = std::move(*session.project);
        viewport_.config = std::move(*session.config);
        voyabon::gui::restart(viewport_);
        voyabon::gui::setWorkspace(viewport_, voyabon::gui::Workspace::Design);

        const auto* card = findCard(*viewport_.project, "spark");
        EXPECT_NE(card, nullptr);
        if (card != nullptr) {
            viewport_.editor.begin(*card);
            viewport_.selectedCardId = card->id;
            viewport_.previewCardId = card->id;
        }

        // First frame builds the dockspace; the second gives stable item rects.
        frame();
        frame();
    }

    ~GuiHarness() {
        fonts_.clear();
        ImGui::DestroyContext();
    }

    GuiHarness(const GuiHarness&) = delete;
    GuiHarness& operator=(const GuiHarness&) = delete;

    voyabon::gui::ViewportState& viewport() { return viewport_; }

    void frame() {
        ImGui::NewFrame();
        voyabon::gui::drawViewport(viewport_, textures_, fonts_);
        ImGui::Render();
    }

    bool click(const std::string& label) {
        const auto bounds = voyabon::gui::uiItemBoundsForTest(label);
        if (!bounds.has_value()) return false;
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent((bounds->minX + bounds->maxX) * 0.5f,
                            (bounds->minY + bounds->maxY) * 0.5f);
        io.AddMouseButtonEvent(0, true);
        frame();
        io.AddMouseButtonEvent(0, false);
        frame();
        return true;
    }

private:
    voyabon::gui::ViewportState viewport_;
    voyabon::gui::AssetTextureCache textures_;
    voyabon::gui::AssetFontCache fonts_;
};

}  // namespace

TEST(GuiInteraction, CodeWorkspaceRefreshUpdatesRealModels) {
    const auto root = makeProject("code-workspace");
    writeFile(root / "cards" / "spark.dsl", "card spark\ncost nope\n");

    GuiHarness gui(root);
    voyabon::gui::setWorkspace(gui.viewport(), voyabon::gui::Workspace::Code);
    gui.frame();
    gui.frame();

    auto& code = gui.viewport().codeWorkspace;
    EXPECT_TRUE(code.hasDiagnosticsRun());
    EXPECT_EQ(code.errorCount(), 1u);
    EXPECT_FALSE(code.files().empty());

    // Fix the source on disk; the Refresh workspace button re-runs the same
    // compiler the LSP and CLI use, through the real panel callback.
    writeFile(root / "cards" / "spark.dsl", "card spark\ncost 1\n");
    const auto logSizeBeforeRefresh = code.log().size();
    ASSERT_TRUE(gui.click("Refresh workspace")) << "Refresh workspace was not drawn";
    gui.frame();
    EXPECT_GT(code.log().size(), logSizeBeforeRefresh)
        << "Refresh workspace callback did not run";
    EXPECT_EQ(code.errorCount(), 0u)
        << (code.diagnostics().empty() ? "" : code.diagnostics()[0].message);
    EXPECT_FALSE(code.log().empty());

    fs::remove_all(root);
}

TEST(GuiInteraction, CardOverrideFlowSavesThroughRealPanels) {
    const auto root = makeProject("overrides");
    voyabon::api::Client client(root);
    auto createdTemplate = client.createTemplate(makeTemplate());
    ASSERT_TRUE(createdTemplate.has_value()) << createdTemplate.error().firstMessage();

    auto fetched = client.getCard("spark");
    ASSERT_TRUE(fetched.has_value()) << fetched.error().firstMessage();
    auto card = fetched->card;
    card.visual.templateId = "standard";
    auto updated = client.updateCard(card, fetched->etag);
    ASSERT_TRUE(updated.has_value()) << updated.error().firstMessage();

    {
        GuiHarness gui(root);
        auto& editor = gui.viewport().editor;
        ASSERT_TRUE(editor.active());
        ASSERT_EQ(editor.card().visual.templateId, "standard");
        EXPECT_TRUE(editor.card().visual.overrides.empty());

        gui.frame();
        ASSERT_TRUE(gui.click("override###layer-title"))
            << "override checkbox was not drawn by the card editor";
        gui.frame();
        EXPECT_TRUE(editor.card().visual.overrides.contains("title"));
        ASSERT_TRUE(editor.visualOverride("title", "color").has_value());
        EXPECT_EQ(editor.visualOverride("title", "color")->get<std::string>(), "#ffffff");

        editor.setVisualOverride("title", "color", "#ff0000");
        gui.frame();
        ASSERT_TRUE(gui.click("Save card")) << "Save card button was not clickable";
        gui.frame();
        EXPECT_FALSE(editor.dirty());
    }

    auto saved = client.getCard("spark");
    ASSERT_TRUE(saved.has_value()) << saved.error().firstMessage();
    ASSERT_TRUE(saved->card.visual.overrides.is_object());
    ASSERT_TRUE(saved->card.visual.overrides.contains("title"));
    EXPECT_EQ(saved->card.visual.overrides["title"]["color"].get<std::string>(), "#ff0000");

    fs::remove_all(root);
}
