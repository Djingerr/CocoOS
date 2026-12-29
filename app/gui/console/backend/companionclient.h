#pragma once

// CompanionClient — pont console → HostCompanion (voir ../../../../HostCompanion,
// docs/protocol.md : la SOURCE DE VÉRITÉ du protocole). Vit côté console (fork
// moonlight-qt) et n'est compilé QUE dans le build `embedded` (CONSOLE_UI), comme
// le reste de app/gui/console/. Aucune dépendance depuis le build vanilla (§4 du
// CLAUDE.md console : fichiers neufs, isolés, coutures minuscules).
//
// Découpage en tranches (cette classe grossit par tranches indépendantes) :
//   Tranche 1 (FAITE) : découverte mDNS de `_hostcompanion._tcp`, GET /v1/info
//     (capture du fingerprint cert, pinning TOFU), appairage par code à 6 chiffres
//     (/v1/pair/start + /v1/pair/confirm), persistance du token (QSettings).
//   Tranche 2 (CE FICHIER) : GET /v1/library (+ etag, copie disque), images de
//     fond 16:9 et logos en cache disque (GET /v1/media/{id}/bg|logo), WebSocket
//     /v1/events (reçoit LAUNCH_STATE/UPDATE_*/READY/GAME_*/LIBRARY_UPDATED) avec
//     reconnexion à backoff.
//   Tranche 3 (à venir) : recâblage du lancement — POST /v1/launch → attente de
//     READY en WS → ALORS seulement StreamSegue (remplace le launch Apollo direct
//     de ConsoleHome.launchApp, cf P0-2 de l'audit) + écran de saisie du PIN.

#include <QObject>
#include <QString>
#include <QByteArray>
#include <QHostAddress>
#include <QVector>
#include <QVariant>
#include <QJsonArray>
#include <QHash>
#include <QSet>
#include <QSharedPointer>
// QSslError doit être COMPLET (pas seulement forward-déclaré) : il apparaît dans
// la signature du slot onSslErrors(QList<QSslError>) et le MOC (Qt6) génère un
// QMetaType pour chaque type d'argument → type incomplet = échec de compilation
// de moc_companionclient.cpp.
#include <QSslError>

#include <QSslCertificate>
#include <qmdnsengine/server.h>
#include <qmdnsengine/browser.h>
#include <qmdnsengine/service.h>
#include <qmdnsengine/resolver.h>

class QNetworkAccessManager;
class QNetworkRequest;
class QNetworkReply;
class QWebSocket;
class QTimer;
class QThread;
class MicStreamer;

class CompanionClient : public QObject
{
    Q_OBJECT

    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(QObject* mic READ mic CONSTANT)
    // Jaquettes à la taille de l'écran (coverprovider.h, ajouté au moteur avec ce client) ; suivi de l'adresse encodée.
    Q_PROPERTY(QString coverProvider READ coverProvider CONSTANT)
    Q_PROPERTY(QString hostName READ hostName NOTIFY stateChanged)
    Q_PROPERTY(QString hostAddress READ hostAddress NOTIFY stateChanged)
    Q_PROPERTY(QString certFingerprint READ certFingerprint NOTIFY stateChanged)
    Q_PROPERTY(bool paired READ paired NOTIFY stateChanged)
    Q_PROPERTY(QString libraryEtag READ libraryEtag NOTIFY libraryChanged)
    // Magasins dont le compte était connecté sur le PC et ne l'est plus (« Steam »…), selon /v1/library.
    Q_PROPERTY(QStringList reconnect READ reconnect NOTIFY libraryChanged)
    // Mise à jour de HostCompanion sur le PC (GET /v1/update : current, available, notes, automatic, state) ;
    // vide : le PC ne sait pas se mettre à jour.
    Q_PROPERTY(QVariantMap hostUpdate READ hostUpdate NOTIFY hostUpdateChanged)
    // Versions (GET /v1/info, protocol.md §0). `tooOld` : "host" ou "console", celle des deux qu'il faut mettre à jour
    // pour qu'elles se comprennent ; vide : tout va bien. Tant qu'il n'est pas vide, le Companion n'est pas utilisé.
    Q_PROPERTY(QString hostVersion READ hostVersion NOTIFY versionChanged)
    Q_PROPERTY(QString tooOld READ tooOld NOTIFY versionChanged)
    // Langue de la console (fr, en) : les fiches de /v1/library dans cette langue (protocol.md §3).
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    // Nom de cette console, envoyé avec chaque requête authentifiée (protocol.md §2) ; vide : pas envoyé.
    Q_PROPERTY(QString consoleName READ consoleName WRITE setConsoleName NOTIFY consoleNameChanged)
    Q_PROPERTY(qint64 hostFreeBytes READ hostFreeBytes NOTIFY hostStorageChanged)   // -1 : inconnue
    Q_PROPERTY(bool eventsConnected READ eventsConnected NOTIFY eventsConnectedChanged)

public:
    enum State {
        Idle,         // rien en cours
        Discovering,  // browser mDNS actif, host pas encore trouvé/joignable
        Found,        // host découvert + /v1/info OK (fingerprint connu) — prêt à appairer
        Pairing,      // pair/start envoyé, en attente du code utilisateur
        Paired,       // token obtenu et persisté
        Error
    };
    Q_ENUM(State)

