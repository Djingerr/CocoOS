#include "streampainter.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QEasingCurve>
#include <QFontMetricsF>
#include <QHash>
#include <QImageReader>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QTextBoundaryFinder>
#include <QTextLayout>
#include <QVector>

#include <cstring>
#include <QtMath>

namespace {

// Jetons de Theme.qml, en pixels du canevas de 800 de haut.
const qreal CANVAS_HEIGHT = 800;
const QColor INK("#F5F5F7");
const QColor INK2(245, 245, 247, qRound(0.6 * 255));
const QColor INK3(245, 245, 247, qRound(0.5 * 255));
// (l'accent du jeu : setAccent)
QColor ACCENT("#F2802A");
const QColor INK_ON_ACCENT("#1B0E04");
const QColor INK_DARK("#1C1C1E");          // texte et icônes sur une tuile claire
const qreal HOLD_SWAP_SHIFT = 16;        // Theme.holdSwapShift × la hauteur du libellé
const qreal HOLD_CHECK_SIZE = 18;
const qreal HOLD_CHECK_GAP = 8;
const qreal CHECK_STROKE = 2.4;          // sur la grille 24 × 24 de CheckMark.qml
const QColor OK("#69D08E");
const QColor FAIR("#E8C547");
const QColor POOR("#FF453A");
const qreal SHEET_DIM = 0.62;            // voile, en attendant l'image floutée
const qreal BACKDROP_DIM = 0.45;         // image floutée : luminosité 0,6 puis voile de 25 % (JeuControle)
const int BACKDROP_BLUR = 3;             // rayon du flou en boîte, en pixels de l'image réduite

// Centre de contrôle (JeuControle) : une grille de 8 colonnes de 80 px (16 entre elles),
// lignes de 80 px, centrée ; l'en-tête au-dessus, la légende en dessous.
const qreal GRID_WIDTH = 752;
const qreal GRID_TOP = 152;
const qreal GRID_CELL = 80;
const qreal GRID_GAP = 16;
const qreal TILE_RADIUS = 28;
const QColor TILE_FILL(255, 255, 255, qRound(0.10 * 255));
const QColor TILE_EDGE(255, 255, 255, qRound(0.10 * 255));
const QColor TILE_EDGE_FOCUS(255, 255, 255, qRound(0.55 * 255));
const QColor TILE_RING(245, 245, 247, qRound(0.28 * 255));
const qreal TILE_RING_WIDTH = 4;
const qreal TILE_FOCUS_SCALE = 1.03;
const QColor TILE_ICON_FILL(255, 255, 255, qRound(0.14 * 255));
const QColor SLIDER_FILL(245, 245, 247, qRound(0.94 * 255));
const QColor RESUME_SUB(0, 0, 0, qRound(0.55 * 255));
const QColor RESUME_GLYPH(0, 0, 0, qRound(0.4 * 255));
const QColor SUB_INK(245, 245, 247, qRound(0.62 * 255));
const QColor STATUS_INK(245, 245, 247, qRound(0.65 * 255));
const qreal HEADER_CENTER = 100;         // milieu de l'en-tête (haut 72, vignette de 56)
const qreal LEGEND_TOP = 680;
const qreal MIC_LEGEND_TOP = 753;
const qreal LEGEND_SIZE = 13;
const qreal LEGEND_GAP = 24;
const qreal LEGEND_GLYPH_GAP = 8;
const QColor LEGEND_INK(245, 245, 247, qRound(0.65 * 255));
const QColor GLYPH_EDGE(245, 245, 247, qRound(0.45 * 255));
const qreal GLYPH_SIZE = 22;
const qreal GLYPH_BORDER = 1;
const qreal GLYPH_FONT_SIZE = 11;
const qreal GLYPH_SYMBOL_SCALE = 0.42;
const qreal GLYPH_PILL_PAD = 7;
// Entrée (MotionMenuJeu) : chaque tuile 35 ms après la précédente, fondu de 380 ms, échelle de
// 0,9 à 1 au ressort (560 ms) ; l'en-tête après 60 ms (fondu 380, 10 px vers le bas en 520).
// Fermeture : fondu de 220 ms, échelle vers 0,9 (260 ms).
const qreal ENTRY_STAGGER = 35;
const qreal ENTRY_FADE = 380;
const qreal ENTRY_MOVE = 560;
const qreal ENTRY_FROM = 0.9;
const qreal HEADER_DELAY = 60;
const qreal HEADER_MOVE = 520;
const qreal HEADER_SHIFT = 10;
const qreal CLOSE_FADE = 220;
const qreal CLOSE_MOVE = 260;
// Menu d'alimentation (MenuAlimentation) : carte centrée de 600 × 330, trois pastilles.
const qreal POWER_WIDTH = 600;
const qreal POWER_HEIGHT = 330;
const qreal POWER_TOP = 220;
const qreal POWER_RADIUS = 36;
const QColor POWER_FILL(44, 44, 46, qRound(0.84 * 255));
const QColor POWER_DIM(0, 0, 0, qRound(0.45 * 255));
const qreal POWER_ITEM = 150;
const qreal POWER_GAP = 22;
const qreal POWER_DISC = 92;
const qreal POWER_DISC_FOCUS = 1.08;
const QColor POWER_DISC_FILL(255, 255, 255, qRound(0.12 * 255));
const QColor POWER_LABEL(245, 245, 247, qRound(0.7 * 255));
const QColor POWER_NOTE(245, 245, 247, qRound(0.55 * 255));
const qreal POWER_FROM = 0.96;           // la carte arrive d'une échelle de 0,96
const qreal POWER_RECEDE = 0.7;          // derrière elle, le centre de contrôle s'estompe d'autant
const qreal LEGEND_BOTTOM = 34;          // légende de la carte : centrée en bas

// Statistiques détaillées : panneau de débogage façon F3 (police à chasse fixe, un fond noir par
// ligne, pas de verre) ; et la pastille compacte (StatsOverlay).
const qreal STATS_MARGIN = 24;
const qreal STATS_WIDTH = 440;
const int STATS_HISTORY_POINTS = 60;      // le graphique : les 60 dernières secondes (StreamMenu en garde autant)
const QColor STATS_EDGE(255, 255, 255, qRound(0.12 * 255));
const qreal DBG_PAD = 8;
const qreal DBG_TITLE = 18;
const qreal DBG_KEYS = 46;
const qreal DBG_LEGEND = 15;
const qreal DBG_GRAPH = 100;
const qreal DBG_NOTE = 15;
const qreal DBG_ROW = 15;
const QColor DBG_FILL(0, 0, 0, 150);
const QColor DBG_GRAPH_FILL(0, 0, 0, 120);
const QColor DBG_GRID(255, 255, 255, 40);
const QColor DBG_DROP(255, 69, 58, 210);
const QColor DBG_STALL(242, 128, 42, 120);
const qreal COMPACT_HEIGHT = 34;
const qreal COMPACT_PAD = 14;
const qreal COMPACT_GAP = 14;
const QColor COMPACT_FILL(20, 20, 22, qRound(0.55 * 255));
QColor ACCENT_SOFT(242, 128, 42, qRound(0.22 * 255));   // accent à 22 % (pastille, courbe)
// Bannière en haut (MotionAlertes : 64 px ; MotionReseau : 56), carte de la manette, capture.
const qreal BANNER_TOP = 22;
const qreal TOP_STRIP = 180;             // la bande du haut : bannières, volume, île, ombres comprises
const QColor BANNER_FILL(28, 28, 30, qRound(0.8 * 255));
const QColor BANNER_DISC(255, 255, 255, qRound(0.1 * 255));
const qreal BANNER_SHIFT = 24;           // elle descend d'autant en arrivant…
const qreal BANNER_FROM = 0.9;           // …et grandit depuis 0,9
const qreal PAUSE_WIDTH = 420;
const qreal PAUSE_TOP = 230;
const qreal PAUSE_RADIUS = 32;
const qreal PAUSE_FROM = 0.94;
const qreal SHOT_SCALE = 0.15;           // la vignette : 15 % de l'écran, en bas à gauche
const qreal SHOT_LEFT = 32;
const qreal SHOT_BOTTOM = 32;
const qreal SHOT_BORDER = 3;             // filet clair (20 px à l'échelle de l'image entière)
const qreal SHOT_RADIUS = 12;
const QColor SHOT_LABEL_FILL(28, 28, 30, qRound(0.72 * 255));
const qreal HUD_WIDTH = 220;
const qreal HUD_TOP = 14;
const qreal HUD_SIDE = 120;              // de son bord d'écran (à gauche, à droite)
const qreal HUD_THIN = 10;
const qreal HUD_THICK = 48;
const qreal HUD_BUMP_HEIGHT = 6;         // en butée : 6 px moins haute…
const qreal HUD_BUMP_WIDTH = 0.07;       // …et 7 % plus large
const QColor HUD_FILL(40, 40, 42, qRound(0.62 * 255));

// Micro (docs/design/micro/tokens.json).
const qreal MIC_PANEL_WIDTH = 560;
const qreal MIC_PANEL_TOP = 128;
const qreal MIC_PANEL_TOP_FOOTER = 56;
const qreal MIC_PANEL_HEIGHT = 535;      // les captures G, pied ôté ; 601 avec le pied
const qreal MIC_PANEL_FOOTER = 66;       // pied de 44 et son écart de 22
const qreal MIC_PANEL_RADIUS = 36;
const qreal MIC_PANEL_PAD = 29;          // marge de 28 et filet de 1
const QColor MIC_PANEL_FILL(44, 44, 46, qRound(0.82 * 255));
const QColor MIC_PANEL_EDGE(255, 255, 255, qRound(0.1 * 255));
const qreal MIC_INNER = 502;             // largeur utile
const int MIC_SEGMENTS = 36;
const qreal MIC_SEGMENT = 11;
const qreal MIC_SEGMENT_GAP = 3;
const qreal MIC_METER_HEIGHT = 28;
const qreal MIC_METER_SCALE = 504;
const QColor MIC_SEGMENT_OFF(255, 255, 255, qRound(0.1 * 255));
const QColor MIC_SILENT(245, 245, 247, qRound(0.45 * 255));
const QColor MIC_SECTION(245, 245, 247, qRound(0.5 * 255));
const QColor MIC_FOCUS_RING(245, 245, 247, qRound(0.5 * 255));
const QColor MIC_SWITCH_OFF(120, 120, 128, qRound(0.32 * 255));
const QColor MIC_SUB(245, 245, 247, qRound(0.55 * 255));
const QColor MIC_DISC_OFF(255, 255, 255, qRound(0.14 * 255));
const QColor MIC_TILE_SUB_ON_LIGHT(0, 0, 0, qRound(0.55 * 255));
const qreal MIC_TILE_PRESS = 0.96;
const qreal VOLUME_TILE_PRESS = 0.95;    // tuile Volume enfoncée (SPEC du mixeur §1)…
const qreal VOLUME_TILE_HOLD = 1.03;     // …puis maintenue
const QColor MIXER_FILL_MUTED(245, 245, 247, qRound(0.18 * 255));   // remplissage d'un son coupé
const qreal MIC_BEHIND_SCALE = 0.96;
const qreal MIC_BEHIND_OPACITY = 0.35;
const qreal MIC_CHIP_SLIDE = 12;
const qreal MIC_RISE = 12;
const int MIC_BEHIND_BLUR_DIVISOR = 8;
const int MIC_GLASS_BLUR_DIVISOR = 32;   // sous le verre : « backdrop-filter: blur(40px) »
const int MIC_SHADOW_RASTER_DIVISOR = 16;
const int MIC_SHADOW_BLUR_DIVISOR = 64;  // « box-shadow: 0 40px 100px rgba(0,0,0,0.55) »
const qreal MIC_SHADOW_OFFSET = 40;
const qreal MIC_SHADOW_OPACITY = 0.55;
const qreal MIC_ISLAND_HEIGHT = 66;      // 64 et le filet de chaque côté
const qreal MIC_ISLAND_BOUNCE = 0.025;   // Theme.islandBounce - 1
const qreal MIC_ISLAND_SHADOW_DY = 14;   // « 0 14px 36px rgba(0,0,0,0.4) »
const qreal MIC_ISLAND_SHADOW_BLUR = 36;
const qreal MIC_ISLAND_SHADOW_ALPHA = 0.4;
const qreal MIC_PILL_SHADOW_DY = 10;     // « 0 10px 28px rgba(0,0,0,0.35) »
const qreal MIC_PILL_SHADOW_BLUR = 28;
const qreal MIC_PILL_SHADOW_ALPHA = 0.35;
const qreal MIC_BADGE_SHADOW_DY = 6;     // « 0 6px 18px rgba(0,0,0,0.25) »
const qreal MIC_BADGE_SHADOW_BLUR = 18;
const qreal MIC_BADGE_SHADOW_ALPHA = 0.25;
// Aperçu uniquement, copies des jetons Theme.micPreview*.
const qreal MIC_PREVIEW_WIDTH = 1280; // Theme.canvasWidth
const qreal MIC_PREVIEW_HOLD = 0.6;   // l'appui maintenu, figé en cours
const QColor MIC_PREVIEW_SKY_TOP("#7FB6DE");
const QColor MIC_PREVIEW_SKY_MIDDLE("#BFDDF0");
const QColor MIC_PREVIEW_GROUND("#6E9F55");
const QColor MIC_PREVIEW_GROUND_BOTTOM("#3A2B1D");

// Les tailles sont en points sur une image à 72 ppp (1 point = 1 pixel) : QFont
// n'accepte que des tailles de pixel entières, le canevas a des demi-pixels.
QFont sora(qreal size, QFont::Weight weight = QFont::Normal, qreal spacing = 0)
{
    QFont font(QStringLiteral("Sora"));
    font.setPointSizeF(size);
    font.setWeight(weight);
    font.setHintingPreference(QFont::PreferNoHinting);
    if (spacing != 0) {
        font.setLetterSpacing(QFont::AbsoluteSpacing, spacing);
    }
    return font;
}

// Glyphe d'un bouton désigné par sa position (A en bas, B à droite…), comme
// ButtonGlyph.qml : lettres inversées sur une Nintendo, symboles sur une PlayStation ;
// "◀▶" et "▲▼" : une pastille à deux flèches.
qreal glyphWidth(const QString& button)
{
    return button.size() > 1 && button.at(0).unicode() > 0x2000 ? GLYPH_SIZE + 2 * GLYPH_PILL_PAD : GLYPH_SIZE;
}

void drawGlyph(QPainter& p, QPointF topLeft, const QString& button, const QString& layout, const QColor& ink,
               const QColor& edge, qreal size = GLYPH_SIZE, qreal fontSize = GLYPH_FONT_SIZE)
{
    static const QHash<QString, QString> nintendo = { { "A", "B" }, { "B", "A" }, { "X", "Y" }, { "Y", "X" } };
    static const QHash<QString, QString> playstation = { { "A", "cross" }, { "B", "circle" },
                                                         { "X", "square" }, { "Y", "triangle" } };
    const QString face = layout == QLatin1String("nintendo") ? nintendo.value(button, button)
                       : layout == QLatin1String("playstation") ? playstation.value(button, button)
                       : button;
    const bool arrows = button.size() > 1 && button.at(0).unicode() > 0x2000;
    const QRectF r(topLeft, QSizeF(arrows ? glyphWidth(button) * size / GLYPH_SIZE : size, size));
    const QPointF c = r.center();
    const qreal symbol = size * GLYPH_SYMBOL_SCALE;
    const qreal half = GLYPH_BORDER / 2;

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(edge, GLYPH_BORDER, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawRoundedRect(r.adjusted(half, half, -half, -half), size / 2 - half, size / 2 - half);
    p.setPen(QPen(ink, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

    if (arrows) {
        // Deux petits triangles pleins, côte à côte (◀▶) ou l'un sur l'autre (▲▼).
        const bool vertical = button.at(0) == QChar(0x25B2);
        const qreal t = size * 0.18;
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        for (int side = -1; side <= 1; side += 2) {
            QPolygonF tri;
            if (vertical) {
                const QPointF o = c + QPointF(0, side * t * 0.9);
                tri << o + QPointF(-t, -side * t * 0.5) << o + QPointF(t, -side * t * 0.5) << o + QPointF(0, side * t * 0.6);
            }
            else {
                const QPointF o = c + QPointF(side * t * 1.1, 0);
                tri << o + QPointF(-side * t * 0.5, -t) << o + QPointF(-side * t * 0.5, t) << o + QPointF(side * t * 0.6, 0);
            }
            p.drawPolygon(tri);
        }
    }
    else if (face == QLatin1String("cross")) {
        const qreal arm = symbol * 1.15 / 2 / M_SQRT2;
        p.drawLine(c + QPointF(-arm, -arm), c + QPointF(arm, arm));
        p.drawLine(c + QPointF(-arm, arm), c + QPointF(arm, -arm));
    }
    else if (face == QLatin1String("circle")) {
        const qreal radius = symbol * 0.95 / 2;
        p.drawEllipse(c, radius, radius);
    }
    else if (face == QLatin1String("square")) {
        const qreal side = symbol * 0.8;
        p.drawRoundedRect(QRectF(c.x() - side / 2, c.y() - side / 2, side, side), 1, 1);
    }
    else if (face == QLatin1String("triangle")) {
        const qreal h = symbol * 0.88;
        const QPointF points[] = { { c.x(), c.y() - h / 2 }, { c.x() + symbol / 2, c.y() + h / 2 },
                                   { c.x() - symbol / 2, c.y() + h / 2 } };
        p.drawPolygon(points, 3);
    }
    else {
        QFont font(QStringLiteral("Sora"));
        font.setPointSizeF(fontSize);
        font.setWeight(QFont::DemiBold);
        font.setHintingPreference(QFont::PreferNoHinting);
        p.setFont(font);
        p.setPen(ink);
        p.drawText(r, Qt::AlignCenter, face);
    }
}

// Police à chasse fixe du panneau de débogage (taille en points = pixels du canevas).
QFont mono(qreal size, bool bold = false)
{
    QFont font(QStringLiteral("monospace"));
    font.setStyleHint(QFont::Monospace);
    font.setFixedPitch(true);
    font.setPointSizeF(size);
    font.setBold(bold);
    font.setHintingPreference(QFont::PreferNoHinting);
    return font;
}

QColor levelColor(int level)
{
    return level >= 2 ? POOR : level == 1 ? FAIR : OK;
}

// Taille des statistiques, en pixels du canevas.
QSizeF statsSize(const StreamPainter::Stats& stats, QPaintDevice* device)
{
    if (stats.mode == StreamPainter::Stats::Compact) {
        const QFont font = sora(12, QFont::DemiBold);
        qreal width = 2 * COMPACT_PAD + 6 + 6;
        for (const QString& item : stats.compact) {
            width += QFontMetricsF(font, device).horizontalAdvance(item) + COMPACT_GAP;
        }
        return QSizeF(width - COMPACT_GAP, COMPACT_HEIGHT);
    }
    int rows = 0, rules = 0;
    for (const QString& label : stats.labels) {
        label.isEmpty() ? rules++ : rows++;
    }
    return QSizeF(STATS_WIDTH, DBG_TITLE + DBG_KEYS + DBG_LEGEND + DBG_GRAPH + DBG_NOTE + (rows + rules) * DBG_ROW + 2 * DBG_PAD);
}

// Le graphique : toutes les courbes en ms sur une même échelle (le haut = la plus grande valeur
// vue, arrondie), les images perdues en barres rouges depuis le bas, un gel du flux en bande
// orange, les images par seconde en pointillé blanc (échelle propre, 0 → max).
void drawDebugGraph(QPainter& p, const StreamPainter::Stats& stats, const QRectF& box)
{
    p.fillRect(box, DBG_GRAPH_FILL);
    qreal top = 10;
    int count = 0;
    for (const StreamPainter::Stats::Curve& curve : stats.curves) {
        count = qMax(count, int(curve.v.size()));
        for (qreal v : curve.v) top = qMax(top, v);
    }
    count = qMax(count, int(stats.fps.size()));
    if (count < 2) {
        return;
    }
    // Échelle : 10, 20, 50, 100, 200… (suite 1-2-5) pour que les repères restent lisibles d'une seconde à l'autre.
    qreal scale = 10;
    for (qreal decade = 10; scale < top * 1.05; decade *= 10) {
        for (qreal step : { 1.0, 2.0, 5.0 }) {
            scale = decade * step;
            if (scale >= top * 1.05) break;
        }
    }
    const auto xAt = [&](int i, int n) { return box.right() - box.width() * (n - 1 - i) / (STATS_HISTORY_POINTS - 1); };
    const auto yAt = [&](qreal v) { return box.bottom() - 2 - (box.height() - 4) * qMin(v, scale) / scale; };

    p.setFont(mono(9));
    for (int step = 1; step <= 3; step++) {   // repères : 1/4, 1/2, 3/4
        const qreal y = box.bottom() - box.height() * step / 4;
        p.fillRect(QRectF(box.left(), y, box.width(), 1), DBG_GRID);
    }
    for (int i = 0; i < stats.stalls.size(); i++) {
        if (stats.stalls[i] > 0) {
            const qreal x = xAt(i, stats.stalls.size());
            p.fillRect(QRectF(x - 2.5, box.top(), 5, box.height()), DBG_STALL);
        }
    }
    qreal maxDrop = 1;
    for (qreal v : stats.drops) maxDrop = qMax(maxDrop, v);
    for (int i = 0; i < stats.drops.size(); i++) {
        if (stats.drops[i] > 0) {
            const qreal x = xAt(i, stats.drops.size());
            const qreal h = 10 + (box.height() * 0.55 - 10) * qMin(stats.drops[i], 5.0) / 5.0;
            p.fillRect(QRectF(x - 1.5, box.bottom() - h, 3, h), DBG_DROP);
        }
    }
    if (stats.fps.size() > 1) {
        qreal fpsTop = 1;
        for (qreal v : stats.fps) fpsTop = qMax(fpsTop, v);
        QPainterPath path;
        for (int i = 0; i < stats.fps.size(); i++) {
            const QPointF pt(xAt(i, stats.fps.size()), box.bottom() - 2 - (box.height() - 4) * 0.85 * stats.fps[i] / fpsTop);
            i == 0 ? path.moveTo(pt) : path.lineTo(pt);
        }
        QPen dashed(QColor(255, 255, 255, 150), 1, Qt::DashLine);
        p.setBrush(Qt::NoBrush);
        p.setPen(dashed);
        p.drawPath(path);
    }
    for (const StreamPainter::Stats::Curve& curve : stats.curves) {
        if (curve.v.size() < 2) {
            continue;
        }
        QPainterPath path;
        for (int i = 0; i < curve.v.size(); i++) {
            const QPointF pt(xAt(i, curve.v.size()), yAt(curve.v[i]));
            i == 0 ? path.moveTo(pt) : path.lineTo(pt);
        }
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(curve.color, 1.4, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
        p.drawPath(path);
    }
    p.setPen(QColor(255, 255, 255, 170));
    p.setFont(mono(9));
    p.drawText(QRectF(box.left() + 3, box.top() + 1, 80, 11), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("%1 ms").arg(scale));
    p.drawText(QRectF(box.left() + 3, box.bottom() - 12, 20, 11), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("0"));
}

qreal textWidth(QPainter& p, const QString& text, const QFont& font);
QString elideText(QPainter& p, const QString& text, const QFont& font, qreal maxWidth);

void drawStats(QPainter& p, const StreamPainter::Stats& stats, qreal opacity)
{
    if (stats.mode == StreamPainter::Stats::Hidden || stats.total < 0 || opacity <= 0) {
        return;
    }
    p.save();
    p.setOpacity(opacity);
    const QSizeF size = statsSize(stats, p.device());
    const QRectF box(QPointF(STATS_MARGIN, STATS_MARGIN), size);
    p.setPen(QPen(STATS_EDGE, 1));
    const auto text = [&](const QRectF& r, int align, const QString& t, const QFont& f, const QColor& c) {
        p.setFont(f);
        p.setPen(c);
        p.drawText(r, align | Qt::TextSingleLine, t);
    };
    const QColor ink2(245, 245, 247, qRound(0.6 * 255));

    if (stats.mode == StreamPainter::Stats::Compact) {
        p.setBrush(COMPACT_FILL);
        p.drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), COMPACT_HEIGHT / 2, COMPACT_HEIGHT / 2);
        const QFont font = sora(12, QFont::DemiBold);
        qreal x = box.x() + COMPACT_PAD;
        p.setPen(Qt::NoPen);
        p.setBrush(ACCENT);
        p.drawEllipse(QRectF(x, box.center().y() - 3, 6, 6));
        x += 12;
        for (int i = 0; i < stats.compact.size(); i++) {
            const qreal w = QFontMetricsF(font, p.device()).horizontalAdvance(stats.compact[i]);
            text(QRectF(x, box.y(), w + 1, box.height()), Qt::AlignLeft | Qt::AlignVCenter, stats.compact[i], font,
                 i == 0 ? INK : ink2);
            x += w + COMPACT_GAP;
        }
        p.restore();
        return;
    }

    // Détaillées : un fond noir par bloc, comme les lignes du F3 de Minecraft.
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::NoBrush);
    const qreal x = box.x() + DBG_PAD, width = box.width() - 2 * DBG_PAD;
    qreal y = box.y();
    p.fillRect(QRectF(box.x(), y, box.width(), DBG_TITLE), DBG_FILL);
    text(QRectF(x, y, width, DBG_TITLE), Qt::AlignLeft | Qt::AlignVCenter, elideText(p, stats.title, mono(11, true), width), mono(11, true), QColor(255, 255, 85));
    y += DBG_TITLE;

    // Les chiffres clés, en gros, colorés selon leur gravité.
    p.fillRect(QRectF(box.x(), y, box.width(), DBG_KEYS), DBG_FILL);
    if (!stats.keys.isEmpty()) {
        const qreal cell = width / stats.keys.size();
        for (int i = 0; i < stats.keys.size(); i++) {
            const StreamPainter::Stats::Key& key = stats.keys[i];
            const QRectF r(x + i * cell, y, cell, DBG_KEYS);
            text(r.adjusted(0, 4, 0, 0), Qt::AlignLeft | Qt::AlignTop, key.label, mono(10), QColor(170, 170, 170));
            text(r.adjusted(0, 17, 0, 0), Qt::AlignLeft | Qt::AlignTop, key.value, mono(19, true), levelColor(key.level));
        }
    }
    y += DBG_KEYS;

    // La légende (une pastille de couleur et la dernière valeur par courbe), puis le graphique.
    p.fillRect(QRectF(box.x(), y, box.width(), DBG_LEGEND), DBG_FILL);
    qreal lx = x;
    const QFont legend = mono(10);
    for (const StreamPainter::Stats::Curve& curve : stats.curves) {
        const QString label = curve.name + QLatin1Char(' ') + curve.value;
        const qreal w = QFontMetricsF(legend, p.device()).horizontalAdvance(label);
        p.fillRect(QRectF(lx, y + 5, 8, 5), curve.color);
        text(QRectF(lx + 11, y, w + 2, DBG_LEGEND), Qt::AlignLeft | Qt::AlignVCenter, label, legend, QColor(230, 230, 230));
        lx += w + 21;
    }
    y += DBG_LEGEND;
    drawDebugGraph(p, stats, QRectF(box.x(), y, box.width(), DBG_GRAPH));
    y += DBG_GRAPH;
    p.fillRect(QRectF(box.x(), y, box.width(), DBG_NOTE), DBG_FILL);
    text(QRectF(x, y, width, DBG_NOTE), Qt::AlignLeft | Qt::AlignVCenter, stats.graphNote, mono(9), QColor(150, 150, 150));
    y += DBG_NOTE;

    // Le détail, une ligne par mesure, la valeur alignée à droite.
    const QFont row = mono(11);
    for (int i = 0; i < stats.labels.size(); i++) {
        p.fillRect(QRectF(box.x(), y, box.width(), DBG_ROW), DBG_FILL);
        if (stats.labels[i].isEmpty()) {
            p.fillRect(QRectF(x, y + DBG_ROW / 2, width, 1), QColor(255, 255, 255, 50));
        }
        else {
            text(QRectF(x, y, width, DBG_ROW), Qt::AlignLeft | Qt::AlignVCenter, stats.labels[i], row, QColor(170, 170, 170));
            text(QRectF(x, y, width, DBG_ROW), Qt::AlignRight | Qt::AlignVCenter, stats.values.value(i), row, QColor(255, 255, 255));
        }
        y += DBG_ROW;
    }
    p.fillRect(QRectF(box.x(), y, box.width(), DBG_PAD), DBG_FILL);
    p.restore();
}

// Une image à 72 ppp (1 point = 1 pixel) et un peintre à l'échelle du canevas.
QImage canvasImage(QSize size)
{
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.setDotsPerMeterX(2835);
    image.setDotsPerMeterY(2835);
    return image;
}

void beginCanvas(QPainter& p, QSize screen)
{
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    const qreal scale = screen.height() / CANVAS_HEIGHT;
    p.scale(scale, scale);
}

// Flou en boîte, ligne par ligne puis colonne par colonne, bords prolongés.
void boxBlur(QImage& image, int radius)
{
    const int width = image.width(), height = image.height();
    const int stride = image.bytesPerLine() / 4;
    QRgb* bits = reinterpret_cast<QRgb*>(image.bits());
    QVector<QRgb> line(qMax(width, height));
    const int count = 2 * radius + 1;
    for (int pass = 0; pass < 2; pass++) {
        const bool rows = pass == 0;
        const int lines = rows ? height : width, length = rows ? width : height;
        const int step = rows ? 1 : stride;
        for (int i = 0; i < lines; i++) {
            QRgb* start = bits + (rows ? i * stride : i);
            for (int j = 0; j < length; j++) {
                line[j] = start[j * step];
            }
            int r = 0, g = 0, b = 0;
            for (int k = -radius; k <= radius; k++) {
                const QRgb c = line[qBound(0, k, length - 1)];
                r += qRed(c); g += qGreen(c); b += qBlue(c);
            }
            for (int j = 0; j < length; j++) {
                start[j * step] = qRgb(r / count, g / count, b / count);
                const QRgb out = line[qMax(j - radius, 0)];
                const QRgb in = line[qMin(j + radius + 1, length - 1)];
                r += qRed(in) - qRed(out); g += qGreen(in) - qGreen(out); b += qBlue(in) - qBlue(out);
            }
        }
    }
}

}

QImage StreamPainter::blurred(QImage small, QSize screen)
{
    small = small.convertToFormat(QImage::Format_RGB32);
    for (int pass = 0; pass < 3; pass++) {   // trois passes : presque un flou gaussien
        boxBlur(small, BACKDROP_BLUR);
    }
    // Agrandie en deux temps : d'un coup, l'interpolation laisserait voir la grille.
    QImage backdrop = small.scaled(small.size() * 2, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    boxBlur(backdrop, 1);
    backdrop = backdrop.scaled(screen, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                       .convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter p(&backdrop);
    p.fillRect(backdrop.rect(), QColor(0, 0, 0, qRound(BACKDROP_DIM * 255)));
    return backdrop;
}

QColor StreamPainter::networkColor(int latencyMs, int jitterMs)
{
    if (latencyMs <= 0) {
        return INK3;
    }
    const int jitter = qMax(0, jitterMs);
    if (latencyMs <= 20 && jitter <= 5) {
        return OK;
    }
    if (latencyMs <= 50 && jitter <= 15) {
        return FAIR;
    }
    return POOR;
}

namespace {

QColor mix(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t, a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

qreal ease(QEasingCurve::Type type, qreal t)
{
    return QEasingCurve(type).valueForProgress(qBound<qreal>(0, t, 1));
}

// La coche de CheckMark.qml (polyligne sur une grille 24 × 24), tracée jusqu'à `drawn`.
void drawCheck(QPainter& p, const QRectF& box, const QColor& color, qreal drawn)
{
    const qreal unit = box.width() / 24;
    const QPointF points[] = { { 4.5, 12.5 }, { 9.3, 17.3 }, { 19.5, 7 } };
    const qreal legs[] = { QLineF(points[0], points[1]).length(), QLineF(points[1], points[2]).length() };
    qreal left = drawn * (legs[0] + legs[1]);
    QPainterPath path(box.topLeft() + points[0] * unit);
    for (int i = 0; i < 2 && left > 0; i++) {
        const qreal t = qMin<qreal>(1, left / legs[i]);
        path.lineTo(box.topLeft() + (points[i] + (points[i + 1] - points[i]) * t) * unit);
        left -= legs[i];
    }
    p.save();
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(color, CHECK_STROKE * unit, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(path);
    p.restore();
}

// Icônes (SVG blancs d'icons/), rendues à la taille de l'écran puis teintées.
QString s_iconRoot = QStringLiteral(":/gui/console/icons/");
qreal s_pixelScale = 1;                     // pixels de l'écran par pixel du canevas

QImage icon(const QString& name, QSizeF size, const QColor& color)
{
    static QHash<QString, QImage> cache;
    const QSize px(qMax(1, qRound(size.width() * s_pixelScale)), qMax(1, qRound(size.height() * s_pixelScale)));
    const QString key = QStringLiteral("%1/%2x%3/%4").arg(name).arg(px.width()).arg(px.height()).arg(color.rgba());
    auto found = cache.constFind(key);
    if (found != cache.constEnd()) {
        return *found;
    }
    QImageReader reader(s_iconRoot + name + QStringLiteral(".svg"));
    reader.setScaledSize(px);
    QImage image = reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (!image.isNull()) {
        QPainter tint(&image);
        tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
        tint.fillRect(image.rect(), color);
    }
    cache.insert(key, image);
    return image;
}

void drawIcon(QPainter& p, const QString& name, QPointF center, QSizeF size, const QColor& color)
{
    const QImage image = icon(name, size, color);
    if (!image.isNull()) {
        p.drawImage(QRectF(center.x() - size.width() / 2, center.y() - size.height() / 2, size.width(), size.height()), image);
    }
}

void drawIcon(QPainter& p, const QString& name, QPointF center, qreal size, const QColor& color)
{
    drawIcon(p, name, center, QSizeF(size, size), color);
}

int graphemeCount(const QString& text)
{
    int count = 0;
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    while (finder.toNextBoundary() != -1) {
        count++;
    }
    return count;
}

// Qt ignore ici setLetterSpacing : les interlettrages de la maquette sont posés à la main,
// graphème par graphème, le crénage gardé (l'avance de ce qui précède).
qreal textWidth(QPainter& p, const QString& text, const QFont& font)
{
    if (text.isEmpty()) {
        return 0;
    }
    QFont plain = font;
    plain.setLetterSpacing(QFont::AbsoluteSpacing, 0);
    const qreal advance = QFontMetricsF(plain, p.device()).horizontalAdvance(text);
    if (font.letterSpacing() == 0) {
        return advance;
    }
    return advance + qMax<int>(0, graphemeCount(text) - 1) * font.letterSpacing();
}

QString elideText(QPainter& p, const QString& text, const QFont& font, qreal maxWidth)
{
    if (text.isEmpty() || maxWidth <= 0) {
        return QString();
    }
    if (textWidth(p, text, font) <= maxWidth) {
        return text;
    }
    if (font.letterSpacing() == 0) {
        return QFontMetricsF(font, p.device()).elidedText(text, Qt::ElideRight, maxWidth);
    }
    const QString ellipsis = QString(QChar(0x2026));
    if (textWidth(p, ellipsis, font) > maxWidth) {
        return QString();
    }
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    int bestEnd = 0;
    for (int next = finder.toNextBoundary(); next != -1; next = finder.toNextBoundary()) {
        const QString candidate = text.left(next) + ellipsis;
        if (textWidth(p, candidate, font) > maxWidth) {
            break;
        }
        bestEnd = next;
    }
    return bestEnd > 0 ? text.left(bestEnd) + ellipsis : ellipsis;
}

void drawText(QPainter& p, const QRectF& box, int align, const QString& text, const QFont& font, const QColor& color)
{
    p.setPen(color);
    if (text.isEmpty()) {
        return;
    }
    if (font.letterSpacing() == 0) {
        p.setFont(font);
        p.drawText(box, align | Qt::TextSingleLine, text);
        return;
    }
    QFont plain = font;
    plain.setLetterSpacing(QFont::AbsoluteSpacing, 0);
    p.setFont(plain);
    const QFontMetricsF metrics(plain, p.device());
    const qreal width = textWidth(p, text, font);
    qreal x = align & Qt::AlignRight ? box.right() - width : align & Qt::AlignHCenter ? box.center().x() - width / 2 : box.x();
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    int prev = 0;
    int g = 0;
    for (int next = finder.toNextBoundary(); next != -1; prev = next, next = finder.toNextBoundary(), g++) {
        const QString grapheme = text.mid(prev, next - prev);
        const qreal gx = x + metrics.horizontalAdvance(text.left(prev)) + g * font.letterSpacing();
        const qreal gw = qMax(metrics.maxWidth() * 2, metrics.horizontalAdvance(grapheme) * 2);
        p.drawText(QRectF(gx, box.y(), gw, box.height()),
                   Qt::AlignLeft | (align & Qt::AlignVertical_Mask) | Qt::TextSingleLine, grapheme);
    }
}

// Courbes CocoOS : curveMain et le ressort des dialogues (Theme.curveSpring).
qreal curve(qreal t, QPointF c1, QPointF c2)
{
    QEasingCurve easing(QEasingCurve::BezierSpline);
    easing.addCubicBezierSegment(c1, c2, QPointF(1, 1));
    return easing.valueForProgress(qBound<qreal>(0, t, 1));
}
qreal curveMain(qreal t) { return curve(t, QPointF(0.32, 0.72), QPointF(0, 1)); }
qreal curveSpring(qreal t) { return curve(t, QPointF(0.3, 1.25), QPointF(0.4, 1)); }

const char* const TILE_ORDER[] = { "resume", "brightness", "volume", "mic", "shot", "stats", "home", "quit", "sleep", "power" };
const int TILE_COUNT = 10;
// Place de chaque tuile dans la grille : colonne, ligne, largeur, hauteur (en cases).
const int TILE_CELLS[][4] = { { 0, 0, 4, 2 }, { 4, 0, 2, 4 }, { 6, 0, 2, 4 }, { 0, 2, 2, 2 }, { 2, 2, 2, 1 }, { 2, 3, 2, 1 },
                              { 0, 4, 2, 1 }, { 2, 4, 2, 1 }, { 4, 4, 2, 1 }, { 6, 4, 2, 1 } };

qreal canvasWidth(QSize screen)
{
    return screen.width() * CANVAS_HEIGHT / screen.height();
}

int cellsOf(const QString& key)
{
    for (int i = 0; i < TILE_COUNT; i++) {
        if (key == QLatin1String(TILE_ORDER[i])) {
            return i;
        }
    }
    return -1;
}

QRectF tileRect(const QString& key, qreal width)
{
    const int i = cellsOf(key);
    if (i < 0) {
        return QRectF();
    }
    const qreal step = GRID_CELL + GRID_GAP;
    const qreal left = (width - GRID_WIDTH) / 2;
    return QRectF(left + TILE_CELLS[i][0] * step, GRID_TOP + TILE_CELLS[i][1] * step,
                  TILE_CELLS[i][2] * step - GRID_GAP, TILE_CELLS[i][3] * step - GRID_GAP);
}

QRectF powerCard(qreal width)
{
    return QRectF((width - POWER_WIDTH) / 2, POWER_TOP, POWER_WIDTH, POWER_HEIGHT);
}

// Les pastilles de la carte d'alimentation, centrées dans la carte.
QRectF powerItem(const StreamPainter::Power& power, int i, qreal width)
{
    const QRectF card = powerCard(width);
    const qreal total = power.keys.size() * POWER_ITEM + (power.keys.size() - 1) * POWER_GAP;
    const qreal x = card.center().x() - total / 2 + i * (POWER_ITEM + POWER_GAP);
    return QRectF(x, card.y() + 36 + 17 + 30, POWER_ITEM, POWER_DISC + 14 + 20);
}

// Une légende centrée : glyphe, libellé ; à la ligne `top`.
void drawLegend(QPainter& p, const QList<QPair<QString, QString>>& hints, qreal width, qreal top,
                const QString& layout, qreal gap = LEGEND_GAP)
{
    const QFont font = sora(LEGEND_SIZE, QFont::Medium);
    qreal total = -gap;
    for (const auto& hint : hints) {
        total += gap + glyphWidth(hint.first) + LEGEND_GLYPH_GAP + textWidth(p, hint.second, font);
    }
    qreal x = (width - total) / 2;
    for (const auto& hint : hints) {
        drawGlyph(p, QPointF(x, top), hint.first, layout, INK, GLYPH_EDGE);
        x += glyphWidth(hint.first) + LEGEND_GLYPH_GAP;
        const qreal w = textWidth(p, hint.second, font);
        drawText(p, QRectF(x, top, w + 1, GLYPH_SIZE), Qt::AlignLeft | Qt::AlignVCenter, hint.second, font, LEGEND_INK);
        x += w + gap;
    }
}

// La batterie de la barre haute (le SVG des maquettes) : contour, remplissage, borne.
void drawBattery(QPainter& p, QPointF topLeft, int percent)
{
    const qreal k = 25.0 / 27;
    p.save();
    p.translate(topLeft);
    p.scale(k, k * 12 / 13);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(245, 245, 247, qRound(0.45 * 255)), 1));
    p.drawRoundedRect(QRectF(0.5, 0.5, 23, 12), 3.5, 3.5);
    p.setPen(Qt::NoPen);
    p.setBrush(percent < 20 ? ACCENT : INK);
    p.drawRoundedRect(QRectF(2, 2, 20 * qBound(0, percent, 100) / 100.0, 9), 2, 2);
    p.setBrush(QColor(245, 245, 247, qRound(0.45 * 255)));
    p.drawRoundedRect(QRectF(24.8, 4.5, 1.6, 4), 0.8, 0.8);
    p.restore();
}

// Le micro de la maquette, sur sa grille de 20 : capsule, arceau, pied ; barre oblique tracée
// jusqu'à `slash`, sur un trait `knockout` de 4 si la couleur est valide (micro « évidé »).
void drawMic(QPainter& p, QPointF center, qreal size, const QColor& color, qreal slash = 0,
             const QColor& knockout = QColor(), qreal stroke = 1.7)
{
    p.save();
    p.translate(center);
    p.scale(size / 20, size / 20);
    p.translate(-10, -10);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawRoundedRect(QRectF(7, 2, 6, 10.5), 3, 3);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(color, stroke, Qt::SolidLine, Qt::RoundCap));
    QPainterPath arc;
    arc.moveTo(4.5, 9.5);
    arc.arcTo(QRectF(4.5, 4, 11, 11), 180, 180);
    p.drawPath(arc);
    p.drawLine(QPointF(10, 15), QPointF(10, 17.8));
    if (slash > 0) {
        const QPointF from(3.5, 3), to(from + (QPointF(16.5, 17) - from) * qMin<qreal>(1, slash));
        if (knockout.isValid()) {
            p.setPen(QPen(knockout, 4, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(from, to);
        }
        p.setPen(QPen(color, 1.8, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(from, to);
    }
    p.restore();
}

// Le casque de la maquette.
// `boom` : avec la perche du micro, pour les alertes qui parlent du micro du casque.
void drawHeadset(QPainter& p, QPointF center, qreal size, const QColor& color, bool boom = false)
{
    p.save();
    p.translate(center);
    p.scale(size / 20, size / 20);
    p.translate(-10, -10);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap));
    QPainterPath arc;
    arc.moveTo(3.5, 12);
    arc.lineTo(3.5, 10);
    arc.arcTo(QRectF(3.5, 3.5, 13, 13), 180, -180);
    arc.lineTo(16.5, 12);
    p.drawPath(arc);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawRoundedRect(QRectF(2.5, 11, 3.5, 5.5), 1.5, 1.5);
    p.drawRoundedRect(QRectF(14, 11, 3.5, 5.5), 1.5, 1.5);
    if (boom) {
        p.drawEllipse(QPointF(10.2, 18.3), 1.1, 1.1);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(color, 1.4, Qt::SolidLine, Qt::RoundCap));
        QPainterPath arm;
        arm.moveTo(6, 16.5);
        arm.cubicTo(6, 17.7, 7.6, 18.3, 9.5, 18.3);
        p.drawPath(arm);
    }
    p.restore();
}

void drawHeader(QPainter& p, const StreamPainter::Control& control, qreal width, qreal opacity, qreal shift, qreal chip)
{
    if (opacity <= 0) {
        return;
    }
    p.save();
    p.setOpacity(p.opacity() * opacity);
    p.translate(0, shift);
    const qreal left = (width - GRID_WIDTH) / 2, right = left + GRID_WIDTH;
    qreal x = left;
    if (!control.cover.isNull()) {
        const QRectF thumb(x, HEADER_CENTER - 28, 40, 56);
        QPainterPath clip;
        clip.addRoundedRect(thumb, 6, 6);
        p.save();
        p.setClipPath(clip);
        const QImage cover = control.cover;
        const qreal scale = qMax(thumb.width() / cover.width(), thumb.height() / cover.height());
        const QSizeF size(cover.width() * scale, cover.height() * scale);
        p.drawImage(QRectF(thumb.center() - QPointF(size.width() / 2, size.height() / 2), size), cover);
        p.restore();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(255, 255, 255, qRound(0.12 * 255)), 1));
        p.drawRoundedRect(thumb, 6, 6);
        x += 40 + 14;
    }
    // À droite d'abord pour calculer la place restante au titre et au statut.
    const QFont small = sora(13, QFont::DemiBold);
    const QFont thin = sora(13, QFont::Medium);
    const QFont clock = sora(15, QFont::DemiBold);
    qreal r = right;
    const QRectF line(0, HEADER_CENTER - 10, 0, 20);
    if (control.battery >= 0) {
        r -= 25;
        drawBattery(p, QPointF(r, HEADER_CENTER - 6), control.battery);
        const QString label = QStringLiteral("%1 %").arg(control.battery);
        const qreal w = textWidth(p, label, small);
        r -= 6 + w;
        drawText(p, QRectF(r, line.y(), w + 1, line.height()), Qt::AlignLeft | Qt::AlignVCenter, label, small, INK);
        r -= 16;
    }
    if (!control.time.isEmpty()) {
        const qreal w = textWidth(p, control.time, clock);
        r -= w;
        drawText(p, QRectF(r, line.y(), w + 1, line.height()), Qt::AlignLeft | Qt::AlignVCenter, control.time, clock, INK);
        r -= 16;
    }
    const QString chipLabel = QCoreApplication::translate("StreamMenu", "Micro coupé");
    const qreal chipW = chip > 0 ? 8 + 13 + 6 + textWidth(p, chipLabel, small) + 10 : 0;
    if (!control.host.isEmpty()) {
        if (!control.latency.isEmpty()) {
            const qreal w = textWidth(p, control.latency, thin);
            r -= w;
            drawText(p, QRectF(r, line.y(), w + 1, line.height()), Qt::AlignLeft | Qt::AlignVCenter,
                     control.latency, thin, QColor(245, 245, 247, qRound(0.6 * 255)));
            r -= 8;
        }
        const qreal chipReserve = chip > 0 ? chipW + 16 : 0;
        const qreal maxHostW = qMin<qreal>(200, qMax<qreal>(0, r - x - chipReserve - 16 - 8 - 6 - 16 - 120));
        const QString host = elideText(p, control.host, small, maxHostW);
        const qreal hw = textWidth(p, host, small);
        r -= hw;
        drawText(p, QRectF(r, line.y(), hw + 1, line.height()), Qt::AlignLeft | Qt::AlignVCenter, host, small, INK);
        r -= 8 + 6;
        p.setPen(Qt::NoPen);
        p.setBrush(ACCENT);
        p.drawEllipse(QRectF(r, HEADER_CENTER - 3, 6, 6));
        r -= 16;
    }
    if (chip > 0) {
        // Micro coupé : une puce à gauche du PC, qui arrive en glissant.
        const QRectF box(r - chipW + MIC_CHIP_SLIDE * (1 - chip), HEADER_CENTER - 13, chipW, 26);
        const qreal base = p.opacity();
        p.setOpacity(base * qMin<qreal>(1, chip * 2));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, qRound(0.12 * 255)));
        p.drawRoundedRect(box, 13, 13);
        drawMic(p, QPointF(box.x() + 8 + 6.5, HEADER_CENTER), 13, INK, 1, QColor(), 1.9);
        drawText(p, QRectF(box.x() + 8 + 13 + 6, box.y(), chipW, box.height()), Qt::AlignLeft | Qt::AlignVCenter, chipLabel, small, INK);
        p.setOpacity(base);
        r -= chipW + 16;
    }
    const QFont title = sora(22, QFont::DemiBold, -0.44);
    const QFont status = sora(13, QFont::Medium);
    // Le bloc de texte se centre sur la jaquette (Micro D) ; sans elle, il reste en haut (Micro H).
    const qreal titleTop = HEADER_CENTER - (control.cover.isNull() ? 29 : 24);
    const qreal textMax = qMax<qreal>(0, r - x);
    drawText(p, QRectF(x, titleTop, textMax, 28), Qt::AlignLeft | Qt::AlignVCenter,
             elideText(p, control.game, title, textMax), title, INK);
    drawText(p, QRectF(x, titleTop + 30, textMax, 18), Qt::AlignLeft | Qt::AlignVCenter,
             elideText(p, control.status, status, textMax), status, STATUS_INK);
    p.restore();
}

