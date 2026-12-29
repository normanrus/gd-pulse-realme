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
#include <Geode/ui/BasedButtonSprite.hpp>
#include <cocos2d.h>

using namespace geode::prelude;

namespace gdPulse {

// "GJ_heartOn_001.png" and "GJ_edit_btn_001.png" are not frames in the 2.2091
// sheets, so creating a sprite from them yields an invisible node. This frame
// ships with the game and is what the stats/leaderboard buttons use.
static constexpr const char* kSessionIconFrame = "GJ_statsBtn_001.png";

// Node IDs come from the separate geode.node-ids mod, which may not be
// installed, so fall back to picking the menu with the most children on the
// requested side of the screen.
static cocos2d::CCMenu* findMenu(cocos2d::CCNode* parent, const char* id, bool rightSide) {
    if (auto byID = typeinfo_cast<cocos2d::CCMenu*>(parent->getChildByID(id))) return byID;

    cocos2d::CCMenu* best = nullptr;
    float bestX = rightSide ? -1e9f : 1e9f;
    for (auto* child : CCArrayExt<cocos2d::CCNode*>(parent->getChildren())) {
        auto* menu = typeinfo_cast<cocos2d::CCMenu*>(child);
        if (!menu || menu->getChildrenCount() < 2) continue;
        float x = menu->getPositionX();
        if (rightSide ? (x > bestX) : (x < bestX)) {
            bestX = x;
            best = menu;
        }
    }
    return best;
}

static CCMenuItemSpriteExtra* createSessionButton(
    cocos2d::CCObject* target, cocos2d::SEL_MenuHandler selector, CircleBaseSize size
) {
    auto icon = cocos2d::CCSprite::createWithSpriteFrameName(kSessionIconFrame);
    cocos2d::CCNode* top = icon;
    if (!top) {
        // Last-ditch fallback so the button is at least clickable and visible.
        auto label = cocos2d::CCLabelBMFont::create("HR", "bigFont.fnt");
        label->setScale(0.5f);
        top = label;
    }
    auto spr = CircleButtonSprite::create(top, CircleBaseColor::Pink, size);
    auto btn = CCMenuItemSpriteExtra::create(spr, target, selector);
    btn->setID("pulse-sessions-btn"_spr);
    return btn;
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

// Sessions button on the level page, next to the like/leaderboard buttons.
class $modify(LevelInfoLayerPulse, LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;

        auto menu = findMenu(this, "left-side-menu", false);
        if (!menu) {
            log::warn("[pulse] no suitable menu found on LevelInfoLayer");
            return true;
        }

        auto btn = createSessionButton(
            this, menu_selector(LevelInfoLayerPulse::onPulseSessions), CircleBaseSize::Small);
        menu->addChild(btn);
        menu->updateLayout();
        return true;
    }

    void onPulseSessions(CCObject*) {
        int levelID = m_level ? static_cast<int>(m_level->m_levelID) : 0;
        if (auto popup = SessionListPopup::create(levelID)) popup->show();
    }
};

// Sessions button in the pause menu, so history is reachable mid-run.
class $modify(PauseLayerPulse, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto menu = findMenu(this, "right-button-menu", true);
        if (!menu) {
            log::warn("[pulse] no suitable menu found on PauseLayer");
            return;
        }

        auto btn = createSessionButton(
            this, menu_selector(PauseLayerPulse::onPulseSessions), CircleBaseSize::Small);
        menu->addChild(btn);
        menu->updateLayout();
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
