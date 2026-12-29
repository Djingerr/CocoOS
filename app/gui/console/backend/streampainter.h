#pragma once

// StreamPainter — le dessin du menu en jeu et des statistiques du flux (StreamMenu),
// en QPainter pur : pendant un flux, l'image est affichée par Moonlight (SDL) et
// notre QML n'y a pas accès. Mêmes jetons que Theme.qml (canevas de 800 de haut mis
// à l'échelle de l'écran) ; le menu est le centre de contrôle CocoOS (JeuControle,
// MotionMenuJeu) ; les animations sont des valeurs de Frame, que StreamMenu fait avancer. Sans SDL ni Moonlight : le
// harnais le dessine seul (docs/ui/ambiant/harness/streammenu-shot.cpp).

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QSize>
#include <QStringList>
#include <QVector>
#include <QVariantMap>

namespace StreamPainter {

// Statistiques du flux, en haut à gauche : détaillées (panneau de débogage façon F3 : chiffres
// clés, un graphique de plusieurs courbes, puis le détail en police à chasse fixe) ou compactes
// (une pastille).
struct Stats {
    enum Mode { Hidden, Detailed, Compact };
    // Une courbe du graphique (toutes en ms, sur la même échelle) ; v : une valeur par seconde.
    struct Curve {
        QString name;           // « RTT »
        QString value;          // la dernière valeur, dans la légende
        QColor color;
        QVector<qreal> v;
    };
    // Un chiffre clé, en gros ; level : 0 bon, 1 à surveiller, 2 mauvais.
    struct Key {
        QString label, value;
        int level = 0;
    };
    Mode mode = Detailed;
    QString host;           // « PC-Salon »
    int total = -1;         // latence totale (ms) ; < 0 : pas encore mesurée
    QString title;          // « CocoOS debug · PC-Salon · 720p HEVC »
    QVector<Key> keys;
    QVector<Curve> curves;
    QVector<qreal> drops;   // images perdues pendant chaque seconde (barres rouges)
    QVector<qreal> stalls;  // 1 : seconde allongée, le flux s'est figé (bande orange)
    QVector<qreal> fps;     // images décodées par seconde (pointillé blanc, échelle propre)
    QString graphNote;      // sous le graphique : « 60 s · échelle 0-40 ms · barres rouges : images perdues »
    QStringList labels;     // lignes du détail ; "" : un filet
    QStringList values;
    QStringList compact;    // la pastille : latence, i/s, débit, batterie
};

// Par-dessus le jeu, hors du menu (StatsOverlay, MotionAlertes, MotionReseau, MotionCapture).
// Une bannière en haut, au centre : une icône dans un disque, un titre, une ligne. `alert` :
// la grande (batterie) ; sinon celle des états (réseau, manette).
struct Banner {
    enum Icon { Battery, Network, Pad, Check };
    Icon icon = Network;
    bool accent = false;    // disque de l'icône en orange
    bool alert = false;
    QString title;
    QString sub;
};

// Manette déconnectée (MotionAlertes) : carte centrale sur l'image du jeu floutée, qui devient
// « Manette reconnectée » (`back` de 0 à 1) ; la ligne d'attente s'efface alors.
struct Pause {
    QString title, body;            // déconnectée
    QString backTitle, backBody;    // reconnectée
    QString waiting;                // « Recherche de la manette… »
    bool network = false;           // gel du flux : l'icône du réseau, pas la manette
};

// Capture d'écran (MotionCapture) : un flash, l'image qui se réduit en vignette en bas à
// gauche, l'étiquette à côté ; puis la vignette part à gauche.
struct Shot {
    QImage image;                   // la capture (réduite)
    QString title, sub;             // « Capture enregistrée », « sur la console »
};

// Le micro par-dessus le jeu : l'île (Micro B, alertes Micro E) et ses témoins (Micro F).
struct MicIsland {
    enum Icon { Mic, MicMuted, Headset, MicFailed };
    Icon icon = Mic;
    bool accent = false;    // rond orange
    bool bars = false;      // à droite, le vrai niveau
    bool wide = false;      // Micro B : 400 de large ; sinon ajustée à son contenu
    QString title, sub;
    QString chip;           // à droite, le bouton du micro : « Activer »
};

struct Overlay {
    MicIsland micIsland;
    qreal islandOpen = 0;           // linéaire : 0 fermée, 1 ouverte
    qreal islandContent = 0;        // son contenu
    qreal islandSlash = 0;          // barre oblique, déjà courbée
    qreal islandPop = 0;            // rebond de l'icône, de 0 à 1 et retour
    qreal islandBounce = 0;         // rebond de l'île dont le contenu est remplacé, idem
    qreal micBadge = 0;             // pastille : 0 absente, 1 posée, linéaire à l'entrée
    qreal micBadgeOut = 0;          // 0 → 1 : elle s'efface
    qreal micReminder = 0;          // « Micro toujours coupé »
    double levelDb = -90;
    qreal barsPhase = 0;            // ms
    QString reminderText;
    Stats stats;
    qreal statsOpacity = 0;
    Banner banner;
    qreal bannerIn = 0;             // 0 → 1 : elle arrive (640 ms) ; puis…
    qreal bannerOut = 0;            // 0 → 1 : elle repart (360 ms)
    Pause pause;
    qreal pauseShow = 0;            // la carte : 0 absente, 1 posée
    qreal pauseBack = 0;            // 0 déconnectée, 1 reconnectée
    QImage backdrop;                // l'image floutée sous la carte
    qreal backdropShow = 0;
    qreal spin = 0;                 // tour de la roue d'attente (0 à 1)
    Shot shot;
    qreal flash = 0;                // voile blanc (0 à 1)
    qreal shotFly = 0;              // 0 plein écran → 1 vignette en place
    qreal shotLabel = 0;            // l'étiquette : 0 absente, 1 posée
    qreal shotOut = 0;              // 0 → 1 : la vignette part à gauche
    // Volume (MotionHud) : capsule de 220 px en haut, fine puis épaisse pendant les appuis,
    // remplie de gauche à droite ; en butée, elle s'étire du côté poussé.
    qreal hudLevel = 0;             // 0 à 1
    qreal hudShow = 0;              // 0 absente (40 px plus haut), 1 posée
    qreal hudExpand = 0;            // 0 fine (10 px), 1 épaisse (48 px)
    qreal hudBump = 1;              // butée : 0 → 1 sur 660 ms (s'étire, puis revient)
    bool hudBumpRight = true;       // étirée vers la droite (en montant) ou la gauche
    int hudPosition = 0;            // 0 à gauche, 1 au centre, 2 à droite
};

// Le rideau du lancement : l'écran de lancement de l'accueil (LaunchScreen), peint par-dessus le
// noir jusqu'à ce que le jeu soit à l'écran du PC.
struct Launch {
    QImage image;           // l'image du jeu à la taille de l'écran, déjà assombrie (launchImage)
    QString title, status;  // le nom du jeu ; « Lancement de … »
    QString hint;           // « A : voir l'écran du PC », même sur le noir seul (show = 0)
    qreal show = 0;         // 0 absent, 1 posé (s'efface avec le rideau)
    qreal spin = 0;         // tour de l'anneau (0 à 1)
};

// Une tuile du centre de contrôle (JeuControle). Clés, dans l'ordre de la grille : resume,
// brightness, volume, shot, stats, home, quit, sleep, power.
struct Tile {
    QString key;
    QString label;
    QString sub;            // sous le libellé (« Retour au jeu », « Masquées ») ; valeur d'un curseur
    qreal value = -1;       // luminosité, volume : la hauteur du remplissage (0 à 1) ; < 0 : une action
    bool enabled = true;    // indisponible : estompée, sautée par la manette
    bool muted = false;     // volume : son coupé (grisée, haut-parleur barré)
};

// Le centre de contrôle : en-tête (le jeu, le PC, l'heure, la batterie), tuiles, légende.
struct Control {
    QString game;
    QString status;         // « En pause · 1 h 24 min »
    QImage cover;           // jaquette du jeu (vignette de l'en-tête) ; nulle : masquée
    QString host;           // « PC-Salon » ; vide : masqué
    QString latency;        // « 4 ms »
    QString time;           // « 21:42 »
    int battery = -1;       // % de la batterie de la console ; < 0 : masquée
    QVector<Tile> tiles;
    int focus = 0;
    QString activateLabel;  // légende de A (« Activer », « Maintenir »)
};

// Le menu d'alimentation (MenuAlimentation), carte centrée par-dessus le centre de contrôle.
struct Power {
    QString header;         // « BATTERIE 82 % · ENVIRON 3 H 10 » ; vide : masqué
    QStringList keys;       // suspend, reboot, poweroff
    QStringList labels;
    int focus = 0;
    QString note;           // « Le stream en cours sera fermé proprement avant l'arrêt. »
};

// Le micro dans le centre de contrôle (Micro D, H) et son panneau (Micro G).
struct Mic {
    bool muted = false;
    QString host;           // « PC-Salon »
    QString sub;            // sous la tuile
    QString action;         // légende de A sur la tuile (« Couper le micro »)
    qreal slash = 0;        // barre oblique tracée, de 0 à 1
    qreal mutedMix = 0;     // le rond : 0 accent, 1 coupé
    qreal press = 0;        // tuile écrasée
    qreal hold = 0;         // appui maintenu : voile et anneau, linéaires
    qreal chip = 0;         // puce « Micro coupé » de l'en-tête
    qreal barsPhase = 0;    // ms : les barres ondulent au rythme de la voix
    double levelDb = -90;
    double peakDb = -90;
    int levelState = 0;     // MicLevel::State
    bool tileBars = true;   // faux : la tuile sans ses barres (paintMicTileBars les pose ensuite)
    // Le panneau. morph : linéaire, la tuile devient panneau ; fill : du blanc au verre ;
    // content, rise : son contenu ; behind : le centre de contrôle recule.
    qreal morph = 0, fill = 0, content = 0, rise = 0, behind = 0;
    QImage behindImage;     // le centre de contrôle flouté (paintMicBehind)
    double gain = 0.7;
    int row = 1;            // MicRow
    QVector<qreal> rowFocus;
    qreal switchMain = 1, switchListen = 0, switchBadge = 1;
    bool headset = false;
    bool listening = false;
    bool footer = false;    // à l'accueil seulement : « Tous les réglages du micro »
    qreal toast = 0;        // pilule « M'écouter s'est arrêté », 0 absente, 1 posée
};
enum MicRow { MicRowHeader, MicRowVolume, MicRowListen, MicRowBadge, MicRows };

// Le mixeur de volume (docs/design/mixer/SPEC.md) : la console et chaque application du PC.
struct MixerFader {
    QString name;           // « Discord », « Console »
    QString line;           // sous le nom : « Jeu en cours », « Silencieux », « Windows », la sortie
    QString icon;           // game, chat, music, web, sys, speaker
    qreal value = 0;        // 0 à 1 (glisse)
    bool muted = false;
    bool active = false;    // les trois barres « l'appli joue du son »
    qreal focus = 0;        // anneau, échelle, ombre
    qreal pop = 1;          // arrivée (ressort, peut dépasser 1) ; 0 : absente
};
struct Mixer {
    bool shown = false;     // le mixeur ou sa plongée est à l'écran
    // La plongée dans la tuile Volume : le centre de contrôle grossit, se floute et s'efface ; le
    // mixeur arrive. Les deux autour du centre de la tuile.
    qreal ccScale = 1, ccBlur = 0, ccOpacity = 1;
    qreal scale = 1, blur = 0, opacity = 0;
    QImage ccSharp, ccBlurred;  // le centre de contrôle sans fond, net et flouté (paintMixerBake)…
    QImage sharp, blurred;      // …le mixeur net et flouté, tant qu'il se précise…
    QRect ccArea, area;         // …et où ils se posent, en pixels de l'écran
    QString title, subtitle, chip, message, aLabel;
    bool headset = false;
    QVector<MixerFader> apps;
    MixerFader console;
    qreal offset = 0;       // plus de 5 applis : la première visible (glisse)
    qreal barsPhase = 0;    // ms
};

// Une image du menu, animations comprises (de 0 à 1 sauf mention).
struct Frame {
    Mic mic;
    Control control;
    QVector<qreal> tileFocus;       // par tuile : anneau, échelle, contour (vide : control.focus)
    qreal openMs = 1e9;             // depuis l'ouverture : en-tête et tuiles entrent en cascade
    qreal closing = 0;              // fermeture : tuiles et en-tête s'effacent en rétrécissant
    int swapTile = -1;              // sous-titre qui vient de changer sur cette tuile : l'ancien
    QString swapFrom;               // sort, le nouveau entre, comme dans SwapBox
    qreal swapProgress = 1;
    Power power;
    qreal powerMix = 0;             // 0 : le centre de contrôle ; 1 : la carte d'alimentation
    QVector<qreal> powerFocus;      // par choix : la pastille claire, agrandie
    qreal veil = 1;                 // fond : 0 transparent, 1 entièrement posé
    qreal blurMix = 1;              // fond : 0 voile seul, 1 image floutée seule
    QImage backdrop;                // l'image floutée (blurred), à la taille de l'écran
    Stats stats;
    qreal statsOpacity = 1;
    QString layout;                 // glyphes : "xbox", "playstation" ou "nintendo"
    qreal curtain = 0;              // fondu au noir par-dessus tout (avant de quitter le flux)
    Launch launch;                  // par-dessus le rideau, au début du flux
    // Appui maintenu sur la tuile en focus (Quitter le jeu, comme HoldFill.qml) : le remplissage
    // orange, de gauche à droite (déjà courbé), puis, plein, le libellé cède la place à une
    // coche et à `doneLabel` (holdDone de 0 à 1).
    qreal hold = 0;
    qreal holdDone = 0;
    QString doneLabel;
    // Tuile Volume : A enfoncé (0 → 1 en 110 ms), puis maintenu vers le mixeur (0 → 1 en 500 ms) ;
    // le centre de contrôle grossit alors à mixer.ccScale.
    qreal volumePress = 0;
    qreal volumeHold = 0;
    QString volumeAction;   // légende de A sur la tuile Volume
    Mixer mixer;
};

// Le menu plein écran (le fond, les statistiques, le centre de contrôle), dessiné dans
// `image` (ARGB32 prémultiplié, à la taille de l'écran ; elle peut envelopper la
// mémoire d'une surface SDL). Renvoie vrai si l'image est entièrement opaque : elle
// n'a alors pas besoin d'être « dé-prémultipliée ».
bool paintFrame(const Frame& frame, QImage& image);
// Les barres de niveau de la tuile du micro, par-dessus une image de `frame` peinte sans elles
// (mic.tileBars) : menu immobile, elles seules bougent.
void paintMicTileBars(const Frame& frame, QImage& image);
// Aperçu interactif à l'accueil : états fictifs, même peintre que le jeu, aucune session/audio.
QImage paintMicPreview(const QVariantMap& state);

// La tuile de `control` sous `pos` (en pixels de l'écran) ; -1 hors des tuiles.
int tileAt(const Control& control, QSize screen, QPointF pos);
// Sur un curseur (`tile`) : la hauteur visée, de 0 (en bas) à 1 ; où que soit `pos`.
qreal sliderAt(int tile, QSize screen, QPointF pos);
// Le choix de la carte d'alimentation sous `pos` : -1 dans la carte, -2 hors de la carte.
int powerAt(const Power& power, QSize screen, QPointF pos);

// Le panneau du micro : la ligne sous `pos`, -1 dans le panneau, -2 à côté ; sur le curseur, la
// valeur visée (0 à 1) dans `gain`.
int micRowAt(QSize screen, QPointF pos, bool footer, qreal* gain = nullptr);
// Le centre de contrôle sans la tuile du micro, flouté une fois pour toutes : il passe derrière
// le panneau, qu'on redessine à 30 Hz.
QImage paintMicBehind(const Frame& frame, QSize screen);

// Le mixeur : le fader sous `pos` (0…n-1 les applis, n la console), -2 ailleurs ; la valeur visée
// (0 à 1) dans `value`. Avec `fader` (un fader tiré) : la valeur pour lui, où que soit `pos`.
int mixerAt(const Mixer& mixer, QSize screen, QPointF pos, qreal* value = nullptr, int fader = -1);
// Pour la plongée : le centre de contrôle seul (sans fond) net et flouté, et le mixeur flouté.
void paintMixerBake(Frame& frame, QSize screen);

// Les icônes (SVG, icons/) : dans les ressources de l'application ; le harnais les prend
// dans le dépôt.
void setIconRoot(const QString& root);
// L'accent du jeu lancé (Theme.accent au lancement) ; invalide : celui de la marque.
void setAccent(const QColor& accent);

// Hors du menu : statistiques, bannière, carte de la manette, capture. Une image de la
// taille de l'écran dès qu'il y a autre chose que les statistiques ; sinon le coin haut gauche ;
// nulle s'il n'y a rien à montrer.
QImage paintOverlay(const Overlay& overlay, QSize screen);
// Faut-il redessiner pour cet état (quelque chose est visible) ?
bool overlayShown(const Overlay& overlay);

// Le fond du menu : une image du jeu, déjà réduite (au huitième), floutée, assombrie
// et mise à la taille de l'écran.
QImage blurred(QImage small, QSize screen);
// L'image de l'écran de lancement (LaunchFrame) : `source` couvrant l'écran, à peine agrandie
// (Theme.launchDriftFrom), sous un voile noir (Theme.launchDim). Nulle si `source` l'est.
QImage launchImage(const QImage& source, QSize screen);
// L'image (réduite) montre quelque chose : ni noire ni unie, à 1 % près (le curseur de Windows y est
// toujours).
bool showsSomething(const QImage& small);

// Couleur du point de qualité : mêmes seuils que la pastille de l'accueil
// (Format.networkQuality) ; gris si la latence n'est pas encore connue.
QColor networkColor(int latencyMs, int jitterMs);

}
