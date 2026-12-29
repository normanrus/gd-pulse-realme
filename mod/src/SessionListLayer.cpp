#include "SessionListLayer.h"

#include "SessionStorage.h"

#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/CCMenuItemSpriteExtra.hpp>
#include <Geode/cocos/draw_nodes/CCDrawNode.h>
#include <Geode/ui/Label.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/utils/cocos.hpp>

#include <algorithm>
#include <cstdio>

using namespace geode::prelude;

namespace gdPulse {

// Bump when the UI changes so a report can be tied to a specific build.
constexpr const char* kBuildTag = "2026-12-29-a";

static constexpr float kWidth = 440.f;
static constexpr float kHeight = 300.f;
static constexpr float kRowHeight = 30.f;

static const cocos2d::ccColor4F kPalette[] = {
    {1.00f, 0.30f, 0.30f, 0.95f}, {0.30f, 0.85f, 0.95f, 0.95f},
    {0.95f, 0.90f, 0.40f, 0.95f}, {0.40f, 0.85f, 0.50f, 0.95f},
    {0.95f, 0.60f, 0.25f, 0.95f}, {0.40f, 0.55f, 0.95f, 0.95f},
    {0.95f, 0.55f, 0.85f, 0.95f}, {0.85f, 0.85f, 0.95f, 0.95f},
};
static constexpr int kPaletteSize = sizeof(kPalette) / sizeof(kPalette[0]);

SessionListPopup* SessionListPopup::create(int levelID) {
    auto ret = new SessionListPopup();
    if (ret->init(levelID)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool SessionListPopup::init(int levelID) {
    if (!Popup::init(kWidth, kHeight)) return false;
    m_targetLevelID = levelID;

    m_content = CCNode::create();
    m_content->setContentSize({kWidth, kHeight});
    m_mainLayer->addChild(m_content);

    auto tag = Label::create(kBuildTag, "chatFont.fnt");
    tag->setScale(0.35f);
    tag->setOpacity(90);
    m_mainLayer->addChildAtPosition(tag, Anchor::Bottom, {0.f, 14.f});

    showList();
    return true;
}

void SessionListPopup::clearContent() {
    if (m_content) m_content->removeAllChildren();
}

void SessionListPopup::showList() {
    clearContent();
    this->setTitle(m_targetLevelID == 0 ? "Pulse Sessions" : "Pulse Sessions - this level");

    m_list = m_targetLevelID == 0 ? SessionStorage::get().recent(50)
                                  : SessionStorage::get().loadForLevel(m_targetLevelID);

    if (m_list.empty()) {
        auto empty = Label::create("No sessions recorded yet", "chatFont.fnt");
        empty->setOpacity(170);
        m_content->addChildAtPosition(empty, Anchor::Center);
        return;
    }

    float listW = kWidth - 50.f;
    float listH = kHeight - 90.f;
    float totalH = std::max(m_list.size() * kRowHeight, listH);

    auto scroll = ScrollLayer::create({listW, listH});
    scroll->setContentLayerSize({listW, totalH});

    auto menu = CCMenu::create();
    menu->setPosition({0, 0});
    menu->setContentSize({listW, totalH});

    for (size_t i = 0; i < m_list.size(); ++i) {
        const auto& s = m_list[i];
        double avg = s.bpmCountAll > 0 ? static_cast<double>(s.bpmSumAll) / s.bpmCountAll : 0;

        char text[256];
        std::snprintf(text, sizeof(text), "%s  -  %d att  -  best %d%%  -  max %d  -  avg %.0f",
                      s.levelName.empty() ? "?" : s.levelName.c_str(),
                      static_cast<int>(s.attempts.size()), s.bestPercent,
                      s.bpmOverallMax > 0 ? s.bpmOverallMax : 0, avg);

        auto spr = ButtonSprite::create(text, static_cast<int>(listW - 10.f), true,
                                        "chatFont.fnt", "GJ_button_05.png", kRowHeight - 6.f, 0.6f);
        auto item = CCMenuItemSpriteExtra::create(
            spr, this, menu_selector(SessionListPopup::onSession));
        item->setTag(static_cast<int>(i));
        item->setPosition({listW / 2.f, totalH - i * kRowHeight - kRowHeight / 2.f});
        menu->addChild(item);
    }

    scroll->m_contentLayer->addChild(menu);
    scroll->moveToTop();
    m_content->addChildAtPosition(scroll, Anchor::Center, {-listW / 2.f, -listH / 2.f - 6.f});
}

void SessionListPopup::onBack(cocos2d::CCObject*) {
    showList();
}

void SessionListPopup::onSession(cocos2d::CCObject* sender) {
    int idx = static_cast<CCMenuItemSpriteExtra*>(sender)->getTag();
    if (idx < 0 || idx >= static_cast<int>(m_list.size())) return;
    showGraph(static_cast<size_t>(idx));
}

void SessionListPopup::showGraph(size_t index) {
    if (index >= m_list.size()) return;
    clearContent();

    const auto& s = m_list[index];
    this->setTitle(s.levelName.empty() ? "Session" : s.levelName);

    double avg = s.bpmCountAll > 0 ? static_cast<double>(s.bpmSumAll) / s.bpmCountAll : 0;
    char stats[160];
    std::snprintf(stats, sizeof(stats), "%d attempts   best %d%%   max %d bpm   avg %.0f",
                  static_cast<int>(s.attempts.size()), s.bestPercent,
                  s.bpmOverallMax > 0 ? s.bpmOverallMax : 0, avg);
    auto statsLbl = Label::create(stats, "chatFont.fnt");
    statsLbl->setScale(0.55f);
    statsLbl->setOpacity(180);
    m_content->addChildAtPosition(statsLbl, Anchor::Top, {0.f, -40.f});

    float padL = 46.f, padR = 24.f, padB = 64.f, padT = 62.f;
    float w = kWidth - padL - padR;
    float h = kHeight - padT - padB;

    auto canvas = CCNode::create();
    canvas->setContentSize({w, h});
    canvas->setAnchorPoint({0.f, 0.f});
    m_content->addChildAtPosition(canvas, Anchor::BottomLeft, {padL, padB});

    auto draw = cocos2d::CCDrawNode::create();
    canvas->addChild(draw);

    int bpmMin = 1000, bpmMax = -1;
    for (const auto& a : s.attempts) {
        for (const auto& sm : a.samples) {
            if (sm.bpm <= 0) continue;
            bpmMin = std::min(bpmMin, sm.bpm);
            bpmMax = std::max(bpmMax, sm.bpm);
        }
    }
    if (bpmMax < 0) {
        auto none = Label::create("No heart-rate data in this session", "chatFont.fnt");
        none->setScale(0.6f);
        none->setOpacity(160);
        m_content->addChildAtPosition(none, Anchor::Center);
    } else {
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

        for (size_t ai = 0; ai < s.attempts.size(); ++ai) {
            auto col = kPalette[ai % kPaletteSize];
            std::vector<cocos2d::CCPoint> pts;
            for (const auto& sm : s.attempts[ai].samples) {
                if (sm.bpm > 0) pts.push_back(project(static_cast<float>(sm.percent), sm.bpm));
            }
            if (pts.size() == 1) {
                draw->drawDot(pts[0], 2.5f, col);
            } else {
                for (size_t i = 1; i < pts.size(); ++i) {
                    draw->drawSegment(pts[i - 1], pts[i], 1.2f, col);
                }
            }
        }
    }

    auto menu = CCMenu::create();
    auto backSpr = ButtonSprite::create("Back", "goldFont.fnt", "GJ_button_02.png", 0.6f);
    auto back = CCMenuItemSpriteExtra::create(
        backSpr, this, menu_selector(SessionListPopup::onBack));
    menu->addChild(back);
    m_content->addChildAtPosition(menu, Anchor::Bottom, {0.f, 22.f});
}

}  // namespace gdPulse
