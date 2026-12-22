// Le bouton micro pendant le flux : le vrai StreamMenu, une session factice.
#include "streammenu.h"
#include "miccontroller.h"
#include "settings/streamingpreferences.h"
#include "streaming/session.h"

#include <Limelight.h>
#include <SDL.h>
#include <QtTest>

#include <dlfcn.h>

// moonlight-common-c n'est pas lié : le peu que StreamMenu lui demande.
extern "C" {
bool LiGetEstimatedRttInfo(uint32_t*, uint32_t*) { return false; }
void LiWakeWaitForVideoFrame(void) {}
bool LiGetCurrentHostDisplayHdrMode(void) { return false; }
uint64_t LiGetMicroseconds(void) { return SDL_GetTicks64() * 1000; }
}
StreamingPreferences* StreamingPreferences::get(QQmlEngine*) { return nullptr; }   // (statistiques : pas ici)

namespace { const Uint16 SONY = 0x054c, DUALSENSE = 0x0ce6, MICROSOFT = 0x045e, SERIES_X = 0x0b13; }

// SDL annonce « virtuelle » toute manette virtuelle : ici, son type est celui de son modèle.
extern "C" SDL_GameControllerType SDLCALL SDL_GameControllerGetType(SDL_GameController* controller)
{
    return SDL_GameControllerGetVendor(controller) == SONY ? SDL_CONTROLLER_TYPE_PS5 : SDL_CONTROLLER_TYPE_XBOXONE;
}

namespace {

// Une manette virtuelle de SDL, reconnue à son constructeur et à son modèle.
struct Pad {
    int device = -1;
    SDL_GameController* controller = nullptr;

    Pad(Uint16 vendor, Uint16 product)
    {
        SDL_VirtualJoystickDesc desc = {};
        desc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
        desc.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
        desc.naxes = SDL_CONTROLLER_AXIS_MAX;
        desc.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
        desc.vendor_id = vendor;
        desc.product_id = product;
        device = SDL_JoystickAttachVirtualEx(&desc);
        controller = device >= 0 ? SDL_GameControllerOpen(device) : nullptr;
    }
    ~Pad()
    {
        SDL_GameControllerClose(controller);
        SDL_JoystickDetachVirtual(device);
    }
    void hold(bool down)
    {
        SDL_JoystickSetVirtualButton(SDL_GameControllerGetJoystick(controller), SDL_CONTROLLER_BUTTON_MISC1, down);
        SDL_GameControllerUpdate();
    }
    void tap()
    {
        hold(true);
        hold(false);
    }
};

// La boucle du flux : la couture (gamepad.cpp) appelle screenshot() pour chaque MISC1 de la file,
// parfois après le relâché.
void runStreamLoop()
{
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_CONTROLLERBUTTONDOWN && event.cbutton.button == SDL_CONTROLLER_BUTTON_MISC1) {
            StreamMenu::screenshot();
        }
    }
}

}

class TstStreamMenu : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("tst"));
        QVERIFY2(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER) == 0, SDL_GetError());
    }
    void init()
    {
        MicController::instance()->setMuted(false);
        StreamMenu::prepare(QStringLiteral("Jeu"), {}, QString());
        Session::s_current = &m_session;
        StreamMenu::toggleStats();      // le flux s'attache : la surveillance du micro démarre
        QTest::qWait(300);
    }
    void cleanup()
    {
        Session::s_current = nullptr;
        StreamMenu::takeExit();
    }
    void cleanupTestCase() { SDL_Quit(); }

    void dualSense_leBoutonMicroCoupeEtRouvre()
    {
        Pad pad(SONY, DUALSENSE);
        QVERIFY2(pad.controller != nullptr, SDL_GetError());
        pad.hold(true);
        runStreamLoop();
        QVERIFY(MicController::instance()->muted());
        pad.hold(false);
        pad.tap();                      // déjà relâché quand la couture traite l'appui
        runStreamLoop();
        QVERIFY(!MicController::instance()->muted());
    }

    void xbox_lePartageResteUneCapture()
    {
        Pad pad(MICROSOFT, SERIES_X);
        QVERIFY2(pad.controller != nullptr, SDL_GetError());
        pad.tap();
        runStreamLoop();
        QVERIFY(!MicController::instance()->muted());
    }

    // Deux manettes : le Partager de l'une ne rouvre jamais le micro coupé par l'autre.
    void deuxManettes_lePartageNeRouvrePasLeMicro()
    {
        MicController* mic = MicController::instance();
        Pad sony(SONY, DUALSENSE), xbox(MICROSOFT, SERIES_X);
        QVERIFY2(sony.controller != nullptr && xbox.controller != nullptr, SDL_GetError());
        mic->setMuted(true);
        xbox.tap();                     // appui bref, relâché avant d'être traité
        runStreamLoop();
        QVERIFY(mic->muted());
        xbox.hold(true);                // tenu
        runStreamLoop();
        QVERIFY(mic->muted());
        xbox.hold(false);

        sony.hold(true);                // le bouton micro rouvre, et reste enfoncé…
        runStreamLoop();
        QVERIFY(!mic->muted());
        mic->setMuted(true);
        xbox.tap();                     // …pendant un Partager bref
        runStreamLoop();
        QVERIFY(mic->muted());
        sony.hold(false);

        sony.tap();                     // les deux dans la même file : le micro seul bascule, une fois
        xbox.tap();
        runStreamLoop();
        QVERIFY(!mic->muted());
    }

    void clavier_laToucheMicroCoupeEtRouvre()
    {
        void* sdl3 = dlopen("libSDL3.so.0", RTLD_LAZY | RTLD_NOLOAD);
        if (sdl3 == nullptr) {
            QSKIP("vrai SDL2 : la touche micro n'a pas de code");
        }
        // SDL_KeyboardEvent de SDL3, tel que Wayland le remplit (relevé : scancode 0, raw 248).
        struct Key {
            Uint32 type, reserved; Uint64 timestamp; Uint32 windowID, which; int scancode; Uint32 key;
            Uint16 mod, raw; bool down, repeat; char rest[128];
        };
        const auto push = reinterpret_cast<bool (*)(Key*)>(dlsym(sdl3, "SDL_PushEvent"));
        QVERIFY(push != nullptr);
        auto press = [&](Uint16 raw, bool repeat = false) {
            Key key = {};
            key.type = 0x300;
            key.raw = raw;
            key.down = true;
            key.repeat = repeat;
            push(&key);
            key.type = 0x301;
            key.down = key.repeat = false;
            push(&key);
        };
        press(30);
        press(248, true);
        QVERIFY(!MicController::instance()->muted());
        press(248);
        QVERIFY(MicController::instance()->muted());
        press(248);
        QVERIFY(!MicController::instance()->muted());
        Session::s_current = nullptr;   // plus de flux : la touche appartient au système
        press(248);
        QVERIFY(!MicController::instance()->muted());
        dlclose(sdl3);
    }

private:
    Session m_session;
};

QTEST_GUILESS_MAIN(TstStreamMenu)
#include "tst_streammenu.moc"
