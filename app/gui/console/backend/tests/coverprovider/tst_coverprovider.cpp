// Jaquettes réduites gardées dans le cache (coverprovider.h).
#include <QtTest>
#include <QQmlComponent>
#include <QQmlEngine>
#include "coverprovider.h"

class CoverProviderTest : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    QString m_cache;
    int m_run = 0;

    static QString id(const QString& path) { return QString::fromLatin1(QUrl::toPercentEncoding(QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded))); }
    QStringList copies() const { return QDir(m_cache).entryList(QDir::Files); }
    QString cover(const QString& name, const QColor& color, const QSize& size = QSize(600, 900), QImage::Format format = QImage::Format_RGB32)
    {
        QImage image(size, format);
        image.fill(color);
        const QString path = m_dir.filePath(name);
        image.save(path, "PNG");
        return path;
    }
    static QImage ask(CoverProvider& provider, const QString& path, const QSize& wanted = QSize(360, 0))
    {
        QSize size;
        const QImage image = provider.requestImage(id(path), &size, wanted);
        return size == image.size() ? image : QImage();
    }

private slots:
    void init() { m_cache = m_dir.filePath(QStringLiteral("cache%1").arg(m_run++)); }

    void reduitPuisRelitLaCopie()
    {
        const QString path = cover("a.png", Qt::red);
        CoverProvider provider(m_cache);
        QCOMPARE(ask(provider, path).size(), QSize(360, 540));
        QCOMPARE(copies().size(), 1);
        // La copie, repeinte ici, est bien ce qui est relu.
        QImage blue(360, 540, QImage::Format_RGB32);
        blue.fill(Qt::blue);
        QVERIFY(blue.save(m_cache + '/' + copies().first(), "PNG"));
        QCOMPARE(ask(provider, path).pixelColor(9, 9), QColor(Qt::blue));
        // Une autre taille d'écran : une autre copie.
        QCOMPARE(ask(provider, path, QSize(486, 0)).size(), QSize(486, 729));
        QCOMPARE(copies().size(), 2);
    }

    void imageRemplaceeOuCopieAbimee()
    {
        const QString path = cover("b.png", Qt::red);
        CoverProvider provider(m_cache);
        QVERIFY(!ask(provider, path).isNull());
        QFile file(m_cache + '/' + copies().first());
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));      // vide, comme après une coupure de courant
        file.close();
        QVERIFY(ask(provider, path).pixelColor(9, 9).red() > 250);
        QVERIFY(QFileInfo(file).size() > 0);
        cover("b.png", Qt::green, QSize(600, 800));
        const QImage image = ask(provider, path);
        QCOMPARE(image.size(), QSize(360, 480));
        QVERIFY(image.pixelColor(9, 9).green() > 250);
    }

    void transparenceEtPetitesImages()
    {
        CoverProvider provider(m_cache);
        const QString glass = cover("c.png", QColor(255, 0, 0, 100), QSize(600, 900), QImage::Format_ARGB32);
        ask(provider, glass);
        QCOMPARE(ask(provider, glass).pixelColor(9, 9).alpha(), 100);
        QCOMPARE(ask(provider, cover("d.png", Qt::red, QSize(130, 180))).size(), QSize(130, 180));     // jamais agrandie
    }

    void rienALire()
    {
        CoverProvider provider(m_cache);
        QVERIFY(ask(provider, m_dir.filePath("absente.png")).isNull());
        QVERIFY(provider.requestImage("http%3A%2F%2Fexemple%2Fa.png", nullptr, QSize(360, 0)).isNull());
        QFile text(m_dir.filePath("texte.png"));
        QVERIFY(text.open(QIODevice::WriteOnly) && text.write("pas une image") > 0);
        text.close();
        QVERIFY(ask(provider, text.fileName()).isNull());
        QVERIFY(copies().isEmpty());
    }

    void cacheAbsentOuRefuse()
    {
        QFile block(m_cache);                       // un fichier à la place du dossier
        QVERIFY(block.open(QIODevice::WriteOnly));
        CoverProvider provider(m_cache);
        QCOMPARE(ask(provider, cover("e.png", Qt::red)).size(), QSize(360, 540));
    }

    void plafond()
    {
        QDir().mkpath(m_cache);
        for (int i = 0; i < 10; i++) {
            QFile file(m_cache + QStringLiteral("/vieille%1").arg(i));
            QVERIFY(file.open(QIODevice::WriteOnly) && file.write(QByteArray(1000, 'x')) == 1000 && file.flush());
            QVERIFY(file.setFileTime(QDateTime::currentDateTime().addDays(i - 20), QFileDevice::FileModificationTime));
        }
        CoverProvider provider(m_cache, 8000);
        QVERIFY(!ask(provider, cover("f.png", Qt::red)).isNull());
        QVERIFY(!QFile::exists(m_cache + "/vieille3"));
        QVERIFY(QFile::exists(m_cache + "/vieille4"));      // 6 gardées : les trois quarts de 8000
    }

    // Le chemin entier, par QML : encodeURIComponent, l'adresse, et les caractères qui la cassent.
    void depuisQml()
    {
        const QString path = cover(QString::fromUtf8("é #1 100% ?&+.png"), Qt::red);
        QQmlEngine engine;
        engine.addImageProvider(QStringLiteral("jaquette"), new CoverProvider(m_cache));
        QQmlComponent component(&engine);
        component.setData("import QtQuick\nImage { property url art; asynchronous: true; sourceSize.width: 360\n"
                          "source: \"image://jaquette/\" + encodeURIComponent(art) }", QUrl());
        const QScopedPointer<QObject> image(component.createWithInitialProperties({ { "art", QUrl::fromLocalFile(path) } }));
        QVERIFY2(image, qPrintable(component.errorString()));
        QTRY_COMPARE(image->property("status").toInt(), 1);        // Image.Ready
        QCOMPARE(image->property("implicitWidth").toInt(), 360);
        QCOMPARE(image->property("implicitHeight").toInt(), 540);
        QCOMPARE(copies().size(), 1);
    }
};

QTEST_MAIN(CoverProviderTest)
#include "tst_coverprovider.moc"
