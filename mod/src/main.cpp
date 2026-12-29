#include "PulseClient.h"
#include "PulseHUD.h"
#include "PulseSession.h"
#include "SessionListLayer.h"
#include "SessionStorage.h"

#include <Geode/Geode.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/binding/MenuLayer.hpp>
#include <Geode/binding/PauseLayer.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/loader/Mod.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <cocos2d.h>

using namespace geode::prelude;

namespace gdPulse {

static void openSessionList(int levelID);

class $modify(PlayLayerPulse, PlayLayer) {
    struct Fields {
        bool hasOpenAttempt = false;
        bool ticking = false;
        cocos2d::CCNode* hud = nullptr;
    };

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        if (!level) return true;

        bool isPlatformer = level->isPlatformer();
        bool practice = m_isPracticeMode;
        bool showInPractice = Mod::get()->getSettingValue<bool>("showInPractice");
        bool enabled = !isPlatformer && (!practice || showInPractice);

        auto fields = m_fields.self();
        fields->ticking = enabled;

        if (enabled) {
            PulseSession::get().onLevelEnter(
                static_cast<int>(level->m_levelID), level->m_levelName, 0);

            if (fields->hud == nullptr) {
                auto hud = PulseHUD::create();
                if (hud) {
                    hud->setZOrder(9999);
                    this->addChild(hud);
                    fields->hud = hud;
                }
            } else {
                fields->hud->setVisible(true);
            }

            PulseSession::get().onAttemptStart();
            fields->hasOpenAttempt = true;
        } else if (fields->hud) {
            fields->hud->setVisible(false);
        }
        return true;
    }

    void resetLevel() {
        PlayLayer::resetLevel();

        auto fields = m_fields.self();
        if (!fields->ticking) return;

        if (fields->hasOpenAttempt) {
            PulseSession::get().onAttemptEnd(static_cast<int>(getCurrentPercent()), false);
        }
        PulseSession::get().onAttemptStart();
        fields->hasOpenAttempt = true;
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        PlayLayer::destroyPlayer(player, object);

        auto fields = m_fields.self();
        if (!fields->ticking || !fields->hasOpenAttempt) return;

        PulseSession::get().onAttemptEnd(static_cast<int>(getCurrentPercent()), false);
        fields->hasOpenAttempt = false;
    }

    void levelComplete() {
        PlayLayer::levelComplete();

        auto fields = m_fields.self();
        if (fields->hasOpenAttempt) {
            PulseSession::get().onAttemptEnd(100, true);
            fields->hasOpenAttempt = false;
        }
    }

    void onExit() {
        auto fields = m_fields.self();
        if (fields->ticking && PulseSession::get().hasOpenSession()) {
            PulseSession::get().onLevelExit();
            auto& data = PulseSession::get().current();
            if (!data.attempts.empty()) {
                if (!SessionStorage::get().save(data, 20)) {
                    log::warn("[pulse] failed to save session");
                } else {
                    log::info("[pulse] session saved for level {} ({} attempts, best {}%)",
                              data.levelID, data.attempts.size(), data.bestPercent);
                }
            }
            fields->ticking = false;
            fields->hasOpenAttempt = false;
        }
        PlayLayer::onExit();
    }

    void update(float dt) {
        PlayLayer::update(dt);

        auto fields = m_fields.self();
        if (!fields->ticking || !PulseSession::get().hasOpenSession()) return;

        int curPct = static_cast<int>(getCurrentPercent());
        auto reading = PulseClient::get().latest();
        PulseSession::get().onTick(curPct, reading.bpm);
    }
};

class $modify(PauseLayerPulse, PauseLayer) {
    bool init(bool unfocused) {
        if (!PauseLayer::init(unfocused)) return false;

        cocos2d::CCMenu* targetMenu = nullptr;
        float maxX = -1e9f;
        for (auto* child : CCArrayExt<cocos2d::CCNode*>(this->getChildren())) {
            auto* menu = typeinfo_cast<cocos2d::CCMenu*>(child);
            if (!menu || menu->getChildrenCount() < 2) continue;
            float cx = menu->getPositionX();
            if (cx > maxX) {
                maxX = cx;
                targetMenu = menu;
            }
        }
        if (!targetMenu) {
            log::warn("[pulse] could not find pause-layer other-menu");
            return true;
        }

        auto sprite = cocos2d::CCSprite::createWithSpriteFrameName("GJ_edit_btn_001.png");
        if (!sprite) sprite = cocos2d::CCSprite::create();

        auto btn = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(PauseLayerPulse::onSessions));
        btn->setScale(0.6f);
        btn->setID("pulse-sessions-btn"_spr);
        targetMenu->addChild(btn);
        targetMenu->updateLayout();
        return true;
    }

    void onSessions(CCObject*) {
        int levelID = 0;
        if (auto* play = PlayLayer::get()) {
            if (play->m_level) levelID = static_cast<int>(play->m_level->m_levelID);
        }
        openSessionList(levelID);
    }
};

class $modify(MenuLayerPulse, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        auto winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();
        auto btnMenu = CCMenu::create();
        btnMenu->setPosition({0, 0});

        auto sprite = cocos2d::CCSprite::createWithSpriteFrameName("GJ_heartOn_001.png");
        if (!sprite) sprite = cocos2d::CCSprite::createWithSpriteFrameName("GJ_heartOff_001.png");
        if (!sprite) sprite = cocos2d::CCSprite::create();

        auto btn = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(MenuLayerPulse::onAllSessions));
        btn->setScale(0.6f);
        btn->setPosition({winSize.width - 26, 24});
        btn->setID("pulse-sessions-all-btn"_spr);
        btnMenu->addChild(btn);
        this->addChild(btnMenu, 100);

        return true;
    }

    void onAllSessions(CCObject*) { openSessionList(0); }
};

static void openSessionList(int levelID) {
    auto scene = cocos2d::CCScene::create();
    auto layer = SessionListLayer::create(levelID);
    if (!layer) {
        log::error("[pulse] failed to create SessionListLayer");
        return;
    }
    scene->addChild(layer);
    auto trans = cocos2d::CCTransitionFade::create(0.3f, scene);
    cocos2d::CCDirector::sharedDirector()->replaceScene(trans);
}

}  // namespace gdPulse

$on_mod(Loaded) {
    using namespace gdPulse;
    auto port = Mod::get()->getSettingValue<int64_t>("port");
    PulseClient::get().setPort(static_cast<uint16_t>(port));
    PulseClient::get().start();
    log::info("[pulse] mod loaded, TCP client connecting to 127.0.0.1:{}", port);
}
