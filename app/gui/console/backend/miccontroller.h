#pragma once

// MicController — l'état du micro, pour l'accueil (QML) et le menu en jeu (docs/design/micro/SPEC.md §1).
//
// Pendant un flux, le fil principal ne traite plus les événements Qt (Session::exec) : tout ce que
// le fil du micro écrit ici est atomique, lu par StreamMenu sans passer par un signal. Les
// notifications vers QML, elles, partent toujours du fil principal et attendent le retour à l'accueil.

#include <QObject>
#include <QMutex>
#include <QVector>

#include <atomic>

namespace MicLevel {

const double FLOOR_DB = -90;     // silence numérique
const double SILENCE_DB = -60;   // bas de l'échelle : en dessous, « Silence »
const double GOOD_FROM_DB = -24;
const double LOUD_FROM_DB = -9;
const double TOO_LOUD_FROM_DB = -3;

// Dans l'ordre : l'état ne redescend qu'après un délai (MicLevelState).
enum State { Silence, TooLow, Good, Loud, TooLoud };

double toDb(double linear);
State stateFor(double db);

}

// Crête affichée : monte aussitôt, redescend de 60 dB en 300 ms. Trait de crête : tenu 1,5 s, puis 20 dB/s.
class MicBallistics
{
public:
    void reset();
    void feed(double peakDb, qint64 nowMs);
    double levelDb() const { return m_level; }
    double peakDb() const { return m_peak; }

private:
    double m_level = MicLevel::FLOOR_DB;
    double m_peak = MicLevel::FLOOR_DB;
    qint64 m_lastMs = -1;
    qint64 m_peakAtMs = 0;
};

// Pas de clignotement : l'état monte aussitôt, ne redescend qu'après 400 ms au-dessous de son seuil.
class MicLevelState
{
public:
    void reset();
    MicLevel::State update(double db, qint64 nowMs);

private:
    MicLevel::State m_state = MicLevel::Silence;
    qint64 m_belowSinceMs = -1;
};

// SPEC §7 : RMS > −40 dBFS pendant au moins 400 ms sur une fenêtre de 1 s, puis 45 s de silence.
class MicVoiceDetector
{
public:
    void reset();
    bool feed(double rmsDb, qint64 nowMs);

private:
    QVector<qint64> m_loud;     // trames de 20 ms au-dessus du seuil, dans la fenêtre
    qint64 m_firedAtMs = -1;
};

class MicController : public QObject
{
    Q_OBJECT

    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool supported READ supported NOTIFY changed)
    Q_PROPERTY(bool sending READ sending WRITE setSending NOTIFY changed)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY changed)
    Q_PROPERTY(double gain READ gain WRITE setGain NOTIFY changed)
    Q_PROPERTY(double levelDb READ levelDb NOTIFY levelChanged)
    Q_PROPERTY(double peakDb READ peakDb NOTIFY levelChanged)
    Q_PROPERTY(int levelState READ levelState NOTIFY levelChanged)
    Q_PROPERTY(bool monitoring READ monitoring NOTIFY changed)
    Q_PROPERTY(bool headset READ headset NOTIFY changed)
    Q_PROPERTY(int source READ source WRITE setSource NOTIFY changed)
    Q_PROPERTY(int hostReceiving READ hostReceiving NOTIFY changed)
    Q_PROPERTY(bool badge READ badge WRITE setBadge NOTIFY changed)
    Q_PROPERTY(bool voiceAlert READ voiceAlert WRITE setVoiceAlert NOTIFY changed)
    Q_PROPERTY(bool introShown READ introShown WRITE setIntroShown NOTIFY changed)

