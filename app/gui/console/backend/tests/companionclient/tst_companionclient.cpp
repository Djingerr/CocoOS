// Test local des invariants du client, sans PC ni socket réseau.
// Construction et exécution (configuration et cache isolés, sans réseau) :
//   mkdir -p /tmp/coco-companion-test && cd /tmp/coco-companion-test
//   qmake6 <worktree>/app/gui/console/backend/tests/companionclient/companionclient.pro && make -j4
//   XDG_CONFIG_HOME=$PWD/cfg XDG_CACHE_HOME=$PWD/cache QT_QPA_PLATFORM=offscreen \
//     unshare -rn sh -c 'ip link set lo up && ./tst_companionclient'
// (serveur TLS local sur 127.0.0.1 seulement ; openssl requis pour les certificats de test)
#include <QtTest>
#include <functional>
#include <memory>
#include <QBuffer>
#include <QHostAddress>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QSettings>
#include <QSslCertificate>
#include <QSslKey>
#include <QSslServer>
#include <QProcess>
#include <QTemporaryDir>
#include <sys/stat.h>
#include <qmdnsengine/server.h>
#include <qmdnsengine/browser.h>
#include <qmdnsengine/service.h>
#include <qmdnsengine/resolver.h>
#include <fcntl.h>
#include <sys/syscall.h>
#include <unistd.h>

// Faux chmod() (QFile::setPermissions passe par celui de la libc), sur le seul fichier
// g_chmodPath : note si le jeton y est déjà écrit quand ses droits sont restreints, ou échoue.
static QString g_chmodPath;
static QByteArray g_chmodSecret;
static bool g_chmodFails = false;
static QList<bool> g_secretAtChmod;
extern "C" int chmod(const char* path, mode_t mode) noexcept
{
    if (!g_chmodPath.isEmpty() && QString::fromLocal8Bit(path) == g_chmodPath) {
        if (g_chmodFails) {
            errno = EPERM;
            return -1;
        }
        QFile file(g_chmodPath);
        g_secretAtChmod << (file.open(QIODevice::ReadOnly) && file.readAll().contains(g_chmodSecret));
    }
    return int(::syscall(SYS_fchmodat, AT_FDCWD, path, mode));
}

#include "backend/identitymanager.h"
#define private public
#include "companionclient.h"
#undef private

// Faux Companion TLS local (127.0.0.1, certificat auto-signé) : `answer` reçoit chaque morceau
// de requête lu et rend la réponse HTTP à écrire, ou rien pour la retenir.
struct FakeHost
{
    QTemporaryDir dir;
    QSslCertificate cert;
    QSslServer server;
    QByteArray received;
    std::function<QByteArray(const QByteArray&)> answer;

    bool start()
    {
        QProcess openssl;
        openssl.setWorkingDirectory(dir.path());
        openssl.start(QStringLiteral("openssl"), { "req", "-x509", "-subj", "/CN=pc", "-newkey", "ec", "-pkeyopt",
                      "ec_paramgen_curve:prime256v1", "-nodes", "-days", "1", "-keyout", "k.pem", "-out", "c.pem" });
        if (!openssl.waitForFinished(15000) || openssl.exitCode() != 0) return false;
        QFile certFile(dir.filePath(QStringLiteral("c.pem"))), keyFile(dir.filePath(QStringLiteral("k.pem")));
        if (!certFile.open(QIODevice::ReadOnly) || !keyFile.open(QIODevice::ReadOnly)) return false;
        cert = QSslCertificate(&certFile);
        QSslConfiguration ssl = QSslConfiguration::defaultConfiguration();
        ssl.setLocalCertificate(cert);
        ssl.setPrivateKey(QSslKey(&keyFile, QSsl::Ec));
        ssl.setPeerVerifyMode(QSslSocket::VerifyNone);
        server.setSslConfiguration(ssl);
        QObject::connect(&server, &QSslServer::pendingConnectionAvailable, &server, [this] {
            while (QTcpSocket* s = server.nextPendingConnection())
                QObject::connect(s, &QIODevice::readyRead, s, [this, s] {
                    const QByteArray chunk = s->readAll();
                    received += chunk;
                    const QByteArray response = answer ? answer(chunk) : QByteArray();
                    if (!response.isEmpty()) s->write(response);
                });
        });
        return server.listen(QHostAddress::LocalHost);
    }
    // Le client, appairé à ce faux PC.
    void pair(CompanionClient& client)
    {
        client.m_hostAddress = QHostAddress(QHostAddress::LocalHost);
        client.m_port = server.serverPort();
        client.m_token = QStringLiteral("jeton");
        client.m_pinnedFingerprint = client.m_certFingerprint
            = QString::fromLatin1(cert.digest(QCryptographicHash::Sha256).toHex());
    }
};
static QByteArray http(int code, const QByteArray& body = QByteArray())
{
    return "HTTP/1.1 " + QByteArray::number(code) + " X\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
        + QByteArray::number(body.size()) + "\r\n\r\n" + body;
}

class CompanionSecurityTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase() {
        qputenv("CLIENT_KEY_ALGORITHM", "EC");              // identité de la console : sans l'attente d'une clé RSA
        QCoreApplication::setOrganizationName(QStringLiteral("CocoTest"));
        QCoreApplication::setApplicationName(QStringLiteral("CompanionSecurityTest"));
        QSettings().clear();
    }
    // Le nom de la console part avec chaque requête authentifiée, REST et WebSocket ; changé, le PC l'apprend aussitôt.
    void nomDeLaConsole() {
        FakeHost host;
        QVERIFY2(host.start(), "openssl ou boucle locale indisponible (ip link set lo up)");
        host.answer = [](const QByteArray& r) { return r.contains("GET /v1/library") ? http(304) : QByteArray(); };
        CompanionClient client;
        QSignalSpy changed(&client, &CompanionClient::consoleNameChanged);
        host.pair(client);
        QVERIFY(!client.authedRequest(QStringLiteral("/v1/library")).hasRawHeader("X-Console-Name"));
        client.setConsoleName(QStringLiteral("Salon d'Élodie"));
        client.setConsoleName(QStringLiteral("Salon d'Élodie"));
        QCOMPARE(changed.size(), 1);
        QTest::qWait(100);
        QVERIFY(host.received.isEmpty());                   // PC pas encore joint : rien à lui dire
        const QByteArray header = "x-console-name: salon%20d%27%c3%89lodie\r\n";
        client.m_peerCertificate = host.cert;
        client.connectEvents();
        QTRY_VERIFY_WITH_TIMEOUT(host.received.contains("GET /v1/events"), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(host.received.toLower().contains(header), 10000);
        host.received.clear();
        client.m_eventsConnected = true;
        client.setConsoleName(QStringLiteral("Chambre"));
        QTRY_VERIFY_WITH_TIMEOUT(host.received.contains("GET /v1/library"), 10000);
        QVERIFY(host.received.toLower().contains("x-console-name: chambre\r\n"));
        client.m_token.clear();                             // sans jeton, la console ne dit pas qui elle est
        QVERIFY(!client.authedRequest(QStringLiteral("/v1/library")).hasRawHeader("X-Console-Name"));
        client.forgetHost();
    }
    // hostForgotten : une fois, quand le PC a répondu (ou refusé), au plus 10 s après s'il se tait, et au tour
    // de boucle suivant sans PC.
    void oubliTermine() {
        CompanionClient client;
        QSignalSpy forgotten(&client, &CompanionClient::hostForgotten);
        client.forgetHost();                                // jamais associé
        QCOMPARE(forgotten.size(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(forgotten.size(), 1, 1000);

        for (int status : { 204, 500 }) {
            FakeHost host;
            QVERIFY2(host.start(), "openssl ou boucle locale indisponible (ip link set lo up)");
            bool answered = false;
            host.answer = [&](const QByteArray& r) { answered = r.contains("DELETE /v1/pair "); return answered ? http(status) : QByteArray(); };
            host.pair(client);
            forgotten.clear();
            client.forgetHost();
            client.forgetHost();                            // le second n'annonce rien avant la réponse au premier
            QTRY_COMPARE_WITH_TIMEOUT(forgotten.size(), 1, 9000);
            QVERIFY(answered);
        }

        FakeHost mute;                                      // reçoit la demande, ne répond jamais
        QVERIFY(mute.start());
        mute.pair(client);
        forgotten.clear();
        QElapsedTimer clock;
        clock.start();
        client.forgetHost();
        QTRY_COMPARE_WITH_TIMEOUT(forgotten.size(), 1, 12000);
        QVERIFY(mute.received.contains("DELETE /v1/pair ") && clock.elapsed() > 9000);

        mute.pair(client);
        mute.server.close();                                // PC éteint, port fermé
        forgotten.clear();
        client.forgetHost();
        QTRY_COMPARE_WITH_TIMEOUT(forgotten.size(), 1, 11000);
        QTest::qWait(200);
        QCOMPARE(forgotten.size(), 1);
    }
    // SEC-A-2 / SEC-B-2 : le serveur B présente un certificat que la PKI accepte (CA locale
    // ajoutée à la configuration par défaut, comme une CA d'entreprise du système). Le pin
    // du vrai PC (A) doit quand même refuser B avant tout envoi du Bearer (REST et WSS).
    void pinControleMemeSiPkiAccepte() {
        QTemporaryDir dir;
        auto run = [&](const QStringList& args) {
            QProcess openssl;
            openssl.setWorkingDirectory(dir.path());
            openssl.start(QStringLiteral("openssl"), args);
            return openssl.waitForFinished(15000) && openssl.exitCode() == 0;
        };
        const QStringList ec{ "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes", "-days", "1" };
        QVERIFY2(run(QStringList{ "req", "-x509", "-subj", "/CN=ca-test", "-keyout", "ca.key", "-out", "ca.pem" } + ec)
                 && run(QStringList{ "req", "-x509", "-subj", "/CN=pc-a", "-keyout", "a.key", "-out", "a.pem" } + ec)
                 && run(QStringList{ "req", "-x509", "-CA", "ca.pem", "-CAkey", "ca.key", "-subj", "/CN=127.0.0.1",
                                     "-addext", "subjectAltName=IP:127.0.0.1", "-addext", "basicConstraints=CA:FALSE",
                                     "-keyout", "b.key", "-out", "b.pem" } + ec),
                 "openssl indisponible");
        auto cert = [&](const char* name) {
            QFile f(dir.filePath(QLatin1String(name)));
            f.open(QIODevice::ReadOnly);
            return QSslCertificate(&f);
        };
        QFile keyFile(dir.filePath(QStringLiteral("b.key")));
        QVERIFY(keyFile.open(QIODevice::ReadOnly));
        const QSslCertificate certA = cert("a.pem"), certB = cert("b.pem");
        const auto fp = [](const QSslCertificate& c) { return QString::fromLatin1(c.digest(QCryptographicHash::Sha256).toHex()); };

        const QSslConfiguration original = QSslConfiguration::defaultConfiguration();
        QSslConfiguration trusted = original;
        trusted.addCaCertificate(cert("ca.pem"));
        QSslConfiguration::setDefaultConfiguration(trusted);

        QSslServer server;
        QSslConfiguration serverSsl = QSslConfiguration::defaultConfiguration();
        serverSsl.setLocalCertificate(certB);
        serverSsl.setPrivateKey(QSslKey(&keyFile, QSsl::Ec));
        serverSsl.setPeerVerifyMode(QSslSocket::VerifyNone);
        server.setSslConfiguration(serverSsl);
        QByteArray received;
        connect(&server, &QSslServer::pendingConnectionAvailable, this, [&] {
            while (QTcpSocket* s = server.nextPendingConnection())
                connect(s, &QIODevice::readyRead, this, [&received, s] { received += s->readAll(); });
        });
        QVERIFY2(server.listen(QHostAddress::LocalHost), "boucle locale indisponible (ip link set lo up)");

        auto client = std::make_unique<CompanionClient>();
        client->m_hostAddress = QHostAddress(QHostAddress::LocalHost);
        client->m_port = server.serverPort();
        client->m_token = QStringLiteral("jeton-secret");
        client->m_pinnedFingerprint = client->m_certFingerprint = fp(certA);
        QSignalSpy refused(client.get(), &CompanionClient::errorOccurred);
        client->refreshLibrary();                           // REST : PKI OK, pin KO
        QTRY_VERIFY_WITH_TIMEOUT(!client->m_libraryInFlight || !received.isEmpty(), 10000);
        QVERIFY2(!received.contains("jeton-secret"), "Bearer envoyé à un certificat non épinglé (REST)");
        QVERIFY(refused.size() >= 1);
        client->m_peerCertificate = certA;                  // WSS : magasin restreint au certificat de A
        client->connectEvents();
        QTest::qWait(1500);
        QVERIFY2(!received.contains("jeton-secret"), "Bearer envoyé à un certificat non épinglé (WSS)");
        QVERIFY(!client->eventsConnected());
        QVERIFY(received.isEmpty());

        // Témoin : épinglé sur B, la même fixture voit bien passer le Bearer (REST puis WSS).
        client = std::make_unique<CompanionClient>();
        client->m_hostAddress = QHostAddress(QHostAddress::LocalHost);
        client->m_port = server.serverPort();
        client->m_token = QStringLiteral("jeton-secret");
        client->m_pinnedFingerprint = client->m_certFingerprint = fp(certB);
        client->refreshLibrary();
        QTRY_VERIFY_WITH_TIMEOUT(received.contains("GET /v1/library"), 10000);
        QVERIFY(received.contains("Bearer jeton-secret"));
        QVERIFY(!client->m_peerCertificate.isNull());
        received.clear();
        client->connectEvents();
        QTRY_VERIFY_WITH_TIMEOUT(received.contains("GET /v1/events"), 10000);
        QVERIFY(received.contains("Bearer jeton-secret"));
        QVERIFY(!received.contains("token="));             // SEC-A-10 : plus de jeton dans l'URL

        // Cas réel : certificat auto-signé du PC (sans adresse IP), épinglé → REST et WSS passent.
        QSslServer serverA;
        QFile keyA(dir.filePath(QStringLiteral("a.key")));
        QVERIFY(keyA.open(QIODevice::ReadOnly));
        serverSsl.setLocalCertificate(certA);
        serverSsl.setPrivateKey(QSslKey(&keyA, QSsl::Ec));
        serverA.setSslConfiguration(serverSsl);
        received.clear();
        connect(&serverA, &QSslServer::pendingConnectionAvailable, this, [&] {
            while (QTcpSocket* s = serverA.nextPendingConnection())
                connect(s, &QIODevice::readyRead, this, [&received, s] { received += s->readAll(); });
        });
        QVERIFY(serverA.listen(QHostAddress::LocalHost));
        client = std::make_unique<CompanionClient>();
        client->m_hostAddress = QHostAddress(QHostAddress::LocalHost);
        client->m_port = serverA.serverPort();
        client->m_token = QStringLiteral("jeton-secret");
        client->m_pinnedFingerprint = client->m_certFingerprint = fp(certA);
        client->refreshLibrary();
        QTRY_VERIFY_WITH_TIMEOUT(received.contains("GET /v1/library"), 10000);
        QTRY_COMPARE_WITH_TIMEOUT(client->m_peerCertificate, certA, 5000);
        received.clear();
        client->connectEvents();
        QTRY_VERIFY_WITH_TIMEOUT(received.contains("GET /v1/events"), 10000);
        QVERIFY(received.contains("Bearer jeton-secret"));
        QSslConfiguration::setDefaultConfiguration(original);
    }
    void pinFigeAvantEtApresAppairage() {
        CompanionClient client;
        bool ok = false;
        client.pinTofu(QStringLiteral("aaaa"), &ok); QVERIFY(ok);
        client.pinTofu(QStringLiteral("bbbb"), &ok); QVERIFY(!ok);
        client.m_pinnedFingerprint = QStringLiteral("aaaa");
        client.pinTofu(QStringLiteral("bbbb"), &ok); QVERIFY(!ok);
        client.pinTofu(QStringLiteral("AAAA"), &ok); QVERIFY(ok);
    }
    void mdnsNeChangePasUneCibleAppairee() {
        CompanionClient client;
        client.m_token = QStringLiteral("test");
        client.m_hostAddress = QHostAddress(QStringLiteral("192.0.2.1"));
        client.m_port = 47920;
        client.m_eventsConnected = true;                    // appairé et joint
        QMdnsEngine::Service rogue;
        rogue.setHostname("rogue.local.");
        rogue.setPort(9999);
        client.onServiceAdded(rogue);
        client.connectToHost(QStringLiteral("192.0.2.2"), 9999);
        client.onAddressResolved(QHostAddress(QStringLiteral("192.0.2.3")));
        QCOMPARE(client.hostAddress(), QStringLiteral("192.0.2.1"));
        QCOMPARE(client.m_port, quint16(47920));
        // Appairé mais flux d'événements coupé : mDNS suit le PC (DHCP), le pin protège le jeton.
        client.m_eventsConnected = false;
        client.onAddressResolved(QHostAddress(QStringLiteral("192.0.2.3")));
        QCOMPARE(client.hostAddress(), QStringLiteral("192.0.2.3"));
    }
    void appairageEnCoursFigeLaCible() {
        CompanionClient client;
        client.m_hostAddress = QHostAddress(QStringLiteral("192.0.2.1"));
        client.m_certFingerprint = QStringLiteral("aaaa");      // certificat provisoire vu
        client.connectToHost(QStringLiteral("192.0.2.2"), 9999);
        client.onAddressResolved(QHostAddress(QStringLiteral("192.0.2.3")));
        QCOMPARE(client.hostAddress(), QStringLiteral("192.0.2.1"));
    }
    void idsInvalidesEtNomsAmbigus() {
        CompanionClient client;
        client.m_token = QStringLiteral("test");
        QSignalSpy download(&client, &CompanionClient::downloadFailed);
        QSignalSpy uninstall(&client, &CompanionClient::uninstallFailed);
        client.download(QStringLiteral("../quit"));
        client.uninstall(QStringLiteral("../quit"));
        client.download(QStringLiteral("5a2c1b2c-3d4e-5f6a-7b8c-9d0e1f2a3b4c?x=1"));
        QCOMPARE(download.size(), 2);
        QCOMPARE(uninstall.size(), 1);
        // GUID Playnite (« D ») et Guid.ToString("N") du HostCompanion : acceptés (pas de refus immédiat).
        client.uninstall(QStringLiteral("5a2c1b2c-3d4e-5f6a-7b8c-9d0e1f2a3b4c"));
        client.uninstall(QStringLiteral("f3c9a1b2c3d4e5f6a7b8c9d0e1f2a3b4"));
        QCOMPARE(uninstall.size(), 1);
        client.m_libraryGames = QJsonArray{QJsonObject{{"name", "Jeu"}, {"id", "a"}},
                                          QJsonObject{{"name", "JEU"}, {"id", "b"}}};
        QVERIFY(client.gameIdForName(QStringLiteral("jeu")).isEmpty());
    }

    // Langue des fiches : fr ou en (toute autre vaut fr) ; en changer oublie l'etag, qui ne
    // vaut que pour une langue (sinon le PC répondrait 304 avec les fiches de l'autre).
    void langueDesFiches() {
        CompanionClient client;
        QSignalSpy changed(&client, &CompanionClient::languageChanged);
        QCOMPARE(client.language(), QStringLiteral("fr"));
        client.m_libraryEtag = QStringLiteral("\"fr-etag\"");
        client.setLanguage(QStringLiteral("en"));
        QCOMPARE(client.language(), QStringLiteral("en"));
        QVERIFY(client.m_libraryEtag.isEmpty());
        client.setLanguage(QStringLiteral("en"));
        client.setLanguage(QStringLiteral("de"));
        QCOMPARE(client.language(), QStringLiteral("fr"));
        QCOMPARE(changed.size(), 2);
    }

    // Choix de l'image : rien ne part vers le PC pour un id douteux, un type inconnu, un index
    // hors de la liste ou une console non appairée ; chaque refus est signalé tout de suite.
    void choixDImageRefusesSansReseau() {
        CompanionClient client;
        const QString id = QStringLiteral("5a2c1b2c-3d4e-5f6a-7b8c-9d0e1f2a3b4c");
        client.m_libraryGames = QJsonArray{QJsonObject{{"id", id}, {"name", "Jeu"},
                                                       {"coverChoices", QJsonArray{"C:/a.jpg", "https://b"}}}};
        QSignalSpy ready(&client, &CompanionClient::artChoiceReady);
        QSignalSpy chosen(&client, &CompanionClient::artChosen);
        client.fetchArtChoice(id, QStringLiteral("cover"), 1);          // pas de jeton
        client.m_token = QStringLiteral("test");
        client.fetchArtChoice(QStringLiteral("../quit"), QStringLiteral("cover"), 0);
        client.fetchArtChoice(id, QStringLiteral("logo"), 0);
        client.fetchArtChoice(id, QStringLiteral("cover"), 2);           // hors de coverChoices
        client.fetchArtChoice(id, QStringLiteral("bg"), 0);              // aucun fond proposé
        QCOMPARE(ready.size(), 5);
        for (const auto& args : ready) QVERIFY(args.at(3).toString().isEmpty());
        client.chooseArt(QStringLiteral("../quit"), 1, -1);
        client.m_token.clear();
        client.chooseArt(id, 1, -1);
        QCOMPARE(chosen.size(), 2);
        for (const auto& args : chosen) QVERIFY(!args.at(1).toBool());
    }
    void oubliCoupeEtEfface() {
        CompanionClient client;
        client.m_token = QStringLiteral("test");
        client.m_certFingerprint = QStringLiteral("aaaa");
        client.m_pinnedFingerprint = QStringLiteral("aaaa");
        client.m_hostAddress = QHostAddress(QStringLiteral("192.0.2.1"));
        client.m_streamActive = true;
        client.forgetHost();
        QVERIFY(!client.m_streamActive);
        QVERIFY(!client.paired());
        QVERIFY(client.hostAddress().isEmpty());
        QVERIFY(client.certFingerprint().isEmpty());
    }
    // LOG-03 / SEC-B-13 : B avant la réponse 200 de POST /v1/launch. L'annulation part dès que
    // le sessionId arrive, et les événements d'une autre session que le lancement en cours
    // sont ignorés.
    void annulationAvantLaReponseDuLancement() {
        QTemporaryDir dir;
        QProcess openssl;
        openssl.setWorkingDirectory(dir.path());
        openssl.start(QStringLiteral("openssl"), { "req", "-x509", "-subj", "/CN=pc", "-newkey", "ec", "-pkeyopt",
                      "ec_paramgen_curve:prime256v1", "-nodes", "-days", "1", "-keyout", "k.pem", "-out", "c.pem" });
        QVERIFY2(openssl.waitForFinished(15000) && openssl.exitCode() == 0, "openssl indisponible");
        QFile certFile(dir.filePath(QStringLiteral("c.pem"))), keyFile(dir.filePath(QStringLiteral("k.pem")));
        QVERIFY(certFile.open(QIODevice::ReadOnly) && keyFile.open(QIODevice::ReadOnly));
        const QSslCertificate cert(&certFile);
        QSslServer server;
        QSslConfiguration ssl = QSslConfiguration::defaultConfiguration();
        ssl.setLocalCertificate(cert);
        ssl.setPrivateKey(QSslKey(&keyFile, QSsl::Ec));
        ssl.setPeerVerifyMode(QSslSocket::VerifyNone);
        server.setSslConfiguration(ssl);
        QByteArray received;
        QTcpSocket* launchSocket = nullptr;            // POST /v1/launch, réponse retenue
        connect(&server, &QSslServer::pendingConnectionAvailable, this, [&] {
            while (QTcpSocket* s = server.nextPendingConnection())
                connect(s, &QIODevice::readyRead, this, [&, s] {
                    const QByteArray chunk = s->readAll();
                    received += chunk;
                    if (chunk.contains("POST /v1/launch ")) launchSocket = s;
                    else if (chunk.contains("/cancel"))
                        s->write("HTTP/1.1 204 No Content\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                });
        });
        QVERIFY2(server.listen(QHostAddress::LocalHost), "boucle locale indisponible (ip link set lo up)");

        CompanionClient client;
        client.m_hostAddress = QHostAddress(QHostAddress::LocalHost);
        client.m_port = server.serverPort();
        client.m_token = QStringLiteral("jeton");
        client.m_pinnedFingerprint = client.m_certFingerprint
            = QString::fromLatin1(cert.digest(QCryptographicHash::Sha256).toHex());
        QSignalSpy started(&client, &CompanionClient::launchStarted);
        QSignalSpy ready(&client, &CompanionClient::launchReady);
        QSignalSpy failed(&client, &CompanionClient::launchFailed);
        const QString first = QStringLiteral("aaaaaaaabbbbccccddddeeeeeeeeeeee");
        client.launch(QStringLiteral("5a2c1b2c-3d4e-5f6a-7b8c-9d0e1f2a3b4c"));
        QTRY_VERIFY_WITH_TIMEOUT(launchSocket, 10000);
        client.cancelLaunch();                          // B : pas encore de sessionId
        // Événement de la session arrivé avant la réponse : annulée, elle n'agit plus.
        client.onWsTextMessage(QStringLiteral("{\"type\":\"LAUNCH_STATE\",\"payload\":{\"sessionId\":\"%1\",\"state\":\"CHECKING\"}}").arg(first));
        const QByteArray body = "{\"sessionId\":\"" + first.toLatin1() + "\"}";
        launchSocket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                            + QByteArray::number(body.size()) + "\r\n\r\n" + body);
        QTRY_VERIFY2_WITH_TIMEOUT(received.contains("POST /v1/launch/" + first.toLatin1() + "/cancel"), "annulation jamais envoyée", 10000);
        QCOMPARE(started.size(), 0);
        client.onWsTextMessage(QStringLiteral("{\"type\":\"READY\",\"payload\":{\"sessionId\":\"%1\",\"apolloAppId\":\"Jeu\"}}").arg(first));
        client.onWsTextMessage(QStringLiteral("{\"type\":\"LAUNCH_ERROR\",\"payload\":{\"sessionId\":\"%1\",\"code\":\"ABORTED\"}}").arg(first));
        QCOMPARE(ready.size(), 0);
        QCOMPARE(failed.size(), 0);

        // Lancement suivant : le WebSocket est plus rapide que le POST. Ni un
        // READY ancien, ni le bon READY ne doivent lancer avant le 200.
        const QString second = QStringLiteral("11111111222233334444555555555555");
        const QString readyMessage = QStringLiteral("{\"type\":\"READY\",\"payload\":{\"sessionId\":\"%1\",\"apolloAppId\":\"Jeu\"}}");
        launchSocket = nullptr;
        client.launch(QStringLiteral("5a2c1b2c-3d4e-5f6a-7b8c-9d0e1f2a3b4c"));
        QTRY_VERIFY_WITH_TIMEOUT(launchSocket, 10000);
        client.onWsTextMessage(readyMessage.arg(QStringLiteral("bbbbbbbb222233334444555555555555")));
        client.onWsTextMessage(readyMessage.arg(second));
        QCOMPARE(ready.size(), 0);
        QVERIFY(!client.m_micSession);
        const QByteArray secondBody = "{\"sessionId\":\"" + second.toLatin1() + "\"}";
        launchSocket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                            + QByteArray::number(secondBody.size()) + "\r\n\r\n" + secondBody);
        QTRY_COMPARE_WITH_TIMEOUT(ready.size(), 1, 10000);
        QCOMPARE(started.size(), 1);
        QCOMPARE(ready.first().first().toString(), second);
        client.onWsTextMessage(readyMessage.arg(first));
        QCOMPARE(ready.size(), 1);
    }
    // READY perdu (WebSocket coupé à ce moment-là, le Companion déployé ne rejoue que le dernier
    // LAUNCH_STATE) : l'état READY de notre session ouvre le flux, une seule fois, même si le
    // message READY arrive ensuite. Les deux à la suite : un seul départ, avec apolloAppId.
    void readyParLEtatDeLaSession() {
        FakeHost host;
        QVERIFY2(host.start(), "openssl ou boucle locale indisponible (ip link set lo up)");
        const QString sid = QStringLiteral("aaaaaaaabbbbccccddddeeeeeeeeeeee");
        host.answer = [&](const QByteArray& r) {
            return r.contains("POST /v1/launch ") ? http(200, "{\"sessionId\":\"" + sid.toLatin1() + "\"}") : QByteArray();
        };
        CompanionClient client;
        host.pair(client);
        QSignalSpy started(&client, &CompanionClient::launchStarted);
        QSignalSpy ready(&client, &CompanionClient::launchReady);
        const QString state = QStringLiteral("{\"type\":\"LAUNCH_STATE\",\"payload\":{\"sessionId\":\"%1\",\"state\":\"%2\"}}");
        const QString readyMessage = QStringLiteral("{\"type\":\"READY\",\"payload\":{\"sessionId\":\"%1\",\"apolloAppId\":\"Jeu\"}}");
        client.launch(QStringLiteral("5a2c1b2c-3d4e-5f6a-7b8c-9d0e1f2a3b4c"));
        QTRY_COMPARE_WITH_TIMEOUT(started.size(), 1, 10000);
        client.onWsTextMessage(state.arg(QStringLiteral("11111111222233334444555555555555"), QStringLiteral("READY")));
        client.onWsTextMessage(state.arg(sid, QStringLiteral("STREAMING")));   // reconnexion : READY manqué
        QTRY_COMPARE_WITH_TIMEOUT(ready.size(), 1, 3000);
        QCOMPARE(ready.first().at(0).toString(), sid);
        QVERIFY(ready.first().at(1).toString().isEmpty());
        client.onWsTextMessage(readyMessage.arg(sid));          // READY rejoué ensuite : pas de second flux
        client.onWsTextMessage(state.arg(sid, QStringLiteral("STREAMING")));
        QTest::qWait(1300);
        QCOMPARE(ready.size(), 1);

        // Reprise du même jeu (même sessionId) : l'état puis READY, un seul départ, avec l'app.
        client.launch(QStringLiteral("5a2c1b2c-3d4e-5f6a-7b8c-9d0e1f2a3b4c"));
        QTRY_COMPARE_WITH_TIMEOUT(started.size(), 2, 10000);
        client.onWsTextMessage(state.arg(sid, QStringLiteral("READY")));
        client.onWsTextMessage(readyMessage.arg(sid));
        QCOMPARE(ready.size(), 2);
        QCOMPARE(ready.last().at(1).toString(), QStringLiteral("Jeu"));
        QTest::qWait(1300);
        QCOMPARE(ready.size(), 2);
    }
    // Réponse à la question de mise à jour refusée par le PC (session oubliée) ou perdue : le
    // lancement finit avec un message ; 204, ou 409 BAD_STATE (déjà répondu), n'y changent rien.
    void reponseALaMiseAJourRefusee() {
        FakeHost host;
        QVERIFY2(host.start(), "openssl ou boucle locale indisponible (ip link set lo up)");
        QByteArray update = http(204);
        host.answer = [&](const QByteArray& r) {
            return r.contains("/update ") ? update : r.contains("/cancel ") ? http(204) : QByteArray();
        };
        CompanionClient client;
        host.pair(client);
        const QString sid = QStringLiteral("aaaaaaaabbbbccccddddeeeeeeeeeeee");
        QSignalSpy failed(&client, &CompanionClient::launchFailed);
        client.m_launchSessionId = sid;
        client.respondUpdate(true);
        update = http(409, R"({"error":{"code":"BAD_STATE"}})");
        client.respondUpdate(true);
        QTRY_COMPARE_WITH_TIMEOUT(host.received.count("/update "), 2, 10000);
        QTest::qWait(300);
        QCOMPARE(failed.size(), 0);
        update = http(404, R"({"error":{"code":"SESSION_NOT_FOUND"}})");
        client.respondUpdate(true);
        QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 10000);
        QCOMPARE(failed.first().at(0).toString(), sid);
        QCOMPARE(failed.first().at(1).toString(), QStringLiteral("SESSION_NOT_FOUND"));
        QVERIFY(client.m_launchSessionId.isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(host.received.contains("POST /v1/launch/" + sid.toLatin1() + "/cancel"), 10000);
    }
    // 409 SESSION_ACTIVE : le sessionId de la session qui tient le PC est remis (à la racine pour le
    // Companion déployé, dans `error` pour le suivant) ; cancelAndLaunch l'annule puis relance une
    // fois la réponse reçue, jamais après B.
    void sessionFantomeAnnuleePuisRelancee() {
        FakeHost host;
        QVERIFY2(host.start(), "openssl ou boucle locale indisponible (ip link set lo up)");
        const QByteArray sid = "aaaaaaaabbbbccccddddeeeeeeeeeeee";
        QByteArray conflict = http(409, "{\"error\":{\"code\":\"SESSION_ACTIVE\",\"gameName\":\"Hades\"},\"sessionId\":\"" + sid + "\"}");
        host.answer = [&](const QByteArray& r) {
            if (r.contains("POST /v1/launch ")) return conflict;
            return QByteArray();                                  // /cancel : retenu
        };
        CompanionClient client;
        host.pair(client);
        QSignalSpy failed(&client, &CompanionClient::launchFailed);
        const QString game = QStringLiteral("5a2c1b2c-3d4e-5f6a-7b8c-9d0e1f2a3b4c");
        client.launch(game);
        QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 10000);
        QCOMPARE(failed.last().at(0).toString(), QString::fromLatin1(sid));
        QCOMPARE(failed.last().at(1).toString(), QStringLiteral("SESSION_ACTIVE"));
        QCOMPARE(failed.last().at(2).toString(), QStringLiteral("Hades"));
        conflict = http(409, "{\"error\":{\"code\":\"SESSION_ACTIVE\",\"sessionId\":\"" + sid + "\"}}");
        client.launch(game);
        QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 2, 10000);
        QCOMPARE(failed.last().at(0).toString(), QString::fromLatin1(sid));

        // Annulation puis relance, après la réponse à /cancel seulement.
        host.received.clear();
        client.cancelAndLaunch(QString::fromLatin1(sid), game);
        QTRY_VERIFY_WITH_TIMEOUT(host.received.contains("POST /v1/launch/" + sid + "/cancel"), 10000);
        QTest::qWait(200);
        QVERIFY(!host.received.contains("POST /v1/launch "));
        host.answer = [&](const QByteArray& r) { return r.contains("/cancel ") ? http(204) : conflict; };
        host.received.clear();
        client.cancelAndLaunch(QString::fromLatin1(sid), game);
        QTRY_VERIFY_WITH_TIMEOUT(host.received.contains("POST /v1/launch "), 10000);
        QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 3, 10000);
        // B pendant l'annulation (avant sa réponse 204) : pas de relance.
        host.received.clear();
        client.cancelAndLaunch(QString::fromLatin1(sid), game);
        client.cancelLaunch();
        QTRY_VERIFY_WITH_TIMEOUT(host.received.contains("/cancel"), 10000);
        QTest::qWait(500);
        QVERIFY(!host.received.contains("POST /v1/launch "));
    }
    // « Désappairer » sur le PC : le premier 401 fait oublier le jeton (disque compris), une fois ;
    // le PC et son certificat restent connus pour l'appairer de nouveau, rien ne repart en boucle.
    void jetonRevoqueOublieUneFois() {
        FakeHost host;
        QVERIFY2(host.start(), "openssl ou boucle locale indisponible (ip link set lo up)");
        host.answer = [&](const QByteArray& r) {
            return r.contains("GET /v1/") ? http(401, R"({"error":{"code":"UNAUTHORIZED"}})") : QByteArray();
        };
        CompanionClient client;
        host.pair(client);
        client.persist();
        QSignalSpy revoked(&client, &CompanionClient::pairingRevoked);
        client.refreshLibrary();
        client.refreshStorage();
        QTRY_COMPARE_WITH_TIMEOUT(revoked.size(), 1, 10000);
        QTRY_COMPARE_WITH_TIMEOUT(host.received.count("Bearer jeton"), 2, 10000);
        QTest::qWait(300);
        QCOMPARE(revoked.size(), 1);                     // deux refus, un seul signal
        QVERIFY(!client.paired());
        QCOMPARE(client.state(), CompanionClient::Found);
        QVERIFY(!client.certFingerprint().isEmpty());
        QVERIFY(!client.m_wantEvents);
        QVERIFY(QSettings().value(QStringLiteral("ConsoleUi/companion/token")).toString().isEmpty());
        host.received.clear();
        client.refreshLibrary();
        client.connectEvents();
        QTest::qWait(300);
        QVERIFY(host.received.isEmpty());                // plus aucune requête authentifiée
    }
    static QByteArray identity() {
        return IdentityManager::get()->getSslConfig().localCertificate().digest(QCryptographicHash::Sha256).toHex();
    }
    // « Oublier ce PC » : le PC le sait (DELETE /v1/pair, jeton et empreinte du certificat Moonlight), sans
    // que la console attende ; un autre certificat que celui épinglé ne reçoit jamais le jeton.
    void oubliDitAuPc() {
        FakeHost host;
        QVERIFY2(host.start(), "openssl ou boucle locale indisponible (ip link set lo up)");
        host.answer = [](const QByteArray& r) { return r.contains("DELETE /v1/pair ") ? http(204, "") : QByteArray(); };
        CompanionClient client;
        host.pair(client);
        client.refreshLibrary();                            // requête ordinaire : la même empreinte
        QTRY_VERIFY_WITH_TIMEOUT(host.received.contains("GET /v1/library"), 10000);
        QVERIFY(host.received.toLower().contains("x-console-cert: " + identity() + "\r\n"));
        host.received.clear();
        client.forgetHost();
        QVERIFY(!client.paired());                          // oublié ici tout de suite
        QTRY_VERIFY_WITH_TIMEOUT(host.received.contains("\r\n\r\n"), 10000);
        QVERIFY(host.received.startsWith("DELETE /v1/pair "));
        QVERIFY(host.received.contains("Bearer jeton\r\n"));
        QVERIFY(host.received.toLower().contains("x-console-cert: " + identity() + "\r\n"));
        QTRY_COMPARE_WITH_TIMEOUT(client.findChildren<QNetworkAccessManager*>().size(), 1, 5000);
        QVERIFY(client.m_pinnedFingerprint.isEmpty() && client.m_certFingerprint.isEmpty());

        host.received.clear();
        host.pair(client);
        client.m_pinnedFingerprint = QString(64, QLatin1Char('a'));
        client.forgetHost();
        QTRY_COMPARE_WITH_TIMEOUT(client.findChildren<QNetworkAccessManager*>().size(), 1, 10000);
        QVERIFY2(host.received.isEmpty(), "jeton envoyé à un certificat inattendu");
    }
    // Remise à zéro : l'ancienne identité quitte le disque aussitôt, la neuve la remplace et y est gardée.
    void remiseAZeroChangeDIdentite() {
        const QByteArray before = identity(), key = IdentityManager::get()->getPrivateKey();
        const QString id = IdentityManager::get()->getUniqueId();
        QCOMPARE(QSettings().value(QStringLiteral("key")).toByteArray(), key);
        CompanionClient client;
        client.renewIdentity();
        QVERIFY(QSettings().value(QStringLiteral("key")).toByteArray() != key);
        QTRY_VERIFY_WITH_TIMEOUT(identity() != before, 20000);
        auto* now = IdentityManager::get();
        QVERIFY(now->getPrivateKey() != key && now->getUniqueId() != id && !now->getUniqueId().isEmpty());
        QCOMPARE(QSettings().value(QStringLiteral("certificate")).toByteArray(), now->getCertificate());
        QCOMPARE(QSettings().value(QStringLiteral("key")).toByteArray(), now->getPrivateKey());
        QCOMPARE(QSettings().value(QStringLiteral("uniqueid")).toString(), now->getUniqueId());
    }
    // Les magasins à reconnecter viennent avec la bibliothèque, restent dans son cache, et un Companion
    // qui ne les connaît pas n'en annonce aucun.
    void magasinsAReconnecter() {
        FakeHost host;
        QVERIFY2(host.start(), "openssl ou boucle locale indisponible (ip link set lo up)");
        QByteArray body = R"({"etag":"a","games":[],"reconnect":["Steam"]})";
        host.answer = [&](const QByteArray& r) { return r.contains("GET /v1/library") ? http(200, body) : QByteArray(); };
        CompanionClient client;
        host.pair(client);
        QSignalSpy changed(&client, &CompanionClient::libraryChanged);
        client.refreshLibrary();
        QTRY_COMPARE_WITH_TIMEOUT(changed.size(), 1, 10000);
        QCOMPARE(client.reconnect(), QStringList{ QStringLiteral("Steam") });
        client.persist();
        QCOMPARE(CompanionClient().reconnect(), QStringList{ QStringLiteral("Steam") });
        body = R"({"etag":"b","games":[]})";
        client.refreshLibrary();
        QTRY_COMPARE_WITH_TIMEOUT(changed.size(), 2, 10000);
        QVERIFY(client.reconnect().isEmpty());
        client.forgetHost();
    }
    // La mise à jour du PC : lue à la connexion, suivie en WS, refusée avec son code ; un ancien Companion (404) n'en
    // propose aucune.
    void miseAJourDuPc() {
        FakeHost host;
        QVERIFY2(host.start(), "openssl ou boucle locale indisponible (ip link set lo up)");
        int status = 200;
        host.answer = [&](const QByteArray& r) {
            if (r.contains("POST /v1/update")) return http(409, R"({"error":{"code":"SESSION_ACTIVE"}})");
            return r.contains("GET /v1/update") ? http(status, R"({"current":"0.2.0","available":"0.3.0","state":"available"})")
                                                : QByteArray();
        };
        CompanionClient client;
        host.pair(client);
        QSignalSpy changed(&client, &CompanionClient::hostUpdateChanged);
        client.onWsConnected();
        QTRY_COMPARE_WITH_TIMEOUT(changed.size(), 1, 10000);
        QCOMPARE(client.hostUpdate().value(QStringLiteral("available")).toString(), QStringLiteral("0.3.0"));
        client.onWsTextMessage(QStringLiteral(R"({"v":1,"type":"UPDATE_STATE","payload":{"state":"installing"}})"));
        QCOMPARE(client.hostUpdate().value(QStringLiteral("state")).toString(), QStringLiteral("installing"));
        QSignalSpy refused(&client, &CompanionClient::hostUpdateRefused);
        client.installHostUpdate();
        QTRY_COMPARE_WITH_TIMEOUT(refused.size(), 1, 10000);
        QCOMPARE(refused[0][0].toString(), QStringLiteral("SESSION_ACTIVE"));
        status = 404;
        client.fetchHostUpdate();
        QTRY_VERIFY_WITH_TIMEOUT(client.hostUpdate().isEmpty(), 10000);
        client.forgetHost();
    }
    // Une version du protocole en commun, ou l'une des deux est trop ancienne : le Companion n'est alors plus utilisé, sauf
    // pour proposer sa mise à jour, et un appairage dit pourquoi il est refusé.
    void versionsIncompatibles_data() {
        QTest::addColumn<QByteArray>("versions");
        QTest::addColumn<QString>("tooOld");
        QTest::newRow("la même") << QByteArray(R"("v":1,"vMin":1)") << QString();
        QTest::newRow("PC d'avant vMin") << QByteArray(R"("v":1)") << QString();
        QTest::newRow("PC plus récent, compatible") << QByteArray(R"("v":3,"vMin":1)") << QString();
        QTest::newRow("console trop ancienne") << QByteArray(R"("v":3,"vMin":2)") << QStringLiteral("console");
        QTest::newRow("PC plus récent, sans vMin") << QByteArray(R"("v":2)") << QStringLiteral("console");
        QTest::newRow("PC trop ancien") << QByteArray(R"("v":0,"vMin":0)") << QStringLiteral("host");
    }
    void versionsIncompatibles() {
        QFETCH(QByteArray, versions);
        QFETCH(QString, tooOld);
        FakeHost host;
        QVERIFY2(host.start(), "openssl ou boucle locale indisponible (ip link set lo up)");
        host.answer = [&](const QByteArray& r) {
            return r.contains("/v1/info ") ? http(200, "{" + versions + R"(,"hostName":"PC","companionVersion":"9.8.7+abc"})")
                 : r.contains("/v1/update ") ? http(200, R"({"state":"available","available":"9.9.9"})") : http(404);
        };
        CompanionClient client;
        host.pair(client);
        client.fetchInfo();
        QTRY_COMPARE_WITH_TIMEOUT(client.hostVersion(), QStringLiteral("9.8.7+abc"), 10000);
        QCOMPARE(client.tooOld(), tooOld);
        QTRY_VERIFY_WITH_TIMEOUT(host.received.contains(tooOld.isEmpty() ? "/v1/library" : "/v1/update"), 10000);
        QCOMPARE(host.received.contains("/v1/library"), tooOld.isEmpty());
        QCOMPARE(client.m_wantEvents, tooOld.isEmpty());
        QVERIFY(client.paired());                           // l'association reste, pour après la mise à jour
        if (tooOld.isEmpty()) { client.forgetHost(); return; }
        QTRY_COMPARE_WITH_TIMEOUT(client.hostUpdate().value(QStringLiteral("available")).toString(), QStringLiteral("9.9.9"), 10000);
        QSignalSpy refused(&client, &CompanionClient::pairingFailed);
        versions = R"("v":1,"vMin":1)";                     // mis à jour : tout revient
        client.startPairing(QStringLiteral("Console"));
        QCOMPARE(refused.value(0).value(0).toString(), tooOld.toUpper() + QStringLiteral("_TOO_OLD"));
        QTRY_VERIFY_WITH_TIMEOUT(client.tooOld().isEmpty() && client.m_wantEvents, 10000);
        client.forgetHost();
        QVERIFY(client.hostVersion().isEmpty());
    }
    // Rapport de dépannage : celui du PC à la suite de celui de la console, ou la raison de son absence.
    void rapport() {
        FakeHost host;
        QVERIFY2(host.start(), "openssl ou boucle locale indisponible (ip link set lo up)");
        int status = 200;
        host.answer = [&](const QByteArray& r) { return r.contains("GET /v1/report ") ? http(status, "JOURNAUX DU PC é") : QByteArray(); };
        CompanionClient client;
        QSignalSpy ready(&client, &CompanionClient::reportReady);
        const auto written = [&]() {
            if (ready.isEmpty() && !ready.wait(20000)) return QString();
            QFile file(ready.takeFirst().at(0).toString());
            return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
        };
        client.fetchReport();                               // jamais associée
        QVERIFY(written().contains(QStringLiteral("Aucun HostCompanion associé")));
        host.pair(client);
        client.fetchReport();
        const QString both = written();
        QVERIFY(both.startsWith(QStringLiteral("RAPPORT DE DÉPANNAGE, CONSOLE")) && both.contains(QStringLiteral("JOURNAUX DU PC é")));
        QVERIFY(!both.contains(QStringLiteral("jeton")));
        status = 404;
        client.fetchReport();
        QVERIFY(written().contains(QStringLiteral("trop ancien pour en faire un")));
        host.server.close();
        client.m_port = 1;                                  // PC injoignable
        client.fetchReport();
        QVERIFY(written().contains(QStringLiteral("Rapport du PC absent")));
        client.forgetHost();
    }
    // PC qui démarre : la connexion acceptée par le système mais sans réponse (Companion pas encore là) est
    // abandonnée puis refaite, au lieu de bloquer les suivantes.
    void connexionSansReponse_estRefaite() {
        QTcpServer mute;
        QVERIFY(mute.listen(QHostAddress::LocalHost));
        int attempts = 0;
        connect(&mute, &QTcpServer::newConnection, &mute, [&] { while (mute.nextPendingConnection()) ++attempts; });
        FakeHost host;
        QVERIFY2(host.start(), "openssl ou boucle locale indisponible (ip link set lo up)");
        CompanionClient client;
        host.pair(client);
        client.m_port = mute.serverPort();
        client.m_peerCertificate = host.cert;
        client.m_connectTimeoutMs = 300;
        client.connectEvents();
        QTRY_VERIFY_WITH_TIMEOUT(attempts >= 2, 5000);
    }
    // Liaison refaite par une console déjà liée (code de profil oublié) : code refusé, code expiré, PC
    // muet ou abandon, l'ancien jeton reste, en mémoire et sur le disque ; seul un succès le remplace.
    void liaisonRefaiteGardeLeJetonJusquAuSucces() {
        FakeHost host;
        QVERIFY2(host.start(), "openssl ou boucle locale indisponible (ip link set lo up)");
        QByteArray confirm = http(403, R"({"error":{"code":"PAIR_CODE_INVALID"}})");
        host.answer = [&](const QByteArray& r) {
            return r.contains("/v1/pair/start") ? http(200, R"({"pairingId":"0123456789abcdef0123456789abcdef","expiresInSec":120})")
                 : r.contains("/v1/pair/confirm") ? confirm : QByteArray();
        };
        CompanionClient client;
        host.pair(client);
        client.persist();
        client.m_infoVerified = true;
        const auto saved = [] { return QSettings().value(QStringLiteral("ConsoleUi/companion/token")).toString(); };
        QSignalSpy started(&client, &CompanionClient::pairingStarted);
        QSignalSpy failed(&client, &CompanionClient::pairingFailed);
        QSignalSpy done(&client, &CompanionClient::pairingSucceeded);
        client.startPairing(QStringLiteral("Console"));
        QTRY_COMPARE_WITH_TIMEOUT(started.size(), 1, 10000);
        QVERIFY(client.paired());
        for (const QByteArray& answer : { confirm, http(410, R"({"error":{"code":"PAIR_EXPIRED"}})"), http(500) }) {
            confirm = answer;
            const int before = failed.size();
            client.confirmPairing(QStringLiteral("000000"));
            QTRY_COMPARE_WITH_TIMEOUT(failed.size(), before + 1, 10000);
            QCOMPARE(client.m_token, QStringLiteral("jeton"));
            QCOMPARE(saved(), QStringLiteral("jeton"));
        }
        confirm = http(200, R"({"token":"nouveau","hostName":"PC"})");
        client.confirmPairing(QStringLiteral("123456"));
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 10000);
        QCOMPARE(client.m_token, QStringLiteral("nouveau"));
        QCOMPARE(saved(), QStringLiteral("nouveau"));
    }
    // Cache d'images plein (256 Mo) : les plus anciennes des images que la bibliothèque ne montre
    // plus partent jusqu'à 80 % du plafond ; une image montrée reste ; rien à retirer : refus.
    void cachePleinFaitDeLaPlace() {
        QTemporaryDir dir;
        CompanionClient client;
        client.m_cacheDir = dir.path();
        auto sparse = [&](const QString& name, qint64 size, int ageSec) {
            QFile f(dir.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly) && f.resize(size));      // creux : rien d'écrit sur le disque
            QVERIFY(f.setFileTime(QDateTime::currentDateTime().addSecs(-ageSec), QFileDevice::FileModificationTime));
        };
        const qint64 mb = 1024 * 1024;
        sparse(QStringLiteral("bg-ancien"), 120 * mb, 3000);
        sparse(QStringLiteral("bg-moins-ancien"), 60 * mb, 2000);
        sparse(QStringLiteral("bg-montre"), 70 * mb, 4000);          // la plus ancienne, mais montrée
        sparse(QStringLiteral("library.json"), 1 * mb, 5000);
        client.m_media.insert(QStringLiteral("bg:x"), QUrl::fromLocalFile(dir.filePath(QStringLiteral("bg-montre"))).toString());
        QByteArray png;
        QBuffer buffer(&png);
        QVERIFY(buffer.open(QIODevice::WriteOnly) && QImage(8, 8, QImage::Format_RGB32).save(&buffer, "PNG"));
        sparse(QStringLiteral("bg-recent"), 10 * mb, 10);               // 261 Mo : plein
        QVERIFY(client.storeImage(png, dir.filePath(QStringLiteral("bg-nouveau"))));
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("bg-ancien"))));       // la plus ancienne non montrée
        QVERIFY(QFile::exists(dir.filePath(QStringLiteral("bg-moins-ancien"))));  // 141 Mo < 80 % : assez
        QVERIFY(QFile::exists(dir.filePath(QStringLiteral("bg-montre"))));
        QVERIFY(QFile::exists(dir.filePath(QStringLiteral("library.json"))));
        QVERIFY(QFile::exists(dir.filePath(QStringLiteral("bg-nouveau"))));
        // Plein d'images montrées : refus, rien retiré.
        sparse(QStringLiteral("bg-montre2"), 200 * mb, 100);
        client.m_media.insert(QStringLiteral("bg:y"), QUrl::fromLocalFile(dir.filePath(QStringLiteral("bg-montre2"))).toString());
        client.m_media.insert(QStringLiteral("bg:z"), QUrl::fromLocalFile(dir.filePath(QStringLiteral("bg-moins-ancien"))).toString());
        client.m_media.insert(QStringLiteral("bg:w"), QUrl::fromLocalFile(dir.filePath(QStringLiteral("bg-recent"))).toString());
        client.m_media.insert(QStringLiteral("bg:v"), QUrl::fromLocalFile(dir.filePath(QStringLiteral("bg-nouveau"))).toString());
        QVERIFY(!client.storeImage(png, dir.filePath(QStringLiteral("bg-refuse"))));
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("bg-refuse"))));
        QVERIFY(QFile::exists(dir.filePath(QStringLiteral("library.json"))));
    }
    // UPDATE_PROGRESS : `pct` est un réel de 0 à 1 (protocol.md §3), pas un entier.
    void progressionEnFraction() {
        CompanionClient client;
        client.m_launchSessionId = QStringLiteral("aaaaaaaabbbbccccddddeeeeeeeeeeee");
        QSignalSpy progress(&client, &CompanionClient::updateProgress);
        client.onWsTextMessage(QStringLiteral("{\"type\":\"UPDATE_PROGRESS\",\"payload\":{\"sessionId\":\"%1\",\"pct\":0.42,"
                                              "\"bytesDone\":42,\"bytesTotal\":100}}").arg(client.m_launchSessionId));
        QCOMPARE(progress.size(), 1);
        QCOMPARE(progress.first().at(1).toDouble(), 0.42);
    }
    // /v1/quit : fini au retour au repos du PC (IDLE, d'une session qu'elle n'a pas lancée
    // comprise), une seule fois ; un refus (409 NO_ACTIVE_GAME) finit aussitôt, sans fermeture.
    void quitterAttendLeRepos() {
        QTemporaryDir dir;
        QProcess openssl;
        openssl.setWorkingDirectory(dir.path());
        openssl.start(QStringLiteral("openssl"), { "req", "-x509", "-subj", "/CN=pc", "-newkey", "ec", "-pkeyopt",
                      "ec_paramgen_curve:prime256v1", "-nodes", "-days", "1", "-keyout", "k.pem", "-out", "c.pem" });
        QVERIFY2(openssl.waitForFinished(15000) && openssl.exitCode() == 0, "openssl indisponible");
        QFile certFile(dir.filePath(QStringLiteral("c.pem"))), keyFile(dir.filePath(QStringLiteral("k.pem")));
        QVERIFY(certFile.open(QIODevice::ReadOnly) && keyFile.open(QIODevice::ReadOnly));
        const QSslCertificate cert(&certFile);
        QSslServer server;
        QSslConfiguration ssl = QSslConfiguration::defaultConfiguration();
        ssl.setLocalCertificate(cert);
        ssl.setPrivateKey(QSslKey(&keyFile, QSsl::Ec));
        ssl.setPeerVerifyMode(QSslSocket::VerifyNone);
        server.setSslConfiguration(ssl);
        QByteArray answer = "HTTP/1.1 202 Accepted\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        int quits = 0;
        connect(&server, &QSslServer::pendingConnectionAvailable, this, [&] {
            while (QTcpSocket* s = server.nextPendingConnection())
                connect(s, &QIODevice::readyRead, this, [&, s] {
                    if (s->readAll().contains("POST /v1/quit ")) { quits++; s->write(answer); }
                });
        });
        QVERIFY2(server.listen(QHostAddress::LocalHost), "boucle locale indisponible (ip link set lo up)");

        CompanionClient client;
        client.m_hostAddress = QHostAddress(QHostAddress::LocalHost);
        client.m_port = server.serverPort();
        client.m_token = QStringLiteral("jeton");
        client.m_pinnedFingerprint = client.m_certFingerprint
            = QString::fromLatin1(cert.digest(QCryptographicHash::Sha256).toHex());
        client.m_eventsConnected = true;
        QSignalSpy done(&client, &CompanionClient::gameQuitDone);
        const QString idle = QStringLiteral("{\"type\":\"LAUNCH_STATE\",\"payload\":{\"sessionId\":\"%1\",\"state\":\"IDLE\"}}")
                                 .arg(QStringLiteral("aaaaaaaabbbbccccddddeeeeeeeeeeee"));
        client.quitGame();
        client.quitGame();                                  // déjà en cours : un seul POST
        QTRY_COMPARE_WITH_TIMEOUT(quits, 1, 10000);
        QTest::qWait(200);
        QCOMPARE(done.size(), 0);                           // 202 : on attend le repos
        client.onWsTextMessage(idle);
        client.onWsTextMessage(idle);
        QCOMPARE(done.size(), 1);
        QCOMPARE(done.first().first().toBool(), true);

        answer = "HTTP/1.1 409 Conflict\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        client.quitGame();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 10000);
        QCOMPARE(done.last().first().toBool(), false);
        QCOMPARE(quits, 2);

        client.m_eventsConnected = false;                   // sans WebSocket : pas de POST
        client.quitGame();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 3, 1000);
        QCOMPARE(done.last().first().toBool(), false);
        QCOMPARE(quits, 2);
    }

    // DOWNLOAD_STATE : `error` d'un CANCELLED est transmis à la console ; sans lui (annulation voulue,
    // ou état en cours), la chaîne est vide.
    void erreurDeTelechargementTransmise() {
        CompanionClient client;
        QSignalSpy state(&client, &CompanionClient::downloadStateChanged);
        client.onWsTextMessage(QStringLiteral(R"({"type":"DOWNLOAD_STATE","payload":{"gameId":"g1","state":"CANCELLED","bytesDone":0,"bytesTotal":0,"error":"GOG_NOT_LOGGED_IN"}})"));
        client.onWsTextMessage(QStringLiteral(R"({"type":"DOWNLOAD_STATE","payload":{"gameId":"g1","state":"CANCELLED","bytesDone":0,"bytesTotal":0,"error":null}})"));
        client.onWsTextMessage(QStringLiteral(R"({"type":"DOWNLOAD_STATE","payload":{"gameId":"g1","state":"DOWNLOADING","bytesDone":1,"bytesTotal":4}})"));
        QCOMPARE(state.size(), 3);
        QCOMPARE(state.at(0).at(1).toString(), QStringLiteral("CANCELLED"));
        QCOMPARE(state.at(0).at(4).toString(), QStringLiteral("GOG_NOT_LOGGED_IN"));
        QCOMPARE(state.at(1).at(4).toString(), QString());
        QCOMPARE(state.at(2).at(2).toDouble(), 1.0);
        QCOMPARE(state.at(2).at(4).toString(), QString());
    }

    // Première configuration : comptes de jeux, connexion d'un compte, débit trop court pour valoir.
    void setupLibrariesAndSpeedTest()
    {
        QTemporaryDir dir;
        QProcess openssl;
        openssl.setWorkingDirectory(dir.path());
        openssl.start(QStringLiteral("openssl"), { "req", "-x509", "-subj", "/CN=pc", "-newkey", "ec", "-pkeyopt",
                      "ec_paramgen_curve:prime256v1", "-nodes", "-days", "1", "-keyout", "k.pem", "-out", "c.pem" });
        QVERIFY2(openssl.waitForFinished(15000) && openssl.exitCode() == 0, "openssl indisponible");
        QFile certFile(dir.filePath(QStringLiteral("c.pem"))), keyFile(dir.filePath(QStringLiteral("k.pem")));
        QVERIFY(certFile.open(QIODevice::ReadOnly) && keyFile.open(QIODevice::ReadOnly));
        const QSslCertificate cert(&certFile);
        QSslServer server;
        QSslConfiguration ssl = QSslConfiguration::defaultConfiguration();
        ssl.setLocalCertificate(cert);
        ssl.setPrivateKey(QSslKey(&keyFile, QSsl::Ec));
        ssl.setPeerVerifyMode(QSslSocket::VerifyNone);
        server.setSslConfiguration(ssl);
        const QByteArray list = R"({"libraries":[{"pluginId":"cb91dfc9-b977-43bf-8e70-55f46e410fab","name":"Steam","clientInstalled":true,"canConnect":true,"connected":true},{"pluginId":"00000002-dbd1-46c6-b5d0-b1ba559d10e4","name":"Epic","clientInstalled":false,"canConnect":true,"connected":false}]})";
        int connects = 0;
        connect(&server, &QSslServer::pendingConnectionAvailable, this, [&] {
            while (QTcpSocket* s = server.nextPendingConnection())
                connect(s, &QIODevice::readyRead, this, [&, s] {
                    const QByteArray request = s->readAll();
                    if (request.contains("GET /v1/libraries "))
                        s->write("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(list.size()) + "\r\nConnection: close\r\n\r\n" + list);
                    else if (request.contains("POST /v1/libraries/connect ")) {
                        connects++;
                        s->write("HTTP/1.1 202 Accepted\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                    } else if (request.contains("GET /v1/speedtest"))
                        s->write("HTTP/1.1 200 OK\r\nContent-Length: 1000\r\nConnection: close\r\n\r\n" + QByteArray(1000, 'x'));
                });
        });
        QVERIFY2(server.listen(QHostAddress::LocalHost), "boucle locale indisponible (ip link set lo up)");

        CompanionClient client;
        client.m_hostAddress = QHostAddress(QHostAddress::LocalHost);
        client.m_port = server.serverPort();
        client.m_token = QStringLiteral("jeton");
        client.m_pinnedFingerprint = client.m_certFingerprint
            = QString::fromLatin1(cert.digest(QCryptographicHash::Sha256).toHex());

        QSignalSpy libs(&client, &CompanionClient::libraries);
        client.fetchLibraries();
        QTRY_COMPARE_WITH_TIMEOUT(libs.size(), 1, 10000);
        QVERIFY(libs.first().at(1).toBool());
        const QVariantList got = libs.first().at(0).toList();
        QCOMPARE(got.size(), 2);
        QCOMPARE(got.at(1).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Epic"));
        QVERIFY(!got.at(1).toMap().value(QStringLiteral("connected")).toBool());

        QSignalSpy connected(&client, &CompanionClient::libraryConnect);
        client.connectLibrary(QStringLiteral("pas-un-guid"));       // refusé sans requête
        QCOMPARE(connected.size(), 1);
        QVERIFY(!connected.first().at(1).toBool());
        client.connectLibrary(QStringLiteral("00000002-dbd1-46c6-b5d0-b1ba559d10e4"));
        QTRY_COMPARE_WITH_TIMEOUT(connected.size(), 2, 10000);
        QVERIFY(connected.last().at(1).toBool());
        QCOMPARE(connects, 1);

        QSignalSpy speed(&client, &CompanionClient::speedTestDone);
        client.speedTest();                                      // 1000 octets : rien de fiable
        QTRY_COMPARE_WITH_TIMEOUT(speed.size(), 1, 10000);
        QCOMPARE(speed.first().first().toDouble(), -1.0);
    }
    // SEC-A-11 : le fichier de réglages qui porte le jeton n'est lisible que par son propriétaire,
    // y compris après une réécriture par un autre réglage (Moonlight écrit le même fichier).
    void jetonDansUnFichierPrive() {
        umask(022);
        CompanionClient client;
        client.m_token = QStringLiteral("jeton");
        client.persist();
        const QString file = QSettings().fileName();
        const auto open = QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup
                        | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther;
        QVERIFY(QFile::exists(file));
        QCOMPARE(QFile::permissions(file) & open, QFileDevice::Permissions());
        { QSettings other; other.setValue(QStringLiteral("autre"), 1); }
        QCOMPARE(QFile::permissions(file) & open, QFileDevice::Permissions());
    }

    // SEC-A-11 (suite) : fichier des réglages déjà lisible par tous (QML Settings l'a créé) : il
    // devient privé AVANT que le jeton y soit écrit (QSaveFile garde ensuite ses droits).
    void jetonEcritApresLesDroits() {
        umask(022);
        const QString file = QSettings().fileName();
        { QSettings other; other.setValue(QStringLiteral("autre"), 2); }
        QVERIFY(QFile::setPermissions(file, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther));
        CompanionClient client;
        client.m_token = QStringLiteral("secret-q1b");
        g_chmodPath = file; g_chmodSecret = "secret-q1b"; g_secretAtChmod.clear();
        client.persist();
        g_chmodPath.clear();
        QVERIFY(!g_secretAtChmod.isEmpty());
        QVERIFY2(!g_secretAtChmod.first(), "jeton écrit avant la restriction des droits");
        const auto open = QFileDevice::ReadGroup | QFileDevice::ReadOther;
        QCOMPARE(QFile::permissions(file) & open, QFileDevice::Permissions());

        // Fichier absent : créé privé, vide, avant d'y écrire.
        QVERIFY(QFile::remove(file));
        g_chmodPath = file; g_secretAtChmod.clear();
        client.persist();
        g_chmodPath.clear();
        QVERIFY(!g_secretAtChmod.isEmpty());
        QVERIFY(!g_secretAtChmod.first());
        QCOMPARE(QFile::permissions(file) & open, QFileDevice::Permissions());
    }

    // SEC-A-11 (suite) : un échec du changement de droits ou de l'écriture est signalé.
    void echecsDuStockageSignales() {
        CompanionClient client;
        client.m_token = QStringLiteral("jeton-non-persistable");
        QSettings settings;
        const auto tokenKey = QStringLiteral("ConsoleUi/companion/token");
        settings.remove(tokenKey);
        settings.sync();
        g_chmodPath = QSettings().fileName(); g_chmodFails = true;
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("droits.*non restreints")));
        client.persist();
        g_chmodFails = false; g_chmodPath.clear();
        QVERIFY(!settings.contains(tokenKey));
        QVERIFY(client.paired());  // l'appairage reste utilisable pour la session en cours

        // Écriture impossible : le dossier des réglages est un fichier.
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile blocker(dir.filePath(QStringLiteral("bloque")));
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, blocker.fileName());
        client.m_token.clear();   // l'oubli tente bien sync(), même si chmod échoue
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("non enregistr")));
        client.persist();
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope,
                           QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation));
    }
};
QTEST_GUILESS_MAIN(CompanionSecurityTest)
#include "tst_companionclient.moc"