// Le remplissage d'un appui maintenu sur la tuile `box` (HoldFill.qml) : orange, de gauche à
// droite ; plein, le libellé cède la place à une coche et au libellé de fin.
void drawHold(QPainter& p, const QRectF& box, const QString& icon, const QString& label, const StreamPainter::Frame& frame)
{
    p.save();
    QPainterPath shape;
    shape.addRoundedRect(box, TILE_RADIUS, TILE_RADIUS);
    p.setClipPath(shape);
    p.setClipRect(QRectF(box.x(), box.y(), box.width() * frame.hold, box.height()), Qt::IntersectClip);
    p.fillRect(box, ACCENT);
    const QFont font = sora(14, QFont::DemiBold);
    const qreal done = frame.holdDone;
    const qreal base = p.opacity();
    p.setOpacity(base * (1 - done));         // le libellé monte en s'effaçant…
    drawIcon(p, icon, QPointF(box.x() + 16 + 10, box.center().y() - HOLD_SWAP_SHIFT * done), 20, INK_ON_ACCENT);
    drawText(p, QRectF(box.x() + 48, box.y() - HOLD_SWAP_SHIFT * done, box.width() - 56, box.height()),
             Qt::AlignLeft | Qt::AlignVCenter, label, font, INK_ON_ACCENT);
    if (done > 0) {                          // …la coche et le libellé de fin arrivent d'en dessous
        const qreal y = box.y() + HOLD_SWAP_SHIFT * (1 - done);
        p.setOpacity(base * done);
        drawCheck(p, QRectF(box.x() + 16, y + box.height() / 2 - HOLD_CHECK_SIZE / 2, HOLD_CHECK_SIZE, HOLD_CHECK_SIZE),
                  INK_ON_ACCENT, done);
        drawText(p, QRectF(box.x() + 16 + HOLD_CHECK_SIZE + HOLD_CHECK_GAP, y, box.width() - 50, box.height()),
                 Qt::AlignLeft | Qt::AlignVCenter, frame.doneLabel, font, INK_ON_ACCENT);
    }
    p.restore();
}

