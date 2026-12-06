// voyabon-gui - runtime font cache implementation (EV-63).
#include "asset_fonts.hpp"

#include <imgui.h>

namespace voyabon::gui {

ImFont* AssetFontCache::load(const std::filesystem::path& path, int sizePixels) {
    if (path.empty() || sizePixels < 1) return nullptr;
    const std::string key = path.string() + "|" + std::to_string(sizePixels);
    auto found = entries_.find(key);
    if (found != entries_.end()) return found->second;

    ImFont* font = ImGui::GetIO().Fonts->AddFontFromFileTTF(path.string().c_str(),
                                                            static_cast<float>(sizePixels));
    if (font == nullptr) return nullptr;
    entries_.emplace(key, font);
    return font;
}

}  // namespace voyabon::gui
