#include "companionclient.h"

#include <QElapsedTimer>
#include <QUuid>
#include "micstreamer.h"
#include "audiomixerclient.h"
#include "consoleidentity.h"
#include "downloadprotocol.h"
#include "supportreport.h"
#include "version.h"
#include "wskeepalive.h"

#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QAbstractSocket>
#include <QSslError>
#include <QSslConfiguration>
#include <QSslCertificate>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QSettings>
#include <QUrl>
#include <QUrlQuery>
#include <QThread>
#include <QTimer>
#include <QWebSocket>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QDebug>
#include <QBuffer>
#include <QImageReader>
#include <QFileInfoList>
#include <QRegularExpression>

// Réponses bornées même si le serveur ne termine jamais son transfert.
class CompanionNetworkManager : public QNetworkAccessManager
{
public:
    using QNetworkAccessManager::QNetworkAccessManager;
protected:
    QNetworkReply* createRequest(Operation op, const QNetworkRequest& original, QIODevice* data = nullptr) override
    {
        QNetworkRequest request(original);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        auto* reply = QNetworkAccessManager::createRequest(op, request, data);
        const qint64 limit = request.url().path().startsWith(QLatin1String("/v1/media/"))
                ? 16 * 1024 * 1024 : 32 * 1024 * 1024;
        connect(reply, &QIODevice::readyRead, reply, [reply, limit]() {
            if (reply->bytesAvailable() > limit) reply->abort();
        });
        QTimer::singleShot(60000, reply, [reply]() { if (!reply->isFinished()) reply->abort(); });
        return reply;
    }
};

// Identifiant distant devenu segment d'URL : GUID du contrat seulement, formats .NET « D »
// (jeux Playnite) et « N » (pairingId, sessionId : Guid.ToString("N") côté HostCompanion).
static bool validId(const QString& id)
{
    static const QRegularExpression guid(QStringLiteral("^[0-9A-Fa-f]{8}-?[0-9A-Fa-f]{4}-?[0-9A-Fa-f]{4}-?[0-9A-Fa-f]{4}-?[0-9A-Fa-f]{12}$"));
    return guid.match(id).hasMatch();
}

// Clés QSettings (même convention que ConsoleUi/* côté QML console).
static const char* kSettingsGroup   = "ConsoleUi/companion";
static const char* kKeyToken        = "token";
static const char* kKeyFingerprint  = "fingerprint";
static const char* kKeyHostName     = "hostName";
static const char* kKeyHostAddress  = "hostAddress";
static const char* kKeyHostPort     = "hostPort";

static const char* kServiceType     = "_hostcompanion._tcp.local.";

// Dans le dossier de cache : la dernière bibliothèque reçue, et les images de fond.
static const char* kLibraryFile     = "/library.json";

// En-tête des requêtes authentifiées : qui est cette console pour Apollo (protocol.md §2).
static const char* kCertHeader      = "X-Console-Cert";
static const char* kNameHeader      = "X-Console-Name";    // UTF-8 encodé en pourcentage

CompanionClient::CompanionClient(QObject* parent)
    : QObject(parent),
      m_nam(new CompanionNetworkManager(this)),
      m_cacheDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/companion"))
{
    // TLS auto-signé du host → on gère la confiance nous-mêmes (TOFU) dans onSslErrors.
    connect(m_nam, &QNetworkAccessManager::sslErrors, this, &CompanionClient::onSslErrors);
    m_nam->setTransferTimeout(15000);
    connect(m_nam, &QNetworkAccessManager::encrypted, this, [this](QNetworkReply* reply) {
        const auto cert = reply->sslConfiguration().peerCertificate();
        const QString fp = cert.isNull() ? QString() : QString::fromLatin1(cert.digest(QCryptographicHash::Sha256).toHex());
        bool accepted = false;
        pinTofu(fp, &accepted);
        if (!accepted) reply->abort();
        else m_peerCertificate = cert;
    });

    // 401 à une requête portant notre jeton : il a été révoqué (« Désappairer » sur le PC). Un seul
    // passage : le jeton oublié, plus aucune requête authentifiée ne part, donc plus de 401.
    connect(m_nam, &QNetworkAccessManager::finished, this, [this](QNetworkReply* reply) {
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 401 && !m_token.isEmpty()
                && reply->request().rawHeader("Authorization") == QByteArray("Bearer ") + m_token.toUtf8()) {
            revokePairing();
        }
    });

    // Filet de sécurité : LIBRARY_UPDATED perdu (WebSocket coupé, GET échoué pendant que le PC est
    // occupé) laissait la console sur une bibliothèque périmée, par exemple un jeu fini de
    // télécharger encore « non installé ». Le GET est conditionnel (If-None-Match) : 304 s'il n'a rien changé.
    m_libraryTimer = new QTimer(this);
    m_libraryTimer->setInterval(20000);
    connect(m_libraryTimer, &QTimer::timeout, this, &CompanionClient::refreshLibrary);
    // /v1/quit : le Companion force la fermeture au bout de 10 s (QuitGracePeriod), puis IDLE.
    m_quitTimer = new QTimer(this);
    m_quitTimer->setSingleShot(true);
    m_quitTimer->setInterval(20000);
    connect(m_quitTimer, &QTimer::timeout, this, [this]() {
        qInfo() << "CompanionClient: /v1/quit sans retour au repos";
        emit gameQuitDone(false);
    });
    // Reconnexion WebSocket à backoff (protocol.md §3 : 1s → 2s → 5s, plafond 5s).
    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    connect(m_reconnectTimer, &QTimer::timeout, this, [this]() {
        if (m_wantEvents && !m_eventsConnected) {
            connectEvents();
        }
    });

    // Tentative partie vers un PC éteint, ou dont le Companion n'écoute pas encore (le pare-feu de Windows
    // se tait) : TCP ne la répète que de plus en plus rarement (32 s et plus), alors qu'il vient de démarrer.
    m_connectTimer = new QTimer(this);
    m_connectTimer->setSingleShot(true);
    connect(m_connectTimer, &QTimer::timeout, this, [this]() {
        if (m_ws && m_ws->state() == QAbstractSocket::ConnectingState) {
            m_ws->abort();
            if (!m_reconnectTimer->isActive()) {
                scheduleReconnect();
            }
        }
    });

    // Micro : réseau et capture sur leur propre fil.
    m_micThread = new QThread(this);
    m_mic = new MicStreamer;
    m_mic->moveToThread(m_micThread);
    connect(m_micThread, &QThread::finished, m_mic, &QObject::deleteLater);
    connect(MicController::instance(), &MicController::sendWantedChanged, this, &CompanionClient::updateMic);
    m_micThread->start();
    QMetaObject::invokeMethod(m_mic, "startSystem", Qt::QueuedConnection);

    loadPersisted();
}

CompanionClient::~CompanionClient()
{
    QMetaObject::invokeMethod(m_mic, "stop", Qt::BlockingQueuedConnection);
    m_micThread->quit();
    m_micThread->wait();
    delete m_browser;
    delete m_resolver;
    // m_mdnsServer (QSharedPointer) et m_nam (enfant QObject) se libèrent seuls.
}

void CompanionClient::setState(State s)
{
    if (m_state == s) {
        return;
    }
    m_state = s;
    emit stateChanged();
}

QString CompanionClient::baseUrl() const
{
    QUrl url;
    url.setScheme(QStringLiteral("https"));
    url.setHost(m_hostAddress.toString());
    url.setPort(m_port);
    return url.toString();
}

// SEC-A-11 : le fichier des réglages (jeton, clé Moonlight) lisible par son seul propriétaire,
// AVANT d'y écrire un secret ; créé vide s'il n'existe pas. QSaveFile, qui le réécrit, garde ses droits.
static bool makeSettingsPrivate(const QString& path)
{
    const QFileDevice::Permissions owner = QFileDevice::ReadOwner | QFileDevice::WriteOwner;
    QFile file(path);
    if (!file.exists() && QDir().mkpath(QFileInfo(path).absolutePath())) {
        (void)file.open(QIODevice::WriteOnly | QIODevice::NewOnly, owner);   // échec : signalé ci-dessous
    }
    if (!QFile::setPermissions(path, owner)) {
        qWarning() << "CompanionClient: droits du fichier des réglages non restreints :" << path;
        return false;
    }
    return true;
}

