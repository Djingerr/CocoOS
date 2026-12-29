// Le bouton micro et le rideau du lancement pendant le flux : le vrai StreamMenu, une session factice.
#include "streammenu.h"
#include "miccontroller.h"
#include "audiomixerclient.h"
#include "streampainter.h"
#include "../fakepc.h"
#include "settings/streamingpreferences.h"
#include "streaming/session.h"

#include <Limelight.h>
#include <SDL.h>
#include <QRegularExpression>
#include <QtTest>

extern "C" {
#include <libavutil/frame.h>
}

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

// Une image du flux : tout noir, ou un dégradé (le bureau comme le jeu).
void streamFrame(bool black)
{
    AVFrame* frame = av_frame_alloc();
    frame->format = AV_PIX_FMT_YUV420P;
    frame->width = 640;
    frame->height = 360;
    av_frame_get_buffer(frame, 0);
    for (int y = 0; y < 360; y++) {
        for (int x = 0; x < 640; x++) frame->data[0][y * frame->linesize[0] + x] = black ? 16 : 16 + x / 3;
    }
    for (int plane = 1; plane < 3; plane++) memset(frame->data[plane], 128, 180 * frame->linesize[plane]);
    StreamMenu::offerFrame(frame);
    av_frame_free(&frame);
}

QByteArray session(const char* state, bool onScreen)
{
    return reply(200, QByteArray(R"({"sessionId":"s","gameId":"g","state":")") + state + R"(","gameVisible":)"
                 + (onScreen ? "true" : "false") + R"(,"gameOnScreen":)" + (onScreen ? "true" : "false") + "}");
}

}

