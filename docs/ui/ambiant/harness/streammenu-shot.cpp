// Dessine le menu en jeu (app/gui/console/backend/streampainter.cpp) hors de l'application,
// pour le comparer aux planches CocoOS (JeuControle, MotionMenuJeu, StatsOverlay…). Depuis ce
// dossier :
//
//   g++ -std=c++17 -fPIC -I../../../../app/gui/console/backend streammenu-shot.cpp \
//       ../../../../app/gui/console/backend/streampainter.cpp \
//       $(pkg-config --cflags --libs Qt6Gui) -o /tmp/streammenu-shot
//   QT_QPA_PLATFORM=offscreen /tmp/streammenu-shot /tmp/m.png size=1280x800 backdrop=art/minecraft.jpg
//
// page : menu (le centre de contrôle) | power (la carte d'alimentation par-dessus) | stats (hors
// du menu : les statistiques, compact=1 en pastille) | overlay (bannière, carte de la manette,
// capture : voir plus bas).
// focus=N : la tuile en focus (0 Reprendre, 1 Luminosité, 2 Volume, 3 Micro, 4 Capture, 5 Statistiques,
// 6 Accueil, 7 Quitter, 8 Veille, 9 Alimentation) ; volume=, brightness= (en %) ; cover=… la
// jaquette de l'en-tête ; layout=xbox|playstation|nintendo. Une étape d'animation : open=ms
// (depuis l'ouverture), closing=, veil=, blur=, powerMix=, swap= (avec stats=1 : « Masquées »
// sort, « Détaillées » entre), hold= et holdDone= (focus=7 : l'appui maintenu sur Quitter).
// Micro (docs/design/micro) : muted=1, db=, peak=, micSub=, micHold=, micPress= ; panel=1 (le
// panneau, morph=, row=0..3, gain=, listen=1, badge=0, casque=0, footer=1) ; toast=1.
// page=overlay : island=off|on|voice|casque|sanscasque|failed|back (islandOpen=, islandContent=,
// slash=) ; micBadge=1 ; reminder=1.
// Mixeur (docs/design/mixer) : page=mixer (mfocus=N, l'index du fader, 5 la console ; mmuted=N ;
// apps=N applis de la planche, jusqu'à 8 ; offset= ; casque=1 ; message=… ; vmuted=1 la console
// coupée ; pop=). La plongée : ccScale=, ccBlur=, ccOpacity=, mscale=, mblur=, mopacity=.
// Tuile Volume (page=menu focus=2) : vpress=, vhold=, vmuted=1, ccScale= (le maintien).
// Rideau du lancement : page=launch backdrop=art/… (curtain=, show=, slow=1 : le jeu tarde, hint=… : « A », art=1 : la sortie).

#include "streampainter.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QHash>
#include <QPainter>

