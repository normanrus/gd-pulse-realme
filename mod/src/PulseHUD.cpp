#include "PulseHUD.h"

#include "PulseClient.h"
#include <Geode/loader/Mod.hpp>
#include <cocos2d.h>
#include <cstdio>

namespace gdPulse {

static cocos2d::ccColor3B parseHex(const std::string& s, cocos2d::ccColor3B fallback) {
    if (s.size() != 7 || s[0] != '#') return fallback;
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return 10 + c - 'a';
        if (c >= 'A' && c <= 'F') return 10 + c - 'A';
        return -1;
    };
    int r = hex(s[1]) * 16 + hex(s[2]);
    int g = hex(s[3]) * 16 + hex(s[4]);
    int b = hex(s[5]) * 16 + hex(s[6]);
    if (r < 0 || g < 0 || b < 0) return fallback;
    return {static_cast<GLubyte>(r), static_cast<GLubyte>(g), static_cast<GLubyte>(b)};
}

PulseHUD* PulseHUD::create() {
    auto p = new PulseHUD();
    if (p && p->init()) {
        p->autorelease();
        return p;
    }
    CC_SAFE_DELETE(p);
    return nullptr;
}

bool PulseHUD::init() {
    if (!CCNode::init()) return false;

    auto winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();
    auto mod = geode::Mod::get();

    float fontSize = mod->getSettingValue<float>("fontSize", 22.0f);
    std::string colorHex = mod->getSettingValue<std::string>("textColor", "#FFFFFF");
    auto col = parseHex(colorHex, {255, 255, 255});

    float pad = 12.f;
    float topMargin = 14.f;

    // Heart stand-in (no asset needed; user can swap to a sprite later).
    m_heart = cocos2d::CCLayerColor::create({220, 60, 60, 255}, 14, 12);
    m_heart->setPosition({winSize.width - pad - 18, winSize.height - topMargin - 2});
    this->addChild(m_heart, 10);

    // BPM number — uses GD's built-in "bigFont" which only has digits and "%".
    m_bpmLabel = cocos2d::CCLabelBMFont::create("--", "bigFont.fnt");
    m_bpmLabel->setScale(fontSize / 30.f);
    m_bpmLabel->setColor(col);
    m_bpmLabel->setAnchorPoint({1, 1});
    m_bpmLabel->setPosition({winSize.width - pad, winSize.height - topMargin});
    this->addChild(m_bpmLabel, 10);

    // Status line below BPM ("no signal" when offline; pulsing dot when live).
    m_statusLabel = cocos2d::CCLabelBMFont::create("", "chatFont.fnt");
    m_statusLabel->setScale(0.7f);
    m_statusLabel->setColor({200, 200, 200, 255});
    m_statusLabel->setAnchorPoint({1, 0});
    m_statusLabel->setPosition({winSize.width - pad, winSize.height - topMargin - fontSize - 2});
    this->addChild(m_statusLabel, 10);

    this->scheduleUpdate();
    return true;
}

void PulseHUD::update(float /*dt*/) {
    auto& client = PulseClient::get();
    auto reading = client.latest();
    bool connected = client.connected();

    static char prev[32] = "";
    if (connected && reading.bpm > 0) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%d", reading.bpm);
        if (std::string(prev) != buf) {
            m_bpmLabel->setString(buf);
            std::snprintf(prev, sizeof(prev), "%s", buf);
        }
        // pulsing dot: cycle between "" and "." every 0.4s
        m_dotAccum += 0.016f;
        if (m_dotAccum > 0.4f) {
            m_dotAccum = 0.f;
            m_dotVisible = !m_dotVisible;
        }
        m_statusLabel->setString(m_dotVisible ? "." : "");
        m_heart->setVisible(true);
    } else {
        if (std::string(prev) != "--") {
            m_bpmLabel->setString("--");
            std::snprintf(prev, sizeof(prev), "--");
        }
        m_statusLabel->setString("no signal");
        m_heart->setVisible(false);
    }
}

}  // namespace gdPulse
