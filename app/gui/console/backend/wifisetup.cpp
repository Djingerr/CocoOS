#include "wifisetup.h"

#include "systemstatus.h"

#include <algorithm>

#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusReply>
#include <QThreadPool>
#include <QDBusVariant>
#include <QSet>
#include <QSettings>
#include <QUuid>

// Réglages d'une connexion NetworkManager : a{sa{sv}}.
Q_DECLARE_METATYPE(NMSettings)

namespace {

const QString NM = QStringLiteral("org.freedesktop.NetworkManager");
const QString NM_PATH = QStringLiteral("/org/freedesktop/NetworkManager");
const QString NM_SETTINGS_PATH = QStringLiteral("/org/freedesktop/NetworkManager/Settings");
const QString NM_SETTINGS_IFACE = NM + QStringLiteral(".Settings");
const QString NM_SETTINGS_CONN_IFACE = NM + QStringLiteral(".Settings.Connection");
const QString NM_DEVICE = NM + QStringLiteral(".Device");
const QString NM_WIRELESS = NM + QStringLiteral(".Device.Wireless");
const QString NM_AP = NM + QStringLiteral(".AccessPoint");
const QString DBUS_PROPS = QStringLiteral("org.freedesktop.DBus.Properties");
const int DBUS_TIMEOUT_MS = 500;
const int DBUS_CONNECT_TIMEOUT_MS = 5000;
const int STATE_POLL_MS = 5000;           // en plus des signaux, au cas où
const int SCAN_SETTLE_MS = 3500;          // le temps que l'adaptateur balaie les canaux
const int CONNECT_TIMEOUT_MS = 30000;

// Uuid des connexions ajoutées par CocoOS, et de celles qui restent à supprimer (remise à zéro).
const QString KEY_ADDED = QStringLiteral("WifiSetup/added");
const QString KEY_TO_FORGET = QStringLiteral("WifiSetup/toForget");

const uint DEVICE_TYPE_WIFI = 2;
const uint NM_STATE_CONNECTED_LOCAL = 50;
const uint DEVICE_STATE_ACTIVATED = 100;
const uint DEVICE_STATE_FAILED = 120;
const uint AP_FLAGS_PRIVACY = 0x1;
const uint AP_SEC_KEY_MGMT_PSK = 0x100;
const uint AP_SEC_KEY_MGMT_SAE = 0x400;

QDBusConnection bus()
{
    return QDBusConnection::systemBus();
}

QVariant dbusProperty(const QString& path, const QString& interface, const QString& prop)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(NM, path, DBUS_PROPS, QStringLiteral("Get"));
    msg << interface << prop;
    const QDBusReply<QDBusVariant> reply = bus().call(msg, QDBus::Block, DBUS_TIMEOUT_MS);
    return reply.isValid() ? reply.value().variant() : QVariant();
}

QVariantMap dbusAllProperties(const QString& path, const QString& interface)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(NM, path, DBUS_PROPS, QStringLiteral("GetAll"));
    msg << interface;
    const QDBusReply<QVariantMap> reply = bus().call(msg, QDBus::Block, DBUS_TIMEOUT_MS);
    return reply.isValid() ? reply.value() : QVariantMap();
}

bool isServiceAbsentError(const QDBusError& err)
{
    return err.type() == QDBusError::ServiceUnknown
        || err.type() == QDBusError::UnknownObject
        || err.type() == QDBusError::UnknownInterface
        || err.name() == QLatin1String("org.freedesktop.DBus.Error.NameHasNoOwner");
}

bool isPskKeyMgmt(const QString& km)
{
    return km == QLatin1String("wpa-psk") || km == QLatin1String("sae") || km == QLatin1String("wpa-none");
}

}

WifiSetup::WifiSetup(QObject* parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<NMSettings>();

    m_connectTimeout.setSingleShot(true);
    connect(&m_connectTimeout, &QTimer::timeout, this, [this] {
        finishConnect(false, tr("Le réseau ne répond pas."));
    });
    connect(&m_stateTimer, &QTimer::timeout, this, &WifiSetup::pollState);
}