    explicit CompanionClient(QObject* parent = nullptr);
    ~CompanionClient() override;

    State state() const { return m_state; }
    QString hostName() const { return m_hostName; }
    QString hostAddress() const { return m_hostAddress.toString(); }
    QString certFingerprint() const { return m_certFingerprint; }
    bool paired() const { return !m_token.isEmpty(); }
    QString libraryEtag() const { return m_libraryEtag; }
    QStringList reconnect() const { return m_reconnect; }
    QVariantMap hostUpdate() const { return m_hostUpdate; }
    QString hostVersion() const { return m_hostVersion; }
    QString tooOld() const { return m_tooOld; }
    QString language() const { return m_language; }
    void setLanguage(const QString& language);
    QString consoleName() const { return m_consoleName; }
    void setConsoleName(const QString& name);
    bool eventsConnected() const { return m_eventsConnected; }

    // --- Tranche 1 : découverte + appairage (invoqués depuis QML) ---

    // Démarre le browser mDNS (_hostcompanion._tcp.local.). À la découverte,
    // résout l'adresse puis appelle GET /v1/info (émet discovered + passe en Found).
    Q_INVOKABLE void startDiscovery();

    // Repli si mDNS échoue (Tailscale / IP directe) : cible un host explicitement
    // puis GET /v1/info.
    Q_INVOKABLE void connectToHost(const QString& address, quint16 port = 47920);

    // POST /v1/pair/start { deviceName }. Le host génère un code à 6 chiffres
    // affiché de SON côté (toast tray) ; émet pairingStarted(expiresInSec).
    Q_INVOKABLE void startPairing(const QString& deviceName);

    // POST /v1/pair/confirm { pairingId, code }. Succès → token persisté + paired().
    Q_INVOKABLE void confirmPairing(const QString& code);

    // Oublie le host appairé (token, fingerprint, adresse) — « Oublier ce PC » — et le lui dit
    // (DELETE /v1/pair), sans attendre sa réponse : hostForgotten() quand il a répondu, ou pas (10 s au plus).
    Q_INVOKABLE void forgetHost();
    // Remise à zéro de la console : nouvelle identité Moonlight (ConsoleIdentity::renew). Après forgetHost().
    Q_INVOKABLE void renewIdentity();

    // --- Tranche 2 : bibliothèque + événements ---

    // GET /v1/library (Bearer + If-None-Match). 200 → maj du cache + libraryChanged ;
    // 304 → rien. Appelé automatiquement après appairage et sur LIBRARY_UPDATED.
    Q_INVOKABLE void refreshLibrary();
    // La place libre sur les disques de jeux du PC (GET /v1/storage).
    Q_INVOKABLE void refreshStorage();
    qint64 hostFreeBytes() const { return m_hostFreeBytes; }
    // Réveil de la console : liaisons mortes abandonnées, WebSocket rouvert, bibliothèque relue.
    Q_INVOKABLE void resync();

