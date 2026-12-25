// Journal de la console et rapport de dépannage (scripts/dev/test-backend.sh supportreport).
#include <QtTest>
#include <atomic>
#include <thread>
#include "consolelog.h"
#include "supportreport.h"

class TestSupportReport : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName("CocoTest");
        QCoreApplication::setApplicationName("SupportReport");
        QDir(ConsoleLog::folder()).removeRecursively();
    }

    // Plein, il passe à un fichier neuf : ce qui précède un plantage est toujours gardé.
    void journal()
    {
        QTemporaryDir dir;
        ConsoleLog::Writer log;
        log.write("avant l'ouverture\n");
        log.open(dir.path(), 200);
        for (int i = 0; i < 200; i++) {
            log.write(QStringLiteral("ligne %1\n").arg(i));
            if (i % 10 == 0) QTest::qWait(2);               // (un nom par milliseconde)
        }
        const QStringList files = QDir(dir.path()).entryList(QDir::Files, QDir::Name);
        QCOMPARE(files.size(), ConsoleLog::Writer::KEPT);
        QString all;
        for (const QString& name : files) {
            QFile file(QDir(dir.path()).filePath(name));
            QVERIFY(file.open(QIODevice::ReadOnly) && file.size() < 300);
            QCOMPARE(file.permissions() & (QFile::ReadGroup | QFile::ReadOther), QFile::Permissions());
            const QString text = QString::fromUtf8(file.readAll());
            QVERIFY(text.startsWith("CocoOS " COCOOS_VERSION ", 20"));
            all += text;
        }
        QVERIFY(all.contains("ligne 199\n") && !all.contains("avant"));
    }

    // Remise à zéro : tous les fichiers du dossier partent, un journal neuf reste écrivable, pendant qu'un autre fil écrit.
    void journalEfface()
    {
        QTemporaryDir dir, elsewhere;
        QFile target(elsewhere.filePath("garde.txt"));
        QVERIFY(target.open(QIODevice::WriteOnly));
        target.close();
        QVERIFY(QFile::link(elsewhere.path(), dir.filePath("lien")));
        QVERIFY(QFile::copy(target.fileName(), dir.filePath("rapport.txt")));
        {
            ConsoleLog::Writer log;
            log.open(dir.path(), 300);                      // petit : write() passe aussi à un fichier neuf
            log.write("secret\n");
            for (int turn = 0; turn < 2; turn++) {
                std::atomic<bool> stop { false };
                std::thread writer([&] { while (!stop) log.write("en même temps\n"); });
                for (int i = 0; i < 20; i++) QVERIFY(ConsoleLog::erase());
                stop = true;
                writer.join();
                QVERIFY(ConsoleLog::erase());               // deux fois de suite
                log.write("après\n");
                const QStringList files = QDir(dir.path()).entryList(QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot);
                QCOMPARE(files.size(), 1);
                QFile file(dir.filePath(files[0]));
                QVERIFY(file.open(QIODevice::ReadOnly));
                const QByteArray text = file.readAll();
                QVERIFY(text.startsWith("CocoOS ") && text.endsWith("\naprès\n") && text.count('\n') == 2);
            }
        }
        QVERIFY(target.exists());                           // lien retiré, cible intacte
        QVERIFY(!ConsoleLog::erase());                      // plus de journal ouvert
    }

    void clean_data()
    {
        QTest::addColumn<QString>("log");
        QTest::addColumn<QString>("expected");
        // Les mêmes que HostCompanion (ReportTextTests.cs).
        QTest::newRow("windows") << R"(data: C:\Users\Jean Dupont\AppData)" << R"(data: C:\Users\…\AppData)";
        QTest::newRow("json") << R"("C:\\Users\\jean\\x.json")" << R"("C:\\Users\\…\\x.json")";
        QTest::newRow("linux") << "Found \"/home/jean/.cache/x\"" << "Found \"/home/…/.cache/x\"";
        QTest::newRow("mail") << "compte jean.dupont+jeux@exemple.fr refusé" << "compte …@… refusé";
        QTest::newRow("steam") << "vers 76561198012345678 échoué" << "vers 7656119… échoué";
        QTest::newRow("param") << "GET https://x/y?access_token=abcdef123&lang=fr" << "GET https://x/y?access_token=…&lang=fr";
        QTest::newRow("clé") << "GET https://x/y?key=ABCDEF&appid=4000" << "GET https://x/y?key=…&appid=4000";
        QTest::newRow("guillemets") << R"({"refreshToken": "s3cret, valeur", "n": 1})" << R"({"refreshToken": …, "n": 1})";
        QTest::newRow("échappé") << R"({\"access_token\":\"s3cret\",\"n\":1})" << R"({\"access_token\":…,\"n\":1})";
        QTest::newRow("coupé") << "password = \"coupé en route" << "password = …";
        QTest::newRow("en-tête") << "Authorization: Basic YWJj ZGVm" << "Authorization: …";
        QTest::newRow("bearer") << "avec Bearer abcdefgh.12345-xyz fin" << "avec Bearer … fin";
        QTest::newRow("cookie") << "Set-Cookie: steamLoginSecure=1; sessionid=abc; path=/" << "Set-Cookie: …";
        QTest::newRow("cookie nommé") << "auth_cookie=abc; n=1" << "auth_cookie= …";
        QTest::newRow("cookie json") << R"({"sessionCookie":"abc"})" << R"({"sessionCookie": …)";
        QTest::newRow("basic") << "avec Basic dXNlcjptZHA= fin" << "avec Basic … fin";
        QTest::newRow("nommé bearer") << "access_token: Bearer abc fin" << "access_token: … fin";
        QTest::newRow("basic nommé") << "Basic password=abc fin" << "Basic …… fin";
        QTest::newRow("basic, secret") << "auth=basic client_secret=abc fin" << "auth=basic …… fin";
        QTest::newRow("bearer nommé") << "Bearer access_token: abc fin" << "Bearer … … fin";
        QTest::newRow("basic, le mot") << "Basic mode on" << "Basic mode on";
        QTest::newRow("guillemet échappé") << "{\"password\":\"ab\\\"cdefgh\",\"n\":1}" << R"({"password":…,"n":1})";
        QTest::newRow("sid") << R"({"sid":"abc","inside":"gardé"})" << R"({"sid":…,"inside":"gardé"})";
        QTest::newRow("jwt") << "x%7CeyJhbGciOiJIUzI1NiJ9.a.b lu" << "x%7C… lu";
        const QString useful = "00:00:12 - Qt Info: [launch] t=8453 +12 ms : première image du flux, 192.168.1.20:47989";
        QTest::newRow("utile") << useful << useful;
    }
    void clean()
    {
        QFETCH(QString, log);
        QTEST(SupportReport::clean(log), "expected");
    }

    void tail()
    {
        QTemporaryDir dir;
        QFile file(dir.filePath("flux.csv"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("heure,debit\n1,10\n2,20\n3,30\n");
        file.close();
        QCOMPARE(SupportReport::tail(file.fileName(), 1000), QString("heure,debit\n1,10\n2,20\n3,30\n"));
        const QString cut = SupportReport::tail(file.fileName(), 8);
        QVERIFY(cut.startsWith("heure,debit\n(…") && cut.endsWith("…)\n3,30\n") && !cut.contains("2,20"));
        QVERIFY(SupportReport::tail(dir.filePath("absent"), 8).startsWith("illisible"));
    }

    void report()
    {
        ConsoleLog::Writer log;
        log.open(ConsoleLog::folder());
        log.write("00:00:01 - Qt Info: token=abcdef dans /home/jean/x\n");
        const QString path = SupportReport::write("RAPPORT DU PC\n");
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.permissions() & (QFile::ReadGroup | QFile::ReadOther), QFile::Permissions());
        const QString text = QString::fromUtf8(file.readAll());
        QVERIFY(text.contains("Version : CocoOS " COCOOS_VERSION) && text.contains("token=… dans /home/…/x"));
        QVERIFY(text.endsWith("RAPPORT DU PC\n\n") && !text.contains("jean"));
    }
};

QTEST_MAIN(TestSupportReport)
#include "tst_supportreport.moc"
