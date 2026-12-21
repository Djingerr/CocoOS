// Lecture de DOWNLOAD_STATE et des refus de /v1/downloads (HostCompanion docs/protocol.md §2, §3).

#include "downloadprotocol.h"
#include "wskeepalive.h"

#include <QJsonDocument>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QWebSocketServer>

namespace {

QJsonObject object(const char* json)
{
    return QJsonDocument::fromJson(json).object();
}

}

class TstDownloadProtocol : public QObject
{
    Q_OBJECT

private slots:
    // Console en veille : la liaison ne transporte plus rien, mais personne ne la ferme. Un relais
    // TCP qui cesse de recopier reproduit exactement ça.
    void silentlyDeadSocketIsDropped()
    {
        QWebSocketServer server(QStringLiteral("host"), QWebSocketServer::NonSecureMode);
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QTcpServer relay;
        QVERIFY(relay.listen(QHostAddress::LocalHost));
        bool frozen = false;
        connect(&relay, &QTcpServer::newConnection, &relay, [&] {
            QTcpSocket* front = relay.nextPendingConnection();
            auto* back = new QTcpSocket(front);
            back->connectToHost(QHostAddress::LocalHost, server.serverPort());
            const auto pipe = [&frozen](QTcpSocket* from, QTcpSocket* to) {
                connect(from, &QTcpSocket::readyRead, to, [&frozen, from, to] {
                    const QByteArray bytes = from->readAll();
                    if (!frozen) to->write(bytes);
                });
            };
            pipe(front, back);
            pipe(back, front);
        });

        QWebSocket socket;
        keepWebSocketAlive(&socket, 50);
        QSignalSpy connected(&socket, &QWebSocket::connected);
        QSignalSpy disconnected(&socket, &QWebSocket::disconnected);
        socket.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(relay.serverPort())));
        QTRY_COMPARE(connected.count(), 1);
        QTest::qWait(400);
        QCOMPARE(disconnected.count(), 0);      // vivante : les pings ont leur réponse

        frozen = true;
        QTRY_COMPARE_WITH_TIMEOUT(disconnected.count(), 1, 2000);
    }

    void queuedState()
    {
        const DownloadProtocol::State s = DownloadProtocol::parseState(
            object(R"({"gameId":"g1","state":"QUEUED","bytesDone":0,"bytesTotal":0})"));
        QCOMPARE(s.gameId, QStringLiteral("g1"));
        QCOMPARE(s.state, QStringLiteral("QUEUED"));
        QCOMPARE(s.bytesDone, 0.0);
        QCOMPARE(s.bytesTotal, 0.0);
    }

    void knownStatesPassThrough()
    {
        for (const char* state : { "DOWNLOADING", "PAUSED", "DONE", "CANCELLED" }) {
            const QString json = QStringLiteral(R"({"gameId":"g","state":"%1","bytesDone":1,"bytesTotal":4})")
                                     .arg(QLatin1String(state));
            const DownloadProtocol::State s = DownloadProtocol::parseState(QJsonDocument::fromJson(json.toUtf8()).object());
            QCOMPARE(s.state, QString::fromLatin1(state));
            QCOMPARE(s.bytesDone, 1.0);
            QCOMPARE(s.bytesTotal, 4.0);
        }
    }

    // CANCELLED avec `error` : un échec côté PC (Epic, GOG, Steam). Absent ou null : annulation voulue.
    void cancelledCarriesTheError()
    {
        QCOMPARE(DownloadProtocol::parseState(object(
                     R"({"gameId":"g","state":"CANCELLED","bytesDone":0,"bytesTotal":0,"error":"EPIC_NOT_LOGGED_IN"})")).error,
                 QStringLiteral("EPIC_NOT_LOGGED_IN"));
        QCOMPARE(DownloadProtocol::parseState(object(R"({"gameId":"g","state":"CANCELLED"})")).error, QString());
        QCOMPARE(DownloadProtocol::parseState(object(R"({"gameId":"g","state":"CANCELLED","error":null})")).error, QString());
    }

    // Une console qui ne connaît pas un état le traite comme DOWNLOADING.
    void unknownStateIsDownloading()
    {
        QCOMPARE(DownloadProtocol::parseState(object(R"({"gameId":"g","state":"VERIFYING"})")).state,
                 QStringLiteral("DOWNLOADING"));
        QCOMPARE(DownloadProtocol::parseState(object(R"({"gameId":"g"})")).state, QStringLiteral("DOWNLOADING"));
        QCOMPARE(DownloadProtocol::parseState(object(R"({"gameId":"g","state":"queued"})")).state,
                 QStringLiteral("DOWNLOADING"));   // la casse du protocole : pas de tolérance inventée
    }

    void accountMismatchWithBothNames()
    {
        const DownloadProtocol::Failure f = DownloadProtocol::parseFailure(
            R"({"error":{"code":"STEAM_ACCOUNT_MISMATCH","message":"x","libraryAccount":"Alex","steamAccount":"Sam"}})");
        QCOMPARE(f.code, QStringLiteral("STEAM_ACCOUNT_MISMATCH"));
        QCOMPARE(f.details.value(QStringLiteral("libraryAccount")).toString(), QStringLiteral("Alex"));
        QCOMPARE(f.details.value(QStringLiteral("steamAccount")).toString(), QStringLiteral("Sam"));
    }

    void accountMismatchWithOneName()
    {
        const DownloadProtocol::Failure f = DownloadProtocol::parseFailure(
            R"({"error":{"code":"STEAM_ACCOUNT_MISMATCH","message":"x","steamAccount":"Sam"}})");
        QCOMPARE(f.code, QStringLiteral("STEAM_ACCOUNT_MISMATCH"));
        QVERIFY(!f.details.contains(QStringLiteral("libraryAccount")));
        QCOMPARE(f.details.value(QStringLiteral("steamAccount")).toString(), QStringLiteral("Sam"));
    }

    void accountMismatchWithNoName()
    {
        // Un nom vide ou blanc vaut « inconnu » ; un identifiant non texte est ignoré.
        for (const char* body : { R"({"error":{"code":"STEAM_ACCOUNT_MISMATCH","message":"x"}})",
                                  R"({"error":{"code":"STEAM_ACCOUNT_MISMATCH","libraryAccount":"  ","steamAccount":""}})",
                                  R"({"error":{"code":"STEAM_ACCOUNT_MISMATCH","libraryAccount":42}})" }) {
            const DownloadProtocol::Failure f = DownloadProtocol::parseFailure(body);
            QCOMPARE(f.code, QStringLiteral("STEAM_ACCOUNT_MISMATCH"));
            QVERIFY2(f.details.isEmpty(), body);
        }
    }

    // 409 sert aussi à SESSION_ACTIVE et NO_DOWNLOAD : le code seul décide, sans détail de compte.
    void sessionActiveIsNotAnAccountMismatch()
    {
        const DownloadProtocol::Failure f = DownloadProtocol::parseFailure(
            R"({"error":{"code":"SESSION_ACTIVE","message":"Un lancement est actif"}})");
        QCOMPARE(f.code, QStringLiteral("SESSION_ACTIVE"));
        QVERIFY(f.details.isEmpty());
        QCOMPARE(DownloadProtocol::parseFailure(R"({"error":{"code":"NO_DOWNLOAD"}})").code, QStringLiteral("NO_DOWNLOAD"));
    }

    void malformedBodyIsRejected()
    {
        for (const char* body : { "", "<html>Bad gateway</html>", "{}", R"({"error":{}})", R"({"error":{"code":""}})" }) {
            const DownloadProtocol::Failure f = DownloadProtocol::parseFailure(body);
            QCOMPARE(f.code, QStringLiteral("DOWNLOAD_REJECTED"));
            QVERIFY(f.details.isEmpty());
        }
    }
};

QTEST_GUILESS_MAIN(TstDownloadProtocol)
#include "tst_downloadprotocol.moc"
