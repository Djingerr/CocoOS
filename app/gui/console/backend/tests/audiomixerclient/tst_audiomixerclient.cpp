// AudioMixerClient contre un faux PC (HTTPS local, certificat auto-signé épinglé).
// Comme en jeu, le client et le faux PC vivent chacun sur leur fil et le fil du test ne fait
// tourner AUCUNE boucle d'événements : il dort et relit l'instantané (Qt suspendu pendant le flux).

#include "audiomixerclient.h"

#include <QCryptographicHash>
#include <QDeadlineTimer>
#include <QFile>
#include <QHash>
#include <QMutex>
#include <QProcess>
#include <QSslKey>
#include <QSslServer>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <functional>

namespace {

QByteArray reply(int code, const QByteArray& body = QByteArray())
{
    return "HTTP/1.1 " + QByteArray::number(code) + " X\r\nContent-Type: application/json\r\nContent-Length: "
        + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
}

const QByteArray LIST = R"({"apps":[{"id":"cs2","name":"Counter-Strike 2","volume":0.85,"muted":false,"active":true,"game":true},
                                     {"id":"discord","name":"Discord","volume":0.6,"muted":true},
                                     {"id":"system","name":"Sons système","volume":1,"muted":false,"active":false,"game":false}]})";

}

// Le faux PC : répond selon `answers` (clé « GET /v1/audio », « POST /v1/audio/discord ») ;
// sans réponse prévue, la requête reste en attente jusqu'à release().
class FakePc : public QObject
{
    Q_OBJECT
public:
    QSslConfiguration ssl;
    QMutex lock;
    QHash<QByteArray, QByteArray> answers;
    QList<QByteArray> requests;      // « POST /v1/audio/discord {"volume":0.5} »
    QByteArray lastAuthorization;
    QList<QPair<QByteArray, QTcpSocket*>> held;
    quint16 port = 0;

    void answer(const QByteArray& key, const QByteArray& response)
    {
        QMutexLocker l(&lock);
        if (response.isEmpty()) answers.remove(key);
        else answers.insert(key, response);
    }
    QList<QByteArray> log() { QMutexLocker l(&lock); return requests; }
    int count(const QByteArray& prefix)
    {
        int n = 0;
        for (const QByteArray& r : log()) n += r.startsWith(prefix);
        return n;
    }

public slots:
    void listen()
    {
        auto* server = new QSslServer(this);
        server->setSslConfiguration(ssl);
        connect(server, &QSslServer::pendingConnectionAvailable, this, [this, server] {
            while (QTcpSocket* s = server->nextPendingConnection()) {
                connect(s, &QIODevice::readyRead, this, [this, s] { read(s); });
            }
        });
        server->listen(QHostAddress::LocalHost);
        port = server->serverPort();
    }
    void release(const QByteArray& key)
    {
        QMutexLocker l(&lock);
        for (int i = held.size() - 1; i >= 0; --i) {
            if (held.at(i).first == key && answers.contains(key)) {
                held.at(i).second->write(answers.value(key));
                held.removeAt(i);
            }
        }
    }

private:
    void read(QTcpSocket* s)
    {
        QByteArray buffer = s->property("buffer").toByteArray() + s->readAll();
        for (;;) {
            const int end = buffer.indexOf("\r\n\r\n");
            if (end < 0) break;
            const QByteArray head = buffer.left(end);
            int length = 0;
            QByteArray auth;
            for (const QByteArray& line : head.split('\n')) {
                const QByteArray l = line.trimmed();
                if (l.toLower().startsWith("content-length:")) length = l.mid(15).trimmed().toInt();
                if (l.toLower().startsWith("authorization:")) auth = l.mid(14).trimmed();
            }
            if (buffer.size() < end + 4 + length) break;
            const QList<QByteArray> start = head.left(head.indexOf('\r')).split(' ');
            const QByteArray key = start.value(0) + ' ' + start.value(1);
            const QByteArray body = buffer.mid(end + 4, length);
            buffer.remove(0, end + 4 + length);
            QMutexLocker l(&lock);
            requests.append(body.isEmpty() ? key : key + ' ' + body);
            lastAuthorization = auth;
            if (answers.contains(key)) s->write(answers.value(key));
            else held.append({ key, s });
        }
        s->setProperty("buffer", buffer);
    }
};

