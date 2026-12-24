// Journal de la console sur le disque, un fichier par démarrage : sous Linux, moonlight-qt n'écrit que sur la sortie
// d'erreur, perdue sur une console sans terminal. Lu par SupportReport. Sans SDL ni Moonlight.
#pragma once

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QStandardPaths>

#include "version.h"

namespace ConsoleLog {

inline QString folder() { return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/journaux"); }

// Appels déjà mis en file par l'appelant (main.cpp, s_SyncLoggerMutex).
class Writer {
public:
    static constexpr int KEPT = 10;                         // fichiers gardés
    static constexpr qint64 MAX_BYTES = 2 * 1024 * 1024;    // au-delà, un fichier neuf : la fin n'est jamais perdue

    void open(const QString& dir, qint64 maxBytes = MAX_BYTES)
    {
        m_dir = dir;
        m_max = maxBytes;
        QDir d(dir);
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

    void write(const QString& text)
    {
        if (!m_file.isOpen()) return;
        m_file.write(text.toUtf8());
        m_file.flush();                                     // lisible après un arrêt brutal
        if (m_file.size() >= m_max) open(m_dir, m_max);
    }

private:
    QFile m_file;
    QString m_dir;
    qint64 m_max = MAX_BYTES;
};

}