void WifiSetup::start()
{
    if (m_started) {
        return;
    }
    m_started = true;
    m_stateTimer.start(STATE_POLL_MS);
    if (bus().isConnected()) {
        bus().connect(NM, NM_PATH, NM, QStringLiteral("StateChanged"), this, SLOT(refreshState()));
        bus().connect(NM, NM_PATH, NM, QStringLiteral("DeviceAdded"), this, SLOT(refreshState()));
        bus().connect(NM, NM_PATH, NM, QStringLiteral("DeviceRemoved"), this, SLOT(refreshState()));
    }
    purgeForgotten();           // la console a pu être éteinte pendant une remise à zéro
    refreshState();
    readNetworks();
}

bool WifiSetup::isBadPassword(uint reason)
{
    // NO_SECRETS, SUPPLICANT_DISCONNECT, SUPPLICANT_CONFIG_FAILED
    return reason == 7 || reason == 8 || reason == 9;
}

QString WifiSetup::failureMessage(uint reason)
{
    if (isBadPassword(reason)) {
        return tr("Mot de passe incorrect.");
    }
    switch (reason) {
    case 11:    // SUPPLICANT_TIMEOUT
        return tr("Le réseau ne répond pas.");
    case 53:    // SSID_NOT_FOUND
        return tr("Réseau introuvable.");
    default:
        return tr("Connexion impossible.");
    }
}

QString WifiSetup::networkIdFor(const QByteArray& rawSsid, bool secured, const QString& keyMgmt)
{
    return QString::fromLatin1(rawSsid.toHex()) + QLatin1Char(':')
         + (secured ? keyMgmt : QStringLiteral("open"));
}

QString WifiSetup::selectKnownProfile(const QList<KnownProfile>& profiles, const QByteArray& rawSsid,
                                      bool secured, const QString& keyMgmt)
{
    QString fallback;
    for (const KnownProfile& p : profiles) {
        if (p.ssid != rawSsid) {
            continue;
        }
        // Ne jamais toucher un profil entreprise (802.1x) lors d'une connexion PSK/ouverte.
        if (secured) {
            if (!p.hasSecurity || !isPskKeyMgmt(p.keyMgmt)) {
                continue;
            }
            if (p.keyMgmt == keyMgmt) {
                return p.path;
            }
            if (fallback.isEmpty()) {
                fallback = p.path;
            }
        }
        else {
            if (!p.hasSecurity || p.keyMgmt.isEmpty() || p.keyMgmt == QLatin1String("none")) {
                return p.path;
            }
        }
    }
    return fallback;
}

bool WifiSetup::applyUpdatedPassword(NMSettings* settings, const QByteArray& rawSsid,
                                     const QString& keyMgmt, const QString& password)
{
    if (settings == nullptr || password.isEmpty()) {
        return false;
    }
    const QVariantMap wireless = settings->value(QStringLiteral("802-11-wireless"));
    if (wireless.value(QStringLiteral("ssid")).toByteArray() != rawSsid) {
        return false;
    }
    const QVariantMap sec = settings->value(QStringLiteral("802-11-wireless-security"));
    const QString existingKm = sec.value(QStringLiteral("key-mgmt")).toString();
    if (!sec.isEmpty() && !existingKm.isEmpty() && !isPskKeyMgmt(existingKm)) {
        return false;   // profil non PSK (ex. 802.1x) : ne pas écraser
    }
    QVariantMap updatedSec = sec;
    updatedSec[QStringLiteral("key-mgmt")] = keyMgmt;
    updatedSec[QStringLiteral("psk")] = password;
    (*settings)[QStringLiteral("802-11-wireless-security")] = updatedSec;
    return true;
}