    // Snapshot courant : liste de GameInfo (QVariantMap) telle que protocol.md §4, plus
    // `background` et `logo` : URL file:// de l'image de fond 16:9 (média `bg`) et du
    // logo du jeu (média `logo`) une fois en cache disque, vides sinon. L'Image QML ne
    // sait pas poser l'en-tête Bearer : elle lit cette copie locale. Chaque image
    // arrivée émet libraryChanged().
    Q_INVOKABLE QVariantList games() const;

    // (Dé)connecte le WebSocket /v1/events. connectEvents() est aussi appelé seul
    // dès que le host appairé est joignable (fetchInfo OK).
    Q_INVOKABLE void connectEvents();
    Q_INVOKABLE void disconnectEvents();

    // --- Tranche 3 : lancement (recâble le launch Apollo direct de ConsoleHome) ---

    // POST /v1/launch { gameId } → la suite arrive en WS (launchStateChanged, READY…).
    Q_INVOKABLE void launch(const QString& gameId);
    // POST /v1/launch/{id}/update { accept } — réponse au dialog de mise à jour.
    Q_INVOKABLE void respondUpdate(bool accept);
    // POST /v1/launch/{id}/cancel — abandon avant le stream (bouton B).
    Q_INVOKABLE void cancelLaunch();
    // 409 SESSION_ACTIVE d'une session fantôme (launchFailed porte son sessionId) : POST …/cancel,
    // puis launch(gameId) une fois la réponse reçue, sauf si B a annulé entre-temps.
    Q_INVOKABLE void cancelAndLaunch(const QString& sessionId, const QString& gameId);
    // Un flux Moonlight tourne (jeu du Companion ou non : Discord sur le bureau…) : le micro part
    // vers le PC pendant tout le flux, comme en READY / STREAMING.
    Q_INVOKABLE void setStreamActive(bool active);
    // POST /v1/quit — le Companion ferme vraiment le jeu (l'app Apollo le lance détaché : Apollo
    // seul le laisserait tourner). gameQuitDone(true) quand il est revenu au repos (IDLE),
    // gameQuitDone(false) s'il refuse (aucun jeu à lui), ne répond pas ou tarde.
    Q_INVOKABLE void quitGame();
    // POST /v1/pair/moonlight-pin { pin } — le Companion soumet le PIN à Apollo
    // (rend l'appairage Moonlight invisible une fois le Companion appairé).
    Q_INVOKABLE void submitMoonlightPin(const QString& pin);
    // Map nom d'app Apollo (carrousel) → gameId Companion (contrat : noms uniques, §4).
    Q_INVOKABLE QString gameIdForName(const QString& appName) const;