void CompanionClient::loadPersisted()
{
    QSettings settings;
    settings.beginGroup(kSettingsGroup);
    m_token             = settings.value(kKeyToken).toString();
    m_pinnedFingerprint = settings.value(kKeyFingerprint).toString();
    m_hostName          = settings.value(kKeyHostName).toString();
    const QString addr  = settings.value(kKeyHostAddress).toString();
    m_port              = static_cast<quint16>(settings.value(kKeyHostPort, 47920).toUInt());
    settings.endGroup();
    if (!m_token.isEmpty()) makeSettingsPrivate(settings.fileName());   // consoles déjà appairées

    if (!addr.isEmpty()) {
        m_hostAddress = QHostAddress(addr);
    }
    if (!m_pinnedFingerprint.isEmpty()) {
        m_certFingerprint = m_pinnedFingerprint;
    }
    if (paired()) {
        // On connaît déjà l'hôte : la (re)découverte servira juste à confirmer qu'il est joignable.
        setState(Found);

        // Bibliothèque du dernier passage : fiches et images de fond dès le premier
        // écran, sans attendre l'hôte (son etag rendra le prochain GET quasi gratuit).
        QFile file(m_cacheDir + QLatin1String(kLibraryFile));
        if (file.size() <= 32 * 1024 * 1024 && file.open(QIODevice::ReadOnly)) {
            const QJsonObject saved = QJsonDocument::fromJson(file.readAll()).object();
            m_libraryGames = saved.value(QStringLiteral("games")).toArray();
            m_libraryEtag = saved.value(QStringLiteral("etag")).toString();
            m_reconnect = saved.value(QStringLiteral("reconnect")).toVariant().toStringList();
            cacheMedia();
        }
    }
}

void CompanionClient::persist()
{
    QSettings settings;
    // Sans droits privés, garder le nouvel appairage en mémoire seulement. L'oubli
    // (jeton vide) doit toujours pouvoir effacer un ancien appairage du disque.
    if (!makeSettingsPrivate(settings.fileName()) && !m_token.isEmpty()) {
        qWarning() << "CompanionClient: appairage non enregistré";
        return;
    }
    settings.beginGroup(kSettingsGroup);
    settings.setValue(kKeyToken, m_token);
    settings.setValue(kKeyFingerprint, m_pinnedFingerprint);
    settings.setValue(kKeyHostName, m_hostName);
    settings.setValue(kKeyHostAddress, m_hostAddress.toString());
    settings.setValue(kKeyHostPort, m_port);
    settings.endGroup();
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        qWarning() << "CompanionClient: appairage non enregistré :" << settings.status() << settings.fileName();
    }
}

// ---------------------------------------------------------------------------
// Découverte mDNS (calquée sur ComputerManager + MdnsPendingComputer, backend/)
// ---------------------------------------------------------------------------

void CompanionClient::startDiscovery()
{
    // Adresse déjà connue (appairage, ou PC Moonlight via connectToHost) : sans attendre mDNS,
    // qui ne traverse pas un VPN (Tailscale).
    fetchInfo();
    if (m_browser) {
        return; // déjà en cours
    }
    m_mdnsServer = QSharedPointer<QMdnsEngine::Server>(new QMdnsEngine::Server());
    m_browser = new QMdnsEngine::Browser(m_mdnsServer.data(), kServiceType);
    connect(m_browser, &QMdnsEngine::Browser::serviceAdded, this, &CompanionClient::onServiceAdded);
    if (m_state == Idle) {
        setState(Discovering);
    }
    qInfo() << "CompanionClient: discovering" << kServiceType;
}

void CompanionClient::onServiceAdded(const QMdnsEngine::Service& service)
{
    // On ne gère qu'un host à la fois (v1, mono-console). Le premier annoncé gagne ;
    // si on est déjà résolu/appairé sur une adresse, on ne ré-écrase pas inutilement.
    if (m_resolver || targetLocked()) {
        return;
    }
    m_mdnsHostname = service.hostname();
    m_port = service.port();
    qInfo() << "CompanionClient: found host" << m_mdnsHostname << "port" << m_port;

    // NB: signature qmdnsengine = Resolver(server, name, Cache* = nullptr, QObject* = nullptr).
    // On NE passe PAS `this` en 3e (ce serait un Cache*) ; on gère la durée de vie nous-mêmes.
    m_resolver = new QMdnsEngine::Resolver(m_mdnsServer.data(), m_mdnsHostname);
    connect(m_resolver, &QMdnsEngine::Resolver::resolved, this, &CompanionClient::onAddressResolved);
    // Repli si la résolution traîne : on tentera quand même /v1/info si on a une adresse.
    QTimer::singleShot(2500, this, [this]() {
        if (m_resolver) {
            m_resolver->deleteLater();
            m_resolver = nullptr;
        }
    });
}

void CompanionClient::onAddressResolved(const QHostAddress& address)
{
    if (address.isNull() || targetLocked()) {
        return;
    }
    // Préférence IPv4 pour la simplicité du proto v1 ; on garde la première trouvée sinon.
    if (m_hostAddress.isNull() || address.protocol() == QAbstractSocket::IPv4Protocol) {
        m_hostAddress = address;
    }
    // On a de quoi joindre le host : interroger /v1/info (idempotent).
    fetchInfo();
}

// Cible figée (SEC-A-1) : dès le premier certificat vu tant qu'on n'est pas appairé (l'appairage
// ne change pas de PC en route), et appairé tant que le flux d'événements tient. Appairé et
// déconnecté, mDNS peut suivre un changement d'adresse du PC : le pin protège alors le jeton.
bool CompanionClient::targetLocked() const
{
    return paired() ? m_eventsConnected : !m_certFingerprint.isEmpty();
}

void CompanionClient::connectToHost(const QString& address, quint16 port)
{
    if (targetLocked()) return;
    m_hostAddress = QHostAddress(address);
    m_port = port;
    fetchInfo();
}

// ---------------------------------------------------------------------------
// REST
// ---------------------------------------------------------------------------

void CompanionClient::fetchInfo()
{
    if (m_hostAddress.isNull() || m_infoInFlight) {
        return;
    }
    m_infoInFlight = true;
    const QString asked = baseUrl();
    QNetworkRequest req(QUrl(asked + QStringLiteral("/v1/info")));
    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, asked]() {
        m_infoInFlight = false;
        reply->deleteLater();
        if (asked != baseUrl()) {
            // Cible changée pendant la requête : la réponse ne vaut pas pour la nouvelle adresse.
            QTimer::singleShot(0, this, &CompanionClient::fetchInfo);
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            qWarning() << "CompanionClient: /v1/info failed:" << reply->errorString();
            return; // on reste dans l'état courant ; la découverte pourra réessayer
        }
        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        const QString jsonFp = obj.value(QStringLiteral("certFingerprint")).toString();
        if (!jsonFp.isEmpty() && !m_certFingerprint.isEmpty()
                && jsonFp.compare(m_certFingerprint, Qt::CaseInsensitive) != 0) {
            // Le fingerprint annoncé doit matcher le cert TLS réellement présenté.
            qWarning() << "CompanionClient: /v1/info fingerprint mismatch vs TLS cert";
            return;
        }
        if (m_certFingerprint.isEmpty()) return;
        m_infoVerified = true;
        m_hostName = obj.value(QStringLiteral("hostName")).toString(m_hostName);
        // Une version du protocole en commun ? Le PC parle de vMin à v.
        const int newest = obj.value(QStringLiteral("v")).toInt(1);
        const int oldest = obj.value(QStringLiteral("vMin")).toInt(newest);
        setVersion(obj.value(QStringLiteral("companionVersion")).toString(),
                   newest < COMPANION_PROTOCOL_MIN ? QStringLiteral("host")
                   : oldest > COMPANION_PROTOCOL_MAX ? QStringLiteral("console") : QString());
        MicController::instance()->setSupported(m_tooOld.isEmpty()
            && obj.value(QStringLiteral("capabilities")).toArray().contains(QStringLiteral("mic")));
        setState(paired() ? Paired : Found);
        emit discovered(m_hostName, m_hostAddress.toString());
        qInfo() << "CompanionClient: host" << m_hostName << "ready, fp=" << m_certFingerprint;

        if (!m_tooOld.isEmpty()) {
            // Ses réponses ne seraient pas comprises. L'accueil, sans événements, redemande /v1/info toutes les 5 s.
            disconnectEvents();
            if (paired()) fetchHostUpdate();        // (cette adresse-là ne change jamais) : proposer de le mettre à jour
        } else if (paired()) {
            // Host connu + joignable → on (re)branche le flux temps réel et on resynchronise.
            refreshLibrary();
            connectEvents();
        }
    });
}

void CompanionClient::setVersion(const QString& hostVersion, const QString& tooOld)
{
    if (m_hostVersion == hostVersion && m_tooOld == tooOld) return;
    if (!tooOld.isEmpty()) qWarning() << "CompanionClient: versions incompatibles, à mettre à jour :" << tooOld << hostVersion;
    m_hostVersion = hostVersion;
    m_tooOld = tooOld;
    emit versionChanged();
}

