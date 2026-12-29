#include "streammenu.h"
#include "streampainter.h"
#include "miccontroller.h"
#include "audiomixerclient.h"
#include "haptics.h"

#include "streaming/session.h"
#include "streaming/video/decoder.h"

#include <QCoreApplication>
#include <QEasingCurve>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLineF>
#include <QLocale>
#include <QMutex>
#include <QMutexLocker>
#include <QDateTime>
#include <QTime>
#include <QUrl>
#include <QVariantMap>
#include <QDir>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include "streamlog.h"
#include <QThreadPool>
#include <QtMath>

#include <algorithm>
#include <atomic>
#include <climits>
#include <cmath>
#ifdef Q_OS_LINUX
#include <dlfcn.h>
#endif

extern "C" {
#include <libavutil/frame.h>
#include <libavutil/hwcontext.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}

namespace {

// Stick gauche : une marche quand il passe la poussée, la suivante une fois revenu
// sous le repos.
const int STICK_PUSH = 20000;
const int STICK_REST = 10000;

const char* STATS_SETTING = "ConsoleUi/streamStats";
const char* HAPTICS_SETTING = "ConsoleUi/haptics";
const double HAPTICS_DEFAULT = 0.6;   // « Légères »
const char* MOTION_SETTING = "ConsoleUi/reduceMotion";
// Départ sans action pour l'accueil : le flux s'est fermé autrement que par le menu.
const char* ENDED = "ended";
const char* SOUNDS_SETTING = "ConsoleUi/sounds";

// Durées du centre de contrôle (MotionMenuJeu), en ms.
const int ENTRY_TOTAL = 9 * 35 + 560;   // la dernière tuile a fini d'entrer (streampainter)
const int CLOSE_MOVE = 260;         // fermeture : tuiles et en-tête s'effacent en rétrécissant
const int SHEET_DIM_FADE = 320;     // fond, linéaire
const int TILE_FOCUS_FADE = 300;    // anneau et contour de la tuile en focus
const int SHEET_VALUE_SWAP = 260;   // « Affichées » / « Masquées »
const int POWER_IN = 420;           // carte d'alimentation : arrive (ressort), part plus vite
const int POWER_OUT = 200;
const int BLUR_FADE = 200;          // l'image floutée remplace le voile
const int STATS_FADE = 220;         // Theme.toastFade
const int CURTAIN_FADE = 250;       // fondu au noir avant de quitter le flux
const int STREAM_FADE_IN = 400;     // au début du flux, le noir s'efface sur ses premières images
// Par-dessus le jeu (MotionAlertes, MotionReseau, MotionCapture) : la bannière arrive au ressort
// (640 ms), reste, repart (360) ; la carte de la manette (560, après 150), « reconnectée » puis
// s'efface ; la capture : flash, vignette au ressort (640, après 150), étiquette, départ.
const int BANNER_IN = 640;
const int BANNER_OUT = 360;
const Uint32 BANNER_HOLD = 3600;
const int PAUSE_IN = 560;
const int PAUSE_OUT = 260;
const Uint32 PAUSE_RESUME = 1300;   // « Manette reconnectée », le temps de le lire
const Sint32 FREEZE_MS = 2000;      // sans image : le flux est gelé (un écran fixe en envoie encore)
const int SHOT_FLASH = 380;
const int SHOT_FLY = 640;
const int SHOT_OUT = 420;
const Uint32 SHOT_HOLD = 2700;
const int BATTERY_CRITICAL = 5;     // %, sur batterie : la bannière « Batterie très faible »…
const Uint32 BATTERY_SLEEP_MS = 120000;   // …puis la veille, toujours pas branchée
// Volume (MotionHud) : la capsule paraît (160 ms), s'épaissit (420, après 120) ; sans appui
// pendant HUD_HOLD, elle s'amincit (300), puis part (260, après 120).
const int HUD_SHOW = 160;
const int HUD_HIDE = 260;
const int HUD_EXPAND = 420;
const int HUD_COLLAPSE = 300;
const int HUD_BUMP = 660;
const Uint32 HUD_HOLD = 1400;
const Uint32 HUD_LINGER = 600;      // fine, encore un instant
const char* HUD_SETTING = "ConsoleUi/volumeHud";
const int VALUE_STEP = 5;           // volume, luminosité : ← / → de 5 % (la souris aussi, par crans de 5)
const int SLIDER_MOVE = 160;        // la poignée rejoint la nouvelle valeur, OutCubic
const int BRIGHTNESS_MIN = 5;       // SystemStatus.setBrightness : jamais tout à fait noir
const int POOR_SECONDS = 10;        // réseau « mauvais » (Format.networkQuality) aussi longtemps : un avis
const int POOR_RTT = 50;            // au-delà : mauvais (ms), comme la pastille de l'accueil
const int POOR_VARIANCE = 15;
const int STATS_HISTORY = 60;       // le graphique des statistiques détaillées : les 60 dernières secondes
const double STALL_SECONDS = 1.5;   // une fenêtre de mesure aussi longue : le flux s'est figé
// Appui maintenu des confirmations (Theme.hold*, HoldFill.qml) : plein en HOLD_DURATION,
// affiché progression^HOLD_CURVE, vidé en HOLD_DRAIN si on lâche ; plein, la coche arrive en
// HOLD_SWAP, puis l'action part après HOLD_FINISH.
const int HOLD_DURATION = 900;
const int HOLD_DRAIN = 280;
const qreal HOLD_CURVE = 1.4;
const int HOLD_SWAP = 300;
const int HOLD_FINISH = 613;        // Theme.springBouncy.duration (le rebond de HoldFill)
const int BANNER_LIVE_MS = 200;     // l'île « Réseau instable » relit le ping et la gigue 5 fois par seconde au plus
const int FRAME_MS = 16;            // une image toutes les 16 ms pendant une animation…
const int FRAME_LITE_MS = 33;       // …ou 33 avec les graphismes allégés : le processeur dessine tout
// Micro (docs/design/micro/tokens.json) : appui maintenu, tuile → panneau, redessin du niveau.
const int MIC_LEVEL_MS = 33;        // 30 Hz, tant qu'un niveau est à l'écran
const int MIC_HOLD = 500;
const int MIC_PRESS = 160;
const int MIC_SLASH = 280;
const int MIC_ROUND = 260;
const int MIC_CHIP = 420;
const int MIC_MORPH = 540;
const int MIC_FILL = 300;
const int MIC_CONTENT_DELAY = 260;
const int MIC_CONTENT = 260;
const int MIC_RISE = 420;
const int MIC_BEHIND = 520;
const int MIC_CLOSE_CONTENT = 160;
const int MIC_SWITCH = 300;
const int MIC_GAIN_SLIDE = 180;
const int MIC_ROW_FADE = 200;
const Uint32 MIC_TOAST_DELAY = 300;
const Uint32 MIC_TOAST_HOLD = 1700;
const Uint32 MIC_TOAST_FADE = 220;
const int MIC_WATCH_MS = 100;       // le micro surveillé pendant le jeu (Qt est suspendu)
const int MIC_ISLAND_MOVE = 560;
const int MIC_ISLAND_CONTENT_DELAY = 160;
const int MIC_ISLAND_CONTENT = 240;
const int MIC_ISLAND_CONTENT_OUT = 120;
const int MIC_ISLAND_SLASH_DELAY = 260;
const int MIC_ISLAND_SLASH = 300;
const int MIC_ISLAND_POP = 140;
const int MIC_ISLAND_BOUNCE = 360;      // Theme.islandBounceDuration
const int MIC_BADGE_IN = 420;
const int MIC_BADGE_OUT = 240;
const int MIC_BADGE_DELAY = 150;
const Uint32 MIC_ISLAND_HOLD = 2100;   // île B ; les alertes : Theme.islandHold
const Uint32 MIC_ALERT_HOLD = 2800;
const Uint32 MIC_REMINDER_HOLD = 2000;

// Croix ou stick tenus : une marche, puis la répétition de l'accueil (PadRepeat,
// Theme.repeat*) : un délai, puis un intervalle qui se resserre jusqu'à un plancher.
const int REPEAT_DELAY = 360;
const int REPEAT_INTERVAL = 120;
const int REPEAT_STEP = 10;
const int REPEAT_MIN = 55;

// Avant de fermer le flux, la fenêtre de l'accueil revient (finishLeave) : on attend
// qu'elle ait affiché une image, au plus ce délai, puis que le logo du rideau y soit
// apparu (Theme.curtainReveal) et que l'écran l'ait montrée.
const int SHOW_TIMEOUT_MS = 500;
const int SHOW_REVEAL_MS = 320;
const int SHOW_SETTLE_MS = 50;
// Moonlight ne compose l'overlay qu'en affichant une image du flux ; sur un écran
// immobile, le PC n'en envoie presque plus. Sans image reçue depuis ce délai (un peu
// plus qu'une image à 60 i/s), le décodeur réaffiche la dernière sous le menu.
const Uint32 REPEAT_AFTER_MS = 20;

// Sons du pack CocoOS (sounds/*.wav, 48 kHz stéréo 16 bits), joués par SDL :
// QtMultimedia ne tourne pas pendant un flux. Seuls ceux qui ont leur place par-dessus
// le jeu (SPEC §2 : menu en jeu, curseurs, volume). Nom logique → fichier du pack : la
// même table que SoundBank.files (QML).
const int SOUND_RATE = 48000;
const int SOUND_CHANNELS = 2;
const double SOUND_VOLUME = 0.8;  // Theme.soundVolume
const char* const SOUND_FILES[][2] = {
    { "ingame_menu_open", "cc_ouverture" }, { "ingame_menu_close", "jeu_retour_au_jeu" },
    { "focus_tick", "nav_deplacement" }, { "nav_edge", "nav_butee" }, { "select", "nav_validation" },
    { "hold_fill", "reg_maintien_charge" }, { "hold_done", "reg_maintien_valide" },
    { "volume_tick", "reg_volume_cran" }, { "volume_limit", "nav_butee" }, { "brightness_tick", "reg_curseur_cran" },
    { "slider_limit", "nav_butee" }, { "battery_critical", "sys_batterie_faible" },
    { "controller_disconnected", "manette_deconnectee" }, { "controller_connected", "manette_connectee" },
    { "launch_ready", "jeu_connexion_etablie" }, { "capture", "sys_capture" }, { "network_unstable", "jeu_connexion_perdue" },
    { "stream_restored", "jeu_reconnexion" }, { "deny", "nav_erreur" },
    { "sheet_open", "cc_ouverture" }, { "sheet_close", "cc_fermeture" },
    { "mixer_open", "cc_mixeur_ouverture" }, { "mixer_close", "cc_mixeur_fermeture" },
    { "toggle_on", "reg_toggle_on" }, { "toggle_off", "reg_toggle_off" }, { "slider_tick", "reg_curseur_cran" },
    { "notification", "sys_notification" }, { "mic_on", "micro_actif" }, { "mic_off", "micro_coupe" } };

// Une valeur qui va de `from` à `to` en `duration` ms à partir de `start`.
struct Anim {
    double from = 0;
    double to = 0;
    Uint32 start = 0;
    int duration = 0;
    QEasingCurve easing;

    double at(Uint32 now) const
    {
        if (duration > 0 && (Sint32)(now - start) < 0) {
            return from;   // (pas encore partie : `delay`)
        }
        if (!running(now)) {
            return to;
        }
        return from + (to - from) * easing.valueForProgress(double(now - start) / duration);
    }
    bool running(Uint32 now) const
    {
        return duration > 0 && (Sint32)(now - start) < duration;
    }
    void go(double target, int ms, Uint32 now, const QEasingCurve& curve = QEasingCurve(), int delay = 0)
    {
        from = at(now);
        to = target;
        start = now + delay;
        duration = ms;
        easing = curve;
    }
    void set(double value)
    {
        from = to = value;
        duration = 0;
    }
};

// Ressort (docs/design/mixer/SPEC.md §4) : réponse et amortissement en millièmes, sur DURATION ms.
template<int RESPONSE, int DAMPING, int DURATION>
qreal springValue(qreal progress)
{
    const qreal t = progress * DURATION / 1000.0;
    const qreal w = 2 * M_PI * 1000.0 / RESPONSE;
    const qreal z = DAMPING / 1000.0;
    if (z >= 1) {
        return 1 - std::exp(-w * t) * (1 + w * t);
    }
    const qreal wd = w * std::sqrt(1 - z * z);
    return 1 - std::exp(-z * w * t) * (std::cos(wd * t) + z * w / wd * std::sin(wd * t));
}

template<int RESPONSE, int DAMPING, int DURATION>
QEasingCurve spring()
{
    QEasingCurve curve;
    curve.setCustomType(springValue<RESPONSE, DAMPING, DURATION>);
    return curve;
}

// Mixeur de volume (SPEC §1, §4) : durées et ressorts.
const int VOLUME_HOLD = 500;            // comme le Micro
const int VOLUME_PRESS = 110;
const int VOLUME_HOLD_DRAIN = 160;
const qreal MIXER_HOLD_SCALE = 0.035;   // le centre de contrôle grossit pendant le maintien
const qreal MIXER_DIVE_SCALE = 2.4;
const qreal MIXER_FROM_SCALE = 0.82;
const int MIXER_MORPH = 679, MIXER_DISMISS = 575, MIXER_POP = 606, MIXER_FOCUS = 431, MIXER_VALUE = 414;
const int MIXER_REDUCED = 200;          // « Réduire les animations » : un fondu croisé
const int MIXER_VISIBLE = 5;
const QEasingCurve MIXER_MORPH_CURVE = spring<520, 840, MIXER_MORPH>();
const QEasingCurve MIXER_DISMISS_CURVE = spring<420, 1000, MIXER_DISMISS>();
const QEasingCurve MIXER_POP_CURVE = spring<500, 720, MIXER_POP>();
const QEasingCurve MIXER_FOCUS_CURVE = spring<340, 760, MIXER_FOCUS>();
const QEasingCurve MIXER_VALUE_CURVE = spring<300, 1000, MIXER_VALUE>();

QEasingCurve bezier(qreal x1, qreal y1, qreal x2, qreal y2)
{
    QEasingCurve curve(QEasingCurve::BezierSpline);
    curve.addCubicBezierSegment(QPointF(x1, y1), QPointF(x2, y2), QPointF(1, 1));
    return curve;
}

QMutex s_lock;
Session* s_session = nullptr;   // le flux où le menu a été ouvert
bool s_open = false;
int s_focus = 0;                // tuile en focus (ordre de StreamPainter : resume, brightness, volume…)
bool s_armed = false;           // A enfoncé dans le menu : l'action part au relâché
int s_stickX = 0, s_stickY = 0;
QSize s_screen;
QString s_game;
QStringList s_power;
QString s_layout;
QString s_exit;
QImage s_cover;                         // jaquette du jeu (en-tête)
QString s_host;
int s_latency = -1;                     // vers le PC (ms), mise à jour par les statistiques
qint64 s_startedAt = 0;                 // début de la partie (ms depuis l'époque) ; 0 : inconnu
int s_battery = -1;
QString s_batteryLife;                  // « environ 3 h 10 » (carte d'alimentation)
QString s_batteryShort;                 // « 3 h 10 » (statistiques)
std::atomic<int> s_stats { 0 };         // statistiques : StreamPainter::Stats::Mode (réglage mémorisé)
// Une seconde de flux (fenêtre de mesure de Moonlight), pour le graphique de débogage.
struct Sample {
    double rtt = 0, jitter = 0;             // ENet (ms) : le RTT lissé et sa variance
    double encodeAvg = 0, encodeMax = 0;    // encodage sur le PC (ms)
    double reassembly = 0, decode = 0, queue = 0, render = 0;   // moyennes par image (ms)
    double receivedFps = 0, decodedFps = 0, renderedFps = 0;
    int droppedNet = 0, droppedPacer = 0;   // images perdues pendant la seconde
    double window = 1;                      // durée réelle de la fenêtre (s) ; ≥ STALL_SECONDS : gel
};
QVector<Sample> s_samples;              // les STATS_HISTORY dernières secondes
StreamPainter::Stats s_statsView;       // les dernières reçues

// Journal CSV et ce qu'on relève à chaque image. Fil du décodeur seulement.
StreamLog::Writer s_log;
QVector<double> s_gaps;                 // intervalles entre images de la seconde (ms)
uint64_t s_lastFrameUs = 0;
uint32_t s_rttPeak = 0;
int s_frameWidth = 0, s_frameHeight = 0;
std::atomic<bool> s_wantFrame { false };    // le menu attend une image du jeu
QImage s_backdrop;                      // l'image du jeu floutée, à la taille de l'écran

// Animations (StreamPainter::Frame) et le minuteur qui les fait avancer.
Anim s_openMs, s_closing, s_veil, s_blurMix, s_swap, s_statsFade;
QVector<Anim> s_highlight;              // par tuile
int s_swapTile = -1;
QString s_swapFrom;
bool s_powerOpen = false;               // la carte d'alimentation est ouverte
int s_powerFocus = 0;
Anim s_powerMix;
QVector<Anim> s_powerHighlight;
Anim s_curtain;                         // fondu au noir avant de quitter le flux
int s_repeatKey = 0;                    // direction tenue (bouton de la croix), répétée par le minuteur
Uint32 s_repeatAt = 0;
int s_repeats = 0;
QString s_leaving;                      // action choisie, le temps du fondu au noir
bool s_finishPending = false;           // finishLeave à lancer, hors du verrou
bool s_quitPassing = false;             // le SDL_QUIT de finishLeave : il ferme le flux
QObject* s_system = nullptr;            // SystemStatus (volume, luminosité), fil principal seulement
int s_volume = -1;                      // ses valeurs, gardées ici (lues sur tous les fils) ; -1 : absent
int s_brightness = -1;
Anim s_volumeAnim, s_brightnessAnim;    // leurs curseurs, qui glissent (en %)
bool s_dragSlider = false;              // la souris tient un curseur
// Par-dessus le jeu, hors du menu (StreamPainter::Overlay).
StreamPainter::Banner s_banner;         // la bannière en cours, en haut
Anim s_bannerIn, s_bannerOut;
SDL_TimerID s_bannerTimer = 0;
bool s_bannerLive = false;              // la bannière « Réseau instable » : ping et gigue en direct
Uint32 s_bannerLiveAt = 0;
quintptr s_bannerGen = 0;
int s_pads = 0;                         // manettes branchées à la dernière seconde
bool s_paused = false;                  // la carte « Manette déconnectée » est là
Anim s_pauseShow, s_pauseBack, s_pauseBackdrop;
SDL_TimerID s_pauseTimer = 0;
quintptr s_pauseGen = 0;
QImage s_pauseImage;                    // l'image du jeu floutée, sous la carte
bool s_frozen = false;                  // plus d'image du PC : la même carte, côté réseau
bool s_cardNetwork = false;             // ses textes, jusqu'à la fin de son fondu
std::atomic<bool> s_wantPauseFrame { false };
QImage s_shotImage;                     // la dernière capture, réduite (sa vignette)
QString s_shotTitle;
Anim s_flash, s_shotFly, s_shotLabel, s_shotOut;
SDL_TimerID s_shotTimer = 0;
quintptr s_shotGen = 0;
bool s_batteryLow = false;              // batterie de la console très faible : déjà dit
Uint32 s_criticalAt = 0;                // …depuis (0 : non) ; la veille au bout de BATTERY_SLEEP_MS
// Volume (MotionHud) : la capsule en haut, aux touches de volume de la console.
Anim s_hudShow, s_hudExpand, s_hudBump;
bool s_hudBumpRight = true;
int s_hudPosition = 0;                  // réglage ConsoleUi/volumeHud : left, center, right
SDL_TimerID s_hudTimer = 0;
quintptr s_hudGen = 0;
std::atomic<bool> s_shotWanted { false };   // une capture d'écran attend la prochaine image
QString s_shotSub;                      // sous-titre de la tuile Capture (« Capture… »…) ; vide : l'habituel
std::atomic<quintptr> s_streamGen { 0 }; // lu aussi par le fil réseau à la fermeture
constexpr int StreamEnd = 1001;         // code SDL_USEREVENT, voisin de LaunchPainted
quint64 s_shotReqId = 0;                // identifiant de la dernière demande de capture
int s_poorSeconds = 0;                  // réseau mauvais depuis… (s), bon depuis…
int s_goodSeconds = 0;
bool s_poorNoticed = false;
bool s_batteryNoticed = false;
Anim s_hold, s_holdDone;                // appui maintenu sur Quitter le jeu, puis sa coche
bool s_holding = false;                 // A (ou le clic) tenu sur la tuile à maintenir
bool s_pointerHold = false;             // maintien de Quitter le jeu déclenché par le clic souris
bool s_micHolding = false;              // A tenu sur la tuile du micro : réglages, ou coupure si lâché avant
Anim s_micHold, s_micPress, s_micSlash, s_micRound, s_micChip;
bool s_micPanel = false;                // panneau ouvert
Anim s_micMorph, s_micFill, s_micContent, s_micRise, s_micBehind, s_micGain;
Anim s_micRowFocus[StreamPainter::MicRows], s_micSwitchMain, s_micSwitchListen, s_micSwitchBadge;
int s_micRow = StreamPainter::MicRowVolume;
bool s_micBehindWanted = false;         // le prochain tour dessine le fond flouté du panneau
QImage s_micBehindImage;
quint64 s_micPanelGeneration = 0;       // invalide un fond calculé pendant une fermeture/réouverture
bool s_micSeenMuted = false;            // dernier état affiché : une touche du système le change aussi
bool s_micStoppedListening = false;     // « Activé · retour arrêté », jusqu'au prochain changement
Uint32 s_micToastAt = 0;                // la pilule « M'écouter s'est arrêté » paraît à cet instant
SDL_TimerID s_micWatch = 0;             // surveille le micro pendant le jeu
quintptr s_micWatchGen = 0;
StreamPainter::MicIsland s_micIsland;   // l'île en cours ; une seule à la fois, la plus récente
Anim s_islandOpen, s_islandContent, s_islandSlash, s_islandPop, s_islandBounce, s_micBadge, s_micBadgeOut;
Uint32 s_islandCloseAt = 0;             // elle se referme à cet instant ; 0 : déjà en train
Uint32 s_micReminderAt = 0;             // « Micro toujours coupé » paraît à cet instant
bool s_micReminderDue = false;          // une reprise du jeu n'a pas encore eu son rappel
bool s_micSeenHeadset = false;
int s_micSeenReceiving = 0;             // MicController::HostReceiving
bool s_micWasFailed = false;
Uint32 s_holdDoneAt = 0;                // plein à cet instant ; 0 : pas encore
// Tuile Volume et mixeur (docs/design/mixer/SPEC.md).
bool s_consoleMuted = false;            // son de la console coupé (SystemStatus.muted)
bool s_volumeHolding = false;           // A tenu sur la tuile Volume : le mixeur, ou la coupure si lâché avant
Anim s_volumeHold, s_volumePress;
bool s_mixer = false;                   // mixeur ouvert…
bool s_mixerShown = false;              // …ou sa plongée encore à l'écran
Anim s_mixerCcScale, s_mixerCcBlur, s_mixerCcOpacity, s_mixerScale, s_mixerBlur, s_mixerOpacity, s_mixerOffset;
bool s_mixerBakeWanted = false;         // le prochain tour cuit les images de la plongée
quint64 s_mixerGeneration = 0;          // invalide une cuisson d'avant une ouverture ou une fermeture
QImage s_mixerCcSharp, s_mixerCcBlurred, s_mixerSharp, s_mixerBlurred;
QRect s_mixerCcArea, s_mixerArea;
struct MixerItem {
    AudioMixerClient::App app;
    Anim value, focus, pop;
};
QVector<MixerItem> s_mixerApps;         // dans l'ordre affiché
Anim s_mixerConsoleFocus;
int s_mixerFocus = 0;                   // index dans s_mixerApps ; s_mixerApps.size() : la Console
quint64 s_mixerRevision = 0;
AudioMixerClient::Status s_mixerStatus = AudioMixerClient::Idle;
bool s_mixerDrag = false;               // la souris tient un fader
bool s_pointerVolumeHold = false;       // clic (ou doigt) tenu sur la tuile Volume, sans bouger
QPointF s_volumePressAt;                // …à cet endroit (pixels de l'écran)
const qreal POINTER_SLOP = 10;          // au-delà (canevas), il tire le curseur au lieu d'ouvrir le mixeur
bool s_wasAnimating = false;            // la dernière image dessinée était en mouvement
SDL_TimerID s_timer = 0;
int s_frameMs = FRAME_MS;               // l'intervalle de ce flux (prepare)
bool s_dirty = false;                   // une image est demandée (requestRender)
bool s_barsDirty = false;               // …ou seulement les barres du micro, menu ouvert (micStep)
// Le menu immobile sans ces barres : recopié 30 fois par seconde au lieu d'être redessiné. Refait dès que
// s_dirty ou une animation le demande, et chaque seconde (l'heure, la latence). Fil du minuteur seulement.
QImage s_still;
Uint32 s_stillAt = 0;
const Uint32 STILL_MAX = 1000;

// Dernière image décodée, toujours gardée : pendant un gel, le menu et les avis n'ont
// qu'elle pour s'afficher (frameToRepeat). Fil du décodeur seulement.
AVFrame* s_lastFrame = nullptr;
std::atomic<bool> s_repeat { false };       // l'overlay a changé depuis la dernière image
std::atomic<Uint32> s_lastFrameTicks { 0 };

bool s_soundsOn = false;
double s_haptics = HAPTICS_DEFAULT;     // intensité des vibrations (0 : coupées)
bool s_reducedMotion = false;           // « Réduire les animations » : ni cascade ni fondu d'entrée
std::atomic<bool> s_fadedIn { false };  // le flux a eu son fondu d'entrée

// Le rideau du lancement (un jeu lancé par le Companion, pas une reprise) : à la première image,
// il reste noir sous l'écran de lancement de l'accueil, peint (image, anneau, nom du jeu),
// jusqu'à ce que le PC voie le jeu à l'écran (GET /v1/session) et que le flux en montre une image,
// ou qu'une fenêtre de Steam attende une réponse (contrat de licence). Jamais sur un délai ni parce
// que le Companion se tait : ce serait le bureau Windows (10 s le 22/12, PC tout juste démarré).
const Uint32 LAUNCH_WAIT_SLOW = 20000;  // « Le jeu met du temps à s'ouvrir… »
const Uint32 GAME_IMAGE_EVERY = 100;    // le jeu est à l'écran : une image du flux examinée à ce rythme
const Uint32 GAME_IMAGE_MAX = 5000;     // un jeu qui reste noir ou uni (chargement) : on le montre quand même
const Uint32 LAUNCH_HINT = 8000;        // toujours pas de jeu : « A » montre l'écran du PC (demande de Steam…)
const Uint32 SESSION_POLL_MS = 20;      // la dernière réponse relue (AudioMixerClient interroge le PC à son rythme)
bool s_launchWanted = false;            // préparé par l'accueil
bool s_readySoundPending = false;       // le son d'arrivée dans le jeu reste à jouer
bool s_restored = false;                // flux relancé après une coupure : ce son dit « rétabli »
bool s_launchWait = false;              // le rideau attend le jeu (la manette ne va pas au PC)
bool s_waitUnderMenu = false;           // menu ouvert pendant cette attente : le rideau revient à sa fermeture
bool s_gameSeen = false;                // jeu vu à l'écran : le rideau retombera s'il en part
Uint32 s_gameShownAt = 0;               // le PC le dit à l'écran depuis (0 : non)
std::atomic<bool> s_wantGameImage { false };    // offerFrame cherche une image du jeu…
bool s_gameFrame = false;               // …une image est arrivée depuis
bool s_gameImage = false;               // …et elle montre quelque chose
bool s_artOnly = false;                 // le rideau montre l'illustration du jeu, sans anneau ni texte
bool s_gameGone = false;                // le jeu a quitté le PC sans y revenir (dit à l'accueil : « gone »)
std::atomic<bool> s_endedOutside { false }; // le flux s'est fermé côté PC (pas un « quitter » d'ici)
// Toute la partie d'un jeu du Companion : quand le PC termine la session (jeu quitté depuis son
// propre menu), le rideau tombe et le flux se ferme aussitôt, sans attendre qu'Apollo ferme son
// app (~2 s de bureau vus sur DJINGER).
bool s_sessionWatch = false;
SDL_TimerID s_sessionTimer = 0;
Uint32 s_launchWaitAt = 0;
QImage s_launchSource;                  // l'image du jeu (cache de l'accueil)
QImage s_launchImage;                   // la même, à la taille de l'écran (launchImage)
Anim s_launchShow;
QHash<QString, QByteArray> s_sounds;    // échantillons, volume appliqué
SDL_AudioDeviceID s_audio = 0;

// Textes du menu, contexte de traduction « StreamMenu » (Text::tr, que lupdate sait lire).
struct Text { Q_DECLARE_TR_FUNCTIONS(StreamMenu) };

QString statsValue(int mode)
{
    return mode == StreamPainter::Stats::Detailed ? Text::tr("Détaillées")
         : mode == StreamPainter::Stats::Compact ? Text::tr("Compactes") : Text::tr("Masquées");
}

// Le réglage : 0 masquées, 1 détaillées, 2 compactes (« true » d'avant : détaillées).
int readStatsMode()
{
    const QString value = QSettings().value(STATS_SETTING, 0).toString();
    return value == QLatin1String("true") ? 1 : qBound(0, value.toInt(), 2);
}

QString percent(int value)
{
    return Text::tr("%1 %").arg(value);
}

// « 1 h 24 min », « 24 min » : la durée de la partie.
QString duration(qint64 ms)
{
    const qint64 minutes = qMax<qint64>(1, ms / 60000);
    return minutes < 60 ? Text::tr("%1 min").arg(minutes)
                        : Text::tr("%1 h %2 min").arg(minutes / 60).arg(minutes % 60);
}

// Les tuiles, dans l'ordre de la grille (StreamPainter) ; leurs voisines à la croix.
enum { RESUME, BRIGHTNESS, VOLUME, MIC, SHOT, STATS, HOME, QUIT, SLEEP, POWER, TILES };
// Vers le haut, le bas, la gauche, la droite ; -1 : bord. Sur un curseur, haut et bas le règlent.
const int NEIGHBOURS[4][TILES] = {
    { -1, -1, -1, RESUME, RESUME, SHOT, MIC, STATS, BRIGHTNESS, VOLUME },
    { MIC, -1, -1, HOME, STATS, QUIT, -1, -1, -1, -1 },
    { -1, RESUME, BRIGHTNESS, -1, MIC, MIC, -1, HOME, QUIT, SLEEP },
    { BRIGHTNESS, VOLUME, -1, SHOT, BRIGHTNESS, BRIGHTNESS, QUIT, SLEEP, POWER, -1 },
};

bool hasPower()
{
    return s_power.contains(QLatin1String("reboot")) || s_power.contains(QLatin1String("poweroff"));
}

bool enabled(int tile)
{
    switch (tile) {
    case MIC: return MicController::instance()->available() && MicController::instance()->sending();
    case BRIGHTNESS: return s_brightness >= 0;
    case VOLUME: return s_volume >= 0;
    case SLEEP: return s_power.contains(QLatin1String("suspend"));
    case POWER: return hasPower();
    default: return true;
    }
}

bool isSlider(int tile)
{
    return tile == BRIGHTNESS || tile == VOLUME;
}

// Quitter le jeu : pas de confirmation, la tuile elle-même se maintient (A, Entrée ou le clic
// tenus), comme « Quitter la partie » à l'accueil.
bool holdTile()
{
    return s_focus == QUIT && !s_powerOpen;
}

QStringList powerKeys()
{
    QStringList keys;
    for (const char* key : { "suspend", "reboot", "poweroff" }) {
        if (s_power.contains(QLatin1String(key))) {
            keys.append(QLatin1String(key));
        }
    }
    return keys;
}

QString micSub()
{
    MicController* mic = MicController::instance();
    if (!mic->sending()) {
        return Text::tr("Désactivé");
    }
    if (!mic->available()) {
        return Text::tr("Indisponible");
    }
    if (mic->muted()) {
        return Text::tr("Coupé");
    }
    return s_micStoppedListening ? Text::tr("Activé · retour arrêté")
                                 : Text::tr("Activé · %1").arg(s_host.isEmpty() ? Text::tr("le PC") : s_host);
}

StreamPainter::Control control()
{
    StreamPainter::Control control;
    control.game = s_game.isEmpty() ? Text::tr("Menu") : s_game;
    control.status = s_startedAt > 0 ? Text::tr("En pause · %1").arg(duration(QDateTime::currentMSecsSinceEpoch() - s_startedAt))
                                     : Text::tr("En pause");
    control.cover = s_cover;
    control.host = s_host;
    control.latency = s_latency > 0 ? Text::tr("%1 ms").arg(s_latency) : QString();
    control.time = QTime::currentTime().toString(QStringLiteral("HH:mm"));
    control.battery = s_battery;
    control.focus = s_focus;
    control.tiles = {
        { QStringLiteral("resume"), Text::tr("Reprendre"), Text::tr("Retour au jeu") },
        { QStringLiteral("brightness"), Text::tr("Luminosité"), s_brightness >= 0 ? percent(s_brightness) : QString(),
          s_brightness >= 0 ? s_brightness / 100.0 : 0 },
        { QStringLiteral("volume"), Text::tr("Volume"), s_volume < 0 ? QString() : s_consoleMuted ? Text::tr("Coupé") : percent(s_volume),
          s_volume >= 0 ? s_volume / 100.0 : 0 },
        { QStringLiteral("mic"), Text::tr("Micro"), micSub() },
        { QStringLiteral("shot"), Text::tr("Capture"), s_shotSub.isEmpty() ? Text::tr("Sur la console") : s_shotSub },
        { QStringLiteral("stats"), Text::tr("Statistiques"), statsValue(s_stats) },
        { QStringLiteral("home"), Text::tr("Accueil"), QString() },
        { QStringLiteral("quit"), Text::tr("Quitter le jeu"), QString() },
        { QStringLiteral("sleep"), Text::tr("Veille"), QString() },
        { QStringLiteral("power"), Text::tr("Alimentation"), Text::tr("Redémarrer · Éteindre") },
    };
    for (int i = 0; i < TILES; i++) {
        control.tiles[i].enabled = enabled(i);
    }
    control.tiles[VOLUME].muted = s_consoleMuted;
    control.activateLabel = holdTile() ? Text::tr("Maintenir") : Text::tr("Activer");
    return control;
}

StreamPainter::Power powerCard()
{
    StreamPainter::Power power;
    if (s_battery >= 0) {
        power.header = s_batteryLife.isEmpty() ? Text::tr("Batterie %1 %").arg(s_battery)
                                               : Text::tr("Batterie %1 % · %2").arg(s_battery).arg(s_batteryLife);
    }
    power.keys = powerKeys();
    for (const QString& key : power.keys) {
        power.labels.append(key == QLatin1String("suspend") ? Text::tr("Mise en veille")
                          : key == QLatin1String("reboot") ? Text::tr("Redémarrer") : Text::tr("Éteindre"));
    }
    power.focus = s_powerFocus;
    power.note = Text::tr("Le stream en cours sera fermé proprement avant l'arrêt.");
    return power;
}

void resetHighlights(int focus)
{
    s_highlight = QVector<Anim>(TILES);
    for (int i = 0; i < TILES; i++) {
        s_highlight[i].set(i == focus ? 1 : 0);
    }
}

// --- Mixeur : ce qui s'affiche (s_lock tenu) ---

QString mixerIcon(const AudioMixerClient::App& app)
{
    if (app.game) {
        return QStringLiteral("game");
    }
    const QString id = app.id.toLower();
    if (id == QLatin1String("system")) {
        return QStringLiteral("sys");
    }
    if (id.contains(QLatin1String("discord"))) {
        return QStringLiteral("chat");
    }
    if (id.contains(QLatin1String("spotify"))) {
        return QStringLiteral("music");
    }
    for (const char* browser : { "chrome", "firefox", "msedge", "brave", "opera" }) {
        if (id.contains(QLatin1String(browser))) {
            return QStringLiteral("web");
        }
    }
    return QStringLiteral("speaker");
}

StreamPainter::Mixer mixerView(Uint32 now)
{
    StreamPainter::Mixer mixer;
    // Pendant le maintien, le centre de contrôle grossit déjà un peu (cubic-bezier(.45,0,.55,1)).
    mixer.ccScale = s_mixerShown ? s_mixerCcScale.at(now)
                                 : 1 + MIXER_HOLD_SCALE * QEasingCurve(QEasingCurve::InOutSine).valueForProgress(s_volumeHold.at(now));
    if (!s_mixerShown) {
        return mixer;
    }
    mixer.shown = true;
    mixer.ccBlur = s_mixerCcBlur.at(now);
    mixer.ccOpacity = s_mixerCcOpacity.at(now);
    mixer.scale = s_mixerScale.at(now);
    mixer.blur = s_mixerBlur.at(now);
    mixer.opacity = s_mixerOpacity.at(now);
    mixer.ccSharp = s_mixerCcSharp;
    mixer.ccBlurred = s_mixerCcBlurred;
    mixer.sharp = s_mixerSharp;
    mixer.blurred = s_mixerBlurred;
    mixer.ccArea = s_mixerCcArea;
    mixer.area = s_mixerArea;
    const QString host = s_host.isEmpty() ? Text::tr("le PC") : s_host;
    mixer.title = Text::tr("Mixeur de volume");
    mixer.subtitle = Text::tr("Console et applications de %1").arg(host);
    mixer.headset = MicController::instance()->headset();
    mixer.chip = mixer.headset ? Text::tr("Casque") : Text::tr("Haut-parleurs");
    if (s_mixerStatus == AudioMixerClient::Unauthorized) {
        mixer.message = Text::tr("Appairez de nouveau %1").arg(host);
    }
    else if (s_mixerStatus == AudioMixerClient::Unavailable) {
        mixer.message = Text::tr("Volume des applications indisponible");
    }
    else if (s_mixerStatus == AudioMixerClient::Ready && s_mixerApps.isEmpty()) {
        mixer.message = Text::tr("Aucune application ne joue de son sur %1").arg(host);
    }
    for (const MixerItem& item : s_mixerApps) {
        StreamPainter::MixerFader fader;
        fader.name = item.app.name;
        fader.line = item.app.game ? Text::tr("Jeu en cours")
                   : item.app.id == QLatin1String("system") ? Text::tr("Windows")
                   : item.app.activeKnown && !item.app.active ? Text::tr("Silencieux") : QString();
        fader.icon = mixerIcon(item.app);
        fader.value = item.value.at(now);
        fader.muted = item.app.muted;
        fader.active = item.app.active;
        fader.focus = item.focus.at(now);
        fader.pop = item.pop.at(now);
        mixer.apps.append(fader);
    }
    mixer.console.name = Text::tr("Console");
    mixer.console.line = mixer.chip;
    mixer.console.icon = QStringLiteral("speaker");
    mixer.console.value = qMax(0.0, s_volumeAnim.at(now) / 100);
    mixer.console.muted = s_consoleMuted;
    mixer.console.focus = s_mixerConsoleFocus.at(now);
    const bool focusMuted = s_mixerFocus < s_mixerApps.size() ? s_mixerApps[s_mixerFocus].app.muted : s_consoleMuted;
    mixer.aLabel = focusMuted ? Text::tr("Réactiver") : Text::tr("Couper le son");
    mixer.offset = s_mixerOffset.at(now);
    mixer.barsPhase = now;
    return mixer;
}

StreamPainter::Frame frame(Uint32 now)
{
    StreamPainter::Frame frame;
    frame.control = control();
    for (const Anim& highlight : s_highlight) {
        frame.tileFocus.append(highlight.at(now));
    }
    frame.control.tiles[BRIGHTNESS].value = qMax(0.0, s_brightnessAnim.at(now) / 100);
    frame.control.tiles[VOLUME].value = qMax(0.0, s_volumeAnim.at(now) / 100);
    frame.openMs = s_openMs.at(now);
    frame.closing = s_closing.at(now);
    frame.swapTile = s_swapTile;
    frame.swapFrom = s_swapFrom;
    frame.swapProgress = s_swap.at(now);
    frame.power = powerCard();
    frame.powerMix = s_powerMix.at(now);
    for (const Anim& highlight : s_powerHighlight) {
        frame.powerFocus.append(highlight.at(now));
    }
    frame.veil = s_veil.at(now);
    frame.blurMix = s_blurMix.at(now);
    frame.backdrop = s_backdrop;
    frame.stats = s_statsView;
    frame.statsOpacity = s_statsFade.at(now);
    frame.layout = s_layout;
    frame.curtain = s_curtain.at(now);
    frame.launch.show = qMin(s_launchShow.at(now), frame.curtain);
    if (frame.launch.show > 0) {
        frame.launch.image = s_launchImage;
        frame.launch.title = s_artOnly ? QString() : s_game;
        frame.launch.status = s_launchWait && now - s_launchWaitAt >= LAUNCH_WAIT_SLOW
            ? Text::tr("Le jeu met du temps à s'ouvrir…") : Text::tr("Lancement de %1…").arg(s_game);
        frame.launch.spin = (now % 1100) / 1100.0;   // Theme.ringSpin
    }
    if (s_launchWait && now - s_launchWaitAt >= LAUNCH_HINT) {
        frame.launch.hint = AudioMixerClient::instance()->launch().steamPromptStable()
            ? Text::tr("Le PC attend peut-être une réponse : voir son écran") : Text::tr("Voir l'écran du PC");
    }
    frame.hold = qPow(s_hold.at(now), HOLD_CURVE);
    frame.holdDone = s_holdDone.at(now);
    frame.doneLabel = Text::tr("Fermeture du jeu");

    MicController* mic = MicController::instance();
    StreamPainter::Mic& view = frame.mic;
    view.muted = mic->muted();
    view.host = s_host.isEmpty() ? Text::tr("le PC") : s_host;
    view.sub = micSub();
    view.action = mic->hostReceiving() == MicController::ReceivingFailed ? Text::tr("Réessayer")
                : view.muted ? Text::tr("Activer le micro") : Text::tr("Couper le micro");
    view.slash = s_micSlash.at(now);
    view.mutedMix = s_micRound.at(now);
    view.press = s_micPress.at(now);
    view.hold = s_micHold.at(now);
    view.chip = s_micChip.at(now);
    view.barsPhase = now;
    view.levelDb = view.muted ? MicLevel::FLOOR_DB : mic->levelDb();
    view.peakDb = mic->peakDb();
    view.levelState = mic->levelState();
    view.morph = s_micMorph.at(now);
    view.fill = s_micFill.at(now);
    view.content = s_micContent.at(now);
    view.rise = s_micRise.at(now);
    view.behind = s_micBehind.at(now);
    view.behindImage = s_micBehindImage;
    view.gain = s_micGain.at(now);
    view.row = s_micRow;
    for (const Anim& row : s_micRowFocus) {
        view.rowFocus.append(row.at(now));
    }
    view.switchMain = s_micSwitchMain.at(now);
    view.switchListen = s_micSwitchListen.at(now);
    view.switchBadge = s_micSwitchBadge.at(now);
    view.headset = mic->headset();
    view.listening = mic->monitoring();
    if (s_micToastAt != 0 && (Sint32)(now - s_micToastAt) >= 0) {
        const Uint32 shown = now - s_micToastAt;
        view.toast = shown >= MIC_TOAST_HOLD ? 0
                   : qMin(1.0, qMin(shown, MIC_TOAST_HOLD - shown) / double(MIC_TOAST_FADE));
    }
    frame.volumePress = s_volumePress.at(now);
    frame.volumeHold = s_volumeHold.at(now);
    frame.volumeAction = s_volume < 0 ? QString()
                       : s_consoleMuted ? Text::tr("Réactiver · maintenir : mixeur")
                                        : Text::tr("Couper le son · maintenir : mixeur");
    frame.mixer = mixerView(now);
    return frame;
}

QString networkSub(uint32_t rtt, uint32_t jitter)
{
    return Text::tr("Latence %1 ms · gigue %2 ms").arg(rtt).arg(jitter);
}

// L'île de réseau instable est à l'écran (elle arrive, reste, repart).
bool bannerLive(Uint32 now)
{
    return s_bannerLive && s_bannerOut.at(now) < 1;
}

// Pendant qu'elle est à l'écran : le ping et la gigue d'ENet, relus au plus toutes les BANNER_LIVE_MS
// (la mesure ne change qu'environ une fois par seconde, mais l'île ne montre plus un chiffre figé).
void refreshBanner(Uint32 now)
{
    if (!bannerLive(now) || (Sint32)(now - s_bannerLiveAt) < BANNER_LIVE_MS) {
        return;
    }
    s_bannerLiveAt = now;
    uint32_t rtt = 0, jitter = 0;
    if (LiGetEstimatedRttInfo(&rtt, &jitter) && rtt != 0) {
        const QString sub = networkSub(rtt, jitter);
        if (sub != s_banner.sub) {
            s_banner.sub = sub;
            s_dirty = true;
        }
    }
}

// Toutes les animations du menu et de ce qui passe par-dessus le jeu : une seule liste, pour que
// animating les attende et que freeze les arrête toutes.
template <typename Fn>
void forEachAnim(Fn fn)
{
    for (Anim* anim : { &s_openMs, &s_closing, &s_veil, &s_blurMix, &s_swap, &s_statsFade, &s_curtain, &s_launchShow,
                        &s_hold, &s_holdDone, &s_volumeAnim, &s_brightnessAnim, &s_powerMix,
                        &s_bannerIn, &s_bannerOut, &s_pauseShow, &s_pauseBack, &s_pauseBackdrop,
                        &s_flash, &s_shotFly, &s_shotLabel, &s_shotOut, &s_hudShow, &s_hudExpand, &s_hudBump,
                        &s_micHold, &s_micPress, &s_micSlash, &s_micRound, &s_micChip, &s_micMorph, &s_micFill,
                        &s_micContent, &s_micRise, &s_micBehind, &s_micGain, &s_micSwitchMain, &s_micSwitchListen,
                        &s_micSwitchBadge, &s_islandOpen, &s_islandContent, &s_islandSlash, &s_islandPop,
                        &s_islandBounce, &s_micBadge, &s_micBadgeOut, &s_volumeHold, &s_volumePress,
                        &s_mixerCcScale, &s_mixerCcBlur, &s_mixerCcOpacity, &s_mixerScale, &s_mixerBlur,
                        &s_mixerOpacity, &s_mixerOffset, &s_mixerConsoleFocus }) {
        fn(*anim);
    }
    for (Anim& anim : s_micRowFocus) {
        fn(anim);
    }
    for (QVector<Anim>* list : { &s_highlight, &s_powerHighlight }) {
        for (Anim& anim : *list) {
            fn(anim);
        }
    }
    for (MixerItem& item : s_mixerApps) {
        fn(item.value);
        fn(item.focus);
        fn(item.pop);
    }
}

bool animating(Uint32 now)
{
    bool moving = false;
    forEachAnim([&](const Anim& anim) { moving = moving || anim.running(now); });
    if (moving) {
        return true;
    }
    if (s_micToastAt != 0 && (Sint32)(now - s_micToastAt - MIC_TOAST_HOLD) < 0) {
        return true;
    }
    if (s_micReminderAt != 0 && (Sint32)(now - s_micReminderAt - MIC_REMINDER_HOLD) < 0) {
        return true;
    }
    if (bannerLive(now)) {
        return true;    // le texte de l'île se relit pendant tout son affichage
    }
    return s_frozen || (s_paused && s_pauseBack.at(now) < 1);   // la roue d'attente tourne
}

// Arrête toutes les animations là où elles en sont.
void freeze(Uint32 now)
{
    forEachAnim([now](Anim& anim) { anim.set(anim.at(now)); });
}

// --- Sons ---

// Fil de Qt (prepare) : les fichiers sont dans les ressources de l'application.
void loadSounds()
{
    if (!s_sounds.isEmpty()) {
        return;
    }
    for (const auto& entry : SOUND_FILES) {
        const char* name = entry[0];
        QFile file(QStringLiteral(":/gui/console/sounds/%1.wav").arg(QLatin1String(entry[1])));
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QByteArray wav = file.readAll();
        SDL_AudioSpec spec;
        Uint8* buffer = nullptr;
        Uint32 length = 0;
        if (SDL_LoadWAV_RW(SDL_RWFromConstMem(wav.constData(), wav.size()), 1, &spec, &buffer, &length) == nullptr) {
            continue;
        }
        if (spec.format == AUDIO_S16SYS && spec.channels == SOUND_CHANNELS && spec.freq == SOUND_RATE) {
            QByteArray samples(reinterpret_cast<const char*>(buffer), length);
            int16_t* data = reinterpret_cast<int16_t*>(samples.data());
            for (int i = 0; i < samples.size() / 2; i++) {
                data[i] = int16_t(data[i] * SOUND_VOLUME);
            }
            s_sounds.insert(QLatin1String(name), samples);
        }
        SDL_FreeWAV(buffer);
    }
}

// Un son à la fois, comme à l'accueil : le suivant coupe le précédent.
// `haptic` : le son dont la vibration accompagne celui-ci, s'il diffère (comme Sounds.play).
void play(const char* name, const char* haptic = nullptr)
{
    if (s_haptics > 0) {
        StreamMenu::rumble(QLatin1String(haptic != nullptr ? haptic : name), s_haptics);
    }
    const QByteArray samples = s_sounds.value(QLatin1String(name));
    if (!s_soundsOn || samples.isEmpty()) {
        return;
    }
    if (s_audio == 0) {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
            s_soundsOn = false;
            return;
        }
        SDL_AudioSpec want;
        SDL_zero(want);
        want.freq = SOUND_RATE;
        want.format = AUDIO_S16SYS;
        want.channels = SOUND_CHANNELS;
        want.samples = 512;
        s_audio = SDL_OpenAudioDevice(nullptr, 0, &want, nullptr, 0);
        if (s_audio == 0) {
            SDL_QuitSubSystem(SDL_INIT_AUDIO);
            s_soundsOn = false;   // pas de sortie son : on n'insiste pas pendant ce flux
            return;
        }
        SDL_PauseAudioDevice(s_audio, 0);
    }
    SDL_ClearQueuedAudio(s_audio);
    SDL_QueueAudio(s_audio, samples.constData(), samples.size());
}

// Le jeu est là : le son d'arrivée, une fois par flux. s_lock tenu.
void playReady()
{
    s_readySoundPending = false;
    play(s_restored ? "stream_restored" : "launch_ready", "launch_ready");
}

void closeAudio()
{
    if (s_audio != 0) {
        SDL_CloseAudioDevice(s_audio);
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        s_audio = 0;
    }
}

// --- Image ---

// La taille de la fenêtre du flux, en pixels : l'overlay s'y pose sans mise à
// l'échelle. Fil SDL seulement.
QSize screenSize(SDL_Window* window = nullptr)
{
    if (window == nullptr) {
        window = SDL_GetKeyboardFocus();
    }
    if (window == nullptr) {
        window = SDL_GetMouseFocus();
    }
    int width = 0, height = 0;
    if (window != nullptr) {
#if SDL_VERSION_ATLEAST(2, 26, 0)
        SDL_GetWindowSizeInPixels(window, &width, &height);
#else
        SDL_GetWindowSize(window, &width, &height);
#endif
    }
    SDL_DisplayMode mode;
    if ((width <= 0 || height <= 0) && SDL_GetCurrentDisplayMode(0, &mode) == 0) {
        width = mode.w;
        height = mode.h;
    }
    return QSize(width, height);
}

SDL_Surface* toSurface(const QImage& image)
{
    if (image.isNull()) {
        return nullptr;
    }
    const QImage argb = image.convertToFormat(QImage::Format_ARGB32);   // = SDL_PIXELFORMAT_ARGB8888
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, argb.width(), argb.height(), 32, SDL_PIXELFORMAT_ARGB8888);
    if (surface == nullptr) {
        return nullptr;
    }
    for (int y = 0; y < argb.height(); y++) {
        memcpy((uint8_t*)surface->pixels + y * surface->pitch, argb.constScanLine(y), argb.width() * 4);
    }
    return surface;
}

