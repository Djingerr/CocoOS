// Journal de la console sur le disque, un fichier par démarrage : sous Linux, moonlight-qt n'écrit que sur la sortie
// d'erreur, perdue sur une console sans terminal. Lu par SupportReport. Sans SDL ni Moonlight.
#pragma once

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QStandardPaths>

#include "version.h"

namespace ConsoleLog {

inline QString folder() { return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/journaux"); }

// write() vient du fil du journal, erase() du fil graphique : un verrou. Rien ne doit journaliser tant qu'il est tenu.
class Writer {
public:
    static inline Writer* s_open = nullptr;                 // celui de main.cpp
    ~Writer() { if (s_open == this) s_open = nullptr; }

    static constexpr int KEPT = 10;                         // fichiers gardés
    static constexpr qint64 MAX_BYTES = 2 * 1024 * 1024;    // au-delà, un fichier neuf : la fin n'est jamais perdue

    void open(const QString& dir, qint64 maxBytes = MAX_BYTES)
    {
        QMutexLocker locker(&m_lock);
        m_dir = dir;
        m_max = maxBytes;
        s_open = this;
        openFile();
    }

    void write(const QString& text)
    {
        QMutexLocker locker(&m_lock);
        if (!m_file.isOpen()) return;
        m_file.write(text.toUtf8());
        m_file.flush();                                     // lisible après un arrêt brutal
        if (m_file.size() >= m_max) openFile();
    }

    // Tout le dossier effacé, puis un journal neuf.
    void erase()
    {
        QMutexLocker locker(&m_lock);
        m_file.close();                                     // (Windows n'efface pas un fichier ouvert)
        if (QFileInfo(m_dir).isSymLink()) QFile::remove(m_dir);     // le lien, jamais sa cible
        else QDir(m_dir).removeRecursively();
        openFile();
    }

private:
    void openFile()                                         // verrou tenu
    {
        QDir d(m_dir);
        if (!d.mkpath(QStringLiteral("."))) return;
        const QStringList old = d.entryList({ QStringLiteral("console-*.log") }, QDir::Files, QDir::Name);
        for (int i = 0; i <= old.size() - KEPT; i++) d.remove(old[i]);
        const QDateTime now = QDateTime::currentDateTime();
        m_file.close();
        m_file.setFileName(d.filePath(QStringLiteral("console-%1.log").arg(now.toString(QStringLiteral("yyyyMMdd-HHmmss-zzz")))));
        if (!m_file.open(QIODevice::WriteOnly | QIODevice::Text, QFileDevice::ReadOwner | QFileDevice::WriteOwner)) return;
        // Les lignes sont datées depuis le démarrage : celle-ci donne l'heure.
        m_file.write("CocoOS " COCOOS_VERSION ", " + now.toString(Qt::ISODate).toLatin1() + '\n');
    }

    QMutex m_lock;
    QFile m_file;
    QString m_dir;
    qint64 m_max = MAX_BYTES;
};

// Remise à zéro de la console : faux s'il n'y a pas de journal ouvert (rien n'est alors effacé).
inline bool erase()
{
    if (!Writer::s_open) return false;
    Writer::s_open->erase();
    return true;
}

}
