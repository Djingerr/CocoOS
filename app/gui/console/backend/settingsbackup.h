#pragma once
// Copie de secours des réglages. Une fois la première configuration faite, chaque démarrage en garde une ;
// un démarrage qui les trouve vidés la reprend (vu le 29/12/2026 : profils et favoris perdus, cause inconnue).
// La remise à zéro l'efface (SystemStatus::eraseUserFiles) : elle contient la clé et les jetons de la console.
//
// ponytail: une seule copie, et « vidés » veut dire setupDone perdu. En garder plusieurs si une perte partielle se voit.
#include <QFile>
#include <QSettings>
#include <QStandardPaths>

namespace SettingsBackup {

inline QString path()
{
#ifdef Q_OS_WIN32
    if (QSettings().format() == QSettings::NativeFormat) {      // le registre : la copie va avec les données
        return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/reglages.secours");
    }
#endif
    return QSettings().fileName() + QStringLiteral(".secours");
}

inline void forget() { QFile::remove(path()); }

// À appeler avant toute lecture des réglages. true : ils étaient vidés, la copie les a rendus.
inline bool refresh()
{
    const QString done = QStringLiteral("ConsoleUi/setupDone");
    QSettings now;
    now.setFallbacksEnabled(false);
    QSettings copy(path(), QSettings::IniFormat);
    if (now.value(done).toBool()) {
        QFile file(path());                 // réservée à l'utilisateur avant d'écrire : QSettings garde ces droits
        if (!file.exists() && file.open(QIODevice::WriteOnly)) {
            file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
            file.close();
        }
        copy.clear();
        const QStringList keys = now.allKeys();
        for (const QString& key : keys) {
            copy.setValue(key, now.value(key));
        }
        return false;
    }
    if (!copy.value(done).toBool()) {
        return false;                       // première configuration jamais faite, ou console remise à zéro
    }
    // Les réglages de l'interface reviennent tous. Le reste (PC, appairage, identité) seulement s'il a disparu :
    // ce qui est encore là est plus récent que la copie.
    const QStringList groups = now.childGroups();
    const QStringList keys = copy.allKeys();
    for (const QString& key : keys) {
        const bool ui = key.startsWith(QLatin1String("ConsoleUi/")) && !key.startsWith(QLatin1String("ConsoleUi/companion/"));
        const bool lost = key.contains(QLatin1Char('/')) ? !groups.contains(key.section(QLatin1Char('/'), 0, 0)) : !now.contains(key);
        if (ui || lost) {
            now.setValue(key, copy.value(key));
        }
    }
    return true;
}

}