// Le menu dessiné directement dans la mémoire d'une surface SDL (ni conversion ni
// copie d'une image entière : à 2560 × 1600, elle pèse 16 Mo).
SDL_Surface* menuSurface(const StreamPainter::Frame& frame, QSize screen)
{
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, screen.width(), screen.height(), 32,
                                                          SDL_PIXELFORMAT_ARGB8888);
    if (surface == nullptr) {
        return nullptr;
    }
    QImage image(static_cast<uchar*>(surface->pixels), surface->w, surface->h, surface->pitch,
                 QImage::Format_ARGB32_Premultiplied);
    if (!StreamPainter::paintFrame(frame, image)) {
        // Transparente par endroits (fondus) : Moonlight attend un alpha non prémultiplié.
        // La conversion de Qt est vectorisée ; si elle ne se fait pas sur place, on recopie.
        image.convertTo(QImage::Format_ARGB32);
        if (image.constBits() != surface->pixels) {
            for (int y = 0; y < surface->h; y++) {
                memcpy(static_cast<uchar*>(surface->pixels) + y * surface->pitch, image.constScanLine(y), surface->w * 4);
            }
        }
    }
    return surface;
}

// Seules les barres du micro ont bougé : l'image gardée (opaque), et elles par-dessus.
SDL_Surface* stillSurface(StreamPainter::Frame& frame, QSize screen, Uint32 now)
{
    if (s_still.size() != screen || now - s_stillAt >= STILL_MAX) {
        s_still = QImage(screen, QImage::Format_ARGB32_Premultiplied);
        s_stillAt = now;
        frame.mic.tileBars = false;
        StreamPainter::paintFrame(frame, s_still);
        frame.mic.tileBars = true;
    }
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, screen.width(), screen.height(), 32,
                                                          SDL_PIXELFORMAT_ARGB8888);
    if (surface == nullptr) {
        return nullptr;
    }
    QImage image(static_cast<uchar*>(surface->pixels), surface->w, surface->h, surface->pitch,
                 QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < surface->h; y++) {
        memcpy(image.scanLine(y), s_still.constScanLine(y), surface->w * 4);
    }
    StreamPainter::paintMicTileBars(frame, image);
    return surface;
}

