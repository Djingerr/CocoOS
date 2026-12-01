// Vérifie StreamPainter::tileAt (la souris dans le centre de contrôle) contre le dessin :
// l'anneau de chaque tuile, repéré dans l'image, doit entourer une zone où tileAt la trouve ;
// sliderAt et powerAt de même. Depuis ce dossier :
//
//   g++ -std=c++17 -fPIC -I../../../../app/gui/console/backend streammenu-rows.cpp \
//       ../../../../app/gui/console/backend/streampainter.cpp \
//       $(pkg-config --cflags --libs Qt6Gui) -o /tmp/streammenu-rows
//   QT_QPA_PLATFORM=offscreen /tmp/streammenu-rows        # « ok », sinon l'écart

#include "streampainter.h"

#include <QDir>
#include <QFontDatabase>
#include <QGuiApplication>

#include <cstdio>

namespace {

StreamPainter::Frame menu()
{
    StreamPainter::Frame frame;
    frame.veil = 0;
    frame.control.game = QStringLiteral("Minecraft");
    for (const char* key : { "resume", "brightness", "volume", "mic", "shot", "stats", "home", "quit", "sleep", "power" }) {
        StreamPainter::Tile tile;
        tile.key = QLatin1String(key);
        tile.label = tile.key;
        tile.value = tile.key == QLatin1String("brightness") || tile.key == QLatin1String("volume") ? 0.5 : -1;
        frame.control.tiles.append(tile);
    }
    return frame;
}

// La zone que l'anneau de focus de la tuile `focus` change dans l'image.
QRect focusBox(StreamPainter::Frame frame, QSize screen, int focus)
{
    QImage a(screen, QImage::Format_ARGB32_Premultiplied), b = a;
    frame.control.focus = focus;
    StreamPainter::paintFrame(frame, a);
    frame.control.focus = -1;
    StreamPainter::paintFrame(frame, b);
    QRect box;
    // La légende change aussi au focus Micro : elle n'est pas l'anneau de la tuile.
    const int gridBottom = screen.height() * 640 / 800;
    for (int y = 0; y < gridBottom; y++) {
        for (int x = 0; x < screen.width(); x++) {
            if (a.pixel(x, y) != b.pixel(x, y)) {
                box |= QRect(x, y, 1, 1);
            }
        }
    }
    return box;
}

int check(QSize screen)
{
    const StreamPainter::Frame frame = menu();
    int failures = 0;
    for (int tile = 0; tile < frame.control.tiles.size(); tile++) {
        // (l'anneau et l'agrandissement débordent de la tuile : on vise l'intérieur)
        const QRect box = focusBox(frame, screen, tile);
        const QRect inside = box.adjusted(box.width() / 6, box.height() / 6, -box.width() / 6, -box.height() / 6);
        for (QPoint p : { inside.topLeft(), inside.center(), inside.bottomRight() }) {
            const int got = StreamPainter::tileAt(frame.control, screen, p);
            if (got != tile) {
                std::printf("%dx%d tuile %d, (%d, %d) : tileAt=%d\n", screen.width(), screen.height(), tile, p.x(), p.y(), got);
                failures++;
            }
        }
        if (tile == 2) {   // le volume : en haut 1, en bas 0, au milieu 0,5
            const qreal top = StreamPainter::sliderAt(tile, screen, QPointF(box.center().x(), 0));
            const qreal middle = StreamPainter::sliderAt(tile, screen, box.center());
            const qreal bottom = StreamPainter::sliderAt(tile, screen, QPointF(box.center().x(), screen.height()));
            if (top != 1 || qAbs(middle - 0.5) > 0.03 || bottom != 0) {
                std::printf("%dx%d curseur : haut %.3f, milieu %.3f, bas %.3f\n", screen.width(), screen.height(), top, middle, bottom);
                failures++;
            }
        }
    }
    if (StreamPainter::tileAt(frame.control, screen, QPointF(5, 5)) != -1) {
        std::printf("%dx%d : le coin devrait être hors des tuiles\n", screen.width(), screen.height());
        failures++;
    }
    // La carte d'alimentation : chaque pastille, sous son centre (dessinée pleine si elle a le focus).
    StreamPainter::Power power;
    power.keys = QStringList { "suspend", "reboot", "poweroff" };
    power.labels = power.keys;
    const qreal k = screen.height() / 800.0, width = screen.width() / k;
    for (int i = 0; i < 3; i++) {
        const QPointF disc((width / 2 + (i - 1) * (150 + 22)) * k, (220 + 36 + 17 + 30 + 46) * k);
        if (StreamPainter::powerAt(power, screen, disc) != i) {
            std::printf("%dx%d pastille %d : powerAt=%d\n", screen.width(), screen.height(), i,
                        StreamPainter::powerAt(power, screen, disc));
            failures++;
        }
    }
    if (StreamPainter::powerAt(power, screen, QPointF(5, 5)) != -2) {
        std::printf("%dx%d : le coin devrait être hors de la carte\n", screen.width(), screen.height());
        failures++;
    }
    // Panneau Micro : les quatre lignes sous leur centre, avec et sans le pied d'accueil.
    for (bool footer : { false, true }) {
        const qreal top = footer ? 56 : 128;
        const qreal centers[] = { top + 55, top + 279, top + 380, top + 470 };
        for (int row = 0; row < StreamPainter::MicRows; row++) {
            const QPointF point(width / 2 * k, centers[row] * k);
            const int got = StreamPainter::micRowAt(screen, point, footer);
            if (got != row) {
                std::printf("%dx%d panneau Micro pied=%d ligne %d : micRowAt=%d\n",
                            screen.width(), screen.height(), footer, row, got);
                failures++;
            }
        }
        qreal gain = -1;
        StreamPainter::micRowAt(screen, QPointF((width / 2 - 205 + 404 * 0.7) * k, (top + 279) * k), footer, &gain);
        if (qAbs(gain - 0.7) > 0.01 || StreamPainter::micRowAt(screen, QPointF(0, 0), footer) != -2) {
            std::printf("%dx%d panneau Micro : curseur %.3f ou point extérieur incorrect\n", screen.width(), screen.height(), gain);
            failures++;
        }
    }
    return failures;
}

}

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    const QDir fonts(QStringLiteral("../../../../app/gui/console/fonts"));
    for (const QString& file : fonts.entryList({ QStringLiteral("Sora-*.ttf") })) {
        QFontDatabase::addApplicationFont(fonts.filePath(file));
    }
    StreamPainter::setIconRoot(QStringLiteral("../../../../app/gui/console/icons/"));
    int failures = 0;
    QImage empty;
    if (StreamPainter::paintFrame(StreamPainter::Frame(), empty)
        || !StreamPainter::paintMicBehind(StreamPainter::Frame(), QSize()).isNull()) {
        std::printf("Une image vide ne doit pas produire de rendu\n");
        failures++;
    }
    for (QSize screen : { QSize(1280, 720), QSize(1920, 1080), QSize(1280, 800) }) {
        failures += check(screen);
    }
    QImage previous;
    for (int scene = 0; scene < 15; scene++) {
        const QImage image = StreamPainter::paintMicPreview({ { "scene", scene } });
        if (image.size() != QSize(1280, 800) || image == previous) {
            std::printf("Aperçu Micro : rendu absent ou identique pour la vue %d\n", scene);
            failures++;
        }
        previous = image;
    }
    // En-tête (CPP-09) : un titre très long ou avec graphèmes composés ne doit pas déborder sur le bloc droit.
    {
        StreamPainter::Frame base = menu();
        base.control.host = QStringLiteral("PC-Salon");
        base.control.latency = QStringLiteral("4 ms");
        base.control.time = QStringLiteral("21:42");
        base.control.battery = 82;
        base.mic.chip = 1;
        base.control.game = QStringLiteral("A");
        QImage ref(QSize(1280, 800), QImage::Format_ARGB32_Premultiplied);
        StreamPainter::paintFrame(base, ref);
        base.control.game = QString::fromUtf8("Pokémon Écarlate e\u0301 🎮👨👩👧 ") + QString(80, QLatin1Char('W'));
        QImage wide(QSize(1280, 800), QImage::Format_ARGB32_Premultiplied);
        StreamPainter::paintFrame(base, wide);
        bool leaked = false;
        for (int y = 65; y < 125 && !leaked; y++) {
            for (int x = 640; x < 1280; x++) {
                if (ref.pixel(x, y) != wide.pixel(x, y)) {
                    leaked = true;
                    break;
                }
            }
        }
        if (leaked) {
            std::printf("En-tête : le titre déborde sur la droite\n");
            failures++;
        }
    }
    std::printf(failures ? "%d écart(s)\n" : "ok\n", failures);
    return failures ? 1 : 0;
}
