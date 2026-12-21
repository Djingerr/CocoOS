#include "audiomixerclient.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutexLocker>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QThread>
#include <QTimer>
#include <QUrl>

AudioMixerClient* AudioMixerClient::instance()
{
    // ponytail: vit jusqu'à la fin du processus (comme MicController), jamais détruit.
    static AudioMixerClient* client = [] {
        auto* thread = new QThread;
        thread->setObjectName(QStringLiteral("AudioMixerClient"));
        auto* c = new AudioMixerClient;
        c->moveToThread(thread);
        thread->start();
        return c;
    }();
    return client;
}

AudioMixerClient::AudioMixerClient(QObject* parent) : QObject(parent) {}

AudioMixerClient::~AudioMixerClient() = default;

AudioMixerClient::Snapshot AudioMixerClient::snapshot() const
{
    QMutexLocker locker(&m_lock);
    return m_snapshot;
}

void AudioMixerClient::setStatusLocked(Status status)
{
    if (m_snapshot.status != status) {
        m_snapshot.status = status;
        ++m_snapshot.revision;
    }
}

void AudioMixerClient::open()
{
    {
        QMutexLocker locker(&m_lock);
        m_open = true;
        if (m_snapshot.status == Idle) setStatusLocked(Loading);
    }
    QMetaObject::invokeMethod(this, "pump", Qt::QueuedConnection);
}

void AudioMixerClient::close()
{
    {
        QMutexLocker locker(&m_lock);
        m_open = false;
        m_snapshot.apps.clear();
        setStatusLocked(Idle);
        ++m_snapshot.revision;
    }
    QMetaObject::invokeMethod(this, "pump", Qt::QueuedConnection);
}

void AudioMixerClient::setVolume(const QString& id, double volume)
{
    {
        QMutexLocker locker(&m_lock);
        volume = qBound(0.0, volume, 1.0);
        for (App& app : m_snapshot.apps) {
            if (app.id == id) app.volume = volume;
        }
        Change& change = m_pending[id];
        change.hasVolume = true;
        change.volume = volume;
        ++m_snapshot.revision;
    }
    QMetaObject::invokeMethod(this, "pump", Qt::QueuedConnection);
}

void AudioMixerClient::setMuted(const QString& id, bool muted)
{
    {
        QMutexLocker locker(&m_lock);
        for (App& app : m_snapshot.apps) {
            if (app.id == id) app.muted = muted;
        }
        Change& change = m_pending[id];
        change.hasMuted = true;
        change.muted = muted;
        ++m_snapshot.revision;
    }
    QMetaObject::invokeMethod(this, "pump", Qt::QueuedConnection);
}

AudioMixerClient::Launch AudioMixerClient::launch() const
{
    QMutexLocker locker(&m_lock);
    Launch launch = m_launch;
    // PC muet depuis 2 s (liaison coupée, Companion qui redémarre) : son dernier état ne vaut plus.
    if (launch.known && m_launchAt.hasExpired(2000)) launch.known = false;
    return launch;
}

void AudioMixerClient::watchLaunch(bool on)
{
    {
        QMutexLocker locker(&m_lock);
        m_watchLaunch = on;
        ++m_launchGeneration;
        m_launch = Launch();
    }
    QMetaObject::invokeMethod(this, "pump", Qt::QueuedConnection);
}

void AudioMixerClient::configure(const QString& host, quint16 port, const QString& token, const QString& pinnedFingerprint)
{
    if (host == m_host && port == m_port && token == m_token && pinnedFingerprint == m_pinned) return;
    m_host = host;
    m_port = port;
    m_token = token;
    m_pinned = pinnedFingerprint;
    {
        QMutexLocker locker(&m_lock);
        m_snapshot.apps.clear();
        ++m_launchGeneration;
        m_launch = Launch();
        m_pending.clear();
        ++m_snapshot.revision;
    }
    if (m_nam) m_nam->clearConnectionCache();
    pump();
}