// Le sous-titre d'une tuile, qui glisse quand il change (SwapBox) : l'ancien monte en
// s'effaçant, le nouveau arrive d'en dessous.
void drawSub(QPainter& p, const QRectF& box, int align, const QString& text, const QString& from, qreal swap,
             const QFont& font, const QColor& color)
{
    if (swap >= 1 || from.isEmpty()) {
        drawText(p, box, align, text, font, color);
        return;
    }
    const qreal base = p.opacity();
    const qreal shift = 8;
    p.setOpacity(base * (1 - qMin<qreal>(1, swap / 0.45)));
    drawText(p, box.translated(0, -shift * ease(QEasingCurve::OutCubic, swap / 0.8)), align, from, font, color);
    p.setOpacity(base * qMin<qreal>(1, swap / 0.7));
    drawText(p, box.translated(0, shift * (1 - ease(QEasingCurve::OutQuint, swap))), align, text, font, color);
    p.setOpacity(base);
}

// Une barre de niveau : 4 px au repos, jusqu'à 19 selon la voix. La hauteur suit la crête de la
// voix (MicBallistics : monte aussitôt, retombe en 300 ms) : plates dans le silence, elles bougent
// avec les syllabes ; chaque barre a sa taille, et un léger frémissement les distingue.
void drawLevelBars(QPainter& p, QPointF topRight, int count, qreal height, const StreamPainter::Mic& mic)
{
    static const qreal weights[] = { 0.6, 1.0, 0.8, 0.95, 0.7 };
    const qreal env = qBound<qreal>(0, (mic.levelDb + 48) / 40, 1);   // -48 dB : rien ; -8 dB : plein
    p.setPen(Qt::NoPen);
    p.setBrush(ACCENT);
    for (int i = 0; i < count; i++) {
        const qreal h = 4 + 15 * env * weights[i % 5] * (0.8 + 0.2 * qAbs(qSin(mic.barsPhase / 110 + i * 1.9)));
        const qreal x = topRight.x() - (count - i) * 3 - (count - 1 - i) * 3;
        p.drawRoundedRect(QRectF(x, topRight.y() + (height - h) / 2, 3, h), 1.5, 1.5);
    }
}

void drawTileBars(QPainter& p, const QRectF& box, const StreamPainter::Mic& mic)
{
    drawLevelBars(p, QPointF(box.right() - 20, box.y() + 20 + 6), 4, 22, mic);
}

void drawMicTile(QPainter& p, const StreamPainter::Tile& tile, const QRectF& box, const StreamPainter::Mic& mic, qreal focus)
{
    const qreal pad = 20, disc = 52;
    const QRectF round(box.x() + pad, box.y() + pad, disc, disc);
    // Coupé : le rond est noir sur la tuile blanche, de verre hors du focus.
    p.setPen(Qt::NoPen);
    p.setBrush(mix(ACCENT, mix(TILE_ICON_FILL, Qt::black, focus), mic.mutedMix));
    p.drawEllipse(round);
    drawMic(p, round.center(), 22, Qt::white, mic.slash);
    if (mic.mutedMix < 1 && tile.enabled) {
        const qreal base = p.opacity();
        p.setOpacity(base * (1 - mic.mutedMix));
        if (mic.tileBars) {
            drawTileBars(p, box, mic);
        }
        p.setOpacity(base);
    }
    drawText(p, QRectF(box.x() + pad, box.bottom() - pad - 18 - 2 - 20 + 2, box.width() - 2 * pad, 20),
             Qt::AlignLeft | Qt::AlignVCenter, tile.label, sora(15, QFont::DemiBold), mix(INK, Qt::black, focus));
    drawText(p, QRectF(box.x() + pad, box.bottom() - pad - 18 + 1, box.width() - 2 * pad + 8, 18),
             Qt::AlignLeft | Qt::AlignVCenter, tile.sub, sora(13, QFont::Medium), mix(SUB_INK, MIC_TILE_SUB_ON_LIGHT, focus));
    if (mic.hold > 0) {
        // L'appui maintenu : un voile balaie la tuile de gauche à droite.
        p.save();
        QPainterPath shape;
        shape.addRoundedRect(box, TILE_RADIUS, TILE_RADIUS);
        p.setClipPath(shape);
        p.fillRect(QRectF(box.x(), box.y(), box.width() * mic.hold, box.height()), QColor(0, 0, 0, qRound(0.12 * 255)));
        p.restore();
    }
}

// Le panneau, de haut en bas (positions relevées sur les captures G, depuis son bord haut).
struct MicLayout {
    QRectF panel, header, meter, volume, rail, group, listen, badge, footer;
};

MicLayout micLayout(qreal width, bool footer)
{
    MicLayout l;
    const qreal top = footer ? MIC_PANEL_TOP_FOOTER : MIC_PANEL_TOP;
    const qreal height = footer ? MIC_PANEL_HEIGHT + MIC_PANEL_FOOTER : MIC_PANEL_HEIGHT;
    l.panel = QRectF((width - MIC_PANEL_WIDTH) / 2, top, MIC_PANEL_WIDTH, height);
    const qreal x = l.panel.x() + MIC_PANEL_PAD;
    l.header = QRectF(x, top + MIC_PANEL_PAD, MIC_INNER, 52);
    l.meter = QRectF(x, top + 132, MIC_METER_SCALE - 2, MIC_METER_HEIGHT);
    l.volume = QRectF(x, top + 251, MIC_INNER, 56);
    l.rail = QRectF(x + 46, l.volume.center().y() - 3, MIC_INNER - 46 - 52, 6);
    l.group = QRectF(x, top + 329, MIC_INNER, 177);
    l.listen = QRectF(x, l.group.y(), MIC_INNER, 107);
    l.badge = QRectF(x, l.listen.bottom(), MIC_INNER, l.group.bottom() - l.listen.bottom());
    l.footer = QRectF(x, l.group.bottom() + 22, MIC_INNER, 44);
    return l;
}

void drawSwitch(QPainter& p, const QRectF& box, qreal on)
{
    p.setPen(Qt::NoPen);
    p.setBrush(mix(MIC_SWITCH_OFF, ACCENT, qBound<qreal>(0, on, 1)));
    p.drawRoundedRect(box, box.height() / 2, box.height() / 2);
    p.setBrush(Qt::white);
    p.drawEllipse(QRectF(box.x() + 2 + 20 * on, box.y() + 2, 27, 27));
}

void drawWrapped(QPainter& p, const QRectF& box, const QString& text, const QFont& font, const QColor& color, qreal lineHeight)
{
    QTextLayout layout(text, font, p.device());
    layout.beginLayout();
    qreal y = 0;
    for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        line.setLineWidth(box.width());
        line.setPosition(QPointF(0, y + (lineHeight - line.height()) / 2));
        y += lineHeight;
    }
    layout.endLayout();
    p.setPen(color);
    layout.draw(&p, box.topLeft());
}

QString micDb(const StreamPainter::Mic& mic)
{
    if (mic.muted || mic.levelState == 0) {
        return QStringLiteral("—");
    }
    const int db = qRound(mic.levelDb);
    return db == 0 ? QStringLiteral("0 dB") : QString(QChar(0x2212)) + QStringLiteral("%1 dB").arg(qAbs(db));
}

void drawMicMeter(QPainter& p, const QRectF& meter, const StreamPainter::Mic& mic)
{
    // L'état colore d'un seul ton la valeur, le libellé et tous les segments allumés.
    static const char* const LABELS[] = { QT_TRANSLATE_NOOP("StreamMenu", "Silence"), QT_TRANSLATE_NOOP("StreamMenu", "Trop faible"),
                                          QT_TRANSLATE_NOOP("StreamMenu", "Bon niveau"), QT_TRANSLATE_NOOP("StreamMenu", "Fort"),
                                          QT_TRANSLATE_NOOP("StreamMenu", "Trop fort · baissez le volume") };
    const QColor colors[] = { MIC_SILENT, INK2, OK, FAIR, POOR };
    const int state = mic.muted ? 0 : qBound(0, mic.levelState, 4);
    const QColor color = colors[state];
    const QString label = mic.muted ? QCoreApplication::translate("StreamMenu", "Micro coupé")
                                    : QCoreApplication::translate("StreamMenu", LABELS[state]);
    const qreal base = p.opacity();
    if (mic.muted) {
        p.setOpacity(base * 0.45);
    }
    const qreal rowTop = meter.y() - 28;
    drawText(p, QRectF(meter.x(), rowTop, 300, 19), Qt::AlignLeft | Qt::AlignVCenter,
             QCoreApplication::translate("StreamMenu", "NIVEAU D'ENTRÉE"), sora(13, QFont::DemiBold, 0.52), MIC_SECTION);
    const QFont stateFont = sora(13, QFont::DemiBold);
    QFont valueFont = sora(15, QFont::DemiBold);
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
    valueFont.setFeature(QFont::Tag("tnum"), 1);   // chiffres tabulaires : la valeur ne tremble pas
#endif
    const qreal stateWidth = textWidth(p, label, stateFont);
    drawText(p, QRectF(meter.right() - stateWidth - 1, rowTop, stateWidth + 2, 19), Qt::AlignRight | Qt::AlignVCenter, label, stateFont, color);
    drawText(p, QRectF(meter.right() - stateWidth - 10 - 120, rowTop, 120, 19), Qt::AlignRight | Qt::AlignVCenter, micDb(mic), valueFont, color);

    const int lit = mic.muted ? 0 : qRound((mic.levelDb + 60) / 60 * MIC_SEGMENTS);
    p.setPen(Qt::NoPen);
    for (int i = 0; i < MIC_SEGMENTS; i++) {
        p.setBrush(i < lit ? color : MIC_SEGMENT_OFF);
        p.drawRoundedRect(QRectF(meter.x() + i * (MIC_SEGMENT + MIC_SEGMENT_GAP), meter.y(), MIC_SEGMENT, MIC_METER_HEIGHT), 3, 3);
    }
    if (!mic.muted && mic.peakDb > -60) {
        const qreal x = qRound((mic.peakDb + 60) / 60 * MIC_METER_SCALE) - 1;
        p.setBrush(INK);
        p.drawRoundedRect(QRectF(meter.x() + x, meter.y() - 3, 2, MIC_METER_HEIGHT + 6), 1, 1);
    }

    // La zone idéale (−24 à −9) et les graduations.
    const qreal scaleY = meter.bottom() + 10;
    const QRectF brace(meter.x() + 302, scaleY, 126, 6);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(MIC_FOCUS_RING, 1.5));
    QPainterPath hook;
    hook.moveTo(brace.topLeft());
    hook.lineTo(brace.x(), brace.bottom() - 4);
    hook.quadTo(brace.bottomLeft(), brace.bottomLeft() + QPointF(4, 0));
    hook.lineTo(brace.bottomRight() - QPointF(4, 0));
    hook.quadTo(brace.bottomRight(), brace.bottomRight() - QPointF(0, 4));
    hook.lineTo(brace.topRight());
    p.drawPath(hook);
    drawText(p, QRectF(brace.x(), scaleY + 10, brace.width(), 14), Qt::AlignCenter,
             QCoreApplication::translate("StreamMenu", "zone idéale"), sora(11, QFont::DemiBold), QColor(245, 245, 247, qRound(0.7 * 255)));
    const QFont tick = sora(11, QFont::Medium);
    const QColor tickInk(245, 245, 247, qRound(0.45 * 255));
    const QString minus(QChar(0x2212));
    drawText(p, QRectF(meter.x(), scaleY + 10, 60, 14), Qt::AlignLeft | Qt::AlignVCenter, minus + QStringLiteral("60"), tick, tickInk);
    drawText(p, QRectF(meter.x() + 155, scaleY + 10, 60, 14), Qt::AlignLeft | Qt::AlignVCenter, minus + QStringLiteral("40"), tick, tickInk);
    drawText(p, QRectF(meter.x() + MIC_METER_SCALE - 60, scaleY + 10, 60, 14), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("0 dB"), tick, tickInk);
    p.setOpacity(base);
}

