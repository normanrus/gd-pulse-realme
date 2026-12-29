#pragma once

#include <cocos2d.h>

namespace gdPulse {

// Top-right HUD showing current BPM. Owned by PlayLayer (parent-child).
class PulseHUD : public cocos2d::CCNode {
public:
    static PulseHUD* create();
    bool init() override;
    void update(float dt) override;

private:
    cocos2d::CCLabelBMFont* m_bpmLabel = nullptr;  // bigFont, the number
    cocos2d::CCLabelBMFont* m_statusLabel = nullptr;  // "no signal" / blank
    cocos2d::CCNode* m_heart = nullptr;  // tinted 12x12 square (heart stand-in)

    float m_dotAccum = 0.f;
    bool m_dotVisible = true;
};

}  // namespace gdPulse