void repeatStep(Uint32 now);
void holdStep(Uint32 now);
void resetHold();
void micStep(Uint32 now);
void micLeave();
void mixerStep(Uint32 now);
void mixerReset();

// Le niveau est à l'écran : la tuile du micro, ou son panneau. Le minuteur reste en marche.
bool micWatched()
{
    return (s_open && s_leaving.isEmpty() && enabled(MIC))
        || (!s_open && s_micIsland.bars && s_islandCloseAt != 0);
}

void requestRender();
void beginLeave(const QString& action);

// La recherche d'une image du jeu repart de zéro (s_lock tenu).
void forgetGameImage()
{
    s_gameShownAt = 0;
    s_wantGameImage = s_gameFrame = s_gameImage = false;
}

// La preuve que le flux montre le jeu (s_lock tenu) : le PC le voit à l'écran, et une image reçue
// depuis n'est ni noire ni unie (fenêtre pas encore dessinée, capture d'Apollo qui redémarre).
bool gameShown(bool onScreen, Uint32 now)
{
    if (!onScreen) {
        forgetGameImage();
        return false;
    }
    if (s_gameShownAt == 0) {
        forgetGameImage();
        s_gameShownAt = qMax<Uint32>(1, now);
        s_wantGameImage = true;
    }
    return s_gameImage || (s_gameFrame && now - s_gameShownAt >= GAME_IMAGE_MAX);
}

// Le rideau du lancement se lève (sous le verrou) : il s'efface avec l'écran peint, comme le
// fondu d'entrée d'un flux ordinaire. `why` : pour le journal.
void launchLift(Uint32 now, const char* why)
{
    if (!s_launchWait) {
        return;
    }
    s_launchWait = false;
    s_gameGone = false;
    forgetGameImage();
    qInfo("[launch] t=%lld : rideau levé après %u ms (%s)", QDateTime::currentMSecsSinceEpoch(),
          unsigned(now - s_launchWaitAt), why);
    if (s_reducedMotion) {
        s_curtain.set(0);
        s_launchShow.set(0);
    }
    else {
        s_curtain.go(0, STREAM_FADE_IN, now, QEasingCurve::OutCubic);
        s_launchShow.go(0, STREAM_FADE_IN, now, QEasingCurve::OutCubic);
    }
    requestRender();
}

// Coupe franche sur l'illustration du jeu (s_lock tenu) : celle que la fenêtre de l'accueil montre
// quand celle du flux se ferme, au lieu d'un écran noir pendant que le PC range. Sans image : noir.
void coverWithArt()
{
    if (s_launchImage.isNull()) {   // (reprise d'un jeu : le flux n'a pas eu d'écran de lancement)
        s_launchImage = StreamPainter::launchImage(s_launchSource, s_screen);
    }
    s_artOnly = true;
    s_curtain.set(1);
    s_launchShow.set(s_launchImage.isNull() ? 0 : 1);
}

// Le jeu a quitté l'écran du PC (fermé, planté, réduit) : coupe franche, sans fondu, avant que le
// bureau ou Steam n'arrivent sur la console. La manette est retenue ; « A » lève après 8 s.
void launchDrop(Uint32 now)
{
    s_launchWait = true;
    s_launchWaitAt = now;
    s_gameGone = true;
    coverWithArt();
    qInfo("[launch] t=%lld : rideau retombé (le jeu a quitté l'écran du PC)", QDateTime::currentMSecsSinceEpoch());
    requestRender();
}

// La fenêtre du flux a changé de taille (s_lock tenu) : le rideau se repeint à la bonne, tout de
// suite. L'overlay n'est pas étiré : plus petit que la fenêtre, il laisse le bas du PC visible
// (photo du 2026-12-14 : 2560×1440, taille de la fenêtre encore cachée, sur 1600 lignes).
void fitCurtain(QSize size)
{
    if (!size.isValid() || size == s_screen || Session::get() == nullptr || Session::get() != s_session) {
        return;
    }
    qInfo("[launch] rideau : %dx%d → %dx%d", s_screen.width(), s_screen.height(), size.width(), size.height());
    s_screen = size;
    if (!s_launchImage.isNull()) {
        s_launchImage = StreamPainter::launchImage(s_launchSource, s_screen);
    }
    if (s_launchWait) {
        if (SDL_Surface* surface = menuSurface(frame(SDL_GetTicks()), s_screen)) {
            s_session->getOverlayManager().setOverlaySurface(Overlay::OverlayDebug, surface);
        }
    }
    requestRender();
}

// Appelée par SDL pendant SDL_ShowWindow : la taille définitive est connue avant la première image.
int windowWatch(void*, SDL_Event* event)
{
    if (event->type != SDL_WINDOWEVENT) {   // (les SDL_USEREVENT sont postés sous s_lock)
        return 0;
    }
    SDL_Window* window = SDL_GetWindowFromID(event->window.windowID);
    if (window != nullptr && !(SDL_GetWindowFlags(window) & SDL_WINDOW_HIDDEN)) {
        QMutexLocker locker(&s_lock);
        fitCurtain(screenSize(window));
    }
    return 0;
}

// Minuteur de la session (son propre fil, toutes les SESSION_POLL_MS, soit une image) : la réponse du PC à
// GET /v1/session. Le rideau suit l'écran du PC (levé quand le jeu y est, retombé quand il en
// part) ; le flux se ferme quand la session est finie.
Uint32 sessionTick(Uint32, void*)
{
    QMutexLocker locker(&s_lock);
    if (Session::get() == nullptr || Session::get() != s_session || !s_sessionWatch) {
        s_sessionTimer = 0;
        AudioMixerClient::instance()->watchLaunch(false);
        return 0;
    }
    const Uint32 now = SDL_GetTicks();
    const AudioMixerClient::Launch launch = AudioMixerClient::instance()->launch();
    if (launch.known && AudioMixerClient::sessionEnded(launch.state) && s_leaving.isEmpty()) {
        qInfo("[launch] t=%lld : session finie sur le PC (%s) : le flux se ferme",
              QDateTime::currentMSecsSinceEpoch(), qPrintable(launch.state));
        s_launchWait = false;
        s_sessionTimer = 0;
        s_gameGone = true;
        if (!s_open) coverWithArt();   // à l'écran du PC, ce n'est plus le jeu : pas de fondu
        beginLeave(QLatin1String(ENDED));   // le noir, puis interceptQuit → finishLeave
        StreamMenu::postStreamEnd(s_session);
        return 0;
    }
    if (launch.known && s_leaving.isEmpty() && !s_open) {
        const bool shown = s_launchWait ? gameShown(launch.gameOnScreen, now) : launch.gameOnScreen;
        switch (AudioMixerClient::curtainStep(s_launchWait, shown, s_gameSeen)) {
        case AudioMixerClient::Curtain::Lift: launchLift(now, "jeu à l'écran"); break;
        case AudioMixerClient::Curtain::Drop: launchDrop(now); break;
        case AudioMixerClient::Curtain::Keep: break;
        }
        // Une vraie demande de Steam (contrat, sauvegarde cloud) : elle se montre, sans attendre A.
        if (s_launchWait && launch.steamWaiting) launchLift(now, "demande de Steam");
    }
    // Companion muet, ou jeu qu'il ne reconnaît pas : l'écran de lancement reste, et propose « A : voir
    // l'écran du PC » (LAUNCH_HINT). C'est le joueur qui choisit de voir Windows, jamais un délai.
    if (s_readySoundPending && launch.gameVisible && !s_launchWait && s_leaving.isEmpty()) {
        playReady();
    }
    return SESSION_POLL_MS;
}

// Minuteur SDL (son propre fil) : tout le dessin se fait ici, ni dans le fil de la
// manette ni dans celui du décodeur, et hors du verrou (seules la photo de l'état et
// la pose de l'image le prennent) ; une image par tour tant que quelque chose bouge.
Uint32 tick(Uint32, void*)
{
    Uint32 now;
    QSize screen;
    bool menuShown;
    StreamPainter::Frame view;
    StreamPainter::Overlay overlay;
    bool barsOnly = false;
    bool wantBehind = false;
    quint64 panelGeneration = 0;
    bool wantMixerBake = false;
    quint64 mixerGeneration = 0;
    Session* renderedSession = nullptr;
    {
        QMutexLocker locker(&s_lock);
        if (Session::get() == nullptr || Session::get() != s_session) {
            micLeave();     // le flux est fini : M'écouter ne lui survit jamais
            mixerReset();
            s_launchWait = false;
            s_still = QImage();
            s_timer = 0;
            return 0;
        }
        now = SDL_GetTicks();
        micStep(now);
        mixerStep(now);
        if (s_repeatKey != 0 && (Sint32)(now - s_repeatAt) >= 0) {
            repeatStep(now);
        }
        holdStep(now);
        refreshBanner(now);
        if (s_launchWait) {   // filet : l'échelle peut changer les pixels sans événement de taille
            if (SDL_Window* window = SDL_GetKeyboardFocus()) {
                fitCurtain(screenSize(window));
            }
        }
        // Rien n'a changé (une direction est tenue, entre deux pas ; une confirmation
        // maintenue attend son départ) : pas d'image, mais le minuteur continue.
        const bool moving = animating(now) || s_launchWait;   // (l'anneau du rideau tourne)
        if (!s_dirty && !s_barsDirty && !moving && !s_wasAnimating) {
            if (s_repeatKey != 0 || s_holding || (s_holdDoneAt != 0 && s_leaving.isEmpty())) {
                return s_frameMs;
            }
            if (micWatched() || s_mixer) {
                return MIC_LEVEL_MS;
            }
            s_timer = 0;
            return 0;
        }
        barsOnly = !s_dirty && !moving && !s_wasAnimating;
        s_barsDirty = false;
        wantBehind = s_micBehindWanted;
        panelGeneration = s_micPanelGeneration;
        renderedSession = s_session;
        s_micBehindWanted = false;
        s_wasAnimating = moving;
        wantMixerBake = s_mixerBakeWanted;
        mixerGeneration = s_mixerGeneration;
        s_mixerBakeWanted = false;   // une dernière image aux valeurs finales
        s_dirty = false;
        if (!s_screen.isValid()) {
            SDL_DisplayMode mode;   // pas encore de fenêtre connue : l'écran
            if (SDL_GetCurrentDisplayMode(0, &mode) == 0) {
                s_screen = QSize(mode.w, mode.h);
            }
        }
        screen = s_screen;
        menuShown = s_open || s_veil.at(now) > 0 || s_curtain.at(now) > 0;
        if (menuShown) {
            view = frame(now);
        }
        // Le centre de contrôle seul, sur son fond opaque : sinon, tout se redessine.
        barsOnly = barsOnly && menuShown && view.backdrop.size() == screen && view.veil >= 1 && view.blurMix >= 1
                && view.curtain <= 0 && view.powerMix <= 0 && view.mic.morph <= 0 && !view.mixer.shown;
        overlay.stats = s_statsView;
        overlay.statsOpacity = s_statsFade.at(now);
        overlay.banner = s_banner;
        overlay.bannerIn = s_bannerIn.at(now);
        overlay.bannerOut = s_bannerOut.at(now);
        overlay.pause.title = Text::tr("Manette déconnectée");
        overlay.pause.body = Text::tr("Reconnectez la manette pour reprendre.");
        overlay.pause.backTitle = Text::tr("Manette reconnectée");
        overlay.pause.backBody = Text::tr("Reprise du jeu…");
        overlay.pause.waiting = Text::tr("Recherche de la manette…");
        if (s_cardNetwork) {
            overlay.pause.network = true;
            overlay.pause.title = Text::tr("Connexion interrompue");
            overlay.pause.body = Text::tr("%1 n'envoie plus d'image. Le jeu reste ouvert.").arg(s_host);
            overlay.pause.waiting = Text::tr("Reconnexion en cours…");
        }
        overlay.pauseShow = s_pauseShow.at(now);
        overlay.pauseBack = s_pauseBack.at(now);
        overlay.backdrop = s_pauseImage;
        overlay.backdropShow = s_pauseBackdrop.at(now);
        overlay.spin = (now % 1000) / 1000.0;
        overlay.shot.image = s_shotImage;
        overlay.shot.title = s_shotTitle;
        overlay.shot.sub = Text::tr("sur la console");
        overlay.flash = s_flash.at(now);
        overlay.shotFly = s_shotFly.at(now);
        overlay.shotLabel = s_shotLabel.at(now);
        overlay.shotOut = s_shotOut.at(now);
        overlay.hudLevel = qMax(0.0, s_volumeAnim.at(now) / 100);
        overlay.hudShow = s_hudShow.at(now);
        overlay.hudExpand = s_hudExpand.at(now);
        overlay.hudBump = s_hudBump.at(now);
        overlay.hudBumpRight = s_hudBumpRight;
        overlay.hudPosition = s_hudPosition;
        overlay.micIsland = s_micIsland;
        overlay.islandOpen = s_islandOpen.at(now);
        overlay.islandContent = s_islandContent.at(now);
        overlay.islandSlash = s_islandSlash.at(now);
        overlay.islandPop = s_islandPop.at(now);
        overlay.islandBounce = s_islandBounce.at(now);
        overlay.micBadge = s_micBadge.at(now);
        overlay.micBadgeOut = s_micBadgeOut.at(now);
        overlay.levelDb = MicController::instance()->levelDb();
        overlay.barsPhase = now;
        overlay.reminderText = Text::tr("Micro toujours coupé");
        if (s_micReminderAt != 0 && (Sint32)(now - s_micReminderAt) >= 0) {
            const Uint32 shown = now - s_micReminderAt;
            overlay.micReminder = shown >= MIC_REMINDER_HOLD ? 0
                                : qMin(1.0, qMin(shown, MIC_REMINDER_HOLD - shown) / double(MIC_TOAST_FADE));
        }
    }

    // Le menu (ouvert ou en train de se fermer), sinon ce qui est par-dessus le jeu, sinon rien.
    // Une seule fois, hors du verrou. Ne jamais réaffecter l'instance partagée hors du verrou.
    const QImage behind = wantBehind ? StreamPainter::paintMicBehind(view, screen) : QImage();
    if (wantBehind) view.mic.behindImage = behind;
    wantMixerBake = wantMixerBake && menuShown && view.mixer.shown;
    if (wantMixerBake) {
        StreamPainter::paintMixerBake(view, screen);   // une fois par ouverture ou fermeture
    }
    if (!barsOnly) {
        s_still = QImage();
    }
    SDL_Surface* surface = barsOnly ? stillSurface(view, screen, now)
                         : menuShown ? menuSurface(view, screen)
                                     : toSurface(StreamPainter::paintOverlay(overlay, screen));

    QMutexLocker locker(&s_lock);
    Session* session = Session::get();
    if (session == nullptr || session != s_session || session != renderedSession) {
        micLeave();
        mixerReset();
        s_still = QImage();
        SDL_FreeSurface(surface);
        s_timer = 0;
        return 0;
    }
    if (wantBehind && s_micPanel && panelGeneration == s_micPanelGeneration) {
        s_micBehindImage = behind;
    }
    if (wantMixerBake && mixerGeneration == s_mixerGeneration) {
        s_mixerCcSharp = view.mixer.ccSharp;
        s_mixerCcBlurred = view.mixer.ccBlurred;
        s_mixerSharp = view.mixer.sharp;
        s_mixerBlurred = view.mixer.blurred;
        s_mixerCcArea = view.mixer.ccArea;
        s_mixerArea = view.mixer.area;
    }
    if (screen != s_screen) {   // la fenêtre a changé pendant le dessin : surface à l'ancienne taille
        SDL_FreeSurface(surface);
        s_dirty = true;
        return s_frameMs;
    }
    session->getOverlayManager().setOverlaySurface(Overlay::OverlayDebug, surface);

    // Si le PC n'envoie rien, le décodeur réaffiche la dernière image pour que
    // l'overlay apparaisse (FFmpegVideoDecoder::decoderThreadProc, frameToRepeat).
    s_repeat = true;
    if (SDL_GetTicks() - s_lastFrameTicks >= REPEAT_AFTER_MS) {
        LiWakeWaitForVideoFrame();
    }

    if (animating(now) || s_launchWait || s_dirty || s_repeatKey != 0 || s_holding || (s_holdDoneAt != 0 && s_leaving.isEmpty())) {
        return s_frameMs;
    }
    if (micWatched() || s_mixer) {
        return MIC_LEVEL_MS;
    }
    s_timer = 0;
    if (!s_open && s_exit.isEmpty() && s_leaving.isEmpty()) {   // menu refermé (pas quitté : son son finit) :
        s_backdrop = QImage();
        mixerReset();
        // Le son « prêt » (626 ms) peut dépasser le fondu (400 ms, ou zéro).
        // La sortie encore occupée sera réutilisée par le menu ou fermée en quittant.
        if (s_audio && SDL_GetQueuedAudioSize(s_audio) == 0) closeAudio();
    }
    return 0;
}