void drawFocusRing(QPainter& p, const QRectF& box, qreal radius, qreal focus, qreal grow)
{
    if (focus <= 0) {
        return;
    }
    QColor color = MIC_FOCUS_RING;
    color.setAlphaF(color.alphaF() * focus);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(color, 3));
    p.drawRoundedRect(box.adjusted(-grow, -grow, grow, grow), radius + grow, radius + grow);
}

void drawMicRow(QPainter& p, const QRectF& row, const QString& title, const QString& sub, qreal on, qreal focus, bool headset)
{
    const qreal textX = row.x() + 18 + 22 + 15;
    if (headset) {
        drawHeadset(p, QPointF(row.x() + 1 + 18 + 11, row.y() + 42), 22, INK);
    }
    else {
        // L'écran de la maquette : un cadre, une pastille dans le coin.
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(INK, 1.65));
        const QPointF c(row.x() + 1 + 18 + 11, row.center().y());
        p.drawRoundedRect(QRectF(c.x() - 9.35, c.y() - 7.15, 18.7, 14.3), 3.3, 3.3);
        p.setPen(Qt::NoPen);
        p.setBrush(INK);
        p.drawEllipse(QPointF(c.x() - 4.95, c.y() - 2.75), 2.2, 2.2);
    }
    const qreal titleY = headset ? row.y() + 14 : row.y() + 121 - 106;
    drawText(p, QRectF(textX, titleY, 340, 20), Qt::AlignLeft | Qt::AlignVCenter, title, sora(16, QFont::Medium), INK);
    drawWrapped(p, QRectF(textX, titleY + 24, 367, 36), sub, sora(12, QFont::Medium), MIC_SUB, 17.4);
    drawSwitch(p, QRectF(row.right() - 1 - 18 - 51, row.y() + (headset ? 27 : 19), 51, 31), on);
    if (focus > 0) {
        QColor color = MIC_FOCUS_RING;
        color.setAlphaF(color.alphaF() * focus);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(color, 3));
        p.drawRoundedRect(row.adjusted(1.5, 1.5, -1.5, -1.5), 18.5, 18.5);
    }
}

void drawMicPanel(QPainter& p, const StreamPainter::Mic& mic, const QRectF& tile, qreal width)
{
    const MicLayout l = micLayout(width, mic.footer);
    const qreal t = mic.morph >= 1 ? 1 : curve(mic.morph, QPointF(0.3, 1.12), QPointF(0.4, 1));
    const auto lerp = [t](qreal a, qreal b) { return a + (b - a) * t; };
    const QRectF box(lerp(tile.x(), l.panel.x()), lerp(tile.y(), l.panel.y()),
                     lerp(tile.width(), l.panel.width()), lerp(tile.height(), l.panel.height()));
    const qreal radius = lerp(TILE_RADIUS, MIC_PANEL_RADIUS);
    p.setPen(QPen(MIC_PANEL_EDGE, 1));
    p.setBrush(mix(INK, MIC_PANEL_FILL, mic.fill));
    p.drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    if (mic.content <= 0) {
        return;
    }

    p.save();
    p.setOpacity(p.opacity() * mic.content);
    p.translate(0, MIC_RISE * (1 - mic.rise));

    // En-tête.
    const QRectF round(l.header.x(), l.header.y(), 52, 52);
    p.setPen(Qt::NoPen);
    p.setBrush(mix(ACCENT, MIC_DISC_OFF, mic.mutedMix));
    p.drawEllipse(round);
    drawMic(p, round.center(), 24, Qt::white, mic.slash);
    const qreal textX = round.right() + 16;
    drawText(p, QRectF(textX, l.header.y() + 3, 340, 28), Qt::AlignLeft | Qt::AlignVCenter,
             QCoreApplication::translate("StreamMenu", "Micro"), sora(22, QFont::DemiBold, -0.44), INK);
    const QString sub = mic.muted ? QCoreApplication::translate("StreamMenu", "Coupé · %1 ne vous entend pas").arg(mic.host)
                                  : QCoreApplication::translate("StreamMenu", "Activé · %1 vous entend").arg(mic.host);
    const QFont subFont = sora(13, QFont::Medium);
    const qreal subMax = qMax<qreal>(0, l.header.right() - 51 - 12 - textX);
    drawText(p, QRectF(textX, l.header.y() + 32, subMax, 18), Qt::AlignLeft | Qt::AlignVCenter,
             elideText(p, sub, subFont, subMax), subFont, INK2);
    drawSwitch(p, QRectF(l.header.right() - 51, l.header.center().y() - 15.5 - 1, 51, 31), mic.switchMain);
    drawFocusRing(p, l.header, 18, mic.rowFocus.value(StreamPainter::MicRowHeader), 6);

    drawMicMeter(p, l.meter, mic);

    // Volume du micro.
    const qreal volumeTop = l.volume.y() - 28;
    drawText(p, QRectF(l.volume.x(), volumeTop, 300, 19), Qt::AlignLeft | Qt::AlignVCenter,
             QCoreApplication::translate("StreamMenu", "VOLUME DU MICRO"), sora(13, QFont::DemiBold, 0.52), MIC_SECTION);
    drawText(p, QRectF(l.volume.right() - 100, volumeTop, 100, 19), Qt::AlignRight | Qt::AlignVCenter,
             QStringLiteral("%1 %").arg(qRound(mic.gain * 100)), sora(15, QFont::DemiBold), INK);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, qRound(0.1 * 255)));
    p.drawRoundedRect(l.volume, 18, 18);
    drawFocusRing(p, l.volume, 18, mic.rowFocus.value(StreamPainter::MicRowVolume), 1.5);
    drawMic(p, QPointF(l.volume.x() + 18 + 7, l.volume.center().y()), 14, QColor(245, 245, 247, qRound(0.55 * 255)), 0, QColor(), 2);
    drawMic(p, QPointF(l.volume.right() - 18 - 10, l.volume.center().y()), 20, INK);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(INK, 1.5, Qt::SolidLine, Qt::RoundCap));
    const QPointF wave(l.volume.right() - 18 - 20, l.volume.center().y() - 10);
    QPainterPath waves;     // « M1.5 7a8 8 0 0 0 0 5 M18.5 7a8 8 0 0 1 0 5 »
    waves.moveTo(wave + QPointF(1.5, 7));
    waves.quadTo(wave + QPointF(0.7, 9.5), wave + QPointF(1.5, 12));
    waves.moveTo(wave + QPointF(18.5, 7));
    waves.quadTo(wave + QPointF(19.3, 9.5), wave + QPointF(18.5, 12));
    p.drawPath(waves);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, qRound(0.14 * 255)));
    p.drawRoundedRect(l.rail, 3, 3);
    p.setBrush(INK);
    p.drawRoundedRect(QRectF(l.rail.x(), l.rail.y(), l.rail.width() * mic.gain, 6), 3, 3);
    p.setBrush(Qt::white);
    p.drawEllipse(QPointF(l.rail.x() + l.rail.width() * mic.gain, l.rail.center().y()), 12, 12);

    // Les interrupteurs.
    p.setPen(QPen(QColor(255, 255, 255, qRound(0.06 * 255)), 1));
    p.setBrush(QColor(255, 255, 255, qRound(0.07 * 255)));
    p.drawRoundedRect(l.group.adjusted(0.5, 0.5, -0.5, -0.5), 20, 20);
    drawMicRow(p, l.listen, QCoreApplication::translate("StreamMenu", "M'écouter"),
               QCoreApplication::translate("StreamMenu", "Ici et dans les Réglages uniquement. S'arrête dès que vous revenez au jeu."),
               mic.switchListen, mic.rowFocus.value(StreamPainter::MicRowListen), true);
    if (mic.listening && !mic.muted) {
        const QColor ink = mic.headset ? QColor(245, 245, 247, qRound(0.7 * 255)) : FAIR;
        const QPointF c(l.listen.x() + 55 + 7, l.listen.y() + 87);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ink, 1.3));
        p.drawEllipse(c, 5.6, 5.6);
        p.setPen(QPen(ink, 1.33, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (mic.headset) {
            p.drawPolyline(QPolygonF({ c + QPointF(-2.45, 0.14), c + QPointF(-0.77, 1.82), c + QPointF(2.45, -1.68) }));
        }
        else {
            p.drawLine(c + QPointF(0, -2.8), c + QPointF(0, 0.7));
            p.drawPoint(c + QPointF(0, 2.8));
        }
        drawText(p, QRectF(c.x() + 15, c.y() - 9, 400, 18), Qt::AlignLeft | Qt::AlignVCenter,
                 mic.headset ? QCoreApplication::translate("StreamMenu", "Casque branché")
                             : QCoreApplication::translate("StreamMenu", "Sans casque, la console risque de faire de l'écho"),
                 sora(12, QFont::DemiBold), ink);
    }
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, qRound(0.08 * 255)));
    p.drawRect(QRectF(l.badge.x() + 18, l.badge.y(), l.badge.width() - 18, 1));
    drawMicRow(p, l.badge, QCoreApplication::translate("StreamMenu", "Pastille en jeu"),
               QCoreApplication::translate("StreamMenu", "Dans le coin de l'écran quand le micro est coupé"),
               mic.switchBadge, mic.rowFocus.value(StreamPainter::MicRowBadge), false);

    if (mic.footer) {
        drawText(p, QRectF(l.footer.x() + 18, l.footer.y(), 300, l.footer.height()), Qt::AlignLeft | Qt::AlignVCenter,
                 QCoreApplication::translate("StreamMenu", "Tous les réglages du micro"), sora(14, QFont::DemiBold), QColor(245, 245, 247, qRound(0.85 * 255)));
        const QString settings = QCoreApplication::translate("StreamMenu", "Réglages");
        const QFont small = sora(13, QFont::DemiBold);
        const qreal w = textWidth(p, settings, small);
        const qreal x = l.footer.right() - 4 - w;
        drawText(p, QRectF(x, l.footer.y(), w + 1, l.footer.height()), Qt::AlignLeft | Qt::AlignVCenter, settings, small, QColor(245, 245, 247, qRound(0.6 * 255)));
        drawGlyph(p, QPointF(x - 8 - GLYPH_SIZE, l.footer.center().y() - GLYPH_SIZE / 2), QStringLiteral("Y"), QString(), INK, GLYPH_EDGE);
    }
    p.restore();
}

// « box-shadow: 0 <dy>px <blur>px rgba(0,0,0,<alpha>) » : floutée en petit, jamais sous le verre.
void drawBoxShadow(QPainter& p, const QRectF& box, qreal radius, qreal dy, qreal blur, qreal alpha)
{
    const QRectF cast = box.translated(0, dy);
    const QRectF area = cast.adjusted(-blur, -blur, blur, blur);
    const qreal cell = blur / 5;
    QImage shadow(qCeil(area.width() / cell), qCeil(area.height() / cell), QImage::Format_ARGB32_Premultiplied);
    shadow.fill(Qt::black);
    {
        QPainter q(&shadow);
        q.setRenderHint(QPainter::Antialiasing);
        q.scale(1 / cell, 1 / cell);
        q.translate(-area.topLeft());
        q.setPen(Qt::NoPen);
        q.setBrush(Qt::white);
        q.drawRoundedRect(cast, radius, radius);
    }
    for (int pass = 0; pass < 3; pass++) {
        boxBlur(shadow, 2);
    }
    for (int y = 0; y < shadow.height(); y++) {
        QRgb* line = reinterpret_cast<QRgb*>(shadow.scanLine(y));
        for (int x = 0; x < shadow.width(); x++) {
            line[x] = qRgba(0, 0, 0, qRound(qRed(line[x]) * alpha));
        }
    }
    QPainterPath outside;
    outside.addRect(area);
    QPainterPath shape;
    shape.addRoundedRect(box, radius, radius);
    p.save();
    p.setClipPath(outside.subtracted(shape), Qt::IntersectClip);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(area, shadow);
    p.restore();
}

// « M'écouter s'est arrêté », « Micro toujours coupé » : une pilule de 40 centrée en haut, qui
// descend en grandissant.
void drawMicPill(QPainter& p, qreal shown, qreal width, const QString& text, bool headset)
{
    if (shown <= 0) {
        return;
    }
    const QFont font = sora(13, QFont::DemiBold);
    const qreal w = 2 * qCeil((8 + 28 + 10 + textWidth(p, text, font) + 18) / 2) + 2;   // avec le filet
    const QRectF box((width - w) / 2, BANNER_TOP, w, 42);
    p.save();
    p.setOpacity(p.opacity() * qMin<qreal>(1, shown * 2));
    p.translate(box.center() + QPointF(0, -16 * (1 - shown)));
    const qreal scale = 0.9 + 0.1 * shown;
    p.scale(scale, scale);
    p.translate(-box.center());
    drawBoxShadow(p, box, 20, MIC_PILL_SHADOW_DY, MIC_PILL_SHADOW_BLUR, MIC_PILL_SHADOW_ALPHA);
    p.setPen(QPen(QColor(255, 255, 255, qRound(0.12 * 255)), 1));
    p.setBrush(BANNER_FILL);
    p.drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), 20.5, 20.5);
    p.setPen(Qt::NoPen);
    p.setBrush(BANNER_DISC);
    const QPointF disc(box.x() + 1 + 8 + 14, box.center().y());
    p.drawEllipse(disc, 14, 14);
    if (headset) {
        drawHeadset(p, disc, 15, INK);
    }
    else {
        drawMic(p, disc, 15, INK, 1);
    }
    drawText(p, QRectF(box.x() + 1 + 8 + 28 + 10, box.y(), w, box.height()), Qt::AlignLeft | Qt::AlignVCenter, text, font, INK);
    p.restore();
}

void drawTile(QPainter& p, const StreamPainter::Tile& tile, int index, const StreamPainter::Frame& frame, qreal width);
void drawMixerIcon(QPainter& p, const QString& name, QPointF center, qreal size, const QColor& color,
                   bool slash = false, bool filled = false, qreal stroke = 1.6);

// L'en-tête et les tuiles : le centre de contrôle, seul.
void drawControl(QPainter& p, const StreamPainter::Frame& frame, qreal width, qreal headerOpacity, qreal headerShift)
{
    drawHeader(p, frame.control, width, headerOpacity, headerShift, frame.mic.chip);
    for (int i = 0; i < frame.control.tiles.size(); i++) {
        const bool micTile = frame.control.tiles[i].key == QLatin1String("mic");
        if (!micTile || frame.mic.morph <= 0) {
            drawTile(p, frame.control.tiles[i], i, frame, width);
        }
    }
}

void drawTile(QPainter& p, const StreamPainter::Tile& tile, int index, const StreamPainter::Frame& frame, qreal width)
{
    const QRectF box = tileRect(tile.key, width);
    if (box.isEmpty()) {
        return;
    }
    const qreal focus = frame.tileFocus.value(index, index == frame.control.focus ? 1 : 0);
    // Entrée en cascade (au ressort), ou fermeture.
    const qreal t = frame.openMs - index * ENTRY_STAGGER;
    qreal opacity = qBound<qreal>(0, t / ENTRY_FADE, 1);
    qreal scale = ENTRY_FROM + (1 - ENTRY_FROM) * curveSpring(t / ENTRY_MOVE);
    if (frame.closing > 0) {
        opacity *= 1 - qMin<qreal>(1, frame.closing * CLOSE_MOVE / CLOSE_FADE);
        scale *= 1 - (1 - ENTRY_FROM) * curveMain(frame.closing);
    }
    if (tile.key == QLatin1String("mic")) {
        scale *= 1 - (1 - MIC_TILE_PRESS) * frame.mic.press;   // en focus, elle ne grandit pas (Micro D)
    }
    else {
        scale *= 1 + (TILE_FOCUS_SCALE - 1) * focus;
    }
    if (tile.key == QLatin1String("volume")) {
        // Appuyée : 0,95 ; maintenue vers le mixeur : jusqu'à 1,03 (SPEC §1).
        const qreal pressed = 1 - (1 - VOLUME_TILE_PRESS) * frame.volumePress;
        scale *= pressed + (VOLUME_TILE_HOLD - pressed) * ease(QEasingCurve::InOutSine, frame.volumeHold);
    }
    if (!tile.enabled) {
        opacity *= 0.4;
    }
    if (opacity <= 0) {
        return;
    }
    p.save();
    p.setOpacity(p.opacity() * opacity);
    p.translate(box.center());
    p.scale(scale, scale);
    p.translate(-box.center());

    const bool resume = tile.key == QLatin1String("resume");
    const bool slider = tile.value >= 0;
    // Anneau de focus (4 px, clair) autour de la tuile.
    if (focus > 0) {
        const qreal ring = TILE_RING_WIDTH;
        QColor color = TILE_RING;
        color.setAlphaF(color.alphaF() * focus);
        p.setPen(QPen(color, ring));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(box.adjusted(-ring / 2, -ring / 2, ring / 2, ring / 2), TILE_RADIUS + ring / 2, TILE_RADIUS + ring / 2);
    }
    const bool micTile = tile.key == QLatin1String("mic");
    // Reprendre et le micro blanchissent en focus (les autres gardent le verre).
    p.setPen(QPen(mix(TILE_EDGE, resume || micTile ? INK : TILE_EDGE_FOCUS, focus), 1));
    p.setBrush(resume || micTile ? mix(TILE_FILL, INK, focus) : TILE_FILL);
    p.drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), TILE_RADIUS, TILE_RADIUS);

    const QString swapFrom = index == frame.swapTile ? frame.swapFrom : QString();
    if (resume) {
        // Reprendre : rond noir et ▶, libellé en bas à gauche, glyphe A en bas à droite.
        const qreal pad = 23;
        p.setPen(Qt::NoPen);
        p.setBrush(mix(TILE_ICON_FILL, Qt::black, focus));
        p.drawEllipse(QRectF(box.x() + pad, box.y() + pad, 52, 52));
        drawIcon(p, QStringLiteral("game-play"), QPointF(box.x() + pad + 26, box.y() + pad + 26), 20, INK);
        drawText(p, QRectF(box.x() + pad, box.bottom() - pad - 18 - 2 - 36, box.width() - 2 * pad, 36),
                 Qt::AlignLeft | Qt::AlignVCenter, tile.label, sora(28, QFont::DemiBold, -0.84), mix(INK, Qt::black, focus));
        drawText(p, QRectF(box.x() + pad, box.bottom() - pad - 18, box.width() - 2 * pad, 18),
                 Qt::AlignLeft | Qt::AlignVCenter, tile.sub, sora(13, QFont::Medium), mix(SUB_INK, RESUME_SUB, focus));
        if (focus > 0) {
            const qreal base = p.opacity();
            p.setOpacity(base * focus);
            drawGlyph(p, QPointF(box.right() - pad - 26, box.bottom() - pad - 26), QStringLiteral("A"), frame.layout,
                      Qt::black, RESUME_GLYPH, 26, 12);
            p.setOpacity(base);
        }
    }
    else if (micTile) {
        drawMicTile(p, tile, box, frame.mic, focus);
    }
    else if (slider) {
        // Curseur vertical : remplissage clair depuis le bas ; ce qu'il recouvre passe en sombre.
        QPainterPath shape;
        shape.addRoundedRect(box, TILE_RADIUS, TILE_RADIUS);
        const qreal fill = box.height() * qBound<qreal>(0, tile.value, 1);
        // Coupé : remplissage pâle, textes et icône clairs partout (pas de passe sombre).
        const QRectF filled = tile.muted ? QRectF() : QRectF(box.x(), box.bottom() - fill, box.width(), fill);
        p.save();
        shape = QPainterPath();
        shape.addRoundedRect(box.adjusted(1, 1, -1, -1), TILE_RADIUS - 1, TILE_RADIUS - 1);
        p.setClipPath(shape);
        p.fillRect(QRectF(box.x(), box.bottom() - fill, box.width(), fill), tile.muted ? MIXER_FILL_MUTED : SLIDER_FILL);
        p.restore();
        const QString iconName = tile.key == QLatin1String("volume") ? QStringLiteral("game-speaker") : QStringLiteral("game-sun");
        for (int pass = 0; pass < 2; pass++) {
            p.save();
            if (pass == 1) {
                p.setClipRect(filled);
            }
            const bool dark = pass == 1;
            drawText(p, QRectF(box.x(), box.y() + 18, box.width(), 18), Qt::AlignHCenter | Qt::AlignVCenter,
                     tile.label, sora(13, QFont::DemiBold), dark ? INK_DARK : INK);
            drawSub(p, QRectF(box.x(), box.y() + 38, box.width(), 16), Qt::AlignHCenter | Qt::AlignVCenter,
                    tile.sub, swapFrom, frame.swapProgress, sora(12, QFont::Medium),
                    dark ? QColor(28, 28, 30, qRound(0.6 * 255)) : STATUS_INK);
            if (tile.muted) {
                drawMixerIcon(p, QStringLiteral("speaker"), QPointF(box.center().x(), box.bottom() - 24 - 13), 26, INK2, true);
            }
            else {
                drawIcon(p, iconName, QPointF(box.center().x(), box.bottom() - 24 - 13), 26, dark ? INK_DARK : INK);
            }
            p.restore();
            if (tile.muted) {
                break;
            }
        }
    }
    else if (tile.key == QLatin1String("shot") || tile.key == QLatin1String("stats")) {
        // Capture, Statistiques : rond d'icône à gauche, libellé et sous-titre à côté.
        const qreal disc = 44, left = 15;
        const qreal x = box.x() + left + disc + 12;
        p.setPen(Qt::NoPen);
        p.setBrush(TILE_ICON_FILL);
        p.drawEllipse(QRectF(box.x() + left, box.center().y() - disc / 2, disc, disc));
        drawIcon(p, tile.key == QLatin1String("shot") ? QStringLiteral("game-camera") : QStringLiteral("game-stats"),
                 QPointF(box.x() + left + disc / 2, box.center().y()), 20, INK);
        drawText(p, QRectF(x, box.center().y() - 16, box.right() - x - 6, 18),
                 Qt::AlignLeft | Qt::AlignVCenter, tile.label, sora(14, QFont::DemiBold), INK);
        drawSub(p, QRectF(x, box.center().y() + 3, box.right() - x - 6, 15),
                Qt::AlignLeft | Qt::AlignVCenter, tile.sub, swapFrom, frame.swapProgress, sora(11, QFont::Medium), SUB_INK);
    }
    else {
        // Tuile basse : icône et libellé (et, pour l'alimentation, ses choix en dessous).
        static const QHash<QString, QString> icons = { { "home", "game-home" }, { "quit", "game-quit" },
                                                       { "sleep", "game-moon" }, { "power", "game-power" } };
        const QString iconName = icons.value(tile.key);
        drawIcon(p, iconName, QPointF(box.x() + 16 + 10, box.center().y()), 20, INK);
        const qreal x = box.x() + 16 + 20 + 12;
        if (tile.sub.isEmpty()) {
            drawText(p, QRectF(x, box.y(), box.right() - x - 12, box.height()), Qt::AlignLeft | Qt::AlignVCenter,
                     tile.label, sora(14, QFont::DemiBold), INK);
        }
        else {
            const QFont font = sora(11, QFont::Medium);
            const QRectF textBox(x, 0, box.right() - x - 14, 1000);
            const QFontMetricsF metrics(font, p.device());
            // Trop long pour une ligne : un choix par ligne, sans le « · » orphelin en fin de ligne.
            QString subText = tile.sub;
            if (metrics.horizontalAdvance(subText) > textBox.width()) {
                subText.replace(QStringLiteral(" · "), QStringLiteral("\n"));
            }
            const QRectF sub = metrics.boundingRect(textBox, Qt::TextWordWrap, subText);
            const qreal height = 18 + 1 + sub.height();
            const qreal top = box.center().y() - height / 2;
            drawText(p, QRectF(x, top, textBox.width(), 18), Qt::AlignLeft | Qt::AlignVCenter, tile.label,
                     sora(14, QFont::DemiBold), INK);
            p.setFont(font);
            p.setPen(QColor(245, 245, 247, qRound(0.6 * 255)));
            p.drawText(QRectF(x, top + 19, textBox.width(), sub.height() + 1), Qt::AlignLeft | Qt::TextWordWrap, subText);
        }
        if (index == frame.control.focus && frame.hold > 0) {
            drawHold(p, box, iconName, tile.label, frame);
        }
    }
    p.restore();
}

