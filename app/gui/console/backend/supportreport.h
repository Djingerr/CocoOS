#pragma once

// Rapport de dépannage : un seul fichier texte, que l'utilisateur récupère sur son téléphone (PhoneUpload.offer) et
// envoie à la personne qui l'aide. L'état de la console et ses journaux, puis le rapport du PC (GET /v1/report).
// Rien ne part sur Internet d'ici.

#include <QString>

namespace SupportReport {

// Retire ce qui ouvre un compte ou dit qui est l'utilisateur (mêmes règles que HostCompanion, ReportText.cs).
QString clean(QString text);
// La première ligne d'un journal (sa date, ses colonnes) et sa fin, à partir d'une ligne entière.
QString tail(const QString& path, qint64 maxBytes);
// Écrit le rapport et rend son chemin ("" : échec). `pc` : le rapport du PC, ou pourquoi il manque.
QString write(const QString& pc);

}
