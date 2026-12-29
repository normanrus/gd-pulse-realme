#include "SessionListLayer.h"

#include "PulseGraphLayer.h"
#include "SessionStorage.h"
#include <Geode/loader/Mod.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/Notification.hpp>
#include <cocos2d.h>
#include <cstdio>

namespace gdPulse {

SessionListLayer* SessionListLayer::create(int levelID) {
    auto p = new SessionListLayer();
    if (p && p->init(levelID)) {
        p->autorelease();
        return p;
    }
    CC_SAFE_DELETE(p);
    return nullptr;
}

bool SessionListLayer::init(int levelID) {
    if (!CCLayer::init()) return false;

    m_targetLevelID = levelID;

    auto winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();

    // Background
    auto bg = cocos2d::CCLayerColor::create({20, 20, 30, 255}, winSize.width, winSize.height);
    bg->setPosition({0, 0});
    bg->setZOrder(-10);
    this->addChild(bg);

    // Title
    m_titleLabel = cocos2d::CCLabelBMFont::create("Pulse Sessions", "bigFont.fnt");
    m_titleLabel->setScale(0.6f);
    m_titleLabel->setPosition({winSize.width / 2, winSize.height - 28});
    this->addChild(m_titleLabel);

    // Back button
    auto backMenu = cocos2d::CCMenu::create();
    auto backBtn = cocos2d::CCMenuItemSpriteExtra::create(
        cocos2d::CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png"),
        this,
        menu_selector(SessionListLayer::onBack)
    );
    backBtn->setPosition({24, winSize.height - 28});
    backMenu->addChild(backBtn);
    backMenu->setPosition({0, 0});
    this->addChild(backMenu);

    buildUI(levelID);
    return true;
}

void SessionListLayer::setSessions(std::vector<PulseSessionData> list) {
    m_list = std::move(list);
}

void SessionListLayer::onBack(cocos2d::CCObject*) {
    auto scene = cocos2d::CCScene::create();
    auto layer = cocos2d::CCLayer::create();
    scene->addChild(layer);
    auto trans = cocos2d::CCTransitionFade::create(0.3f, scene);
    cocos2d::CCDirector::sharedDirector()->replaceScene(trans);
}

void SessionListLayer::buildUI(int levelID) {
    std::vector<PulseSessionData> sessions;
    if (levelID == 0) {
        sessions = SessionStorage::get().recent(50);
    } else {
        sessions = SessionStorage::get().loadForLevel(levelID);
    }
    setSessions(sessions);

    auto winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();

    if (sessions.empty()) {
        auto empty = cocos2d::CCLabelBMFont::create("No sessions yet", "goldFont.fnt");
        empty->setScale(0.7f);
        empty->setPosition({winSize.width / 2, winSize.height / 2});
        this->addChild(empty);
        return;
    }

    // Build a column of buttons. Each opens the graph for that session.
    auto listMenu = cocos2d::CCMenu::create();
    float startY = winSize.height - 60.f;
    float rowH = 38.f;
    int n = (int)sessions.size();
    for (int i = 0; i < n; ++i) {
        const auto& s = sessions[i];

        char label[256];
        double avg = s.bpmCountAll > 0 ? (double)s.bpmSumAll / s.bpmCountAll : 0;
        std::snprintf(label, sizeof(label),
            "%s  |  %d attempts  |  best %d%%  |  max %d  |  avg %.0f",
            s.levelName.empty() ? "?" : s.levelName.c_str(),
            (int)s.attempts.size(), s.bestPercent, s.bpmOverallMax, avg);

        auto row = cocos2d::CCLabelBMFont::create(label, "chatFont.fnt");
        row->setScale(0.6f);
        row->setAnchorPoint({0, 0.5f});
        row->setColor({230, 230, 240, 255});

        auto item = cocos2d::CCMenuItemSpriteExtra::create(row, this, menu_selector(SessionListLayer::onSession));
        item->setTag(i);
        item->setPosition({0, 0});
        item->setContentSize({winSize.width - 32, rowH - 4});

        listMenu->addChild(item);
    }

    // Lay out vertically and clip with a scroll layer.
    float totalH = n * rowH;
    listMenu->setContentSize({winSize.width - 32, totalH});

    // Manual layout into a vertical column
    for (int i = 0; i < listMenu->getChildrenCount(); ++i) {
        auto child = dynamic_cast<cocos2d::CCMenuItem*>(listMenu->getChildren()->objectAtIndex(i));
        if (!child) continue;
        child->setPosition({16, totalH - i * rowH - rowH / 2});
    }

    auto scroll = geode::ScrollLayer::create({winSize.width - 32, winSize.height - 80},
                                             {winSize.width - 32, totalH},
                                             false, false);
    scroll->m_contentLayer->addChild(listMenu);
    scroll->setPosition({16, 16});
    this->addChild(scroll, 5);
    m_listMenu = listMenu;
}

void SessionListLayer::onSession(cocos2d::CCObject* sender) {
    auto item = static_cast<cocos2d::CCMenuItem*>(sender);
    int idx = item->getTag();
    if (idx < 0 || idx >= (int)m_list.size()) return;

    auto graph = PulseGraphLayer::create(m_list[idx]);
    if (!graph) {
        geode::Notification::create("Failed to open session", geode::NotificationIcon::Error)->show();
        return;
    }
    auto scene = cocos2d::CCScene::create();
    scene->addChild(graph);
    auto trans = cocos2d::CCTransitionFade::create(0.25f, scene);
    cocos2d::CCDirector::sharedDirector()->replaceScene(trans);
}

}  // namespace gdPulse
