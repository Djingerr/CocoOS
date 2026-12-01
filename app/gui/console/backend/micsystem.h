#pragma once

// MicSystem — le micro vu du système, par PipeWire (pactl) : la coupure et la source par défaut.
// Une touche du système (la touche micro du PC, ou toute autre) coupe la source par défaut :
// le système fait foi, et MicController le suit dans les deux sens. Vit sur le fil du micro : le
// fil principal est suspendu pendant un flux. Sans pactl, la coupure reste interne à la console.
// Aucune attente bloquante : les commandes pactl passent une à une, en asynchrone, avec une
// échéance ; le fil du micro garde la capture et le réseau.

#include <QByteArray>
#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

class QProcess;
class QTimer;

struct MicSnapshot {
    bool valid = false;
    QString defaultSource;
    bool defaultSourceMuted = false;
    bool headset = false;           // sortie par défaut : jack, USB ou Bluetooth, pas les haut-parleurs
    QString builtinSource;          // le micro intégré, vide s'il n'y en a pas
    QString headsetSource;          // celui du casque, vide s'il n'y en a pas
    bool builtinMuted = false;
    bool headsetMuted = false;
    // Faux = pas lu (liste absente, source introuvable, champ `mute` manquant) : jamais « ouvert ».
    bool defaultSourceMuteKnown = false;
    bool builtinMuteKnown = false;
    bool headsetMuteKnown = false;
    bool headsetKnown = false;      // la sortie par défaut figurait dans la liste des sorties

    // Pure : les sorties JSON de `pactl --format=json` (info, list sinks, list sources).
    static MicSnapshot parse(const QByteArray& info, const QByteArray& sinks, const QByteArray& sources);
};

class MicSystem : public QObject
{
    Q_OBJECT

public:
    explicit MicSystem(QObject* parent = nullptr);
    ~MicSystem() override;

    void setProgram(const QString& program) { m_program = program; }   // pour les tests
    void start();

signals:
    // Vide : la source par défaut.
    void captureTargetChanged(const QString& target);

private:
    // Une commande pactl en attente. `mute` : set-source-mute, dont les arguments se lisent au
    // moment du départ, pour qu'une demande plus récente passe toujours devant une ancienne.
    struct Job {
        QStringList arguments;
        bool mute = false;
        std::function<void(bool ok, const QByteArray& output)> done;
    };

    void refresh();
    void endRefresh();
    void applySnapshot(const MicSnapshot& snapshot, quint64 revision);
    void applyMute(bool muted);
    QString chosenSource(const MicSnapshot& snapshot) const;
    void enqueue(const Job& job);
    void runNext();
    void finishJob(bool ok);
    void startSubscribe();
    void subscribeEnded(bool programMissing);

    QString m_program;
    bool m_started = false;
    QProcess* m_subscribe = nullptr;
    QByteArray m_subscribeBuffer;
    QElapsedTimer m_subscribeUp;
    QTimer* m_restart;
    int m_restartDelay;
    QTimer* m_debounce;
    QList<Job> m_queue;
    QProcess* m_job = nullptr;
    std::function<void(bool, const QByteArray&)> m_jobDone;
    QTimer* m_jobTimeout;
    QTimer* m_muteRetry;
    int m_muteRetryDelay;
    bool m_muteQueued = false;
    bool m_refreshing = false;
    bool m_refreshAgain = false;
    QString m_target;
    QString m_appliedSource;
};
