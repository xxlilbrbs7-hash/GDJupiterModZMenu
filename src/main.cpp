#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>
#include <random>

using namespace geode::prelude;

// ---------------------------------------------------------------------------
// Jupiter Incident mod menu
//   * Press SHIFT in a level to open / close the menu
//   * Spawn keys (the key sprite is resources/key.png)
//   * While any key exists, resources/key_loop.ogg loops
// ---------------------------------------------------------------------------

namespace JI {
    inline bool deadly = false;            // keys kill the player on touch
    inline bool loopSound = true;          // loop the key sound while keys exist
    inline constexpr int   MAX_KEYS = 500; // cap so the game doesn't lag
    inline constexpr float LOOP_LEN = 4.9f; // length of key_loop.ogg in seconds

    inline float rnd(float a, float b) {
        static std::mt19937 gen{ std::random_device{}() };
        return std::uniform_real_distribution<float>(a, b)(gen);
    }
}

// implemented below, after the PlayLayer hook
void jiSpawnKeys(int count);
void jiClearKeys();
int  jiKeyCount();

// ------------------------------- menu --------------------------------------

class JupiterMenu : public CCLayerColor {
protected:
    CCLabelBMFont* m_countLabel = nullptr;

    bool init() override {
        if (!CCLayerColor::initWithColor({ 0, 0, 0, 150 })) return false;
        this->setID("jupiter-menu"_spr);
        this->setTouchEnabled(true);
        this->setTouchMode(kCCTouchesOneByOne);

        auto win = CCDirector::get()->getWinSize();
        float cx = win.width / 2.f;
        float top = win.height / 2.f + 120.f;

        auto title = CCLabelBMFont::create("JUPITER INCIDENT", "goldFont.fnt");
        title->setScale(0.9f);
        title->setPosition({ cx, top + 20.f });
        this->addChild(title);

        m_countLabel = CCLabelBMFont::create("Keys: 0", "bigFont.fnt");
        m_countLabel->setScale(0.5f);
        m_countLabel->setPosition({ cx, top - 5.f });
        this->addChild(m_countLabel);

        auto menu = CCMenu::create();
        menu->setPosition({ 0.f, 0.f });
        this->addChild(menu);

        auto addButton = [&](char const* text, SEL_MenuHandler cb, float y) {
            auto spr = ButtonSprite::create(text);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, cb);
            btn->setPosition({ cx, y });
            menu->addChild(btn);
        };

        addButton("Spawn 1 Key",   menu_selector(JupiterMenu::onSpawn1),   top - 40.f);
        addButton("Spawn 10 Keys", menu_selector(JupiterMenu::onSpawn10),  top - 80.f);
        addButton("Spawn 50 Keys", menu_selector(JupiterMenu::onSpawn50),  top - 120.f);
        addButton("Clear Keys",    menu_selector(JupiterMenu::onClear),    top - 160.f);

        auto addToggle = [&](char const* text, bool on, SEL_MenuHandler cb, float y) {
            auto tog = CCMenuItemToggler::createWithStandardSprites(this, cb, 0.6f);
            tog->toggle(on);
            tog->setPosition({ cx - 90.f, y });
            menu->addChild(tog);
            auto lbl = CCLabelBMFont::create(text, "bigFont.fnt");
            lbl->setScale(0.4f);
            lbl->setAnchorPoint({ 0.f, 0.5f });
            lbl->setPosition({ cx - 65.f, y });
            this->addChild(lbl);
        };

        addToggle("Keys kill you", JI::deadly,    menu_selector(JupiterMenu::onDeadly), top - 195.f);
        addToggle("Loop sound",    JI::loopSound, menu_selector(JupiterMenu::onLoop),   top - 225.f);

        addButton("Close", menu_selector(JupiterMenu::onClose), top - 265.f);

        this->scheduleUpdate();
        handleTouchPriority(this); // make the menu sit above the game's touches
        return true;
    }

    void update(float) override {
        if (m_countLabel) m_countLabel->setString(fmt::format("Keys: {}", jiKeyCount()).c_str());
    }

