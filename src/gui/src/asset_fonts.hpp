// voyabon-gui - runtime font cache for card template previews (EV-63).
#pragma once

#include <filesystem>
#include <string>
#include <unordered_map>

struct ImFont;

namespace voyabon::gui {

/// Loads imported font assets into the ImGui dynamic font atlas on demand.
/// Fonts live until ImGui shutdown; the cache only memoizes lookup keys.
class AssetFontCache {
public:
    ImFont* load(const std::filesystem::path& path, int sizePixels);
    void clear() { entries_.clear(); }

private:
    std::unordered_map<std::string, ImFont*> entries_;
};

}  // namespace voyabon::gui
