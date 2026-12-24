#include "Common.h"

// ══════════════════════════════════════════════════════════════════════════════
//  Ekranlar: ana menü, ayarlar, duraklatma, oyun sonu
//
//  Bütün düğmeler arayüz sisteminden gelir (fare, klavye, gamepad). Ayarlar
//  kayıt deposunda tutulur ve hemen uygulanır.
// ══════════════════════════════════════════════════════════════════════════════
namespace {
void setDisabled(Script& s, const std::string& name, bool disabled) {
    if (Entity e = s.find(name))
        if (auto* b = s.reg().try_get<UIButtonComponent>(e.getHandle())) b->disabled = disabled;
}
}

struct MenuScript : Script {
    float t = 0.f;

    void onCreate() override {
        sf::ensureInput();
        if (hasSave()) loadGame();
        const std::string lang = Settings::getString(sf::key::lang, "auto");
        setLanguage(lang);
        sf::applyAudio(world());

        const bool canContinue = hasSave() && !GameData::getString(sf::key::level).empty();
        setDisabled(*this, "Devam Düğmesi", !canContinue);
        hideUI("Ayar Paneli");
        focusUI(canContinue ? "Devam Düğmesi" : "Yeni Oyun Düğmesi");

        onClick("Yeni Oyun Düğmesi", [this] {
            accept();
            sf::resetLevelProgress("Level1.json");
            for (const char* k : { sf::key::runSparks, sf::key::runDeaths }) GameData::setInt(k, 0);
            GameData::setFloat(sf::key::runTime, 0.f);
            GameData::setInt("sf.run.sparkTotal", 0);
            saveGame();
            loadScene("Level1.json", 1.0f);
        });
        onClick("Devam Düğmesi", [this] {
            accept();
            loadScene(GameData::getString(sf::key::level, "Level1.json"), 1.0f);
        });
        onClick("Ayarlar Düğmesi", [this] { accept(); openSettings(); });
        // Dışa aktarılan oyunda uygulamayı kapatır, editörde yalnız oynatmayı durdurur.
        onClick("Çıkış Düğmesi", [this] { quitGame(); });
        onClick("Geri Düğmesi", [this] { accept(); closeSettings(); });
        onClick("Dil Düğmesi", [this] {
            accept();
            const std::string next = language() == "tr" ? "en" : "tr";
            setLanguage(next);
            Settings::setString(sf::key::lang, next);
        });
        on<UIValueChanged>([this](const UIValueChanged& e) {
            const std::string n = nameOf(Entity{ e.control, &world() });
            if (n == "Ses Kaydırıcısı") Settings::setFloat(sf::key::master, e.value / 100.f);
            if (n == "Müzik Kaydırıcısı") Settings::setFloat(sf::key::music, e.value / 100.f);
            sf::applyAudio(world());
        });
        on<UIToggled>([this](const UIToggled& e) {
            if (nameOf(Entity{ e.control, &world() }) == "Sarsıntı Kutusu") {
                Settings::setBool(sf::key::shake, e.on);
                if (e.on) shakeCamera(4.f, 0.25f);
            }
        });
    }

    void onUpdate(float dt) override {
        t += dt;
        if (action("ui_cancel").pressed() && find("Ayar Paneli") && uiShown("Ayar Paneli")) closeSettings();
        // Başlık hafifçe nefes alır (dünya yazısı: parlama efekti onu da parlatır).
        if (Entity title = find("Başlık"))
            if (auto* txt = reg().try_get<TextComponent>(title.getHandle())) {
                const float k = 1.f + 0.12f * std::sin(t * 1.4f);
                txt->color = { 1.35f * k, 0.9f * k, 0.42f * k, 1.f };
            }
    }

    void openSettings() {
        hideUI("Menü Paneli");
        showUI("Ayar Paneli");
        setUIValue("Ses Kaydırıcısı", sf::masterVolume() * 100.f);
        setUIValue("Müzik Kaydırıcısı", sf::musicVolume() * 100.f);
        setUIValue("Sarsıntı Kutusu", sf::shakeEnabled() ? 1.f : 0.f);
        focusUI("Ses Kaydırıcısı");
    }
    void closeSettings() {   // ayarlar kendiliğinden kalıcı (Settings): kayıt gerekmez
        hideUI("Ayar Paneli");
        showUI("Menü Paneli");
        focusUI("Ayarlar Düğmesi");
    }
    bool uiShown(const std::string& n) {
        const Entity e = find(n);
        const auto* r = e ? reg().try_get<UIRectComponent>(e.getHandle()) : nullptr;
        return r && r->visible;
    }
    void accept() { playSound("sfx/ui_accept.wav", 0.6f); }
};
CROWENGINE_REGISTER_SCRIPT(MenuScript, "Menu");

struct PauseScript : Script {
    void onCreate() override {
        AudioEngine::setMusicVolume(world().settings().musicVolume * sf::musicVolume() * 0.4f);
        focusUI("Devam Düğmesi");
        onClick("Devam Düğmesi", [this] { resume(); });
        onClick("Baştan Başla Düğmesi", [this] {
            playSound("sfx/ui_accept.wav", 0.6f);
            loadScene(GameData::getString(sf::key::level, "Level1.json"), 0.5f);
        });
        onClick("Menü Düğmesi", [this] {
            playSound("sfx/ui_accept.wav", 0.6f);
            saveGame();
            loadScene("Menu.json", 0.6f);
        });
    }
    void onUpdate(float) override {
        if (action("pause").pressed() || action("ui_cancel").pressed()) resume();
    }
    void resume() {
        playSound("sfx/ui_move.wav", 0.5f);
        AudioEngine::setMusicVolume(sf::musicVolume() * 0.5f);
        popScene();
    }
};
CROWENGINE_REGISTER_SCRIPT(PauseScript, "Pause");

struct EndingScript : Script {
    float t = 0.f;
    void onCreate() override {
        sf::applyAudio(world());
        const float time = GameData::getFloat(sf::key::runTime);
        setUIText("Son Süresi", tr("SONUC_SURE", { sf::formatTime(time) }));
        setUIText("Son Kıvılcımı", tr("SONUC_KIVILCIM", { std::to_string(GameData::getInt(sf::key::runSparks)),
                                                        std::to_string(GameData::getInt("sf.run.sparkTotal")) }));
        setUIText("Son Ölümü", tr("SONUC_OLUM", { std::to_string(GameData::getInt(sf::key::runDeaths)) }));
        GameData::setString(sf::key::level, "");   // oyun bitti: "Devam et" kapanır
        saveGame();
        hideUI("Son Paneli");
        onClick("Menüye Dön Düğmesi", [this] {
            playSound("sfx/ui_accept.wav", 0.6f);
            loadScene("Menu.json", 1.0f);
        });
    }
    void onUpdate(float dt) override {
        t += dt;
        if (t > 3.5f && t - dt <= 3.5f) { showUI("Son Paneli"); focusUI("Menüye Dön Düğmesi"); }
    }
};
CROWENGINE_REGISTER_SCRIPT(EndingScript, "Ending");