void drawHoldLegend(QPainter& p, const QString& layout, const QString& label, qreal hold, qreal width, qreal top);

// La légende de la tuile du micro : B, A, puis « A maintenu » ; pendant l'appui, l'anneau accent
// se remplit autour du glyphe A.
void drawMicLegend(QPainter& p, const StreamPainter::Frame& frame, qreal width, qreal top)
{
    const StreamPainter::Mic& mic = frame.mic;
    const QFont font = sora(LEGEND_SIZE, QFont::Medium);
    const QString resume = QCoreApplication::translate("StreamMenu", "Reprendre");
    if (mic.hold > 0) {
        drawHoldLegend(p, frame.layout, QCoreApplication::translate("StreamMenu", "Maintenir… réglages du micro"),
                       mic.hold, width, top);
        return;
    }
    const QString held = QCoreApplication::translate("StreamMenu", "A maintenu");
    const QString settings = QCoreApplication::translate("StreamMenu", "Réglages du micro");
    const QFont pillFont = sora(10, QFont::DemiBold);
    const qreal pill = textWidth(p, held, pillFont) + 16;
    const qreal total = GLYPH_SIZE + LEGEND_GLYPH_GAP + textWidth(p, resume, font) + LEGEND_GAP
                      + GLYPH_SIZE + LEGEND_GLYPH_GAP + textWidth(p, mic.action, font) + LEGEND_GAP
                      + pill + LEGEND_GLYPH_GAP + textWidth(p, settings, font);
    qreal x = (width - total) / 2;
    drawGlyph(p, QPointF(x, top), QStringLiteral("B"), frame.layout, INK, GLYPH_EDGE);
    x += GLYPH_SIZE + LEGEND_GLYPH_GAP;
    drawText(p, QRectF(x, top, 300, GLYPH_SIZE), Qt::AlignLeft | Qt::AlignVCenter, resume, font, LEGEND_INK);
    x += textWidth(p, resume, font) + LEGEND_GAP;
    drawGlyph(p, QPointF(x, top), QStringLiteral("A"), frame.layout, INK, GLYPH_EDGE);
    x += GLYPH_SIZE + LEGEND_GLYPH_GAP;
    drawText(p, QRectF(x, top, 300, GLYPH_SIZE), Qt::AlignLeft | Qt::AlignVCenter, mic.action, font, LEGEND_INK);
    x += textWidth(p, mic.action, font) + LEGEND_GAP;
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(GLYPH_EDGE, GLYPH_BORDER));
    p.drawRoundedRect(QRectF(x + 0.5, top + 0.5, pill - 1, GLYPH_SIZE - 1), GLYPH_SIZE / 2 - 0.5, GLYPH_SIZE / 2 - 0.5);
    drawText(p, QRectF(x, top, pill, GLYPH_SIZE), Qt::AlignCenter, held, pillFont, INK);
    x += pill + LEGEND_GLYPH_GAP;
    drawText(p, QRectF(x, top, 300, GLYPH_SIZE), Qt::AlignLeft | Qt::AlignVCenter, settings, font, LEGEND_INK);
}

void drawPower(QPainter& p, const StreamPainter::Frame& frame, qreal width)
{
    const qreal shown = frame.powerMix;
    if (shown <= 0) {
        return;
    }
    p.save();
    p.setOpacity(shown);
    p.resetTransform();
    p.fillRect(QRectF(0, 0, p.device()->width(), p.device()->height()), POWER_DIM);
    p.restore();

    const StreamPainter::Power& power = frame.power;
    const QRectF card = powerCard(width);
    p.save();
    p.setOpacity(shown);
    const qreal scale = POWER_FROM + (1 - POWER_FROM) * curveSpring(shown);
    p.translate(card.center());
    p.scale(scale, scale);
    p.translate(-card.center());
    p.setPen(QPen(QColor(255, 255, 255, qRound(0.1 * 255)), 1));
    p.setBrush(POWER_FILL);
    p.drawRoundedRect(card.adjusted(0.5, 0.5, -0.5, -0.5), POWER_RADIUS, POWER_RADIUS);
    drawText(p, QRectF(card.x(), card.y() + 36, card.width(), 17), Qt::AlignHCenter | Qt::AlignVCenter,
             power.header.toUpper(), sora(13, QFont::DemiBold, 0.78), INK3);
    static const QHash<QString, QString> icons = { { "suspend", "power-moon" }, { "reboot", "power-reboot" },
                                                   { "poweroff", "power-off" } };
    for (int i = 0; i < power.keys.size(); i++) {
        const QRectF item = powerItem(power, i, width);
        const qreal f = frame.powerFocus.value(i, i == power.focus ? 1 : 0);
        const QPointF center(item.center().x(), item.y() + POWER_DISC / 2);
        const qreal disc = POWER_DISC * (1 + (POWER_DISC_FOCUS - 1) * f);
        p.setPen(Qt::NoPen);
        p.setBrush(mix(POWER_DISC_FILL, INK, f));
        p.drawEllipse(center, disc / 2, disc / 2);
        drawIcon(p, icons.value(power.keys[i]), center, 30, mix(INK, Qt::black, f));
        drawText(p, QRectF(item.x() - 20, item.y() + POWER_DISC + 14, item.width() + 40, 20), Qt::AlignHCenter | Qt::AlignVCenter,
                 power.labels.value(i), sora(15, f > 0.5 ? QFont::DemiBold : QFont::Medium), mix(POWER_LABEL, INK, f));
    }
    drawText(p, QRectF(card.x(), card.bottom() - 28 - 18, card.width(), 18), Qt::AlignHCenter | Qt::AlignVCenter,
             power.note, sora(13, QFont::Medium), POWER_NOTE);
    p.restore();
}


// --- Mixeur de volume (docs/design/mixer/SPEC.md §2, §4) ---

const qreal MIXER_WIDTH = 752;           // comme la grille du centre de contrôle
const qreal MIXER_TITLE_TOP = 72;
const qreal MIXER_FADERS_TOP = 176;
const qreal MIXER_FADER_HEIGHT = 400;
const qreal MIXER_APP_WIDTH = 99;
const qreal MIXER_APP_STEP = 111;
const int MIXER_VISIBLE = 5;             // applis visibles ; au-delà, la rangée défile
const qreal MIXER_SEPARATOR_X = 559;     // depuis le bord gauche de la zone des faders
const qreal MIXER_CONSOLE_X = 576;
const qreal MIXER_CONSOLE_WIDTH = 120;
const qreal MIXER_RADIUS = 24;
const qreal MIXER_FOCUS_SCALE = 1.05;
const qreal MIXER_POP_FROM = 0.9;        // une appli qui arrive grandit depuis 90 %
const qreal MIXER_EDGE_FADE = 0.45;      // l'appli du bord, quand d'autres attendent derrière
const QColor MIXER_GLASS(255, 255, 255, qRound(0.10 * 255));
const QColor MIXER_FILL(245, 245, 247, qRound(0.94 * 255));
const QColor MIXER_RING(245, 245, 247, qRound(0.55 * 255));
const QColor MIXER_LINE_INK(245, 245, 247, qRound(0.55 * 255));
const QColor MIXER_BARS_INK(245, 245, 247, qRound(0.85 * 255));
const qreal MIXER_VEIL = 0.15;           // voile noir sur le fond, mixeur ouvert
const qreal MIXER_CC_BLUR = 14;          // flou du centre de contrôle qui plonge (px du canevas)
const qreal MIXER_BLUR = 12;             // flou du mixeur qui arrive

// Tracés des icônes (viewBox 20 × 20), ceux des planches (objet D).
const QHash<QString, QString>& mixerPaths()
{
    static const QHash<QString, QString> paths = {
        { "game", "M6.2 6h7.6a4 4 0 0 1 3.9 3.1l1 4.6a1.9 1.9 0 0 1-3.3 1.6L13.6 13H6.4l-1.8 2.3a1.9 1.9 0 0 1-3.3-1.6l1-4.6A4 4 0 0 1 6.2 6zM6.5 8.4v3M5 9.9h3M13.2 9h.01M14.8 10.7h.01" },
        { "chat", "M4 4h12a1.5 1.5 0 0 1 1.5 1.5V13a1.5 1.5 0 0 1-1.5 1.5H9.5L6 17.5v-3H4A1.5 1.5 0 0 1 2.5 13V5.5A1.5 1.5 0 0 1 4 4z" },
        { "music", "M7.5 15V4.8l9-1.8v10M7.5 15a2.3 2.3 0 1 1-4.6 0a2.3 2.3 0 0 1 4.6 0zM16.5 13a2.3 2.3 0 1 1-4.6 0a2.3 2.3 0 0 1 4.6 0z" },
        { "web", "M10 2.5a7.5 7.5 0 1 0 0 15a7.5 7.5 0 0 0 0-15zM2.5 10h15M10 2.5c2.3 2.4 2.3 12.6 0 15M10 2.5c-2.3 2.4-2.3 12.6 0 15" },
        { "sys", "M5 13.5V9a5 5 0 0 1 10 0v4.5l1.5 1.5h-13zM8.2 17.2a1.9 1.9 0 0 0 3.6 0" },
        { "speaker", "M3 7.5h3l4-3.2v11.4l-4-3.2H3zM13 7.5a3.5 3.5 0 0 1 0 5M15.5 5a7 7 0 0 1 0 10" },
        { "headset", "M3.5 12.5V10a6.5 6.5 0 0 1 13 0v2.5M3.5 12h2.5v4.5H5a1.5 1.5 0 0 1-1.5-1.5zM16.5 12H14v4.5h1a1.5 1.5 0 0 0 1.5-1.5z" },
    };
    return paths;
}

// Une icône des planches, en traits (`filled` : le corps du haut-parleur plein, comme la
// Console) ; barrée si `slash`. Rendue par le lecteur SVG, comme les icônes d'icons/.
void drawMixerIcon(QPainter& p, const QString& name, QPointF center, qreal size, const QColor& color,
                   bool slash, bool filled, qreal stroke)
{
    static QHash<QString, QImage> cache;
    const int px = qMax(1, qRound(size * s_pixelScale));
    const QString key = QStringLiteral("%1/%2/%3/%4/%5/%6").arg(name).arg(px).arg(color.rgba()).arg(slash).arg(filled).arg(stroke);
    auto found = cache.constFind(key);
    if (found == cache.constEnd()) {
        QString body = mixerPaths().value(name, mixerPaths().value(QStringLiteral("speaker")));
        QString paths = QStringLiteral("<path d='%1'/>").arg(body);
        if (filled && name == QLatin1String("speaker")) {
            paths = QStringLiteral("<path d='M3 7.5h3l4-3.2v11.4l-4-3.2H3z' fill='#fff' stroke='none'/>"
                                   "<path d='M13 7.5a3.5 3.5 0 0 1 0 5M15.5 5a7 7 0 0 1 0 10'/>");
        }
        if (slash) {
            paths += QStringLiteral("<path d='M3 3l14 14'/>");
        }
        QByteArray svg = QStringLiteral("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 20 20' width='20' height='20'>"
                                        "<g fill='none' stroke='#fff' stroke-width='%1' stroke-linecap='round' "
                                        "stroke-linejoin='round'>%2</g></svg>").arg(stroke).arg(paths).toUtf8();
        QBuffer buffer(&svg);
        QImageReader reader(&buffer, "svg");
        reader.setScaledSize(QSize(px, px));
        QImage image = reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        if (!image.isNull()) {
            QPainter tint(&image);
            tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
            tint.fillRect(image.rect(), color);
        }
        found = cache.insert(key, image);
    }
    if (!found->isNull()) {
        p.drawImage(QRectF(center.x() - size / 2, center.y() - size / 2, size, size), *found);
    }
}

qreal mixerLeft(qreal width)
{
    return (width - MIXER_WIDTH) / 2 + 28;      // la zone des faders, comme le titre
}

// Le fader `i` (0…n-1 les applis, n la console) et son opacité (rangée qui défile).
QRectF mixerFaderRect(const StreamPainter::Mixer& mixer, int i, qreal width, qreal* opacity = nullptr)
{
    const qreal x0 = mixerLeft(width);
    const int n = mixer.apps.size();
    if (opacity != nullptr) {
        *opacity = 1;
    }
    if (i >= n) {
        return QRectF(x0 + MIXER_CONSOLE_X, MIXER_FADERS_TOP, MIXER_CONSOLE_WIDTH, MIXER_FADER_HEIGHT);
    }
    // Moins de 5 : contre le séparateur. Plus : une fenêtre de 5 qui suit le focus.
    const qreal slot = n <= MIXER_VISIBLE ? MIXER_VISIBLE - n + i : i - mixer.offset;
    if (opacity != nullptr && n > MIXER_VISIBLE) {
        qreal o = qBound<qreal>(0, qMin(slot + 1, MIXER_VISIBLE - slot), 1);
        if ((slot < 0.5 && mixer.offset > 0.5) || (slot > MIXER_VISIBLE - 1.5 && n - mixer.offset > MIXER_VISIBLE + 0.5)) {
            o *= MIXER_EDGE_FADE;
        }
        *opacity = o;
    }
    return QRectF(x0 + slot * MIXER_APP_STEP, MIXER_FADERS_TOP, MIXER_APP_WIDTH, MIXER_FADER_HEIGHT);
}

// Les trois petites barres « l'appli joue du son » (cocoEq des planches).
void drawMixerBars(QPainter& p, QPointF bottomLeft, qreal phase)
{
    static const qreal periods[] = { 520, 680, 440 };
    static const qreal offsets[] = { 0, -180, -90 };
    p.setPen(Qt::NoPen);
    p.setBrush(MIXER_BARS_INK);
    for (int i = 0; i < 3; i++) {
        const qreal t = phase - offsets[i];
        const qreal u = std::fmod(t, 2 * periods[i]) / periods[i];
        const qreal level = 0.3 + 0.7 * ease(QEasingCurve::InOutSine, u < 1 ? u : 2 - u);
        const qreal h = 10 * level;
        p.drawRoundedRect(QRectF(bottomLeft.x() + i * 4, bottomLeft.y() - h, 2, h), 1, 1);
    }
}

void drawMixerFader(QPainter& p, const StreamPainter::MixerFader& f, const QRectF& box, qreal phase, bool console)
{
    p.save();
    const qreal pop = f.pop;
    p.setOpacity(p.opacity() * qBound<qreal>(0, pop, 1));
    const QPointF center(box.center().x(), box.y() + box.height() / 2 + 20);
    const qreal popScale = MIXER_POP_FROM + (1 - MIXER_POP_FROM) * pop;
    p.translate(center);
    p.scale(popScale, popScale);
    p.translate(-center);

    // Le fader (seul à grandir en focus).
    p.save();
    const qreal focusScale = 1 + (MIXER_FOCUS_SCALE - 1) * f.focus;
    p.translate(box.center());
    p.scale(focusScale, focusScale);
    p.translate(-box.center());
    if (f.focus > 0.01) {
        drawBoxShadow(p, box, MIXER_RADIUS, 24, 48, 0.45 * qMin<qreal>(1, f.focus));
    }
    p.setPen(QPen(MIXER_GLASS, 1));
    p.setBrush(MIXER_GLASS);
    p.drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), MIXER_RADIUS, MIXER_RADIUS);
    const qreal value = qBound<qreal>(0, f.value, 1);
    QPainterPath shape;
    shape.addRoundedRect(box.adjusted(1, 1, -1, -1), MIXER_RADIUS - 1, MIXER_RADIUS - 1);
    p.save();
    p.setClipPath(shape);
    p.fillRect(QRectF(box.x(), box.bottom() - box.height() * value, box.width(), box.height() * value),
               f.muted ? MIXER_FILL_MUTED : MIXER_FILL);
    p.restore();
    const int percentValue = qRound(value * 100);
    const QString shown = f.muted ? QCoreApplication::translate("StreamMenu", "Coupé")
                                  : QCoreApplication::translate("StreamMenu", "%1 %").arg(percentValue);
    QFont valueFont = sora(13, QFont::DemiBold);
    valueFont.setFeature("tnum", 1);        // chiffres tabulaires
    drawText(p, QRectF(box.x(), box.y() + 16, box.width(), 18), Qt::AlignHCenter | Qt::AlignVCenter, shown, valueFont,
             f.muted ? INK2 : percentValue >= 95 ? INK_DARK : INK);
    drawMixerIcon(p, f.icon, QPointF(box.center().x(), box.bottom() - 20 - 12), 24,
                  f.muted ? INK2 : percentValue >= 14 ? INK_DARK : INK, f.muted, console);
    if (f.focus > 0) {
        QColor ring = MIXER_RING;
        ring.setAlphaF(ring.alphaF() * qMin<qreal>(1, f.focus));
        p.setPen(QPen(ring, 3));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(box.adjusted(-1.5, -1.5, 1.5, 1.5), MIXER_RADIUS + 1.5, MIXER_RADIUS + 1.5);
    }
    p.restore();

    // Le nom (coupé à la largeur du fader + 12), les barres, la ligne en dessous.
    const QFont nameFont = sora(13, QFont::DemiBold);
    const bool bars = f.active && !f.muted;
    const qreal barsWidth = bars ? 6 + 10 : 0;
    const QString name = elideText(p, f.name, nameFont, box.width() + 12 - barsWidth);
    const qreal nameWidth = textWidth(p, name, nameFont);
    const qreal nameX = box.center().x() - (nameWidth + barsWidth) / 2;
    const qreal nameTop = box.bottom() + 14;
    drawText(p, QRectF(nameX, nameTop, nameWidth + 1, 17), Qt::AlignLeft | Qt::AlignVCenter, name, nameFont,
             f.muted ? INK3 : INK);
    if (bars) {
        drawMixerBars(p, QPointF(nameX + nameWidth + 6, nameTop + 13), phase);
    }
    if (!f.line.isEmpty()) {
        drawText(p, QRectF(box.x() - 20, nameTop + 19, box.width() + 40, 15), Qt::AlignHCenter | Qt::AlignVCenter,
                 f.line, sora(11, QFont::Medium), MIXER_LINE_INK);
    }
    p.restore();
}