public:
    enum Status {
        Inactive,
        Connecting,
        Active,
        Unavailable,    // périphérique absent côté PC (4503)
        NoDevice        // aucun micro côté console
    };
    Q_ENUM(Status)
    enum Source { Auto, Builtin, Headset };
    Q_ENUM(Source)
    enum HostReceiving { ReceivingUnknown, ReceivingOk, ReceivingFailed };
    Q_ENUM(HostReceiving)
    // Là où M'écouter est permis (SPEC §6.4).
    enum MonitorContext { NoContext, PanelContext, SettingsContext };
    Q_ENUM(MonitorContext)

    static MicController* instance();

    bool available() const { return m_supported && m_status != NoDevice; }

    bool sending() const { return m_sending; }
    void setSending(bool sending);

    bool muted() const { return m_muted; }
    void setMuted(bool muted);
    Q_INVOKABLE void toggleMuted() { setMuted(!muted()); }
    Q_INVOKABLE void retry() { emit retryWanted(); }

    double gain() const { return m_gain; }
    void setGain(double gain);      // par pas de 0,05

    double levelDb() const { return m_levelDb; }
    double peakDb() const { return m_peakDb; }
    int levelState() const { return m_levelState; }

    bool monitoring() const { return m_monitoring; }
    bool monitoringAllowed() const;
    // Refusé hors du panneau et des Réglages, ou micro coupé. Renvoie l'état obtenu.
    Q_INVOKABLE bool setMonitoring(bool on);
    // Quitter le contexte arrête M'écouter : fermeture du panneau, sortie de la page, reprise du
    // jeu, veille, fin du flux, perte du focus passent toutes par NoContext.
    Q_INVOKABLE void setMonitorContext(int context);
    int monitorContext() const { return m_context; }

    // Un écran montre le niveau : la capture locale tourne, le niveau est publié.
    Q_INVOKABLE void setObserved(bool observed);
    bool observed() const { return m_observed; }
    bool localCaptureWanted() const { return m_observed || m_monitoring; }

    bool headset() const { return m_headset; }
    int source() const { return m_source; }
    void setSource(int source);
    int hostReceiving() const { return m_hostReceiving; }

    bool badge() const { return m_badge; }
    void setBadge(bool badge);
    bool voiceAlert() const { return m_voiceAlert; }
    void setVoiceAlert(bool alert);
    bool introShown() const { return m_introShown; }
    void setIntroShown(bool shown);

    bool supported() const { return m_supported; }
    void setSupported(bool supported);  // capacité « mic » du host

    Status status() const { return m_status; }

    // Fil du micro.
    void setStatus(Status status);
    void setHostReceiving(HostReceiving receiving);
    void publishLevel(double levelDb, double peakDb, MicLevel::State state);
    void syncSystemMute(bool systemMuted);  // le bouton du système : PipeWire fait foi
    // Un relevé antérieur à une commande locale ne doit jamais annuler cette commande.
    quint64 muteRevision() const { return m_muteRevision; }
    bool systemMutePending() const { return m_systemMutePending; }
    void syncSystemMute(bool systemMuted, quint64 revision);
    void systemMuteApplied(quint64 revision);
    void syncHeadset(bool headset);
    void raiseVoiceWhileMuted();

    // Une seule fois par événement (StreamMenu, qui les lit à chaque image).
    bool takeVoiceWhileMuted() { return m_voicePending.exchange(false); }

signals:
    void changed();
    void levelChanged();
    void sendWantedChanged();           // sending ou supported : faut-il ouvrir /v1/mic ?
    void captureNeedChanged();          // observed ou monitoring : faut-il capturer sans envoyer ?
    void monitoringChanged(bool on);
    void sourceChanged();
    void systemMuteWanted(bool muted);
    void retryWanted();                 // « Réessayez depuis le menu en jeu »
    void voiceWhileMuted();

private:
    MicController();
    void notifyChanged();
    void notifyMonitoringChanged(bool on);

    mutable QMutex m_controlLock;  // coupure, contexte et écoute : une seule transition à la fois
    std::atomic<quint64> m_muteRevision { 0 };
    std::atomic<bool> m_systemMutePending { false };
    std::atomic<bool> m_changedPending { false };
    std::atomic<bool> m_levelPending { false };
    std::atomic<bool> m_sending { true };
    std::atomic<bool> m_muted { false };
    std::atomic<double> m_gain { 0.7 };
    std::atomic<double> m_levelDb { MicLevel::FLOOR_DB };
    std::atomic<double> m_peakDb { MicLevel::FLOOR_DB };
    std::atomic<int> m_levelState { MicLevel::Silence };
    std::atomic<bool> m_monitoring { false };
    std::atomic<int> m_context { NoContext };
    std::atomic<bool> m_observed { false };
    std::atomic<bool> m_headset { false };
    std::atomic<int> m_source { Auto };
    std::atomic<int> m_hostReceiving { ReceivingUnknown };
    std::atomic<bool> m_badge { true };
    std::atomic<bool> m_voiceAlert { true };
    std::atomic<bool> m_introShown { false };
    std::atomic<bool> m_supported { false };
    std::atomic<Status> m_status { Inactive };
    std::atomic<bool> m_voicePending { false };
    std::atomic<bool> m_systemSeen { false };
};
