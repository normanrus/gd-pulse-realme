#pragma once

#include "PulseSession.h"

#include <Geode/ui/Popup.hpp>
#include <Geode/ui/ScrollLayer.hpp>

#include <vector>

namespace gdPulse {

// Popup listing stored sessions. Clicking a row opens the graph for it.
// A popup (rather than a scene) keeps the layer underneath alive, so closing
// it returns to the pause menu / level page instead of an empty scene.
class SessionListPopup : public geode::Popup {
public:
    static SessionListPopup* create(int levelID = 0);  // 0 = all levels

protected:
    bool init(int levelID);

private:
    void buildList();
    void onSession(cocos2d::CCObject* sender);

    std::vector<PulseSessionData> m_list;
    int m_targetLevelID = 0;
};

}  // namespace gdPulse
