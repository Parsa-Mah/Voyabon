// voyabon-gui - project loading implementation (D-08 split).
#include "project_io.hpp"

#include <utility>

#include "voyabon/project_session.hpp"

namespace voyabon::gui {

LoadedProject loadAndValidate(const std::string& projectPath) {
    LoadedProject result;
    result.path = projectPath;
    auto session = duel::loadProjectSession(projectPath);
    result.project = std::move(session.project);
    result.config = std::move(session.config);
    result.errors = std::move(session.errors);
    result.valid = session.valid;
    return result;
}

}  // namespace voyabon::gui