void AudioMixerClient::ensureNetwork()
{
    if (m_nam) return;
    m_nam = new QNetworkAccessManager(this);
    // TLS auto-signé du PC : seule l'empreinte épinglée à l'appairage fait foi, même si la PKI
    // accepterait le certificat (jamais de confiance au premier contact ici).
    connect(m_nam, &QNetworkAccessManager::sslErrors, this, [this](QNetworkReply* reply, const QList<QSslError>&) {
        if (pinOk(reply)) reply->ignoreSslErrors();
    });
    connect(m_nam, &QNetworkAccessManager::encrypted, this, [this](QNetworkReply* reply) {
        if (!pinOk(reply)) {
            qWarning() << "AudioMixerClient: certificat du PC inattendu — refus";
            reply->abort();
        }
    });
    m_poll = new QTimer(this);
    connect(m_poll, &QTimer::timeout, this, &AudioMixerClient::requestList);
    m_launchPoll = new QTimer(this);
    connect(m_launchPoll, &QTimer::timeout, this, &AudioMixerClient::requestLaunch);
}

bool AudioMixerClient::pinOk(QNetworkReply* reply) const
{
    const QByteArray seen = reply->sslConfiguration().peerCertificate().digest(QCryptographicHash::Sha256).toHex();
    return !m_pinned.isEmpty() && QString::fromLatin1(seen).compare(m_pinned, Qt::CaseInsensitive) == 0;
}

QString AudioMixerClient::url(const QString& path) const
{
    QUrl u;
    u.setScheme(QStringLiteral("https"));
    u.setHost(m_host);
    u.setPort(m_port);
    u.setPath(path);
    return u.toString(QUrl::FullyEncoded);
}

void AudioMixerClient::pump()
{
    ensureNetwork();
    const bool configured = !m_host.isEmpty() && !m_token.isEmpty() && !m_pinned.isEmpty();
    bool open;
    bool watchLaunch;
    QVector<QPair<QString, Change>> toSend;
    {
        QMutexLocker locker(&m_lock);
        open = m_open;
        watchLaunch = m_watchLaunch;
        if (open && !configured) setStatusLocked(Unavailable);
        if (configured) {
            for (auto it = m_pending.begin(); it != m_pending.end();) {
                if (m_inFlight.contains(it.key())) { ++it; continue; }
                toSend.append({ it.key(), it.value() });
                m_inFlight.insert(it.key());
                it = m_pending.erase(it);
            }
        }
    }
    if (open && configured && !m_poll->isActive()) {
        m_poll->start(m_pollMs);
        requestList();          // l'ouverture : tout de suite
    }
    else if (!open) {
        m_poll->stop();
    }
    for (const auto& item : toSend) post(item.first, item.second);
    if (watchLaunch && configured && !m_launchPoll->isActive()) {
        m_launchPoll->start(100);   // le rideau doit tomber avant que le bureau n'arrive à l'écran
        requestLaunch();
    }
    else if (!watchLaunch) {
        m_launchPoll->stop();
    }
}

void AudioMixerClient::requestLaunch()
{
    if (m_launchInFlight || m_host.isEmpty()) return;
    quint64 generation;
    {
        QMutexLocker locker(&m_lock);
        if (!m_watchLaunch) return;
        generation = m_launchGeneration;
    }
    QNetworkRequest req{ QUrl(url(QStringLiteral("/v1/session"))) };
    req.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    req.setTransferTimeout(m_timeoutMs);
    m_launchInFlight = true;
    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation] {
        reply->deleteLater();
        m_launchInFlight = false;
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();
        QMutexLocker locker(&m_lock);
        if (!m_watchLaunch || generation != m_launchGeneration) return;
        if (reply->error() != QNetworkReply::NoError || http != 200 || o.value(QStringLiteral("state")).toString().isEmpty()) {
            m_launch.observeSteam(false);
            return;
        }
        m_launch.known = true;
        m_launchAt.start();
        m_launch.state = o.value(QStringLiteral("state")).toString();
        m_launch.gameVisible = o.value(QStringLiteral("gameVisible")).toBool();
        m_launch.gameOnScreen = o.value(QStringLiteral("gameOnScreen")).toBool(m_launch.gameVisible);
        m_launch.observeSteam(o.value(QStringLiteral("steamPrompt")).toBool());
        m_launch.steamWaiting = o.value(QStringLiteral("steamWaiting")).toBool();
    });
}

