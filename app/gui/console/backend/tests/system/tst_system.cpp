#include "systemstatus.h"
#include "inputstatus.h"
#include "wifisetup.h"
#include "consolelog.h"
#include "settingsbackup.h"
#include "streammenu.h"
#include "streampainter.h"
#include "backend/computermanager.h"

void StreamMenu::prepare(const QString&, const QStringList&, const QString&, QObject*, const QVariantMap&) {}
QString StreamMenu::takeExit() { return QString(); }
void StreamMenu::rumble(const QString&, double) {}
QImage StreamPainter::paintMicPreview(const QVariantMap&) { return QImage(); }

#include <cmath>

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QKeyEvent>
#include <QProcess>
#include <QScreen>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QThreadPool>
#include <QUrl>
#include <QUuid>
#include <thread>

#include <csignal>
#include <sys/syscall.h>
#include <unistd.h>

// Faux kill() (QProcess::kill passe par celui de la libc) : quand g_softKill est vrai, SIGKILL
// devient SIGTERM, que le faux wpctl met du temps à traiter : un processus tué qui ne se
// termine pas tout de suite.
static bool g_softKill = false;
extern "C" int kill(pid_t pid, int sig) noexcept
{
    if (g_softKill && sig == SIGKILL) {
        sig = SIGTERM;
    }
    return int(::syscall(SYS_kill, pid, sig));
}

namespace {

void writeSysFile(const QString& dir, const QString& name, const QString& content)
{
    QFile f(dir + QLatin1Char('/') + name);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(content.toLatin1());
    f.write("\n");
}

void touch(const QString& path)
{
    QVERIFY(QDir().mkpath(QFileInfo(path).path()));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("x");
}

} // namespace