bool WifiSetup::resolveTarget(const QList<NetworkEntry>& entries, const QString& idOrSsid,
                              QByteArray* rawSsid, QString* displaySsid, QString* keyMgmt,
                              bool* secured, bool* listed)
{
    for (const NetworkEntry& entry : entries) {
        if (entry.id == idOrSsid) {
            *rawSsid = entry.rawSsid;
            *displaySsid = entry.ssid;
            *keyMgmt = entry.keyMgmt;
            *secured = entry.secured;
            *listed = true;
            return true;
        }
    }
    int matches = 0;
    const NetworkEntry* first = nullptr;
    for (const NetworkEntry& entry : entries) {
        if (entry.ssid == idOrSsid) {
            if (first == nullptr) {
                first = &entry;
            }
            ++matches;
        }
    }
    if (matches == 1 && first != nullptr) {
        *rawSsid = first->rawSsid;
        *displaySsid = first->ssid;
        *keyMgmt = first->keyMgmt;
        *secured = first->secured;
        *listed = true;
        return true;
    }
    if (matches > 1 && first != nullptr) {
        // Collision d'affichage : à défaut d'id opaque côté appelant, garder le premier.
        *rawSsid = first->rawSsid;
        *displaySsid = first->ssid;
        *keyMgmt = first->keyMgmt;
        *secured = first->secured;
        *listed = true;
        return true;
    }
    *rawSsid = idOrSsid.toUtf8();
    *displaySsid = idOrSsid;
    *keyMgmt = QStringLiteral("wpa-psk");
    *secured = false;
    *listed = false;
    return false;
}

QString WifiSetup::resolveWifiDevice(const QString& current, bool* authoritative)
{
    *authoritative = false;
    QDBusMessage msg = QDBusMessage::createMethodCall(NM, NM_PATH, NM, QStringLiteral("GetDevices"));
    const QDBusReply<QList<QDBusObjectPath>> devices = bus().call(msg, QDBus::Block, DBUS_TIMEOUT_MS);
    if (!devices.isValid()) {
        if (isServiceAbsentError(devices.error())) {
            *authoritative = true;
        }
        return QString();
    }
    *authoritative = true;
    QString firstWifi;
    for (const QDBusObjectPath& device : devices.value()) {
        const QString path = device.path();
        if (dbusProperty(path, NM_DEVICE, QStringLiteral("DeviceType")).toUInt() == DEVICE_TYPE_WIFI) {
            if (path == current) {
                return path;   // garder l'adaptateur retenu s'il est toujours présent
            }
            if (firstWifi.isEmpty()) {
                firstWifi = path;
            }
        }
    }
    return firstWifi;
}

void WifiSetup::applyStateSnapshot(const QString& newDevice, bool online,
                                   const QByteArray& currentRawSsid, bool deviceKnown)
{
    const QString prevDevice = m_device;
    const bool deviceChanged = deviceKnown && (newDevice != m_device);
    if (deviceChanged) {
        if (!m_device.isEmpty()) {
            bus().disconnect(NM, m_device, NM_DEVICE, QStringLiteral("StateChanged"),
                             this, SLOT(onDeviceStateChanged(uint,uint,uint)));
        }
        m_device = newDevice;
        if (!m_device.isEmpty()) {
            bus().connect(NM, m_device, NM_DEVICE, QStringLiteral("StateChanged"),
                          this, SLOT(onDeviceStateChanged(uint,uint,uint)));
        }
    }

    const QString current = QString::fromUtf8(currentRawSsid);
    if (deviceChanged || online != m_online || current != m_currentNetwork || currentRawSsid != m_currentRawSsid) {
        m_online = online;
        m_currentRawSsid = currentRawSsid;
        m_currentNetwork = current;
        emit stateChanged();
    }

    if (deviceChanged && m_device.isEmpty()) {
        m_entries.clear();
        if (!m_networks.isEmpty()) {
            m_networks.clear();
            emit networksChanged();
        }
        if (m_connecting) {
            finishConnect(false, tr("Connexion impossible."), false);
        }
    }
    else if (deviceChanged && prevDevice.isEmpty() && !m_device.isEmpty() && m_started) {
        readNetworks();
    }
}

void WifiSetup::refreshState()
{
    m_stateGen++;
    const Snapshot state = readState(m_device, m_online);
    applyStateSnapshot(state.device, state.online, state.ssid, state.known);
}

// Le relevé périodique, hors du fil qui dessine : l'écran s'arrêtait à chaque fois.
void WifiSetup::pollState()
{
    if (m_polling) {
        return;
    }
    m_polling = true;
    QThreadPool::globalInstance()->start([this, device = m_device, online = m_online, gen = m_stateGen] {
        const Snapshot state = readState(device, online);
        QMetaObject::invokeMethod(this, [this, state, gen] {
            m_polling = false;
            if (gen == m_stateGen) {
                applyStateSnapshot(state.device, state.online, state.ssid, state.known);
            }
        }, Qt::QueuedConnection);
    });
}

