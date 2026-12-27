#include <Geode/Geode.hpp>
#include <Geode/loader/GameEvent.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/modify/GameManager.hpp>
#include <Geode/modify/GJGameLevel.hpp>

using namespace geode::prelude;

namespace hack {
    bool noclip = false, hitboxes = false, icons = false;
    int speed = 100;       // скорость в процентах
    bool cheated = false;  // в попытке использовались читы

    bool active() { return noclip || hitboxes || speed != 100; }

    void save() {
        auto m = Mod::get();
        m->setSavedValue("noclip", noclip);
        m->setSavedValue("hitboxes", hitboxes);
        m->setSavedValue("icons", icons);
        m->setSavedValue("speed", speed);
    }
}

$on_mod(Loaded) {
    auto m = Mod::get();
    hack::noclip = m->getSavedValue<bool>("noclip", false);
    hack::hitboxes = m->getSavedValue<bool>("hitboxes", false);
    hack::icons = m->getSavedValue<bool>("icons", false);
    hack::speed = m->getSavedValue<int>("speed", 100);
}

class CooMenu : public Popup {
    static inline CooMenu* s_open = nullptr;
    CCLabelBMFont* m_speedLabel = nullptr;

    bool init() {
        if (!Popup::init(280.f, 220.f)) return false;
        this->setTitle("Coo Hack");

        addToggle("Noclip", 50.f, hack::noclip, 0);
        addToggle("Hitboxes", 18.f, hack::hitboxes, 1);
        addToggle("Unlock Icons", -14.f, hack::icons, 2);

        m_speedLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_speedLabel->setScale(.5f);
        m_mainLayer->addChildAtPosition(m_speedLabel, Anchor::Center, {0.f, -60.f});
        addSpeedButton("-", -90.f, -10);
        addSpeedButton("+", 90.f, 10);
        refresh();
        return true;
    }

    void addToggle(char const* text, float y, bool value, int tag) {
        auto toggle = CCMenuItemToggler::createWithStandardSprites(
            this, menu_selector(CooMenu::onToggle), .8f);
        toggle->toggle(value);
        toggle->setTag(tag);
        m_buttonMenu->addChildAtPosition(toggle, Anchor::Center, {-80.f, y});

        auto label = CCLabelBMFont::create(text, "bigFont.fnt");
        label->setScale(.5f);
        label->setAnchorPoint({0.f, .5f});
        m_mainLayer->addChildAtPosition(label, Anchor::Center, {-55.f, y});
    }

    void addSpeedButton(char const* text, float x, int delta) {
        auto sprite = ButtonSprite::create(text);
        sprite->setScale(.8f);
        auto button = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(CooMenu::onSpeed));
        button->setTag(delta);
        m_buttonMenu->addChildAtPosition(button, Anchor::Center, {x, -60.f});
    }

    void refresh() {
        m_speedLabel->setString(fmt::format("Speed: {}%", hack::speed).c_str());
    }

    void onToggle(CCObject* sender) {
        bool* flags[] = { &hack::noclip, &hack::hitboxes, &hack::icons };
        bool& flag = *flags[sender->getTag()];
        flag = !flag;
        hack::save();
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

class $modify(PlayLayer) {
    struct Fields { bool drewHitboxes = false; };

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (hack::noclip && object != m_anticheatSpike) return;
        PlayLayer::destroyPlayer(player, object);
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        if (hack::active()) hack::cheated = true;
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
    }

    // Safe mode: прохождение с читами не засчитывается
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
        if (PlayLayer::get() && (hack::cheated || hack::active())) return;
        GJGameLevel::savePercentage(percent, practice, clicks, attempts, valid);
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