void CompanionClient::startPairing(const QString& deviceName)
{
    if (m_hostAddress.isNull() || !m_infoVerified) {
        emit pairingFailed(QStringLiteral("PAIR_FAILED"));
        emit errorOccurred(QStringLiteral("Aucun host joignable"));
        return;
    }
    if (!m_tooOld.isEmpty()) {
        fetchInfo();                                // mis à jour entre-temps : le prochain essai passera
        emit pairingFailed(m_tooOld == QLatin1String("host") ? QStringLiteral("HOST_TOO_OLD") : QStringLiteral("CONSOLE_TOO_OLD"));
        return;
    }
    m_pendingDeviceName = deviceName;

    QNetworkRequest req(QUrl(baseUrl() + QStringLiteral("/v1/pair/start")));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    QJsonObject body{ { QStringLiteral("deviceName"), deviceName } };

    QNetworkReply* reply = m_nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 429) {
            // Trop d'essais (protocol.md §2) : on affiche le délai, sans réessayer.
            emit pairingFailed(QStringLiteral("PAIR_RATE_LIMITED"), reply->rawHeader("Retry-After").toInt());
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            emit errorOccurred(QStringLiteral("pair/start: ") + reply->errorString());
            return;
        }
        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        m_pairingId = obj.value(QStringLiteral("pairingId")).toString();
        if (!validId(m_pairingId)) { m_pairingId.clear(); emit pairingFailed(QStringLiteral("PAIR_FAILED")); return; }
        const int expires = obj.value(QStringLiteral("expiresInSec")).toInt(120);
        setState(Pairing);
        emit pairingStarted(expires);
    });
}

void CompanionClient::confirmPairing(const QString& code)
{
    if (m_pairingId.isEmpty()) {
        emit errorOccurred(QStringLiteral("Aucun appairage en cours"));
        return;
    }
    QNetworkRequest req(QUrl(baseUrl() + QStringLiteral("/v1/pair/confirm")));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    QJsonObject body{
        { QStringLiteral("pairingId"), m_pairingId },
        { QStringLiteral("code"), code },
    };

    QNetworkReply* reply = m_nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray payload = reply->readAll();

        if (http == 200 && reply->error() == QNetworkReply::NoError) {
            const QJsonObject obj = QJsonDocument::fromJson(payload).object();
            const QString token = obj.value(QStringLiteral("token")).toString();
            if (token.isEmpty() || m_certFingerprint.isEmpty()) { emit pairingFailed(QStringLiteral("PAIR_FAILED")); return; }
            m_token = token;
            m_hostName = obj.value(QStringLiteral("hostName")).toString(m_hostName);
            // Fige le pin TOFU sur le fingerprint vu pendant le handshake de cette session.
            m_pinnedFingerprint = m_certFingerprint;
            m_pairingId.clear();
            persist();
            setState(Paired);
            emit pairingSucceeded();
            // Enchaîne directement sur la bibliothèque + le flux d'événements.
            refreshLibrary();
            connectEvents();
            return;
        }

        // 403 PAIR_CODE_INVALID / 410 PAIR_EXPIRED → code d'erreur contractuel.
        QString errCode = QStringLiteral("PAIR_FAILED");
        const QJsonObject err = QJsonDocument::fromJson(payload).object()
                                    .value(QStringLiteral("error")).toObject();
        if (!err.isEmpty()) {
            errCode = err.value(QStringLiteral("code")).toString(errCode);
        }
        emit pairingFailed(errCode);
    });
}

QObject* CompanionClient::mic() const
{
    return MicController::instance();
}

void CompanionClient::setStreamActive(bool active)
{
    m_streamActive = active;
    updateMic();
    // Le mixeur du menu en jeu (Qt suspendu pendant le flux) : identifiants transmis avant.
    if (active) {
        const bool ok = paired();
        QMetaObject::invokeMethod(AudioMixerClient::instance(), "configure", Qt::QueuedConnection,
                                  Q_ARG(QString, ok ? m_hostAddress.toString() : QString()),
                                  Q_ARG(quint16, ok ? m_port : quint16(0)),
                                  Q_ARG(QString, ok ? m_token : QString()),
                                  Q_ARG(QString, ok ? m_pinnedFingerprint : QString()));
    }
}

void CompanionClient::updateMic()
{
    MicController* control = MicController::instance();
    if (m_streamActive && control->sending() && control->supported() && paired()) {
        QMetaObject::invokeMethod(m_mic, "start", Qt::QueuedConnection,
                                  Q_ARG(QString, m_hostAddress.toString()),
                                  Q_ARG(quint16, m_port),
                                  Q_ARG(QString, m_token),
                                  Q_ARG(QString, m_pinnedFingerprint));
    }
    else {
        QMetaObject::invokeMethod(m_mic, "stop", Qt::QueuedConnection);
    }
}