// Demande une image au minuteur. s_lock tenu.
void requestRender()
{
    s_dirty = true;
    if (s_timer == 0) {
        s_timer = SDL_AddTimer(1, tick, nullptr);
    }
}

// --- Micro : tuile et panneau (docs/design/micro/SPEC.md §5, §6). s_lock tenu. ---

// L'état du micro change (la tuile, le panneau ou une touche du système) : la barre oblique se
// trace, le rond change de couleur, la puce de l'en-tête arrive.
void micShowMuted(bool muted, Uint32 now)
{
    s_micSeenMuted = muted;
    s_micStoppedListening = false;
    s_micSlash.go(muted ? 1 : 0, MIC_SLASH, now, QEasingCurve::OutCubic);
    s_micRound.go(muted ? 1 : 0, MIC_ROUND, now);
    s_micChip.go(muted ? 1 : 0, MIC_CHIP, now, QEasingCurve::OutCubic);
    s_micSwitchMain.go(muted ? 0 : 1, MIC_SWITCH, now, QEasingCurve::OutBack);
    if (muted) {
        s_micSwitchListen.go(0, MIC_SWITCH, now, QEasingCurve::OutBack);
    }
    s_dirty = true;
}

void micOpen()
{
    ++s_micPanelGeneration;
    MicController* mic = MicController::instance();
    const bool muted = mic->muted();
    s_micSeenMuted = muted;
    s_islandOpen.set(0);
    s_islandCloseAt = 0;
    s_micBadge.set(0);
    s_micBadgeOut.set(0);
    s_micReminderAt = 0;
    s_micStoppedListening = false;
    s_micToastAt = 0;
    s_micHolding = false;
    s_micPanel = false;
    s_micHold.set(0);
    s_micPress.set(0);
    s_micSlash.set(muted ? 1 : 0);
    s_micRound.set(muted ? 1 : 0);
    s_micChip.set(muted ? 1 : 0);
    s_micMorph.set(0);
    s_micFill.set(0);
    s_micContent.set(0);
    s_micRise.set(0);
    s_micBehind.set(0);
    s_micBehindImage = QImage();
    s_micGain.set(mic->gain());
    if (enabled(MIC)) {
        mic->setObserved(true);
    }
}

// Quitter le menu, le flux ou la console : plus de panneau, plus de capture pour le niveau.
void micLeave()
{
    ++s_micPanelGeneration;
    MicController* mic = MicController::instance();
    mic->setMonitorContext(MicController::NoContext);
    mic->setObserved(false);
    s_micPanel = false;
    s_micHolding = false;
    s_micHold.set(0);
    s_micPress.set(0);
    s_micMorph.set(0);
    s_micFill.set(0);
    s_micContent.set(0);
    s_micRise.set(0);
    s_micBehind.set(0);
    s_micToastAt = 0;
}

void micToggle(Uint32 now)
{
    MicController* mic = MicController::instance();
    mic->toggleMuted();
    play(mic->muted() ? "mic_off" : "mic_on");
    micShowMuted(mic->muted(), now);
}

void micPanelOpen(Uint32 now)
{
    ++s_micPanelGeneration;
    MicController* mic = MicController::instance();
    s_micHolding = false;
    s_micPanel = true;
    s_micHold.set(0);
    s_micPress.go(0, MIC_PRESS, now, QEasingCurve::OutCubic);
    s_micMorph.go(1, MIC_MORPH, now);
    s_micFill.go(1, MIC_FILL, now);
    s_micContent.go(1, MIC_CONTENT, now, QEasingCurve::Linear, MIC_CONTENT_DELAY);
    s_micRise.go(1, MIC_RISE, now, QEasingCurve::OutCubic, MIC_CONTENT_DELAY);
    s_micBehind.go(1, MIC_BEHIND, now, QEasingCurve::OutCubic);
    s_micBehindWanted = true;
    s_micRow = StreamPainter::MicRowVolume;
    for (int i = 0; i < StreamPainter::MicRows; i++) {
        s_micRowFocus[i].set(i == s_micRow ? 1 : 0);
    }
    s_micGain.set(mic->gain());
    s_micSwitchMain.set(mic->muted() ? 0 : 1);
    s_micSwitchListen.set(0);       // M'écouter repart toujours éteint
    s_micSwitchBadge.set(mic->badge() ? 1 : 0);
    mic->setMonitorContext(MicController::PanelContext);
    play("sheet_open");
    s_dirty = true;
}

void micPanelClose(Uint32 now)
{
    ++s_micPanelGeneration;
    MicController* mic = MicController::instance();
    const bool wasListening = mic->monitoring();
    mic->setMonitorContext(MicController::NoContext);
    s_micPanel = false;
    s_micMorph.go(0, MIC_MORPH, now);
    s_micFill.go(0, MIC_FILL, now);
    s_micContent.go(0, MIC_CLOSE_CONTENT, now);
    s_micRise.set(0);
    s_micBehind.go(0, MIC_BEHIND, now, QEasingCurve::OutCubic);
    s_micBehindImage = QImage();
    if (wasListening) {
        s_micStoppedListening = true;
        s_micToastAt = now + MIC_TOAST_DELAY;
    }
    play("sheet_close");
    s_dirty = true;
}

void micRowFocus(int next, Uint32 now)
{
    s_micRowFocus[s_micRow].go(0, MIC_ROW_FADE, now);
    s_micRowFocus[next].go(1, MIC_ROW_FADE, now);
    s_micRow = next;
    play("focus_tick");
    s_dirty = true;
}

void micSetGain(double gain, Uint32 now)
{
    MicController* mic = MicController::instance();
    const double before = mic->gain();
    mic->setGain(gain);
    if (mic->gain() == before) {
        play("nav_edge");
        return;
    }
    s_micGain.go(mic->gain(), MIC_GAIN_SLIDE, now, QEasingCurve::OutCubic);
    play("slider_tick");
    s_dirty = true;
}

// A sur une ligne du panneau.
void micRowActivate(Uint32 now)
{
    MicController* mic = MicController::instance();
    switch (s_micRow) {
    case StreamPainter::MicRowHeader:
        micToggle(now);
        break;
    case StreamPainter::MicRowListen: {
        const bool wanted = !mic->monitoring();
        mic->setMonitorContext(MicController::PanelContext);    // (revenu après une perte de focus)
        if (mic->setMonitoring(wanted) != wanted) {
            play("deny");       // micro coupé : le backend refuse
            return;
        }
        s_micSwitchListen.go(wanted ? 1 : 0, MIC_SWITCH, now, QEasingCurve::OutBack);
        play(wanted ? "toggle_on" : "toggle_off");
        break;
    }
    case StreamPainter::MicRowBadge:
        mic->setBadge(!mic->badge());
        s_micSwitchBadge.go(mic->badge() ? 1 : 0, MIC_SWITCH, now, QEasingCurve::OutBack);
        play(mic->badge() ? "toggle_on" : "toggle_off");
        break;
    default:
        play("slider_limit");   // ◀ ▶ le règlent
        break;
    }
    s_dirty = true;
}

// Une direction dans le panneau : les lignes, sans boucle ; ◀ ▶ sur le volume.
bool micMove(int direction, Uint32 now)
{
    if (direction >= 2) {
        if (s_micRow != StreamPainter::MicRowVolume) {
            play("nav_edge");
            return false;
        }
        micSetGain(MicController::instance()->gain() + (direction == 3 ? 0.05 : -0.05), now);
        return true;
    }
    const int next = s_micRow + (direction == 0 ? -1 : 1);
    if (next < 0 || next >= StreamPainter::MicRows) {
        play("nav_edge");
        return false;
    }
    micRowFocus(next, now);
    return true;
}

void micHoldStart(Uint32 now)
{
    s_micHolding = true;
    s_micHold.set(0);
    s_micHold.go(1, MIC_HOLD, now);
    s_micPress.go(1, MIC_PRESS, now, QEasingCurve::OutCubic);
    play("hold_fill");
    s_dirty = true;
}

// Lâché avant 500 ms : c'est un appui simple. La tuile revient, le micro bascule.
void micHoldRelease(Uint32 now)
{
    s_micHolding = false;
    s_micHold.set(0);
    s_micPress.go(0, MIC_PRESS, now, QEasingCurve::OutCubic);
    if (s_audio != 0) {
        SDL_ClearQueuedAudio(s_audio);
    }
    MicController* mic = MicController::instance();
    if (mic->hostReceiving() == MicController::ReceivingFailed) {
        mic->retry();       // E4 : « Réessayez depuis le menu en jeu »
        play("select");
        return;
    }
    micToggle(now);
}

// --- Tuile Volume et mixeur (docs/design/mixer/SPEC.md §1, §3, §4). s_lock tenu. ---

int setValue(int tile, int wanted, bool dragged);
void swapSub(int tile, const QString& from);

Anim& mixerFocusAnim(int index)
{
    return index < s_mixerApps.size() ? s_mixerApps[index].focus : s_mixerConsoleFocus;
}

// Plus de 5 applis : la fenêtre suit le focus ; sur la Console, elle montre les dernières.
void mixerFollow(Uint32 now)
{
    const int n = s_mixerApps.size();
    int target = qRound(s_mixerOffset.to);
    if (s_mixerFocus >= n) {
        target = n - MIXER_VISIBLE;
    }
    else if (s_mixerFocus < target) {
        target = s_mixerFocus;
    }
    else if (s_mixerFocus >= target + MIXER_VISIBLE) {
        target = s_mixerFocus - MIXER_VISIBLE + 1;
    }
    target = qBound(0, target, qMax(0, n - MIXER_VISIBLE));
    if (target != s_mixerOffset.to) {
        s_mixerOffset.go(target, MIXER_FOCUS, now, MIXER_FOCUS_CURVE);
    }
}

void mixerFocusOn(int next, Uint32 now)
{
    mixerFocusAnim(s_mixerFocus).go(0, MIXER_FOCUS, now, MIXER_FOCUS_CURVE);
    s_mixerFocus = next;
    mixerFocusAnim(next).go(1, MIXER_FOCUS, now, MIXER_FOCUS_CURVE);
    mixerFollow(now);
    play("focus_tick");
    s_dirty = true;
}

// La liste du PC a changé : les faders gardent leurs animations (par id), les nouveaux entrent
// (« pop ») ; le focus reste sur la même appli, ou passe à sa voisine si elle est partie.
void mixerSync(Uint32 now)
{
    const AudioMixerClient::Snapshot snapshot = AudioMixerClient::instance()->snapshot();
    if (snapshot.revision == s_mixerRevision && snapshot.status == s_mixerStatus) {
        return;
    }
    s_mixerRevision = snapshot.revision;
    s_mixerStatus = snapshot.status;
    QVector<AudioMixerClient::App> apps = snapshot.apps;
    // Le jeu en tête, les sons système en dernier (le PC le fait déjà ; un ancien, non).
    std::stable_partition(apps.begin(), apps.end(), [](const AudioMixerClient::App& app) { return app.game; });
    std::stable_partition(apps.begin(), apps.end(),
                          [](const AudioMixerClient::App& app) { return app.id != QLatin1String("system"); });
    const int oldCount = s_mixerApps.size();
    const QString focusId = s_mixerFocus < oldCount ? s_mixerApps[s_mixerFocus].app.id : QString();
    QVector<MixerItem> items;
    for (const AudioMixerClient::App& app : apps) {
        MixerItem item;
        const auto found = std::find_if(s_mixerApps.cbegin(), s_mixerApps.cend(),
                                        [&](const MixerItem& old) { return old.app.id == app.id; });
        if (found != s_mixerApps.cend()) {
            item = *found;
            if (qAbs(item.value.to - app.volume) > 0.001) {
                item.value.go(app.volume, MIXER_VALUE, now, MIXER_VALUE_CURVE);   // changé sur le PC
            }
        }
        else {
            item.value.set(app.volume);
            item.focus.set(0);
            item.pop.set(0);
            item.pop.go(1, s_reducedMotion ? MIXER_REDUCED : MIXER_POP, now,
                        s_reducedMotion ? QEasingCurve() : MIXER_POP_CURVE);
        }
        item.app = app;
        items.append(item);
    }
    s_mixerApps = items;
    const int count = s_mixerApps.size();
    int focus = count;
    if (!focusId.isEmpty()) {
        focus = count;
        for (int i = 0; i < count; i++) {
            if (s_mixerApps[i].app.id == focusId) {
                focus = i;
            }
        }
        if (focus == count && count > 0) {
            focus = qMin(s_mixerFocus, count - 1);   // partie : sa voisine
        }
    }
    s_mixerFocus = focus;
    for (int i = 0; i <= count; i++) {
        Anim& anim = mixerFocusAnim(i);
        const double target = i == focus ? 1 : 0;
        if (anim.to != target) {
            anim.go(target, MIXER_FOCUS, now, MIXER_FOCUS_CURVE);
        }
    }
    mixerFollow(now);
    s_dirty = true;
}

// Une appli à `wanted` % : l'écran change tout de suite, le client envoie au PC.
bool mixerSetApp(int index, int wanted, bool dragged, Uint32 now)
{
    MixerItem& item = s_mixerApps[index];
    const int current = qRound(item.app.volume * 100);
    const int next = qBound(0, wanted, 100);
    const bool unmute = item.app.muted && next > current;   // ▲ sur une appli coupée la réactive
    if (next == current && !unmute) {
        if (!dragged) {
            play("volume_limit");
        }
        return false;
    }
    item.app.volume = next / 100.0;
    if (dragged) {
        item.value.set(item.app.volume);
    }
    else {
        item.value.go(item.app.volume, MIXER_VALUE, now, MIXER_VALUE_CURVE);
    }
    AudioMixerClient* client = AudioMixerClient::instance();
    client->setVolume(item.app.id, item.app.volume);
    if (unmute) {
        item.app.muted = false;
        client->setMuted(item.app.id, false);
    }
    play("volume_tick");
    s_dirty = true;
    return true;
}

// Une direction dans le mixeur : ◀ ▶ le focus, sans boucle ; ▲ ▼ le volume, par pas de 5 %.
// Le volume de la Console à appliquer hors du verrou va dans `value`.
bool mixerMove(int direction, int* value, Uint32 now)
{
    const int count = s_mixerApps.size();
    if (direction >= 2) {
        const int next = s_mixerFocus + (direction == 2 ? -1 : 1);
        if (next < 0 || next > count) {
            play("nav_edge");
            return false;
        }
        mixerFocusOn(next, now);
        return true;
    }
    const int current = s_mixerFocus < count ? qRound(s_mixerApps[s_mixerFocus].app.volume * 100) : s_volume;
    if (current < 0) {
        play("nav_edge");
        return false;
    }
    const int floor = current / VALUE_STEP * VALUE_STEP;
    const int wanted = direction == 0 ? floor + VALUE_STEP : (current == floor ? floor - VALUE_STEP : floor);
    if (s_mixerFocus >= count) {
        *value = setValue(VOLUME, wanted, false);   // la Console : comme la tuile Volume
        return *value >= 0;
    }
    return mixerSetApp(s_mixerFocus, wanted, false, now);
}

// A dans le mixeur : coupe ou réactive l'élément en focus. Renvoie la coupure de la console à
// poser hors du verrou (-1 : aucune).
int mixerToggle(Uint32 now)
{
    Q_UNUSED(now)
    bool muted;
    if (s_mixerFocus >= s_mixerApps.size()) {
        if (s_volume < 0) {
            play("deny");
            return -1;
        }
        muted = s_consoleMuted = !s_consoleMuted;
    }
    else {
        MixerItem& item = s_mixerApps[s_mixerFocus];
        muted = item.app.muted = !item.app.muted;
        AudioMixerClient::instance()->setMuted(item.app.id, muted);
    }
    play(muted ? "toggle_off" : "toggle_on");
    s_dirty = true;
    return s_mixerFocus >= s_mixerApps.size() ? int(muted) : -1;
}

void mixerOpen(Uint32 now)
{
    ++s_mixerGeneration;
    s_volumeHolding = false;
    s_pointerVolumeHold = false;
    s_volumeHold.set(1);    // la tuile reste grossie sous la plongée
    s_volumePress.set(1);
    s_mixer = s_mixerShown = true;
    s_mixerDrag = false;
    s_mixerApps.clear();
    s_mixerRevision = 0;
    s_mixerStatus = AudioMixerClient::Idle;
    s_mixerFocus = 0;       // la Console (pas encore d'applis)
    s_mixerConsoleFocus.set(1);
    s_mixerOffset.set(0);
    if (s_reducedMotion) {
        s_mixerCcScale.set(1);
        s_mixerCcBlur.set(0);
        s_mixerCcOpacity.set(1);
        s_mixerCcOpacity.go(0, MIXER_REDUCED, now);
        s_mixerScale.set(1);
        s_mixerBlur.set(0);
        s_mixerOpacity.set(0);
        s_mixerOpacity.go(1, MIXER_REDUCED, now);
    }
    else {
        s_mixerCcScale.set(1 + MIXER_HOLD_SCALE);
        s_mixerCcScale.go(MIXER_DIVE_SCALE, MIXER_MORPH, now, MIXER_MORPH_CURVE);
        s_mixerCcBlur.set(0);
        s_mixerCcBlur.go(1, 300, now, QEasingCurve::OutCubic);
        s_mixerCcOpacity.set(1);
        s_mixerCcOpacity.go(0, 260, now, QEasingCurve::Linear, 40);
        s_mixerScale.set(MIXER_FROM_SCALE);
        s_mixerScale.go(1, MIXER_MORPH, now, MIXER_MORPH_CURVE, 70);
        s_mixerBlur.set(1);
        s_mixerBlur.go(0, 320, now, QEasingCurve::OutCubic, 70);
        s_mixerOpacity.set(0);
        s_mixerOpacity.go(1, 260, now, QEasingCurve::Linear, 70);
    }
    s_mixerBakeWanted = true;
    AudioMixerClient::instance()->open();
    mixerSync(now);
    play("mixer_open");
    s_dirty = true;
}

// Retour au centre de contrôle (`toMenu`), ou le menu entier se ferme (Home) : le mixeur s'efface.
void mixerClose(Uint32 now, bool toMenu)
{
    ++s_mixerGeneration;
    s_mixer = false;
    s_mixerDrag = false;
    AudioMixerClient::instance()->close();
    s_volumeHold.set(0);
    s_volumePress.set(0);
    if (!toMenu) {
        s_mixerOpacity.go(0, MIXER_REDUCED, now);
        s_dirty = true;
        return;
    }
    if (s_reducedMotion) {
        s_mixerCcScale.set(1);
        s_mixerCcBlur.set(0);
        s_mixerCcOpacity.go(1, MIXER_REDUCED, now);
        s_mixerScale.set(1);
        s_mixerBlur.set(0);
        s_mixerOpacity.go(0, MIXER_REDUCED, now);
    }
    else {
        s_mixerCcScale.go(1, MIXER_DISMISS, now, MIXER_DISMISS_CURVE);
        s_mixerCcBlur.go(0, 320, now, QEasingCurve::OutCubic, 60);
        s_mixerCcOpacity.go(1, 300, now, QEasingCurve::Linear, 60);
        s_mixerScale.go(MIXER_FROM_SCALE, 240, now, bezier(0.4, 0, 1, 1));
        s_mixerBlur.go(1, 200, now);
        s_mixerOpacity.go(0, 200, now);
    }
    s_mixerBakeWanted = true;   // le centre de contrôle tel qu'il est maintenant
    play("mixer_close");
    s_dirty = true;
}

// Plus de mixeur ni de plongée (ouverture du menu, fin du flux).
void mixerReset()
{
    if (s_mixer) {
        AudioMixerClient::instance()->close();
    }
    ++s_mixerGeneration;
    s_mixer = s_mixerShown = s_mixerDrag = s_mixerBakeWanted = s_pointerVolumeHold = false;
    s_mixerApps.clear();
    s_mixerCcSharp = s_mixerCcBlurred = s_mixerSharp = s_mixerBlurred = QImage();
    s_volumeHolding = false;
    s_volumeHold.set(0);
    s_volumePress.set(0);
    for (Anim* anim : { &s_mixerCcScale, &s_mixerCcBlur, &s_mixerCcOpacity, &s_mixerScale, &s_mixerBlur, &s_mixerOpacity }) {
        anim->set(anim == &s_mixerCcBlur || anim == &s_mixerOpacity ? 0 : 1);
    }
}

void volumeHoldStart(Uint32 now)
{
    s_volumeHolding = true;
    s_volumeHold.set(0);
    s_volumeHold.go(1, VOLUME_HOLD, now);
    s_volumePress.go(1, VOLUME_PRESS, now, QEasingCurve::OutCubic);
    play("hold_fill");
    s_dirty = true;
}

void volumeHoldCancel(Uint32 now)
{
    s_volumeHolding = false;
    s_volumeHold.go(0, VOLUME_HOLD_DRAIN, now, QEasingCurve::OutCubic);
    s_volumePress.go(0, VOLUME_PRESS, now, QEasingCurve::OutCubic);
    if (s_audio != 0) {
        SDL_ClearQueuedAudio(s_audio);   // le son de l'appui s'arrête avec lui
    }
    s_dirty = true;
}

// Lâché avant 500 ms : un appui simple, le son de la console se coupe ou revient. Renvoie la
// coupure à poser hors du verrou.
int volumeHoldRelease(Uint32 now)
{
    volumeHoldCancel(now);
    const QString from = s_consoleMuted ? Text::tr("Coupé") : percent(s_volume);
    s_consoleMuted = !s_consoleMuted;
    swapSub(VOLUME, from);
    play(s_consoleMuted ? "toggle_off" : "toggle_on");
    return int(s_consoleMuted);
}

// Fil du minuteur, à chaque tour.
void mixerStep(Uint32 now)
{
    if (s_volumeHolding && s_volumeHold.at(now) >= 1) {
        mixerOpen(now);
    }
    if (s_mixer) {
        mixerSync(now);
        for (const MixerItem& item : s_mixerApps) {
            if (item.app.active && !item.app.muted) {
                s_dirty = true;     // les barres « joue du son »
            }
        }
    }
    else if (s_mixerShown && s_open) {     // (menu qui se ferme : le centre de contrôle reste caché)
        bool moving = false;
        for (const Anim* anim : { &s_mixerCcScale, &s_mixerCcBlur, &s_mixerCcOpacity, &s_mixerScale, &s_mixerBlur, &s_mixerOpacity }) {
            moving = moving || anim->running(now);
        }
        if (!moving) {
            mixerReset();           // revenu : le centre de contrôle se redessine en direct
            s_dirty = true;
        }
    }
}

