// Copie de secours des réglages (settingsbackup.h).
#include <QtTest>
#include "settingsbackup.h"

class SettingsBackupTest : public QObject
{
    Q_OBJECT
    const QString m_profiles = QStringLiteral("[{\"id\":\"p3\",\"name\":\"Zoé, l'aînée\"}]");

    static QVariant get(const char* key) { return QSettings().value(QLatin1String(key)); }
    static void set(const char* key, const QVariant& value) { QSettings().setValue(QLatin1String(key), value); }

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("CocoTest"));
        QCoreApplication::setApplicationName(QStringLiteral("SettingsBackup"));
        const QString config = qEnvironmentVariable("XDG_CONFIG_HOME");
        QVERIFY(!config.isEmpty() && QSettings().fileName().startsWith(config));    // jamais de vrais réglages
    }
    void init()
    {
        QSettings().clear();
        SettingsBackup::forget();
        set("certificate", QByteArray("-----BEGIN\nabc=\n"));
        set("uniqueid", "0123456789abcdef");
        set("hosts/size", 1);
        set("hosts/1/hostname", "PC-Salon");
        set("ConsoleUi/setupDone", true);
        set("ConsoleUi/profiles", m_profiles);
        set("ConsoleUi/favorites", "[\"Skate 3\"]");
        set("ConsoleUi/companion/token", "ancien");
    }

    void interfaceEmptied()                 // le cas vu : l'interface à ses valeurs d'origine, l'appairage gardé
    {
        QVERIFY(!SettingsBackup::refresh());
        set("ConsoleUi/setupDone", false);
        set("ConsoleUi/profiles", "[{\"id\":\"p1\"}]");
        set("ConsoleUi/favorites", "[]");
        set("ConsoleUi/companion/token", "nouveau");
        set("hosts/1/hostname", "PC-Bureau");
        QVERIFY(SettingsBackup::refresh());
        QCOMPARE(get("ConsoleUi/setupDone").toBool(), true);
        QCOMPARE(get("ConsoleUi/profiles").toString(), m_profiles);
        QCOMPARE(get("ConsoleUi/favorites").toString(), QStringLiteral("[\"Skate 3\"]"));
        QCOMPARE(get("ConsoleUi/companion/token").toString(), QStringLiteral("nouveau"));    // plus récent que la copie
        QCOMPARE(get("hosts/1/hostname").toString(), QStringLiteral("PC-Bureau"));
        QVERIFY(!SettingsBackup::refresh());                                        // une fois rendus, plus rien à faire
    }
    void fileLost()                         // fichier disparu ou vide après une coupure de courant : tout revient
    {
        SettingsBackup::refresh();
        QSettings().clear();
        QVERIFY(SettingsBackup::refresh());
        QCOMPARE(get("certificate").toByteArray(), QByteArray("-----BEGIN\nabc=\n"));
        QCOMPARE(get("uniqueid").toString(), QStringLiteral("0123456789abcdef"));
        QCOMPARE(get("hosts/1/hostname").toString(), QStringLiteral("PC-Salon"));
        QCOMPARE(get("ConsoleUi/companion/token").toString(), QStringLiteral("ancien"));
    }
    void copyFollowsTheSettings()
    {
        SettingsBackup::refresh();
        QSettings().remove(QStringLiteral("hosts"));                                // PC oublié
        set("ConsoleUi/favorites", "[]");
        SettingsBackup::refresh();
        QSettings copy(SettingsBackup::path(), QSettings::IniFormat);
        QVERIFY(!copy.contains(QStringLiteral("hosts/size")));
        QCOMPARE(copy.value(QStringLiteral("ConsoleUi/favorites")).toString(), QStringLiteral("[]"));
    }
    void nothingComesBackAfterAReset()
    {
        SettingsBackup::refresh();
        SettingsBackup::forget();
        set("ConsoleUi/setupDone", false);
        set("ConsoleUi/profiles", "[]");
        QVERIFY(!SettingsBackup::refresh());
        QCOMPARE(get("ConsoleUi/profiles").toString(), QStringLiteral("[]"));
        QVERIFY(!QFile::exists(SettingsBackup::path()));
    }
    void onlyTheOwnerReadsTheCopy()
    {
        SettingsBackup::refresh();
#ifdef Q_OS_UNIX
        QCOMPARE(QFile::permissions(SettingsBackup::path()) & (QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther),
                 QFile::Permissions());
#endif
    }
};

QTEST_GUILESS_MAIN(SettingsBackupTest)
#include "tst_settingsbackup.moc"
