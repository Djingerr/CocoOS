#pragma once

// Micro console → PC (HostCompanion docs/protocol.md, WebSocket /v1/mic). Indépendant de la
// session Moonlight : le micro n'interrompt jamais le stream.
//
// Capture par pw-record plutôt que SDL : le rendu audio de Moonlight (sdlaud.cpp) exige que le
// sous-système audio de SDL ne soit pas déjà initialisé quand le flux démarre.

#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include "miccontroller.h"

struct OpusEncoder;
class MicSystem;
class QProcess;
class QTimer;
class QWebSocket;

// PCM 48 kHz mono s16 → trames du protocole : en-tête de 8 octets + une trame Opus de 20 ms.
class MicFrameBuilder
{
public:
    static constexpr int SAMPLES_PER_FRAME = 960;
    static constexpr int HEADER_BYTES = 8;
    static constexpr int MAX_FRAME_BYTES = 1500;

    struct Options {
        double gain = 1;        // « Volume du micro »
        bool muted = false;     // le PC ne reçoit que du silence ; seq et tsSamples continuent
        bool encode = true;     // faux : capture locale seule, rien à envoyer
    };
    struct Level {
        double peakDb;          // après le gain : ce que reçoit le PC
        double rawRmsDb;        // avant : la détection de voix entend même micro coupé
    };

    MicFrameBuilder();
    ~MicFrameBuilder();
    MicFrameBuilder(const MicFrameBuilder&) = delete;
    MicFrameBuilder& operator=(const MicFrameBuilder&) = delete;

    bool isValid() const { return m_encoder != nullptr; }
    void reset();   // nouvelle connexion : seq et tsSamples repartent de 0
    // `levels` et `processed` (le PCM après le gain, pour M'écouter) : facultatifs, par trame.
    QVector<QByteArray> push(const QByteArray& pcm, const Options& options,
                             QVector<Level>* levels = nullptr, QByteArray* processed = nullptr);
    QVector<QByteArray> push(const QByteArray& pcm) { return push(pcm, Options()); }

private:
    OpusEncoder* m_encoder = nullptr;
    QByteArray m_pending;
    quint16 m_sequence = 0;
    quint32 m_timestamp = 0;
};

// Vit sur son propre fil : ni le réseau ni la capture ne peuvent bloquer l'interface.
class MicStreamer : public QObject
{
    Q_OBJECT

public:
    explicit MicStreamer(QObject* parent = nullptr);
    ~MicStreamer() override;

    // Avant start(), pour les tests.
    void setCaptureCommand(const QString& program, const QStringList& arguments);
    void setRetryDelays(const QVector<int>& delaysMs);
    void setOpenTimeout(int ms) { m_openTimeoutMs = ms; }
    void setMonitorCommand(const QString& program, const QStringList& arguments);

public slots:
    // Idempotent. Refuse sans token ni empreinte : jamais de confiance au premier contact ici.
    void start(const QString& host, quint16 port, const QString& token, const QString& pinnedFingerprint);
    void stop();
    // « Réessayez depuis le menu en jeu » (E4) : relance /v1/mic avec les mêmes identifiants.
    void retry();
    // Le micro vu du système (coupure, casque) ; pas dans les tests.
    void startSystem();

private:
    void connectToHost();
    void onConnected();
    void onDisconnected();
    void updateCapture();
    void startCapture();
    void stopCapture();
    void setCaptureTarget(const QString& target);
    void updateMonitor(bool on);
    void stopMonitor();
    void publish(const QVector<MicFrameBuilder::Level>& levels);
    void sendCaptured();
    void failCapture();
    void closeSocket();
    void scheduleRetry();

    QString m_host;
    quint16 m_port = 0;
    QString m_token;
    QString m_pinned;
    bool m_wanted = false;

    QWebSocket* m_socket = nullptr;
    QProcess* m_capture = nullptr;
    QProcess* m_monitor = nullptr;
    MicSystem* m_system = nullptr;
    QTimer* m_retryTimer;
    QTimer* m_silenceTimer;
    QTimer* m_openTimer;
    int m_openTimeoutMs;
    QElapsedTimer m_connectedFor;
    MicFrameBuilder m_builder;

    QString m_program;
    QStringList m_arguments;
    QString m_target;
    QString m_monitorProgram;
    QStringList m_monitorArguments;
    MicBallistics m_ballistics;
    MicLevelState m_levelState;
    MicVoiceDetector m_voice;
    QElapsedTimer m_clock;
    qint64 m_nextLevelAt = 0;
    QVector<int> m_retryDelays;
    int m_retryIndex = 0;
    int m_refusals = 0;
    bool m_captured = false;
    bool m_socketUp = false;
    int m_failures = 0;
};