// La coupure du son de la console (SystemStatus, hors du verrou ; comme applySetting).
void applyMute(int muted)
{
    if (muted < 0 || s_system == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(s_system, "setMuted", Qt::DirectConnection, Q_ARG(bool, muted != 0));
}

// Fil du minuteur, à chaque tour.
void micStep(Uint32 now)
{
    MicController* mic = MicController::instance();
    if (s_micHolding && s_micHold.at(now) >= 1) {
        micPanelOpen(now);
    }
    if (s_micBehindWanted) {
        return;
    }
    if (s_open && mic->muted() != s_micSeenMuted) {
        micShowMuted(mic->muted(), now);    // une touche du système
    }
    if (mic->monitoring() && SDL_GetKeyboardFocus() == nullptr) {
        mic->setMonitorContext(MicController::NoContext);   // l'application a perdu le focus
    }
    if (s_micPanel && !mic->monitoring() && s_micSwitchListen.to > 0) {
        s_micSwitchListen.go(0, MIC_SWITCH, now, QEasingCurve::OutBack);
    }
    if (s_micPanel) {
        s_dirty = true;     // le vu-mètre
    }
    else if (micWatched() && !mic->muted()) {
        (s_open ? s_barsDirty : s_dirty) = true;    // les barres de la tuile, de l'île
    }
}

QString micHost()
{
    return s_host.isEmpty() ? Text::tr("le PC") : s_host;
}

// --- Micro par-dessus le jeu (SPEC §2, §3, §4) : tout passe par ce minuteur, Qt étant suspendu. ---

// Une île paraît ; ouverte, elle change de contenu sans se refermer.
void micShowIsland(const StreamPainter::MicIsland& island, Uint32 hold, Uint32 now)
{
    MicController* mic = MicController::instance();
    const bool opened = s_islandOpen.at(now) >= 1;
    s_micIsland = island;
    if (!opened) {
        s_islandOpen.go(1, MIC_ISLAND_MOVE, now);
    }
    else {
        s_islandBounce.set(0);
        s_islandBounce.go(1, MIC_ISLAND_BOUNCE, now, QEasingCurve::SineCurve);
    }
    s_islandContent.set(0);
    s_islandContent.go(1, MIC_ISLAND_CONTENT, now, QEasingCurve::Linear, opened ? 0 : MIC_ISLAND_CONTENT_DELAY);
    s_islandSlash.set(0);
    if (island.icon == StreamPainter::MicIsland::MicMuted) {
        s_islandSlash.go(1, MIC_ISLAND_SLASH, now, QEasingCurve::OutCubic, MIC_ISLAND_SLASH_DELAY);
    }
    s_islandPop.set(0);
    if (island.accent) {
        s_islandPop.go(1, MIC_ISLAND_POP, now, QEasingCurve::SineCurve, MIC_ISLAND_CONTENT_DELAY);
    }
    s_islandCloseAt = now + hold;
    mic->setObserved(island.bars);
    s_micReminderAt = 0;
    requestRender();
}

void micShowMuteIsland(bool muted, Uint32 now)
{
    using Island = StreamPainter::MicIsland;
    Island island;
    island.wide = true;
    island.icon = muted ? Island::MicMuted : Island::Mic;
    island.accent = !muted;
    island.bars = !muted;
    island.title = muted ? Text::tr("Micro coupé") : Text::tr("Micro activé");
    if (enabled(MIC)) {     // comme à l'accueil : le PC n'est nommé que s'il reçoit le micro
        island.sub = muted ? Text::tr("%1 ne vous entend plus").arg(micHost()) : Text::tr("%1 vous entend").arg(micHost());
    }
    micShowIsland(island, MIC_ISLAND_HOLD, now);
}

// La pastille : tant que le micro est coupé, si le réglage le veut. Elle attend la fin de l'île.
void micUpdateBadge(Uint32 now)
{
    MicController* mic = MicController::instance();
    const bool wanted = mic->muted() && mic->badge() && !s_open && mic->available() && mic->sending();
    const bool shown = s_micBadge.to > 0 && s_micBadgeOut.to < 1;
    if (wanted && !shown && s_islandOpen.to <= 0 && !s_islandOpen.running(now)) {
        s_micBadgeOut.set(0);
        s_micBadge.set(0);
        s_micBadge.go(1, MIC_BADGE_IN, now, QEasingCurve::Linear, MIC_BADGE_DELAY);
        requestRender();
    }
    else if (!wanted && shown) {
        s_micBadgeOut.go(1, MIC_BADGE_OUT, now);
        requestRender();
    }
}

// Tous les dixièmes de seconde pendant le jeu : la touche du système, la voix, le casque, le PC.
// Gel du flux : au bout de FREEZE_MS sans image, la carte « Connexion interrompue » sur la
// dernière image floutée, jusqu'au retour des images. La carte de la manette, déjà posée,
// garde la place. s_lock tenu.
void setFrozen(bool frozen, Uint32 now)
{
    if (frozen == s_frozen || (frozen && s_paused)) {
        return;
    }
    s_frozen = frozen;
    if (frozen) {
        play("network_unstable");
        s_cardNetwork = true;
        s_pauseImage = QImage();
        s_pauseBack.set(0);
        s_pauseShow.go(1, PAUSE_IN, now, QEasingCurve::Linear, 150);
        s_pauseBackdrop.go(1, PAUSE_IN, now);
        s_wantPauseFrame = true;
    }
    else {
        s_pauseShow.go(0, PAUSE_OUT, now);
        s_pauseBackdrop.go(0, PAUSE_OUT, now, QEasingCurve::Linear, 200);
    }
    requestRender();
}

// Le bouton micro, sans ouvrir le menu (touche du clavier, manette) : coupe ou rouvre. micWatchTick
// (micStep, menu ouvert) voit le changement et le montre, comme pour une touche du système.
// Sans s_lock : SDL appelle micKeyWatch et micPadWatch sous son propre verrou.
void micButton()
{
    if (Session::get() != nullptr) {
        MicController::instance()->toggleMuted();
    }
}

#ifdef Q_OS_LINUX
// La touche micro du clavier. Pendant le flux, Moonlight prend tout le clavier : le bureau ne la voit
// pas (aucune double bascule), /dev/input est fermé à un utilisateur normal, et SDL2 la livre sans
// code (scancode 0). Mais sdl2-compat tourne sur SDL3, dont l'événement garde le code du noyau.
// ponytail: avec un vrai SDL2, rien ; il faudrait alors ouvrir /dev/input (règle udev de l'image).
struct Sdl3KeyEvent {       // SDL_KeyboardEvent de SDL3 (ABI figée depuis 3.2)
    Uint32 type, reserved;
    Uint64 timestamp;
    Uint32 windowID, which;
    int scancode;
    Uint32 key;
    Uint16 mod, raw;
    bool down, repeat;
};
const Uint32 SDL3_KEY_DOWN = 0x300;
const Uint16 MIC_KEY = 248;             // KEY_MICMUTE (linux/input-event-codes.h)

bool SDLCALL micKeyWatch(void*, Sdl3KeyEvent* event)
{
    if (event->type == SDL3_KEY_DOWN && event->raw == MIC_KEY && !event->repeat) {
        micButton();
    }
    return true;
}
#endif

// Le bouton MISC1 est le micro sur une DualSense ou une Luna, Partager / Capture ailleurs. La couture
// (StreamMenu::screenshot) ne dit pas quelle manette l'a envoyé ; l'événement, si : le micro ne bascule
// qu'ici, sur la manette même. Deviner pourrait le rouvrir à l'insu du joueur.
std::atomic<int> s_micPresses { 0 };    // appuis pris pour le micro, que screenshot() doit sauter

int SDLCALL micPadWatch(void*, SDL_Event* event)
{
    if (event->type != SDL_CONTROLLERBUTTONDOWN || event->cbutton.button != SDL_CONTROLLER_BUTTON_MISC1
            || Session::get() == nullptr) {
        return 0;
    }
    const SDL_GameControllerType type =
        SDL_GameControllerGetType(SDL_GameControllerFromInstanceID(event->cbutton.which));
    if (type == SDL_CONTROLLER_TYPE_PS5 || type == SDL_CONTROLLER_TYPE_AMAZON_LUNA) {
        ++s_micPresses;
        micButton();
    }
    return 0;
}

// Retirer puis ajouter : SDL oublie ses observateurs d'un flux à l'autre, ou pas.
void watchMicButtons()
{
    s_micPresses = 0;
    SDL_DelEventWatch(micPadWatch, nullptr);
    SDL_AddEventWatch(micPadWatch, nullptr);
#ifdef Q_OS_LINUX
    const char* driver = SDL_GetCurrentVideoDriver();
    void* sdl3 = dlopen("libSDL3.so.0", RTLD_LAZY | RTLD_NOLOAD);   // seulement s'il est déjà chargé
    if (sdl3 == nullptr) {
        return;
    }
    using Watch = void (SDLCALL*)(bool (SDLCALL*)(void*, Sdl3KeyEvent*), void*);
    const auto add = reinterpret_cast<Watch>(dlsym(sdl3, "SDL_AddEventWatch"));
    const auto remove = reinterpret_cast<Watch>(dlsym(sdl3, "SDL_RemoveEventWatch"));
    // (X11 décale les codes de 8 et s'arrête à 255 : la touche n'y passe pas)
    if (add != nullptr && remove != nullptr && qstrcmp(driver, "x11") != 0) {
        remove(micKeyWatch, nullptr);
        add(micKeyWatch, nullptr);
    }
    dlclose(sdl3);
#endif
}

Uint32 micWatchTick(Uint32, void* param)
{
    static quintptr watched = 0;        // (fil des minuteurs SDL seulement)
    if (watched != reinterpret_cast<quintptr>(param)) {
        watched = reinterpret_cast<quintptr>(param);
        watchMicButtons();              // une fois par flux, avant s_lock (l'ordre des verrous de SDL)
    }
    QMutexLocker locker(&s_lock);
    if (reinterpret_cast<quintptr>(param) != s_micWatchGen) {
        return 0;
    }
    if (Session::get() == nullptr || Session::get() != s_session) {
        s_micWatch = 0;
        return 0;
    }
    using Island = StreamPainter::MicIsland;
    MicController* mic = MicController::instance();
    const Uint32 now = SDL_GetTicks();

    if (s_islandCloseAt != 0 && (Sint32)(now - s_islandCloseAt) >= 0) {
        s_islandCloseAt = 0;
        s_islandContent.go(0, MIC_ISLAND_CONTENT_OUT, now);
        s_islandOpen.go(0, MIC_ISLAND_MOVE, now);
        if (!s_open) {
            mic->setObserved(false);
        }
        requestRender();
    }
    micUpdateBadge(now);
    // Flux rétabli : dès ses premières images (sous le rideau du lancement, quand il se lève).
    if (s_restored && s_readySoundPending && s_fadedIn && !s_launchWanted && !s_launchWait && s_leaving.isEmpty()) {
        playReady();
    }
    // (signé : une image peut arriver entre `now` et cette lecture)
    setFrozen(s_fadedIn && s_leaving.isEmpty() && (Sint32)(now - s_lastFrameTicks) >= FREEZE_MS, now);

    if (s_open) {
        // Le menu montre déjà tout (SPEC §5.3) ; à sa fermeture, on repart de là.
        s_micSeenHeadset = mic->headset();
        s_micSeenReceiving = mic->hostReceiving();
        mic->takeVoiceWhileMuted();
        return MIC_WATCH_MS;
    }
    if (!s_leaving.isEmpty()) {
        return MIC_WATCH_MS;
    }

    if (mic->muted() != s_micSeenMuted) {
        s_micSeenMuted = mic->muted();
        play(s_micSeenMuted ? "mic_off" : "mic_on");
        micShowMuteIsland(s_micSeenMuted, now);
        if (!s_micSeenMuted) {
            micUpdateBadge(now);    // la pastille part quand l'île s'ouvre
        }
    }
    if (mic->takeVoiceWhileMuted() && mic->muted()) {
        Island island;
        island.icon = Island::MicMuted;
        island.title = Text::tr("Vous parlez ? Votre micro est coupé.");
        island.sub = Text::tr("%1 ne vous entend pas.").arg(micHost());
        island.chip = Text::tr("Activer");
        play("notification");
        micShowIsland(island, MIC_ALERT_HOLD, now);
    }
    if (mic->headset() != s_micSeenHeadset) {
        s_micSeenHeadset = mic->headset();
        Island island;
        island.icon = Island::Headset;
        island.title = s_micSeenHeadset ? Text::tr("Micro du casque") : Text::tr("Micro de la console");
        island.sub = s_micSeenHeadset ? Text::tr("Casque branché · le son et le micro passent par le casque")
                                      : Text::tr("Casque débranché · le micro intégré reprend");
        micShowIsland(island, MIC_ALERT_HOLD, now);
    }
    if (mic->hostReceiving() != s_micSeenReceiving) {
        s_micSeenReceiving = mic->hostReceiving();
        if (s_micSeenReceiving == MicController::ReceivingFailed) {
            s_micWasFailed = true;
            Island island;
            island.icon = Island::MicFailed;
            island.title = Text::tr("%1 ne reçoit pas le micro").arg(micHost());
            island.sub = Text::tr("Le jeu continue sans micro. Réessayez depuis le menu en jeu.");
            micShowIsland(island, MIC_ALERT_HOLD, now);
        }
        else if (s_micSeenReceiving == MicController::ReceivingOk && s_micWasFailed) {
            s_micWasFailed = false;
            Island island;
            island.accent = true;
            island.bars = true;
            island.title = Text::tr("Micro rétabli");
            island.sub = Text::tr("%1 vous entend à nouveau").arg(micHost());
            micShowIsland(island, MIC_ALERT_HOLD, now);
        }
    }
    // Le jeu reprend, micro coupé : une fois par reprise, si aucune île n'occupe la place.
    if (s_micReminderDue && s_fadedIn) {
        s_micReminderDue = false;
        if (mic->muted() && mic->available() && mic->sending() && s_islandOpen.to <= 0) {
            s_micReminderAt = now;
            requestRender();
        }
    }
    return MIC_WATCH_MS;
}

// Le flux en cours ; un nouveau flux repart menu fermé. s_lock tenu.
void attach()
{
    Session* session = Session::get();
    if (session != s_session) {
        s_session = session;
        s_open = false;
        s_veil.set(0);
        MicController* mic = MicController::instance();
        s_micSeenMuted = mic->muted();
        s_micSeenHeadset = mic->headset();
        s_micSeenReceiving = mic->hostReceiving();
        s_micWasFailed = false;
        s_micReminderDue = true;
        s_micReminderAt = 0;
        s_islandOpen.set(0);
        s_islandCloseAt = 0;
        s_micBadge.set(0);
        s_micBadgeOut.set(0);
        ++s_micWatchGen;
        if (s_micWatch != 0) {
            SDL_RemoveTimer(s_micWatch);
        }
        s_micWatch = session != nullptr ? SDL_AddTimer(MIC_WATCH_MS, micWatchTick, reinterpret_cast<void*>(s_micWatchGen)) : 0;
    }
}

// Batterie de la console (en-tête, carte d'alimentation) : relue à chaque ouverture. Fil
// principal (celui du flux ; Qt y est suspendu, SystemStatus se lit directement).
void readBattery()
{
    if (s_system == nullptr) {
        return;
    }
    s_battery = s_system->property("batteryPercent").toInt();
    const int minutes = s_system->property("batteryDetails").toMap().value(QStringLiteral("minutes"), -1).toInt();
    const bool charging = s_system->property("charging").toBool();
    s_batteryShort = minutes <= 0 || charging ? QString()
                   : minutes < 60 ? Text::tr("%1 min").arg(minutes)
                   : Text::tr("%1 h %2").arg(minutes / 60).arg(minutes % 60, 2, 10, QLatin1Char('0'));
    s_batteryLife = s_batteryShort.isEmpty() ? QString() : Text::tr("environ %1").arg(s_batteryShort);
}

void openMenu()
{
    const Uint32 now = SDL_GetTicks();
    // Le menu ne se dessine pas sous le rideau : il prend sa place, sur l'image du jeu et non sur le
    // bureau du PC ; closeMenu le remet.
    s_waitUnderMenu = s_launchWait;
    s_launchWait = false;
    s_open = true;
    s_focus = RESUME;
    s_shotSub.clear();
    resetHold();
    s_armed = false;
    s_stickX = s_stickY = 0;
    s_repeatKey = 0;
    s_leaving.clear();
    s_powerOpen = false;
    s_powerMix.set(0);
    s_curtain.set(0);
    s_screen = screenSize();
    readBattery();
    mixerReset();
    if (s_system != nullptr) {
        s_consoleMuted = s_system->property("muted").toBool();
    }
    if (s_waitUnderMenu) {
        if (s_launchImage.size() != s_screen) {
            s_launchImage = StreamPainter::launchImage(s_launchSource, s_screen);
        }
        s_launchShow.set(0);
        s_backdrop = s_launchImage;
        if (s_backdrop.isNull()) {
            s_backdrop = QImage(s_screen, QImage::Format_ARGB32_Premultiplied);
            s_backdrop.fill(Qt::black);
        }
        s_blurMix.set(1);
        s_veil.set(1);
    }
    else {
        s_wantFrame = true;   // l'image floutée remplacera le voile (offerFrame)
        if (s_backdrop.isNull()) {
            s_blurMix.set(0);
        }
    }
    s_closing.set(0);
    s_openMs.set(s_reducedMotion ? ENTRY_TOTAL : 0);
    if (!s_reducedMotion) {
        s_openMs.go(ENTRY_TOTAL, ENTRY_TOTAL, now);
    }
    s_veil.go(1, SHEET_DIM_FADE, now);
    s_swap.set(1);
    s_swapTile = -1;
    resetHighlights(RESUME);
    micOpen();
    play("ingame_menu_open");
    requestRender();
}

void closeMenu(bool sound = true)
{
    const Uint32 now = SDL_GetTicks();
    micLeave();
    if (s_mixer) {
        mixerClose(now, false);     // Home : tout se ferme
    }
    s_micReminderDue = true;
    s_open = false;
    s_armed = false;
    s_repeatKey = 0;
    s_wantFrame = false;
    s_closing.go(1, CLOSE_MOVE, now, QEasingCurve::Linear);
    s_veil.go(0, SHEET_DIM_FADE, now);
    if (s_waitUnderMenu) {      // le jeu n'était pas là : sessionTick lève s'il est arrivé entre-temps
        s_waitUnderMenu = false;
        s_launchWait = true;
        s_curtain.set(1);
        s_launchShow.set(s_launchImage.isNull() && s_artOnly ? 0 : 1);
        s_backdrop = QImage();
    }
    if (s_powerOpen) {
        s_powerOpen = false;
        s_powerMix.go(0, POWER_OUT, now);
    }
    if (sound) {
        play("ingame_menu_close");
    }
    requestRender();
}

// Quitter le flux : un fondu au noir, puis finishLeave (hors du verrou) ; l'accueil
// fera la suite (ConsoleHome.returnedHome). Le menu ne répond plus entre-temps.
void beginLeave(const QString& action)
{
    if (s_sessionWatch) {
        s_sessionWatch = false;
        AudioMixerClient::instance()->watchLaunch(false);
    }
    micLeave();
    s_leaving = action;
    s_repeatKey = 0;
    s_wantFrame = false;
    s_curtain.go(1, CURTAIN_FADE, SDL_GetTicks());
    s_finishPending = true;
    requestRender();
}

// L'anneau passe à la tuile `next` (qui existe et n'est pas la tuile en focus).
void focusTile(int next)
{
    resetHold();
    if (s_micHolding) {
        s_micHolding = false;
        s_micHold.set(0);
        s_micPress.go(0, MIC_PRESS, SDL_GetTicks(), QEasingCurve::OutCubic);
    }
    if (s_volumeHolding) {
        volumeHoldCancel(SDL_GetTicks());
    }
    const Uint32 now = SDL_GetTicks();
    s_highlight[s_focus].go(0, TILE_FOCUS_FADE, now);
    s_highlight[next].go(1, TILE_FOCUS_FADE, now);
    s_focus = next;
    play("focus_tick");
    requestRender();
}

// Carte d'alimentation : le choix `next`.
void focusPower(int next)
{
    const Uint32 now = SDL_GetTicks();
    s_powerHighlight[s_powerFocus].go(0, TILE_FOCUS_FADE, now);
    s_powerHighlight[next].go(1, TILE_FOCUS_FADE, now);
    s_powerFocus = next;
    play("focus_tick");
    requestRender();
}

void openPower(bool open)
{
    const Uint32 now = SDL_GetTicks();
    s_powerOpen = open;
    if (open) {
        const QStringList keys = powerKeys();
        s_powerFocus = qMax(0, keys.indexOf(QStringLiteral("reboot")));
        s_powerHighlight = QVector<Anim>(keys.size());
        for (int i = 0; i < keys.size(); i++) {
            s_powerHighlight[i].set(i == s_powerFocus ? 1 : 0);
        }
    }
    s_powerMix.go(open ? 1 : 0, s_reducedMotion ? 200 : open ? POWER_IN : POWER_OUT, now);
    play(open ? "select" : "ingame_menu_close");
    requestRender();
}

void resetHold()
{
    if (s_holding && s_audio != 0) {
        SDL_ClearQueuedAudio(s_audio);   // le son de l'appui s'arrête avec lui
    }
    s_holding = false;
    s_pointerHold = false;
    s_hold.set(0);
    s_holdDone.set(0);
    s_holdDoneAt = 0;
}

// A (ou le clic) enfoncé sur la tuile à maintenir : elle se remplit.
void startHold()
{
    const Uint32 now = SDL_GetTicks();
    s_holding = true;
    s_hold.go(1, int((1 - s_hold.at(now)) * HOLD_DURATION), now);
    play("hold_fill");
    requestRender();
}

// Lâché avant la fin : elle se vide.
void releaseHold()
{
    if (!s_holding || s_holdDoneAt != 0) {
        return;
    }
    const Uint32 now = SDL_GetTicks();
    s_holding = false;
    s_pointerHold = false;
    s_hold.go(0, int(s_hold.at(now) * HOLD_DRAIN), now);
    if (s_audio != 0) {
        SDL_ClearQueuedAudio(s_audio);   // le son de l'appui s'arrête avec lui
    }
    requestRender();
}

// Fil du minuteur : pleine, la coche arrive ; puis le départ, comme un choix du menu. Le
// fondu et le retour de l'accueil se font sur le fil des événements : un SDL_QUIT l'y
// amène (interceptQuit).
void holdStep(Uint32 now)
{
    if (s_holding && s_holdDoneAt == 0 && s_hold.at(now) >= 1) {
        s_holdDoneAt = now;
        s_holdDone.go(1, HOLD_SWAP, now, QEasingCurve::OutCubic);
        play("hold_done");
    }
    if (s_holdDoneAt != 0 && s_leaving.isEmpty() && now - s_holdDoneAt >= (Uint32)HOLD_FINISH) {
        beginLeave(QStringLiteral("quit"));
        s_holding = false;
        s_pointerHold = false;
        s_holdDoneAt = 0;   // un seul départ : finishLeave vide s_leaving, il ne doit pas repartir
        StreamMenu::postStreamEnd(s_session);
    }
}

int setValue(int tile, int wanted, bool dragged);

// Une direction de la croix (0 haut, 1 bas, 2 gauche, 3 droite) : la tuile voisine (les
// indisponibles sont sautées), ou, sur un curseur, haut et bas le règlent ; dans la carte
// d'alimentation, gauche et droite. Renvoie le réglage à appliquer (-1 : aucun) dans `value`,
// et faux à un bord.
bool move(int direction, int* value)
{
    *value = -1;
    if (s_mixer) {
        return mixerMove(direction, value, SDL_GetTicks());
    }
    if (s_micPanel) {
        return micMove(direction, SDL_GetTicks());
    }
    if (s_powerOpen) {
        const int next = s_powerFocus + (direction == 2 ? -1 : direction == 3 ? 1 : 0);
        if (direction < 2 || next < 0 || next >= s_powerHighlight.size()) {
            play("nav_edge");
            return false;
        }
        focusPower(next);
        return true;
    }
    if (isSlider(s_focus) && direction < 2) {
        const int current = s_focus == VOLUME ? s_volume : s_brightness;
        const int floor = current / VALUE_STEP * VALUE_STEP;
        const int wanted = direction == 0 ? floor + VALUE_STEP : (current == floor ? floor - VALUE_STEP : floor);
        *value = setValue(s_focus, wanted, false);
        return *value >= 0;
    }
    int next = NEIGHBOURS[direction][s_focus];
    while (next >= 0 && !enabled(next)) {
        next = NEIGHBOURS[direction][next];
    }
    if (next < 0) {
        play("nav_edge");
        return false;
    }
    focusTile(next);
    return true;
}

// Croix ou stick enfoncés : une marche tout de suite, la suite par le minuteur.
int press(int direction)
{
    int value;
    s_repeatKey = move(direction, &value) ? direction + 1 : 0;
    s_repeats = 0;
    s_repeatAt = SDL_GetTicks() + REPEAT_DELAY;
    requestRender();   // le minuteur tourne tant que la direction est tenue
    return value;
}

void applySetting(int tile, int value);

// Fil du minuteur : la répétition s'arrête au bord (ou au bout d'un curseur).
void repeatStep(Uint32 now)
{
    int value;
    if (!s_open || !s_leaving.isEmpty() || !move(s_repeatKey - 1, &value)) {
        s_repeatKey = 0;
        return;
    }
    if (value >= 0) {
        applySetting(s_focus, value);
    }
    s_repeats++;
    s_repeatAt = now + qMax(REPEAT_MIN, REPEAT_INTERVAL - s_repeats * REPEAT_STEP);
}

// Une bannière en haut (MotionAlertes, MotionReseau) : elle arrive, reste BANNER_HOLD, repart.
// Une nouvelle remplace celle qui est là.
Uint32 hideBanner(Uint32, void* param)
{
    QMutexLocker locker(&s_lock);
    if (reinterpret_cast<quintptr>(param) != s_bannerGen) {
        return 0;
    }
    s_bannerTimer = 0;
    s_bannerOut.go(1, BANNER_OUT, SDL_GetTicks());
    requestRender();
    return 0;
}

void showBanner(StreamPainter::Banner::Icon icon, bool alert, bool accent, const QString& title, const QString& sub)
{
    s_bannerLive = false;
    const Uint32 now = SDL_GetTicks();
    s_banner.icon = icon;
    s_banner.alert = alert;
    s_banner.accent = accent;
    s_banner.title = title;
    s_banner.sub = sub;
    s_bannerIn.set(0);
    s_bannerIn.go(1, s_reducedMotion ? 200 : BANNER_IN, now);
    s_bannerOut.set(0);
    if (s_bannerTimer != 0) {
        SDL_RemoveTimer(s_bannerTimer);
    }
    s_bannerTimer = SDL_AddTimer(BANNER_HOLD, hideBanner, reinterpret_cast<void*>(++s_bannerGen));
    requestRender();
}

// Manette déconnectée : la carte paraît sur l'image du jeu floutée (offerFrame la prépare) ;
// revenue, « Manette reconnectée », puis tout s'efface.
Uint32 endPause(Uint32, void* param)
{
    QMutexLocker locker(&s_lock);
    if (reinterpret_cast<quintptr>(param) != s_pauseGen) {
        return 0;
    }
    const Uint32 now = SDL_GetTicks();
    s_pauseTimer = 0;
    s_paused = false;
    s_pauseShow.go(0, PAUSE_OUT, now);
    s_pauseBackdrop.go(0, PAUSE_OUT, now, QEasingCurve::Linear, 200);
    requestRender();
    return 0;
}

void padsChanged(int count)
{
    const Uint32 now = SDL_GetTicks();
    if (count == 0 && s_pads > 0 && !s_open) {
        play("controller_disconnected");
        s_paused = true;
        s_cardNetwork = false;
        s_pauseBack.set(0);
        s_pauseShow.go(1, PAUSE_IN, now, QEasingCurve::Linear, 150);
        s_pauseBackdrop.go(1, PAUSE_IN, now);
        s_wantPauseFrame = true;
        ++s_pauseGen;
        if (s_pauseTimer != 0) {
            SDL_RemoveTimer(s_pauseTimer);
            s_pauseTimer = 0;
        }
        requestRender();
    }
    else if (count > 0 && s_paused && s_pauseTimer == 0) {
        play("controller_connected");
        s_pauseBack.go(1, PAUSE_IN, now);
        s_pauseTimer = SDL_AddTimer(PAUSE_RESUME, endPause, reinterpret_cast<void*>(++s_pauseGen));
        requestRender();
    }
    s_pads = count;
}

// Volume : sans appui pendant HUD_HOLD, la capsule s'amincit, puis part.
Uint32 hudStep(Uint32, void* param)
{
    QMutexLocker locker(&s_lock);
    if (reinterpret_cast<quintptr>(param) != s_hudGen) {
        return 0;
    }
    const Uint32 now = SDL_GetTicks();
    if (s_hudExpand.to > 0) {
        s_hudExpand.go(0, HUD_COLLAPSE, now, QEasingCurve::OutCubic);
        s_hudTimer = SDL_AddTimer(HUD_LINGER, hudStep, reinterpret_cast<void*>(++s_hudGen));
    }
    else {
        s_hudTimer = 0;
        s_hudShow.go(0, HUD_HIDE, now, QEasingCurve::InCubic, 120);
    }
    requestRender();
    return 0;
}

// Un appui : la capsule paraît et s'épaissit ; en butée (`limit`), elle s'étire du côté poussé.
void hudPress(int direction, bool limit)
{
    const Uint32 now = SDL_GetTicks();
    if (s_hudShow.to < 1) {
        s_hudShow.go(1, s_reducedMotion ? 200 : HUD_SHOW, now);
    }
    if (s_hudExpand.to < 1) {
        s_hudExpand.go(1, s_reducedMotion ? 200 : HUD_EXPAND, now, QEasingCurve::Linear, s_reducedMotion ? 0 : 120);
    }
    if (limit && !s_reducedMotion) {
        s_hudBumpRight = direction > 0;
        s_hudBump.set(0);
        s_hudBump.go(1, HUD_BUMP, now);
    }
    if (s_hudTimer != 0) {
        SDL_RemoveTimer(s_hudTimer);
    }
    s_hudTimer = SDL_AddTimer(HUD_HOLD, hudStep, reinterpret_cast<void*>(++s_hudGen));
    requestRender();
}

// Capture d'écran (MotionCapture) : un flash, l'image se réduit en vignette en bas à gauche,
// l'étiquette paraît ; plus tard, la vignette part à gauche.
Uint32 endShot(Uint32, void* param)
{
    QMutexLocker locker(&s_lock);
    if (reinterpret_cast<quintptr>(param) != s_shotGen) {
        return 0;
    }
    const Uint32 now = SDL_GetTicks();
    s_shotTimer = 0;
    s_shotLabel.go(0, 200, now);
    s_shotOut.go(1, SHOT_OUT, now);
    requestRender();
    return 0;
}

void showShot(const QImage& image)
{
    const Uint32 now = SDL_GetTicks();
    play("capture");
    s_shotImage = image;
    s_shotTitle = Text::tr("Capture enregistrée");
    s_flash.set(1);
    s_flash.go(0, SHOT_FLASH, now, QEasingCurve::OutCubic, 80);
    s_shotFly.set(0);
    s_shotFly.go(1, SHOT_FLY, now, QEasingCurve::Linear, 150);
    s_shotLabel.set(0);
    s_shotLabel.go(1, 500, now, QEasingCurve::Linear, 500);
    s_shotOut.set(0);
    if (s_shotTimer != 0) {
        SDL_RemoveTimer(s_shotTimer);
    }
    s_shotTimer = SDL_AddTimer(SHOT_HOLD, endShot, reinterpret_cast<void*>(++s_shotGen));
    requestRender();
}

// Le sous-titre d'une tuile change : l'ancien sort, le nouveau entre (SwapBox).
void swapSub(int tile, const QString& from)
{
    const Uint32 now = SDL_GetTicks();
    s_swapTile = tile;
    s_swapFrom = from;
    s_swap.set(0);
    s_swap.go(1, SHEET_VALUE_SWAP, now);
    requestRender();
}

// Une capture d'écran : la prochaine image du jeu (ou la dernière, si le PC n'envoie rien),
// prise par le décodeur (captureIfWanted).
void requestShot()
{
    ++s_shotReqId;
    s_shotWanted = true;
    if (s_open) {
        const QString from = control().tiles[SHOT].sub;
        s_shotSub = Text::tr("Capture…");
        swapSub(SHOT, from);
    }
    s_repeat = true;
    LiWakeWaitForVideoFrame();
}

// Le volume ou la luminosité passe à `wanted` : le remplissage glisse, la valeur change (en
// glissant, sauf `dragged` : elle suit la souris). Le réglage lui-même (SystemStatus) se fait
// hors du verrou, par l'appelant : renvoie la valeur à poser, -1 sinon.
int setValue(int tile, int wanted, bool dragged)
{
    const bool volume = tile == VOLUME;
    int& value = volume ? s_volume : s_brightness;
    Anim& anim = volume ? s_volumeAnim : s_brightnessAnim;
    const int next = qBound(volume ? 0 : BRIGHTNESS_MIN, wanted, 100);
    if (next == value) {
        if (!dragged) {
            play(volume ? "volume_limit" : "slider_limit");
        }
        return -1;
    }
    const QString from = volume && s_consoleMuted ? Text::tr("Coupé") : percent(value);
    if (volume && next > value) {
        s_consoleMuted = false;     // toute hausse remet le son (SystemStatus.setVolume aussi)
    }
    value = next;
    if (dragged) {
        anim.set(next);
        s_swapTile = -1;
        requestRender();
    }
    else {
        anim.go(next, SLIDER_MOVE, SDL_GetTicks(), QEasingCurve::OutCubic);
        swapSub(tile, from);
    }
    play(volume ? "volume_tick" : "brightness_tick");
    return next;
}

// Boucle SDL ou minuteur : Qt est suspendu pendant le flux, SystemStatus s'appelle donc
// directement, depuis n'importe quel fil (ses commandes partent d'un fil à elles, CPP-04).
void applySetting(int tile, int value)
{
    if (value < 0 || s_system == nullptr || !isSlider(tile)) {
        return;
    }
    QMetaObject::invokeMethod(s_system, tile == VOLUME ? "setVolume" : "setBrightness",
                              Qt::DirectConnection, Q_ARG(int, value));
}

void back()
{
    if (s_mixer) {
        mixerClose(SDL_GetTicks(), true);   // le focus reste sur la tuile Volume
    }
    else if (s_micPanel) {
        micPanelClose(SDL_GetTicks());
    }
    else if (s_powerOpen) {
        openPower(false);
    }
    else {
        closeMenu();
    }
}

void switchStats()
{
    const Uint32 now = SDL_GetTicks();
    // Masquées → détaillées → compactes → masquées.
    const QString from = statsValue(s_stats);
    s_stats = (s_stats + 1) % 3;
    QSettings().setValue(STATS_SETTING, s_stats.load());
    if (s_open) {
        swapSub(STATS, from);
    }
    if (s_stats == StreamPainter::Stats::Detailed) {
        s_statsView = StreamPainter::Stats();   // elles apparaîtront avec les premiers chiffres
        s_statsView.total = -1;
        s_statsFade.set(0);
    }
    else if (s_stats == StreamPainter::Stats::Compact) {
        s_statsView.mode = StreamPainter::Stats::Compact;   // les mêmes chiffres, en pastille
    }
    else {
        s_statsFade.go(0, STATS_FADE, now);
    }
    requestRender();
}

void activate()
{
    if (s_micPanel) {
        micRowActivate(SDL_GetTicks());
        return;
    }
    if (s_powerOpen) {
        const QString key = powerKeys().value(s_powerFocus);
        if (!key.isEmpty()) {
            play("select");
            beginLeave(key);   // A suffit (MenuAlimentation)
        }
        return;
    }
    if (holdTile()) {
        return;   // elle se maintient (startHold)
    }
    switch (s_focus) {
    case RESUME:
        play("select");
        closeMenu(false);
        break;
    case STATS:
        play("focus_tick");
        switchStats();
        break;
    case SHOT:
        play("select");
        requestShot();
        break;
    case BRIGHTNESS:
    case VOLUME:
        play("slider_limit");   // haut / bas les règlent
        break;
    case HOME:
        play("select");
        beginLeave(QStringLiteral("home"));
        break;
    case SLEEP:
        play("select");
        beginLeave(QStringLiteral("suspend"));
        break;
    case POWER:
        openPower(true);
        break;
    }
}

// L'image décodée, copiée en mémoire si elle est sur le GPU et réduite `divisor` fois
// (au huitième pour le fond du menu : la moyenne des pixels, un premier flou ; 1 pour une
// capture d'écran). Nulle si le format ne s'y prête pas.
// ponytail: couleurs en BT.601 par défaut, sans HDR ; à régler si le fond tire.
QImage snapshot(const AVFrame* frame, int divisor)
{
    AVFrame* copy = nullptr;
    if (frame->hw_frames_ctx != nullptr) {
        copy = av_frame_alloc();
        if (copy == nullptr || av_hwframe_transfer_data(copy, frame, 0) < 0) {
            av_frame_free(&copy);
            return QImage();
        }
        frame = copy;
    }
    QImage image(qMax(1, frame->width / divisor), qMax(1, frame->height / divisor), QImage::Format_RGB32);
    SwsContext* context = sws_getContext(frame->width, frame->height, (AVPixelFormat)frame->format,
                                         image.width(), image.height(), AV_PIX_FMT_BGRA,   // = Format_RGB32
                                         divisor > 1 ? SWS_AREA : SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (context != nullptr) {
        uint8_t* const data[] = { image.bits() };
        const int linesize[] = { (int)image.bytesPerLine() };
        sws_scale(context, frame->data, frame->linesize, 0, frame->height, data, linesize);
        sws_freeContext(context);
    }
    av_frame_free(&copy);
    return context != nullptr ? image : QImage();
}

// La capture est enregistrée (ou pas) : la ligne du menu le dit, sinon un avis.
void shotDone(bool saved, quint64 streamGen, quint64 shotId)
{
    QMutexLocker locker(&s_lock);
    if (streamGen != s_streamGen || shotId != s_shotReqId) {
        return;
    }
    if (s_open) {
        const QString from = control().tiles[SHOT].sub;
        s_shotSub = saved ? Text::tr("Enregistrée") : Text::tr("Échec");
        swapSub(SHOT, from);
    }
    else if (!saved) {
        s_shotLabel.set(0);   // (l'étiquette « Capture enregistrée » ne paraîtra pas)
        s_shotTitle.clear();
        showBanner(StreamPainter::Banner::Check, false, false, Text::tr("Capture impossible"), QString());
    }
    if (!saved) {
        play("deny");   // (enregistrée : le son « capture » a déjà été joué)
    }
}

bool reserveUniquePng(const QString& dir, const QString& stem, QFile& outFile)
{
    if (!QDir().mkpath(dir)) {
        return false;
    }
    for (int n = 0; n < 1000; n++) {
        const QString suffix = n == 0 ? QStringLiteral(".png") : QStringLiteral("-%1.png").arg(n);
        outFile.setFileName(dir + QLatin1Char('/') + stem + suffix);
        if (outFile.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            return true;
        }
        if (!QFileInfo::exists(outFile.fileName())) {
            return false;
        }
    }
    return false;
}

// Fil du décodeur : une capture est demandée, voici l'image. Elle est convertie ici, puis
// enregistrée à part (un PNG en 4K prend son temps) dans Images/CocoOS, au nom du jeu.
void captureIfWanted(const AVFrame* frame)
{
    if (frame == nullptr || !s_shotWanted.exchange(false)) {
        return;
    }
    QString game;
    quint64 streamGen = 0;
    quint64 shotId = 0;
    {
        QMutexLocker locker(&s_lock);
        game = s_game;
        streamGen = s_streamGen;
        shotId = s_shotReqId;
    }
    const QImage image = snapshot(frame, 1);
    if (image.isNull()) {
        shotDone(false, streamGen, shotId);
        return;
    }
    // Hors du menu : le flash et la vignette tout de suite, l'enregistrement suit.
    {
        const QImage thumbnail = image.scaledToWidth(qMin(640, image.width()), Qt::SmoothTransformation);
        QMutexLocker locker(&s_lock);
        if (streamGen == s_streamGen && shotId == s_shotReqId && !s_open) {
            showShot(thumbnail);
        }
    }
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + QStringLiteral("/CocoOS");
    QString name = (game.isEmpty() ? QStringLiteral("CocoOS") : game)
                       .replace(QRegularExpression(QStringLiteral("[/\\:*?\"<>|]")), QStringLiteral(" "))
                       .trimmed();
    if (name.isEmpty() || name == QLatin1String(".") || name == QLatin1String("..")) {
        name = QStringLiteral("CocoOS");
    }
    const QString stem = name + QLatin1Char(' ')
                       + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH.mm.ss"));
    QThreadPool::globalInstance()->start([image, dir, stem, streamGen, shotId] {
        QFile file;
        bool saved = reserveUniquePng(dir, stem, file);
        if (saved) {
            saved = image.save(&file, "PNG") && file.flush();
            file.close();
            if (!saved) {
                file.remove();
            }
        }
        const QString path = file.fileName().isEmpty() ? dir + QLatin1Char('/') + stem + QStringLiteral(".png") : file.fileName();
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "[console-ui] Capture d'écran %s : %s",
                    saved ? "enregistrée" : "impossible", qPrintable(path));
        shotDone(saved, streamGen, shotId);
    });
}

// Ordre des verrous : s_lock -> s_rumbleLock -> SDL_LockJoysticks() (évite la fermeture
// d'une manette sur le fil principal pendant son parcours).
template <typename Fn>
void forEachGameController(Fn fn)
{
    if (!SDL_WasInit(SDL_INIT_GAMECONTROLLER)) {
        return;
    }
    SDL_LockJoysticks();
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        SDL_GameController* gc = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
        if (gc != nullptr) {
            fn(gc);
        }
    }
    SDL_UnlockJoysticks();
}