// DELETE /v1/pair : le PC oublie la console, et Apollo aussi. Sans attendre : éteint, il le saura au menu
// « Désappairer » de HostCompanion. À part de m_nam, dont forgetHost() coupe les requêtes et oublie le
// certificat épinglé : le jeton ne part qu'au certificat attendu, retenu ici.
void CompanionClient::unpairFromHost()
{
    m_unpairing++;
    if (m_token.isEmpty() || m_hostAddress.isNull() || m_pinnedFingerprint.isEmpty()) {
        QTimer::singleShot(0, this, &CompanionClient::unpairDone);
        return;
    }
    auto* nam = new QNetworkAccessManager(this);
    const auto expected = [pin = m_pinnedFingerprint](QNetworkReply* reply) {
        const auto cert = reply->sslConfiguration().peerCertificate();
        return !cert.isNull() && pin.compare(QString::fromLatin1(cert.digest(QCryptographicHash::Sha256).toHex()), Qt::CaseInsensitive) == 0;
    };
    connect(nam, &QNetworkAccessManager::sslErrors, nam, [expected](QNetworkReply* reply) {
        if (expected(reply)) reply->ignoreSslErrors();
    });
    connect(nam, &QNetworkAccessManager::encrypted, nam, [expected](QNetworkReply* reply) {
        if (!expected(reply)) reply->abort();
    });
    connect(nam, &QNetworkAccessManager::finished, this, [this, nam](QNetworkReply* reply) {
        qInfo() << "CompanionClient: oubli demandé au PC :"
                << reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() << reply->error();
        nam->deleteLater();
        unpairDone();
    });
    QNetworkRequest req = authedRequest(QStringLiteral("/v1/pair"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    // Durée totale, et non depuis le dernier octet (setTransferTimeout) : la remise à zéro attend la fin.
    QTimer::singleShot(10000, nam->deleteResource(req), &QNetworkReply::abort);
}

// Un second forgetHost() pendant que le PC répond au premier n'annonce rien avant lui.
void CompanionClient::unpairDone()
{
    if (--m_unpairing == 0) {
        emit hostForgotten();
    }
}

void CompanionClient::renewIdentity()
{
    ConsoleIdentity::renew();
}

void CompanionClient::forgetHost()
{
    unpairFromHost();
    disconnectEvents();
    if (m_ws) {
        m_ws->disconnect(this);
        m_ws->abort();
        m_ws->deleteLater();
        m_ws = nullptr;
    }
    if (m_eventsConnected) { m_eventsConnected = false; emit eventsConnectedChanged(); }
    for (QNetworkReply* reply : m_nam->findChildren<QNetworkReply*>()) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    m_infoInFlight = false;
    m_infoVerified = false;
    m_libraryInFlight = false;
    m_libraryRefreshPending = false;
    m_mediaRequests.clear();
    if (m_resolver) { delete m_resolver; m_resolver = nullptr; }
    m_streamActive = false;
    m_micSession = false;
    MicController::instance()->setSupported(false);
    updateMic();
    m_token.clear();
    m_pinnedFingerprint.clear();
    m_certFingerprint.clear();
    m_peerCertificate = QSslCertificate();
    m_hostAddress.clear();
    m_hostName.clear();
    m_port = 47920;
    m_launchSessionId.clear();
    m_launchInFlight = false;
    m_earlyLaunchEvents.clear();
    m_media.clear();
    m_pairingId.clear();
    m_libraryGames = QJsonArray();
    m_libraryEtag.clear();
    m_reconnect.clear();
    setHostUpdate({});
    setVersion(QString(), QString());
    QFile::remove(m_cacheDir + QLatin1String(kLibraryFile));
    emit libraryChanged();
    persist();
    setState(Idle);
}

// Jeton refusé par le PC : il est oublié (disque compris), le PC et son certificat épinglé restent
// connus. ConsoleHome montre alors l'appairage du Companion, une fois.
void CompanionClient::revokePairing()
{
    qWarning() << "CompanionClient: jeton refusé par le PC (401) : appairage à refaire";
    disconnectEvents();
    m_token.clear();
    m_launchSessionId.clear();
    updateMic();                // (le micro suit paired())
    persist();
    setState(Found);
    emit stateChanged();        // paired() a changé, même si l'état était déjà Found
    emit pairingRevoked();
}

// ---------------------------------------------------------------------------
// TLS / TOFU
// ---------------------------------------------------------------------------

// Coeur de la confiance TOFU, partagé par le REST (onSslErrors) et le WS.
// fingerprintHex = SHA-256 hex (minuscule) du cert DER présenté. *ignore vaut true
// si l'on doit accepter ce cert (premier contact, ou match du pin).
void CompanionClient::pinTofu(const QString& fingerprintHex, bool* ignore)
{
    *ignore = false;
    if (fingerprintHex.isEmpty()) {
        qWarning() << "CompanionClient: erreur TLS sans certificat — refus";
        return;
    }
    if (m_pinnedFingerprint.isEmpty()) {
        // Figer aussi le certificat provisoire entre info, start et confirm.
        if (m_certFingerprint.isEmpty()) m_certFingerprint = fingerprintHex;
        *ignore = fingerprintHex.compare(m_certFingerprint, Qt::CaseInsensitive) == 0;
        return;
    }
    if (fingerprintHex.compare(m_pinnedFingerprint, Qt::CaseInsensitive) == 0) {
        m_certFingerprint = fingerprintHex;
        *ignore = true;
        return;
    }
    // Mismatch : cert changé après appairage → on refuse (potentielle MITM).
    qWarning() << "CompanionClient: fingerprint TLS inattendu" << fingerprintHex
               << "attendu" << m_pinnedFingerprint << "— refus";
    emit errorOccurred(QStringLiteral("Certificat du host inattendu (appairage compromis ?)"));
}

void CompanionClient::onSslErrors(QNetworkReply* reply, const QList<QSslError>& errors)
{
    // Cert auto-signé attendu : on lit le SHA-256 du DER et on applique TOFU.
    QSslCertificate cert = reply->sslConfiguration().peerCertificate();
    if (cert.isNull() && !errors.isEmpty()) {
        cert = errors.first().certificate();
    }
    const QString fp = cert.isNull() ? QString()
        : QString::fromLatin1(cert.digest(QCryptographicHash::Sha256).toHex()).toLower();

    bool ignore = false;
    pinTofu(fp, &ignore);
    if (ignore) {
        reply->ignoreSslErrors();
    }
}

// ---------------------------------------------------------------------------
// Tranche 2 : bibliothèque (REST)
// ---------------------------------------------------------------------------

QNetworkRequest CompanionClient::authedRequest(const QString& path) const
{
    QNetworkRequest req(QUrl(baseUrl() + path));
    if (!m_token.isEmpty()) {
        req.setRawHeader("Authorization", QByteArray("Bearer ") + m_token.toUtf8());
        req.setRawHeader(kCertHeader, ConsoleIdentity::fingerprint());
        if (!m_consoleName.isEmpty()) req.setRawHeader(kNameHeader, QUrl::toPercentEncoding(m_consoleName));
    }
    return req;
}

void CompanionClient::setConsoleName(const QString& name)
{
    if (name == m_consoleName) {
        return;
    }
    m_consoleName = name;
    emit consoleNameChanged();
    if (m_eventsConnected) {
        refreshLibrary();       // le PC lit l'en-tête ; pas encore joint, il l'aura à la connexion
    }
}

void CompanionClient::setLanguage(const QString& language)
{
    const QString lang = language == QLatin1String("en") ? language : QStringLiteral("fr");
    if (lang == m_language) {
        return;
    }
    m_language = lang;
    emit languageChanged();
    m_libraryEtag.clear();      // l'etag d'une langue ne vaut pas pour l'autre : tout reprendre
    refreshLibrary();
}

void CompanionClient::refreshLibrary()
{
    if (m_hostAddress.isNull() || m_token.isEmpty()) {
        return;
    }
    if (m_libraryInFlight) { m_libraryRefreshPending = true; return; }
    m_libraryInFlight = true;
    QNetworkRequest req = authedRequest(QStringLiteral("/v1/library?lang=") + m_language);
    req.setTransferTimeout(15000);      // une liaison morte ne doit pas retenir le relevé
    if (!m_libraryEtag.isEmpty()) {
        req.setRawHeader("If-None-Match", m_libraryEtag.toUtf8());
    }
    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        m_libraryInFlight = false;
        if (m_libraryRefreshPending) {
            m_libraryRefreshPending = false;
            QTimer::singleShot(0, this, &CompanionClient::refreshLibrary);
        }
        reply->deleteLater();
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (http == 304) {
            return; // inchangé depuis notre etag
        }
        if (reply->error() != QNetworkReply::NoError) {
            qWarning() << "CompanionClient: /v1/library failed:" << reply->errorString();
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        const QJsonObject obj = doc.object();
        if (http != 200 || !doc.isObject() || !obj.value(QStringLiteral("games")).isArray()) return;
        m_libraryGames = obj.value(QStringLiteral("games")).toArray();
        m_reconnect = obj.value(QStringLiteral("reconnect")).toVariant().toStringList();
        // L'en-tête ETag (avec guillemets) sert le If-None-Match ; repli sur le corps.
        const QByteArray etagHeader = reply->rawHeader("ETag");
        m_libraryEtag = etagHeader.isEmpty()
            ? obj.value(QStringLiteral("etag")).toString()
            : QString::fromUtf8(etagHeader);

        QDir().mkpath(m_cacheDir);
        QSaveFile file(m_cacheDir + QLatin1String(kLibraryFile));
        if (file.open(QIODevice::WriteOnly)) {
            file.write(QJsonDocument(QJsonObject{
                { QStringLiteral("etag"), m_libraryEtag },
                { QStringLiteral("games"), m_libraryGames },
                { QStringLiteral("reconnect"), QJsonArray::fromStringList(m_reconnect) },
            }).toJson(QJsonDocument::Compact));
            file.commit();
        }

        cacheMedia();
        emit libraryChanged();
        qInfo() << "CompanionClient: library updated," << m_libraryGames.size() << "games";
    });
}

void CompanionClient::refreshStorage()
{
    if (m_hostAddress.isNull() || m_token.isEmpty()) {
        return;
    }
    QNetworkRequest req = authedRequest(QStringLiteral("/v1/storage"));
    req.setTransferTimeout(10000);
    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const double free = reply->error() == QNetworkReply::NoError
                            ? QJsonDocument::fromJson(reply->readAll()).object()
                                  .value(QStringLiteral("freeBytes")).toDouble(-1)
                            : -1;   // PC éteint, ou Companion d'avant (404) : rien à afficher
        const qint64 bytes = free >= 0 && free < 1e18 ? qint64(free) : -1;
        if (bytes != m_hostFreeBytes) {
            m_hostFreeBytes = bytes;
            emit hostStorageChanged();
        }
    });
}

void CompanionClient::resync()
{
    // Après une veille, les connexions gardées ouvertes sont mortes sans le dire.
    m_nam->clearConnectionCache();
    if (m_ws && m_eventsConnected) {
        m_ws->abort();      // disconnected → reconnexion ; le PC rejoue son dernier état
    }
    refreshLibrary();
}

QVariantList CompanionClient::games() const
{
    QVariantList list;
    for (const QJsonValue& v : m_libraryGames) {
        QVariantMap game = v.toObject().toVariantMap();
        const QString id = game.value(QStringLiteral("id")).toString();
        game.insert(QStringLiteral("background"), m_media.value(QStringLiteral("bg:") + id));
        game.insert(QStringLiteral("logo"), m_media.value(QStringLiteral("logo:") + id));
        // Playnite enregistre parfois un aplat gris de 4,5 Ko en guise de jaquette : ce n'en est pas une.
        const QString cover = m_media.value(QStringLiteral("cover:") + id);
        game.insert(QStringLiteral("cover"), !cover.isEmpty() && QFileInfo(QUrl(cover).toLocalFile()).size() < 6000
                                             ? QString() : cover);
        list.append(game);
    }
    return list;
}

