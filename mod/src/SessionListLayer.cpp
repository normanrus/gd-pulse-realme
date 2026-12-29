#include "SessionListLayer.h"

#include "PulseGraphLayer.h"
#include "SessionStorage.h"

#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/CCMenuItemSpriteExtra.hpp>
#include <Geode/ui/Label.hpp>
#include <Geode/utils/cocos.hpp>

#include <algorithm>
#include <cstdio>

using namespace geode::prelude;

namespace gdPulse {

static constexpr float kPopupWidth = 420.f;
static constexpr float kPopupHeight = 260.f;
static constexpr float kRowHeight = 30.f;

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
    if (!Popup::init(kPopupWidth, kPopupHeight)) return false;

    m_targetLevelID = levelID;
    this->setTitle(levelID == 0 ? "Pulse Sessions" : "Pulse Sessions (this level)");

    buildList();
    return true;
}

void SessionListPopup::buildList() {
    m_list = m_targetLevelID == 0 ? SessionStorage::get().recent(50)
                                  : SessionStorage::get().loadForLevel(m_targetLevelID);

    if (m_list.empty()) {
        auto empty = Label::create("No sessions recorded yet", "chatFont.fnt");
        empty->setOpacity(160);
        m_mainLayer->addChildAtPosition(empty, Anchor::Center);
        return;
    }

    float listW = kPopupWidth - 50.f;
    float listH = kPopupHeight - 80.f;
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

        auto spr = ButtonSprite::create(text, static_cast<int>(listW - 10.f), true, "chatFont.fnt",
                                        "GJ_button_05.png", kRowHeight - 4.f, 0.6f);
        spr->setScale(0.9f);

        auto item = CCMenuItemSpriteExtra::create(
            spr, this, menu_selector(SessionListPopup::onSession));
        item->setTag(static_cast<int>(i));
        item->setPosition({listW / 2.f, totalH - i * kRowHeight - kRowHeight / 2.f});
        menu->addChild(item);
    }

    scroll->m_contentLayer->addChild(menu);
    scroll->moveToTop();
    m_mainLayer->addChildAtPosition(scroll, Anchor::Center, {-listW / 2.f, -listH / 2.f - 10.f});
}

void SessionListPopup::onSession(cocos2d::CCObject* sender) {
    int idx = static_cast<CCMenuItemSpriteExtra*>(sender)->getTag();
    if (idx < 0 || idx >= static_cast<int>(m_list.size())) return;

    if (auto graph = PulseGraphPopup::create(m_list[idx])) {
        graph->show();
    }
}

}  // namespace gdPulse