// Chaque seconde (fil du décodeur) : le réseau, mauvais depuis POOR_SECONDS, et la manette,
// presque vide, valent un avis ; une fois par épisode.
void checkHealth(const VIDEO_STATS& stats)
{
    if (stats.lastRtt != 0) {
        const bool poor = stats.lastRtt > POOR_RTT || stats.lastRttVariance > POOR_VARIANCE;
        s_poorSeconds = poor ? s_poorSeconds + 1 : 0;
        s_goodSeconds = poor ? 0 : s_goodSeconds + 1;
        if (s_poorSeconds == POOR_SECONDS && !s_poorNoticed) {
            s_poorNoticed = true;
            play("network_unstable");
            showBanner(StreamPainter::Banner::Network, false, false, Text::tr("Réseau instable"),
                       networkSub(stats.lastRtt, stats.lastRttVariance));
            s_bannerLive = true;
            s_bannerLiveAt = SDL_GetTicks();
        }
        if (s_goodSeconds >= POOR_SECONDS) {
            s_poorNoticed = false;
        }
    }
    bool low = false;
    int pads = 0;
    forEachGameController([&](SDL_GameController* gc) {
        pads++;
        const SDL_JoystickPowerLevel level = SDL_JoystickCurrentPowerLevel(SDL_GameControllerGetJoystick(gc));
        low |= level == SDL_JOYSTICK_POWER_LOW || level == SDL_JOYSTICK_POWER_EMPTY;
    });
    padsChanged(pads);
    // La batterie de la console (SDL), très faible et hors charge : une bannière, une fois ; puis,
    // toujours pas branchée, la veille au bout de BATTERY_SLEEP_MS (le flux se ferme d'abord).
    int percent = -1;
    const SDL_PowerState power = SDL_GetPowerInfo(nullptr, &percent);
    const bool critical = power == SDL_POWERSTATE_ON_BATTERY && percent >= 0 && percent <= BATTERY_CRITICAL;
    const bool canSleep = s_power.contains(QLatin1String("suspend"));
    const Uint32 now = SDL_GetTicks();
    if (critical && !s_batteryLow) {
        play("battery_critical");
        showBanner(StreamPainter::Banner::Battery, true, false, Text::tr("Batterie très faible · %1 %").arg(percent),
                   canSleep ? Text::tr("Branchez la console. Mise en veille dans 2 min.") : Text::tr("Branchez la console."));
        s_criticalAt = now;
    }
    s_batteryLow = critical;
    if (!critical) {
        s_criticalAt = 0;
    }
    else if (canSleep && s_criticalAt != 0 && now - s_criticalAt >= BATTERY_SLEEP_MS && s_leaving.isEmpty()) {
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "[console-ui] Batterie très faible : mise en veille");
        s_criticalAt = 0;
        beginLeave(QStringLiteral("suspend"));
        StreamMenu::postStreamEnd(s_session);
    }
    if (low && !s_batteryNoticed) {
        showBanner(StreamPainter::Banner::Pad, false, true, Text::tr("Manette presque vide"), Text::tr("Pensez à la recharger"));
    }
    s_batteryNoticed = low;
}

QString codecName(int videoFormat)
{
    QString codec = (videoFormat & VIDEO_FORMAT_MASK_H264) ? QStringLiteral("H.264")
                  : (videoFormat & VIDEO_FORMAT_MASK_H265) ? QStringLiteral("HEVC")
                  : (videoFormat & VIDEO_FORMAT_MASK_AV1) ? QStringLiteral("AV1")
                  : QString();
    if (videoFormat & VIDEO_FORMAT_MASK_10BIT) {
        codec += LiGetCurrentHostDisplayHdrMode() ? QStringLiteral(" HDR") : Text::tr(" 10 bits");
    }
    if (videoFormat & VIDEO_FORMAT_MASK_YUV444) {
        codec += QStringLiteral(" 4:4:4");
    }
    return codec;
}

int boundedRound(double value, int maxVal, int fallback = -1)
{
    if (!std::isfinite(value) || value < 0) {
        return fallback;
    }
    return int(qRound64(qMin<double>(value, maxVal)));   // borné avant l'arrondi : jamais hors plage
}

