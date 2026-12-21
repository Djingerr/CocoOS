#pragma once

// Lecture des messages de téléchargement du Companion (HostCompanion docs/protocol.md §2
// « /v1/downloads/{gameId} » et §3 DOWNLOAD_STATE). Sans dépendance au reste de l'application :
// testée seule (tests/downloadprotocol).

#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace DownloadProtocol {

// DOWNLOAD_STATE.state : un état inconnu se traite comme DOWNLOADING (règle du protocole).
inline QString normalizedState(const QString& state)
{
    static const QStringList known { QStringLiteral("QUEUED"), QStringLiteral("DOWNLOADING"), QStringLiteral("PAUSED"),
                                     QStringLiteral("DONE"), QStringLiteral("CANCELLED") };
    return known.contains(state) ? state : QStringLiteral("DOWNLOADING");
}

struct State {
    QString gameId;
    QString state;
    double bytesDone = 0;
    double bytesTotal = 0;     // 0 : taille inconnue (QUEUED, ou Steam n'a pas encore commencé)
    QString error;             // CANCELLED seulement : code d'un échec côté PC (vide : annulation voulue)
};

inline State parseState(const QJsonObject& payload)
{
    State parsed;
    parsed.gameId = payload.value(QStringLiteral("gameId")).toString();
    parsed.state = normalizedState(payload.value(QStringLiteral("state")).toString());
    parsed.bytesDone = payload.value(QStringLiteral("bytesDone")).toDouble();
    parsed.bytesTotal = payload.value(QStringLiteral("bytesTotal")).toDouble();
    parsed.error = payload.value(QStringLiteral("error")).toString();   // null ou absent : vide
    return parsed;
}

// Refus d'un POST / DELETE /v1/downloads/… : on route sur error.code, jamais sur le statut HTTP
// (409 sert à SESSION_ACTIVE, NO_DOWNLOAD et STEAM_ACCOUNT_MISMATCH). `details` : pour
// STEAM_ACCOUNT_MISMATCH, libraryAccount et steamAccount, les noms affichés de Steam (facultatifs :
// absents s'ils sont inconnus).
struct Failure {
    QString code;
    QVariantMap details;
};

inline Failure parseFailure(const QByteArray& body)
{
    const QJsonObject error = QJsonDocument::fromJson(body).object().value(QStringLiteral("error")).toObject();
    Failure failure;
    failure.code = error.value(QStringLiteral("code")).toString(QStringLiteral("DOWNLOAD_REJECTED"));
    if (failure.code.isEmpty()) {
        failure.code = QStringLiteral("DOWNLOAD_REJECTED");
    }
    for (const QString& key : { QStringLiteral("libraryAccount"), QStringLiteral("steamAccount") }) {
        const QString name = error.value(key).toString().trimmed();
        if (!name.isEmpty()) {
            failure.details.insert(key, name);
        }
    }
    return failure;
}

}