class TestAudioMixerClient : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    QSslCertificate m_cert;
    QSslKey m_key;
    QString m_fingerprint;
    QThread m_pcThread, m_clientThread;
    FakePc* m_pc = nullptr;
    AudioMixerClient* m_client = nullptr;

    // Attend sans boucle d'événements sur ce fil.
    static bool waitFor(const std::function<bool()>& condition, int ms = 5000)
    {
        QDeadlineTimer deadline(ms);
        while (!condition()) {
            if (deadline.hasExpired()) return false;
            QThread::msleep(10);
        }
        return true;
    }
    AudioMixerClient::Snapshot snap() const { return m_client->snapshot(); }
    void configure(const QString& fingerprint)
    {
        QMetaObject::invokeMethod(m_client, "configure", Qt::BlockingQueuedConnection,
                                  Q_ARG(QString, QStringLiteral("127.0.0.1")), Q_ARG(quint16, m_pc->port),
                                  Q_ARG(QString, QStringLiteral("jeton")), Q_ARG(QString, fingerprint));
    }

private slots:
    void initTestCase()
    {
        QProcess openssl;
        openssl.setWorkingDirectory(m_dir.path());
        openssl.start(QStringLiteral("openssl"), { "req", "-x509", "-subj", "/CN=pc", "-newkey", "ec", "-pkeyopt",
                      "ec_paramgen_curve:prime256v1", "-nodes", "-days", "1", "-keyout", "k.pem", "-out", "c.pem" });
        QVERIFY2(openssl.waitForFinished(15000) && openssl.exitCode() == 0, "openssl indisponible");
        QFile certFile(m_dir.filePath(QStringLiteral("c.pem"))), keyFile(m_dir.filePath(QStringLiteral("k.pem")));
        QVERIFY(certFile.open(QIODevice::ReadOnly) && keyFile.open(QIODevice::ReadOnly));
        m_cert = QSslCertificate(&certFile);
        m_key = QSslKey(&keyFile, QSsl::Ec);
        m_fingerprint = QString::fromLatin1(m_cert.digest(QCryptographicHash::Sha256).toHex());
        m_pcThread.start();
        m_clientThread.start();
    }
    void cleanupTestCase()
    {
        m_pcThread.quit();
        m_clientThread.quit();
        m_pcThread.wait();
        m_clientThread.wait();
    }
    void init()
    {
        m_pc = new FakePc;
        m_pc->ssl = QSslConfiguration::defaultConfiguration();
        m_pc->ssl.setLocalCertificate(m_cert);
        m_pc->ssl.setPrivateKey(m_key);
        m_pc->ssl.setPeerVerifyMode(QSslSocket::VerifyNone);
        m_pc->moveToThread(&m_pcThread);
        QMetaObject::invokeMethod(m_pc, "listen", Qt::BlockingQueuedConnection);
        QVERIFY2(m_pc->port != 0, "boucle locale indisponible (ip link set lo up)");
        m_client = new AudioMixerClient;
        m_client->setPollInterval(100);
        m_client->setTimeout(500);
        m_client->moveToThread(&m_clientThread);
    }
    void cleanup()
    {
        m_client->close();
        m_client->deleteLater();
        m_pc->deleteLater();
    }

    void lecture()
    {
        m_pc->answer("GET /v1/audio", reply(200, LIST));
        configure(m_fingerprint);
        QCOMPARE(snap().status, AudioMixerClient::Idle);   // rien avant l'ouverture
        QCOMPARE(m_pc->count("GET"), 0);
        m_client->open();
        QVERIFY(waitFor([&] { return snap().status == AudioMixerClient::Ready; }));
        const auto s = snap();
        QCOMPARE(s.apps.size(), 3);
        QCOMPARE(s.apps.at(0).id, QStringLiteral("cs2"));
        QCOMPARE(s.apps.at(0).volume, 0.85);
        QVERIFY(s.apps.at(0).game && s.apps.at(0).active && s.apps.at(0).activeKnown);
        QVERIFY(!s.apps.at(1).activeKnown);
        QVERIFY(s.apps.at(1).muted && !s.apps.at(1).active && !s.apps.at(1).game);   // champs facultatifs absents
        QCOMPARE(s.apps.at(2).name, QStringLiteral("Sons système"));
        QCOMPARE(m_pc->lastAuthorization, QByteArray("Bearer jeton"));
        // Relu toutes les secondes (ici 100 ms) tant que c'est ouvert, plus après.
        QVERIFY(waitFor([&] { return m_pc->count("GET") >= 3; }));
        m_client->close();
        QCOMPARE(snap().status, AudioMixerClient::Idle);
        QThread::msleep(300);
        const int after = m_pc->count("GET");
        QThread::msleep(300);
        QCOMPARE(m_pc->count("GET"), after);
    }

    // Un seul POST en vol par appli ; la dernière valeur part ensuite ; un GET n'écrase pas
    // une valeur pas encore confirmée.
    void envoiRegroupe()
    {
        m_pc->answer("GET /v1/audio", reply(200, LIST));
        configure(m_fingerprint);
        m_client->open();
        QVERIFY(waitFor([&] { return snap().status == AudioMixerClient::Ready; }));
        m_client->setVolume(QStringLiteral("discord"), 0.5);        // reste en attente chez le PC
        QVERIFY(waitFor([&] { return m_pc->count("POST /v1/audio/discord") == 1; }));
        m_client->setVolume(QStringLiteral("discord"), 0.55);
        m_client->setVolume(QStringLiteral("discord"), 0.7);
        m_client->setMuted(QStringLiteral("discord"), false);
        QCOMPARE(snap().apps.at(1).volume, 0.7);                     // l'écran suit tout de suite
        const int gets = m_pc->count("GET");
        QVERIFY(waitFor([&] { return m_pc->count("GET") >= gets + 2; }));   // le PC dit encore 0,6 muet
        QCOMPARE(snap().apps.at(1).volume, 0.7);
        QVERIFY(!snap().apps.at(1).muted);
        QCOMPARE(m_pc->count("POST"), 1);
        m_pc->answer("POST /v1/audio/discord", reply(204));
        QMetaObject::invokeMethod(m_pc, "release", Q_ARG(QByteArray, "POST /v1/audio/discord"));
        QVERIFY(waitFor([&] { return m_pc->count("POST") == 2; }));
        QThread::msleep(300);
        const QList<QByteArray> posts = [&] {
            QList<QByteArray> p;
            for (const QByteArray& r : m_pc->log()) if (r.startsWith("POST")) p.append(r);
            return p;
        }();
        QCOMPARE(posts.size(), 2);
        QCOMPARE(posts.at(0), QByteArray(R"(POST /v1/audio/discord {"volume":0.5})"));
        QCOMPARE(posts.at(1), QByteArray(R"(POST /v1/audio/discord {"muted":false,"volume":0.7})"));
    }

    void nonAutorise()
    {
        m_pc->answer("GET /v1/audio", reply(401));
        configure(m_fingerprint);
        m_client->open();
        QVERIFY(waitFor([&] { return snap().status == AudioMixerClient::Unauthorized; }));
    }

    void pasDeSortieOuCompanionAncien()
    {
        m_pc->answer("GET /v1/audio", reply(404));
        configure(m_fingerprint);
        m_client->open();
        QVERIFY(waitFor([&] { return snap().status == AudioMixerClient::Unavailable; }));
        QVERIFY(snap().apps.isEmpty());
    }

    // POST 404 : l'appli s'est fermée, son fader disparaît (et le GET suivant ne la ramène pas).
    void appliFermee()
    {
        m_pc->answer("GET /v1/audio", reply(200, LIST));
        m_pc->answer("POST /v1/audio/discord", reply(404));
        configure(m_fingerprint);
        m_client->open();
        QVERIFY(waitFor([&] { return snap().status == AudioMixerClient::Ready; }));
        m_pc->answer("GET /v1/audio", reply(200, R"({"apps":[{"id":"cs2","name":"Counter-Strike 2","volume":1,"muted":false}]})"));
        m_client->setMuted(QStringLiteral("discord"), true);
        QVERIFY(waitFor([&] { return snap().apps.size() == 1; }));
        QCOMPARE(snap().apps.at(0).id, QStringLiteral("cs2"));
    }

    void delai()
    {
        configure(m_fingerprint);               // aucune réponse prévue : le PC ne répond jamais
        m_client->open();
        QCOMPARE(snap().status, AudioMixerClient::Loading);
        QVERIFY(waitFor([&] { return snap().status == AudioMixerClient::Unavailable; }, 3000));
    }

    void empreinteRefusee()
    {
        m_pc->answer("GET /v1/audio", reply(200, LIST));
        configure(QString(64, QLatin1Char('a')));
        m_client->open();
        QVERIFY(waitFor([&] { return snap().status == AudioMixerClient::Unavailable; }));
        QThread::msleep(300);
        QCOMPARE(m_pc->count("GET"), 0);        // aucune requête n'a passé le TLS
        QVERIFY(snap().apps.isEmpty());
    }

    // Le rideau du lancement (StreamMenu) : GET /v1/session tant qu'on le suit, plus après.
    void sessionDeLancement()
    {
        m_pc->answer("GET /v1/session", reply(200, R"({"sessionId":"s","gameId":"g","state":"STREAMING","gameVisible":true,"steamPrompt":false,"error":null})"));
        configure(m_fingerprint);
        QVERIFY(!m_client->launch().known);
        m_client->watchLaunch(true);
        QVERIFY(waitFor([&] { return m_client->launch().known; }));
        const auto launch = m_client->launch();
        QCOMPARE(launch.state, QStringLiteral("STREAMING"));
        QVERIFY(launch.gameVisible && !launch.steamPromptStable());
        QVERIFY(launch.gameOnScreen);   // Companion sans ce champ : « vu » vaut « à l'écran »
        QVERIFY(!launch.steamWaiting);  // Companion sans ce champ : pas de demande de Steam
        QCOMPARE(m_pc->count("GET /v1/audio"), 0);   // le mixeur, lui, reste fermé
        m_client->watchLaunch(false);
        QVERIFY(!m_client->launch().known);
        QThread::msleep(400);
        const int after = m_pc->count("GET /v1/session");
        QThread::msleep(400);
        QCOMPARE(m_pc->count("GET /v1/session"), after);
    }

    // PC muet (liaison coupée) : après 2 s sans réponse, son dernier état n'est plus « connu » ;
    // le rideau se lève alors au délai de secours et le flux reste ouvert (StreamMenu).
    void sessionMuetteDevientInconnue()
    {
        m_pc->answer("GET /v1/session", reply(200, R"({"state":"READY","gameVisible":false})"));
        configure(m_fingerprint);
        m_client->watchLaunch(true);
        QVERIFY(waitFor([&] { return m_client->launch().known; }));
        m_pc->answer("GET /v1/session", QByteArray());          // plus de réponse : requêtes retenues
        QThread::msleep(1000);
        QVERIFY(m_client->launch().known);                      // un relevé lent n'est pas encore une coupure
        QVERIFY(waitFor([&] { return !m_client->launch().known; }, 3000));
        QCOMPARE(m_client->launch().state, QStringLiteral("READY"));
        m_client->watchLaunch(false);
    }

    void steamPassagerPuisPersistant()
    {
        const QByteArray steam = reply(200, R"({"state":"READY","gameVisible":false,"steamPrompt":true})");
        m_pc->answer("GET /v1/session", steam);
        configure(m_fingerprint);
        m_client->watchLaunch(true);
        QVERIFY(waitFor([&] { return m_pc->count("GET /v1/session") >= 3; }));
        QVERIFY(!m_client->launch().steamPromptStable());
        m_pc->answer("GET /v1/session", reply(200, R"({"state":"READY","gameVisible":false,"steamPrompt":true,"steamWaiting":true})"));
        QVERIFY(waitFor([&] { return m_client->launch().steamWaiting; }));   // vraie demande de Steam
        m_pc->answer("GET /v1/session", reply(200, R"({"state":"STREAMING","gameVisible":true,"steamPrompt":false})"));
        QVERIFY(waitFor([&] { return m_client->launch().gameVisible; }));
        QVERIFY(!m_client->launch().steamPromptStable());

        m_pc->answer("GET /v1/session", steam);
        QVERIFY(waitFor([&] { return m_client->launch().steamPromptStable(); }));
        m_pc->answer("GET /v1/session", reply(503));
        QVERIFY(waitFor([&] { return !m_client->launch().steamPromptStable(); }));
        m_client->watchLaunch(false);
    }

    void jeuParti()
    {
        m_pc->answer("GET /v1/session", reply(200, R"({"state":"STREAMING","gameVisible":true,"gameOnScreen":false})"));
        configure(m_fingerprint);
        m_client->watchLaunch(true);
        QVERIFY(waitFor([&] { return m_client->launch().known; }));
        QVERIFY(m_client->launch().gameVisible && !m_client->launch().gameOnScreen);
        m_client->watchLaunch(false);
    }

    void rideauSuitLecran()
    {
        using C = AudioMixerClient::Curtain;
        bool seen = false;
        QCOMPARE(AudioMixerClient::curtainStep(true, false, seen), C::Keep);   // Steam devant : on attend
        QCOMPARE(AudioMixerClient::curtainStep(true, true, seen), C::Lift);    // le jeu est là
        QCOMPARE(AudioMixerClient::curtainStep(false, true, seen), C::Keep);
        QCOMPARE(AudioMixerClient::curtainStep(false, false, seen), C::Drop);  // il part
        QCOMPARE(AudioMixerClient::curtainStep(true, false, seen), C::Keep);
        QCOMPARE(AudioMixerClient::curtainStep(true, true, seen), C::Lift);    // il revient
        QCOMPARE(AudioMixerClient::curtainStep(false, false, seen), C::Drop);
        QCOMPARE(AudioMixerClient::curtainStep(false, false, seen), C::Keep);  // levé à la demande : il reste
    }

    // Seuls les états de fin ferment le flux ; un état inconnu ou une session recréée (Companion
    // relancé : nouveau sessionId, STREAMING) le gardent.
    void finDeSessionExplicite()
    {
        for (const char* state : { "IDLE", "TEARDOWN", "ABORTED", "ERROR" })
            QVERIFY2(AudioMixerClient::sessionEnded(QLatin1String(state)), state);
        for (const char* state : { "READY", "STREAMING", "CHECKING", "UPDATING", "PAUSED_BY_HOST", "" })
            QVERIFY2(!AudioMixerClient::sessionEnded(QLatin1String(state)), state);
    }

    // Companion d'avant /v1/session (404) : jamais « connu », le rideau se lèvera seul.
    void sessionCompanionAncien()
    {
        m_pc->answer("GET /v1/session", reply(404));
        configure(m_fingerprint);
        m_client->watchLaunch(true);
        QVERIFY(waitFor([&] { return m_pc->count("GET /v1/session") >= 2; }));
        QVERIFY(!m_client->launch().known);
        m_client->watchLaunch(false);
    }

    void nonAppaire()
    {
        QMetaObject::invokeMethod(m_client, "configure", Qt::BlockingQueuedConnection,
                                  Q_ARG(QString, QString()), Q_ARG(quint16, 0), Q_ARG(QString, QString()), Q_ARG(QString, QString()));
        m_client->open();
        QVERIFY(waitFor([&] { return snap().status == AudioMixerClient::Unavailable; }));
    }
};

QTEST_GUILESS_MAIN(TestAudioMixerClient)
#include "tst_audiomixerclient.moc"
