#include <Geode/Geode.hpp>
#include <Geode/loader/GameEvent.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/modify/GameManager.hpp>
#include <Geode/modify/GameStatsManager.hpp>
#include <Geode/modify/GJGameLevel.hpp>

using namespace geode::prelude;

namespace hack {
    bool noclip = false, noclipRun = false, hitboxes = false;
    bool layout = false, coins = false, icons = false;
    int speed = 100;
    bool cheated = false;
    bool layoutLoaded = false;  // уровень загружен в режиме layout

    bool* const flags[] = { &noclip, &noclipRun, &hitboxes, &layout, &coins, &icons };
    char const* const keys[] = { "noclip", "noclip-run", "hitboxes", "layout", "coins", "icons" };
    char const* const names[] = { "Noclip", "Noclip Run", "Show Hitboxes", "Show Layout", "Auto Coins", "Unlock Icons" };

    bool active() { return noclip || noclipRun || hitboxes || coins || layoutLoaded || speed != 100; }
    // Safe mode: пока есть читы, ничего не сохраняется
    bool blocked() { return PlayLayer::get() && (cheated || active()); }

    void save() {
        for (int i = 0; i < 6; ++i) Mod::get()->setSavedValue(keys[i], *flags[i]);
        Mod::get()->setSavedValue("speed", speed);
    }
}

$on_mod(Loaded) {
    for (int i = 0; i < 6; ++i) *hack::flags[i] = Mod::get()->getSavedValue<bool>(hack::keys[i], false);
    hack::speed = Mod::get()->getSavedValue<int>("speed", 100);
}

class CooMenu : public Popup {
    static inline CooMenu* s_open = nullptr;
    CCLabelBMFont* m_speedLabel = nullptr;

    bool init() {
        if (!Popup::init(280.f, 270.f)) return false;
        this->setTitle("Coo Hack");

        for (int i = 0; i < 6; ++i) {
            float y = 80.f - 28.f * i;
            auto toggle = CCMenuItemToggler::createWithStandardSprites(
                this, menu_selector(CooMenu::onToggle), .75f);
            toggle->toggle(*hack::flags[i]);
            toggle->setTag(i);
            m_buttonMenu->addChildAtPosition(toggle, Anchor::Center, {-85.f, y});

            auto label = CCLabelBMFont::create(hack::names[i], "bigFont.fnt");
            label->setScale(.5f);
            label->setAnchorPoint({0.f, .5f});
            m_mainLayer->addChildAtPosition(label, Anchor::Center, {-60.f, y});
        }

        m_speedLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_speedLabel->setScale(.5f);
        m_mainLayer->addChildAtPosition(m_speedLabel, Anchor::Center, {0.f, -100.f});
        addSpeedButton("-", -90.f, -10);
        addSpeedButton("+", 90.f, 10);
        refresh();
        return true;
    }

    void addSpeedButton(char const* text, float x, int delta) {
        auto sprite = ButtonSprite::create(text);
        sprite->setScale(.8f);
        auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(CooMenu::onSpeed));
        button->setTag(delta);
        m_buttonMenu->addChildAtPosition(button, Anchor::Center, {x, -100.f});
    }

    void refresh() {
        m_speedLabel->setString(fmt::format("Speed: {}%", hack::speed).c_str());
    }

    void onToggle(CCObject* sender) {
        int i = sender->getTag();
        *hack::flags[i] = !*hack::flags[i];
        hack::save();
        if (i == 3 && PlayLayer::get()) {
            Notification::create("Re-enter the level to apply", NotificationIcon::Info)->show();
        }
    }

    void onSpeed(CCObject* sender) {
        hack::speed = std::clamp(hack::speed + sender->getTag(), 10, 300);
        hack::save();
        refresh();
    }

public:
    ~CooMenu() override {
        if (s_open == this) s_open = nullptr;
    }

    static void toggleMenu() {
        if (s_open) {
            s_open->onClose(nullptr);
            return;
        }
        if (auto pl = PlayLayer::get(); pl && !pl->m_isPaused) pl->pauseGame(false);

        auto menu = new CooMenu();
        if (!menu->init()) {
            delete menu;
            return;
        }
        menu->autorelease();
        s_open = menu;
        menu->show();
    }
};

$on_game(Loaded) {
    listenForKeybindSettingPresses("menu-key", [](Keybind const&, bool down, bool repeat, double) {
        if (down && !repeat) CooMenu::toggleMenu();
    });
}

class $modify(CooMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        auto version = Mod::get()->getVersion().toVString();
        if (Mod::get()->getSavedValue<std::string>("last-version", "") != version) {
            Mod::get()->setSavedValue("last-version", version);
            Notification::create("CooHack updated to " + version, NotificationIcon::Success, 4.f)->show();
        }

        auto menu = this->getChildByID("bottom-menu");
        auto sprite = CCSprite::create("coo-button.png"_spr);
        if (menu && sprite) {
            sprite->setScale(50.f / sprite->getContentSize().width);
            auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(CooMenuLayer::onCooInfo));
            button->setID("coohack-button"_spr);
            menu->addChild(button);
            menu->updateLayout();
        }
        return true;
    }

    void onCooInfo(CCObject*) {
        FLAlertLayer::create(
            "CooHack Beta",
            "This is a <cy>beta test</c>. Some features may have bugs.\n"
            "Press <cg>0</c> to open the menu.\n"
            "Safe mode: progress is not saved with cheats.\n"
            "By cloosamitaa",
            "OK"
        )->show();
    }
};

