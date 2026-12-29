#include "PulseGraphLayer.h"

#include <Geode/ui/Notification.hpp>
#include <cocos2d.h>
#include <cstdio>

namespace gdPulse {

static const cocos2d::ccColor4F kPalette[] = {
    {1.00f, 0.30f, 0.30f, 0.95f},  // red
    {0.30f, 0.85f, 0.95f, 0.95f},  // cyan
    {0.95f, 0.90f, 0.40f, 0.95f},  // yellow
    {0.40f, 0.85f, 0.50f, 0.95f},  // green
    {0.95f, 0.60f, 0.25f, 0.95f},  // orange
    {0.40f, 0.55f, 0.95f, 0.95f},  // blue
    {0.95f, 0.55f, 0.85f, 0.95f},  // pink
    {0.85f, 0.85f, 0.95f, 0.95f},  // white-ish
};
static constexpr int kPaletteSize = sizeof(kPalette) / sizeof(kPalette[0]);

PulseGraphLayer* PulseGraphLayer::create(const PulseSessionData& s) {
    auto p = new PulseGraphLayer();
    if (p && p->init(s)) {
        p->autorelease();
        return p;
    }
    CC_SAFE_DELETE(p);
    return nullptr;
}

bool PulseGraphLayer::init(const PulseSessionData& s) {
    if (!CCLayer::init()) return false;
    m_data = s;

    auto winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();

    // Background
    auto bg = cocos2d::CCLayerColor::create({20, 20, 30, 255}, winSize.width, winSize.height);
    bg->setZOrder(-10);
    this->addChild(bg);

    // Title
    char title[256];
    std::snprintf(title, sizeof(title),
                  "%s — %d attempts",
                  s.levelName.empty() ? "?" : s.levelName.c_str(),
                  (int)s.attempts.size());
    auto titleLbl = cocos2d::CCLabelBMFont::create(title, "bigFont.fnt");
    titleLbl->setScale(0.5f);
    titleLbl->setPosition({winSize.width / 2, winSize.height - 24});
    this->addChild(titleLbl);

    // Back button
    auto backMenu = cocos2d::CCMenu::create();
    auto backBtn = cocos2d::CCMenuItemSpriteExtra::create(
        cocos2d::CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png"),
        this,
        menu_selector(PulseGraphLayer::onBack)
    );
    backBtn->setPosition({24, winSize.height - 24});
    backMenu->addChild(backBtn);
    backMenu->setPosition({0, 0});
    this->addChild(backMenu);

    // Aggregate stats top-right
    char stats[256];
    double avg = s.bpmCountAll > 0 ? (double)s.bpmSumAll / s.bpmCountAll : 0;
    std::snprintf(stats, sizeof(stats),
                  "best %d%%   max %d bpm   avg %.0f",
                  s.bestPercent, s.bpmOverallMax, avg);
    auto statsLbl = cocos2d::CCLabelBMFont::create(stats, "goldFont.fnt");
    statsLbl->setScale(0.5f);
    statsLbl->setAnchorPoint({1, 0.5f});
    statsLbl->setPosition({winSize.width - 16, winSize.height - 24});
    this->addChild(statsLbl);

    draw();
    return true;
}

void PulseGraphLayer::onBack(cocos2d::CCObject*) {
    auto scene = cocos2d::CCScene::create();
    auto layer = cocos2d::CCLayer::create();
    scene->addChild(layer);
    auto trans = cocos2d::CCTransitionFade::create(0.25f, scene);
    cocos2d::CCDirector::sharedDirector()->replaceScene(trans);
}

void PulseGraphLayer::draw() {
    auto winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();

    // Plot area
    float padL = 50.f, padR = 20.f, padT = 60.f, padB = 40.f;
    float x0 = padL;
    float y0 = padB;
    float w = winSize.width - padL - padR;
    float h = winSize.height - padT - padB;

    auto drawNode = cocos2d::CCDrawNode::create();
    this->addChild(drawNode);

    // Determine BPM range across all attempts
    int bpmMin = 60, bpmMax = 180;
    for (auto& a : m_data.attempts) {
        for (auto& sm : a.samples) {
            if (sm.bpm <= 0) continue;
            if (sm.bpm < bpmMin) bpmMin = sm.bpm;
            if (sm.bpm > bpmMax) bpmMax = sm.bpm;
        }
    }
    if (bpmMin > 50) bpmMin -= 10;
    bpmMax += 10;
    if (bpmMax <= bpmMin) bpmMax = bpmMin + 20;

    auto project = [&](float pct, int bpm) -> cocos2d::CCPoint {
        float u = pct / 100.f;                       // 0..1 along X
        float v = (bpm - bpmMin) / float(bpmMax - bpmMin);  // 0..1 along Y
        return {x0 + u * w, y0 + v * h};
    };

    // Axes (axes colors are slightly muted)
    cocos2d::ccColor4F axis{0.5f, 0.5f, 0.6f, 1.f};
    drawNode->drawSegment({x0, y0}, {x0 + w, y0}, 1.f, axis);
    drawNode->drawSegment({x0, y0}, {x0, y0 + h}, 1.f, axis);

    // Vertical grid lines at 0/25/50/75/100% + horizontal at every 20 bpm
    cocos2d::ccColor4F grid{0.25f, 0.25f, 0.30f, 1.f};
    for (int p : {0, 25, 50, 75, 100}) {
        float u = p / 100.f;
        cocos2d::CCPoint a = {x0 + u * w, y0};
        cocos2d::CCPoint b = {x0 + u * w, y0 + h};
        drawNode->drawSegment(a, b, 0.5f, grid);
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%d%%", p);
        auto lbl = cocos2d::CCLabelBMFont::create(buf, "chatFont.fnt");
        lbl->setScale(0.5f);
        lbl->setAnchorPoint({0.5f, 1});
        lbl->setPosition({a.x, y0 - 4});
        this->addChild(lbl);
    }
    for (int bpmY = ((bpmMin + 9) / 10) * 10; bpmY <= bpmMax; bpmY += 20) {
        float v = (bpmY - bpmMin) / float(bpmMax - bpmMin);
        cocos2d::CCPoint a = {x0, y0 + v * h};
        cocos2d::CCPoint b = {x0 + w, y0 + v * h};
        drawNode->drawSegment(a, b, 0.5f, grid);
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%d", bpmY);
        auto lbl = cocos2d::CCLabelBMFont::create(buf, "chatFont.fnt");
        lbl->setScale(0.5f);
        lbl->setAnchorPoint({1, 0.5f});
        lbl->setPosition({x0 - 6, a.y});
        this->addChild(lbl);
    }

    // Each attempt = one polyline + small dots
    for (size_t ai = 0; ai < m_data.attempts.size(); ++ai) {
        const auto& a = m_data.attempts[ai];
        auto col = kPalette[ai % kPaletteSize];

        std::vector<cocos2d::CCPoint> pts;
        pts.reserve(a.samples.size());
        for (auto& sm : a.samples) {
            if (sm.bpm <= 0) continue;
            pts.push_back(project(sm.percent, sm.bpm));
        }
        if (pts.size() < 2) {
            // single-point fallback: draw a dot only
            if (!pts.empty()) {
                drawNode->drawDot(pts[0], 3.5f, col);
            }
            continue;
        }
        for (size_t i = 1; i < pts.size(); ++i) {
            drawNode->drawSegment(pts[i - 1], pts[i], 1.6f, col);
        }
        for (auto& p : pts) drawNode->drawDot(p, 2.0f, col);
    }

    // Legend (bottom-left): one entry per attempt
    float lx = padL, ly = padB - 18;
    for (size_t ai = 0; ai < m_data.attempts.size(); ++ai) {
        const auto& a = m_data.attempts[ai];
        auto col = kPalette[ai % kPaletteSize];

        cocos2d::ccColor4F c4{col.r, col.g, col.b, col.a};
        drawNode->drawSegment({lx, ly}, {lx + 14, ly}, 2.f, c4);
        drawNode->drawDot({lx + 7, ly}, 3.f, c4);

        char buf[64];
        if (a.completed) {
            std::snprintf(buf, sizeof(buf), "#%d 100%%  max %d", (int)(ai + 1), a.bpmMax);
        } else {
            std::snprintf(buf, sizeof(buf), "#%d %d%%  max %d", (int)(ai + 1), a.percent, a.bpmMax);
        }
        auto lbl = cocos2d::CCLabelBMFont::create(buf, "chatFont.fnt");
        lbl->setScale(0.45f);
        lbl->setAnchorPoint({0, 0.5f});
        lbl->setPosition({lx + 20, ly});
        this->addChild(lbl);

        // Use a small fixed line-height per row to avoid overlap on many attempts
        lx += 130;
        if (lx > winSize.width - 150) {
            lx = padL;
            ly -= 16;
        }
    }
}

}  // namespace gdPulse