    // --- Téléchargement à distance d'un jeu non installé (protocol.md /v1/downloads) ---
    // La suite arrive en WS (downloadStateChanged) ; un refus émet downloadFailed.
    Q_INVOKABLE void download(const QString& gameId);       // lance, ou reprend après une pause
    Q_INVOKABLE void pauseDownload(const QString& gameId);
    Q_INVOKABLE void cancelDownload(const QString& gameId); // supprime aussi les fichiers sur le PC
    // POST /v1/games/{id}/uninstall — désinstalle le jeu du PC ; la suite en uninstallStateChanged.
    Q_INVOKABLE void uninstall(const QString& gameId);
    // Choix de la jaquette (kind "cover") ou du fond ("bg") : GET /v1/media/{id}/{kind}-{index},
    // l'aperçu de la index-ième de coverChoices / backgroundChoices, mis en cache → artChoiceReady.
    Q_INVOKABLE void fetchArtChoice(const QString& gameId, const QString& kind, int index);
    // POST /v1/games/{id}/art : la jaquette et le fond servis (-1 : inchangé, 0 : par défaut) → artChosen.
    Q_INVOKABLE void chooseArt(const QString& gameId, int cover, int background);
    // POST /v1/games/{id}/art/upload : une image de l'utilisateur (kind "cover" ou "bg") → artChosen.
    Q_INVOKABLE void uploadArt(const QString& gameId, const QString& kind, const QString& path);
    // DELETE …/art/upload : efface la index-ième des choix, une image de l'utilisateur → artRemoved.
    Q_INVOKABLE void removeArt(const QString& gameId, const QString& kind, int index);
    // GET / POST /v1/art/provider : la banque d'images SteamGridDB du PC a-t-elle sa clé ?
    Q_INVOKABLE void fetchArtProvider();                    // → artProvider (rien si le PC ne sait pas)
    // Première configuration. GET /v1/speedtest : ~3 s de téléchargement chronométré → speedTestDone
    // (Mb/s, -1 si la mesure a échoué).
    Q_INVOKABLE void speedTest();
    // GET /v1/libraries → libraries (liste vide et `ok` faux si le PC ne répond pas) ;
    // POST /v1/libraries/connect : la connexion au compte s'ouvre sur l'écran du PC → libraryConnect.
    Q_INVOKABLE void fetchLibraries();
    // Comptes de jeux par profil (protocol.md « Comptes de jeux par profil ») : GET /v1/accounts →
    // accounts({ current, accounts: [{ id, name }] } de Steam ; `ok` faux : PC sans cette capacité) ;
    // POST /v1/accounts/switch → accountSwitch(store, id, state, error), puis en WS ACCOUNT_SWITCH
    // (SWITCHING, DONE, ERROR) ; un refus REST arrive en ERROR avec son code ; POST /v1/accounts/add
    // (la connexion à Steam s'ouvre sur l'écran du PC) → accountAdd.
    Q_INVOKABLE void fetchAccounts();
    Q_INVOKABLE void switchAccount(const QString& store, const QString& id);
    Q_INVOKABLE void addAccount(const QString& store);
    // POST /v1/accounts/steam-key : la clé d'API Web Steam (jeux possédés de chaque compte) → steamApiKeySet
    // (`code` : INVALID_KEY, STEAM_UNAVAILABLE, ou vide).
    Q_INVOKABLE void setSteamApiKey(const QString& key);
    Q_INVOKABLE void connectLibrary(const QString& pluginId);
    // POST /v1/update : l'installer maintenant → hostUpdateRefused, ou la suite dans hostUpdate (UPDATE_STATE).
    Q_INVOKABLE void installHostUpdate();
    Q_INVOKABLE void setArtProviderKey(const QString& key); // → artProviderSet
    // Rapport de dépannage (SupportReport) : celui de la console et, s'il répond, celui du PC (GET /v1/report) → reportReady.
    Q_INVOKABLE void fetchReport();

signals:
    void stateChanged();
    void discovered(const QString& hostName, const QString& address);
    void pairingStarted(int expiresInSec);
    void pairingSucceeded();                  // confirm réussi (≠ propriété `paired`)
    void pairingRevoked();                    // 401 : le PC ne connaît plus notre jeton (oublié ici)
    void moonlightPinFailed(const QString& pin);
    // HOST_TOO_OLD | CONSOLE_TOO_OLD (tooOld) | PAIR_CODE_INVALID | PAIR_EXPIRED | PAIR_RATE_LIMITED (retryAfterSec : délai du host, 429)
    void pairingFailed(const QString& code, int retryAfterSec = 0);
    void errorOccurred(const QString& message);

    void libraryChanged();
    void artProvider(bool configured);
    void speedTestDone(double mbps);
    void libraries(const QVariantList& list, bool ok);
    void accounts(const QVariantMap& steam, bool ok);
    void accountSwitch(const QString& store, const QString& id, const QString& state, const QString& error);
    void accountAdd(bool ok);
    void steamApiKeySet(bool ok, const QString& code);
    void libraryConnect(const QString& pluginId, bool ok);
    void artProviderSet(bool ok);
    void artRemoved(const QString& gameId, int index, bool ok);
    void languageChanged();
    void consoleNameChanged();
    void hostForgotten();                     // après forgetHost() : plus rien à dire au PC, le réseau peut être coupé
    void hostStorageChanged();
    void eventsConnectedChanged();
    void hostUpdateChanged();
    void versionChanged();
    void reportReady(const QString& path);         // vide : pas écrit
    void hostUpdateRefused(const QString& code);   // SESSION_ACTIVE, DOWNLOAD_BUSY, NO_UPDATE, UNREACHABLE

