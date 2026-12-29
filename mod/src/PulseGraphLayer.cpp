#include "PulseGraphLayer.h"

#include <Geode/cocos/draw_nodes/CCDrawNode.h>
#include <Geode/ui/Label.hpp>
#include <Geode/utils/cocos.hpp>

#include <algorithm>
#include <cstdio>
#include <vector>

using namespace geode::prelude;

namespace gdPulse {

static constexpr float kPopupWidth = 440.f;
static constexpr float kPopupHeight = 280.f;

static const cocos2d::ccColor4F kPalette[] = {
    {1.00f, 0.30f, 0.30f, 0.95f},
    {0.30f, 0.85f, 0.95f, 0.95f},
    {0.95f, 0.90f, 0.40f, 0.95f},
    {0.40f, 0.85f, 0.50f, 0.95f},
    {0.95f, 0.60f, 0.25f, 0.95f},
    {0.40f, 0.55f, 0.95f, 0.95f},
    {0.95f, 0.55f, 0.85f, 0.95f},
    {0.85f, 0.85f, 0.95f, 0.95f},
};
static constexpr int kPaletteSize = sizeof(kPalette) / sizeof(kPalette[0]);

PulseGraphPopup* PulseGraphPopup::create(const PulseSessionData& s) {
    auto ret = new PulseGraphPopup();
    if (ret->init(s)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool PulseGraphPopup::init(const PulseSessionData& s) {
    if (!Popup::init(kPopupWidth, kPopupHeight)) return false;
    m_data = s;

    this->setTitle(s.levelName.empty() ? "Session" : s.levelName);

    double avg = s.bpmCountAll > 0 ? static_cast<double>(s.bpmSumAll) / s.bpmCountAll : 0;
    char stats[128];
    std::snprintf(stats, sizeof(stats), "%d attempts   best %d%%   max %d bpm   avg %.0f",
                  static_cast<int>(s.attempts.size()), s.bestPercent,
                  s.bpmOverallMax > 0 ? s.bpmOverallMax : 0, avg);
    auto statsLbl = Label::create(stats, "chatFont.fnt");
    statsLbl->setScale(0.6f);
    statsLbl->setOpacity(180);
    m_mainLayer->addChildAtPosition(statsLbl, Anchor::Top, {0.f, -38.f});

    plot();
    return true;
}

void PulseGraphPopup::plot() {
    float padL = 40.f, padR = 20.f, padB = 46.f, padT = 58.f;
    float w = kPopupWidth - padL - padR;
    float h = kPopupHeight - padT - padB;

    auto canvas = CCNode::create();
    canvas->setContentSize({w, h});
    canvas->setAnchorPoint({0.f, 0.f});
    m_mainLayer->addChildAtPosition(canvas, Anchor::BottomLeft, {padL, padB});

    auto draw = cocos2d::CCDrawNode::create();
    canvas->addChild(draw);

    int bpmMin = 200, bpmMax = 40;
    for (auto& a : m_data.attempts) {
        for (auto& sm : a.samples) {
            if (sm.bpm <= 0) continue;
            bpmMin = std::min(bpmMin, sm.bpm);
            bpmMax = std::max(bpmMax, sm.bpm);
        }
    }
    if (bpmMin > bpmMax) { bpmMin = 60; bpmMax = 180; }
    bpmMin = std::max(0, bpmMin - 10);
    bpmMax += 10;
    if (bpmMax - bpmMin < 20) bpmMax = bpmMin + 20;

    auto project = [&](float pct, int bpm) -> cocos2d::CCPoint {
        return {pct / 100.f * w,
                static_cast<float>(bpm - bpmMin) / static_cast<float>(bpmMax - bpmMin) * h};
    };

    cocos2d::ccColor4F axis{0.8f, 0.8f, 0.9f, 0.9f};
    cocos2d::ccColor4F grid{0.6f, 0.6f, 0.7f, 0.35f};
    draw->drawSegment({0, 0}, {w, 0}, 0.75f, axis);
    draw->drawSegment({0, 0}, {0, h}, 0.75f, axis);

    for (int p : {0, 25, 50, 75, 100}) {
        float x = p / 100.f * w;
        if (p > 0) draw->drawSegment({x, 0}, {x, h}, 0.4f, grid);
        char buf[8];
        std::snprintf(buf, sizeof(buf), "%d%%", p);
        auto lbl = Label::create(buf, "chatFont.fnt");
        lbl->setScale(0.4f);
        lbl->setOpacity(150);
        lbl->setPosition({x, -10.f});
        canvas->addChild(lbl);
    }

    int step = ((bpmMax - bpmMin) / 4 / 10) * 10;
    if (step < 10) step = 10;
    for (int bpm = ((bpmMin + step - 1) / step) * step; bpm <= bpmMax; bpm += step) {
        float y = static_cast<float>(bpm - bpmMin) / static_cast<float>(bpmMax - bpmMin) * h;
        draw->drawSegment({0, y}, {w, y}, 0.4f, grid);
        char buf[8];
        std::snprintf(buf, sizeof(buf), "%d", bpm);
        auto lbl = Label::create(buf, "chatFont.fnt");
        lbl->setScale(0.4f);
        lbl->setOpacity(150);
        lbl->setAnchorPoint({1.f, 0.5f});
        lbl->setPosition({-6.f, y});
        canvas->addChild(lbl);
    }

    int drawn = 0;
    for (size_t ai = 0; ai < m_data.attempts.size(); ++ai) {
        const auto& a = m_data.attempts[ai];
        auto col = kPalette[ai % kPaletteSize];

        std::vector<cocos2d::CCPoint> pts;
        pts.reserve(a.samples.size());
        for (auto& sm : a.samples) {
            if (sm.bpm > 0) pts.push_back(project(static_cast<float>(sm.percent), sm.bpm));
        }
        if (pts.empty()) continue;
        ++drawn;

        if (pts.size() == 1) {
            draw->drawDot(pts[0], 2.5f, col);
            continue;
        }
        for (size_t i = 1; i < pts.size(); ++i) {
            draw->drawSegment(pts[i - 1], pts[i], 1.2f, col);
        }
    }

    if (drawn == 0) {
        auto none = Label::create("No heart-rate data in this session", "chatFont.fnt");
        none->setScale(0.6f);
        none->setOpacity(150);
        m_mainLayer->addChildAtPosition(none, Anchor::Center);
    }
}

}  // namespace gdPulse