public:
    static JupiterMenu* create() {
        auto ret = new JupiterMenu();
        if (ret->init()) { ret->autorelease(); return ret; }
        delete ret;
        return nullptr;
    }

    bool ccTouchBegan(CCTouch*, CCEvent*) override { return true; } // swallow touches

    void onSpawn1(CCObject*)  { jiSpawnKeys(1); }
    void onSpawn10(CCObject*) { jiSpawnKeys(10); }
    void onSpawn50(CCObject*) { jiSpawnKeys(50); }
    void onClear(CCObject*)   { jiClearKeys(); }
    void onDeadly(CCObject*)  { JI::deadly = !JI::deadly; }
    void onLoop(CCObject*)    { JI::loopSound = !JI::loopSound; }
    void onClose(CCObject*)   { this->removeFromParent(); }
};

// ----------------------------- PlayLayer -----------------------------------

class $modify(JupiterPlayLayer, PlayLayer) {
    struct KeyData {
        Ref<CCSprite> sprite;
        float phase;
        float radius;
    };

    struct Fields {
        std::vector<KeyData> keys;
        float time = 0.f;
        float soundTimer = 0.f;
    };

    void spawnKeys(int count) {
        auto f = m_fields.self();
        auto base = m_player1->getPosition();
        for (int i = 0; i < count && (int)f->keys.size() < JI::MAX_KEYS; ++i) {
            auto spr = CCSprite::create("key.png"_spr);
            if (!spr) return;
            float ang = JI::rnd(0.f, 6.2831f);
            float rad = JI::rnd(60.f, 160.f);
            spr->setPosition({ base.x + cosf(ang) * 250.f, base.y + sinf(ang) * 250.f });
            spr->setScale(0.f);
            spr->runAction(CCEaseBackOut::create(CCScaleTo::create(0.35f, 0.2f)));
            m_objectLayer->addChild(spr, 1000);
            f->keys.push_back({ spr, ang, rad });
        }
    }

    void clearKeys() {
        auto f = m_fields.self();
        for (auto& k : f->keys) k.sprite->removeFromParent();
        f->keys.clear();
        f->soundTimer = 0.f;
    }

    void resetLevel() {
        clearKeys();
        PlayLayer::resetLevel();
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        auto f = m_fields.self();
        if (f->keys.empty()) return;
        f->time += dt;

        auto target = m_player1->getPosition();
        for (auto& k : f->keys) {
            float ang = f->time * 1.2f + k.phase;
            CCPoint goal = JI::deadly
                ? target
                : CCPoint{ target.x + cosf(ang) * k.radius, target.y + sinf(ang) * k.radius };

            auto pos = k.sprite->getPosition();
            float lerp = std::min(1.f, dt * (JI::deadly ? 1.5f : 3.f));
            pos.x += (goal.x - pos.x) * lerp;
            pos.y += (goal.y - pos.y) * lerp;
            k.sprite->setPosition(pos);
            k.sprite->setRotation(sinf(f->time * 3.f + k.phase) * 20.f);

            if (JI::deadly && !m_player1->m_isDead) {
                float dx = pos.x - target.x, dy = pos.y - target.y;
                if (dx * dx + dy * dy < 20.f * 20.f) {
                    this->destroyPlayer(m_player1, nullptr);
                }
            }
        }

        // loop the sound for as long as keys exist
        if (JI::loopSound) {
            f->soundTimer -= dt;
            if (f->soundTimer <= 0.f) {
                FMODAudioEngine::sharedEngine()->playEffect("key_loop.ogg"_spr);
                f->soundTimer = JI::LOOP_LEN;
            }
        }
    }
};

void jiSpawnKeys(int count) {
    if (auto pl = static_cast<JupiterPlayLayer*>(PlayLayer::get())) pl->spawnKeys(count);
}
void jiClearKeys() {
    if (auto pl = static_cast<JupiterPlayLayer*>(PlayLayer::get())) pl->clearKeys();
}
int jiKeyCount() {
    if (auto pl = static_cast<JupiterPlayLayer*>(PlayLayer::get())) return (int)pl->m_fields->keys.size();
    return 0;
}

// ----------------------------- SHIFT hotkey --------------------------------

class $modify(JupiterKeyboard, CCKeyboardDispatcher) {
    bool dispatchKeyboardMSG(enumKeyCodes key, bool down, bool repeat, double timestamp) {
        if (down && !repeat && key == KEY_Shift && PlayLayer::get()) {
            if (auto scene = CCDirector::get()->getRunningScene()) {
                if (auto existing = scene->getChildByID("jupiter-menu"_spr)) {
                    existing->removeFromParent();
                } else if (auto menu = JupiterMenu::create()) {
                    scene->addChild(menu, 9999);
                }
            }
        }
        return CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, repeat, timestamp);
    }
};