// Le mixeur sans sa légende (elle ne plonge pas avec lui).
void drawMixer(QPainter& p, const StreamPainter::Mixer& mixer, qreal width)
{
    const qreal x0 = mixerLeft(width);
    drawText(p, QRectF(x0, MIXER_TITLE_TOP, 500, 28), Qt::AlignLeft | Qt::AlignVCenter, mixer.title,
             sora(22, QFont::DemiBold, -0.44), INK);
    drawText(p, QRectF(x0, MIXER_TITLE_TOP + 30, 500, 17), Qt::AlignLeft | Qt::AlignVCenter, mixer.subtitle,
             sora(13, QFont::Medium), INK2);
    // La puce de sortie, à droite, centrée sur le bloc du titre.
    const QFont chipFont = sora(13, QFont::DemiBold);
    const qreal chipWidth = 10 + 15 + 7 + textWidth(p, mixer.chip, chipFont) + 12;
    const QRectF chip(x0 + 696 - chipWidth, MIXER_TITLE_TOP + 8.5, chipWidth, 30);
    p.setPen(Qt::NoPen);
    p.setBrush(MIXER_GLASS);
    p.drawRoundedRect(chip, 15, 15);
    drawMixerIcon(p, mixer.headset ? QStringLiteral("headset") : QStringLiteral("speaker"),
                  QPointF(chip.x() + 10 + 7.5, chip.center().y()), 15, INK, false, false, 1.7);
    drawText(p, QRectF(chip.x() + 32, chip.y(), chipWidth - 32, 30), Qt::AlignLeft | Qt::AlignVCenter, mixer.chip, chipFont, INK);

    const int n = mixer.apps.size();
    for (int i = 0; i < n; i++) {
        qreal opacity = 1;
        const QRectF box = mixerFaderRect(mixer, i, width, &opacity);
        if (opacity <= 0) {
            continue;
        }
        const qreal base = p.opacity();
        p.setOpacity(base * opacity);
        drawMixerFader(p, mixer.apps[i], box, mixer.barsPhase, false);
        p.setOpacity(base);
    }
    if (!mixer.message.isEmpty()) {
        drawText(p, QRectF(x0, MIXER_FADERS_TOP, MIXER_SEPARATOR_X - 24, MIXER_FADER_HEIGHT), Qt::AlignCenter,
                 elideText(p, mixer.message, sora(15, QFont::Medium), MIXER_SEPARATOR_X - 24), sora(15, QFont::Medium), INK2);
    }
    p.fillRect(QRectF(x0 + MIXER_SEPARATOR_X, MIXER_FADERS_TOP + 20, 1, 360), QColor(255, 255, 255, qRound(0.12 * 255)));
    drawMixerFader(p, mixer.console, mixerFaderRect(mixer, n, width), mixer.barsPhase, true);
}

// Ce que couvrent le centre de contrôle (en-tête et légende compris) et le mixeur, avec la marge
// de leur flou, en pixels de l'écran : les images cuites s'y limitent (moins de pixels à poser).
QRect diveArea(QSize screen, bool mixerArea)
{
    const qreal scale = screen.height() / CANVAS_HEIGHT;
    const qreal width = canvasWidth(screen);
    const qreal left = (width - MIXER_WIDTH) / 2;
    const QRectF canvas = mixerArea ? QRectF(left - 40, 40, MIXER_WIDTH + 80, 680 - 40)
                                    : QRectF(left - 40, 40, MIXER_WIDTH + 80, LEGEND_TOP + GLYPH_SIZE + 30 - 40);
    return QRect(QPointF(canvas.topLeft() * scale).toPoint(), QPointF(canvas.bottomRight() * scale).toPoint())
        .intersected(QRect(QPoint(0, 0), screen));
}

// La plongée : une image (posée sur `area`, en pixels de l'écran), agrandie autour de `origin`.
void drawDive(QPainter& p, const QImage& image, const QRect& area, QPointF origin, qreal scale, qreal opacity, bool smooth = true)
{
    if (image.isNull() || opacity <= 0.01) {
        return;
    }
    p.save();
    p.resetTransform();
    p.setRenderHint(QPainter::SmoothPixmapTransform, smooth);
    p.translate(origin);
    p.scale(scale, scale);
    p.translate(-origin);
    p.setOpacity(opacity);
    p.drawImage(QRectF(area), image);
    p.restore();
}

// Une légende dont le glyphe A s'entoure d'un anneau accent qui se remplit (appui maintenu).
void drawHoldLegend(QPainter& p, const QString& layout, const QString& label, qreal hold, qreal width, qreal top)
{
    const QFont font = sora(LEGEND_SIZE, QFont::Medium);
    const QString resume = QCoreApplication::translate("StreamMenu", "Reprendre");
    const qreal total = GLYPH_SIZE + LEGEND_GLYPH_GAP + textWidth(p, resume, font) + LEGEND_GAP
                      + GLYPH_SIZE + LEGEND_GLYPH_GAP + textWidth(p, label, font);
    qreal x = (width - total) / 2;
    drawGlyph(p, QPointF(x, top), QStringLiteral("B"), layout, INK, GLYPH_EDGE);
    x += GLYPH_SIZE + LEGEND_GLYPH_GAP;
    drawText(p, QRectF(x, top, 300, GLYPH_SIZE), Qt::AlignLeft | Qt::AlignVCenter, resume, font, LEGEND_INK);
    x += textWidth(p, resume, font) + LEGEND_GAP;
    drawGlyph(p, QPointF(x, top), QStringLiteral("A"), layout, INK, GLYPH_EDGE);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(ACCENT, 2, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(QRectF(x + GLYPH_SIZE / 2 - 13, top + GLYPH_SIZE / 2 - 13, 26, 26), 90 * 16, -qRound(360 * 16 * hold));
    x += GLYPH_SIZE + LEGEND_GLYPH_GAP;
    drawText(p, QRectF(x, top, 400, GLYPH_SIZE), Qt::AlignLeft | Qt::AlignVCenter, label, font, LEGEND_INK);
}

// Réduite puis agrandie en la dessinant : un flou de `blur` px du canevas, sans coût ensuite.
QImage softened(const QImage& image, qreal blur)
{
    const int divisor = qMax(2, qRound(blur * s_pixelScale / 2));
    return image.scaled(qMax(1, image.width() / divisor), qMax(1, image.height() / divisor),
                        Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

}

void StreamPainter::setAccent(const QColor& accent)
{
    ACCENT = accent.isValid() ? accent : QColor("#F2802A");
    ACCENT_SOFT = QColor(ACCENT.red(), ACCENT.green(), ACCENT.blue(), qRound(0.22 * 255));
}

void StreamPainter::setIconRoot(const QString& root)
{
    s_iconRoot = root.endsWith(QLatin1Char('/')) ? root : root + QLatin1Char('/');
}

int StreamPainter::micRowAt(QSize screen, QPointF pos, bool footer, qreal* gain)
{
    if (screen.isEmpty()) {
        return -2;
    }
    const QPointF c = pos * (CANVAS_HEIGHT / screen.height());
    const MicLayout l = micLayout(canvasWidth(screen), footer);
    if (!l.panel.contains(c)) {
        return -2;
    }
    if (l.volume.contains(c)) {
        if (gain != nullptr) {
            *gain = qBound<qreal>(0, (c.x() - l.rail.x()) / l.rail.width(), 1);
        }
        return MicRowVolume;
    }
    return l.header.contains(c) ? MicRowHeader : l.listen.contains(c) ? MicRowListen : l.badge.contains(c) ? MicRowBadge : -1;
}

QImage StreamPainter::paintMicBehind(const Frame& frame, QSize screen)
{
    if (screen.isEmpty()) {
        return QImage();
    }
    QImage image(screen, QImage::Format_ARGB32_Premultiplied);
    if (image.isNull()) {
        return QImage();
    }
    image.setDotsPerMeterX(2835);
    image.setDotsPerMeterY(2835);
    image.fill(Qt::transparent);
    {
        Frame view = frame;
        view.mic.morph = 1;     // sans la tuile, devenue panneau
        QPainter p(&image);
        beginCanvas(p, screen);
        s_pixelScale = screen.height() / CANVAS_HEIGHT;
        const qreal width = canvasWidth(screen);
        const QPointF center(width / 2, CANVAS_HEIGHT / 2);
        p.translate(center);
        p.scale(MIC_BEHIND_SCALE, MIC_BEHIND_SCALE);
        p.translate(-center);
        drawControl(p, view, width, 1, 0);
    }
    // Réduite puis agrandie, lissée : un flou d'une dizaine de pixels, sans coût ensuite.
    // (tout reste en petit : agrandir une seule fois, en dessinant, évite un à-coup à l'ouverture)
    const auto reduced = [screen](int divisor) {
        return QSize(qMax(1, screen.width() / divisor), qMax(1, screen.height() / divisor));
    };
    const QImage soft = image.scaled(reduced(MIC_BEHIND_BLUR_DIVISOR), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const QImage glass = soft.scaled(reduced(MIC_GLASS_BLUR_DIVISOR), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                             .scaled(reduced(MIC_BEHIND_BLUR_DIVISOR), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

    const MicLayout l = micLayout(canvasWidth(screen), frame.mic.footer);
    QImage shadow(reduced(MIC_SHADOW_RASTER_DIVISOR), QImage::Format_ARGB32_Premultiplied);
    shadow.fill(Qt::transparent);
    {
        QPainter p(&shadow);
        beginCanvas(p, shadow.size());
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, qRound(MIC_SHADOW_OPACITY * 255)));
        p.drawRoundedRect(l.panel.translated(0, MIC_SHADOW_OFFSET), MIC_PANEL_RADIUS, MIC_PANEL_RADIUS);
    }
    shadow = shadow.scaled(reduced(MIC_SHADOW_BLUR_DIVISOR), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                   .scaled(reduced(MIC_SHADOW_RASTER_DIVISOR), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

    // Tout est cuit en une image : le redessin à 30 Hz du panneau n'a plus aucun flou à calculer.
    QImage baked(screen, QImage::Format_ARGB32_Premultiplied);
    baked.setDotsPerMeterX(2835);
    baked.setDotsPerMeterY(2835);
    baked.fill(Qt::transparent);
    QPainter p(&baked);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const qreal scale = screen.height() / CANVAS_HEIGHT;
    QPainterPath panel;
    panel.addRoundedRect(QRectF(l.panel.topLeft() * scale, l.panel.size() * scale),
                         MIC_PANEL_RADIUS * scale, MIC_PANEL_RADIUS * scale);
    QPainterPath outside;
    outside.addRect(baked.rect());
    p.setClipPath(outside.subtracted(panel));
    p.drawImage(baked.rect(), shadow);
    p.setOpacity(MIC_BEHIND_OPACITY);
    p.drawImage(baked.rect(), soft);
    p.setClipPath(panel);
    p.drawImage(baked.rect(), glass);
    p.end();
    return baked;
}

int StreamPainter::mixerAt(const Mixer& mixer, QSize screen, QPointF pos, qreal* value, int fader)
{
    if (screen.isEmpty()) {
        return -2;
    }
    const QPointF c = pos * (CANVAS_HEIGHT / screen.height());
    const qreal width = canvasWidth(screen);
    for (int i = 0; i <= mixer.apps.size(); i++) {
        qreal opacity = 1;
        const QRectF box = mixerFaderRect(mixer, i, width, &opacity);
        if (i == fader || (fader < 0 && opacity > 0.5 && box.adjusted(-6, -6, 6, 40).contains(c))) {
            if (value != nullptr) {
                *value = qBound<qreal>(0, (box.bottom() - c.y()) / box.height(), 1);
            }
            return i;
        }
    }
    return -2;
}

void StreamPainter::paintMixerBake(Frame& frame, QSize screen)
{
    if (screen.isEmpty()) {
        return;
    }
    // Le centre de contrôle seul, tel qu'à cet instant (sans fond ni voile).
    Frame cc = frame;
    cc.backdrop = QImage();
    cc.veil = 0;
    cc.curtain = 0;
    cc.statsOpacity = 0;
    cc.mixer = Mixer();
    QImage sharp = canvasImage(screen);
    paintFrame(cc, sharp);
    s_pixelScale = screen.height() / CANVAS_HEIGHT;
    Mixer& mixer = frame.mixer;
    mixer.ccArea = diveArea(screen, false);
    mixer.ccSharp = sharp.copy(mixer.ccArea);
    mixer.ccBlurred = softened(mixer.ccSharp, MIXER_CC_BLUR);
    // Le mixeur seul, flouté : il arrive ainsi, puis se précise.
    QImage layer = canvasImage(screen);
    layer.fill(Qt::transparent);
    {
        QPainter p(&layer);
        beginCanvas(p, screen);
        drawMixer(p, mixer, canvasWidth(screen));
    }
    mixer.area = diveArea(screen, true);
    mixer.sharp = layer.copy(mixer.area);
    mixer.blurred = softened(mixer.sharp, MIXER_BLUR);
}

int StreamPainter::tileAt(const Control& control, QSize screen, QPointF pos)
{
    if (screen.isEmpty()) {
        return -1;
    }
    const QPointF c = pos * (CANVAS_HEIGHT / screen.height());
    for (int i = 0; i < control.tiles.size(); i++) {
        if (tileRect(control.tiles[i].key, canvasWidth(screen)).contains(c)) {
            return i;
        }
    }
    return -1;
}

qreal StreamPainter::sliderAt(int tile, QSize screen, QPointF pos)
{
    if (screen.isEmpty() || tile < 0 || tile >= TILE_COUNT) {
        return -1;
    }
    const QRectF box = tileRect(QLatin1String(TILE_ORDER[tile]), canvasWidth(screen));
    const qreal y = pos.y() * CANVAS_HEIGHT / screen.height();
    return qBound<qreal>(0, (box.bottom() - y) / box.height(), 1);
}

int StreamPainter::powerAt(const Power& power, QSize screen, QPointF pos)
{
    if (screen.isEmpty()) {
        return -2;
    }
    const QPointF c = pos * (CANVAS_HEIGHT / screen.height());
    const qreal width = canvasWidth(screen);
    for (int i = 0; i < power.keys.size(); i++) {
        if (powerItem(power, i, width).contains(c)) {
            return i;
        }
    }
    return powerCard(width).contains(c) ? -1 : -2;
}

namespace {
void drawLaunch(QPainter& p, const StreamPainter::Frame& frame, QSize screen);
}

void StreamPainter::paintMicTileBars(const Frame& frame, QImage& image)
{
    QPainter p(&image);
    beginCanvas(p, image.size());
    drawTileBars(p, tileRect(QStringLiteral("mic"), canvasWidth(image.size())), frame.mic);
}

bool StreamPainter::paintFrame(const Frame& frame, QImage& image)
{
    if (image.isNull()) {
        return false;
    }
    const QSize screen = image.size();
    image.setDotsPerMeterX(2835);   // 72 ppp, comme canvasImage
    image.setDotsPerMeterY(2835);
    if (frame.curtain >= 1) {
        image.fill(Qt::black);
        if (frame.launch.show > 0 || !frame.launch.hint.isEmpty()) {
            QPainter p(&image);
            drawLaunch(p, frame, screen);
        }
        return true;
    }

    // --- Fond : l'image du jeu floutée, ou un voile en attendant ---
    // Posée entièrement (presque tout le temps), elle est simplement recopiée : c'est
    // le plus gros de l'image, inutile de la mélanger à quoi que ce soit.
    const bool solid = frame.backdrop.size() == screen && frame.veil >= 1 && frame.blurMix >= 1;
    if (solid) {
        const QImage backdrop = frame.backdrop.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        for (int y = 0; y < screen.height(); y++) {
            memcpy(image.scanLine(y), backdrop.constScanLine(y), screen.width() * 4);
        }
    }
    else if (frame.backdrop.size() != screen || frame.blurMix <= 0) {
        image.fill(QColor(0, 0, 0, qRound(SHEET_DIM * 255 * frame.veil)));
    }
    QPainter p(&image);
    if (!solid && frame.backdrop.size() == screen && frame.blurMix > 0) {
        // En fondu : l'image floutée remplace ce qu'il y avait (une seule passe)…
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.setOpacity(frame.veil * frame.blurMix);
        p.drawImage(0, 0, frame.backdrop);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.setOpacity(1);
        // …et le voile qu'elle remplace s'efface par-dessus.
        if (frame.blurMix < 1) {
            p.fillRect(image.rect(), QColor(0, 0, 0, qRound(SHEET_DIM * 255 * frame.veil * (1 - frame.blurMix))));
        }
    }

    beginCanvas(p, screen);
    s_pixelScale = screen.height() / CANVAS_HEIGHT;

    // --- Centre de contrôle ---
    const qreal width = canvasWidth(screen);
    const qreal headerT = frame.openMs - HEADER_DELAY;
    qreal headerOpacity = qBound<qreal>(0, headerT / ENTRY_FADE, 1);
    qreal headerShift = -HEADER_SHIFT * (1 - curveMain(headerT / HEADER_MOVE));
    if (frame.closing > 0) {
        headerOpacity *= 1 - qMin<qreal>(1, frame.closing * CLOSE_MOVE / 200);
        headerShift = -HEADER_SHIFT * frame.closing;
    }
    // Mixeur : la plongée remplace le centre de contrôle par ses images cuites (paintMixerBake) ;
    // avant elles (appui maintenu), il grossit simplement autour de la tuile Volume.
    const StreamPainter::Mixer& mixer = frame.mixer;
    const QPointF origin = tileRect(QStringLiteral("volume"), width).center();
    // (plongé jusqu'au bout : plus rien du centre de contrôle)
    const bool dive = mixer.shown && (!mixer.ccSharp.isNull() || mixer.ccOpacity <= 0);
    if (dive) {
        const QPointF pixels = origin * s_pixelScale;
        // (l'image nette, agrandie, s'efface en 300 ms : sans lissage, deux fois moins chère)
        drawDive(p, mixer.ccSharp, mixer.ccArea, pixels, mixer.ccScale, mixer.ccOpacity * (1 - mixer.ccBlur), mixer.ccScale == 1);
        drawDive(p, mixer.ccBlurred, mixer.ccArea, pixels, mixer.ccScale, mixer.ccOpacity * mixer.ccBlur);
    }
    p.save();
    if (!dive && mixer.ccScale != 1) {
        p.translate(origin);
        p.scale(mixer.ccScale, mixer.ccScale);
        p.translate(-origin);
    }
    if (!dive) {
    // Les statistiques s'effacent derrière le centre de contrôle, et reviennent à sa fermeture.
    drawStats(p, frame.stats, frame.statsOpacity * (1 - headerOpacity));
    // Sous la carte d'alimentation, le centre de contrôle s'estompe (la maquette le floute).
    p.setOpacity(1 - POWER_RECEDE * frame.powerMix);
    const StreamPainter::Mic& mic = frame.mic;
    const qreal baseOpacity = p.opacity();
    const qreal behind = mic.behind;
    const bool baked = !mic.behindImage.isNull();
    if (behind < 1 || !baked) {
        // Le centre de contrôle, net ; il recule derrière le panneau et cède la place au rendu cuit.
        p.save();
        const QPointF center(width / 2, CANVAS_HEIGHT / 2);
        const qreal scale = 1 - (1 - MIC_BEHIND_SCALE) * behind;
        p.translate(center);
        p.scale(scale, scale);
        p.translate(-center);
        p.setOpacity(baseOpacity * (1 - (1 - MIC_BEHIND_OPACITY) * behind) * (baked ? 1 - behind : 1));
        drawControl(p, frame, width, headerOpacity, headerShift);
        p.restore();
    }
    if (baked && behind > 0) {
        p.save();
        p.resetTransform();
        p.setOpacity(baseOpacity * behind);
        p.drawImage(image.rect(), mic.behindImage);
        p.restore();
    }
    p.setOpacity(1);
    const qreal legendOpacity = headerOpacity * (1 - frame.powerMix) * (1 - qMin<qreal>(1, mic.morph));
    if (legendOpacity > 0) {
        p.setOpacity(legendOpacity);
        const QString focused = frame.control.tiles.value(frame.control.focus).key;
        if (focused == QLatin1String("mic")) {
            drawMicLegend(p, frame, width, LEGEND_TOP + 1);
        }
        else if (focused == QLatin1String("volume") && frame.volumeHold > 0) {
            drawHoldLegend(p, frame.layout, QCoreApplication::translate("StreamMenu", "Maintenir… mixeur"),
                           frame.volumeHold, width, LEGEND_TOP);
        }
        else if (focused == QLatin1String("volume") && !frame.volumeAction.isEmpty()) {
            drawLegend(p, { { QStringLiteral("B"), QCoreApplication::translate("StreamMenu", "Reprendre") },
                            { QStringLiteral("A"), frame.volumeAction },
                            { QString(QChar(0x25B2)) + QChar(0x25BC), QCoreApplication::translate("StreamMenu", "Régler") } },
                       width, LEGEND_TOP, frame.layout);
        }
        else {
            drawLegend(p, { { QStringLiteral("B"), QCoreApplication::translate("StreamMenu", "Reprendre") },
                            { QStringLiteral("A"), frame.control.activateLabel },
                            { QString(QChar(0x25B2)) + QChar(0x25BC), QCoreApplication::translate("StreamMenu", "Régler") } },
                       width, LEGEND_TOP, frame.layout);
        }
        p.setOpacity(1);
    }
    }
    p.restore();

    // --- Mixeur de volume : sur un voile, il arrive de la tuile (net, puis d'abord flouté) ---
    if (mixer.shown && mixer.opacity > 0) {
        p.save();
        p.resetTransform();
        p.fillRect(image.rect(), QColor(0, 0, 0, qRound(255 * MIXER_VEIL * mixer.opacity)));
        p.restore();
        const bool settling = mixer.blur > 0.01 && !mixer.sharp.isNull();
        if (settling) {     // encore flou : ses images cuites, sans rien redessiner
            drawDive(p, mixer.sharp, mixer.area, origin * s_pixelScale, mixer.scale, mixer.opacity * (1 - mixer.blur));
            drawDive(p, mixer.blurred, mixer.area, origin * s_pixelScale, mixer.scale, mixer.opacity * mixer.blur);
        }
        else {
            p.save();
            p.translate(origin);
            p.scale(mixer.scale, mixer.scale);
            p.translate(-origin);
            p.setOpacity(mixer.opacity);
            drawMixer(p, mixer, width);
            p.restore();
        }
        p.setOpacity(mixer.opacity);
        drawLegend(p, { { QStringLiteral("B"), QCoreApplication::translate("StreamMenu", "Fermer") },
                        { QString(QChar(0x25C0)) + QChar(0x25B6), QCoreApplication::translate("StreamMenu", "Choisir") },
                        { QString(QChar(0x25B2)) + QChar(0x25BC), QCoreApplication::translate("StreamMenu", "Régler") },
                        { QStringLiteral("A"), mixer.aLabel } },
                   width, MIC_LEGEND_TOP, frame.layout);
        p.setOpacity(1);
    }

    // --- Panneau du micro ---
    const StreamPainter::Mic& mic = frame.mic;
    if (mic.morph > 0) {
        drawMicPanel(p, mic, tileRect(QStringLiteral("mic"), width), width);
        p.setOpacity(qMin<qreal>(1, mic.morph));
        drawLegend(p, { { QStringLiteral("B"), QCoreApplication::translate("StreamMenu", "Fermer") },
                        { QStringLiteral("A"), QCoreApplication::translate("StreamMenu", "Activer / désactiver") },
                        { QString(QChar(0x25C0)) + QChar(0x25B6), QCoreApplication::translate("StreamMenu", "Régler") } },
                   width, MIC_LEGEND_TOP, frame.layout);
        p.setOpacity(1);
    }
    drawMicPill(p, mic.toast, width, QCoreApplication::translate("StreamMenu", "M'écouter s'est arrêté"), true);

    // --- Menu d'alimentation ---
    drawPower(p, frame, width);
    if (frame.powerMix > 0) {
        p.setOpacity(frame.powerMix);
        drawLegend(p, { { QString(QChar(0x25C0)) + QChar(0x25B6), QCoreApplication::translate("StreamMenu", "Choisir") },
                        { QStringLiteral("A"), QCoreApplication::translate("StreamMenu", "Confirmer") },
                        { QStringLiteral("B"), QCoreApplication::translate("StreamMenu", "Annuler") } },
                   width, CANVAS_HEIGHT - LEGEND_BOTTOM - GLYPH_SIZE, frame.layout, 26);
        p.setOpacity(1);
    }

    if (frame.curtain > 0) {
        p.resetTransform();
        p.fillRect(image.rect(), QColor(0, 0, 0, qRound(255 * frame.curtain)));
        if (frame.launch.show > 0 || !frame.launch.hint.isEmpty()) {
            drawLaunch(p, frame, screen);
        }
    }
    return solid;
}

bool StreamPainter::showsSomething(const QImage& small)
{
    int shades[33] = {};
    for (int y = 0; y < small.height(); y++) {
        for (int x = 0; x < small.width(); x++) {
            shades[qGray(small.pixel(x, y)) / 8]++;
        }
    }
    int most = 0;   // la teinte dominante, à cheval ou non sur deux classes
    for (int i = 0; i < 32; i++) {
        most = qMax(most, shades[i] + shades[i + 1]);
    }
    return qint64(most) * 100 < qint64(small.width()) * small.height() * 99;
}

QImage StreamPainter::launchImage(const QImage& source, QSize screen)
{
    if (source.isNull() || screen.isEmpty()) {
        return QImage();
    }
    const qreal drift = 1.02;   // Theme.launchDriftFrom
    const QSize size = source.size().scaled(screen * drift, Qt::KeepAspectRatioByExpanding);
    QImage image(screen, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::black);
    QPainter p(&image);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRectF((screen.width() - size.width()) / 2.0, (screen.height() - size.height()) / 2.0,
                       size.width(), size.height()), source);
    p.fillRect(image.rect(), QColor(0, 0, 0, qRound(0.58 * 255)));   // Theme.launchDim
    return image;
}

namespace {

qreal easeIn(qreal t) { return curve(t, QPointF(0.4, 0), QPointF(1, 1)); }

// La batterie presque vide de la bannière : contour, un trait orange.
void drawLowBattery(QPainter& p, QPointF center)
{
    p.save();
    p.translate(center - QPointF(13, 6.5));
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(245, 245, 247, qRound(0.7 * 255)), 1));
    p.drawRoundedRect(QRectF(0.5, 0.5, 23, 12), 3.5, 3.5);
    p.setPen(Qt::NoPen);
    p.setBrush(ACCENT);
    p.drawRoundedRect(QRectF(2, 2, 2.6, 9), 1.2, 1.2);
    p.setBrush(QColor(245, 245, 247, qRound(0.7 * 255)));
    p.drawRoundedRect(QRectF(24.8, 4.5, 1.6, 4), 0.8, 0.8);
    p.restore();
}

void drawBanner(QPainter& p, const StreamPainter::Overlay& o, qreal width)
{
    const StreamPainter::Banner& b = o.banner;
    if (b.title.isEmpty() || o.bannerIn <= 0) {
        return;
    }
    // Arrivée : fondu de 240 ms, glissement et échelle au ressort (640) ; départ plus vif (360).
    qreal opacity = qMin<qreal>(1, o.bannerIn * 640 / 240), move = curveSpring(o.bannerIn);
    if (o.bannerOut > 0) {
        opacity *= 1 - qMin<qreal>(1, o.bannerOut * 360 / 280);
        move *= 1 - easeIn(o.bannerOut);
    }
    if (opacity <= 0) {
        return;
    }
    const qreal height = b.alert ? 64 : 56, disc = b.alert ? 44 : 40, gap = b.alert ? 14 : 12;
    const qreal padLeft = b.alert ? 12 : 10, padRight = 22;
    const QFont title = sora(b.alert ? 15 : 14, QFont::DemiBold);
    const QFont sub = sora(12, QFont::Medium);
    const qreal textW = qMax(textWidth(p, b.title, title), textWidth(p, b.sub, sub));
    const QRectF box((width - (padLeft + disc + gap + textW + padRight)) / 2, BANNER_TOP,
                     padLeft + disc + gap + textW + padRight, height);
    p.save();
    p.setOpacity(opacity);
    p.translate(box.center().x(), box.top() - BANNER_SHIFT * (1 - move));
    const qreal scale = BANNER_FROM + (1 - BANNER_FROM) * move;
    p.scale(scale, scale);
    p.translate(-box.center().x(), -box.top());
    p.setPen(QPen(QColor(255, 255, 255, qRound(0.12 * 255)), 1));
    p.setBrush(BANNER_FILL);
    p.drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), height / 2, height / 2);
    const QPointF c(box.x() + padLeft + disc / 2, box.center().y());
    p.setPen(Qt::NoPen);
    p.setBrush(b.accent ? ACCENT : BANNER_DISC);
    p.drawEllipse(c, disc / 2, disc / 2);
    if (b.icon == StreamPainter::Banner::Battery) {
        drawLowBattery(p, c);
    }
    else if (b.icon == StreamPainter::Banner::Network) {
        drawIcon(p, QStringLiteral("game-wifi"), c, QSizeF(19, 14), INK);
    }
    else if (b.icon == StreamPainter::Banner::Pad) {
        drawIcon(p, QStringLiteral("game-pad"), c, QSizeF(24, 17.5), INK);
    }
    else {
        drawCheck(p, QRectF(c.x() - 10, c.y() - 10, 20, 20), INK, 1);
    }
    const qreal x = box.x() + padLeft + disc + gap;
    drawText(p, QRectF(x, c.y() - 18, textW + 1, 19), Qt::AlignLeft | Qt::AlignVCenter, b.title, title, INK);
    drawText(p, QRectF(x, c.y() + 2, textW + 1, 16), Qt::AlignLeft | Qt::AlignVCenter, b.sub, sub,
             QColor(245, 245, 247, qRound(0.62 * 255)));
    p.restore();
}

// La roue d'attente (LoaderRing en petit) : piste orange à 25 %, arc qui tourne.
void drawSpinner(QPainter& p, QPointF c, qreal size, qreal turn)
{
    const qreal r = size * 7 / 18, stroke = size * 2.4 / 18;
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(ACCENT.red(), ACCENT.green(), ACCENT.blue(), qRound(0.25 * 255)), stroke));
    p.drawEllipse(c, r, r);
    p.setPen(QPen(ACCENT, stroke, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r), int((90 - turn * 360) * 16), int(-360 * 12 / 44.0 * 16));
}

