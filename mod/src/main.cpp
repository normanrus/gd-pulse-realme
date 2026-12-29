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
#include <Geode/ui/Notification.hpp>
#include <cocos2d.h>

using namespace geode::prelude;

namespace gdPulse {

// Forward decl of the session-button callback (defined below).
static void openSessionList(int levelID);

// ============================================================================
// PlayLayer hooks — heart of the mod
// ============================================================================

class $modify(PlayLayerPulse, PlayLayer) {
    struct Fields {
        bool hasOpenAttempt = false;
        bool ticking = false;
        cocos2d::CCNode* hud = nullptr;
    };

    bool init(GJGameLevel* level, bool a, bool b) {
        if (!PlayLayer::init(level, a, b)) return false;
        if (!level) return true;

        // Per user spec: only Classic, non-practice.
        // m_level->m_levelType: 0=Local, 1=Editor, 2=Online. We accept all (PlayLayer
        // is for classic levels); isPlatformer() tells us the platformer flag.
        bool isPlatformer = false;
        if (auto l = geode::cast::tryCast<GJGameLevel>(level); l) {
            isPlatformer = (*l)->isPlatformer();
        }
        bool practice = m_isPracticeMode;
        bool showInPractice = geode::Mod::get()->getSettingValue<bool>("showInPractice", false);
        bool enabled = !isPlatformer && (!practice || showInPractice);

        auto fields = m_fields.self();
        fields->ticking = enabled;

        if (enabled) {
            PulseSession::get().onLevelEnter(level->m_levelID, level->m_levelName, 0);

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
        } else {
            // Hide HUD in disabled modes.
            if (fields->hud) fields->hud->setVisible(false);
        }
        return true;
    }

    void resetLevel() {
        PlayLayer::resetLevel();

        auto fields = m_fields.self();
        if (fields->hasOpenAttempt) {
            float curPct = currentPercent();
            PulseSession::get().onAttemptEnd((int)curPct, false);
        }
        PulseSession::get().onAttemptStart();
        fields->hasOpenAttempt = true;
    }

    void onPlayerDeath() {
        PlayLayer::onPlayerDeath();

        auto fields = m_fields.self();
        if (!fields->hasOpenAttempt) return;

        PulseSession::get().onAttemptEnd((int)currentPercent(), false);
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

        int curPct = (int)currentPercent();
        auto reading = PulseClient::get().latest();
        PulseSession::get().onTick(curPct, reading.bpm);
    }

private:
    float currentPercent() const {
        if (!m_gameLayer || !m_gameLayer->m_player1) return 0.f;
        float len = m_levelLength;
        if (len <= 0.f) return 0.f;
        float x = m_gameLayer->m_player1->getPosition().x;
        float pct = x / len * 100.f;
        if (pct < 0.f) pct = 0.f;
        if (pct > 100.f) pct = 100.f;
        return pct;
    }
};

// ============================================================================
// PauseLayer hook — add "Sessions" button to the other-menu (right side).
// ============================================================================

class $modify(PauseLayerPulse, PauseLayer) {
    bool init() {
        if (!PauseLayer::init()) return false;

        // Find the right-side menu (its center.x > other menus).
        cocos2d::CCMenu* targetMenu = nullptr;
        float maxX = -1e9f;
        for (auto* child : CCArrayExt<cocos2d::CCNode*>(this->getChildren())) {
            auto* menu = dynamic_cast<cocos2d::CCMenu*>(child);
            if (!menu || menu->getChildrenCount() < 2) continue;
            float cx = menu->getPositionX();
            if (cx > maxX) {
                maxX = cx;
                targetMenu = menu;
            }
        }
        if (!targetMenu) {
            log::warn("[pulse] could not find pause-layer other-menu");
            return;
        }

        auto sprite = cocos2d::CCSprite::createWithSpriteFrameName("GJ_edit_btn_001.png");
        if (!sprite) sprite = cocos2d::CCSprite::create();

        auto btn = cocos2d::CCMenuItemSpriteExtra::create(
            sprite,
            this,
            menu_selector(PauseLayerPulse::onSessions)
        );
        btn->setScale(0.6f);
        btn->setID("pulse-sessions-btn"_spr);
        targetMenu->addChild(btn);
        targetMenu->updateLayout();
    }

    void onSessions(CCObject*) {
        int levelID = 0;
        for (auto* child : CCArrayExt<cocos2d::CCNode*>(
                cocos2d::CCDirector::sharedDirector()->getRunningScene()->getChildren())) {
            if (auto* play = dynamic_cast<PlayLayer*>(child)) {
                if (play->m_level) {
                    levelID = play->m_level->m_levelID;
                    break;
                }
            }
        }
        openSessionList(levelID);
    }
};

// ============================================================================
// MenuLayer hook — always-available entry from the main menu.
// ============================================================================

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
            sprite,
            this,
            menu_selector(MenuLayerPulse::onAllSessions)
        );
        btn->setScale(0.6f);
        btn->setPosition({winSize.width - 26, 24});
        btn->setID("pulse-sessions-all-btn"_spr);
        btnMenu->addChild(btn);
        this->addChild(btnMenu, 100);

        return true;
    }

    void onAllSessions(CCObject*) { openSessionList(0); }
};

// ============================================================================
// helpers
// ============================================================================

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

// ============================================================================
// Lifecycle: start/stop the TCP client when the mod loads/unloads.
// ============================================================================

$on_mod(Loaded) {
    using namespace gdPulse;
    auto port = geode::Mod::get()->getSettingValue<int64_t>("port");
    PulseClient::get().setPort(static_cast<uint16_t>(port));
    PulseClient::get().start();
    log::info("[pulse] mod loaded, TCP listening on 127.0.0.1:{}", port);
}

$on_mod(Unloaded) {
    gdPulse::PulseClient::get().stop();
    log::info("[pulse] mod unloaded, TCP client stopped");
}