WifiSetup::Snapshot WifiSetup::readState(const QString& device, bool wasOnline)
{
    if (!bus().isConnected()) {
        return { QString(), true, false, QByteArray() };
    }

    bool deviceKnown = false;
    const QString resolvedDevice = resolveWifiDevice(device, &deviceKnown);
    const QString activeDevice = deviceKnown ? resolvedDevice : device;

    const QVariant stateVar = dbusProperty(NM_PATH, NM, QStringLiteral("State"));
    const bool online = stateVar.isValid() ? (stateVar.toUInt() >= NM_STATE_CONNECTED_LOCAL) : wasOnline;

    QByteArray currentRawSsid;
    if (!activeDevice.isEmpty()) {
        const QString ap = dbusProperty(activeDevice, NM_WIRELESS, QStringLiteral("ActiveAccessPoint"))
                               .value<QDBusObjectPath>().path();
        if (!ap.isEmpty() && ap != QLatin1String("/")) {
            currentRawSsid = dbusProperty(ap, NM_AP, QStringLiteral("Ssid")).toByteArray();
        }
    }

    return { resolvedDevice, deviceKnown, online, currentRawSsid };
}

void WifiSetup::scan()
{
    if (m_device.isEmpty() || m_scanning) {
        return;
    }
    QDBusMessage msg = QDBusMessage::createMethodCall(NM, m_device, NM_WIRELESS, QStringLiteral("RequestScan"));
    msg << QVariantMap();
    auto* watcher = new QDBusPendingCallWatcher(bus().asyncCall(msg, DBUS_TIMEOUT_MS), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher] {
        if (watcher->isError()) {
            qWarning("WifiSetup: RequestScan (%s)", qPrintable(watcher->error().name()));
        }
        watcher->deleteLater();
    });
    m_scanning = true;
    emit networksChanged();
    QTimer::singleShot(SCAN_SETTLE_MS, this, &WifiSetup::readNetworks);
}

void WifiSetup::readNetworks()
{
    QList<NetworkEntry> entries;
    QVariantList networks;
    if (!m_device.isEmpty()) {
        QDBusMessage msg = QDBusMessage::createMethodCall(NM, m_device, NM_WIRELESS, QStringLiteral("GetAllAccessPoints"));
        const QDBusReply<QList<QDBusObjectPath>> aps = bus().call(msg, QDBus::Block, DBUS_TIMEOUT_MS);

        // Le point d'accès le plus fort de chaque réseau (SSID brut + sécurité).
        QMap<QString, NetworkEntry> best;
        if (aps.isValid()) {
            for (const QDBusObjectPath& ap : aps.value()) {
                const QVariantMap props = dbusAllProperties(ap.path(), NM_AP);
                const QByteArray rawSsid = props.value(QStringLiteral("Ssid")).toByteArray();
                if (rawSsid.isEmpty()) {
                    continue;   // réseau masqué
                }
                const int strength = props.value(QStringLiteral("Strength")).toInt();
                const uint rsn = props.value(QStringLiteral("RsnFlags")).toUInt();
                const uint wpa = props.value(QStringLiteral("WpaFlags")).toUInt();
                const uint flags = props.value(QStringLiteral("Flags")).toUInt();
                const bool secured = (flags & AP_FLAGS_PRIVACY) || rsn || wpa;
                // WPA3 seul : « sae » ; sinon WPA2 (« wpa-psk », que NetworkManager
                // ouvre aussi en transition WPA2 / WPA3).
                const bool saeOnly = (rsn & AP_SEC_KEY_MGMT_SAE) && !((rsn | wpa) & AP_SEC_KEY_MGMT_PSK);
                const QString keyMgmt = saeOnly ? QStringLiteral("sae") : QStringLiteral("wpa-psk");
                const QString id = networkIdFor(rawSsid, secured, keyMgmt);
                if (best.contains(id) && best[id].strength >= strength) {
                    continue;
                }
                best[id] = NetworkEntry {
                    id,
                    rawSsid,
                    QString::fromUtf8(rawSsid),
                    strength,
                    props.value(QStringLiteral("Frequency")).toUInt(),
                    secured,
                    keyMgmt,
                };
            }
        }

        const QList<KnownProfile> profiles = listKnownConnections();
        struct Row {
            NetworkEntry entry;
            QVariantMap map;
        };
        QList<Row> list;
        list.reserve(best.size());
        for (const NetworkEntry& entry : best) {
            const bool active = !m_currentRawSsid.isEmpty()
                                    ? (entry.rawSsid == m_currentRawSsid)
                                    : (!m_currentNetwork.isEmpty() && entry.ssid == m_currentNetwork);
            const bool known = !selectKnownProfile(profiles, entry.rawSsid, entry.secured, entry.keyMgmt).isEmpty();
            const QVariantMap map {
                { QStringLiteral("id"), entry.id },
                { QStringLiteral("ssid"), entry.ssid },
                { QStringLiteral("strength"), entry.strength },
                { QStringLiteral("frequency"), entry.frequency },
                { QStringLiteral("bars"), SystemStatus::barsForStrength(entry.strength) },
                { QStringLiteral("secured"), entry.secured },
                { QStringLiteral("keyMgmt"), entry.keyMgmt },
                { QStringLiteral("active"), active },
                { QStringLiteral("known"), known },
            };
            list.append(Row { entry, map });
        }
        std::sort(list.begin(), list.end(), [](const Row& a, const Row& b) {
            if (a.map[QStringLiteral("active")].toBool() != b.map[QStringLiteral("active")].toBool()) {
                return a.map[QStringLiteral("active")].toBool();
            }
            return a.entry.strength > b.entry.strength;
        });
        for (const Row& row : list) {
            entries.append(row.entry);
            networks << row.map;
        }
    }

    m_scanning = false;
    m_entries = entries;
    m_networks = networks;
    emit networksChanged();
}

