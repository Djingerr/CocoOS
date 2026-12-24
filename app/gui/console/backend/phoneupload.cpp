#include "phoneupload.h"

#include <QDir>
#include <QNetworkInterface>
#include <QDateTime>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <QSaveFile>
#include <QTcpSocket>

namespace {

// Les adresses du texte d'aide (« steamcommunity.com/dev/apikey ») deviennent des liens, ouverts
// dans un nouvel onglet : la page de la console reste là pour coller ce qu'on y a copié. `escaped` :
// déjà échappé pour le HTML.
QString linkify(const QString& escaped)
{
    static const QRegularExpression address(QStringLiteral(
        R"((?:https?://)?((?:[a-z0-9-]+\.)+(?:com|net|org|io|fr|gg|tv)(?:/[^\s<>"(),]*)?))"),
        QRegularExpression::CaseInsensitiveOption);
    QString out;
    qsizetype last = 0;
    auto it = address.globalMatch(escaped);
    while (it.hasNext()) {
        const auto m = it.next();
        QString target = m.captured(1);
        qsizetype end = m.capturedEnd(0);
        while (target.endsWith('.')) { target.chop(1); end--; }     // (point final de la phrase)
        out += escaped.mid(last, m.capturedStart(0) - last);
        out += QStringLiteral("<a href=\"https://%1\" target=\"_blank\" rel=\"noopener\">%1</a>").arg(target);
        last = end;
    }
    return out + escaped.mid(last);
}

QDir imageDir() { return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/profiles"); }
bool validId(const QString& id) { return QRegularExpression("^[A-Za-z0-9]+$").match(id).hasMatch(); }

constexpr int MaxHeader = 8 * 1024;
constexpr int MaxClients = 4;

// L'adresse de la console sur le réseau de la maison (ni boucle, ni VPN, ni conteneur).
QHostAddress lanAddress()
{
    QHostAddress fallback;
    for (const QNetworkInterface& card : QNetworkInterface::allInterfaces()) {
        const auto flags = card.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning)
                || (flags & (QNetworkInterface::IsLoopBack | QNetworkInterface::IsPointToPoint))) continue;
        const QString name = card.name();
        if (name.startsWith("tailscale") || name.startsWith("docker") || name.startsWith("veth")
                || name.startsWith("virbr") || name.startsWith("br-") || name.startsWith("tun")
                || name.startsWith("wg")) continue;
        for (const QNetworkAddressEntry& entry : card.addressEntries()) {
            const QHostAddress ip = entry.ip();
            if (ip.protocol() != QAbstractSocket::IPv4Protocol || ip.isLinkLocal()) continue;
            if (ip.isPrivateUse()) return ip;
            if (fallback.isNull()) fallback = ip;
        }
    }
    return fallback;
}