// Images de fond 16:9 (`bg`), logos (`logo`) et jaquettes (`cover`, la vignette d'un jeu
// absent de la liste d'apps Moonlight) : recense ceux déjà en cache et télécharge ceux des
// jeux installés ou téléchargeables (ceux de l'étagère) qui manquent. Le chemin
// de l'image côté PC entre dans le nom du fichier : quand Playnite la change, elle est
// retéléchargée.
// Plafond de 256 Mo (storeImage) : les images que plus rien ne montre partent d'abord.
// ponytail: au-delà, les images montrées elles-mêmes (environ 130 jeux) restent refusées ;
// réduire leur taille côté PC ou relever le plafond si la bibliothèque grandit encore.
void CompanionClient::cacheMedia()
{
    // Média → champ de GameInfo qui dit s'il existe sur le PC (et où).
    static const QList<QPair<QString, QString>> kinds = {
        { QStringLiteral("bg"), QStringLiteral("backgroundPath") },
        { QStringLiteral("logo"), QStringLiteral("logoPath") },
        { QStringLiteral("cover"), QStringLiteral("coverPath") },
    };
    m_media.clear();
    for (const QJsonValue& v : m_libraryGames) {
        const QJsonObject game = v.toObject();
        const QString id = game.value(QStringLiteral("id")).toString();
        for (const auto& kind : kinds) {
            const QString hostPath = game.value(kind.second).toString();
            if (!validId(id) || hostPath.isEmpty()) {
                continue;
            }
            const QString key = kind.first + QLatin1Char(':') + id;
            const QString file = m_cacheDir + QLatin1Char('/') + kind.first + QLatin1Char('-') + QString::fromLatin1(
                QCryptographicHash::hash((id + QLatin1Char('\n') + hostPath).toUtf8(),
                                         QCryptographicHash::Sha1).toHex());
            if (QFile::exists(file)) {
                m_media.insert(key, QUrl::fromLocalFile(file).toString());
                continue;
            }
            if (!(game.value(QStringLiteral("isInstalled")).toBool() || game.value(QStringLiteral("downloadable")).toBool())
                    || m_mediaRequests.contains(file) || m_mediaRequests.size() >= 4
                    || m_hostAddress.isNull() || m_token.isEmpty()) {
                continue;
            }

            m_mediaRequests.insert(file);
            QNetworkReply* reply = m_nam->get(authedRequest(QStringLiteral("/v1/media/") + id
                                                            + QLatin1Char('/') + kind.first));
            connect(reply, &QNetworkReply::finished, this, [this, reply, key, file]() {
                reply->deleteLater();
                // Échec : on réessaiera au prochain rafraîchissement de la bibliothèque.
                m_mediaRequests.remove(file);
                if (reply->error() != QNetworkReply::NoError) {
                    qWarning() << "CompanionClient:" << key << "failed:" << reply->errorString();
                    return;
                }
                if (!storeImage(reply->readAll(), file)) return;
                m_media.insert(key, QUrl::fromLocalFile(file).toString());
                emit libraryChanged();
                QTimer::singleShot(0, this, &CompanionClient::cacheMedia);
            });
        }
    }
}

// Une image reçue du PC, vérifiée (lisible, pas démesurée), écrite dans le cache s'il reste
// sous 256 Mo, au besoin après en avoir retiré les images que plus rien ne montre.
bool CompanionClient::storeImage(const QByteArray& bytes, const QString& file)
{
    QBuffer buffer;
    buffer.setData(bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    const QSize size = reader.size();
    if (!reader.canRead() || !size.isValid() || size.width() > 8192 || size.height() > 8192
            || qint64(size.width()) * size.height() > 32000000) return false;
    QDir().mkpath(m_cacheDir);
    const qint64 cap = 256 * 1024 * 1024;
    qint64 used = 0;
    const auto files = QDir(m_cacheDir).entryInfoList(QDir::Files, QDir::Time | QDir::Reversed);   // les plus anciens d'abord
    for (const auto& entry : files) used += entry.size();
    if (used + bytes.size() > cap) {
        // Place faite jusqu'à 80 % du plafond, en retirant les plus anciennes des images que la
        // bibliothèque ne montre plus (version remplacée, aperçu non choisi, jeu retiré). Une image
        // montrée n'est jamais retirée : cacheMedia la retéléchargerait aussitôt, sans fin.
        QSet<QString> shown;
        for (const QString& url : std::as_const(m_media)) shown.insert(QUrl(url).toLocalFile());
        for (const auto& entry : files) {
            if (used + bytes.size() <= cap * 4 / 5) break;
            const QString path = entry.absoluteFilePath();
            if (shown.contains(path) || path == QFileInfo(file).absoluteFilePath()
                    || entry.fileName() == QLatin1String("library.json")) continue;
            if (QFile::remove(path)) used -= entry.size();
        }
        if (used + bytes.size() > cap) return false;
    }
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit()) {
        qWarning() << "CompanionClient: cannot write" << file;
        return false;
    }
    return true;
}

void CompanionClient::fetchArtChoice(const QString& gameId, const QString& kind, int index)
{
    QString source;
    for (const QJsonValue& v : m_libraryGames) {
        const QJsonObject game = v.toObject();
        if (game.value(QStringLiteral("id")).toString() != gameId) continue;
        const QJsonArray choices = game.value(kind == QLatin1String("cover") ? QStringLiteral("coverChoices")
                                                                             : QStringLiteral("backgroundChoices")).toArray();
        source = choices.at(index).toString();
    }
    if (!validId(gameId) || (kind != QLatin1String("cover") && kind != QLatin1String("bg")) || index < 0
            || source.isEmpty() || m_token.isEmpty()) {
        emit artChoiceReady(gameId, kind, index, QString());
        return;
    }
    // Comme cacheMedia : la source côté PC entre dans le nom, l'aperçu sert ensuite de cache au choix.
    const QString file = m_cacheDir + QLatin1Char('/') + kind + QLatin1Char('-') + QString::fromLatin1(
        QCryptographicHash::hash((gameId + QLatin1Char('\n') + source).toUtf8(), QCryptographicHash::Sha1).toHex());
    if (QFile::exists(file)) {
        emit artChoiceReady(gameId, kind, index, QUrl::fromLocalFile(file).toString());
        return;
    }
    QNetworkReply* reply = m_nam->get(authedRequest(QStringLiteral("/v1/media/") + gameId + QLatin1Char('/')
                                                    + kind + QLatin1Char('-') + QString::number(index)));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gameId, kind, index, file]() {
        reply->deleteLater();
        const bool ok = reply->error() == QNetworkReply::NoError && storeImage(reply->readAll(), file);
        emit artChoiceReady(gameId, kind, index, ok ? QUrl::fromLocalFile(file).toString() : QString());
    });
}

void CompanionClient::chooseArt(const QString& gameId, int cover, int background)
{
    if (!validId(gameId) || m_token.isEmpty()) {
        emit artChosen(gameId, false);
        return;
    }
    QNetworkRequest req = authedRequest(QStringLiteral("/v1/games/") + gameId + QStringLiteral("/art"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    QJsonObject body;
    if (cover >= 0) body.insert(QStringLiteral("cover"), cover);
    if (background >= 0) body.insert(QStringLiteral("background"), background);
    QNetworkReply* reply = m_nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gameId]() {
        reply->deleteLater();
        const bool ok = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200;
        emit artChosen(gameId, ok);
        if (ok) refreshLibrary();   // (LIBRARY_UPDATED suit aussi ; sans WS, tout de suite)
    });
}

void CompanionClient::uploadArt(const QString& gameId, const QString& kind, const QString& path)
{
    QFile file(path);
    if (!validId(gameId) || (kind != QLatin1String("cover") && kind != QLatin1String("bg")) || m_token.isEmpty()
            || !file.open(QIODevice::ReadOnly)) {
        emit artChosen(gameId, false);
        return;
    }
    QNetworkRequest req = authedRequest(QStringLiteral("/v1/games/") + gameId + QStringLiteral("/art/upload?kind=") + kind);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("image/jpeg"));
    QNetworkReply* reply = m_nam->post(req, file.readAll());
    file.remove();
    connect(reply, &QNetworkReply::finished, this, [this, reply, gameId]() {
        reply->deleteLater();
        const bool ok = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200;
        emit artChosen(gameId, ok);
        if (ok) refreshLibrary();
    });
}

void CompanionClient::removeArt(const QString& gameId, const QString& kind, int index)
{
    if (!validId(gameId) || (kind != QLatin1String("cover") && kind != QLatin1String("bg")) || m_token.isEmpty()) {
        emit artRemoved(gameId, index, false);
        return;
    }
    QNetworkReply* reply = m_nam->deleteResource(authedRequest(
        QStringLiteral("/v1/games/%1/art/upload?kind=%2&index=%3").arg(gameId, kind).arg(index)));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gameId, index]() {
        reply->deleteLater();
        const bool ok = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200;
        emit artRemoved(gameId, index, ok);
        if (ok) refreshLibrary();
    });
}

void CompanionClient::speedTest()
{
    if (m_token.isEmpty()) {
        QTimer::singleShot(0, this, [this]() { emit speedTestDone(-1); });
        return;
    }
    // Bien plus que ce qu'on lira en 3 s, même sur un très bon réseau ; coupé ensuite.
    QNetworkRequest req = authedRequest(QStringLiteral("/v1/speedtest?bytes=67108864"));
    req.setTransferTimeout(8000);
    QNetworkReply* reply = m_nam->get(req);
    auto clock = QSharedPointer<QElapsedTimer>::create();
    auto bytes = QSharedPointer<qint64>::create(0);
    auto done = QSharedPointer<bool>::create(false);
    const auto finish = [this, reply, clock, bytes, done]() {
        if (*done) return;
        *done = true;
        const qint64 ms = clock->isValid() ? clock->elapsed() : 0;
        // Moins d'une demi-seconde ou de 256 Ko : rien de fiable.
        const double mbps = ms >= 500 && *bytes >= 256 * 1024 ? *bytes * 8.0 / (ms / 1000.0) / 1e6 : -1;
        qInfo() << "CompanionClient: débit vers le PC" << mbps << "Mb/s (" << *bytes << "octets en" << ms << "ms)";
        emit speedTestDone(mbps);
        reply->abort();
    };
    connect(reply, &QNetworkReply::readyRead, this, [reply, clock, bytes, finish]() {
        if (!clock->isValid()) {
            clock->start();                       // depuis le premier octet : sans la poignée de main TLS
            reply->readAll();
            return;
        }
        *bytes += reply->readAll().size();
        if (clock->elapsed() >= 3000) finish();
    });
    connect(reply, &QNetworkReply::finished, this, [reply, finish]() {
        reply->deleteLater();
        finish();
    });
}

