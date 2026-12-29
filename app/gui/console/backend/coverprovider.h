#pragma once
// Jaquettes du carrousel, à la taille de l'écran : image://jaquette/<adresse du fichier, encodée>.
//
// L'image d'origine (600 x 900, 810 x 1080, souvent en PNG) était relue et réduite à chaque passage d'une jaquette :
// le second coût du défilement. La copie réduite est gardée dans le cache ; la relire coûte 8 à 25 fois moins.
// Première fois, copie illisible, image remplacée : l'original est lu et la copie refaite.
// requestImage est appelée par le fil de chargement de Qt, un appel à la fois.
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QQuickImageProvider>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

class CoverProvider : public QQuickImageProvider
{
public:
    explicit CoverProvider(const QString& folder = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                                                   + QStringLiteral("/jaquettes"),
                           qint64 cap = 64 * 1024 * 1024)
        : QQuickImageProvider(QQuickImageProvider::Image, QQmlImageProviderBase::ForceAsynchronousImageLoading),
          m_folder(folder), m_cap(cap) {}

    QImage requestImage(const QString& id, QSize* size, const QSize& requested) override
    {
        const QUrl url(QString::fromUtf8(QByteArray::fromPercentEncoding(id.toUtf8())));
        const QString path = url.isLocalFile() ? url.toLocalFile()
                           : url.scheme() == QLatin1String("qrc") ? QLatin1Char(':') + url.path() : QString();
        const QFileInfo info(path);
        if (path.isEmpty() || !info.isFile()) {
            return QImage();
        }
        if (!m_trimmed) {
            m_trimmed = true;
            trim();
        }
        const QString key = path + QLatin1Char('\n') + QString::number(info.size()) + QLatin1Char('\n')
                + QString::number(info.lastModified().toMSecsSinceEpoch()) + QLatin1Char('\n')
                + QString::number(requested.width()) + QLatin1Char('x') + QString::number(requested.height());
        const QString copy = m_folder + QLatin1Char('/')
                + QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex());
        QImage image = read(copy, QSize());
        if (image.isNull()) {
            image = read(path, requested);
            if (!image.isNull()) {
                save(image, copy);
            }
        }
        if (size) {
            *size = image.size();
        }
        return image;
    }

private:
    // Réduite comme le fait Image { sourceSize } : proportions gardées, jamais agrandie.
    static QImage read(const QString& path, const QSize& wanted)
    {
        QImageReader reader(path);
        reader.setDecideFormatFromContent(true);
        const QSize full = reader.size();
        qreal ratio = 1;
        if (wanted.width() > 0 && full.width() > 0) ratio = qMin(ratio, qreal(wanted.width()) / full.width());
        if (wanted.height() > 0 && full.height() > 0) ratio = qMin(ratio, qreal(wanted.height()) / full.height());
        if (ratio < 1) {
            reader.setScaledSize(QSize(qRound(full.width() * ratio), qRound(full.height() * ratio)));
        }
        return reader.read();
    }

    static bool transparent(const QImage& image)
    {
        if (!image.hasAlphaChannel()) {
            return false;
        }
        const QImage pixels = image.convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < pixels.height(); y++) {
            const QRgb* line = reinterpret_cast<const QRgb*>(pixels.constScanLine(y));
            for (int x = 0; x < pixels.width(); x++) {
                if (qAlpha(line[x]) != 255) return true;
            }
        }
        return false;
    }

    // Échec (disque plein, dossier refusé) : tant pis, l'original sera relu la prochaine fois.
    void save(const QImage& image, const QString& copy) const
    {
        QDir().mkpath(m_folder);
        QSaveFile out(copy);
        if (out.open(QIODevice::WriteOnly) && (transparent(image) ? image.save(&out, "PNG") : image.save(&out, "JPG", 95))) {
            out.commit();
        }
    }

    // Une fois par démarrage : au-delà du plafond, les plus anciennes partent, jusqu'aux trois quarts.
    // ponytail: anciennes = créées les premières, pas les moins vues ; 64 Mo font plus de mille jaquettes.
    void trim() const
    {
        const auto files = QDir(m_folder).entryInfoList(QDir::Files, QDir::Time | QDir::Reversed);
        qint64 used = 0;
        for (const QFileInfo& entry : files) used += entry.size();
        if (used <= m_cap) {
            return;
        }
        for (const QFileInfo& entry : files) {
            if (used <= m_cap / 4 * 3) break;
            if (QFile::remove(entry.absoluteFilePath())) used -= entry.size();
        }
    }

    const QString m_folder;
    const qint64 m_cap;
    bool m_trimmed = false;
};