// La page. L'image est recadrée et redessinée par le téléphone avant l'envoi : au format de
// l'écran, plus petite, et toujours en JPEG (les photos HEIC d'un iPhone comprises).
const char PageHtml[] = R"(<!doctype html><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>CocoOS</title>
<style>body{font:17px system-ui,sans-serif;background:#111;color:#f5f5f7;margin:0;padding:32px 20px;text-align:center}
input[type=file],input[type=text]{display:block;width:100%;box-sizing:border-box;margin:24px 0;padding:14px;border:1px solid #444;border-radius:12px;background:#1c1c1e;color:inherit;font:inherit}
button{width:100%;padding:16px;border:0;border-radius:12px;background:#f2802a;color:#111;font:600 17px system-ui,sans-serif}
button:disabled{opacity:.4}p{color:#aaa}canvas{width:100%;max-height:55vh;object-fit:contain;border-radius:12px}
input[type=range]{width:100%;margin:0 0 24px}[hidden]{display:none!important}</style>
<h2>%TITLE%</h2><p id="s">%HINT%</p>%FIELD%<canvas id="c" hidden></canvas><input id="r" type="range" value="50" hidden><button id="b" disabled>%BUTTON%</button>
<script>
var f=document.getElementById("f"),b=document.getElementById("b"),s=document.getElementById("s"),W=%W%,H=%H%;
var c=document.getElementById("c"),r=document.getElementById("r"),img=null,hint=s.innerHTML;
// Le cadrage exact qu'aura la console : W:H, déplaçable sur le côté qui dépasse.
function draw(){var t=W/H,cw=Math.min(img.width,img.height*t),ch=cw/t,p=r.value/100,k=Math.min(1,W/cw);
 c.width=Math.round(cw*k);c.height=Math.round(ch*k);
 c.getContext("2d").drawImage(img,(img.width-cw)*p,(img.height-ch)*p,cw,ch,0,0,c.width,c.height);
 r.hidden=img.width-cw<2&&img.height-ch<2;if(c.width<W/3)s.textContent=%SMALL%;else s.innerHTML=hint}
function send(body){fetch(location.pathname,{method:"POST",body:body}).then(function(x){
 if(!x.ok)throw x.status;s.textContent=%DONE%;f.remove();b.remove();r.remove()}).catch(fail)}
function fail(e){s.textContent="Erreur / Error "+e;b.disabled=false}
f.oninput=function(){if(!W){b.disabled=!f.value;return}
 b.disabled=true;var i=new Image();i.onerror=function(){fail("image")};
 i.onload=function(){img=i;r.value=50;c.hidden=false;draw();b.disabled=false};
 i.src=URL.createObjectURL(f.files[0])};
r.oninput=function(){if(img)draw()};
b.onclick=function(){b.disabled=true;if(!W)return send(f.value.trim());
 c.toBlob(function(x){x?send(x):fail("image")},"image/jpeg",.92)};
</script>)";

// La page de offer().
const char FileHtml[] = R"(<!doctype html><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>CocoOS</title>
<style>body{font:17px system-ui,sans-serif;background:#111;color:#f5f5f7;margin:0;padding:32px 20px;text-align:center}
a{display:block;margin:24px 0;padding:16px;border-radius:12px;background:#f2802a;color:#111;font-weight:600;text-decoration:none}p{color:#aaa}</style>
<h2>%TITLE%</h2><p>%HINT%</p><a href="%HREF%" download>%BUTTON%</a>)";

// Une chaîne JavaScript sûre, y compris dans <script>.
QString jsString(const QString& text)
{
    QString out = "\"";
    for (const QChar c : text) {
        if (c == '"' || c == '\\' || c == '<' || c.unicode() < 0x20 || c.unicode() == 0x2028 || c.unicode() == 0x2029)
            out += QString("\\u%1").arg(int(c.unicode()), 4, 16, QChar('0'));
        else out += c;
    }
    return out + "\"";
}

}

PhoneUpload::PhoneUpload(QObject* parent) : QObject(parent)
{
    m_expiry.setSingleShot(true);
    m_expiry.setInterval(10 * 60 * 1000);
    connect(&m_expiry, &QTimer::timeout, this, &PhoneUpload::stop);
    connect(&m_server, &QTcpServer::newConnection, this, [this]() {
        while (QTcpSocket* socket = m_server.nextPendingConnection()) {
            if (m_requests.size() >= MaxClients) {
                socket->abort();
                socket->deleteLater();
                continue;
            }
            m_requests.insert(socket, QByteArray());
            connect(socket, &QTcpSocket::readyRead, this, [this, socket]() { readRequest(socket); });
            connect(socket, &QTcpSocket::disconnected, this, [this, socket]() {
                m_requests.remove(socket);
                socket->deleteLater();
            });
            // Un envoi ne traîne pas : au-delà, la place est rendue.
            QTimer::singleShot(60000, socket, [socket]() { socket->abort(); });
        }
    });
}

bool PhoneUpload::start(const QString& title, const QString& hint, const QString& button,
                        const QString& done, int maxWidth, int maxHeight, const QString& smallWarning)
{
    if (!listen()) return false;
    m_text = maxWidth <= 0;

    QString page = QString::fromUtf8(PageHtml);
    page.replace("%FIELD%", m_text ? R"(<input id="f" type="text" autocomplete="off" autocapitalize="off">)"
                                   : R"(<input id="f" type="file" accept="image/*">)");
    page.replace("%W%", QString::number(qMax(0, maxWidth))).replace("%H%", QString::number(qMax(0, maxHeight)));
    page.replace("%DONE%", jsString(done));
    page.replace("%SMALL%", jsString(smallWarning));
    // (le nom du jeu vient du PC : échappé, et remplacé en dernier)
    page.replace("%BUTTON%", button.toHtmlEscaped()).replace("%HINT%", linkify(hint.toHtmlEscaped()))
        .replace("%TITLE%", title.toHtmlEscaped());
    m_page = page.toUtf8();
    emit urlChanged();
    return true;
}

bool PhoneUpload::offer(const QString& title, const QString& hint, const QString& button,
                        const QString& path, const QString& fileName)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || !listen()) return false;
    m_file = file.readAll();
    m_fileName = fileName.toLatin1();
    m_page = QString::fromUtf8(FileHtml).replace("%HREF%", QString::fromLatin1(m_path + "/" + m_fileName))
        .replace("%BUTTON%", button.toHtmlEscaped()).replace("%HINT%", hint.toHtmlEscaped())
        .replace("%TITLE%", title.toHtmlEscaped()).toUtf8();
    emit urlChanged();
    return true;
}

// Ouvre le serveur sur une adresse neuve ; urlChanged() revient à l'appelant, sa page prête.
bool PhoneUpload::listen()
{
    stop();
    const QHostAddress address = lanAddress();
    if (address.isNull() || !m_server.listen(address)) return false;
    quint32 words[4];
    QRandomGenerator::system()->fillRange(words);
    m_path = "/" + QByteArray(reinterpret_cast<const char*>(words), sizeof words).toHex();
    m_url = QString("http://%1:%2%3").arg(address.toString()).arg(m_server.serverPort()).arg(QString::fromLatin1(m_path));
    m_expiry.start();
    return true;
}

void PhoneUpload::stop()
{
    m_expiry.stop();
    m_server.close();
    // Les réponses en cours partent encore ; le reste est coupé par la minuterie de chaque socket.
    m_path.clear();
    m_file.clear();
    m_fileName.clear();
    if (m_url.isEmpty()) return;
    m_url.clear();
    emit urlChanged();
}

void PhoneUpload::reply(QTcpSocket* socket, const QByteArray& status, const QByteArray& body, const QByteArray& headers)
{
    socket->write("HTTP/1.1 " + status + "\r\n" + headers +
                  "Cache-Control: no-store\r\nConnection: close\r\nContent-Length: "
                  + QByteArray::number(body.size()) + "\r\n\r\n" + body);
    socket->disconnectFromHost();
    m_requests.remove(socket);
}

void PhoneUpload::readRequest(QTcpSocket* socket)
{
    if (!m_requests.contains(socket)) return;
    QByteArray& data = m_requests[socket];
    data += socket->readAll();
    const int end = data.indexOf("\r\n\r\n");
    if (end < 0 || end > MaxHeader) {
        if (data.size() > MaxHeader) reply(socket, "431 Request Header Fields Too Large");
        return;
    }
    const QList<QByteArray> lines = data.left(end).split('\n');
    const QList<QByteArray> request = lines.first().trimmed().split(' ');
    if (request.size() >= 2 && !m_fileName.isEmpty() && request.first() == "GET" && request.at(1) == m_path + "/" + m_fileName)
        return reply(socket, "200 OK", m_file, "Content-Type: text/plain; charset=utf-8\r\n"
                     "Content-Disposition: attachment; filename=\"" + m_fileName + "\"\r\n");
    if (request.size() < 2 || m_path.isEmpty() || request.at(1) != m_path) return reply(socket, "404 Not Found");
    if (request.first() == "GET") return reply(socket, "200 OK", m_page);
    if (request.first() != "POST" || !m_fileName.isEmpty()) return reply(socket, "405 Method Not Allowed");

    qint64 length = -1;
    for (const QByteArray& line : lines) {
        const int colon = line.indexOf(':');
        if (colon > 0 && line.left(colon).trimmed().toLower() == "content-length")
            length = line.mid(colon + 1).trimmed().toLongLong();
    }
    if (length <= 0 || length > (m_text ? 1024 : MaxBytes)) return reply(socket, "413 Payload Too Large");
    if (data.size() - end - 4 < length) return;      // la suite arrive

    const QByteArray body = data.mid(end + 4, length);
    if (m_text) {
        reply(socket, "200 OK");
        stop();
        emit textReceived(QString::fromUtf8(body).trimmed());
        return;
    }
    // La page n'envoie que du JPEG.
    const QString path = QDir::temp().filePath("cocoos-phone-upload.jpg");
    QSaveFile file(path);
    if (!body.startsWith("\xFF\xD8\xFF") || !file.open(QIODevice::WriteOnly)
            || file.write(body) != body.size() || !file.commit())
        return reply(socket, "415 Unsupported Media Type");
    reply(socket, "200 OK");
    stop();
    emit imageReceived(path);
}

void PhoneUpload::removeImage(const QString& id)
{
    if (!validId(id)) return;
    QDir dir = imageDir();
    for (const QString& old : dir.entryList({id + "-*.jpg"}, QDir::Files)) dir.remove(old);
}

QString PhoneUpload::keepImage(const QString& path, const QString& id)
{
    if (!validId(id)) return QString();
    const QDir dir = imageDir();
    if (!dir.mkpath(".")) return QString();
    removeImage(id);
    const QString target = dir.filePath(QString("%1-%2.jpg").arg(id).arg(QDateTime::currentMSecsSinceEpoch()));
    return QFile::copy(path, target) ? QUrl::fromLocalFile(target).toString() : QString();
}