void CompanionClient::fetchLibraries()
{
    if (m_token.isEmpty()) {
        QTimer::singleShot(0, this, [this]() { emit libraries(QVariantList(), false); });
        return;
    }
    QNetworkRequest req = authedRequest(QStringLiteral("/v1/libraries"));
    req.setTransferTimeout(8000);
    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const bool ok = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200;
        const QJsonArray list = ok ? QJsonDocument::fromJson(reply->readAll()).object()
                                         .value(QStringLiteral("libraries")).toArray() : QJsonArray();
        emit libraries(list.toVariantList(), ok);
    });
}

void CompanionClient::fetchHostUpdate()
{
    QNetworkRequest req = authedRequest(QStringLiteral("/v1/update"));
    req.setTransferTimeout(8000);
    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 200) setHostUpdate(QJsonDocument::fromJson(reply->readAll()).object().toVariantMap());
        else if (status == 404) setHostUpdate({});      // HostCompanion d'avant les mises à jour
    });
}

void CompanionClient::setHostUpdate(const QVariantMap& update)
{
    if (m_hostUpdate == update) return;
    m_hostUpdate = update;
    emit hostUpdateChanged();
}

void CompanionClient::fetchReport()
{
    const auto done = [this](const QString& pc) {
        emit reportReady(SupportReport::write(QStringLiteral("PC %1, HostCompanion %2\n").arg(m_hostName, m_hostVersion) + pc));
    };
    if (m_token.isEmpty() || m_hostAddress.isNull()) {
        QTimer::singleShot(0, this, [done]() { done(QStringLiteral("Aucun HostCompanion associé à cette console.")); });
        return;
    }
    QNetworkReply* reply = m_nam->get(authedRequest(QStringLiteral("/v1/report")));
    connect(reply, &QNetworkReply::finished, this, [reply, done]() {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        done(status == 200 ? QString::fromUtf8(reply->readAll())
             : QStringLiteral("Rapport du PC absent : %1").arg(status == 404 ? QStringLiteral("HostCompanion trop ancien pour en faire un")
                                                                              : reply->errorString()));
    });
}

void CompanionClient::installHostUpdate()
{
    QNetworkRequest req = authedRequest(QStringLiteral("/v1/update"));
    req.setTransferTimeout(8000);
    QNetworkReply* reply = m_nam->post(req, QByteArray());
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 202) return;   // la suite en WS
        const QString code = QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("error"))
                                 .toObject().value(QStringLiteral("code")).toString();
        emit hostUpdateRefused(code.isEmpty() ? QStringLiteral("UNREACHABLE") : code);
    });
}

void CompanionClient::fetchAccounts()
{
    if (m_token.isEmpty()) {
        QTimer::singleShot(0, this, [this]() { emit accounts(QVariantMap(), false); });
        return;
    }
    QNetworkRequest req = authedRequest(QStringLiteral("/v1/accounts"));
    req.setTransferTimeout(8000);
    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const bool ok = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200;
        const QJsonObject steam = ok ? QJsonDocument::fromJson(reply->readAll()).object()
                                           .value(QStringLiteral("steam")).toObject() : QJsonObject();
        emit accounts(steam.toVariantMap(), ok);
    });
}

void CompanionClient::switchAccount(const QString& store, const QString& id)
{
    if (m_token.isEmpty()) {
        QTimer::singleShot(0, this, [this, store, id]() { emit accountSwitch(store, id, QStringLiteral("ERROR"), QStringLiteral("NOT_PAIRED")); });
        return;
    }
    QNetworkRequest req = authedRequest(QStringLiteral("/v1/accounts/switch"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    const QJsonObject body{{QStringLiteral("store"), store}, {QStringLiteral("id"), id}};
    QNetworkReply* reply = m_nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, store, id]() {
        reply->deleteLater();
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 202) return;   // la suite en WS
        const QString code = QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("error"))
                                 .toObject().value(QStringLiteral("code")).toString();
        emit accountSwitch(store, id, QStringLiteral("ERROR"), code.isEmpty() ? QStringLiteral("UNREACHABLE") : code);
    });
}

void CompanionClient::addAccount(const QString& store)
{
    if (m_token.isEmpty()) {
        QTimer::singleShot(0, this, [this]() { emit accountAdd(false); });
        return;
    }
    QNetworkRequest req = authedRequest(QStringLiteral("/v1/accounts/add"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    QNetworkReply* reply = m_nam->post(req, QJsonDocument(QJsonObject{{QStringLiteral("store"), store}}).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        emit accountAdd(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 202);
    });
}

void CompanionClient::setSteamApiKey(const QString& key)
{
    if (m_token.isEmpty()) {
        QTimer::singleShot(0, this, [this]() { emit steamApiKeySet(false, QStringLiteral("NOT_PAIRED")); });
        return;
    }
    QNetworkRequest req = authedRequest(QStringLiteral("/v1/accounts/steam-key"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(10000);
    QNetworkReply* reply = m_nam->post(req, QJsonDocument(QJsonObject{{QStringLiteral("key"), key}}).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const bool ok = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200;
        const QString code = ok ? QString() : QJsonDocument::fromJson(reply->readAll()).object()
                                     .value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toString();
        emit steamApiKeySet(ok, code);
    });
}

void CompanionClient::connectLibrary(const QString& pluginId)
{
    if (m_token.isEmpty() || QUuid::fromString(pluginId).isNull()) {
        emit libraryConnect(pluginId, false);
        return;
    }
    QNetworkRequest req = authedRequest(QStringLiteral("/v1/libraries/connect"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    QNetworkReply* reply = m_nam->post(req, QJsonDocument(QJsonObject{{QStringLiteral("pluginId"), pluginId}}).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, pluginId]() {
        reply->deleteLater();
        emit libraryConnect(pluginId, reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 202);
    });
}

void CompanionClient::fetchArtProvider()
{
    if (m_token.isEmpty()) return;
    QNetworkReply* reply = m_nam->get(authedRequest(QStringLiteral("/v1/art/provider")));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) return;
        emit artProvider(QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("configured")).toBool());
    });
}