QList<WifiSetup::KnownProfile> WifiSetup::listKnownConnections() const
{
    QList<KnownProfile> result;
    QDBusMessage msg = QDBusMessage::createMethodCall(NM, NM_SETTINGS_PATH, NM_SETTINGS_IFACE,
                                                      QStringLiteral("ListConnections"));
    const QDBusReply<QList<QDBusObjectPath>> connections = bus().call(msg, QDBus::Block, DBUS_TIMEOUT_MS);
    if (!connections.isValid()) {
        return result;
    }
    for (const QDBusObjectPath& connection : connections.value()) {
        QDBusMessage getMsg = QDBusMessage::createMethodCall(NM, connection.path(), NM_SETTINGS_CONN_IFACE,
                                                             QStringLiteral("GetSettings"));
        const QDBusReply<NMSettings> reply = bus().call(getMsg, QDBus::Block, DBUS_TIMEOUT_MS);
        if (!reply.isValid()) {
            continue;
        }
        const QVariantMap wireless = reply.value().value(QStringLiteral("802-11-wireless"));
        const QByteArray ssid = wireless.value(QStringLiteral("ssid")).toByteArray();
        if (ssid.isEmpty()) {
            continue;
        }
        const QVariantMap sec = reply.value().value(QStringLiteral("802-11-wireless-security"));
        result.append(KnownProfile {
            connection.path(),
            ssid,
            sec.value(QStringLiteral("key-mgmt")).toString(),
            !sec.isEmpty(),
        });
    }
    return result;
}