#include <cstdio>

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() < 2) {
        qWarning("usage: streammenu-shot out.png [page=…] [size=WxH] [layout=…] [focus=N]");
        return 1;
    }
    QMap<QString, QString> opt;
    for (const QString& arg : args.mid(2)) {
        opt[arg.section('=', 0, 0)] = arg.section('=', 1);
    }

    const QDir fonts(QStringLiteral("../../../../app/gui/console/fonts"));
    for (const QString& file : fonts.entryList({ QStringLiteral("Sora-*.ttf") })) {
        QFontDatabase::addApplicationFont(fonts.filePath(file));
    }
    StreamPainter::setIconRoot(QStringLiteral("../../../../app/gui/console/icons/"));

    const QStringList size = opt.value(QStringLiteral("size"), QStringLiteral("1280x800")).split('x');
    const QString page = opt.value(QStringLiteral("page"), QStringLiteral("menu"));
    auto number = [&](const char* key, qreal fallback) {
        return opt.contains(QLatin1String(key)) ? opt.value(QLatin1String(key)).toDouble() : fallback;
    };
    // Le rendu exact servi à MicUiPreview dans l'application, sans le backend audio.
    if (page == QLatin1String("mic-preview")) {
        const QVariantMap state {
            { "scene", int(number("scene", 0)) }, { "muted", number("muted", 0) != 0 },
            { "gain", number("gain", 70) / 100 }, { "level", int(number("level", 2)) },
            { "row", int(number("row", 1)) }, { "listening", number("listen", 0) != 0 },
            { "badge", number("badge", 1) != 0 }, { "headset", number("casque", 1) != 0 }
        };
        return StreamPainter::paintMicPreview(state).save(args[1]) ? 0 : 1;
    }

    StreamPainter::Frame frame;
    if (page == QLatin1String("launch")) {
        const QSize screen(size.value(0).toInt(), size.value(1).toInt());
        frame.curtain = number("curtain", 1);
        frame.launch.show = number("show", 1);
        frame.launch.image = StreamPainter::launchImage(QImage(opt.value(QStringLiteral("backdrop"))), screen);
        frame.launch.title = number("art", 0) != 0 ? QString() : QStringLiteral("Hades II");
        frame.launch.status = number("slow", 0) != 0 ? QStringLiteral("Le jeu met du temps à s'ouvrir…")
                                                     : QStringLiteral("Lancement de Hades II…");
        frame.launch.spin = number("spin", 0.2);
        frame.launch.hint = opt.value(QStringLiteral("hint"));
        QImage image(screen, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        StreamPainter::paintFrame(frame, image);
        return image.save(args[1]) ? 0 : 1;
    }
    frame.layout = opt.value(QStringLiteral("layout"), QStringLiteral("xbox"));
    StreamPainter::Control& control = frame.control;
    control.game = QStringLiteral("Minecraft");
    control.status = QStringLiteral("En pause · 1 h 24 min");
    control.cover = QImage(opt.value(QStringLiteral("cover")));
    control.host = QStringLiteral("PC-Salon");
    control.latency = QStringLiteral("4 ms");
    control.time = opt.value(QStringLiteral("time"), QStringLiteral("21:42"));
    control.battery = int(number("battery", 82));
    control.focus = int(number("focus", 0));
    const int brightness = int(number("brightness", 100)), volume = int(number("volume", 30));
    const bool statsShown = opt.value(QStringLiteral("stats")) == QLatin1String("1");
    control.tiles = {
        { QStringLiteral("resume"), QStringLiteral("Reprendre"), QStringLiteral("Retour au jeu") },
        { QStringLiteral("brightness"), QStringLiteral("Luminosité"), QStringLiteral("%1 %").arg(brightness), brightness / 100.0 },
        { QStringLiteral("volume"), QStringLiteral("Volume"), QStringLiteral("%1 %").arg(volume), volume / 100.0 },
        { QStringLiteral("mic"), QStringLiteral("Micro"), QString() },
        { QStringLiteral("shot"), QStringLiteral("Capture"), QStringLiteral("Sur la console") },
        { QStringLiteral("stats"), QStringLiteral("Statistiques"), statsShown ? QStringLiteral("Détaillées") : QStringLiteral("Masquées") },
        { QStringLiteral("home"), QStringLiteral("Accueil"), QString() },
        { QStringLiteral("quit"), QStringLiteral("Quitter le jeu"), QString() },
        { QStringLiteral("sleep"), QStringLiteral("Veille"), QString() },
        { QStringLiteral("power"), QStringLiteral("Alimentation"), QStringLiteral("Redémarrer · Éteindre") },
    };
    control.activateLabel = control.focus == 7 ? QStringLiteral("Maintenir") : QStringLiteral("Activer");
    if (statsShown) {
        frame.swapTile = 5;
        frame.swapFrom = QStringLiteral("Masquées");
    }
    frame.openMs = number("open", 1e9);
    frame.closing = number("closing", 0);
    frame.veil = number("veil", 1);
    frame.blurMix = number("blur", 1);
    frame.swapProgress = number("swap", 1);
    frame.hold = number("hold", 0);
    frame.holdDone = number("holdDone", 0);
    frame.doneLabel = QStringLiteral("Fermeture du jeu");

    StreamPainter::Mic& mic = frame.mic;
    mic.muted = opt.value(QStringLiteral("muted")) == QLatin1String("1");
    mic.host = control.host;
    const qreal db = mic.muted ? -90 : number("db", -14);
    mic.levelDb = db;
    mic.peakDb = number("peak", db + 3.2);
    mic.levelState = db < -60 ? 0 : db < -24 ? 1 : db < -9 ? 2 : db < -3 ? 3 : 4;
    mic.slash = mic.mutedMix = mic.muted ? 1 : 0;
    mic.chip = mic.muted ? 1 : 0;
    mic.barsPhase = number("phase", 700);
    mic.press = number("micPress", 0);
    mic.hold = number("micHold", 0);
    mic.sub = opt.value(QStringLiteral("micSub"), mic.muted ? QStringLiteral("Coupé") : QStringLiteral("Activé · PC-Salon"));
    mic.action = mic.muted ? QStringLiteral("Activer le micro") : QStringLiteral("Couper le micro");
    control.tiles[3].sub = mic.sub;
    if (opt.value(QStringLiteral("panel")) == QLatin1String("1")) {
        mic.morph = number("morph", 1);
        mic.fill = number("fill", mic.morph);
        mic.content = number("content", mic.morph);
        mic.rise = mic.content;
        mic.behind = number("behind", mic.morph);
        mic.gain = number("gain", 70) / 100;
        mic.row = int(number("row", StreamPainter::MicRowVolume));
        mic.rowFocus = QVector<qreal>(StreamPainter::MicRows, 0);
        mic.rowFocus[mic.row] = 1;
        mic.switchMain = mic.muted ? 0 : 1;
        mic.listening = opt.value(QStringLiteral("listen")) == QLatin1String("1");
        mic.switchListen = mic.listening && !mic.muted ? 1 : 0;
        mic.switchBadge = opt.value(QStringLiteral("badge")) == QLatin1String("0") ? 0 : 1;
        mic.headset = opt.value(QStringLiteral("casque")) != QLatin1String("0");
        mic.footer = opt.value(QStringLiteral("footer")) == QLatin1String("1");
    }
    mic.toast = number("toast", 0);

    StreamPainter::Power& power = frame.power;
    power.header = QStringLiteral("Batterie 82 % · environ 3 h 10");
    power.keys = QStringList { QStringLiteral("suspend"), QStringLiteral("reboot"), QStringLiteral("poweroff") };
    power.labels = QStringList { QStringLiteral("Mise en veille"), QStringLiteral("Redémarrer"), QStringLiteral("Éteindre") };
    power.focus = int(number("powerFocus", 1));
    power.note = QStringLiteral("Le stream en cours sera fermé proprement avant l’arrêt.");
    frame.powerMix = page == QLatin1String("power") ? number("powerMix", 1) : 0;

    // Les statistiques de la maquette (StatsOverlay) ; compact=1 : la pastille.
    StreamPainter::Stats stats;
    stats.mode = opt.value(QStringLiteral("compact")) == QLatin1String("1") ? StreamPainter::Stats::Compact
                                                                           : StreamPainter::Stats::Detailed;
    stats.host = QStringLiteral("PC-Salon");
    stats.total = int(number("latency", 11));
    stats.title = QStringLiteral("CocoOS debug · PC-Salon");
    using Curve = StreamPainter::Stats::Curve;
    using Key = StreamPainter::Stats::Key;
    const bool bad = opt.value(QStringLiteral("bad")) == QLatin1String("1");   // bad=1 : un flux qui accroche
    QVector<qreal> rtt, jitter, encode, decode, queue, drops, stalls, fps;
    for (int i = 0; i < 60; i++) {
        const bool spike = bad && (i == 20 || i == 21 || i == 44);
        rtt.append(spike ? 78 + i % 7 : 9 + (i * 7) % 5);
        jitter.append(spike ? 21 : 2 + i % 3);
        encode.append(spike && i == 44 ? 38 : 6 + i % 4);
        decode.append(3 + (i % 2) * 0.4);
        queue.append(1.5 + (i % 5) * 0.2);
        drops.append(bad && (i == 21 || i == 22) ? 4 + i % 3 : 0);
        stalls.append(bad && i == 44 ? 1 : 0);
        fps.append(bad && (i == 21 || i == 44) ? 41 : 60);
    }
    stats.curves = { Curve { "RTT", "11", QColor(85, 255, 255), rtt }, Curve { "Var.", "3", QColor(255, 255, 85), jitter },
                     Curve { "EncMax", "9,0", QColor(255, 85, 255), encode }, Curve { "Déc", "3,1", QColor(85, 255, 85), decode },
                     Curve { "File", "1,6", QColor(150, 150, 255), queue } };
    stats.drops = drops;
    stats.stalls = stalls;
    stats.fps = fps;
    stats.keys = { Key { "PING", "11 ms", 0 }, Key { "VAR. RTT", "3 ms", 0 }, Key { "IMAGES/S", "60", 0 },
                   Key { "PERTES 60 s", bad ? "10" : "0", bad ? 2 : 0 }, Key { "VIDÉO ≈", "18 ms", 0 } };
    stats.graphNote = QStringLiteral("60 s · rouge : images perdues · orange : gel · pointillé : i/s");
    stats.labels = QStringList { "RTT act. / moy. / min / max", "RTT écart-type (60 s)", "Variation RTT act. / max", "Pics de RTT · gels du flux", "",
                                 "Encodage PC moy. / max", "Réception d'une image", "Décodage", "File d'attente avant affichage", "Rendu", "",
                                 "i/s reçues / décodées / affichées", "Perdues réseau / affichage", "Secondes avec pertes", "",
                                 "Image", "Débit", "Batterie" };
    stats.values = QStringList { "11 / 12,3 / 8 / 41 ms", "4,2 ms", "3 / 9 ms", "0 · 0", "",
                                 "4,1 / 9,0 ms", "0,9 ms", "3,1 ms", "1,6 ms", "0,7 ms", "",
                                 "60 / 60 / 60", "0 / 0", "0 / 60", "",
                                 "720p · HEVC", "18,4 Mb/s", "82 % · 3 h 10" };
    stats.compact = QStringList { "11 ms", "60 i/s", "18 Mb/s", "82 %" };

    const QSize screen(size.value(0).toInt(), size.value(1).toInt());
    const QImage game(opt.value(QStringLiteral("backdrop")));
    if (!game.isNull()) {   // réduite au huitième, comme StreamMenu::snapshot
        frame.backdrop = StreamPainter::blurred(game.scaled(game.size() / 8, Qt::IgnoreAspectRatio,
                                                            Qt::SmoothTransformation), screen);
    }
    // Le fond déjà prêt, à la taille de l'écran (tools/compare_panel.py : celui de la maquette).
    const QImage raw(opt.value(QStringLiteral("rawBackdrop")));
    if (!raw.isNull()) {
        frame.backdrop = raw.scaled(screen).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }
    // Le mixeur de la planche P4 : Minecraft, Discord, Spotify, Firefox, Sons système (+ 3 pour défiler).
    const bool consoleMuted = number("vmuted", 0) != 0;
    control.tiles[2].muted = consoleMuted;
    if (consoleMuted) {
        control.tiles[2].sub = QStringLiteral("Coupé");
    }
    frame.volumePress = number("vpress", 0);
    frame.volumeHold = number("vhold", 0);
    frame.volumeAction = consoleMuted ? QStringLiteral("Réactiver · maintenir : mixeur")
                                      : QStringLiteral("Couper le son · maintenir : mixeur");
    StreamPainter::Mixer& mixer = frame.mixer;
    mixer.ccScale = number("ccScale", 1);
    if (page == QLatin1String("mixer")) {
        using F = StreamPainter::MixerFader;
        const QVector<F> demo = {
            { "Minecraft", "Jeu en cours", "game", 0.85, false, true },
            { "Discord", QString(), "chat", 0.60, false, true },
            { "Spotify", QString(), "music", 0.45, false, true },
            { "Firefox", "Silencieux", "web", 0.60, false, false },
            { "Sons système", "Windows", "sys", 0.25, false, false },
            { "Steam", "Silencieux", "speaker", 0.80, false, false },
            { "Google Chrome", QString(), "web", 0.35, false, true },
            { "Un nom d'application beaucoup trop long", QString(), "speaker", 0.5, false, false },
        };
        mixer.shown = true;
        mixer.title = QStringLiteral("Mixeur de volume");
        mixer.subtitle = QStringLiteral("Console et applications de PC-Salon");
        mixer.headset = number("casque", 0) != 0;
        mixer.chip = mixer.headset ? QStringLiteral("Casque") : QStringLiteral("Haut-parleurs");
        mixer.apps = demo.mid(0, int(number("apps", 5)));
        mixer.message = opt.value(QStringLiteral("message"));
        mixer.offset = number("offset", 0);
        mixer.barsPhase = number("phase", 700);
        mixer.console = { "Console", mixer.chip, "speaker", volume / 100.0, consoleMuted, false };
        const int focus = int(number("mfocus", mixer.apps.size()));
        const int muted = int(number("mmuted", -1));
        for (int i = 0; i <= mixer.apps.size(); i++) {
            F& f = i < mixer.apps.size() ? mixer.apps[i] : mixer.console;
            f.focus = i == focus ? 1 : 0;
            f.muted = f.muted || i == muted;
            f.pop = i < mixer.apps.size() ? number("pop", 1) : 1;
        }
        const F& focused = focus < mixer.apps.size() ? mixer.apps[focus] : mixer.console;
        mixer.aLabel = focused.muted ? QStringLiteral("Réactiver") : QStringLiteral("Couper le son");
        mixer.ccScale = number("ccScale", 2.4);
        mixer.ccBlur = number("ccBlur", 1);
        mixer.ccOpacity = number("ccOpacity", 0);
        mixer.scale = number("mscale", 1);
        mixer.blur = number("mblur", 0);
        mixer.opacity = number("mopacity", 1);
        if (mixer.ccOpacity > 0 || mixer.blur > 0) {
            QElapsedTimer bakeTimer;
            bakeTimer.start();
            StreamPainter::paintMixerBake(frame, screen);
            if (opt.contains(QStringLiteral("bench"))) {
                fprintf(stderr, "%dx%d : %.1f ms pour cuire la plongée\n", screen.width(), screen.height(), double(bakeTimer.nsecsElapsed()) / 1e6);
            }
        }
    }
    if (mic.behind >= 1) {
        QElapsedTimer behindTimer;
        behindTimer.start();
        frame.mic.behindImage = StreamPainter::paintMicBehind(frame, screen);
        if (opt.contains(QStringLiteral("bench"))) {
            fprintf(stderr, "%dx%d : %.1f ms pour le fond du panneau\n", screen.width(), screen.height(), double(behindTimer.nsecsElapsed()) / 1e6);
        }
    }
    QImage image(screen, QImage::Format_ARGB32_Premultiplied);
    if (page == QLatin1String("stats") || page == QLatin1String("overlay")) {
        // page=overlay : par-dessus le jeu. banner=battery|network|pad (in=, out=) ; pause=0..1
        // (back=0..1) ; shot=1 (flash=, fly=, label=, out=) ; game=image du jeu sous tout ça.
        StreamPainter::Overlay overlay;
        overlay.stats = stats;
        if (page == QLatin1String("overlay") && opt.value(QStringLiteral("stats")) != QLatin1String("1")) {
            overlay.stats.mode = StreamPainter::Stats::Hidden;
        }
        overlay.statsOpacity = number("opacity", 1);
        const QString banner = opt.value(QStringLiteral("banner"));
        if (banner == QLatin1String("battery")) {
            overlay.banner = { StreamPainter::Banner::Battery, false, true, QStringLiteral("Batterie très faible · 5 %"),
                               QStringLiteral("Branchez la console.") };
        }
        else if (banner == QLatin1String("network")) {
            overlay.banner = { StreamPainter::Banner::Network, false, false, QStringLiteral("Réseau instable"),
                               QStringLiteral("Latence 64 ms · gigue 18 ms") };
        }
        else if (banner == QLatin1String("pad")) {
            overlay.banner = { StreamPainter::Banner::Pad, true, false, QStringLiteral("Manette presque vide"),
                               QStringLiteral("Pensez à la recharger") };
        }
        overlay.bannerIn = number("in", 1);
        overlay.bannerOut = number("out", 0);
        overlay.pause = { QStringLiteral("Manette déconnectée"), QStringLiteral("Reconnectez la manette pour reprendre."),
                          QStringLiteral("Manette reconnectée"), QStringLiteral("Reprise du jeu…"),
                          QStringLiteral("Recherche de la manette…") };
        if (number("network", 0) > 0) {
            overlay.pause.network = true;
            overlay.pause.title = QStringLiteral("Connexion interrompue");
            overlay.pause.body = QStringLiteral("PC-Salon n'envoie plus d'image. Le jeu reste ouvert.");
            overlay.pause.waiting = QStringLiteral("Reconnexion en cours…");
        }
        overlay.pauseShow = number("pause", 0);
        overlay.pauseBack = number("back", 0);
        overlay.spin = 0.3;
        const QImage still(opt.value(QStringLiteral("game")));
        if (overlay.pauseShow > 0 && !still.isNull()) {
            overlay.backdrop = StreamPainter::blurred(still.scaled(still.size() / 8, Qt::IgnoreAspectRatio, Qt::SmoothTransformation), screen);
            overlay.backdropShow = 1;
        }
        if (opt.value(QStringLiteral("shot")) == QLatin1String("1") && !still.isNull()) {
            overlay.shot.image = still.scaledToWidth(640, Qt::SmoothTransformation);
            overlay.shot.title = QStringLiteral("Capture enregistrée");
            overlay.shot.sub = QStringLiteral("sur la console");
            overlay.flash = number("flash", 0);
            overlay.shotFly = number("fly", 1);
            overlay.shotLabel = number("label", 1);
            overlay.shotOut = number("shotOut", 0);
        }
        // hud=0..1 (le niveau du volume) : la capsule ; expand=, hudBump= (butée), position=0|1|2.
        if (opt.contains(QStringLiteral("hud"))) {
            overlay.hudLevel = number("hud", 0.5);
            overlay.hudShow = number("hudShow", 1);
            overlay.hudExpand = number("expand", 1);
            overlay.hudBump = number("hudBump", 1);
            overlay.hudPosition = int(number("position", 0));
        }
        const QString island = opt.value(QStringLiteral("island"));
        if (!island.isEmpty()) {
            using I = StreamPainter::MicIsland;
            const QHash<QString, I> islands = {
                { "off", { I::MicMuted, false, false, true, "Micro coupé", "PC-Salon ne vous entend plus", {} } },
                { "on", { I::Mic, true, true, true, "Micro activé", "PC-Salon vous entend", {} } },
                { "voice", { I::MicMuted, false, false, false, "Vous parlez ? Votre micro est coupé.", "PC-Salon ne vous entend pas.", "Activer" } },
                { "casque", { I::Headset, false, false, false, "Micro du casque", "Casque branché · le son et le micro passent par le casque", {} } },
                { "sanscasque", { I::Headset, false, false, false, "Micro de la console", "Casque débranché · le micro intégré reprend", {} } },
                { "failed", { I::MicFailed, false, false, false, "PC-Salon ne reçoit pas le micro", "Le jeu continue sans micro. Réessayez depuis le menu en jeu.", {} } },
                { "back", { I::Mic, true, true, false, "Micro rétabli", "PC-Salon vous entend à nouveau", {} } },
            };
            overlay.micIsland = islands.value(island);
            overlay.islandOpen = number("islandOpen", 1);
            overlay.islandContent = number("islandContent", 1);
            overlay.islandSlash = number("slash", 1);
            overlay.levelDb = number("db", -14);
            overlay.barsPhase = number("phase", 700);
        }
        overlay.micBadge = number("micBadge", 0);
        overlay.micReminder = number("reminder", 0);
        overlay.reminderText = QStringLiteral("Micro toujours coupé");
        const QImage layer = StreamPainter::paintOverlay(overlay, screen);
        // Posé sur l'image du jeu (game=…), comme Moonlight le compose.
        image = still.isNull() ? QImage(screen, QImage::Format_ARGB32_Premultiplied)
                               : still.scaled(screen, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                                      .convertToFormat(QImage::Format_ARGB32_Premultiplied);
        if (still.isNull()) {
            image.fill(Qt::transparent);
        }
        QPainter p(&image);
        p.drawImage(0, 0, layer);
    }
    else {
        if (statsShown) {
            frame.stats = stats;
        }
        StreamPainter::paintFrame(frame, image);
        // bench=N : le coût d'une image du menu, en ms (N redessins, comme le vu-mètre à 30 Hz).
        if (opt.contains(QStringLiteral("bench"))) {
            const int count = opt.value(QStringLiteral("bench")).toInt();
            QElapsedTimer timer;
            timer.start();
            for (int i = 0; i < count; i++) {
                StreamPainter::paintFrame(frame, image);
            }
            fprintf(stderr, "%dx%d : %.2f ms par image\n", screen.width(), screen.height(), double(timer.nsecsElapsed()) / 1e6 / count);
        }
    }
    return image.save(args[1]) ? 0 : 1;
}
