// voyabon-duel - shared project session loading (D-07).
#include "voyabon/project_session.hpp"

#include "voyabon/campaign.hpp"
#include "voyabon/loader.hpp"

namespace voyabon::duel {

ProjectSession loadProjectSession(const std::filesystem::path& path) {
    ProjectSession session;

    auto loadResult = core::loadProject(path);
    session.coreErrors = loadResult.errors;
    session.coreValid = loadResult.valid;
    if (!session.coreValid) {
        session.errors = session.coreErrors;
        return session;
    }
    session.project = *loadResult.project;

    const auto duelPath = path / "duel.json";
    if (std::filesystem::exists(duelPath)) {
        session.hasDuel = true;
        auto duelResult = loadDuelConfig(duelPath, *session.project);
        session.duelErrors = duelResult.errors;
        session.duelValid = duelResult.valid;
        session.config = duelResult.config;
    }

    const auto campaignPath = path / "campaign.json";
    if (std::filesystem::exists(campaignPath)) {
        session.hasCampaign = true;
        auto campaignResult = loadCampaignFile(path, *session.project);
        session.campaignErrors = campaignResult.errors;
        session.campaignValid = campaignResult.valid;
        session.campaign = campaignResult.campaign;
    }

    session.errors = session.coreErrors;
    session.errors.insert(session.errors.end(), session.duelErrors.begin(),
                          session.duelErrors.end());
    session.errors.insert(session.errors.end(), session.campaignErrors.begin(),
                          session.campaignErrors.end());
    session.valid = session.coreValid && session.duelValid && session.campaignValid;
    return session;
}

}  // namespace voyabon::duel