class TstStreamMenu : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("tst"));
        QVERIFY2(fakePcCertificate(m_dir, m_certificate, m_key), "openssl indisponible");
        m_pc = new FakePc(m_certificate, m_key);
        m_pc->moveToThread(&m_pcThread);
        m_pcThread.start();
        QMetaObject::invokeMethod(m_pc, "listen", Qt::BlockingQueuedConnection);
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
    void cleanupTestCase()
    {
        SDL_Quit();
        m_pcThread.quit();
        m_pcThread.wait();
        delete m_pc;
    }

    // Le journal dit si les images viennent du décodeur matériel ou passent par le processeur.
    void journal_ditDOuViennentLesImages()
    {
        QTest::ignoreMessage(QtInfoMsg, QRegularExpression("^\\[flux\\] images yuv420p 640x360 : en mémoire"));
        streamFrame(false);
    }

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

    // Le PC finit de démarrer (22/12, 16 h 29) : son Companion se tait plus de 2 s bien après les 5
    // premières secondes, le jeu arrive ensuite, d'abord noir. Le bureau ne se voit à aucun moment.
    void rideau_leJeuEstLaPremiereImage()
    {
        launch();
        m_pc->answer("GET /v1/session", session("READY", false));
        play(3500, false);
        m_pc->answer("GET /v1/session", QByteArray());      // muet
        play(4000, false);
        m_pc->answer("GET /v1/session", session("STREAMING", true));
        QMetaObject::invokeMethod(m_pc, "release", Qt::BlockingQueuedConnection, Q_ARG(QByteArray, "GET /v1/session"));
        play(1500, true);                                   // sa fenêtre, pas encore dessinée
        QVERIFY(m_hidden);
        QVERIFY(StreamMenu::isOpen());                      // (la manette ne va pas au PC)
        play(1500, false);                                  // le jeu
        QVERIFY(!StreamMenu::isOpen());
        QCOMPARE(int(Overlay::OverlayManager::s_cover), 0);
    }

    // Jamais de réponse du PC : l'écran de lancement reste ; A le lève, à partir de 8 s.
    void rideau_seulLeJoueurMontreLePc()
    {
        launch();
        m_pc->answer("GET /v1/session", reply(404));
        play(7000, false);
        StreamMenu::onButton(SDL_CONTROLLER_BUTTON_A, false);
        QVERIFY(m_hidden && StreamMenu::isOpen());
        play(1500, false);
        QVERIFY(m_hidden && StreamMenu::isOpen());
        StreamMenu::onButton(SDL_CONTROLLER_BUTTON_A, false);
        QVERIFY(!StreamMenu::isOpen());
    }

    // Home pendant l'attente : le menu sur l'image du jeu, puis de nouveau l'écran de lancement.
    void rideau_leMenuNeMontrePasLeBureau()
    {
        launch();
        m_pc->answer("GET /v1/session", session("READY", false));
        play(500, false);
        StreamMenu::toggle();
        play(700, false);
        StreamMenu::toggle();
        play(700, false);
        QVERIFY(m_hidden);
        QVERIFY(StreamMenu::isOpen());
        m_pc->answer("GET /v1/session", session("STREAMING", true));
        play(1500, false);
        QVERIFY(!StreamMenu::isOpen());
    }

    // Graphismes allégés : le processeur dessine le rideau 30 fois par seconde au plus, pas 60.
    void rideau_allegeDessineDeuxFoisMoins()
    {
        launch(true);
        m_pc->answer("GET /v1/session", session("READY", false));
        play(300, false);
        const int before = Overlay::OverlayManager::s_images;
        play(1000, false);
        const int images = Overlay::OverlayManager::s_images - before;
        QVERIFY2(m_hidden && images > 5 && images <= 45, qPrintable(QString::number(images)));
    }

    // Menu immobile, micro ouvert : les barres posées sur l'image gardée donnent, au pixel près, le menu
    // redessiné en entier.
    void menu_lesBarresSeulesDonnentLaMemeImage_data()
    {
        QTest::addColumn<QSize>("screen");
        QTest::addColumn<int>("focus");
        for (const QSize screen : { QSize(1280, 720), QSize(1920, 1080), QSize(2560, 1600), QSize(1366, 768) }) {
            for (int focus : { 0, 1, 2 }) QTest::addRow("%dx%d, tuile %d", screen.width(), screen.height(), focus) << screen << focus;
        }
    }
    void menu_lesBarresSeulesDonnentLaMemeImage()
    {
        QFETCH(QSize, screen);
        QFETCH(int, focus);
        StreamPainter::Frame frame;
        frame.control.game = QStringLiteral("Jeu");
        frame.control.tiles = { { QStringLiteral("resume"), QStringLiteral("Reprendre"), QStringLiteral("Retour au jeu") },
                                { QStringLiteral("mic"), QStringLiteral("Micro"), QStringLiteral("Activé") },
                                { QStringLiteral("volume"), QStringLiteral("Volume"), QStringLiteral("30 %"), 0.3 } };
        frame.control.focus = focus;
        QImage game(screen / 8, QImage::Format_RGB32);
        for (int y = 0; y < game.height(); y++) for (int x = 0; x < game.width(); x++) game.setPixel(x, y, qRgb(x, 2 * y, x ^ y));
        frame.backdrop = StreamPainter::blurred(game, screen);
        frame.mic.levelDb = -14;
        QImage whole(screen, QImage::Format_ARGB32_Premultiplied), still(whole);
        QVERIFY(StreamPainter::paintFrame(frame, whole));
        frame.mic.tileBars = false;
        QVERIFY(StreamPainter::paintFrame(frame, still));
        frame.mic.tileBars = true;
        QVERIFY(whole != still);
        StreamPainter::paintMicTileBars(frame, still);
        QCOMPARE(still, whole);
    }

    // …et l'image gardée ne survit pas à un changement : la manette et le niveau se voient toujours.
    void menu_micOuvertSuitLaManette()
    {
        MicController* mic = MicController::instance();
        mic->setSupported(true);
        StreamMenu::toggle();
        play(1500, false);
        QVERIFY(StreamMenu::isOpen());
        if (QTime::currentTime().second() >= 57) play(4000, false);     // (l'heure est à l'écran : pas de minute qui passe)
        const int images = Overlay::OverlayManager::s_images;
        size_t before = Overlay::OverlayManager::s_hash;
        play(1000, false);
        QVERIFY2(Overlay::OverlayManager::s_images - images > 15, qPrintable(QString::number(Overlay::OverlayManager::s_images - images)));
        QCOMPARE(size_t(Overlay::OverlayManager::s_hash), before);     // silence : la même image
        mic->publishLevel(-10, -10, MicLevel::State());
        play(200, false);
        QVERIFY(Overlay::OverlayManager::s_hash != before);
        mic->publishLevel(MicLevel::FLOOR_DB, MicLevel::FLOOR_DB, MicLevel::State());
        play(200, false);
        before = Overlay::OverlayManager::s_hash;
        StreamMenu::onButton(SDL_CONTROLLER_BUTTON_DPAD_DOWN, true);
        StreamMenu::onButton(SDL_CONTROLLER_BUTTON_DPAD_DOWN, false);
        play(900, false);
        QVERIFY(Overlay::OverlayManager::s_hash != before);
        StreamMenu::toggle();
        play(700, false);
        mic->setSupported(false);
    }

    void image_noireOuUnieNeMontreRien()
    {
        QImage image(240, 135, QImage::Format_RGB32);
        image.fill(QColor(12, 12, 12));
        QVERIFY(!StreamPainter::showsSomething(image));
        for (int i = 0; i < 16; i++) image.setPixel(100 + i % 4, 60 + i / 4, 0xffffffff);     // le curseur
        QVERIFY(!StreamPainter::showsSomething(image));
        for (int y = 40; y < 80; y++) for (int x = 60; x < 180; x++) image.setPixel(x, y, 0xffc0c0c0);     // un logo
        QVERIFY(StreamPainter::showsSomething(image));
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
    // Un jeu lancé par le Companion, comme ConsoleHome : le rideau attend le jeu, le faux PC répond.
    void launch(bool lite = false)
    {
        Session::s_current = nullptr;
        StreamMenu::takeExit();
        StreamMenu::prepare(QStringLiteral("Jeu"), {}, QString(), nullptr,
                            { { QStringLiteral("holdUntilGame"), true }, { QStringLiteral("watchSession"), true },
                              { QStringLiteral("lite"), lite } });
        Session::s_current = &m_session;
        QMetaObject::invokeMethod(AudioMixerClient::instance(), "configure", Qt::BlockingQueuedConnection,
                                  Q_ARG(QString, QStringLiteral("127.0.0.1")), Q_ARG(quint16, m_pc->port), Q_ARG(QString, QStringLiteral("jeton")),
                                  Q_ARG(QString, QString::fromLatin1(m_certificate.digest(QCryptographicHash::Sha256).toHex())));
        m_hidden = true;
    }
    // Le flux pendant `ms` ; m_hidden : le PC est resté caché à chaque image.
    void play(int ms, bool black)
    {
        for (QElapsedTimer timer = started(); timer.elapsed() < ms; QTest::qWait(30)) {
            streamFrame(black);
            m_hidden = m_hidden && Overlay::OverlayManager::s_cover == 255;
        }
    }
    static QElapsedTimer started() { QElapsedTimer timer; timer.start(); return timer; }

    Session m_session;
    QTemporaryDir m_dir;
    QSslCertificate m_certificate;
    QSslKey m_key;
    QThread m_pcThread;
    FakePc* m_pc = nullptr;
    bool m_hidden = true;
};

QTEST_MAIN(TstStreamMenu)
#include "tst_streammenu.moc"