void CompanionClient::setArtProviderKey(const QString& key)
{
    if (m_token.isEmpty()) {
        emit artProviderSet(false);
        return;
    }
    QNetworkRequest req = authedRequest(QStringLiteral("/v1/art/provider"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    QNetworkReply* reply = m_nam->post(req, QJsonDocument(QJsonObject{{QStringLiteral("key"), key}}).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        emit artProviderSet(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200);
    });
}

// ---------------------------------------------------------------------------
// Tranche 2 : WebSocket /v1/events (+ reconnexion à backoff)
// ---------------------------------------------------------------------------

void CompanionClient::connectEvents()
{
    if (m_hostAddress.isNull() || m_token.isEmpty() || m_peerCertificate.isNull()) {
        return;
    }
    m_wantEvents = true;
    if (m_ws && (m_ws->state() == QAbstractSocket::ConnectedState
                 || m_ws->state() == QAbstractSocket::ConnectingState)) {
        return; // déjà (en cours de) connecté
    }
    if (!m_ws) {
        m_ws = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
        m_ws->setMaxAllowedIncomingFrameSize(1024 * 1024);
        m_ws->setMaxAllowedIncomingMessageSize(1024 * 1024);
        connect(m_ws, &QWebSocket::connected, this, &CompanionClient::onWsConnected);
        connect(m_ws, &QWebSocket::disconnected, this, &CompanionClient::onWsDisconnected);
        keepWebSocketAlive(m_ws, 10000);   // liaison morte détectée en 30 s au plus
        connect(m_ws, &QWebSocket::textMessageReceived, this, &CompanionClient::onWsTextMessage);
        // Même confiance TOFU que le REST.
        connect(m_ws, &QWebSocket::sslErrors, this, [this](const QList<QSslError>& errors) {
            QSslCertificate cert = m_ws->sslConfiguration().peerCertificate();
            if (cert.isNull() && !errors.isEmpty()) {
                cert = errors.first().certificate();
            }
            const QString fp = cert.isNull() ? QString()
                : QString::fromLatin1(cert.digest(QCryptographicHash::Sha256).toHex()).toLower();
            bool ignore = false;
            pinTofu(fp, &ignore);
            if (ignore) {
                m_ws->ignoreSslErrors();
            }
        });
    }
    QSslConfiguration ssl = QSslConfiguration::defaultConfiguration();
    ssl.setCaCertificates({m_peerCertificate});
    m_ws->setSslConfiguration(ssl);
    QUrl url;
    url.setScheme(QStringLiteral("wss"));
    url.setHost(m_hostAddress.toString());
    url.setPort(m_port);
    url.setPath(QStringLiteral("/v1/events"));
    QNetworkRequest request(url);
    request.setRawHeader("Authorization", QByteArray("Bearer ") + m_token.toUtf8());
    request.setRawHeader(kCertHeader, ConsoleIdentity::fingerprint());
    if (!m_consoleName.isEmpty()) request.setRawHeader(kNameHeader, QUrl::toPercentEncoding(m_consoleName));
    m_ws->open(request);
    m_connectTimer->start(m_connectTimeoutMs);
}

void CompanionClient::disconnectEvents()
{
    m_wantEvents = false;
    if (m_reconnectTimer) {
        m_reconnectTimer->stop();
    }
    if (m_ws) {
        m_ws->close();
    }
}

void CompanionClient::scheduleReconnect()
{
    if (!m_wantEvents) {
        return;
    }
    m_reconnectTimer->start(m_reconnectDelayMs);
    m_reconnectDelayMs = qMin(m_reconnectDelayMs * 2, 5000); // backoff 1s→2s→5s
}

void CompanionClient::onWsConnected()
{
    m_eventsConnected = true;
    m_reconnectDelayMs = 1000; // reset du backoff
    m_libraryTimer->start();
    emit eventsConnectedChanged();
    qInfo() << "CompanionClient: events connected";
    fetchHostUpdate();          // (aussi au retour du PC, une fois mis à jour)
}

void CompanionClient::onWsDisconnected()
{
    // Une session finie pendant la coupure ne serait jamais signalée : le snapshot de la
    // reconnexion redira son état si elle dure toujours.
    m_micSession = false;
    updateMic();
    m_libraryTimer->stop();
    const bool was = m_eventsConnected;
    m_eventsConnected = false;
    if (was) {
        emit eventsConnectedChanged();
    }
    qInfo() << "CompanionClient: events disconnected";
    scheduleReconnect();
}

void CompanionClient::onWsTextMessage(const QString& message)
{
    const QJsonObject env = QJsonDocument::fromJson(message.toUtf8()).object();
    const QString type = env.value(QStringLiteral("type")).toString();
    const QJsonObject p = env.value(QStringLiteral("payload")).toObject();

    // /v1/quit vise la session du PC, lancée ou non par cette console (ou avant son redémarrage).
    if (type == QLatin1String("LAUNCH_STATE") && p.value(QStringLiteral("state")).toString() == QLatin1String("IDLE")) {
        finishQuit(true);
    }

    // Les deux transports sont indépendants : seul le 200 identifie la session.
    static const QStringList launchEvents{ QStringLiteral("LAUNCH_STATE"), QStringLiteral("UPDATE_REQUIRED"),
                                           QStringLiteral("UPDATE_PROGRESS"), QStringLiteral("READY"),
                                           QStringLiteral("LAUNCH_ERROR") };
    if (launchEvents.contains(type)) {
        const QString sid = p.value(QStringLiteral("sessionId")).toString();
        if (sid.isEmpty()) return;
        if (m_launchInFlight) {
            if (m_cancelledSerial == m_launchSerial) return;
            // Un POST a un délai maximal ; borner aussi la mémoire jusqu'à sa réponse.
            if (m_earlyLaunchEvents.size() >= 64 || message.size() > 16384) {
                cancelLaunch();
                emit launchFailed(QString(), QStringLiteral("LAUNCH_REJECTED"), QString());
            } else {
                m_earlyLaunchEvents.append(message);
            }
            return;
        }
        if (sid != m_launchSessionId) return;
    }

    if (type == QLatin1String("LAUNCH_STATE")) {
        const QString st = p.value("state").toString();
        emit launchStateChanged(p.value("sessionId").toString(),
                                p.value("gameId").toString(), st);
        if (st == QLatin1String("IDLE") || st == QLatin1String("ABORTED")) {
            m_launchSessionId.clear(); // session terminée côté host
        }
        // Dès READY : pendant le flux, ce fil ne verra plus passer STREAMING (Session::exec).
        m_micSession = st == QLatin1String("READY") || st == QLatin1String("STREAMING");
        updateMic();
        // Le message READY suit cet état de quelques millisecondes et porte apolloAppId. Perdu (WebSocket
        // coupé à ce moment-là : le Companion déployé ne rejoue que ce LAUNCH_STATE), l'état suffit.
        const QString sid = p.value("sessionId").toString();
        if (m_micSession && sid != m_readySessionId) {
            QTimer::singleShot(1000, this, [this, sid]() {
                if (sid == m_launchSessionId) emitReady(sid, QString());
            });
        }
    } else if (type == QLatin1String("UPDATE_REQUIRED")) {
        emit updateRequired(p.value("sessionId").toString(),
                            p.value("gameId").toString(),
                            p.value("sizeBytes").toDouble());
    } else if (type == QLatin1String("UPDATE_PROGRESS")) {
        emit updateProgress(p.value("sessionId").toString(),
                            p.value("pct").toDouble(),   // 0..1 (protocol.md §3)
                            p.value("bytesDone").toDouble(),
                            p.value("bytesTotal").toDouble(),
                            p.value("retryInSec").toInt(-1));
    } else if (type == QLatin1String("READY")) {
        m_micSession = true;
        updateMic();
        emitReady(p.value("sessionId").toString(), p.value("apolloAppId").toString());
    } else if (type == QLatin1String("LAUNCH_ERROR")) {
        emit launchFailed(p.value("sessionId").toString(),
                          p.value("code").toString(),
                          p.value("message").toString());
        m_launchSessionId.clear();
    } else if (type == QLatin1String("GAME_STARTED")) {
        emit gameStarted(p.value("gameId").toString());
    } else if (type == QLatin1String("GAME_STOPPED")) {
        emit gameStopped(p.value("gameId").toString(),
                         p.value("playtimeSessionSec").toInt());
    } else if (type == QLatin1String("DOWNLOAD_STATE")) {
        const DownloadProtocol::State download = DownloadProtocol::parseState(p);
        emit downloadStateChanged(download.gameId, download.state, download.bytesDone, download.bytesTotal, download.error);
    } else if (type == QLatin1String("UNINSTALL_STATE")) {
        emit uninstallStateChanged(p.value("gameId").toString(), p.value("state").toString());
    } else if (type == QLatin1String("ACCOUNT_SWITCH")) {
        emit accountSwitch(p.value("store").toString(), p.value("id").toString(),
                           p.value("state").toString(), p.value("error").toString());
    } else if (type == QLatin1String("UPDATE_STATE")) {
        setHostUpdate(p.toVariantMap());
    } else if (type == QLatin1String("LIBRARY_UPDATED")) {
        // Le GET conditionnel (If-None-Match) déduplique : refetch systématique sûr.
        refreshLibrary();
    } else {
        qInfo() << "CompanionClient: unknown event type" << type;
    }
}

// ---------------------------------------------------------------------------
// Tranche 3 : lancement (REST) + auto-soumission du PIN Moonlight
// ---------------------------------------------------------------------------

void CompanionClient::launch(const QString& gameId)
{
    if (m_token.isEmpty()) {
        emit launchFailed(QString(), QStringLiteral("UNAUTHORIZED"),
                          QStringLiteral("non appairé au host"));
        return;
    }
    QNetworkRequest req = authedRequest(QStringLiteral("/v1/launch"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    QJsonObject body{ { QStringLiteral("gameId"), gameId } };

    const int serial = ++m_launchSerial;
    m_launchInFlight = true;
    m_launchSessionId.clear();
    m_readySessionId.clear();       // reprise du même jeu : même sessionId, READY de nouveau attendu
    m_earlyLaunchEvents.clear();
    QNetworkReply* reply = m_nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, serial]() {
        reply->deleteLater();
        // Annulé par B avant cette réponse, ou remplacé par un lancement plus récent.
        const bool cancelled = serial <= m_cancelledSerial || serial != m_launchSerial;
        if (serial == m_launchSerial) m_launchInFlight = false;
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        if (http == 200 && reply->error() == QNetworkReply::NoError) {
            const QString sessionId = obj.value(QStringLiteral("sessionId")).toString();
            if (validId(sessionId)) {
                if (cancelled) {                        // l'annulation en attente part maintenant,
                    sendLaunchCancel(sessionId);
                    return;
                }
                m_launchSessionId = sessionId;
                QStringList early;
                early.swap(m_earlyLaunchEvents);
                emit launchStarted(sessionId);
                for (const QString& message : early) {
                    if (serial != m_launchSerial || m_launchSessionId != sessionId) break;
                    onWsTextMessage(message);   // même contrôle de session, ordre de réception conservé
                }
                return;
            }
        }
        if (cancelled) return;
        m_earlyLaunchEvents.clear();
        const QJsonObject error = obj.value(QStringLiteral("error")).toObject();
        const QString code = error.value(QStringLiteral("code")).toString(QStringLiteral("LAUNCH_REJECTED"));
        // SESSION_ACTIVE : le jeu en cours sur le PC (HostCompanion ≥ 2026-12-13), pour le message, et
        // la session qui tient le PC (à la racine ; aussi dans `error` depuis le 2026-12-21).
        QString active = error.value(QStringLiteral("sessionId")).toString(obj.value(QStringLiteral("sessionId")).toString());
        if (!validId(active)) active.clear();
        emit launchFailed(active, code, error.value(QStringLiteral("gameName")).toString());
    });
}

void CompanionClient::respondUpdate(bool accept)
{
    if (m_launchSessionId.isEmpty()) {
        return;
    }
    QNetworkRequest req = authedRequest(
        QStringLiteral("/v1/launch/") + m_launchSessionId + QStringLiteral("/update"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    QJsonObject body{ { QStringLiteral("accept"), accept } };
    QNetworkReply* reply = m_nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    const QString sessionId = m_launchSessionId;
    connect(reply, &QNetworkReply::finished, this, [this, reply, sessionId]() {
        reply->deleteLater();
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString code = QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("error"))
                                 .toObject().value(QStringLiteral("code")).toString();
        // 409 BAD_STATE : la session a déjà quitté la question (réponse en double) ; sa suite arrive en WS.
        if ((http >= 200 && http < 300) || code == QLatin1String("BAD_STATE") || sessionId != m_launchSessionId) return;
        qWarning() << "CompanionClient: réponse à la mise à jour refusée" << http << code;
        sendLaunchCancel(sessionId);        // (sans effet si le PC l'a déjà oubliée)
        m_launchSessionId.clear();
        emit launchFailed(sessionId, code.isEmpty() ? QStringLiteral("UPDATE_UNANSWERED") : code, QString());
    });
}

// Le flux d'une session ne démarre qu'une fois, qu'elle soit dite prête par READY ou par son état
// (READY rejoué à la reconnexion par le Companion récent, après le LAUNCH_STATE).
void CompanionClient::emitReady(const QString& sessionId, const QString& apolloAppId)
{
    if (sessionId == m_readySessionId) return;
    m_readySessionId = sessionId;
    emit launchReady(sessionId, apolloAppId);
}

void CompanionClient::cancelLaunch()
{
    if (m_launchSessionId.isEmpty()) {
        // B avant la réponse 200 (LOG-03) : envoyée dès que le sessionId arrive (launch()). Aussi
        // pendant cancelAndLaunch, qui ne relance pas un lancement annulé.
        m_cancelledSerial = m_launchSerial;
        m_earlyLaunchEvents.clear();
        return;
    }
    sendLaunchCancel(m_launchSessionId);
    m_launchSessionId.clear();
}

// Session fantôme (409 SESSION_ACTIVE alors qu'aucun jeu ne tourne) : l'annuler, puis relancer, quelle
// que soit la réponse (un nouveau 409 dira le jeu en cours). /cancel refuse une session en STREAMING :
// un jeu peut tourner hors du flux, la console ne le ferme pas d'elle-même (/v1/quit).
void CompanionClient::cancelAndLaunch(const QString& sessionId, const QString& gameId)
{
    if (!validId(sessionId) || m_token.isEmpty()) {
        launch(gameId);
        return;
    }
    const int serial = m_launchSerial;
    QNetworkReply* reply = m_nam->post(authedRequest(QStringLiteral("/v1/launch/") + sessionId + QStringLiteral("/cancel")),
                                       QByteArray());
    connect(reply, &QNetworkReply::finished, this, [this, reply, serial, gameId]() {
        reply->deleteLater();
        if (serial == m_launchSerial && serial > m_cancelledSerial) launch(gameId);   // pas après B
    });
}

void CompanionClient::sendLaunchCancel(const QString& sessionId)
{
    QNetworkRequest req = authedRequest(
        QStringLiteral("/v1/launch/") + sessionId + QStringLiteral("/cancel"));
    QNetworkReply* reply = m_nam->post(req, QByteArray());
    connect(reply, &QNetworkReply::finished, reply, &QNetworkReply::deleteLater);
}

void CompanionClient::quitGame()
{
    if (m_quitTimer->isActive()) {
        return;   // une fermeture est déjà en cours
    }
    if (m_token.isEmpty() || !m_eventsConnected) {
        // Sans WebSocket, le retour au repos ne se verrait pas.
        QTimer::singleShot(0, this, [this]() { emit gameQuitDone(false); });
        return;
    }
    m_quitTimer->start();
    QNetworkRequest req = authedRequest(QStringLiteral("/v1/quit"));
    QNetworkReply* reply = m_nam->post(req, QByteArray());
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || http != 202) {
            qInfo() << "CompanionClient: /v1/quit refusé" << http;   // 409 NO_ACTIVE_GAME : pas un jeu du Companion
            finishQuit(false);
        }
    });
}