    // Événements poussés par /v1/events (payloads de protocol.md §3).
    void launchStateChanged(const QString& sessionId, const QString& gameId, const QString& state);
    void updateRequired(const QString& sessionId, const QString& gameId, double sizeBytes);
    // `retryInSec` : Steam a raté un essai et réessaie dans tant de secondes ; -1 : il télécharge.
    void updateProgress(const QString& sessionId, double pct, double bytesDone, double bytesTotal, int retryInSec);
    void launchStarted(const QString& sessionId);   // POST /v1/launch accepté
    void launchReady(const QString& sessionId, const QString& apolloAppId);
    // SESSION_ACTIVE : `sessionId` est celui de la session qui tient le PC (vide si le PC ne le dit pas).
    void launchFailed(const QString& sessionId, const QString& code, const QString& message);
    void gameStarted(const QString& gameId);
    void gameStopped(const QString& gameId, int playtimeSessionSec);
    void gameQuitDone(bool closed);
    // DOWNLOAD_STATE : state ∈ QUEUED | DOWNLOADING | PAUSED | DONE | CANCELLED (un état inconnu arrive
    // comme DOWNLOADING ; bytesTotal 0 = taille inconnue, QUEUED toujours). `error` : code d'un échec
    // côté PC (CANCELLED seulement : EPIC_NOT_LOGGED_IN, NOT_ENOUGH_SPACE, STEAM_BUSY…) ; vide si
    // l'annulation est voulue.
    void downloadStateChanged(const QString& gameId, const QString& state, double bytesDone, double bytesTotal,
                              const QString& error);
    // SESSION_ACTIVE, STEAM_UNAVAILABLE, DOWNLOAD_BUSY, EPIC_NOT_LOGGED_IN, STEAM_ACCOUNT_MISMATCH… ; `details` : pour ce dernier,
    // libraryAccount et steamAccount (noms affichés, chacun absent s'il est inconnu).
    void downloadFailed(const QString& gameId, const QString& code, const QVariantMap& details);
    // UNINSTALL_STATE : state ∈ UNINSTALLING | DONE | FAILED ; un refus REST émet uninstallFailed.
    void uninstallStateChanged(const QString& gameId, const QString& state);
    void uninstallFailed(const QString& gameId, const QString& code);
    void artChoiceReady(const QString& gameId, const QString& kind, int index, const QString& url); // url vide : échec
    void artChosen(const QString& gameId, bool ok);

private slots:
    void onServiceAdded(const QMdnsEngine::Service& service);
    void onAddressResolved(const QHostAddress& address);
    void onSslErrors(QNetworkReply* reply, const QList<QSslError>& errors);
    void onWsConnected();
    void onWsDisconnected();
    void onWsTextMessage(const QString& message);

    QString coverProvider() const { return QStringLiteral("image://jaquette/"); }
    QObject* mic() const;   // MicController : le même, à l'accueil et dans le menu en jeu

private:
    void setState(State s);
    void fetchInfo();                         // GET /v1/info
    void fetchHostUpdate();                   // GET /v1/update
    void setHostUpdate(const QVariantMap& update);
    void setVersion(const QString& hostVersion, const QString& tooOld);
    QString baseUrl() const;                  // https://<host>:<port>
    bool targetLocked() const;                // adresse non modifiable par mDNS / connectToHost
    QNetworkRequest authedRequest(const QString& path) const; // + Authorization: Bearer
    void pinTofu(const QString& fingerprintHex, bool* ignore); // applique la confiance TOFU
    void scheduleReconnect();
    void loadPersisted();
    void persist();
    void sendLaunchCancel(const QString& sessionId);
    void revokePairing();
    void unpairFromHost();
    void unpairDone();
    void emitReady(const QString& sessionId, const QString& apolloAppId);   // une fois par session
    void cacheMedia();                        // indexe le cache, télécharge ce qui manque
    bool storeImage(const QByteArray& bytes, const QString& file); // image valide, cache sous 256 Mo
    void downloadRequest(const QString& gameId, bool cancel, const QString& suffix); // /v1/downloads/…

