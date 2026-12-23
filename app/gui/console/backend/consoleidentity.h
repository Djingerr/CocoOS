#pragma once

#include "backend/identitymanager.h"

#include <QCryptographicHash>
#include <QRandomGenerator>
#include <QThreadPool>
#include <atomic>

// L'identité Moonlight de la console (certificat client, clé, uniqueid) : son empreinte, et une neuve à
// la remise à zéro. IdentityManager est un fichier de moonlight-qt, qu'on ne modifie pas : ses membres
// privés sont pris par instanciation explicite, seul endroit où le C++ ne contrôle pas l'accès.
// À n'inclure que dans companionclient.cpp (une instanciation explicite par programme).
namespace ConsoleIdentity
{
template<typename Tag, typename Tag::Type member> struct Grant { friend typename Tag::Type reach(Tag) { return member; } };
struct Instance { using Type = IdentityManager**; friend Type reach(Instance); };
struct Create { using Type = void (IdentityManager::*)(QSettings&); friend Type reach(Create); };
struct UniqueId { using Type = QString IdentityManager::*; friend Type reach(UniqueId); };
template struct Grant<Instance, &IdentityManager::s_Im>;
template struct Grant<Create, &IdentityManager::createCredentials>;
template struct Grant<UniqueId, &IdentityManager::m_CachedUniqueId>;

// SHA-256 (hexadécimal minuscule) du certificat présenté à Apollo : le PC y reconnaît cette console.
inline QByteArray fingerprint()
{
    return IdentityManager::get()->getSslConfig().localCertificate().digest(QCryptographicHash::Sha256).toHex();
}

// L'ancienne identité quitte le disque tout de suite ; la neuve se fabrique hors du fil de l'interface
// (RSA 4096 : une seconde ou plus), puis remplace l'ancienne d'un coup.
// ponytail: l'ancien objet n'est jamais libéré (un fil de sondage peut encore le lire) ; quelques Ko par
// remise à zéro.
inline void renew()
{
    IdentityManager* old = IdentityManager::get();
    QSettings settings;
    for (const char* key : { "certificate", "key", "uniqueid" }) settings.remove(QLatin1String(key));
    settings.sync();
    QThreadPool::globalInstance()->start([old] {
        auto* fresh = new IdentityManager(*old);
        QSettings settings;
        (fresh->*reach(Create()))(settings);
        fresh->*reach(UniqueId()) = QString::number(QRandomGenerator::system()->generate64(), 16);
        settings.setValue(QStringLiteral("uniqueid"), fresh->getUniqueId());
        settings.sync();
        std::atomic_thread_fence(std::memory_order_release);    // tout est écrit avant que les autres fils le voient
        *reach(Instance()) = fresh;
        qInfo() << "ConsoleIdentity: nouvelle identité Moonlight";
    });
}
}
