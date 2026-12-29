#pragma once

#include "PulseSession.h"
#include <cocos2d.h>

namespace gdPulse {

// Graph: X = percent (0..100), Y = bpm. Each attempt in its own color.
// Attempt indices: 0 = bright magenta, 1 = cyan, 2 = yellow, 3 = green,
// 4 = orange, 5 = blue, 6+ = gray.
class PulseGraphLayer : public cocos2d::CCLayer {
public:
    static PulseGraphLayer* create(const PulseSessionData& s);
    bool init(const PulseSessionData& s);

private:
    void draw();
    void onBack(cocos2d::CCObject*);

    PulseSessionData m_data;
};

}  // namespace gdPulse
