#pragma once

#include "PulseSession.h"
#include <Geode/ui/ScrollLayer.hpp>
#include <cocos2d.h>

namespace gdPulse {

// List of recent sessions across all levels. Click an item to open the graph.
class SessionListLayer : public cocos2d::CCLayer {
public:
    static SessionListLayer* create(int levelID = 0);  // 0 = all levels
    bool init(int levelID);

private:
    void buildUI(int levelID);
    void onBack(cocos2d::CCObject*);
    void onSession(cocos2d::CCObject*);  // menu callback (per-row)
    void setSessions(std::vector<PulseSessionData> list);

    std::vector<PulseSessionData> m_list;
    cocos2d::CCMenu* m_listMenu = nullptr;
    cocos2d::CCLabelBMFont* m_titleLabel = nullptr;
    int m_targetLevelID = 0;
};

}  // namespace gdPulse