void AudioMixerClient::requestList()
{
    if (m_listInFlight || m_host.isEmpty()) return;
    QNetworkRequest req{ QUrl(url(QStringLiteral("/v1/audio"))) };
    req.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    req.setTransferTimeout(m_timeoutMs);
    m_listInFlight = true;
    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_listInFlight = false;
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        QMutexLocker locker(&m_lock);
        if (!m_open) return;
        if (http == 401) {
            m_snapshot.apps.clear();
            setStatusLocked(Unauthorized);
        }
        else if (reply->error() != QNetworkReply::NoError || http != 200) {
            // PC injoignable, délai, empreinte refusée, 404 (pas de sortie, ou Companion ancien)
            m_snapshot.apps.clear();
            setStatusLocked(Unavailable);
            ++m_snapshot.revision;
        }
        else {
            locker.unlock();
            applyList(reply->readAll());
        }
    });
}

void AudioMixerClient::applyList(const QByteArray& body)
{
    const QJsonArray array = QJsonDocument::fromJson(body).object().value(QStringLiteral("apps")).toArray();
    QVector<App> apps;
    for (const QJsonValue& value : array) {
        const QJsonObject o = value.toObject();
        App app;
        app.id = o.value(QStringLiteral("id")).toString();
        if (app.id.isEmpty()) continue;
        app.name = o.value(QStringLiteral("name")).toString(app.id);
        app.volume = qBound(0.0, o.value(QStringLiteral("volume")).toDouble(1), 1.0);
        app.muted = o.value(QStringLiteral("muted")).toBool();
        app.active = o.value(QStringLiteral("active")).toBool();
        app.activeKnown = o.contains(QStringLiteral("active"));
        app.game = o.value(QStringLiteral("game")).toBool();
        apps.append(app);
    }
    QMutexLocker locker(&m_lock);
    if (!m_open) return;
    // Un réglage pas encore confirmé par le PC garde la valeur de l'écran.
    for (App& app : apps) {
        if (!m_pending.contains(app.id) && !m_inFlight.contains(app.id)) continue;
        for (const App& shown : std::as_const(m_snapshot.apps)) {
            if (shown.id == app.id) { app.volume = shown.volume; app.muted = shown.muted; }
        }
    }
    m_snapshot.apps = apps;
    m_snapshot.status = Ready;
    ++m_snapshot.revision;
}

void AudioMixerClient::post(const QString& id, const Change& change)
{
    QJsonObject body;
    if (change.hasVolume) body.insert(QStringLiteral("volume"), change.volume);
    if (change.hasMuted) body.insert(QStringLiteral("muted"), change.muted);
    QNetworkRequest req{ QUrl(url(QStringLiteral("/v1/audio/") + id)) };
    req.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(m_timeoutMs);
    QNetworkReply* reply = m_nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, id] {
        reply->deleteLater();
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        {
            QMutexLocker locker(&m_lock);
            m_inFlight.remove(id);
            if (http == 404) {          // l'appli s'est fermée : son fader disparaît
                m_pending.remove(id);
                for (int i = m_snapshot.apps.size() - 1; i >= 0; --i) {
                    if (m_snapshot.apps.at(i).id == id) m_snapshot.apps.remove(i);
                }
                ++m_snapshot.revision;
            }
            else if (http == 401) {
                m_snapshot.apps.clear();
                setStatusLocked(Unauthorized);
            }
        }
        pump();     // la valeur suivante de cette appli, s'il y en a une
    });
}