// L'anneau de l'écran de lancement, celui de LoaderRing (Theme.ringSize, ringStroke, ringTrack,
// ringArc) : le flux prend la suite de l'accueil, les deux doivent se superposer.
void drawLaunchRing(QPainter& p, QPointF c, qreal turn)
{
    const qreal size = 49.3, stroke = 8.8, r = (size - stroke) / 2;
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(ACCENT.red(), ACCENT.green(), ACCENT.blue(), qRound(0.3 * 255)), stroke));
    p.drawEllipse(c, r, r);
    p.setPen(QPen(ACCENT, stroke, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r), int((90 - turn * 360) * 16),
              int(-360 * 16 * 34 / 127.23));
}

// L'écran de lancement (LaunchScreen) : l'image, l'anneau qui tourne, le nom du jeu et l'état,
// aux places de Theme.launchColumnTop, ringSize, launchTitle* et launchStatus*.
void drawLaunch(QPainter& p, const StreamPainter::Frame& frame, QSize screen)
{
    const StreamPainter::Launch& launch = frame.launch;
    p.save();
    p.resetTransform();
    p.setOpacity(launch.show);
    if (launch.image.size() == screen) {
        p.drawImage(0, 0, launch.image);
    }
    beginCanvas(p, screen);
    const qreal width = canvasWidth(screen);
    const qreal ring = 49.3, top = 296;
    if (!launch.title.isEmpty()) {   // (vide : l'illustration seule, à la sortie du jeu)
        drawLaunchRing(p, QPointF(width / 2, top + ring / 2), launch.spin);
        const qreal titleY = top + ring + 26;
        drawText(p, QRectF(0, titleY, width, 28), Qt::AlignHCenter | Qt::AlignTop, launch.title,
                 sora(22, QFont::DemiBold, -0.02 * 22), INK);
        drawText(p, QRectF(0, titleY + 28 + 8, width, 20), Qt::AlignHCenter | Qt::AlignTop, launch.status,
                 sora(14, QFont::Medium), QColor(245, 245, 247, qRound(0.62 * 255)));
    }
    if (!launch.hint.isEmpty()) {
        p.setOpacity(1);
        drawLegend(p, { { QStringLiteral("A"), launch.hint } }, width,
                   CANVAS_HEIGHT - LEGEND_BOTTOM - GLYPH_SIZE, frame.layout);
    }
    p.restore();
}

void drawPause(QPainter& p, const StreamPainter::Overlay& o, qreal width)
{
    if (o.pauseShow <= 0) {
        return;
    }
    const StreamPainter::Pause& pause = o.pause;
    const qreal back = o.pauseBack;
    const QRectF card((width - PAUSE_WIDTH) / 2, PAUSE_TOP, PAUSE_WIDTH, 32 + 64 + 20 + 76 + 14 + 18 + 28);
    p.save();
    p.setOpacity(qMin<qreal>(1, o.pauseShow * 560 / 260));
    const qreal scale = PAUSE_FROM + (1 - PAUSE_FROM) * curveSpring(o.pauseShow);
    p.translate(card.center());
    p.scale(scale, scale);
    p.translate(-card.center());
    p.setPen(QPen(QColor(255, 255, 255, qRound(0.1 * 255)), 1));
    p.setBrush(QColor(44, 44, 46, qRound(0.84 * 255)));
    p.drawRoundedRect(card.adjusted(0.5, 0.5, -0.5, -0.5), PAUSE_RADIUS, PAUSE_RADIUS);
    // La manette, et la pastille orange cochée quand elle revient.
    const QPointF pad(card.center().x(), card.y() + 32 + 2 + 30.5);
    if (pause.network) {
        drawIcon(p, QStringLiteral("game-wifi"), pad, QSizeF(68, 50), INK);
    }
    else {
        drawIcon(p, QStringLiteral("game-pad"), pad, QSizeF(84, 61), INK);
    }
    if (back > 0) {
        const QPointF badge(pad.x() + 42 + 6 - 15, card.y() + 32 + 64 + 6 - 15);
        const qreal s = 0.3 + 0.7 * curve(back, QPointF(0.3, 1.7), QPointF(0.4, 1));
        p.setOpacity(p.opacity() * qMin<qreal>(1, back * 560 / 150));
        p.setPen(QPen(QColor(44, 44, 46), 3));
        p.setBrush(ACCENT);
        p.drawEllipse(badge, 15 * s, 15 * s);
        drawCheck(p, QRectF(badge.x() - 8 * s, badge.y() - 8 * s, 16 * s, 16 * s), Qt::white, 1);
        p.setOpacity(qMin<qreal>(1, o.pauseShow * 560 / 260));
    }
    // Les textes, en fondu enchaîné (le nouveau monte de 10 px).
    const qreal top = card.y() + 32 + 64 + 20;
    const QFont title = sora(20, QFont::DemiBold, -0.4);
    const QFont body = sora(14, QFont::Medium);
    for (int i = 0; i < 2; i++) {
        const qreal shown = i == 0 ? 1 - back : back;
        if (shown <= 0) continue;
        const qreal base = p.opacity();
        p.setOpacity(base * shown);
        const qreal dy = (i == 0 ? -10 : 10) * (1 - shown);
        drawText(p, QRectF(card.x(), top + dy, card.width(), 26), Qt::AlignHCenter | Qt::AlignVCenter,
                 i == 0 ? pause.title : pause.backTitle, title, INK);
        p.setFont(body);
        p.setPen(QColor(245, 245, 247, qRound(0.65 * 255)));
        p.drawText(QRectF(card.x() + 20, top + 34 + dy, card.width() - 40, 44), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
                   i == 0 ? pause.body : pause.backBody);
        p.setOpacity(base);
    }
    // « Recherche de la manette… »
    if (back < 1) {
        const qreal base = p.opacity();
        p.setOpacity(base * (1 - back));
        const QFont font = sora(13, QFont::Medium);
        const qreal w = 16 + 10 + textWidth(p, pause.waiting, font);
        const qreal x = card.center().x() - w / 2, y = top + 76 + 14;
        drawSpinner(p, QPointF(x + 8, y + 9), 16, o.spin);
        drawText(p, QRectF(x + 26, y, w, 18), Qt::AlignLeft | Qt::AlignVCenter, pause.waiting, font,
                 QColor(245, 245, 247, qRound(0.55 * 255)));
        p.setOpacity(base);
    }
    p.restore();
}

void drawShot(QPainter& p, const StreamPainter::Overlay& o, qreal width)
{
    if (o.flash > 0) {
        p.fillRect(QRectF(0, 0, width, CANVAS_HEIGHT), QColor(255, 255, 255, qRound(0.6 * 255 * o.flash)));
    }
    const StreamPainter::Shot& shot = o.shot;
    if (!shot.image.isNull() && o.shotOut < 1) {
        // Plein écran → vignette (ressort étiré, 640 ms), puis elle part à gauche en s'effaçant.
        const qreal t = curve(o.shotFly, QPointF(0.3, 1.12), QPointF(0.4, 1));
        const qreal scale = 1 + (SHOT_SCALE - 1) * t;
        const QRectF end(SHOT_LEFT, CANVAS_HEIGHT - SHOT_BOTTOM - CANVAS_HEIGHT * SHOT_SCALE, width * SHOT_SCALE, CANVAS_HEIGHT * SHOT_SCALE);
        QRectF box(end.x() * t, end.y() * t, width * scale, CANVAS_HEIGHT * scale);
        box.translate(-(end.x() + end.width() + 40) * easeIn(o.shotOut), 0);
        p.save();
        p.setOpacity(1 - qMin<qreal>(1, qMax<qreal>(0, o.shotOut * 420 - 120) / 300));
        const qreal radius = SHOT_RADIUS * qMin<qreal>(1, o.shotFly * 640 / 420);
        QPainterPath clip;
        clip.addRoundedRect(box, radius, radius);
        p.setClipPath(clip);
        p.drawImage(box, shot.image);
        p.setClipping(false);
        const qreal border = SHOT_BORDER * qMin<qreal>(1, o.shotFly * 640 / 380);
        if (border > 0) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(INK, border));
            p.drawRoundedRect(box.adjusted(border / 2, border / 2, -border / 2, -border / 2), radius, radius);
        }
        p.restore();
    }
    if (o.shotLabel > 0 && !shot.title.isEmpty()) {
        const QFont title = sora(13, QFont::DemiBold), sub = sora(13, QFont::Medium);
        const qreal w = 12 + 16 + 10 + textWidth(p, shot.title, title) + 10 + textWidth(p, shot.sub, sub) + 16;
        const QRectF box(SHOT_LEFT + width * SHOT_SCALE + 12 - 12 * (1 - curveMain(o.shotLabel)),
                         CANVAS_HEIGHT - SHOT_BOTTOM - CANVAS_HEIGHT * SHOT_SCALE / 2 - 22, w, 44);
        p.save();
        p.setOpacity(qMin<qreal>(1, o.shotLabel * 500 / 300));
        p.setPen(QPen(QColor(255, 255, 255, qRound(0.12 * 255)), 1));
        p.setBrush(SHOT_LABEL_FILL);
        p.drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), 22, 22);
        const QPointF c(box.x() + 12 + 8, box.center().y());
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ACCENT, 1.8 * 16 / 20));
        p.drawEllipse(c, 8 * 16 / 20.0 * 1.0, 8 * 16 / 20.0);
        drawCheck(p, QRectF(c.x() - 8, c.y() - 8, 16, 16), ACCENT, 1);
        qreal x = c.x() + 8 + 10;
        drawText(p, QRectF(x, box.y(), 300, box.height()), Qt::AlignLeft | Qt::AlignVCenter, shot.title, title, INK);
        x += textWidth(p, shot.title, title) + 10;
        drawText(p, QRectF(x, box.y(), 300, box.height()), Qt::AlignLeft | Qt::AlignVCenter, shot.sub, sub,
                 QColor(245, 245, 247, qRound(0.6 * 255)));
        p.restore();
    }
}

}