    // Réseau (TLS auto-signé → pinning TOFU sur le SHA-256 du cert DER)
    QNetworkAccessManager* m_nam = nullptr;
    QSslCertificate m_peerCertificate;
    bool m_infoInFlight = false;
    QVariantMap m_hostUpdate;
    QString m_hostVersion;
    QString m_tooOld;
    bool m_infoVerified = false;
    bool m_libraryInFlight = false;
    qint64 m_hostFreeBytes = -1;
    bool m_libraryRefreshPending = false;
    QString m_pinnedFingerprint;              // vide tant que pas appairé (TOFU non figé)

    // Découverte mDNS — calquée sur ComputerManager/MdnsPendingComputer (backend/)
    QSharedPointer<QMdnsEngine::Server> m_mdnsServer;
    QMdnsEngine::Browser* m_browser = nullptr;
    QMdnsEngine::Resolver* m_resolver = nullptr;

    // Micro vers le host, le temps d'une session (READY, puis STREAMING)
    void updateMic();
    QThread* m_micThread = nullptr;
    MicStreamer* m_mic = nullptr;
    bool m_micSession = false;  // READY ou STREAMING
    bool m_streamActive = false; // un flux Moonlight, quel qu'il soit (setStreamActive)

    // WebSocket /v1/events + reconnexion à backoff (1s → 2s → 5s, plafond 5s)
    QWebSocket* m_ws = nullptr;
    QTimer* m_reconnectTimer = nullptr;
    QTimer* m_libraryTimer = nullptr;   // relevé de secours de la bibliothèque (voir onWsConnected)
    QTimer* m_quitTimer = nullptr;      // quitGame() en cours : délai avant gameQuitDone(false)
    void finishQuit(bool closed);
    bool m_eventsConnected = false;
    bool m_wantEvents = false;                // on souhaite rester connecté (pilote la reco)
    int m_reconnectDelayMs = 1000;
    QTimer* m_connectTimer = nullptr;   // une tentative sans réponse est abandonnée, puis refaite
    int m_connectTimeoutMs = 15000;

    // Host courant
    State m_state = Idle;
    QString m_hostName;
    QByteArray m_mdnsHostname;                 // nom mDNS à résoudre (xxx.local.)
    QHostAddress m_hostAddress;
    quint16 m_port = 47920;
    QString m_certFingerprint;                 // fingerprint vu lors du dernier /v1/info

    // Appairage
    QString m_pairingId;
    QString m_pendingDeviceName;
    QString m_token;                           // Bearer, persisté (QSettings)

    // Lancement (session courante côté host)
    QString m_launchSessionId;
    int m_launchSerial = 0;                    // numéro du dernier POST /v1/launch
    int m_cancelledSerial = 0;                 // B avant la réponse 200 : annulés jusqu'à ce numéro
    bool m_launchInFlight = false;             // le dernier POST /v1/launch attend sa réponse
    QStringList m_earlyLaunchEvents;           // WS arrivé avant la réponse du POST courant
    QString m_readySessionId;                  // launchReady déjà émis pour cette session

    // Bibliothèque (snapshot + etag), gardée sur disque pour être là dès le démarrage
    QJsonArray m_libraryGames;
    QString m_libraryEtag;
    QStringList m_reconnect;
    QString m_language = QStringLiteral("fr");
    QString m_consoleName;
    int m_unpairing = 0;                       // forgetHost() pas encore suivis de hostForgotten()

    // Cache disque : bibliothèque et images de fond (QStandardPaths::CacheLocation)
    QString m_cacheDir;
    QHash<QString, QString> m_media;          // "<kind>:<gameId>" → URL file:// de l'image en cache
    QSet<QString> m_mediaRequests;            // fichiers en cours de téléchargement
};