void WifiSetup::connectTo(const QString& ssid, const QString& password)
{
    if (m_device.isEmpty() || m_connecting) {
        return;
    }
    if (!bus().isConnected()) {
        emit connectFinished(false, tr("Connexion impossible."), false);
        return;
    }

    QByteArray rawSsid;
    QString displaySsid;
    QString keyMgmt;
    bool secured = false;
    bool listed = false;
    resolveTarget(m_entries, ssid, &rawSsid, &displaySsid, &keyMgmt, &secured, &listed);

    const QList<KnownProfile> profiles = listKnownConnections();
    QString known = selectKnownProfile(profiles, rawSsid, secured || !password.isEmpty(), keyMgmt);
    // Réseau masqué saisi sans mot de passe : sa sécurité est inconnue, reprendre aussi un profil
    // WPA déjà enregistré (comme avant), au lieu de créer une connexion ouverte.
    if (known.isEmpty() && !listed && password.isEmpty()) {
        known = selectKnownProfile(profiles, rawSsid, true, keyMgmt);
    }

    m_connecting = true;
    const quint64 gen = ++m_connectGen;
    m_connectTimeout.start(CONNECT_TIMEOUT_MS);
    emit stateChanged();

    NMSettings newSettings;
    newSettings[QStringLiteral("connection")] = QVariantMap {
        { QStringLiteral("id"), displaySsid.isEmpty() ? QStringLiteral("wifi") : displaySsid },
        { QStringLiteral("type"), QStringLiteral("802-11-wireless") },
    };
    newSettings[QStringLiteral("802-11-wireless")] = QVariantMap {
        { QStringLiteral("ssid"), rawSsid }, { QStringLiteral("mode"), QStringLiteral("infrastructure") },
    };
    if (!listed) {
        newSettings[QStringLiteral("802-11-wireless")][QStringLiteral("hidden")] = true;
    }
    if (!password.isEmpty()) {
        newSettings[QStringLiteral("802-11-wireless-security")] = QVariantMap {
            { QStringLiteral("key-mgmt"), keyMgmt }, { QStringLiteral("psk"), password },
        };
    }

    if (!known.isEmpty() && password.isEmpty()) {
        startActivateConnection(known, gen);
        return;
    }

    if (!known.isEmpty() && !password.isEmpty()) {
        QDBusMessage getMsg = QDBusMessage::createMethodCall(NM, known, NM_SETTINGS_CONN_IFACE,
                                                             QStringLiteral("GetSettings"));
        auto* getWatcher = new QDBusPendingCallWatcher(bus().asyncCall(getMsg, DBUS_CONNECT_TIMEOUT_MS), this);
        connect(getWatcher, &QDBusPendingCallWatcher::finished, this,
                [this, getWatcher, known, rawSsid, keyMgmt, password, newSettings, gen] {
            const QDBusPendingReply<NMSettings> reply(*getWatcher);
            getWatcher->deleteLater();
            if (gen != m_connectGen || !m_connecting) {
                return;
            }
            NMSettings updated = reply.isValid() ? reply.value() : NMSettings();
            if (reply.isValid() && applyUpdatedPassword(&updated, rawSsid, keyMgmt, password)) {
                QDBusMessage updMsg = QDBusMessage::createMethodCall(NM, known, NM_SETTINGS_CONN_IFACE,
                                                                     QStringLiteral("Update"));
                updMsg << QVariant::fromValue(updated);
                auto* updWatcher = new QDBusPendingCallWatcher(bus().asyncCall(updMsg, DBUS_CONNECT_TIMEOUT_MS), this);
                connect(updWatcher, &QDBusPendingCallWatcher::finished, this,
                        [this, updWatcher, known, newSettings, gen] {
                    const bool err = updWatcher->isError();
                    updWatcher->deleteLater();
                    if (gen != m_connectGen || !m_connecting) {
                        return;
                    }
                    if (!err) {
                        startActivateConnection(known, gen);
                    }
                    else {
                        startAddAndActivate(newSettings, gen);
                    }
                });
                return;
            }
            startAddAndActivate(newSettings, gen);
        });
        return;
    }

    startAddAndActivate(newSettings, gen);
}

void WifiSetup::startActivateConnection(const QString& connPath, quint64 gen)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(NM, NM_PATH, NM, QStringLiteral("ActivateConnection"));
    msg << QVariant::fromValue(QDBusObjectPath(connPath))
        << QVariant::fromValue(QDBusObjectPath(m_device))
        << QVariant::fromValue(QDBusObjectPath(QStringLiteral("/")));
    auto* watcher = new QDBusPendingCallWatcher(bus().asyncCall(msg, DBUS_CONNECT_TIMEOUT_MS), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, gen] {
        const bool err = watcher->isError();
        const QString errName = err ? watcher->error().name() : QString();
        watcher->deleteLater();
        if (gen != m_connectGen || !m_connecting) {
            return;
        }
        if (err) {
            qWarning("WifiSetup: ActivateConnection (%s)", qPrintable(errName));
            finishConnect(false, tr("Connexion impossible."), false);
        }
    });
}

