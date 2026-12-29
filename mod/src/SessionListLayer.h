#pragma once

#include "PulseSession.h"

#include <Geode/ui/Popup.hpp>

#include <vector>

namespace gdPulse {

// One popup that switches between the session list and a session's graph.
// Keeping both views inside a single popup avoids stacking two FLAlertLayers,
// whose full-screen dimming layers add up to an almost black screen.
class SessionListPopup : public geode::Popup {
public:
    static SessionListPopup* create(int levelID = 0);  // 0 = all levels

protected:
    bool init(int levelID);

private:
    void showList();
    void showGraph(size_t index);
    void clearContent();
    void onSession(cocos2d::CCObject* sender);
    void onBack(cocos2d::CCObject* sender);

    std::vector<PulseSessionData> m_list;
    int m_targetLevelID = 0;
    cocos2d::CCNode* m_content = nullptr;
};

}  // namespace gdPulse