void CompanionClient::finishQuit(bool closed)
{
    if (!m_quitTimer->isActive()) {
        return;   // déjà terminé (IDLE peut arriver deux fois)
    }
    m_quitTimer->stop();
    qInfo() << "CompanionClient: fermeture du jeu" << (closed ? "faite par le Companion" : "non faite par le Companion");
    emit gameQuitDone(closed);
}

void CompanionClient::submitMoonlightPin(const QString& pin)
{
    if (m_token.isEmpty()) {
        return; // pas encore appairé Companion → le PIN suivra le chemin de repli
    }
    QNetworkRequest req = authedRequest(QStringLiteral("/v1/pair/moonlight-pin"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    QJsonObject body{ { QStringLiteral("pin"), pin } };
    QNetworkReply* reply = m_nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, pin]() {
        reply->deleteLater();
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || (http != 204 && http != 200)) {
            qWarning() << "CompanionClient: moonlight-pin refusé par le host:" << http;
            emit moonlightPinFailed(pin);
        }
    });
}

// ---------------------------------------------------------------------------
// Téléchargement à distance (/v1/downloads) : la réponse dit seulement que l'ordre est
// pris (202) ; progression et fin arrivent en DOWNLOAD_STATE.
// ---------------------------------------------------------------------------

void CompanionClient::download(const QString& gameId) { downloadRequest(gameId, false, QString()); }
void CompanionClient::pauseDownload(const QString& gameId) { downloadRequest(gameId, false, QStringLiteral("/pause")); }
void CompanionClient::cancelDownload(const QString& gameId) { downloadRequest(gameId, true, QString()); }

void CompanionClient::downloadRequest(const QString& gameId, bool cancel, const QString& suffix)
{
    if (m_token.isEmpty()) {
        emit downloadFailed(gameId, QStringLiteral("UNAUTHORIZED"), QVariantMap());
        return;
    }
    if (!validId(gameId)) { emit downloadFailed(gameId, QStringLiteral("INVALID_ID"), QVariantMap()); return; }
    const QNetworkRequest req = authedRequest(QStringLiteral("/v1/downloads/") + gameId + suffix);
    QNetworkReply* reply = cancel ? m_nam->deleteResource(req) : m_nam->post(req, QByteArray());
    connect(reply, &QNetworkReply::finished, this, [this, reply, gameId]() {
        reply->deleteLater();
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 202) {
            return;
        }
        const DownloadProtocol::Failure failure = DownloadProtocol::parseFailure(reply->readAll());
        emit downloadFailed(gameId, failure.code, failure.details);
    });
}

void CompanionClient::uninstall(const QString& gameId)
{
    if (m_token.isEmpty()) {
        emit uninstallFailed(gameId, QStringLiteral("UNAUTHORIZED"));
        return;
    }
    if (!validId(gameId)) { emit uninstallFailed(gameId, QStringLiteral("INVALID_ID")); return; }
    QNetworkReply* reply = m_nam->post(
        authedRequest(QStringLiteral("/v1/games/") + gameId + QStringLiteral("/uninstall")), QByteArray());
    connect(reply, &QNetworkReply::finished, this, [this, reply, gameId]() {
        reply->deleteLater();
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 202) {
            return;
        }
        const QString code = QJsonDocument::fromJson(reply->readAll()).object()
                                 .value(QStringLiteral("error")).toObject()
                                 .value(QStringLiteral("code")).toString(QStringLiteral("UNINSTALL_REJECTED"));
        emit uninstallFailed(gameId, code);
    });
}

QString CompanionClient::gameIdForName(const QString& appName) const
{
    QString found;
    bool matched = false;
    for (const QJsonValue& v : m_libraryGames) {
        const QJsonObject g = v.toObject();
        if (g.value(QStringLiteral("name")).toString().compare(appName, Qt::CaseInsensitive) == 0) {
            if (matched) return QString();
            matched = true;
            found = g.value(QStringLiteral("id")).toString();
        }
    }
    return found;
}