void WifiSetup::startAddAndActivate(NMSettings settings, quint64 gen)
{
    noteAdded(&settings);       // avant l'appel : un arrêt entre les deux ne laisse pas de réseau inconnu
    QDBusMessage msg = QDBusMessage::createMethodCall(NM, NM_PATH, NM, QStringLiteral("AddAndActivateConnection"));
    msg << QVariant::fromValue(settings)
        << QVariant::fromValue(QDBusObjectPath(m_device))
        << QVariant::fromValue(QDBusObjectPath(QStringLiteral("/")));
    auto* watcher = new QDBusPendingCallWatcher(bus().asyncCall(msg, DBUS_CONNECT_TIMEOUT_MS), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, gen] {
        const bool err = watcher->isError();
        const QString errName = err ? watcher->error().name() : QString();
        watcher->deleteLater();
        if (gen != m_connectGen || !m_connecting) {
            return;
        }
        if (err) {
            qWarning("WifiSetup: AddAndActivateConnection (%s)", qPrintable(errName));
            finishConnect(false, tr("Connexion impossible."), false);
        }
    });
}

void WifiSetup::onDeviceStateChanged(uint newState, uint, uint reason)
{
    if (m_connecting) {
        if (newState == DEVICE_STATE_ACTIVATED) {
            finishConnect(true, QString());
        }
        else if (newState == DEVICE_STATE_FAILED) {
            finishConnect(false, failureMessage(reason), isBadPassword(reason));
        }
    }
    refreshState();
}

void WifiSetup::finishConnect(bool ok, const QString& error, bool badPassword)
{
    if (!m_connecting) {
        return;
    }
    ++m_connectGen;
    m_connectTimeout.stop();
    m_connecting = false;
    refreshState();
    emit stateChanged();
    emit connectFinished(ok, error, badPassword);
    readNetworks();
}

QString WifiSetup::noteAdded(NMSettings* settings)
{
    const QString uuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    (*settings)[QStringLiteral("connection")][QStringLiteral("uuid")] = uuid;
    QSettings store;
    store.setValue(KEY_ADDED, store.value(KEY_ADDED).toStringList() << uuid);
    store.sync();
    return uuid;
}

void WifiSetup::dropForgotten(const QString& uuid)
{
    QSettings store;
    QStringList list = store.value(KEY_TO_FORGET).toStringList();
    list.removeAll(uuid);
    store.setValue(KEY_TO_FORGET, list);
    store.sync();
}

void WifiSetup::forgetAdded()
{
    QSettings store;
    store.setValue(KEY_TO_FORGET, store.value(KEY_TO_FORGET).toStringList() + store.value(KEY_ADDED).toStringList());
    store.remove(KEY_ADDED);
    store.sync();
}

void WifiSetup::purgeForgotten()
{
    const QStringList uuids = QSettings().value(KEY_TO_FORGET).toStringList();
    for (const QString& uuid : uuids) {
        QDBusMessage find = QDBusMessage::createMethodCall(NM, NM_SETTINGS_PATH, NM_SETTINGS_IFACE,
                                                           QStringLiteral("GetConnectionByUuid"));
        find << uuid;
        auto* found = new QDBusPendingCallWatcher(bus().asyncCall(find, DBUS_CONNECT_TIMEOUT_MS), this);
        connect(found, &QDBusPendingCallWatcher::finished, this, [this, found, uuid] {
            const QDBusPendingReply<QDBusObjectPath> reply(*found);
            found->deleteLater();
            if (reply.isError()) {
                if (reply.error().name() == NM_SETTINGS_IFACE + QLatin1String(".InvalidConnection")) {
                    dropForgotten(uuid);        // NetworkManager ne le connaît pas : rien à supprimer
                }
                return;
            }
            const QDBusMessage erase = QDBusMessage::createMethodCall(NM, reply.value().path(), NM_SETTINGS_CONN_IFACE,
                                                                      QStringLiteral("Delete"));
            auto* erased = new QDBusPendingCallWatcher(bus().asyncCall(erase, DBUS_CONNECT_TIMEOUT_MS), this);
            connect(erased, &QDBusPendingCallWatcher::finished, this, [erased, uuid] {
                erased->deleteLater();
                if (erased->isError()) {
                    qWarning("WifiSetup: Delete (%s)", qPrintable(erased->error().name()));
                    return;
                }
                dropForgotten(uuid);
            });
        });
    }
}