// Les chiffres de Moonlight (ffmpeg.cpp, stringifyVideoStats) pour la carte (StatsOverlay) :
// latence totale (réseau, encodage sur le PC, décodage), sa courbe, l'image, le débit, les
// images perdues, la batterie ; et la pastille compacte. s_lock tenu.
StreamPainter::Stats statsView(const VIDEO_STATS& stats, int videoFormat, int height, double megabitsPerSec)
{
    // Nombres à la façon de la langue de l'interface (réglage Langue ; Auto : celle du système).
    const StreamingPreferences::Language language = StreamingPreferences::get()->language;
    const QLocale locale = language == StreamingPreferences::LANG_EN ? QLocale(QLocale::English)
                         : language == StreamingPreferences::LANG_FR ? QLocale(QLocale::French)
                         : QLocale::system();
    auto number = [&](double value) { return locale.toString(value, 'f', 1); };

    StreamPainter::Stats view;
    view.mode = StreamPainter::Stats::Mode(s_stats.load());
    view.host = s_host;
    const double network = stats.lastRtt;
    const double rawEncode = stats.framesWithHostProcessingLatency != 0
                           ? stats.totalHostProcessingLatency / 10.0 / stats.framesWithHostProcessingLatency : 0;
    const double rawDecode = stats.decodedFrames != 0 ? stats.totalDecodeTimeUs / 1000.0 / stats.decodedFrames : 0;
    const double encode = std::isfinite(rawEncode) && rawEncode >= 0 && rawEncode <= 999999.0 ? rawEncode : 0;
    const double decode = std::isfinite(rawDecode) && rawDecode >= 0 && rawDecode <= 999999.0 ? rawDecode : 0;
    // Toutes les étapes, sur la même fenêtre (le rendu comprend l'attente de l'affichage).
    const double total = StreamLog::videoLatencyMs(network, encode,
        stats.receivedFrames != 0 ? stats.totalReassemblyTimeUs / 1000.0 / stats.receivedFrames : 0, decode,
        stats.renderedFrames != 0 ? stats.totalPacerTimeUs / 1000.0 / stats.renderedFrames : 0,
        stats.renderedFrames != 0 ? stats.totalRenderTimeUs / 1000.0 / stats.renderedFrames : 0);
    if (stats.lastRtt == 0 || !std::isfinite(total) || total > 999999.0) {
        view.total = -1;   // pas encore de mesure du réseau (ou valeur hors plage)
        return view;
    }
    view.total = int(qRound64(total));
    const QString ms = Text::tr("%1 ms");
    view.title = QStringLiteral("CocoOS debug · ") + s_host;

    // Le graphique : les courbes en ms sur une même échelle, les pertes et les gels en repères.
    using Curve = StreamPainter::Stats::Curve;
    Curve rttCurve { QStringLiteral("RTT"), QString(), QColor(85, 255, 255), {} };
    Curve jitterCurve { Text::tr("Var."), QString(), QColor(255, 255, 85), {} };
    Curve encodeCurve { Text::tr("EncMax"), QString(), QColor(255, 85, 255), {} };
    Curve decodeCurve { Text::tr("Déc"), QString(), QColor(85, 255, 85), {} };
    Curve queueCurve { Text::tr("File"), QString(), QColor(150, 150, 255), {} };
    double rttSum = 0, rttMin = 1e9, rttMax = 0, jitterMax = 0;
    int rttCount = 0, dropsNet = 0, dropsPacer = 0, dropSeconds = 0, stalls = 0;
    for (const Sample& sample : s_samples) {
        rttCurve.v.append(sample.rtt);
        jitterCurve.v.append(sample.jitter);
        encodeCurve.v.append(sample.encodeMax);
        decodeCurve.v.append(sample.decode);
        queueCurve.v.append(sample.queue);
        view.drops.append(sample.droppedNet + sample.droppedPacer);
        view.stalls.append(sample.window >= STALL_SECONDS ? 1 : 0);
        view.fps.append(sample.decodedFps);
        if (sample.rtt > 0) {
            rttSum += sample.rtt;
            rttMin = qMin(rttMin, sample.rtt);
            rttMax = qMax(rttMax, sample.rtt);
            rttCount++;
        }
        jitterMax = qMax(jitterMax, sample.jitter);
        dropsNet += sample.droppedNet;
        dropsPacer += sample.droppedPacer;
        dropSeconds += sample.droppedNet + sample.droppedPacer > 0;
        stalls += sample.window >= STALL_SECONDS;
    }
    const Sample last = s_samples.isEmpty() ? Sample() : s_samples.last();
    const double rttMean = rttCount != 0 ? rttSum / rttCount : 0;
    double variance = 0;
    for (const Sample& sample : s_samples) {
        variance += sample.rtt > 0 ? (sample.rtt - rttMean) * (sample.rtt - rttMean) : 0;
    }
    const double sigma = rttCount > 1 ? qSqrt(variance / rttCount) : 0;
    // Un pic : un RTT à plus de 3 écarts-types de la moyenne, et d'au moins 10 ms au-dessus.
    int spikes = 0;
    for (const Sample& sample : s_samples) {
        spikes += sample.rtt > 0 && sample.rtt - rttMean >= qMax(10.0, 3 * sigma);
    }
    rttCurve.value = QString::number(last.rtt, 'f', 0);
    jitterCurve.value = QString::number(last.jitter, 'f', 0);
    encodeCurve.value = number(last.encodeMax);
    decodeCurve.value = number(last.decode);
    queueCurve.value = number(last.queue);
    view.curves = { rttCurve, jitterCurve, encodeCurve, decodeCurve, queueCurve };
    view.graphNote = Text::tr("%1 s · rouge : images perdues · orange : gel · pointillé : i/s").arg(s_samples.size());

    // Les chiffres clés : PING, GIGUE, i/s (le plus bas des 10 dernières secondes contre la médiane), pertes.
    QVector<double> fpsSorted;
    for (const Sample& sample : s_samples) fpsSorted.append(sample.decodedFps);
    std::sort(fpsSorted.begin(), fpsSorted.end());
    const double fpsMedian = fpsSorted.isEmpty() ? 0 : fpsSorted[fpsSorted.size() / 2];
    double fpsLow = last.decodedFps;
    for (int i = qMax(0, int(s_samples.size()) - 10); i < s_samples.size(); i++) {
        fpsLow = qMin(fpsLow, s_samples[i].decodedFps);
    }
    using Key = StreamPainter::Stats::Key;
    const int drops = dropsNet + dropsPacer;
    view.keys = {
        Key { Text::tr("PING"), ms.arg(stats.lastRtt), stats.lastRtt <= 20 ? 0 : stats.lastRtt <= 50 ? 1 : 2 },
        Key { Text::tr("VAR. RTT"), ms.arg(stats.lastRttVariance), stats.lastRttVariance <= 5 ? 0 : stats.lastRttVariance <= 15 ? 1 : 2 },
        Key { Text::tr("IMAGES/S"), QString::number(qRound(last.decodedFps)),
              fpsLow >= 0.9 * fpsMedian ? 0 : fpsLow >= 0.7 * fpsMedian ? 1 : 2 },
        Key { Text::tr("PERTES 60 s"), QString::number(drops), drops == 0 ? 0 : drops <= 3 ? 1 : 2 },
        Key { Text::tr("VIDÉO ≈"), ms.arg(view.total), view.total <= 40 ? 0 : view.total <= 90 ? 1 : 2 },
    };

    const auto line = [&](const QString& label, const QString& value) {
        view.labels.append(label);
        view.values.append(value);
    };
    const auto rule = [&] { line(QString(), QString()); };
    line(Text::tr("RTT act. / moy. / min / max"), Text::tr("%1 / %2 / %3 / %4 ms").arg(stats.lastRtt).arg(number(rttMean))
         .arg(rttCount != 0 ? number(rttMin) : QStringLiteral("-")).arg(number(rttMax)));
    line(Text::tr("RTT écart-type (%1 s)").arg(s_samples.size()), ms.arg(number(sigma)));
    line(Text::tr("Variation RTT act. / max"), Text::tr("%1 / %2 ms").arg(stats.lastRttVariance).arg(number(jitterMax)));
    line(Text::tr("Pics de RTT · gels du flux"), QStringLiteral("%1 · %2").arg(spikes).arg(stalls));
    rule();
    line(Text::tr("Encodage PC moy. / max"), Text::tr("%1 / %2 ms").arg(number(last.encodeAvg)).arg(number(last.encodeMax)));
    line(Text::tr("Réception d'une image"), ms.arg(number(last.reassembly)));
    line(Text::tr("Décodage"), ms.arg(number(last.decode)));
    line(Text::tr("File d'attente avant affichage"), ms.arg(number(last.queue)));
    line(Text::tr("Rendu"), ms.arg(number(last.render)));
    rule();
    line(Text::tr("i/s reçues / décodées / affichées"), QStringLiteral("%1 / %2 / %3")
         .arg(qRound(last.receivedFps)).arg(qRound(last.decodedFps)).arg(qRound(last.renderedFps)));
    line(Text::tr("Perdues réseau / affichage"), QStringLiteral("%1 / %2").arg(dropsNet).arg(dropsPacer));
    line(Text::tr("Secondes avec pertes"), QStringLiteral("%1 / %2").arg(dropSeconds).arg(s_samples.size()));
    rule();
    const QString codec = codecName(videoFormat);
    line(Text::tr("Image"), Text::tr("%1p").arg(height) + (codec.isEmpty() ? QString() : QStringLiteral(" · ") + codec));
    line(Text::tr("Débit"), Text::tr("%1 Mb/s").arg(number(megabitsPerSec)));
    if (s_battery >= 0) {
        line(Text::tr("Batterie"), s_batteryShort.isEmpty() ? percent(s_battery)
                                                            : Text::tr("%1 % · %2").arg(s_battery).arg(s_batteryShort));
    }
    const int fps = boundedRound(stats.decodedFps, 9999), mbps = boundedRound(megabitsPerSec, 99999);
    view.compact = QStringList { ms.arg(view.total), Text::tr("%1 i/s").arg(fps >= 0 ? QString::number(fps) : QStringLiteral("—")),
                                 Text::tr("%1 Mb/s").arg(mbps >= 0 ? QString::number(mbps) : QStringLiteral("—")) };
    if (s_battery >= 0) {
        view.compact.append(percent(s_battery));
    }
    return view;
}

}

namespace {

// La fenêtre de l'accueil (cachée par StreamSegue pendant le flux) revient sous ou
// sur la fenêtre du flux, noire elle aussi (StreamCurtain, posé au début du flux) :
// quand la fenêtre du flux se fermera, l'écran restera noir, sans laisser voir le
// bureau. Qt est suspendu pendant le flux : on le fait tourner le temps qu'elle
// affiche une image. Fil SDL principal, hors du verrou.
QQuickWindow* homeWindow()
{
    for (QWindow* candidate : QGuiApplication::topLevelWindows()) {
        if (QQuickWindow* window = qobject_cast<QQuickWindow*>(candidate)) {
            return window;
        }
    }
    return nullptr;
}

void showHomeWindow()
{
    QQuickWindow* window = homeWindow();
    if (window == nullptr || window->isVisible()) {
        return;
    }
    std::atomic<bool> swapped { false };
    const QMetaObject::Connection connection =
        QObject::connect(window, &QQuickWindow::frameSwapped, [&swapped] { swapped = true; });
    window->setVisible(true);
    window->update();
    QElapsedTimer timer;
    timer.start();
    while (!swapped && timer.elapsed() < SHOW_TIMEOUT_MS) {
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 5);
    }
    QObject::disconnect(connection);
    // Ensuite, Qt est suspendu jusqu'à la fin du flux : le fondu du logo doit être fini.
    const qint64 settled = qMax(timer.elapsed(), qint64(SHOW_REVEAL_MS)) + SHOW_SETTLE_MS;
    while (timer.elapsed() < settled) {   // le compositeur l'affiche à son tour
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 5);
    }
}

// Fin du fondu au noir, la fenêtre de l'accueil prête : on ferme le flux.
void finishLeave()
{
    Uint32 painted;                           // le minuteur et le fil d'affichage du flux s'en chargent
    {
        QMutexLocker locker(&s_lock);
        painted = 3 * s_frameMs;
        if (s_curtain.from < 1) painted += CURTAIN_FADE;   // (rideau déjà posé : pas de fondu à attendre)
    }
    SDL_Delay(painted);
    showHomeWindow();
    QMutexLocker locker(&s_lock);
    s_exit = s_leaving == QLatin1String(ENDED) ? QString() : s_leaving;
    s_leaving.clear();
    s_open = false;
    s_quitPassing = true;
    freeze(SDL_GetTicks());   // l'écran reste noir jusqu'à la fermeture de la fenêtre du flux
    StreamMenu::postStreamEnd(s_session);
}

void resetStreamAsync()
{
    ++s_streamGen;
    s_shotWanted = false;
    s_shotTitle.clear();
    s_shotSub.clear();
    ++s_bannerGen;
    ++s_pauseGen;
    ++s_shotGen;
    ++s_hudGen;
    ++s_micWatchGen;
    for (SDL_TimerID* timer : { &s_bannerTimer, &s_pauseTimer, &s_shotTimer, &s_hudTimer, &s_micWatch, &s_sessionTimer }) {
        if (*timer != 0) {
            SDL_RemoveTimer(*timer);
            *timer = 0;
        }
    }
}

}

void StreamMenu::prepare(const QString& game, const QStringList& powerActions, const QString& buttonLayout,
                         QObject* system, const QVariantMap& info)
{
    // La jaquette (une URL file:// du cache de l'accueil), lue avant de prendre le verrou.
    const QUrl coverUrl(info.value(QStringLiteral("cover")).toString());
    const QImage cover(coverUrl.isLocalFile() ? coverUrl.toLocalFile() : coverUrl.toString());
    const bool launchWanted = info.value(QStringLiteral("holdUntilGame")).toBool();
    const QUrl launchUrl(info.value(QStringLiteral("launchImage")).toString());
    const bool watched = info.value(QStringLiteral("watchSession")).toBool();   // (l'illustration sert aussi à la sortie)
    const QImage launchSource = (launchWanted || watched) && launchUrl.isLocalFile()
        ? QImage(launchUrl.toLocalFile()) : QImage();
    QMutexLocker locker(&s_lock);
    AudioMixerClient::instance()->watchLaunch(false);
    s_sessionWatch = info.value(QStringLiteral("watchSession")).toBool();
    s_launchWanted = launchWanted;
    s_restored = info.value(QStringLiteral("restored")).toBool();
    s_readySoundPending = launchWanted || s_restored;
    s_launchWait = s_waitUnderMenu = false;
    s_gameSeen = false;
    forgetGameImage();
    s_artOnly = false;
    s_gameGone = false;
    s_endedOutside = false;
    s_launchSource = launchSource;
    s_launchImage = QImage();
    s_launchShow.set(0);
    StreamPainter::setAccent(QColor(info.value(QStringLiteral("accent")).toString()));
    s_cover = cover.isNull() ? QImage() : cover.scaledToHeight(160, Qt::SmoothTransformation);
    s_host = info.value(QStringLiteral("host")).toString();
    s_latency = info.value(QStringLiteral("latency"), -1).toInt();
    s_startedAt = info.value(QStringLiteral("startedAt"), 0).toLongLong();
    s_battery = -1;
    s_batteryLife.clear();
    s_batteryShort.clear();
    s_system = system;
    readBattery();
    s_volume = system != nullptr ? system->property("volume").toInt() : -1;
    s_brightness = system != nullptr ? system->property("brightness").toInt() : -1;
    s_volumeAnim.set(s_volume);
    s_brightnessAnim.set(s_brightness);
    s_consoleMuted = system != nullptr && system->property("muted").toBool();
    mixerReset();
    s_dragSlider = false;
    s_banner = StreamPainter::Banner();
    s_bannerLive = false;
    s_bannerIn.set(0);
    s_bannerOut.set(0);
    s_hudShow.set(0);
    s_hudExpand.set(0);
    s_hudBump.set(1);
    const QString hud = QSettings().value(HUD_SETTING, QStringLiteral("left")).toString();
    s_hudPosition = hud == QLatin1String("center") ? 1 : hud == QLatin1String("right") ? 2 : 0;
    resetStreamAsync();
    s_pads = 0;
    s_paused = false;
    s_pauseShow.set(0);
    s_pauseBack.set(0);
    s_pauseBackdrop.set(0);
    s_pauseImage = QImage();
    s_paused = s_frozen = s_cardNetwork = false;
    s_wantPauseFrame = false;
    s_shotImage = QImage();
    s_flash.set(0);
    s_shotFly.set(0);
    s_shotLabel.set(0);
    s_shotOut.set(0);
    s_batteryLow = false;
    s_criticalAt = 0;
    s_poorSeconds = s_goodSeconds = 0;
    s_poorNoticed = s_batteryNoticed = false;
    closeAudio();
    s_session = nullptr;
    s_open = false;
    s_exit.clear();
    s_quitPassing = false;
    s_game = game;
    s_power = powerActions;
    s_layout = buttonLayout;
    s_screen = QSize();
    s_wantFrame = false;
    s_backdrop = QImage();
    s_veil.set(0);
    s_curtain.set(0);
    s_closing.set(0);
    s_powerOpen = false;
    s_powerMix.set(0);
    micLeave();
    s_stats = readStatsMode();
    s_samples.clear();
    s_statsView = StreamPainter::Stats();
    s_statsFade.set(0);   // les statistiques apparaissent avec les premiers chiffres
    s_soundsOn = QSettings().value(SOUNDS_SETTING, true).toBool();
    s_haptics = QSettings().value(HAPTICS_SETTING, HAPTICS_DEFAULT).toDouble();
    s_reducedMotion = QSettings().value(MOTION_SETTING, false).toBool();
    s_frameMs = info.value(QStringLiteral("lite")).toBool() ? FRAME_LITE_MS : FRAME_MS;
    s_fadedIn = false;
    if (s_soundsOn) {
        loadSounds();
    }
}

QString StreamMenu::takeExit()
{
    QMutexLocker locker(&s_lock);
    s_launchWanted = false;
    s_launchSource = QImage();
    s_launchImage = QImage();
    resetStreamAsync();
    micLeave();
    mixerReset();
    closeAudio();
    // Flux fermé par le PC après la fin du jeu : l'accueil ne doit plus le proposer à la reprise.
    const QString exit = s_exit.isEmpty() && s_gameGone && s_endedOutside ? QStringLiteral("gone") : s_exit;
    s_exit.clear();
    s_gameGone = false;
    return exit;
}

bool StreamMenu::isOpen()
{
    QMutexLocker locker(&s_lock);
    // (pendant que le rideau attend le jeu aussi : manette, clavier et souris ne vont pas au PC ;
    // Home ouvre le menu, à la place du rideau)
    return s_launchWanted || ((s_open || s_launchWait) && s_session == Session::get());
}

bool StreamMenu::waitingForFirstFrame()
{
    QMutexLocker locker(&s_lock);
    return s_launchWanted;
}

void StreamMenu::postStreamEnd(Session* session)
{
    SDL_Event event = {};
    event.type = SDL_USEREVENT;
    event.user.code = StreamEnd;
    event.user.data1 = session;
    event.user.data2 = reinterpret_cast<void*>(s_streamGen.load());
    SDL_PushEvent(&event);
}

bool StreamMenu::isStreamEnd(const SDL_Event& event, Session* session)
{
    const bool ours = event.type == SDL_USEREVENT && event.user.code == StreamEnd
            && event.user.data1 == session && reinterpret_cast<quintptr>(event.user.data2) == s_streamGen.load();
    if (ours) {
        s_endedOutside = true;
    }
    return ours;
}

void StreamMenu::startHiddenDecoder(SDL_Window* window)
{
    SDL_DelEventWatch(windowWatch, nullptr);   // (avant le verrou : le bootstrap l'appellerait)
    {
        QMutexLocker locker(&s_lock);
        s_screen = screenSize(window);   // taille provisoire : windowWatch la corrige à l'affichage
        // Moonlight crée normalement le décodeur à la réception de SHOWN.
        SDL_Event bootstrap = {};
        bootstrap.type = SDL_WINDOWEVENT;
        bootstrap.window.event = SDL_WINDOWEVENT_SHOWN;
        bootstrap.window.windowID = SDL_GetWindowID(window);
        SDL_PushEvent(&bootstrap);
    }
    SDL_AddEventWatch(windowWatch, nullptr);
}

void StreamMenu::toggle()
{
    QMutexLocker locker(&s_lock);
    attach();
    if (s_open) {
        closeMenu();
    }
    else {
        openMenu();
    }
}

void StreamMenu::onButton(uint8_t button, bool pressed)
{
    int tile = -1;        // volume ou luminosité réglés : appliqués hors du verrou
    int settingValue = -1;
    int muteWanted = -1;  // coupure du son de la console : de même
    {
        QMutexLocker locker(&s_lock);
        // Rideau qui dure : A (au relâchement, pour que rien n'en parte vers le PC) montre son écran.
        if (!s_open && s_launchWait && !pressed && button == SDL_CONTROLLER_BUTTON_A && s_leaving.isEmpty()
                && SDL_GetTicks() - s_launchWaitAt >= LAUNCH_HINT) {
            launchLift(SDL_GetTicks(), "à la demande");
            return;
        }
        if (!s_open || !s_leaving.isEmpty() || s_holdDoneAt != 0) {
            return;
        }
        const int direction = button == SDL_CONTROLLER_BUTTON_DPAD_UP ? 0
                            : button == SDL_CONTROLLER_BUTTON_DPAD_DOWN ? 1
                            : button == SDL_CONTROLLER_BUTTON_DPAD_LEFT ? 2
                            : button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT ? 3 : -1;
        if (!pressed) {
            if (direction >= 0 && direction + 1 == s_repeatKey) {
                s_repeatKey = 0;
            }
            if (button == SDL_CONTROLLER_BUTTON_A && s_micHolding) {
                micHoldRelease(SDL_GetTicks());
                requestRender();
            }
            else if (button == SDL_CONTROLLER_BUTTON_A && s_volumeHolding) {
                muteWanted = volumeHoldRelease(SDL_GetTicks());
                requestRender();
            }
            else if (button == SDL_CONTROLLER_BUTTON_A && s_holding) {
                releaseHold();
            }
            else if (button == SDL_CONTROLLER_BUTTON_A && s_armed) {
                s_armed = false;
                activate();
            }
        }
        else if (direction >= 0) {
            tile = s_focus;
            settingValue = press(direction);
        }
        else if (button == SDL_CONTROLLER_BUTTON_A && s_mixer) {
            muteWanted = mixerToggle(SDL_GetTicks());
            requestRender();
        }
        else if (button == SDL_CONTROLLER_BUTTON_A && !s_micPanel && !s_powerOpen && s_focus == VOLUME && s_volume >= 0) {
            volumeHoldStart(SDL_GetTicks());
            requestRender();
        }
        else if (button == SDL_CONTROLLER_BUTTON_A && holdTile()) {
            startHold();
        }
        // (une tuile Micro devenue indisponible sous le focus reste inerte, comme si la manette la sautait)
        else if (button == SDL_CONTROLLER_BUTTON_A && !s_micPanel && !s_powerOpen && s_focus == MIC && enabled(MIC)) {
            micHoldStart(SDL_GetTicks());
            requestRender();
        }
        else if (button == SDL_CONTROLLER_BUTTON_A) {
            s_armed = true;
        }
        else if (button == SDL_CONTROLLER_BUTTON_B) {
            back();
            requestRender();
        }
        if (!s_finishPending) {
            locker.unlock();
            applySetting(tile, settingValue);
            applyMute(muteWanted);
            return;
        }
        s_finishPending = false;
    }
    finishLeave();
}

void StreamMenu::volumeKey(int direction)
{
    int value = -1;
    {
        QMutexLocker locker(&s_lock);
        attach();
        if (s_volume < 0) {
            return;
        }
        const int floor = s_volume / VALUE_STEP * VALUE_STEP;
        const int wanted = direction > 0 ? floor + VALUE_STEP : (s_volume == floor ? floor - VALUE_STEP : floor);
        if (s_open) {
            value = setValue(VOLUME, wanted, false);   // la tuile du volume suit
        }
        else {
            if (!s_screen.isValid()) {
                s_screen = screenSize();
            }
            const int next = qBound(0, wanted, 100);
            hudPress(direction, next == s_volume);
            if (next != s_volume) {
                if (next > s_volume) {
                    s_consoleMuted = false;
                }
                s_volume = next;
                s_volumeAnim.go(next, SLIDER_MOVE * 260 / 160, SDL_GetTicks(), QEasingCurve::OutCubic);
                value = next;
                play("volume_tick");
            }
            else {
                play("volume_limit");
            }
        }
    }
    applySetting(VOLUME, value);
}

void StreamMenu::screenshot()
{
    if (s_micPresses > 0) {
        --s_micPresses;     // le bouton micro d'une DualSense : déjà fait (micPadWatch)
        return;
    }
    QMutexLocker locker(&s_lock);
    attach();
    if (s_leaving.isEmpty()) {
        requestShot();
    }
}

