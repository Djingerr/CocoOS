#include "supportreport.h"
#include "consolelog.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScreen>
#include <QStorageInfo>
#include <QSysInfo>

QString SupportReport::clean(QString text)
{
    constexpr auto NoCase = QRegularExpression::CaseInsensitiveOption;
    static const std::pair<QRegularExpression, QString> rules[] = {
        // Des en-têtes entiers : plusieurs valeurs sur la ligne.
        { QRegularExpression(QStringLiteral(R"re(([\w-]*Cookies?|(?:Proxy-)?Authorization)(\\*["']?\s*[:=]).*)re"), NoCase), QStringLiteral("\\1\\2 …") },
        // Avant Bearer : « Basic password=… » ne perd pas son nom. access_token=… ; "refreshToken": "…", jusqu'au guillemet fermant.
        { QRegularExpression(QStringLiteral(R"re(([\w-]*(?:token|secret|password|passwd|api_?key|ticket|steamLogin\w*|session_?id|\bsid|(?:auth|authorization|exchange)_?code)\\*["']?\s*[:=]\s*)(?:(\\*["']).*?(?:(?<!\\)\2|$)|(?:(?:Bearer|Basic)\s+)?[^\s"'&,;]+))re"),
                             NoCase | QRegularExpression::MultilineOption), QStringLiteral("\\1…") },
        { QRegularExpression(QStringLiteral(R"re(\b(Bearer)\s+[^\s"']+)re"), NoCase), QStringLiteral("\\1 …") },
        { QRegularExpression(QStringLiteral(R"re(\b(Basic)\s+[\w+/-]{8,}={0,2})re"), NoCase), QStringLiteral("\\1 …") },
        { QRegularExpression(QStringLiteral(R"(eyJ[\w-]{10,}(?:\.[\w-]+)*)")), QStringLiteral("…") },
        { QRegularExpression(QStringLiteral(R"re(([?&](?:key|code|sid|auth|pin)=)[^\s&"']+)re"), NoCase), QStringLiteral("\\1…") },
        { QRegularExpression(QStringLiteral(R"([\w.+-]+@[\w-]+(?:\.[\w-]+)+)")), QStringLiteral("…@…") },
        { QRegularExpression(QStringLiteral(R"(7656119\d{10})")), QStringLiteral("7656119…") },
        // Le nom du compte, dans un chemin : /home/prenom/…, C:\Users\Prénom Nom\…
        { QRegularExpression(QStringLiteral(R"re(((?:/home|/Users)/)[^/\s"'<>:]+)re")), QStringLiteral("\\1…") },
        { QRegularExpression(QStringLiteral(R"re(([a-z]:(?:\\{1,2}|/)Users(?:\\{1,2}|/))[^\\/"'<>|:*?\r\n]+)re"), NoCase), QStringLiteral("\\1…") },
    };
    for (const auto& [pattern, replacement] : rules) text.replace(pattern, replacement);
    return text;
}

QString SupportReport::tail(const QString& path, qint64 maxBytes)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return QStringLiteral("illisible (%1)\n").arg(file.errorString());
    if (file.size() <= maxBytes) return QString::fromUtf8(file.readAll());
    const QByteArray first = file.readLine();
    const qint64 skipped = file.size() - maxBytes;
    file.seek(skipped);
    file.readLine();
    return QString::fromUtf8(first) + QStringLiteral("(… %1 Ko plus anciens laissés de côté …)\n").arg(skipped / 1024)
           + QString::fromUtf8(file.readAll());
}

QString SupportReport::write(const QString& pc)
{
    const QFileInfo exe(QCoreApplication::applicationFilePath());
    const QStorageInfo disk(ConsoleLog::folder());
    QStringList head = {
        QStringLiteral("RAPPORT DE DÉPANNAGE, CONSOLE (CocoOS)"),
        QStringLiteral("Fait le : %1").arg(QDateTime::currentDateTime().toOffsetFromUtc(QDateTime::currentDateTime().offsetFromUtc()).toString(Qt::ISODate)),
        QStringLiteral("Version : CocoOS %1, fabriqué le %2, moonlight-qt %3, protocole %4 à %5")
            .arg(QStringLiteral(COCOOS_VERSION), exe.lastModified().toString(Qt::ISODate), QCoreApplication::applicationVersion())
            .arg(COMPANION_PROTOCOL_MIN).arg(COMPANION_PROTOCOL_MAX),
        QStringLiteral("Système : %1, noyau %2, %3, Qt %4, %5").arg(QSysInfo::prettyProductName(), QSysInfo::kernelVersion(),
            QSysInfo::currentCpuArchitecture(), QString::fromLatin1(qVersion()), QLocale::system().name()),
        QStringLiteral("Disque : %1 Mo libres sur %2").arg(disk.bytesAvailable() >> 20).arg(disk.bytesTotal() >> 20),
    };
    if (const QScreen* screen = qobject_cast<QGuiApplication*>(QCoreApplication::instance()) ? QGuiApplication::primaryScreen() : nullptr) {
        head << QStringLiteral("Écran : %1×%2 à %3 Hz, échelle %4, %5").arg(screen->size().width()).arg(screen->size().height())
                    .arg(screen->refreshRate()).arg(screen->devicePixelRatio()).arg(QGuiApplication::platformName());
    }
    QString text = head.join(QLatin1Char('\n')) + QLatin1Char('\n');

    const auto add = [&text](const QString& folder, const QString& pattern, int count, qint64 maxBytes) {
        const QDir dir(folder);
        const QStringList files = dir.entryList({ pattern }, QDir::Files, QDir::Name);
        for (const QString& name : files.mid(qMax(0, int(files.size()) - count)))
            text += QStringLiteral("\n===== %1\n").arg(dir.filePath(name)) + tail(dir.filePath(name), maxBytes);
    };
    add(ConsoleLog::folder(), QStringLiteral("console-*.log"), 3, 512 * 1024);
    add(ConsoleLog::folder() + QStringLiteral("/../stats"), QStringLiteral("flux-*.csv"), 2, 64 * 1024);    // streamlog.h
    text += QStringLiteral("\n\n") + pc + QLatin1Char('\n');

    if (!QDir().mkpath(ConsoleLog::folder())) return QString();
    QSaveFile file(ConsoleLog::folder() + QStringLiteral("/rapport.txt"));      // le dernier seulement
    if (!file.open(QIODevice::WriteOnly)) return QString();
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    file.write(clean(text).toUtf8());
    return file.commit() ? file.fileName() : QString();
}