class $modify(PlayLayer) {
    struct Fields {
        std::vector<EffectGameObject*> coins;
        CCLabelBMFont* deathLabel = nullptr;
        int deaths = 0;
        bool hit = false, wasHit = false;
        bool coinsTaken = false, drewHitboxes = false;
    };

    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        hack::layoutLoaded = hack::layout;
        hack::cheated = false;
        return PlayLayer::init(level, useReplay, dontCreateObjects);
    }

    void addObject(GameObject* object) {
        auto type = object->m_objectType;
        if (hack::layoutLoaded) {
            int id = object->m_objectID;
            // скоростные порталы, start pos и чекпоинт нужны для игры
            bool keep = id == 31 || (id >= 200 && id <= 203) || id == 1334 || id == 2063;
            if (!keep && (type == GameObjectType::Decoration || type == GameObjectType::Modifier
                || object->m_isTrigger || object->m_isNoTouch)) return;
            object->m_isHide = false;
        }
        PlayLayer::addObject(object);
        if (type == GameObjectType::SecretCoin || type == GameObjectType::UserCoin) {
            m_fields->coins.push_back(static_cast<EffectGameObject*>(object));
        }
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if ((hack::noclip || hack::noclipRun) && object != m_anticheatSpike) {
            m_fields->hit = true;
            return;
        }
        PlayLayer::destroyPlayer(player, object);
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        if (hack::active()) hack::cheated = true;

        if (hack::coins && !m_fields->coinsTaken) {
            m_fields->coinsTaken = true;
            bool old = m_isTestMode;
            m_isTestMode = true;
            for (auto coin : m_fields->coins) this->pickupItem(coin);
            m_isTestMode = old;
        }

        // одно касание = одна смерть, даже если оно длится несколько кадров
        if (m_fields->hit && !m_fields->wasHit) ++m_fields->deaths;
        m_fields->wasHit = m_fields->hit;
        m_fields->hit = false;

        if (hack::noclipRun && !m_fields->deathLabel && m_uiLayer) {
            auto label = CCLabelBMFont::create("", "bigFont.fnt");
            label->setScale(.45f);
            label->setAnchorPoint({0.f, 1.f});
            label->setPosition({5.f, CCDirector::sharedDirector()->getWinSize().height - 5.f});
            m_uiLayer->addChild(label, 100);
            m_fields->deathLabel = label;
        }
        if (auto label = m_fields->deathLabel) {
            label->setVisible(hack::noclipRun);
            label->setString(fmt::format("Deaths: {}", m_fields->deaths).c_str());
        }

        if (!m_debugDrawNode) return;
        if (hack::hitboxes) {
            bool old = m_isDebugDrawEnabled;
            m_isDebugDrawEnabled = true;
            this->updateDebugDraw();
            m_debugDrawNode->setVisible(true);
            m_isDebugDrawEnabled = old;
            m_fields->drewHitboxes = true;
        } else if (m_fields->drewHitboxes) {
            m_fields->drewHitboxes = false;
            if (!m_isDebugDrawEnabled) m_debugDrawNode->setVisible(false);
        }
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        if (!m_isPracticeMode) hack::cheated = false;
        m_fields->coinsTaken = false;
        m_fields->deaths = 0;
        m_fields->hit = m_fields->wasHit = false;
    }

    void levelComplete() {
        bool old = m_isTestMode;
        if (hack::cheated || hack::active()) {
            hack::cheated = true;
            m_isTestMode = true;
        }
        PlayLayer::levelComplete();
        m_isTestMode = old;
    }
};

class $modify(GJGameLevel) {
    void savePercentage(int percent, bool practice, int clicks, int attempts, bool valid) {
        if (hack::blocked()) return;
        GJGameLevel::savePercentage(percent, practice, clicks, attempts, valid);
    }
};

class $modify(GameStatsManager) {
    void storeSecretCoin(char const* key) {
        if (!hack::blocked()) GameStatsManager::storeSecretCoin(key);
    }
    void storeUserCoin(char const* key) {
        if (!hack::blocked()) GameStatsManager::storeUserCoin(key);
    }
};

class $modify(CCScheduler) {
    void update(float dt) {
        if (PlayLayer::get()) dt *= hack::speed / 100.f;
        CCScheduler::update(dt);
    }
};

class $modify(GameManager) {
    bool isIconUnlocked(int id, IconType type) {
        return hack::icons || GameManager::isIconUnlocked(id, type);
    }
    bool isColorUnlocked(int id, UnlockType type) {
        return hack::icons || GameManager::isColorUnlocked(id, type);
    }
};
