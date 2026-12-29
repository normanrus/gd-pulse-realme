#include "PulseClient.h"
#include "PulseHUD.h"
#include "PulseSession.h"
#include "SessionListLayer.h"
#include "SessionStorage.h"

#include <Geode/Geode.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/binding/LevelInfoLayer.hpp>
#include <Geode/binding/PauseLayer.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/loader/Mod.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/binding/ButtonSprite.hpp>
#include <cocos2d.h>

using namespace geode::prelude;

namespace gdPulse {

// The button lives in its own menu at a fixed corner of the screen. Node IDs
// come from a separate mod that may be absent, and guessing at the game's menus
// put the button in the wrong container twice, so neither is used any more.
static void addSessionsButton(
    cocos2d::CCNode* layer, cocos2d::CCObject* target,
    cocos2d::SEL_MenuHandler selector, bool right
) {
    auto win = cocos2d::CCDirector::get()->getWinSize();
    auto spr = ButtonSprite::create("SESSIONS", "goldFont.fnt", "GJ_button_01.png", 0.5f);
    auto btn = CCMenuItemSpriteExtra::create(spr, target, selector);
    btn->setID("pulse-sessions-btn"_spr);

    auto menu = cocos2d::CCMenu::create();
    menu->setPosition({0.f, 0.f});
    menu->setContentSize(win);
    menu->setID("pulse-sessions-menu"_spr);
    btn->setPosition({right ? win.width - 62.f : 62.f, 28.f});
    menu->addChild(btn);
    layer->addChild(menu, 100);
}

class $modify(PlayLayerPulse, PlayLayer) {
    struct Fields {
        bool hasOpenAttempt = false;
        bool ticking = false;
        cocos2d::CCNode* hud = nullptr;
    };

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        if (!level) return true;

        bool showInPractice = Mod::get()->getSettingValue<bool>("showInPractice");
        bool enabled = !level->isPlatformer() && (!m_isPracticeMode || showInPractice);

        auto fields = m_fields.self();
        fields->ticking = enabled;

        if (enabled) {
            PulseSession::get().onLevelEnter(
                static_cast<int>(level->m_levelID), level->m_levelName, 0);

            if (fields->hud == nullptr) {
                if (auto hud = PulseHUD::create()) {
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
            const auto& data = PulseSession::get().current();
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

        auto reading = PulseClient::get().latest();
        PulseSession::get().onTick(static_cast<int>(getCurrentPercent()), reading.bpm);
    }
};

// Sessions button on the level page, bottom-right corner.
class $modify(LevelInfoLayerPulse, LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;

        addSessionsButton(this, this,
                          menu_selector(LevelInfoLayerPulse::onPulseSessions), true);
        return true;
    }

    void onPulseSessions(CCObject*) {
        int levelID = m_level ? static_cast<int>(m_level->m_levelID) : 0;
        if (auto popup = SessionListPopup::create(levelID)) popup->show();
    }
};

// Sessions button in the pause menu, bottom-left corner, so history is reachable mid-run.
class $modify(PauseLayerPulse, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        addSessionsButton(this, this,
                          menu_selector(PauseLayerPulse::onPulseSessions), false);
    }

    void onPulseSessions(CCObject*) {
        int levelID = 0;
        if (auto* play = PlayLayer::get()) {
            if (play->m_level) levelID = static_cast<int>(play->m_level->m_levelID);
        }
        if (auto popup = SessionListPopup::create(levelID)) popup->show();
    }
};

}  // namespace gdPulse

$on_mod(Loaded) {
    using namespace gdPulse;
    auto port = Mod::get()->getSettingValue<int64_t>("port");
    PulseClient::get().setPort(static_cast<uint16_t>(port));
    PulseClient::get().start();
    log::info("[pulse] mod loaded, TCP client connecting to 127.0.0.1:{}", port);
}