void StreamMenu::onPointer(int x, int y, int button, bool pressed)
{
    int tile = -1;        // volume ou luminosité tirés : appliqués hors du verrou
    int settingValue = -1;
    {
        QMutexLocker locker(&s_lock);
        if (!s_open || !s_leaving.isEmpty() || s_holdDoneAt != 0) {
            return;
        }
        // Points de la fenêtre → pixels de l'écran (s_screen).
        SDL_Window* window = SDL_GetMouseFocus();
        int width = 0, height = 0;
        if (window != nullptr) {
            SDL_GetWindowSize(window, &width, &height);
        }
        const qreal scale = width > 0 ? qreal(s_screen.width()) / width : 1;
        const QPointF at = QPointF(x, y) * scale;

        if (s_mixer) {
            // Mixeur : un clic choisit un fader, le tirer le règle ; à côté ou clic droit : comme B.
            const Uint32 now = SDL_GetTicks();
            const StreamPainter::Mixer view = mixerView(now);
            const int hit = StreamPainter::mixerAt(view, s_screen, at);
            if (button == SDL_BUTTON_LEFT && pressed) {
                if (hit < 0) {
                    back();
                }
                else {
                    if (hit != s_mixerFocus) {
                        mixerFocusOn(hit, now);
                    }
                    s_mixerDrag = true;
                }
            }
            else if (button == SDL_BUTTON_LEFT) {
                s_mixerDrag = false;
            }
            else if (button == SDL_BUTTON_RIGHT && pressed) {
                back();
            }
            else if (button == 0 && s_mixerDrag) {
                qreal fraction = 0;
                StreamPainter::mixerAt(view, s_screen, at, &fraction, s_mixerFocus);
                const int wanted = qRound(fraction * 100 / VALUE_STEP) * VALUE_STEP;
                if (s_mixerFocus < s_mixerApps.size()) {
                    mixerSetApp(s_mixerFocus, wanted, true, now);
                }
                else if (s_volume >= 0) {
                    tile = VOLUME;
                    settingValue = setValue(VOLUME, wanted, true);
                }
            }
            requestRender();
        }
        else if (s_micPanel) {
            // Panneau : un clic choisit la ligne et l'active ; à côté ou clic droit : comme B.
            qreal gain = -1;
            const int row = StreamPainter::micRowAt(s_screen, at, false, &gain);
            const Uint32 now = SDL_GetTicks();
            if (row >= 0 && row != s_micRow) {
                micRowFocus(row, now);
            }
            if (button == SDL_BUTTON_LEFT && pressed) {
                if (row == -2) {
                    back();
                }
                else if (row == StreamPainter::MicRowVolume) {
                    micSetGain(gain, now);
                }
                else if (row >= 0) {
                    micRowActivate(now);
                }
            }
            else if (button == SDL_BUTTON_RIGHT && pressed) {
                back();
            }
            requestRender();
        }
        else if (s_powerOpen) {
            // Carte d'alimentation : survol, clic ; à côté de la carte ou clic droit : comme B.
            const int item = StreamPainter::powerAt(powerCard(), s_screen, at);
            if (item >= 0 && item != s_powerFocus) {
                focusPower(item);
            }
            if (button == SDL_BUTTON_LEFT && pressed) {
                s_armed = item >= 0;
                if (item == -2) {
                    back();
                }
            }
            else if (button == SDL_BUTTON_LEFT && s_armed) {
                s_armed = false;
                if (item == s_powerFocus) {
                    activate();
                }
            }
            else if (button == SDL_BUTTON_RIGHT && pressed) {
                back();
            }
        }
        else {
            const int hit = StreamPainter::tileAt(control(), s_screen, at);
            if (s_pointerHold && hit != QUIT) {
                releaseHold();
            }
            if (hit >= 0 && hit != s_focus && enabled(hit) && !s_holding && !s_dragSlider && !s_pointerVolumeHold) {
                focusTile(hit);
            }
            // Tuile Volume : tenue sans bouger, le mixeur s'ouvre (comme A) ; tirée, elle règle ;
            // lâchée avant, le volume se pose à la hauteur du clic.
            if (s_pointerVolumeHold) {
                const Uint32 now = SDL_GetTicks();
                if (button == SDL_BUTTON_LEFT && !pressed) {
                    s_pointerVolumeHold = false;
                    volumeHoldCancel(now);
                    tile = VOLUME;
                    settingValue = setValue(VOLUME, qRound(StreamPainter::sliderAt(VOLUME, s_screen, at) * 100 / VALUE_STEP) * VALUE_STEP, false);
                    s_armed = false;
                    button = 0;
                }
                else if (QLineF(at, s_volumePressAt).length() > POINTER_SLOP * s_screen.height() / 800.0) {
                    s_pointerVolumeHold = false;
                    volumeHoldCancel(now);
                    s_dragSlider = true;
                }
                requestRender();
            }
            else if (button == SDL_BUTTON_LEFT && pressed && hit == VOLUME && hit == s_focus && enabled(VOLUME) && s_volume >= 0) {
                s_pointerVolumeHold = true;
                s_volumePressAt = at;
                volumeHoldStart(SDL_GetTicks());
                requestRender();
                button = 0;     // (pas un clic : un appui qui se maintient)
            }
            // Un curseur (volume, luminosité) : cliqué, il se règle à cette hauteur ; tiré, il suit.
            if (button == SDL_BUTTON_LEFT && pressed && hit >= 0 && isSlider(hit) && enabled(hit)) {
                s_dragSlider = true;
            }
            else if (button == SDL_BUTTON_LEFT && !pressed && s_dragSlider) {
                s_dragSlider = false;
                s_armed = false;
                button = 0;   // (rien d'autre à faire de ce relâché)
            }
            if (s_dragSlider && isSlider(s_focus)) {
                const qreal fraction = StreamPainter::sliderAt(s_focus, s_screen, at);
                tile = s_focus;
                settingValue = setValue(s_focus, qRound(fraction * 100 / VALUE_STEP) * VALUE_STEP, true);
            }
            if (button == SDL_BUTTON_LEFT && pressed && s_dragSlider) {
                // (un clic sur un curseur ne fait que le régler)
            }
            else if (button == SDL_BUTTON_LEFT && pressed) {
                const bool usable = hit >= 0 && hit == s_focus && enabled(hit);
                s_armed = usable && !holdTile() && s_focus != MIC;
                if (usable && holdTile() && !s_holding) {
                    s_pointerHold = true;
                    startHold();   // le clic se maintient, comme A
                }
                else if (usable && hit == MIC && !s_micHolding) {
                    micHoldStart(SDL_GetTicks());
                    requestRender();
                }
                else if (hit < 0) {
                    back();     // à côté des tuiles : comme B
                }
            }
            else if (button == SDL_BUTTON_LEFT && s_micHolding) {
                micHoldRelease(SDL_GetTicks());
                requestRender();
            }
            else if (button == SDL_BUTTON_LEFT && s_pointerHold) {
                releaseHold();
            }
            else if (button == SDL_BUTTON_LEFT && s_armed) {
                s_armed = false;
                if (hit == s_focus) {
                    activate();
                }
            }
            else if (button == SDL_BUTTON_RIGHT && pressed) {
                back();
            }
        }
        if (!s_finishPending) {
            locker.unlock();
            applySetting(tile, settingValue);
            return;
        }
        s_finishPending = false;
    }
    finishLeave();
}

void StreamMenu::onAxis(uint8_t axis, int16_t value)
{
    if (axis != SDL_CONTROLLER_AXIS_LEFTX && axis != SDL_CONTROLLER_AXIS_LEFTY) {
        return;
    }
    int tile = -1, settingValue = -1;
    {
        QMutexLocker locker(&s_lock);
        if (!s_open || !s_leaving.isEmpty() || s_holdDoneAt != 0) {
            return;
        }
        // Stick gauche : comme la croix (0 haut, 1 bas, 2 gauche, 3 droite).
        const bool vertical = axis == SDL_CONTROLLER_AXIS_LEFTY;
        int& stick = vertical ? s_stickY : s_stickX;
        const int sign = value <= -STICK_PUSH ? -1 : value >= STICK_PUSH ? 1 : 0;
        const int direction = sign == 0 ? -1 : vertical ? (sign < 0 ? 0 : 1) : (sign < 0 ? 2 : 3);
        if (sign != 0 && sign != stick) {
            tile = s_focus;
            settingValue = press(direction);
        }
        else if (sign == 0 && qAbs(value) < STICK_REST && stick != 0) {
            const int held = vertical ? (stick < 0 ? 0 : 1) : (stick < 0 ? 2 : 3);
            if (s_repeatKey == held + 1) {
                s_repeatKey = 0;   // stick revenu au repos
            }
        }
        if (sign != 0 || qAbs(value) < STICK_REST) {
            stick = sign;
        }
    }
    applySetting(tile, settingValue);
}

// --- Vibrations : un motif de haptics.json, pas après pas, par un minuteur SDL ---

namespace {

QMutex s_rumbleLock;
const Haptics::Pattern* s_rumblePattern = nullptr;
int s_rumbleStep = 0;
double s_rumbleLevel = 0;
int s_rumbleRun = 0;            // numéro du motif en cours : un ancien minuteur s'arrête seul
const Uint32 RUMBLE_SLACK_MS = 20;   // chaque pas dure un peu plus : le suivant le remplace sans trou

void setRumble(double low, double high, Uint32 ms)
{
    forEachGameController([&](SDL_GameController* gc) {
        SDL_GameControllerRumble(gc, Uint16(low * s_rumbleLevel * 0xFFFF),
                                 Uint16(high * s_rumbleLevel * 0xFFFF), ms);
    });
}

// Joue le pas suivant (verrou pris) ; rend sa durée, 0 une fois le motif fini.
Uint32 nextRumbleStep()
{
    if (s_rumblePattern == nullptr || s_rumbleStep >= s_rumblePattern->steps.size()) {
        setRumble(0, 0, 0);
        s_rumblePattern = nullptr;
        return 0;
    }
    const Haptics::Step& step = s_rumblePattern->steps.at(s_rumbleStep++);
    setRumble(step.low, step.high, Uint32(step.ms) + RUMBLE_SLACK_MS);
    return Uint32(step.ms);
}

Uint32 rumbleTimer(Uint32, void* run)
{
    QMutexLocker locker(&s_rumbleLock);
    if (int(reinterpret_cast<intptr_t>(run)) != s_rumbleRun) {
        return 0;
    }
    return nextRumbleStep();
}

}

void StreamMenu::rumble(const QString& sound, double level)
{
    const Haptics::Pattern* pattern = Haptics::forSound(sound);
    if (pattern == nullptr || level <= 0 || !SDL_WasInit(SDL_INIT_GAMECONTROLLER)) {
        return;
    }
    QMutexLocker locker(&s_rumbleLock);
    s_rumblePattern = pattern;
    s_rumbleStep = 0;
    s_rumbleLevel = level;
    const Uint32 first = nextRumbleStep();
    if (first > 0) {
        SDL_AddTimer(first, rumbleTimer, reinterpret_cast<void*>(intptr_t(++s_rumbleRun)));
    }
}

bool StreamMenu::interceptQuit()
{
    {
        QMutexLocker locker(&s_lock);
        if (s_quitPassing) {
            s_quitPassing = false;
            // Aucun autre SDL_QUIT ne doit survivre au flux : la navigation à la manette de
            // l'accueil (SdlGamepadKeyNavigation) en ferait un « quitter l'application ».
            SDL_FlushEvent(SDL_QUIT);
            return false;
        }
        attach();
        if (!s_leaving.isEmpty() && !s_finishPending) {
            return true;   // un départ est déjà en cours : son SDL_QUIT suivra
        }
        if (!s_screen.isValid()) {
            s_screen = screenSize();
        }
        if (s_finishPending) {   // une confirmation maintenue jusqu'au bout (holdStep)
            s_finishPending = false;
            locker.unlock();
            finishLeave();
            return true;
        }
        // ponytail: connexion perdue, le PC n'envoie plus d'image : le fondu ne paraît que
        // si le décodeur en réaffiche une (statistiques affichées). La fenêtre de l'accueil
        // revient quand même avant que celle du flux se ferme : plus de trou.
        // Flux fermé par le PC pendant un jeu (Apollo passé avant le Companion) : ce qui reste à son
        // écran n'est plus le jeu, coupe franche. Un « quitter » d'ici garde son fondu.
        if (s_endedOutside && s_sessionWatch && !s_open) {
            coverWithArt();
        }
        beginLeave(QLatin1String(ENDED));
        s_finishPending = false;
    }
    finishLeave();
    return true;
}

void StreamMenu::toggleStats()
{
    QMutexLocker locker(&s_lock);
    attach();
    s_screen = screenSize();
    play("focus_tick");
    switchStats();
}

bool StreamMenu::wantsStats()
{
    return true;   // chaque seconde : les avis (réseau, manette), même statistiques masquées
}

void StreamMenu::updateWindow(const VIDEO_STATS& window)
{
    Sample sample;
    const double elapsed = window.measurementStartUs != 0
                         ? double(LiGetMicroseconds() - window.measurementStartUs) / 1e6 : 1.0;
    sample.window = elapsed;
    const double seconds = elapsed > 0.2 ? elapsed : 1.0;
    uint32_t rtt = 0, variance = 0;
    if (LiGetEstimatedRttInfo(&rtt, &variance)) {
        sample.rtt = rtt;
        sample.jitter = variance;
    }
    if (window.framesWithHostProcessingLatency != 0) {
        sample.encodeAvg = window.totalHostProcessingLatency / 10.0 / window.framesWithHostProcessingLatency;
    }
    sample.encodeMax = window.maxHostProcessingLatency / 10.0;
    sample.reassembly = window.receivedFrames != 0 ? window.totalReassemblyTimeUs / 1000.0 / window.receivedFrames : 0;
    sample.decode = window.decodedFrames != 0 ? window.totalDecodeTimeUs / 1000.0 / window.decodedFrames : 0;
    sample.queue = window.renderedFrames != 0 ? window.totalPacerTimeUs / 1000.0 / window.renderedFrames : 0;
    sample.render = window.renderedFrames != 0 ? window.totalRenderTimeUs / 1000.0 / window.renderedFrames : 0;
    sample.receivedFps = window.receivedFrames / seconds;
    sample.decodedFps = window.decodedFrames / seconds;
    sample.renderedFps = window.renderedFrames / seconds;
    sample.droppedNet = int(window.networkDroppedFrames);
    sample.droppedPacer = int(window.pacerDroppedFrames);

    QMutexLocker locker(&s_lock);
    s_samples.append(sample);
    while (s_samples.size() > STATS_HISTORY) {
        s_samples.removeFirst();
    }
}

// Une ligne du journal pour la seconde écoulée (statistiques affichées ou non). s_lock tenu.
static void logSecond(double megabitsPerSec)
{
    if (s_samples.isEmpty()
            || (!s_log.isOpen() && !s_log.open(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
                                               + QStringLiteral("/stats")))) {
        return;
    }
    const Sample& s = s_samples.last();
    StreamLog::Row row;
    row.width = s_frameWidth;
    row.height = s_frameHeight;
    row.megabits = megabitsPerSec;
    row.rtt = s.rtt;
    row.rttMax = qMax(double(s_rttPeak), s.rtt);   // (relevé après la dernière image)
    row.rttVariance = s.jitter;
    row.encode = s.encodeAvg;
    row.encodeMax = s.encodeMax;
    row.reassembly = s.reassembly;
    row.decode = s.decode;
    row.queue = s.queue;
    row.render = s.render;
    row.receivedFps = s.receivedFps;
    row.decodedFps = s.decodedFps;
    row.renderedFps = s.renderedFps;
    row.droppedNet = s.droppedNet;
    row.droppedDisplay = s.droppedPacer;
    row.window = s.window;
    std::sort(s_gaps.begin(), s_gaps.end());
    if (!s_gaps.isEmpty()) {
        row.gapP95 = s_gaps[(s_gaps.size() - 1) * 95 / 100];
        row.gapMax = s_gaps.last();
    }
    s_log.write(row);
    s_gaps.clear();
    s_rttPeak = 0;
}

void StreamMenu::updateStats(const VIDEO_STATS& stats, int videoFormat, int width, int height, double megabitsPerSec)
{
    Q_UNUSED(width);
    QMutexLocker locker(&s_lock);
    logSecond(megabitsPerSec);
    attach();
    checkHealth(stats);
    if (stats.lastRtt != 0 && stats.lastRtt <= 999999) {
        s_latency = int(stats.lastRtt);
    }
    if (s_stats == StreamPainter::Stats::Hidden) {
        return;
    }
    const StreamPainter::Stats view = statsView(stats, videoFormat, height, megabitsPerSec);
    if (view.total < 0) {
        return;
    }
    const Uint32 now = SDL_GetTicks();
    if (s_statsView.total < 0 || s_statsView.mode == StreamPainter::Stats::Hidden) {
        s_statsFade.go(1, STATS_FADE, now);
    }
    s_statsView = view;
    requestRender();
}

// La carte (manette déconnectée, gel du flux) : l'image floutée sous elle. Fil du décodeur.
static void capturePauseBackdrop(const AVFrame* frame)
{
    if (!s_wantPauseFrame.exchange(false)) {
        return;
    }
    QSize screen;
    {
        QMutexLocker locker(&s_lock);
        if (!s_screen.isValid()) {
            s_screen = screenSize();
        }
        screen = s_screen;
    }
    const QImage small = snapshot(frame, 8);
    if (!small.isNull() && !screen.isEmpty()) {
        const QImage backdrop = StreamPainter::blurred(small, screen);
        QMutexLocker locker(&s_lock);
        s_pauseImage = backdrop;
        requestRender();
    }
}

// Le PC dit le jeu à l'écran : cette image le montre-t-elle déjà (gameShown) ? Fil du décodeur.
static void findGameImage(const AVFrame* frame)
{
    static Uint32 lookedAt = 0;
    const Uint32 now = SDL_GetTicks();
    if (!s_wantGameImage || now - lookedAt < GAME_IMAGE_EVERY) {
        return;
    }
    lookedAt = now;
    const QImage small = snapshot(frame, 8);
    const bool image = small.isNull() || StreamPainter::showsSomething(small);   // (format illisible : on montre)
    QMutexLocker locker(&s_lock);
    if (s_wantGameImage) {      // (sinon l'attente a changé pendant l'examen)
        s_gameFrame = true;
        s_gameImage = image;
        s_wantGameImage = !image;
    }
}

void StreamMenu::offerFrame(const AVFrame* frame)
{
    captureIfWanted(frame);
    const uint64_t nowUs = LiGetMicroseconds();
    if (s_lastFrameUs != 0) {
        s_gaps.append((nowUs - s_lastFrameUs) / 1000.0);
    }
    s_lastFrameUs = nowUs;
    s_frameWidth = frame->width;
    s_frameHeight = frame->height;
    uint32_t rtt = 0, variance = 0;
    if (LiGetEstimatedRttInfo(&rtt, &variance)) {
        s_rttPeak = qMax(s_rttPeak, rtt);
    }
    // Cette image portera l'overlay en cours : rien à réafficher.
    s_lastFrameTicks = SDL_GetTicks();
    s_repeat = false;
    av_frame_free(&s_lastFrame);
    s_lastFrame = av_frame_clone(frame);
    // Première image du flux : elle sort du noir, comme le flux y rentre en partant.
    if (!s_fadedIn.exchange(true)) {
        // Mesures du lancement : même horloge que les « [launch] » de ConsoleHome.
        qInfo("[launch] t=%lld : première image du flux", QDateTime::currentMSecsSinceEpoch());
        // drm_prime, vaapi… : l'image reste dans la puce ; nv12, yuv420p… : elle passe par le processeur.
        const AVPixFmtDescriptor* format = av_pix_fmt_desc_get(AVPixelFormat(frame->format));
        qInfo("[flux] images %s %dx%d : %s", format ? format->name : "?", frame->width, frame->height,
              format && (format->flags & AV_PIX_FMT_FLAG_HWACCEL) ? "décodeur matériel"
                                                                  : "en mémoire (décodage logiciel, ou copie)");
        QMutexLocker locker(&s_lock);
        attach();   // le minuteur qui surveille aussi les gels (micWatchTick)
        // La taille de la fenêtre du flux, en pixels : sans elle, la carte d'un gel prendrait le
        // mode d'affichage (en points sous un bureau à l'échelle : les deux tiers de l'écran).
        if (!s_launchWanted || s_screen.isEmpty()) s_screen = screenSize();
        const Uint32 now = SDL_GetTicks();
        if (s_sessionWatch && s_sessionTimer == 0) {
            AudioMixerClient::instance()->watchLaunch(true);
            s_sessionTimer = SDL_AddTimer(SESSION_POLL_MS, sessionTick, nullptr);
        }
        if (s_launchWanted) {
            // Le jeu n'est pas encore à l'écran du PC : le rideau reste, l'écran de lancement par-dessus,
            // posé dès cette image (l'écran de l'accueil qu'il prolonge vient de partir).
            s_launchWanted = false;
            s_launchWait = true;
            s_launchWaitAt = now;
            s_launchImage = StreamPainter::launchImage(s_launchSource, s_screen);
            s_curtain.set(1);
            s_launchShow.set(1);
            // Poser le rideau avant de confier cette première image au moteur vidéo.
            if (SDL_Surface* surface = menuSurface(::frame(now), s_screen)) {
                s_session->getOverlayManager().setOverlaySurface(Overlay::OverlayDebug, surface);
                SDL_Event ready = {};
                ready.type = SDL_USEREVENT;
                ready.user.code = LaunchPainted;
                ready.user.data1 = s_session;
                SDL_PushEvent(&ready);
            }
            requestRender();
        }
        else if (!s_reducedMotion) {
            s_curtain.set(1);
            s_curtain.go(0, STREAM_FADE_IN, now, QEasingCurve::OutCubic);
            requestRender();
        }
    }

    capturePauseBackdrop(frame);
    findGameImage(frame);

    if (!s_wantFrame || !s_wantFrame.exchange(false)) {
        return;
    }
    QSize screen;
    {
        QMutexLocker locker(&s_lock);
        if (!s_open) {
            return;
        }
        screen = s_screen;
    }
    const QImage small = snapshot(frame, 8);
    if (small.isNull() || screen.isEmpty()) {
        return;   // le voile reste
    }
    const QImage backdrop = StreamPainter::blurred(small, screen);
    QMutexLocker locker(&s_lock);
    if (s_open) {
        const Uint32 now = SDL_GetTicks();
        s_backdrop = backdrop;
        if (s_blurMix.to < 1) {
            s_blurMix.go(1, BLUR_FADE, now);
        }
        requestRender();
    }
}

AVFrame* StreamMenu::frameToRepeat()
{
    if (s_lastFrame != nullptr) {
        capturePauseBackdrop(s_lastFrame);   // gel : pas d'autre image à flouter
    }
    if (s_shotWanted) {
        captureIfWanted(s_lastFrame);   // le PC n'envoie rien : la dernière image fera l'affaire
    }
    if (!s_repeat.exchange(false) || s_lastFrame == nullptr) {
        return nullptr;
    }
    AVFrame* copy = av_frame_clone(s_lastFrame);
    if (copy != nullptr) {
        copy->pkt_dts = LiGetMicroseconds();   // le Pacer y mesure l'attente de l'image
    }
    return copy;
}

void StreamMenu::releaseFrame()
{
    av_frame_free(&s_lastFrame);
    s_log.close();             // la session suivante aura son fichier
    s_gaps.clear();
    s_lastFrameUs = 0;
    s_rttPeak = 0;
}
