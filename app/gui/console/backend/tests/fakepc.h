#pragma once

// Le HostCompanion des tests : HTTPS local, certificat auto-signé (tst_audiomixerclient, tst_streammenu).
#include <QFile>
#include <QHash>
#include <QMutex>
#include <QObject>
#include <QProcess>
#include <QSslCertificate>
#include <QSslKey>
#include <QSslServer>
#include <QTcpSocket>
#include <QTemporaryDir>

inline QByteArray reply(int code, const QByteArray& body = QByteArray())
{
    return "HTTP/1.1 " + QByteArray::number(code) + " X\r\nContent-Type: application/json\r\nContent-Length: "
        + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
}

inline bool fakePcCertificate(const QTemporaryDir& dir, QSslCertificate& certificate, QSslKey& key)
{
    QProcess openssl;
    openssl.setWorkingDirectory(dir.path());
    openssl.start(QStringLiteral("openssl"), { "req", "-x509", "-subj", "/CN=pc", "-newkey", "ec", "-pkeyopt",
                  "ec_paramgen_curve:prime256v1", "-nodes", "-days", "1", "-keyout", "k.pem", "-out", "c.pem" });
    if (!openssl.waitForFinished(15000) || openssl.exitCode() != 0) return false;
    QFile certFile(dir.filePath(QStringLiteral("c.pem"))), keyFile(dir.filePath(QStringLiteral("k.pem")));
    if (!certFile.open(QIODevice::ReadOnly) || !keyFile.open(QIODevice::ReadOnly)) return false;
    certificate = QSslCertificate(&certFile);
    key = QSslKey(&keyFile, QSsl::Ec);
    return !certificate.isNull() && !key.isNull();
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

    FakePc(const QSslCertificate& certificate, const QSslKey& key) : ssl(QSslConfiguration::defaultConfiguration())
    {
        ssl.setLocalCertificate(certificate);
        ssl.setPrivateKey(key);
        ssl.setPeerVerifyMode(QSslSocket::VerifyNone);
    }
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
