#pragma once

// AudioMixerClient — le mélangeur du PC (GET / POST /v1/audio, HostCompanion docs/protocol.md)
// pour le mixeur du menu en jeu (docs/design/mixer/SPEC.md §6). Build `embedded` seulement.
//
// Pendant le flux, Qt est suspendu sur le fil principal : ce client vit sur son propre fil,
// comme MicStreamer. CompanionClient lui passe hôte, port, jeton et empreinte TLS épinglée
// (configure) ; le menu en jeu (fil SDL) lit un instantané sous mutex et y dépose ses réglages,
// sans jamais attendre le réseau. L'écran change tout de suite ; un seul POST en vol par appli,
// la dernière valeur part ensuite ; un GET n'écrase pas une valeur pas encore confirmée.
// Il suit aussi la session de lancement (GET /v1/session, 4 fois par seconde) : le rideau du
// flux attend que le jeu soit à l'écran (StreamMenu). Même fil, même PC, même épinglage.

#include <QElapsedTimer>
#include <QHash>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QString>
#include <QVector>

class QNetworkAccessManager;
class QNetworkReply;
class QThread;
class QTimer;

class AudioMixerClient : public QObject
{
    Q_OBJECT

public:
    enum Status {
        Idle,          // fermé
        Loading,       // ouvert, première réponse attendue
        Ready,         // liste reçue (éventuellement vide)
        Unavailable,   // PC injoignable, 404 (pas de sortie ou Companion ancien), pas appairé
        Unauthorized   // 401 : appairer de nouveau
    };
    struct App {
        QString id;
        QString name;
        double volume = 1;
        bool muted = false;
        bool active = false;   // joue du son (facultatif côté PC)
        bool activeKnown = false;   // le PC fournit `active`
        bool game = false;     // le jeu en cours (facultatif côté PC)
    };
    struct Snapshot {
        Status status = Idle;
        QVector<App> apps;
        quint64 revision = 0;  // change à chaque modification
    };
    // GET /v1/session (HostCompanion docs/protocol.md §2).
    struct Launch {
        bool known = false;        // une réponse du PC est arrivée il y a moins de 2 s (launch())
        QString state;             // "READY", "STREAMING", "ERROR", "IDLE"…
        bool gameVisible = false;  // la fenêtre du jeu a été à l'écran (ne repasse pas à faux)
        bool gameOnScreen = false; // elle y est en ce moment (Companion plus ancien : gameVisible)
        bool steamWaiting = false; // Steam attend une réponse de l'utilisateur (son journal)
        // Un relevé toutes les 100 ms. Cinq réponses positives couvrent une demi-seconde.
        void observeSteam(bool foreground) {
            steamSamples = foreground ? qMin(steamSamples + 1, 5) : 0;
        }
        bool steamPromptStable() const { return steamSamples == 5; }
    private:
        int steamSamples = 0;
    };

    // Le rideau du flux suit l'écran du PC : levé sur la preuve que le jeu y est, retombé dès
    // qu'il en part. `seen` : vu depuis la dernière retombée (levé à la demande, il le reste).
    enum class Curtain { Keep, Lift, Drop };
    static Curtain curtainStep(bool waiting, bool onScreen, bool& seen) {
        if (onScreen) {
            seen = true;
            return waiting ? Curtain::Lift : Curtain::Keep;
        }
        if (waiting || !seen) return Curtain::Keep;
        seen = false;
        return Curtain::Drop;
    }

    // La session est finie sur le PC (états de fin de protocol.md §3) : le flux se ferme. Tout autre
    // état, même inconnu (ajouté plus tard), garde la partie ouverte.
    static bool sessionEnded(const QString& state) {
        return state == QLatin1String("IDLE") || state == QLatin1String("TEARDOWN")
            || state == QLatin1String("ABORTED") || state == QLatin1String("ERROR");
    }

    // Le client partagé, sur son fil (créé au premier appel : depuis le fil principal).
    static AudioMixerClient* instance();

    explicit AudioMixerClient(QObject* parent = nullptr);
    ~AudioMixerClient() override;

    // N'importe quel fil, jamais bloquant.
    Snapshot snapshot() const;
    void open();     // GET tout de suite, puis toutes les secondes
    void close();
    void setVolume(const QString& id, double volume);   // 0..1 ; remet aussi le son
    void setMuted(const QString& id, bool muted);
    Launch launch() const;
    void watchLaunch(bool on);   // GET /v1/session tout de suite, puis toutes les 250 ms

    // Pour les tests.
    void setPollInterval(int ms) { m_pollMs = ms; }
    void setTimeout(int ms) { m_timeoutMs = ms; }

public slots:
    // Fil du client. Vide : non appairé (Unavailable). Idempotent.
    void configure(const QString& host, quint16 port, const QString& token, const QString& pinnedFingerprint);

private slots:
    void pump();     // GET si dû, POST en attente

private:
    struct Change { bool hasVolume = false; double volume = 0; bool hasMuted = false; bool muted = false; };
    void ensureNetwork();
    void requestList();
    void requestLaunch();
    void post(const QString& id, const Change& change);
    void applyList(const QByteArray& body);
    void setStatusLocked(Status status);
    bool pinOk(QNetworkReply* reply) const;
    QString url(const QString& path) const;

    mutable QMutex m_lock;           // tout ce qui suit, sauf mention
    Snapshot m_snapshot;
    bool m_open = false;
    QHash<QString, Change> m_pending;   // réglages pas encore envoyés
    QSet<QString> m_inFlight;           // POST en cours, par appli
    Launch m_launch;
    QElapsedTimer m_launchAt;           // la dernière réponse de /v1/session
    bool m_watchLaunch = false;
    quint64 m_launchGeneration = 0;

    // Fil du client seulement.
    QString m_host;
    quint16 m_port = 0;
    QString m_token;
    QString m_pinned;
    QNetworkAccessManager* m_nam = nullptr;
    QTimer* m_poll = nullptr;
    bool m_listInFlight = false;
    QTimer* m_launchPoll = nullptr;
    bool m_launchInFlight = false;
    int m_pollMs = 1000;
    int m_timeoutMs = 2000;
};