class TstSystem : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        // Jamais les vrais dossiers ni les vrais réglages de la console.
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("CocoTest"));
        QCoreApplication::setApplicationName(QStringLiteral("System"));
        QSettings().clear();
    }

    void eraseFilesLayouts_data()
    {
        QTest::addColumn<QString>("cache");
        QTest::newRow("Linux") << QStringLiteral("cache");
        QTest::newRow("Windows") << QStringLiteral("data/cache");
    }

    // Tout part, sauf qmlcache et ce qui est au bout d'un lien.
    void eraseFilesLayouts()
    {
        QFETCH(QString, cache);
        QTemporaryDir root;
        const QString data = root.filePath(QStringLiteral("data"));
        cache = root.filePath(cache);
        touch(root.filePath(QStringLiteral("ailleurs/garde.txt")));
        for (int turn = 0; turn < 2; turn++) {
            for (const char* name : { "/profiles/photo.png", "/stats/flux-1.csv", "/journaux/rapport.txt", "/.cache-secret", "/seul" }) {
                touch(data + QLatin1String(name));
            }
            for (const char* name : { "/companion/library.json", "/boxart/pc/1.png", "/qmlcache/a.qmlc", "/db.txt" }) {
                touch(cache + QLatin1String(name));
            }
            QVERIFY(QFile::link(root.filePath(QStringLiteral("ailleurs")), data + QStringLiteral("/lien")));
            QVERIFY(QFile::link(root.filePath(QStringLiteral("ailleurs")), data + QStringLiteral("/profiles/lien")));
            QVERIFY(QFile::link(root.filePath(QStringLiteral("absent")), cache + QStringLiteral("/lien-mort")));
            SystemStatus::eraseFiles(data, cache);
            SystemStatus::eraseFiles(data, cache);          // deux fois de suite
            const auto all = QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot;
            QCOMPARE(QDir(cache).entryList(all), QStringList { QStringLiteral("qmlcache") });
            QCOMPARE(QDir(data).entryList(all), cache.startsWith(data) ? QStringList { QStringLiteral("cache") } : QStringList());
            QVERIFY(QFile::exists(cache + QStringLiteral("/qmlcache/a.qmlc")));
            QVERIFY(QFile::exists(root.filePath(QStringLiteral("ailleurs/garde.txt"))));
        }
    }

    // La garde seule, sans rien effacer.
    void erasableFolderRefusesDangerousPaths()
    {
        const QString home = QDir::homePath();
        for (const QString& path : { QString(), QStringLiteral("."), QStringLiteral("journaux"), QStringLiteral("/"),
                                     home, home + QLatin1Char('/'), QFileInfo(home).path(), home + QStringLiteral("/absent-xyz") }) {
            QVERIFY2(SystemStatus::erasableFolder(path).isEmpty(), qPrintable(path));
        }
        QTemporaryDir root;
        QCOMPARE(SystemStatus::erasableFolder(root.path()), QFileInfo(root.path()).canonicalFilePath());
        QVERIFY(QFile::link(home, root.filePath(QStringLiteral("maison"))));
        QVERIFY(SystemStatus::erasableFolder(root.filePath(QStringLiteral("maison"))).isEmpty());
    }

    // Seulement dans un dossier temporaire : jamais eraseShots(), qui vise le vrai dossier Images.
    void eraseShotsOnlyOurs()
    {
        QTemporaryDir root;
        const QString dir = root.filePath(QStringLiteral("CocoOS"));
        for (const char* name : { "/Elden Ring 2026-12-25 18.12.03.png", "/Elden Ring 2026-12-25 18.12.03-1.png",
                                  "/.hack 2026-12-25 18.12.03.png", "/Deux\nlignes 2026-12-25 18.12.03.png",
                                  "/vacances.png", "/2026-12-25.png", "/Elden Ring 2026-12-25 18.12.03.png.txt" }) {
            touch(dir + QLatin1String(name));
        }
        QCOMPARE(SystemStatus::shotsIn(dir).size(), 4);
        SystemStatus::eraseShotsIn(dir);
        QVERIFY(SystemStatus::shotsIn(dir).isEmpty());
        QCOMPARE(QDir(dir).entryList(QDir::Files | QDir::Hidden).size(), 3);
        QVERIFY(QDir(dir).removeRecursively());
        touch(dir + QStringLiteral("/CocoOS 2026-12-25 18.12.03.png"));
        SystemStatus::eraseShotsIn(dir);
        QVERIFY(!QDir(dir).exists());       // vide : le dossier part aussi
        QVERIFY(SystemStatus::shotsIn(dir).isEmpty());
        QVERIFY(SystemStatus::shotsIn(QString()).isEmpty());
    }

    void eraseUserFilesKeepsAFreshLog()
    {
        const QString data = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        QVERIFY(data.contains(QStringLiteral("/.qttest/")) && data.endsWith(QStringLiteral("/CocoTest/System")));
        QVERIFY(cache.contains(QStringLiteral("/.qttest/")) && cache.endsWith(QStringLiteral("/CocoTest/System")));
        ConsoleLog::Writer log;
        log.open(ConsoleLog::folder());
        log.write(QStringLiteral("secret\n"));
        touch(ConsoleLog::folder() + QStringLiteral("/rapport.txt"));
        touch(data + QStringLiteral("/profiles/photo.png"));
        touch(cache + QStringLiteral("/companion/library.json"));
        touch(SettingsBackup::path());
        SystemStatus sys;
        sys.eraseUserFiles();
        sys.eraseUserFiles();
        QVERIFY(!QFile::exists(SettingsBackup::path()));                // elle rendrait les réglages au prochain démarrage
        log.write(QStringLiteral("suite\n"));
        QCOMPARE(QDir(data).entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList { QStringLiteral("journaux") });
        QVERIFY(QDir(cache).isEmpty());
        const QStringList logs = QDir(ConsoleLog::folder()).entryList(QDir::Files);
        QCOMPARE(logs.size(), 1);
        QFile file(ConsoleLog::folder() + QLatin1Char('/') + logs[0]);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray text = file.readAll();
        QVERIFY(text.endsWith("suite\n") && !text.contains("secret"));
    }

    // Sans D-Bus : les listes seulement.
    void wifiForgetsOnlyAddedNetworks()
    {
        const QString added = QStringLiteral("WifiSetup/added"), toForget = QStringLiteral("WifiSetup/toForget");
        NMSettings existing;
        existing[QStringLiteral("connection")] = QVariantMap { { QStringLiteral("uuid"), QStringLiteral("a-l-utilisateur") } };
        existing[QStringLiteral("802-11-wireless")] = QVariantMap { { QStringLiteral("ssid"), QByteArray("Maison") } };
        QVERIFY(WifiSetup::applyUpdatedPassword(&existing, "Maison", QStringLiteral("wpa-psk"), QStringLiteral("secret123")));
        QCOMPARE(existing[QStringLiteral("connection")][QStringLiteral("uuid")].toString(), QStringLiteral("a-l-utilisateur"));
        QVERIFY(!QSettings().contains(added));

        NMSettings fresh;
        fresh[QStringLiteral("connection")] = QVariantMap { { QStringLiteral("id"), QStringLiteral("Maison") } };
        const QString first = WifiSetup::noteAdded(&fresh);
        QCOMPARE(fresh[QStringLiteral("connection")][QStringLiteral("uuid")].toString(), first);
        QCOMPARE(fresh[QStringLiteral("connection")][QStringLiteral("id")].toString(), QStringLiteral("Maison"));
        const QString second = WifiSetup::noteAdded(&fresh);
        QVERIFY(first != second && !QUuid(second).isNull());
        QCOMPARE(QSettings().value(added).toStringList(), QStringList({ first, second }));

        WifiSetup wifi;
        wifi.forgetAdded();
        wifi.forgetAdded();                                 // deux fois : rien de perdu ni de répété
        QVERIFY(!QSettings().contains(added));
        QCOMPARE(QSettings().value(toForget).toStringList(), QStringList({ first, second }));
        const QString third = WifiSetup::noteAdded(&fresh); // ajouté depuis la remise à zéro : gardé
        WifiSetup::dropForgotten(first);
        QCOMPARE(QSettings().value(toForget).toStringList(), QStringList { second });
        QCOMPARE(QSettings().value(added).toStringList(), QStringList { third });
        QSettings().clear();
    }

    void batteryMissingRateNotTreatedAsOne()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString bat = root.filePath(QStringLiteral("BAT0"));
        QVERIFY(QDir().mkpath(bat));
        writeSysFile(bat, QStringLiteral("type"), QStringLiteral("Battery"));
        writeSysFile(bat, QStringLiteral("capacity"), QStringLiteral("80"));
        writeSysFile(bat, QStringLiteral("status"), QStringLiteral("Discharging"));
        writeSysFile(bat, QStringLiteral("energy_now"), QStringLiteral("40000000"));
        writeSysFile(bat, QStringLiteral("energy_full"), QStringLiteral("50000000"));
        // power_now absent !

        bool charging = true;
        QVariantMap details;
        const int pct = SystemStatus::readBattery(root.path(), &charging, &details);
        QCOMPARE(pct, 80);
        QCOMPARE(charging, false);
        QCOMPARE(details.value(QStringLiteral("watts")).toDouble(), -1.0);
        QCOMPARE(details.value(QStringLiteral("minutes")).toInt(), -1);
    }

    void batteryPresentZeroAndOutOfRangeCapacity()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());

        // BAT0 explicitement absente (present=0) avec capacity=0 -> ignorée
        const QString bat0 = root.filePath(QStringLiteral("BAT0"));
        QVERIFY(QDir().mkpath(bat0));
        writeSysFile(bat0, QStringLiteral("type"), QStringLiteral("Battery"));
        writeSysFile(bat0, QStringLiteral("present"), QStringLiteral("0"));
        writeSysFile(bat0, QStringLiteral("capacity"), QStringLiteral("0"));
        writeSysFile(bat0, QStringLiteral("status"), QStringLiteral("Unknown"));

        // BAT1 hors plage (-5) -> ignorée
        const QString bat1 = root.filePath(QStringLiteral("BAT1"));
        QVERIFY(QDir().mkpath(bat1));
        writeSysFile(bat1, QStringLiteral("type"), QStringLiteral("Battery"));
        writeSysFile(bat1, QStringLiteral("capacity"), QStringLiteral("-5"));
        writeSysFile(bat1, QStringLiteral("status"), QStringLiteral("Discharging"));

        bool charging = false;
        QVariantMap details;
        QCOMPARE(SystemStatus::readBattery(root.path(), &charging, &details), -1);

        // BAT2 sans fichier present, avec courant négatif en décharge -> valide
        const QString bat2 = root.filePath(QStringLiteral("BAT2"));
        QVERIFY(QDir().mkpath(bat2));
        writeSysFile(bat2, QStringLiteral("type"), QStringLiteral("Battery"));
        writeSysFile(bat2, QStringLiteral("capacity"), QStringLiteral("65"));
        writeSysFile(bat2, QStringLiteral("status"), QStringLiteral("Discharging"));
        writeSysFile(bat2, QStringLiteral("energy_now"), QStringLiteral("30000000"));
        writeSysFile(bat2, QStringLiteral("power_now"), QStringLiteral("-15000000"));
        QCOMPARE(SystemStatus::readBattery(root.path(), &charging, &details), 65);
        QCOMPARE(details.value(QStringLiteral("watts")).toDouble(), 15.0);
        QCOMPARE(details.value(QStringLiteral("minutes")).toInt(), 120);
    }

    void brightnessFloorAndValidation()
    {
        // Plancher brut >= 1 même avec faible résolution (max = 9, 5 % -> 0.45 -> 1, jamais 0)
        QCOMPARE(SystemStatus::rawBrightnessForPercent(5, 9), 1);
        QCOMPARE(SystemStatus::rawBrightnessForPercent(0, 9), 1);
        QCOMPARE(SystemStatus::rawBrightnessForPercent(100, 9), 9);
        QCOMPARE(SystemStatus::rawBrightnessForPercent(50, 0), -1);
        QCOMPARE(SystemStatus::rawBrightnessForPercent(50, -3), -1);
        // Pas de débordement d'entier sur max * percent
        QCOMPARE(SystemStatus::rawBrightnessForPercent(50, 100000000), 50000000);

        QTemporaryDir root;
        QVERIFY(root.isValid());
        // brightness illisible ou absent -> -1 (pas 0 %)
        writeSysFile(root.path(), QStringLiteral("max_brightness"), QStringLiteral("100"));
        QCOMPARE(SystemStatus::readBrightnessPercent(root.path()), -1);
        writeSysFile(root.path(), QStringLiteral("brightness"), QStringLiteral("bad"));
        QCOMPARE(SystemStatus::readBrightnessPercent(root.path()), -1);
        writeSysFile(root.path(), QStringLiteral("brightness"), QStringLiteral("50"));
        QCOMPARE(SystemStatus::readBrightnessPercent(root.path()), 50);
    }

    // Mixeur (docs/design/mixer/SPEC.md §1) : couper le son de la console ; le monter le rétablit.
    void muteAndRaiseToUnmute()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString logFile = dir.filePath(QStringLiteral("log"));
        const QString script = dir.filePath(QStringLiteral("wpctl.sh"));
        writeSysFile(dir.path(), QStringLiteral("vol"), QStringLiteral("0.50"));
        writeSysFile(dir.path(), QStringLiteral("mute"), QStringLiteral("1"));
        {
            QFile f(script);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(QStringLiteral(
                "#!/bin/sh\n"
                "cd \"%1\"\n"
                "echo \"$1:$3\" >> log\n"
                "case \"$1\" in\n"
                "  get-volume) m=''; [ \"$(cat mute)\" = 1 ] && m=' [MUTED]'; printf 'Volume: %s%s\\n' \"$(cat vol)\" \"$m\" ;;\n"
                "  set-volume) printf '%s\\n' \"$3\" > vol ;;\n"
                "  set-mute) printf '%s\\n' \"$3\" > mute ;;\n"
                "  *) exit 1 ;;\n"
                "esac\n").arg(dir.path()).toUtf8());
            QVERIFY(f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
        }
        auto file = [&](const char* name) {
            QFile f(dir.filePath(QString::fromLatin1(name)));
            return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
        };

        SystemStatus sys;
        sys.setWpctlProgram(script, 1000);
        sys.readVolume();
        QTRY_COMPARE_WITH_TIMEOUT(sys.volume(), 50, 2000);
        QVERIFY(sys.muted());

        sys.setMuted(false);                       // l'écran change tout de suite
        QVERIFY(!sys.muted());
        QTRY_COMPARE_WITH_TIMEOUT(file("mute"), QStringLiteral("0"), 2000);
        QTest::qWait(200);
        QVERIFY(!sys.muted());                     // la relecture le confirme

        sys.setMuted(true);
        sys.setVolume(45);                         // baisser : reste coupé
        QVERIFY(sys.muted());
        QTRY_COMPARE_WITH_TIMEOUT(file("vol"), QStringLiteral("0.45"), 2000);
        QTRY_COMPARE_WITH_TIMEOUT(file("mute"), QStringLiteral("1"), 2000);
        QTest::qWait(200);
        QVERIFY(sys.muted());

        sys.setVolume(55);                         // monter : rétabli
        QVERIFY(!sys.muted());
        QTRY_COMPARE_WITH_TIMEOUT(file("mute"), QStringLiteral("0"), 2000);
        QCOMPARE(file("vol"), QStringLiteral("0.55"));
        QTest::qWait(200);
        QCOMPARE(sys.volume(), 55);
        QVERIFY(!sys.muted());
        const QStringList lines = file("log").split('\n');
        QCOMPARE(lines.mid(lines.indexOf(QStringLiteral("set-volume:0.55"))).mid(0, 2),
                 (QStringList{ QStringLiteral("set-volume:0.55"), QStringLiteral("set-mute:0") }));
    }

    void volumeSingleFlightTimeoutAndCoalesce()
    {
        QCOMPARE(SystemStatus::parseWpctlVolume("Volume: 0.55\n"), 55);
        QCOMPARE(SystemStatus::parseWpctlVolume("Volume: 0.00 [MUTED]\n"), 0);
        QCOMPARE(SystemStatus::parseWpctlVolume("Volume: 1.50\n"), 100);
        QCOMPARE(SystemStatus::parseWpctlVolume("Volume: 999999999999999999999\n"), 100);
        QCOMPARE(SystemStatus::parseWpctlVolume("invalid"), -1);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString stateFile = dir.filePath(QStringLiteral("vol"));
        const QString logFile = dir.filePath(QStringLiteral("log"));
        const QString failFlag = dir.filePath(QStringLiteral("fail"));
        const QString hangFlag = dir.filePath(QStringLiteral("hang"));
        const QString script = dir.filePath(QStringLiteral("wpctl.sh"));
        writeSysFile(dir.path(), QStringLiteral("vol"), QStringLiteral("0.50"));
        {
            QFile f(script);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            const QByteArray body = QStringLiteral(
                "#!/bin/sh\n"
                "echo \"$1:$3\" >> \"%1\"\n"
                "if [ -f \"%2\" ]; then sleep 2; exit 0; fi\n"
                "if [ \"$1\" = \"get-volume\" ]; then\n"
                "  printf 'Volume: %s\\n' \"$(cat \"%3\")\"\n"
                "  exit 0\n"
                "fi\n"
                "if [ \"$1\" = \"set-volume\" ]; then\n"
                "  sleep 0.05\n"
                "  if [ -f \"%4\" ]; then exit 1; fi\n"
                "  printf '%s\\n' \"$3\" > \"%3\"\n"
                "  exit 0\n"
                "fi\n"
                "exit 1\n"
            ).arg(logFile, hangFlag, stateFile, failFlag).toUtf8();
            f.write(body);
            QVERIFY(f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
        }

        SystemStatus sys;
        sys.setWpctlProgram(script, 150);

        // 1) Deux readVolume() simultanés ne lancent qu'une seule commande.
        sys.readVolume();
        sys.readVolume();
        QTRY_COMPARE_WITH_TIMEOUT(sys.volume(), 50, 1000);
        {
            QFile lf(logFile);
            QVERIFY(lf.open(QIODevice::ReadOnly));
            QCOMPARE(QString::fromUtf8(lf.readAll()).split('\n', Qt::SkipEmptyParts).count(), 1);
        }

        // 2) Rafale de setVolume() : les pas intermédiaires fusionnent vers le dernier.
        sys.setVolume(30);
        sys.setVolume(40);
        sys.setVolume(65);
        QCOMPARE(sys.volume(), 65);
        QTest::qWait(250);
        QCOMPARE(sys.volume(), 65);
        {
            QFile sf(stateFile);
            QVERIFY(sf.open(QIODevice::ReadOnly));
            QCOMPARE(QString::fromUtf8(sf.readAll()).trimmed(), QStringLiteral("0.65"));
            QFile lf(logFile);
            QVERIFY(lf.open(QIODevice::ReadOnly));
            const QStringList lines = QString::fromUtf8(lf.readAll()).split('\n', Qt::SkipEmptyParts);
            QVERIFY(!lines.contains(QStringLiteral("set-volume:0.4")));
        }

        // 3) Échec de setVolume() : la relecture rétablit la vraie valeur (65 %).
        writeSysFile(dir.path(), QStringLiteral("fail"), QStringLiteral("1"));
        sys.setVolume(90);
        QTRY_COMPARE_WITH_TIMEOUT(sys.volume(), 65, 1000);
        QFile::remove(failFlag);

        // 4) Timeout de readVolume() : le processus bloqué est tué sans bloquer ni écraser le volume.
        writeSysFile(dir.path(), QStringLiteral("hang"), QStringLiteral("1"));
        sys.readVolume();
        QTest::qWait(250);
        QCOMPARE(sys.volume(), 65);
        QFile::remove(hangFlag);
    }

    void probeHostSwitchDiscardsPreviousSocket()
    {
        // Hôte A : écoute et accepte lentement (ou ne répond qu'après qu'on ait basculé sur B)
        QTcpServer serverA;
        QVERIFY(serverA.listen(QHostAddress::LocalHost, 0));

        // Hôte B : aucun serveur à l'écoute (port fermé obtenu après close)
        QTcpServer closedB;
        QVERIFY(closedB.listen(QHostAddress::LocalHost, 0));
        const quint16 deadPort = closedB.serverPort();
        closedB.close();

        const auto compAPtr = QSharedPointer<NvComputer>::create();
        NvComputer& compA = *compAPtr;
        compA.name = QStringLiteral("PC-A");
        compA.activeAddress = NvAddress(QStringLiteral("127.0.0.1"), serverA.serverPort());

        const auto compBPtr = QSharedPointer<NvComputer>::create();
        NvComputer& compB = *compBPtr;
        compB.name = QStringLiteral("PC-B");
        compB.activeAddress = NvAddress(QStringLiteral("127.0.0.1"), deadPort);

        ComputerManager mgr;
        mgr.m_computers = { compAPtr, compBPtr };

        SystemStatus sys;
        // Pour que A ne soit pas déjà fini avant le switch, on lance A puis tout de suite B
        // avant de laisser la boucle d'événements tourner.
        sys.probeHost(&mgr, QStringLiteral("PC-A"));
        sys.probeHost(&mgr, QStringLiteral("PC-B"));
        QTest::qWait(150);
        QCOMPARE(sys.latencyMs(), -1);
    }

    void probeExpiresAfterRepeatedFailures()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));

        const auto compPtr = QSharedPointer<NvComputer>::create();
        NvComputer& comp = *compPtr;
        comp.name = QStringLiteral("PC");
        comp.activeAddress = NvAddress(QStringLiteral("127.0.0.1"), server.serverPort());

        ComputerManager mgr;
        mgr.m_computers = { compPtr };

        SystemStatus sys;
        sys.probeHost(&mgr, QStringLiteral("PC"));
        QTRY_VERIFY_WITH_TIMEOUT(sys.latencyMs() >= 0, 1000);
        const int initialLatency = sys.latencyMs();

        // Fermer le serveur : 1 ou 2 échecs ne masquent pas l'indicateur, 3 l'expirent.
        server.close();
        QMetaObject::invokeMethod(&sys, "probe");
        QTest::qWait(100);
        QCOMPARE(sys.latencyMs(), initialLatency);

        QMetaObject::invokeMethod(&sys, "probe");
        QTest::qWait(100);
        QCOMPARE(sys.latencyMs(), initialLatency);

        QMetaObject::invokeMethod(&sys, "probe");
        QTRY_COMPARE_WITH_TIMEOUT(sys.latencyMs(), -1, 1000);
        QCOMPARE(sys.jitterMs(), -1);
    }

    void unavailablePowerActionEmitsPowerFailed()
    {
        SystemStatus sys;
        QSignalSpy failedSpy(&sys, &SystemStatus::powerFailed);
        sys.power(QStringLiteral("poweroff"));
        QCOMPARE(failedSpy.count(), 1);
        QCOMPARE(failedSpy.at(0).at(0).toString(), QStringLiteral("poweroff"));
    }

    // Roulette : un tour horaire au stick droit = 12 crans, antihoraire = -12 ; un stick à peine
    // poussé ou qui tremble ne compte rien ; relâché puis repris ailleurs, pas de saut.
    void stickWheelCountsThirtyDegreeSteps()
    {
        auto feedArc = [](StickWheel& w, double from, double to, double r = 30000) {
            int sum = 0;
            const double step = to > from ? 10 : -10;
            for (double d = from; step > 0 ? d <= to : d >= to; d += step) {
                sum += w.feed(int(r * std::cos(d * M_PI / 180)), int(r * std::sin(d * M_PI / 180)));
            }
            return sum;
        };
        StickWheel w;
        QCOMPARE(feedArc(w, 0, 360), 12);
        w.feed(0, 0);                                   // relâché
        QCOMPARE(feedArc(w, 0, -360), -12);
        w.feed(0, 0);
        QCOMPARE(feedArc(w, 180, 540), 12);             // repris à gauche : pas de demi-tour compté
        w.feed(0, 0);
        QCOMPARE(feedArc(w, 0, 360, 15000), 0);         // à peine poussé
        for (int i = 0; i < 10; i++) {                  // il tremble autour d'une direction
            QCOMPARE(feedArc(w, -10, 10), 0);
            QCOMPARE(feedArc(w, 10, -10), 0);
        }
    }

    // Manette au stick bloqué (axes au minimum dès sa connexion) : sa navigation synthétique est
    // avalée, pas le vrai clavier ni une autre manette qui pousse ; passée au centre ou retirée, plus rien.
    void stuckStickSwallowsSyntheticNavigation()
    {
        using P = StuckSticks::Pad;
        const P stuck { 7, -32767, -32767, 0 };
        StuckSticks s;
        QCOMPARE(s.feed({ stuck }), QList<int> { 7 });
        QCOMPARE(s.feed({ stuck }), QList<int> {});                         // signalée une fois
        QVERIFY(s.swallow({ stuck }, StuckSticks::Up, true, false));       // Haut synthétique
        QVERIFY(s.swallow({ stuck }, StuckSticks::Up, false, false));      // et son relâchement
        QVERIFY(!s.swallow({ stuck }, StuckSticks::Up, true, true));       // vrai clavier
        QVERIFY(!s.swallow({ stuck }, StuckSticks::Up, false, true));

        // Une manette saine : pousse vers le haut (croix ou stick), ça passe ; dans un autre sens, non.
        const P sane { 8, 0, 0, 0 };
        s.feed({ stuck, sane });
        QVERIFY(!s.swallow({ stuck, { 8, 0, 0, StuckSticks::Up } }, StuckSticks::Up, true, false));
        QVERIFY(!s.swallow({ stuck, { 8, 0, 0, StuckSticks::Up } }, StuckSticks::Up, false, false));
        QVERIFY(!s.swallow({ stuck, { 8, 0, -32000, 0 } }, StuckSticks::Up, true, false));
        QVERIFY(s.swallow({ stuck, { 8, 0, 0, StuckSticks::Down } }, StuckSticks::Up, true, false));
        QVERIFY(s.swallow({ stuck, sane }, StuckSticks::Up, false, false));
        // Poussée par quelqu'un après un relevé au centre : jamais bloquée.
        QVERIFY(!s.swallow({ { 8, 0, -32000, 0 } }, StuckSticks::Up, true, false));

        // Retirée : oubliée, plus rien n'est avalé.
        s.feed({});
        QVERIFY(s.state.isEmpty());
        QVERIFY(!s.swallow({}, StuckSticks::Up, true, false));

        // Vue au centre une fois : plus jamais avalée, même poussée à fond ensuite.
        StuckSticks c;
        c.feed({ stuck });
        c.feed({ { 7, 0, 0, 0 } });
        QVERIFY(!c.swallow({ stuck }, StuckSticks::Up, true, false));
        QCOMPARE(c.feed({ stuck }), QList<int> {});
    }

    // Navigation upstream : sa minuterie (QTimer enfant) passe de 50 à 10 ms quand elle tourne,
    // et y revient après chaque redémarrage à 50 ms ; arrêtée ou déjà plus rapide, intacte.
    void navigationPollSpeedsUp()
    {
        QObject navigation;
        QVERIFY(!InputStatus::speedUpNavigation(nullptr));
        QVERIFY(!InputStatus::speedUpNavigation(&navigation));      // pas de minuterie : journal
        QTimer* timer = new QTimer(&navigation);
        timer->setInterval(50);
        QVERIFY(InputStatus::speedUpNavigation(&navigation));
        QCOMPARE(timer->interval(), 50);                            // arrêtée (flux en cours)
        timer->start(50);
        InputStatus::speedUpNavigation(&navigation);
        QCOMPARE(timer->interval(), 10);
        QVERIFY(timer->isActive());
        timer->stop();
        timer->start(50);                                           // focus repris
        InputStatus::speedUpNavigation(&navigation);
        QCOMPARE(timer->interval(), 10);
        timer->start(5);
        InputStatus::speedUpNavigation(&navigation);
        QCOMPARE(timer->interval(), 5);
    }

    void inputActivityThrottleMonotonic()
    {
        InputStatus input;
        QSignalSpy spy(&input, &InputStatus::activity);
        QKeyEvent ev(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);
        QCoreApplication::sendEvent(&input, &ev);
        QCOMPARE(spy.count(), 1);
        QCoreApplication::sendEvent(&input, &ev);
        QCOMPARE(spy.count(), 1);
        QTest::qWait(520);
        QCoreApplication::sendEvent(&input, &ev);
        QCOMPARE(spy.count(), 2);
    }

    void wifiDongleHotplugNotifiesAvailable()
    {
        WifiSetup wifi;
        QSignalSpy stateSpy(&wifi, &WifiSetup::stateChanged);
        QCOMPARE(wifi.available(), false);

        // Arrivée du dongle alors que la console reste hors ligne (online=false, current="")
        wifi.applyStateSnapshot(QStringLiteral("/org/freedesktop/NetworkManager/Devices/2"),
                                false, QByteArray(), true);
        QCOMPARE(wifi.available(), true);
        QCOMPARE(stateSpy.count(), 1);

        // Erreur D-Bus ponctuelle (deviceKnown=false) : ne pas perdre l'adaptateur
        wifi.applyStateSnapshot(QString(), false, QByteArray(), false);
        QCOMPARE(wifi.available(), true);
        QCOMPARE(stateSpy.count(), 1);

        // Retrait effectif du dongle (deviceKnown=true, newDevice="")
        wifi.applyStateSnapshot(QString(), false, QByteArray(), true);
        QCOMPARE(wifi.available(), false);
        QCOMPARE(stateSpy.count(), 2);
    }

    void wifiNonUtf8SsidPreservedAndProfileUpdated()
    {
        const QByteArray rawLatin1("Caf\xe9", 4);
        const QByteArray rawReplacement = QString::fromUtf8(rawLatin1).toUtf8();
        QVERIFY(rawLatin1 != rawReplacement);

        const QString id1 = WifiSetup::networkIdFor(rawLatin1, true, QStringLiteral("wpa-psk"));
        const QString id2 = WifiSetup::networkIdFor(rawReplacement, true, QStringLiteral("wpa-psk"));
        QVERIFY(id1 != id2);

        const QList<WifiSetup::NetworkEntry> entries {
            { id1, rawLatin1, QString::fromUtf8(rawLatin1), 80, 5180, true, QStringLiteral("wpa-psk") },
            { id2, rawReplacement, QString::fromUtf8(rawReplacement), 40, 2412, true, QStringLiteral("wpa-psk") },
        };

        QByteArray outRaw;
        QString outDisp, outKm;
        bool outSec = false, outListed = false;
        QVERIFY(WifiSetup::resolveTarget(entries, id1, &outRaw, &outDisp, &outKm, &outSec, &outListed));
        QCOMPARE(outRaw, rawLatin1);
        QVERIFY(outListed);

        // Un seul réseau non UTF-8 (appel QML par displaySsid) retrouve aussi les octets bruts.
        const QList<WifiSetup::NetworkEntry> single { entries.first() };
        QVERIFY(WifiSetup::resolveTarget(single, QString::fromUtf8(rawLatin1),
                                         &outRaw, &outDisp, &outKm, &outSec, &outListed));
        QCOMPARE(outRaw, rawLatin1);

        // SEC-C-16 : sélectionne le profil PSK correspondant (ignore 802.1x) et met à jour en place.
        const QList<WifiSetup::KnownProfile> profiles {
            { QStringLiteral("/conn/corp"), rawLatin1, QStringLiteral("wpa-eap"), true },
            { QStringLiteral("/conn/psk"), rawLatin1, QStringLiteral("wpa-psk"), true },
            { QStringLiteral("/conn/other"), rawReplacement, QStringLiteral("wpa-psk"), true },
        };
        QCOMPARE(WifiSetup::selectKnownProfile(profiles, rawLatin1, true, QStringLiteral("wpa-psk")),
                 QStringLiteral("/conn/psk"));

        NMSettings pskSettings;
        pskSettings[QStringLiteral("802-11-wireless")] = QVariantMap { { QStringLiteral("ssid"), rawLatin1 } };
        pskSettings[QStringLiteral("802-11-wireless-security")] = QVariantMap { { QStringLiteral("key-mgmt"), QStringLiteral("wpa-psk") } };
        QVERIFY(WifiSetup::applyUpdatedPassword(&pskSettings, rawLatin1, QStringLiteral("wpa-psk"), QStringLiteral("secret123")));
        QCOMPARE(pskSettings[QStringLiteral("802-11-wireless-security")][QStringLiteral("psk")].toString(),
                 QStringLiteral("secret123"));

        NMSettings eapSettings;
        eapSettings[QStringLiteral("802-11-wireless")] = QVariantMap { { QStringLiteral("ssid"), rawLatin1 } };
        eapSettings[QStringLiteral("802-11-wireless-security")] = QVariantMap { { QStringLiteral("key-mgmt"), QStringLiteral("wpa-eap") } };
        QVERIFY(!WifiSetup::applyUpdatedPassword(&eapSettings, rawLatin1, QStringLiteral("wpa-psk"), QStringLiteral("secret123")));
    }

    void refreshRateTracksPrimaryScreen()
    {
        QScreen* screen = QGuiApplication::primaryScreen();
        QVERIFY(screen != nullptr);

        SystemStatus sys;
        QCOMPARE(sys.property("refreshRate").toReal(), screen->refreshRate());

        QSignalSpy spy(&sys, SIGNAL(refreshRateChanged()));
        QVERIFY(spy.isValid());
        emit screen->refreshRateChanged(50.0);
        QCOMPARE(sys.property("refreshRate").toReal(), 50.0);
        QCOMPARE(spy.count(), 1);

        emit qGuiApp->primaryScreenChanged(nullptr);
        QCOMPARE(sys.property("refreshRate").toReal(), 0.0);
        QCOMPARE(spy.count(), 2);

        emit qGuiApp->primaryScreenChanged(screen);
        QCOMPARE(sys.property("refreshRate").toReal(), screen->refreshRate());
        QCOMPARE(spy.count(), 3);
    }

    void volumeReadCancelledBySetNeverOverlaps()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString stateFile = dir.filePath(QStringLiteral("vol"));
        const QString lockFile = dir.filePath(QStringLiteral("wpctl.lock"));
        const QString overlapFile = dir.filePath(QStringLiteral("overlap"));
        const QString slowFlag = dir.filePath(QStringLiteral("slow"));
        const QString readStarted = dir.filePath(QStringLiteral("read_started"));
        const QString script = dir.filePath(QStringLiteral("wpctl.sh"));
        writeSysFile(dir.path(), QStringLiteral("vol"), QStringLiteral("0.50"));
        {
            QFile f(script);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            const QByteArray body = QStringLiteral(
                "#!/bin/sh\n"
                "exec 9>\"%1\"\n"
                "if ! flock -n 9; then echo overlap >> \"%2\"; exit 1; fi\n"
                "if [ \"$1\" = \"get-volume\" ]; then\n"
                "  if [ -f \"%3\" ] && [ ! -f \"%4\" ]; then : > \"%4\"; sleep 0.5 9>&-; fi\n"
                "  printf 'Volume: %s\\n' \"$(cat \"%5\")\"\n"
                "  exit 0\n"
                "fi\n"
                "if [ \"$1\" = \"set-volume\" ]; then\n"
                "  printf '%s\\n' \"$3\" > \"%5\"\n"
                "  exit 0\n"
                "fi\n"
                "exit 1\n"
            ).arg(lockFile, overlapFile, slowFlag, readStarted, stateFile).toUtf8();
            f.write(body);
            QVERIFY(f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
        }

        SystemStatus sys;
        sys.setWpctlProgram(script, 1500);
        sys.readVolume();
        QTRY_COMPARE_WITH_TIMEOUT(sys.volume(), 50, 1000);

        writeSysFile(dir.path(), QStringLiteral("slow"), QStringLiteral("1"));
        sys.readVolume();
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(readStarted), 1000);

        sys.setVolume(75);
        // (deux wpctl à la fois : le second ne prend pas le verrou et écrit `overlap`, vérifié en fin)
        QTRY_VERIFY_WITH_TIMEOUT([&] {
            QFile sf(stateFile);
            return sf.open(QIODevice::ReadOnly) && QString::fromUtf8(sf.readAll()).trimmed() == QLatin1String("0.75");
        }(), 1500);
        QCOMPARE(sys.volume(), 75);
        QVERIFY(!QFile::exists(overlapFile));
    }

    void probeExpiresWhenAddressDisappears()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));

        const auto compPtr = QSharedPointer<NvComputer>::create();
        NvComputer& comp = *compPtr;
        comp.name = QStringLiteral("PC");
        comp.activeAddress = NvAddress(QStringLiteral("127.0.0.1"), server.serverPort());

        ComputerManager mgr;
        mgr.m_computers = { compPtr };

        SystemStatus sys;
        sys.probeHost(&mgr, QStringLiteral("PC"));
        QTRY_VERIFY_WITH_TIMEOUT(sys.latencyMs() >= 0, 1000);
        QMetaObject::invokeMethod(&sys, "probe");
        QTRY_VERIFY_WITH_TIMEOUT(sys.jitterMs() >= 0, 1000);
        const int initialLatency = sys.latencyMs();

        // L'adresse disparaît : 1 ou 2 sondes sans adresse gardent la mesure, 3 l'expirent.
        comp.activeAddress = NvAddress();
        QMetaObject::invokeMethod(&sys, "probe");
        QCOMPARE(sys.latencyMs(), initialLatency);
        QMetaObject::invokeMethod(&sys, "probe");
        QCOMPARE(sys.latencyMs(), initialLatency);
        QMetaObject::invokeMethod(&sys, "probe");
        QCOMPARE(sys.latencyMs(), -1);
        QCOMPARE(sys.jitterMs(), -1);
    }

    // 13b64686 : wpctl expire puis met plus de 100 ms à se terminer une fois tué. La commande
    // suivante attend sa fin effective : jamais deux wpctl en même temps (verrou du faux wpctl).
    void volumeTimeoutWaitsForTheKilledCommand()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString stateFile = dir.filePath(QStringLiteral("vol"));
        const QString lockFile = dir.filePath(QStringLiteral("wpctl.lock"));
        const QString overlapFile = dir.filePath(QStringLiteral("overlap"));
        const QString hangRead = dir.filePath(QStringLiteral("hang_read"));
        const QString hangWrite = dir.filePath(QStringLiteral("hang_write"));
        const QString started = dir.filePath(QStringLiteral("started"));
        const QString script = dir.filePath(QStringLiteral("wpctl.sh"));
        writeSysFile(dir.path(), QStringLiteral("vol"), QStringLiteral("0.50"));
        {
            QFile f(script);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            // Bloqué : attend (sans tenir le verrou dans le sleep) ; SIGTERM : encore 300 ms
            // avec le verrou, puis fin.
            const QByteArray body = QStringLiteral(
                "#!/bin/sh\n"
                "exec 9>\"%1\"\n"
                "if ! flock -n 9; then echo \"overlap $1\" >> \"%2\"; exit 1; fi\n"
                "hang() { : > \"%3\"; trap 'kill $! 2>/dev/null; sleep 0.3 ; exit 1' TERM; sleep 5 9>&- & wait $!; }\n"
                "if [ \"$1\" = \"get-volume\" ]; then\n"
                "  if [ -f \"%4\" ]; then rm -f \"%4\"; hang; fi\n"
                "  printf 'Volume: %s\\n' \"$(cat \"%6\")\"\n"
                "  exit 0\n"
                "fi\n"
                "if [ \"$1\" = \"set-volume\" ]; then\n"
                "  if [ -f \"%5\" ]; then rm -f \"%5\"; hang; fi\n"
                "  printf '%s\\n' \"$3\" > \"%6\"\n"
                "  exit 0\n"
                "fi\n"
                "exit 1\n"
            ).arg(lockFile, overlapFile, started, hangRead, hangWrite, stateFile).toUtf8();
            f.write(body);
            QVERIFY(f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
        }

        SystemStatus sys;
        sys.setWpctlProgram(script, 150);
        sys.readVolume();
        QTRY_COMPARE_WITH_TIMEOUT(sys.volume(), 50, 1000);
        g_softKill = true;

        // Lecture bloquée, un volume demandé entre-temps : l'écriture attend la fin de la lecture.
        writeSysFile(dir.path(), QStringLiteral("hang_read"), QStringLiteral("1"));
        sys.readVolume();
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(started), 1000);
        QFile::remove(started);
        sys.setVolume(75);
        QTRY_VERIFY_WITH_TIMEOUT([&] {
            QFile sf(stateFile);
            return sf.open(QIODevice::ReadOnly) && QString::fromUtf8(sf.readAll()).trimmed() == QLatin1String("0.75");
        }(), 2000);
        QVERIFY2(!QFile::exists(overlapFile), "wpctl lancé avant la fin de la lecture expirée");

        // Écriture bloquée : la relecture qui suit le délai attend la fin de l'écriture.
        QTest::qWait(100);
        writeSysFile(dir.path(), QStringLiteral("hang_write"), QStringLiteral("1"));
        sys.setVolume(30);
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(started), 1000);
        QTest::qWait(700);
        g_softKill = false;
        QVERIFY2(!QFile::exists(overlapFile), "wpctl lancé avant la fin de l'écriture expirée");
        QCOMPARE(sys.volume(), 75);     // relu après l'écriture avortée
    }

    // CPP-04 : pendant le flux, le fil principal fait tourner la boucle SDL de Moonlight et Qt n'y
    // traite plus aucun événement. Le volume réglé dans le menu en jeu (pas à pas sur ce fil, ou
    // répétition tenue depuis le minuteur SDL) arrive quand même jusqu'au dernier pas.
    void volumeAppliedWhileTheMainLoopIsSuspended()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString stateFile = dir.filePath(QStringLiteral("vol"));
        const QString script = dir.filePath(QStringLiteral("wpctl.sh"));
        writeSysFile(dir.path(), QStringLiteral("vol"), QStringLiteral("0.50"));
        {
            QFile f(script);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(QStringLiteral(
                "#!/bin/sh\n"
                "if [ \"$1\" = \"get-volume\" ]; then printf 'Volume: %s\\n' \"$(cat \"%1\")\"; exit 0; fi\n"
                "if [ \"$1\" = \"set-volume\" ]; then sleep 0.05; printf '%s\\n' \"$3\" > \"%1\"; exit 0; fi\n"
                "if [ \"$1\" = \"set-mute\" ]; then printf '%s\\n' \"$3\" > \"%1.mute\"; exit 0; fi\n"
                "exit 1\n").arg(stateFile).toUtf8());
            QVERIFY(f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
        }
        SystemStatus sys;
        sys.setWpctlProgram(script, 1000);
        sys.readVolume();
        QTRY_COMPARE_WITH_TIMEOUT(sys.volume(), 50, 1000);

        // Le flux : à partir d'ici, plus aucun événement traité sur ce fil.
        auto state = [&] {
            QFile sf(stateFile);
            return sf.open(QIODevice::ReadOnly) ? QString::fromUtf8(sf.readAll()).trimmed() : QString();
        };
        sys.setVolume(55);                                  // pas à pas, depuis la boucle SDL
        sys.setVolume(60);
        std::thread timer([&] { sys.setVolume(65); });      // répétition tenue, fil du minuteur SDL
        timer.join();
        QString applied;
        for (int i = 0; i < 40 && (applied = state()) != QLatin1String("0.65"); i++) {
            QThread::msleep(50);
        }
        QCOMPARE(applied, QStringLiteral("0.65"));
        QCOMPARE(sys.volume(), 65);
        sys.setMuted(true);                                 // la coupure de la tuile Volume aussi
        for (int i = 0; i < 40 && !QFile::exists(stateFile + QStringLiteral(".mute")); i++) {
            QThread::msleep(50);
        }
        QVERIFY(QFile::exists(stateFile + QStringLiteral(".mute")));
    }
};

QTEST_MAIN(TstSystem)
#include "tst_system.moc"