namespace {

// Le haut-parleur du HUD (20 × 20) : corps, deux ondes selon le niveau, ou barré à 0.
void drawSpeaker(QPainter& p, QPointF topLeft, qreal level, const QColor& color)
{
    p.save();
    p.translate(topLeft);
    QPainterPath body;
    body.moveTo(3, 7.5); body.lineTo(6, 7.5); body.lineTo(10, 4.3); body.lineTo(10, 15.7);
    body.lineTo(6, 12.5); body.lineTo(3, 12.5); body.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawPath(body);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(color, 1.7, Qt::SolidLine, Qt::RoundCap));
    if (level <= 0) {
        p.drawLine(QPointF(13, 7), QPointF(18, 13));
        p.drawLine(QPointF(18, 7), QPointF(13, 13));
    }
    else {
        p.drawArc(QRectF(10.55 - 3.5, 10 - 3.5, 7, 7), int(45.6 * 16), int(-91.2 * 16));
        if (level >= 0.5) {
            p.drawArc(QRectF(10.6 - 7, 10 - 7, 14, 14), int(45.6 * 16), int(-91.2 * 16));
        }
    }
    p.restore();
}

void drawVolumeHud(QPainter& p, const StreamPainter::Overlay& o, qreal width)
{
    if (o.hudShow <= 0) {
        return;
    }
    const qreal expand = curve(o.hudExpand, QPointF(0.3, 1.3), QPointF(0.4, 1));
    // Butée : 140 ms pour s'étirer, puis le retour au ressort (520 ms).
    const qreal rise = 140.0 / 660;
    const qreal bump = o.hudBump >= 1 ? 0 : o.hudBump < rise ? ease(QEasingCurve::OutQuad, o.hudBump / rise)
                     : 1 - curve((o.hudBump - rise) / (1 - rise), QPointF(0.3, 1.5), QPointF(0.4, 1));
    const qreal height = HUD_THIN + (HUD_THICK - HUD_THIN) * expand - HUD_BUMP_HEIGHT * bump * o.hudExpand;
    const qreal left = o.hudPosition == 1 ? (width - HUD_WIDTH) / 2 : o.hudPosition == 2 ? width - HUD_SIDE - HUD_WIDTH : HUD_SIDE;
    const QRectF box(left, HUD_TOP - 40 * (1 - curveSpring(o.hudShow)), HUD_WIDTH, height);
    p.save();
    p.setOpacity(qMin<qreal>(1, o.hudShow * 3));
    const qreal origin = o.hudBumpRight ? box.left() : box.right();
    p.translate(origin, 0);
    p.scale(1 + HUD_BUMP_WIDTH * bump, 1);
    p.translate(-origin, 0);
    QPainterPath capsule;
    capsule.addRoundedRect(box, height / 2, height / 2);
    p.setPen(Qt::NoPen);
    p.setBrush(HUD_FILL);
    p.drawPath(capsule);
    p.setClipPath(capsule);
    p.fillRect(QRectF(box.x(), box.y(), box.width() * qBound<qreal>(0, o.hudLevel, 1), box.height()), INK);
    p.setClipping(false);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(255, 255, 255, qRound(0.12 * 255)), 1));
    p.drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), height / 2 - 0.5, height / 2 - 0.5);
    // L'icône, dans la capsule épaisse : sombre dès que le remplissage la recouvre.
    if (o.hudExpand > 0) {
        p.setOpacity(p.opacity() * qMin<qreal>(1, o.hudExpand * 420 / 180));
        const qreal s = 0.6 + 0.4 * expand;
        const QPointF c(box.x() + 14 + 10, box.center().y());
        p.translate(c);
        p.scale(s, s);
        drawSpeaker(p, QPointF(-10, -10), o.hudLevel, o.hudLevel >= 0.2 ? INK_DARK : INK);
    }
    p.restore();
}

}

namespace {
bool micBadgeShown(const StreamPainter::Overlay& o);
}

bool StreamPainter::overlayShown(const Overlay& o)
{
    return o.hudShow > 0 || (o.stats.mode != Stats::Hidden && o.stats.total >= 0 && o.statsOpacity > 0)
        || (!o.banner.title.isEmpty() && o.bannerIn > 0 && o.bannerOut < 1)
        || o.pauseShow > 0 || o.backdropShow > 0 || o.flash > 0
        || (!o.shot.image.isNull() && o.shotOut < 1) || o.shotLabel > 0
        || o.islandOpen > 0 || o.micReminder > 0 || micBadgeShown(o);
}

namespace {

// Largeur de l'île une fois ouverte.
qreal islandWidth(QPainter& p, const StreamPainter::MicIsland& island)
{
    if (island.wide) {
        return 400;
    }
    qreal content = qMax(textWidth(p, island.title, sora(15, QFont::DemiBold)), textWidth(p, island.sub, sora(12, QFont::Medium)));
    if (island.bars) {
        content += 22 + 5 * 3 + 4 * 3;
    }
    if (!island.chip.isEmpty()) {
        content += 22 + 104 - 22 + 10;
    }
    return 10 + 44 + 14 + content + 22;
}

void drawMicIsland(QPainter& p, const StreamPainter::Overlay& o, qreal width)
{
    const StreamPainter::MicIsland& island = o.micIsland;
    if (o.islandOpen <= 0 || island.title.isEmpty()) {
        return;
    }
    // Le filet de chaque côté ; largeur paire : le texte centré tombe sur un pixel entier.
    const qreal fullWidth = 2 * qCeil(islandWidth(p, island) / 2) + 2;
    const qreal t = o.islandOpen;
    // Mêmes durées qu'à la maquette : largeur 560, hauteur 460, opacité 220, échelle 460 (ms).
    const qreal w = 120 + (fullWidth - 120) * curve(t, QPointF(0.3, 1.2), QPointF(0.4, 1));
    const qreal h = 36 + (MIC_ISLAND_HEIGHT - 36) * curve(qMin<qreal>(1, t * 560 / 460), QPointF(0.3, 1.2), QPointF(0.4, 1));
    const qreal opacity = qMin<qreal>(1, t * 560 / 220);
    const qreal scale = (0.8 + 0.2 * curve(qMin<qreal>(1, t * 560 / 460), QPointF(0.3, 1.3), QPointF(0.4, 1)))
                        * (1 + MIC_ISLAND_BOUNCE * o.islandBounce);
    const QRectF box((width - w) / 2, BANNER_TOP, w, h);
    const QRectF outer((width - fullWidth) / 2, BANNER_TOP, fullWidth, MIC_ISLAND_HEIGHT);
    const QRectF full = outer.adjusted(1, 1, -1, -1);

    p.save();
    p.setOpacity(opacity);
    p.translate(box.center());
    p.scale(scale, scale);
    p.translate(-box.center());
    drawBoxShadow(p, box, qMin<qreal>(33, h / 2), MIC_ISLAND_SHADOW_DY, MIC_ISLAND_SHADOW_BLUR, MIC_ISLAND_SHADOW_ALPHA);
    QPainterPath shape;
    shape.addRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), qMin<qreal>(32.5, h / 2), qMin<qreal>(32.5, h / 2));
    p.setPen(QPen(QColor(255, 255, 255, qRound(0.12 * 255)), 1));
    p.setBrush(BANNER_FILL);
    p.drawPath(shape);
    p.setClipPath(shape);

    p.setOpacity(opacity * o.islandContent);
    const QPointF c(full.x() + 10 + 22, full.center().y());
    p.setPen(Qt::NoPen);
    p.setBrush(island.accent ? ACCENT : BANNER_DISC);
    p.drawEllipse(c, 22, 22);
    const qreal icon = 22 * (1 + 0.18 * o.islandPop);
    if (island.icon == StreamPainter::MicIsland::Headset) {
        drawHeadset(p, c, icon, INK, true);
    }
    else if (island.icon == StreamPainter::MicIsland::MicFailed) {
        const qreal base = p.opacity();
        p.setOpacity(base * 0.45);
        drawMic(p, c, icon, INK);
        p.setOpacity(base);
        const QPointF badge = c + QPointF(15, 15);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawEllipse(badge, 9, 9);
        drawText(p, QRectF(badge.x() - 9, badge.y() - 9, 18, 18), Qt::AlignCenter, QStringLiteral("!"), sora(12, QFont::Bold), Qt::black);
    }
    else {
        drawMic(p, c, icon, INK, island.icon == StreamPainter::MicIsland::MicMuted ? o.islandSlash : 0);
    }
    const qreal textX = full.x() + 10 + 44 + 14;
    const QRectF title = island.sub.isEmpty() ? QRectF(textX, full.y(), full.width(), full.height())
                                              : QRectF(textX, full.y() + 14, full.width(), 20);
    drawText(p, title, Qt::AlignLeft | Qt::AlignVCenter, island.title, sora(15, QFont::DemiBold), INK);
    drawText(p, QRectF(textX, full.y() + 35, full.width(), 16), Qt::AlignLeft | Qt::AlignVCenter, island.sub, sora(12, QFont::Medium), INK2);
    if (island.bars) {
        StreamPainter::Mic mic;
        mic.levelDb = o.levelDb;
        mic.barsPhase = o.barsPhase;
        drawLevelBars(p, QPointF(full.right() - 22, full.center().y() - 11), 5, 22, mic);
    }
    if (!island.chip.isEmpty()) {
        const qreal w = 8 + 26 + 8 + textWidth(p, island.chip, sora(13, QFont::DemiBold)) + 14;
        const QRectF chip(full.right() - 11 - w, full.center().y() - 20, w, 40);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, qRound(0.12 * 255)));
        p.drawRoundedRect(chip, 20, 20);
        p.setBrush(INK);
        const QPointF round(chip.x() + 8 + 13, chip.center().y());
        p.drawEllipse(round, 13, 13);
        drawMic(p, round, 14, Qt::black);
        drawText(p, QRectF(chip.x() + 8 + 26 + 8, chip.y(), w, chip.height()), Qt::AlignLeft | Qt::AlignVCenter, island.chip, sora(13, QFont::DemiBold), INK);
    }
    p.restore();
}

// La pastille du micro coupé : en haut à gauche, sous les statistiques si elles sont là.
void drawMicBadge(QPainter& p, const StreamPainter::Overlay& o)
{
    if (o.micBadge <= 0 || o.micBadgeOut >= 1) {
        return;
    }
    const bool stats = o.stats.mode != StreamPainter::Stats::Hidden && o.stats.total >= 0 && o.statsOpacity > 0;
    const qreal x = stats ? STATS_MARGIN : 20;
    const qreal y = stats ? STATS_MARGIN + statsSize(o.stats, p.device()).height() + 12 : 18;
    const QPointF c(x + 17, y + 17);
    const qreal scale = 0.5 + 0.5 * curve(o.micBadge, QPointF(0.3, 1.3), QPointF(0.4, 1));
    p.save();
    p.setOpacity(qMin<qreal>(1, o.micBadge * 420 / 240) * (1 - o.micBadgeOut));
    p.translate(c);
    p.scale(scale, scale);
    p.translate(-c);
    drawBoxShadow(p, QRectF(c.x() - 17, c.y() - 17, 34, 34), 17, MIC_BADGE_SHADOW_DY, MIC_BADGE_SHADOW_BLUR, MIC_BADGE_SHADOW_ALPHA);
    p.setPen(QPen(QColor(255, 255, 255, qRound(0.12 * 255)), 1));
    p.setBrush(QColor(40, 40, 42, qRound(0.62 * 255)));
    p.drawEllipse(c, 16.5, 16.5);
    drawMic(p, c, 17, Qt::white, 1, QColor("#2A2A2C"));
    p.restore();
}

// La pastille et son image réduite : combien d'espace elle demande depuis le coin.
bool micBadgeShown(const StreamPainter::Overlay& o)
{
    return o.micBadge > 0 && o.micBadgeOut < 1;
}

}

QImage StreamPainter::paintOverlay(const Overlay& o, QSize screen)
{
    if (!overlayShown(o) || screen.isEmpty()) {
        return QImage();
    }
    const qreal scale = screen.height() / CANVAS_HEIGHT;
    // Rien au milieu ni en bas : on ne peint que ce qu'il faut (en 4K, une image plein écran
    // pèse 33 Mo, à peindre et envoyer à chaque pas d'animation).
    const bool topOnly = o.pauseShow <= 0 && o.backdropShow <= 0 && o.flash <= 0
                      && (o.shot.image.isNull() || o.shotOut >= 1) && o.shotLabel <= 0;
    const bool statsOnly = topOnly && o.hudShow <= 0 && !(o.bannerIn > 0 && o.bannerOut < 1)
                        && o.islandOpen <= 0 && o.micReminder <= 0;
    QImage image = canvasImage(QSize(1, 1));
    if (statsOnly) {   // juste le coin des statistiques et de la pastille
        const bool stats = o.stats.mode != Stats::Hidden && o.stats.total >= 0 && o.statsOpacity > 0;
        QSizeF size = stats ? statsSize(o.stats, &image) : QSizeF(0, 0);
        qreal right = stats ? STATS_MARGIN + size.width() : 0, bottom = stats ? STATS_MARGIN + size.height() : 0;
        if (micBadgeShown(o)) {
            // (avec son ombre : recadrée trop court, elle s'arrêterait net)
            right = qMax(right, (stats ? STATS_MARGIN : 20) + 34.0 + MIC_BADGE_SHADOW_BLUR);
            bottom += (stats ? 12 + 34 : 18 + 34) + MIC_BADGE_SHADOW_DY + MIC_BADGE_SHADOW_BLUR;
        }
        image = canvasImage(QSize(qCeil((right + 2) * scale), qCeil((bottom + 2) * scale)));
    }
    else if (topOnly) {   // la bande du haut, sur toute la largeur (plus haute sous les statistiques)
        const bool stats = o.stats.mode != Stats::Hidden && o.stats.total >= 0 && o.statsOpacity > 0;
        const qreal bottom = qMax(TOP_STRIP, stats ? STATS_MARGIN + statsSize(o.stats, &image).height() + 2 : 0.0);
        image = canvasImage(QSize(screen.width(), qMin(screen.height(), qCeil(bottom * scale))));
    }
    else {
        image = canvasImage(screen);
    }
    image.fill(Qt::transparent);
    QPainter p(&image);
    if (o.backdropShow > 0 && o.backdrop.size() == screen) {   // l'image du jeu floutée, sous la carte
        p.setOpacity(o.backdropShow);
        p.drawImage(0, 0, o.backdrop);
        p.setOpacity(1);
    }
    beginCanvas(p, screen);
    s_pixelScale = scale;
    const qreal width = canvasWidth(screen);
    drawStats(p, o.stats, o.statsOpacity * (1 - o.pauseShow));
    drawShot(p, o, width);
    drawPause(p, o, width);
    drawMicBadge(p, o);
    drawBanner(p, o, width);
    drawVolumeHud(p, o, width);
    drawMicIsland(p, o, width);
    drawMicPill(p, o.micReminder, width, o.reminderText, false);
    return image;
}

QImage StreamPainter::paintMicPreview(const QVariantMap& state)
{
    // À la définition de l'écran qui l'affiche : mis à l'échelle, le rendu jugé serait flou.
    QSize screen(state.value(QStringLiteral("width")).toInt(), state.value(QStringLiteral("height")).toInt());
    if (screen.width() < MIC_PREVIEW_WIDTH / 4 || screen.height() < CANVAS_HEIGHT / 4) {
        screen = QSize(qRound(MIC_PREVIEW_WIDTH), qRound(CANVAS_HEIGHT));
    }
    QImage background = canvasImage(screen);
    {
        QPainter p(&background);
        QLinearGradient sky(0, 0, 0, screen.height());
        sky.setColorAt(0, MIC_PREVIEW_SKY_TOP);
        sky.setColorAt(0.46, MIC_PREVIEW_SKY_MIDDLE);
        sky.setColorAt(0.47, MIC_PREVIEW_GROUND);
        sky.setColorAt(1, MIC_PREVIEW_GROUND_BOTTOM);
        p.fillRect(background.rect(), sky); // fond fictif, pas une image capturée du PC
    }
    const int scene = qBound(0, state.value(QStringLiteral("scene")).toInt(), 14);
    const bool muted = state.value(QStringLiteral("muted")).toBool();
    const int level = qBound(0, state.value(QStringLiteral("level"), 2).toInt(), 4);
    const double levels[] = { -90, -34, -14, -6, -1.5 };
    const double db = levels[level];
    const auto text = [](const char* value) { return QCoreApplication::translate("StreamMenu", value); };
    if (scene < 2 || scene >= 12 || scene == 10) {
        Frame frame;
        frame.backdrop = blurred(background.scaled(screen / 8), screen);
        frame.layout = state.value(QStringLiteral("layout")).toString();
        frame.control.game = QStringLiteral("Minecraft");
        frame.control.status = text("En pause");
        frame.control.host = QStringLiteral("PC-Salon");
        frame.control.time = QStringLiteral("21:42");
        frame.control.battery = 82;
        frame.control.focus = 3;
        frame.control.tiles = {
            { "resume", text("Reprendre"), text("Retour au jeu") },
            { "brightness", text("Luminosité"), QStringLiteral("100 %"), 1 },
            { "volume", text("Volume"), QStringLiteral("30 %"), 0.3 },
            { "mic", text("Micro"), muted ? text("Coupé") : text("Activé · %1").arg(frame.control.host) },
            { "shot", text("Capture"), text("Sur la console") },
            { "stats", text("Statistiques"), text("Masquées") },
            { "home", text("Accueil"), {} }, { "quit", text("Quitter le jeu"), {} },
            { "sleep", text("Veille"), {} }, { "power", text("Alimentation"), text("Redémarrer · Éteindre") }
        };
        Mic& mic = frame.mic;
        mic.hold = scene == 13 ? MIC_PREVIEW_HOLD : 0;
        mic.toast = scene == 14 ? 1 : 0;
        if (scene == 14) {
            frame.control.tiles[3].sub = text("Activé · retour arrêté");
        }
        mic.muted = muted;
        mic.host = frame.control.host;
        mic.action = muted ? text("Activer le micro") : text("Couper le micro");
        mic.slash = mic.mutedMix = mic.chip = muted ? 1 : 0;
        mic.levelDb = muted ? -90 : db;
        mic.peakDb = db + 3.2;
        mic.levelState = level;
        mic.barsPhase = 700;
        if (scene == 1 || scene == 10) {
            mic.morph = mic.fill = mic.content = mic.rise = mic.behind = 1;
            mic.gain = qBound(0.0, state.value(QStringLiteral("gain"), 0.7).toDouble(), 1.0);
            mic.row = qBound(0, state.value(QStringLiteral("row"), 1).toInt(), int(MicRows) - 1);
            mic.rowFocus = QVector<qreal>(MicRows, 0);
            mic.rowFocus[mic.row] = 1;
            mic.switchMain = muted ? 0 : 1;
            mic.listening = !muted && state.value(QStringLiteral("listening")).toBool();
            mic.switchListen = mic.listening ? 1 : 0;
            mic.switchBadge = state.value(QStringLiteral("badge"), true).toBool() ? 1 : 0;
            mic.headset = scene != 10 && state.value(QStringLiteral("headset"), true).toBool();
            mic.behindImage = paintMicBehind(frame, screen);
        }
        QImage image = canvasImage(screen);
        paintFrame(frame, image);
        return image;
    }
    Overlay o;
    o.levelDb = db;
    o.barsPhase = 700;
    o.islandOpen = o.islandContent = o.islandSlash = 1;
    switch (scene) {
    case 2: o.micIsland = { MicIsland::MicMuted, false, false, true, text("Micro coupé"), text("%1 ne vous entend plus").arg("PC-Salon"), {} }; break;
    case 3: o.micIsland = { MicIsland::Mic, true, true, true, text("Micro activé"), text("%1 vous entend").arg("PC-Salon"), {} }; break;
    case 4: o.micIsland = { MicIsland::MicMuted, false, false, false, text("Vous parlez ? Votre micro est coupé."), text("%1 ne vous entend pas.").arg("PC-Salon"), text("Activer") }; break;
    case 5: o.micIsland = { MicIsland::Headset, false, false, false, text("Micro du casque"), text("Casque branché · le son et le micro passent par le casque"), {} }; break;
    case 6: o.micIsland = { MicIsland::MicFailed, false, false, false, text("%1 ne reçoit pas le micro").arg("PC-Salon"), text("Le jeu continue sans micro. Réessayez depuis le menu en jeu."), {} }; break;
    case 7: o.micIsland = { MicIsland::Mic, true, true, false, text("Micro rétabli"), text("%1 vous entend à nouveau").arg("PC-Salon"), {} }; break;
    case 8: o.islandOpen = 0; o.micBadge = 1; break;
    case 9: o.islandOpen = 0; o.micReminder = 1; o.reminderText = text("Micro toujours coupé"); break;
    case 11: o.micIsland = { MicIsland::Headset, false, false, false, text("Micro de la console"), text("Casque débranché · le micro intégré reprend"), {} }; break;
    }
    QPainter p(&background);
    p.drawImage(0, 0, paintOverlay(o, screen));
    return background;
}
