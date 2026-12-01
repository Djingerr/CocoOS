#include "systemstatus.h"
#include "ambientcolor.h"
#include "inputstatus.h"
#include "wifisetup.h"
#include "streammenu.h"
#include "streampainter.h"
#include "backend/computermanager.h"

void StreamMenu::prepare(const QString&, const QStringList&, const QString&, QObject*, const QVariantMap&) {}
QString StreamMenu::takeExit() { return QString(); }
void StreamMenu::rumble(const QString&, double) {}
QImage StreamPainter::paintMicPreview(const QVariantMap&) { return QImage(); }

#include <QDir>
#include <QFile>
#include <QImage>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QThreadPool>
#include <QUrl>

namespace {

void writeSysFile(const QString& dir, const QString& name, const QString& content)
{
    QFile f(dir + QLatin1Char('/') + name);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(content.toLatin1());
    f.write("\n");
}

} // namespace

class TstSystem : public QObject
{
    Q_OBJECT

private slots:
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

        NvComputer compA;
        compA.name = QStringLiteral("PC-A");
        compA.activeAddress = NvAddress(QStringLiteral("127.0.0.1"), serverA.serverPort());

        NvComputer compB;
        compB.name = QStringLiteral("PC-B");
        compB.activeAddress = NvAddress(QStringLiteral("127.0.0.1"), deadPort);

        ComputerManager mgr;
        mgr.m_computers = { &compA, &compB };

        SystemStatus sys;
        // Pour que A ne soit pas déjà fini avant le switch, on lance A puis tout de suite B
        // avant de laisser la boucle d'événements tourner.
        sys.probeHost(&mgr, QStringLiteral("PC-A"));
        sys.probeHost(&mgr, QStringLiteral("PC-B"));
        QTest::qWait(150);
        QCOMPARE(sys.latencyMs(), -1);
    }

    void ambientColorDestructionWhileWorkingIsSafe()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString imgPath = dir.filePath(QStringLiteral("big.png"));
        QImage img(512, 512, QImage::Format_RGB32);
        img.fill(QColor(255, 80, 20));
        QVERIFY(img.save(imgPath, "PNG"));

        for (int i = 0; i < 20; i++) {
            auto* ac = new AmbientColor;
            ac->colorFor(QUrl::fromLocalFile(imgPath));
            delete ac;
            QThreadPool::globalInstance()->waitForDone(2000);
            QCoreApplication::processEvents();
        }
    }
};

QTEST_MAIN(TstSystem)
#include "tst_system.moc"
