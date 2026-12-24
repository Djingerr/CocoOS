#include <QFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTcpSocket>
#include <QTest>
#include <QUrl>

#include "phoneupload.h"

// Il faut un réseau local (la page n'écoute pas sur la boucle).
class TestPhoneUpload : public QObject
{
    Q_OBJECT

    static QByteArray send(const QUrl& url, const QByteArray& request)
    {
        QTcpSocket socket;
        socket.connectToHost(url.host(), url.port());
        if (!socket.waitForConnected(2000)) return QByteArray();
        socket.write(request);
        QByteArray answer;
        for (int i = 0; i < 100 && socket.state() == QAbstractSocket::ConnectedState; i++) {
            QTest::qWait(20);
            answer += socket.readAll();
        }
        return answer + socket.readAll();
    }

private slots:
    void image()
    {
        PhoneUpload upload;
        if (!upload.start("<b>Jeu</b>", "h", "ok", "fait", 100, 100)) QSKIP("aucun réseau local");
        const QUrl url(upload.url());
        QSignalSpy received(&upload, &PhoneUpload::imageReceived);

        QVERIFY(send(url, "GET /autre HTTP/1.1\r\n\r\n").startsWith("HTTP/1.1 404"));
        const QByteArray page = send(url, "GET " + url.path().toLatin1() + " HTTP/1.1\r\n\r\n");
        QVERIFY(page.contains("&lt;b&gt;Jeu&lt;/b&gt;"));
        const QByteArray post = "POST " + url.path().toLatin1() + " HTTP/1.1\r\nContent-Length: ";
        QVERIFY(send(url, post + "4\r\n\r\nabcd").startsWith("HTTP/1.1 415"));
        QVERIFY(send(url, post + "99999999\r\n\r\n").startsWith("HTTP/1.1 413"));
        QCOMPARE(received.count(), 0);
        QVERIFY(send(url, post + "4\r\n\r\n\xFF\xD8\xFF\xE0").startsWith("HTTP/1.1 200"));
        QCOMPARE(received.count(), 1);
        QVERIFY(upload.url().isEmpty());        // refermée après un envoi
    }

    void keep()
    {
        QStandardPaths::setTestModeEnabled(true);
        QTemporaryDir tmp;
        const QString src = tmp.filePath("a.jpg");
        QFile f(src);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("\xFF\xD8\xFF");
        f.close();
        QVERIFY(PhoneUpload::keepImage(src, "../x").isEmpty());       // id refusé
        const QString first = PhoneUpload::keepImage(src, "p9");
        QVERIFY(first.startsWith("file://") && QFile::exists(QUrl(first).toLocalFile()));
        QTest::qWait(5);
        const QString second = PhoneUpload::keepImage(src, "p9");
        QVERIFY(first != second);
        QVERIFY(!QFile::exists(QUrl(first).toLocalFile()));            // l'ancienne a disparu
        PhoneUpload::removeImage("p9");
        QVERIFY(!QFile::exists(QUrl(second).toLocalFile()));
    }

    void links()
    {
        PhoneUpload upload;
        if (!upload.start("t", "Créez une clé sur steamcommunity.com/dev/apikey (domaine : cocoos), ou https://www.steamgriddb.com/profile.",
                          "ok", "fait", 0, 0)) QSKIP("aucun réseau local");
        const QUrl url(upload.url());
        const QByteArray page = send(url, "GET " + url.path().toLatin1() + " HTTP/1.1\r\n\r\n");
        const QByteArray steam = "<a href=\"https://steamcommunity.com/dev/apikey\" target=\"_blank\" rel=\"noopener\">steamcommunity.com/dev/apikey</a> (domaine";
        const QByteArray grid = "<a href=\"https://www.steamgriddb.com/profile\" target=\"_blank\" rel=\"noopener\">www.steamgriddb.com/profile</a>.";
        QVERIFY(page.contains(steam));
        QVERIFY(page.contains(grid));
        upload.stop();
    }

    // Le rapport de dépannage : donné au téléphone autant de fois qu'il le demande, à la seule bonne adresse.
    void offer()
    {
        PhoneUpload upload;
        QTemporaryDir tmp;
        QFile f(tmp.filePath("rapport.txt"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("journal\n");
        f.close();
        QVERIFY(!upload.offer("t", "h", "ok", tmp.filePath("absent.txt"), "r.txt") && upload.url().isEmpty());
        if (!upload.offer("<t>", "h", "Télécharger", f.fileName(), "r.txt")) QSKIP("aucun réseau local");
        const QUrl url(upload.url());
        const QByteArray path = url.path().toLatin1();
        const QByteArray page = send(url, "GET " + path + " HTTP/1.1\r\n\r\n");
        QVERIFY(page.contains("&lt;t&gt;") && page.contains("<a href=\"" + path + "/r.txt\" download>"));
        for (int i = 0; i < 2; i++) {
            const QByteArray file = send(url, "GET " + path + "/r.txt HTTP/1.1\r\n\r\n");
            QVERIFY(file.startsWith("HTTP/1.1 200") && file.contains("attachment; filename=\"r.txt\"") && file.endsWith("\r\n\r\njournal\n"));
        }
        QVERIFY(send(url, "GET /r.txt HTTP/1.1\r\n\r\n").startsWith("HTTP/1.1 404"));
        QVERIFY(send(url, "POST " + path + " HTTP/1.1\r\nContent-Length: 4\r\n\r\nabcd").startsWith("HTTP/1.1 405"));
        upload.stop();
        if (upload.start("t", "h", "ok", "fait", 0, 0))     // une autre page ne le donne plus
            QVERIFY(send(QUrl(upload.url()), "GET " + QUrl(upload.url()).path().toLatin1() + "/r.txt HTTP/1.1\r\n\r\n").startsWith("HTTP/1.1 404"));
    }

    void text()
    {
        PhoneUpload upload;
        if (!upload.start("t", "h", "ok", "fait", 0, 0)) QSKIP("aucun réseau local");
        const QUrl url(upload.url());
        QSignalSpy received(&upload, &PhoneUpload::textReceived);
        send(url, "POST " + url.path().toLatin1() + " HTTP/1.1\r\nContent-Length: 5\r\n\r\n abc ");
        QCOMPARE(received.takeFirst().at(0).toString(), QString("abc"));
    }
};

QTEST_GUILESS_MAIN(TestPhoneUpload)
#include "tst_phoneupload.moc"
