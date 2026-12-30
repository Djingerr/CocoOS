#include "systemstatus.h"

// SystemStatus sous Linux : NetworkManager et systemd-logind (D-Bus), PipeWire (wpctl), sysfs.
// La partie commune à tous les systèmes est dans systemstatus.cpp, celle de Windows dans
// systemstatus_win.cpp.

#include <cmath>
#include <utility>

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>

namespace {

// Un NetworkManager qui ne répond pas ne doit pas figer l'interface.
const int DBUS_TIMEOUT_MS = 300;

const QString NM_SERVICE = QStringLiteral("org.freedesktop.NetworkManager");
const QString NM_PATH = QStringLiteral("/org/freedesktop/NetworkManager");
const uint NM_DEVICE_TYPE_WIFI = 2;
const uint NM_AP_FLAGS_PRIVACY = 0x1;

const QString LOGIN_SERVICE = QStringLiteral("org.freedesktop.login1");
const QString LOGIN_PATH = QStringLiteral("/org/freedesktop/login1");
const QString LOGIN_MANAGER = QStringLiteral("org.freedesktop.login1.Manager");
// Action de l'UI → méthodes logind (Can…, puis l'action elle-même).
const struct { const char* action; const char* method; } POWER_METHODS[] = {
    { "suspend", "Suspend" }, { "reboot", "Reboot" }, { "poweroff", "PowerOff" },
};

QString readLine(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return QString();
    }
    return QString::fromLatin1(file.readLine()).trimmed();
}

}

// Commandes du système (wpctl, SetBrightness de logind), dans un fil à elles. Pendant le flux, le
// fil principal fait tourner la boucle SDL de Moonlight : Qt n'y traite plus rien, et un QProcess
// lancé de là n'annonce jamais sa fin, si bien que le volume réglé dans le menu en jeu restait
// figé jusqu'au retour à l'accueil (CPP-04). Ce fil-ci tourne toujours.
// Volume et muet : une seule commande wpctl à la fois (lecture ou écriture) ; les réglages rapprochés
// fusionnent vers le dernier ; une commande expirée est tuée, et la suivante attend sa fin
// effective (SEC-C-18, 13b64686). Les résultats repartent vers SystemStatus, sur son fil.
class SystemCommands : public QObject
{
public:
    explicit SystemCommands(SystemStatus* status)
        : m_status(status), m_readTimer(new QTimer(this)), m_writeTimer(new QTimer(this))
    {
        m_readTimer->setSingleShot(true);
        connect(m_readTimer, &QTimer::timeout, this, [this] {
            if (m_readProc == nullptr) {
                return;
            }
            qWarning("SystemStatus: wpctl get-volume timeout");
            // Tué, pas forcément terminé : il reste la commande en cours jusqu'à son `finished`,
            // qui lance la suivante ; son résultat est ignoré.
            m_readDiscarded = true;
            m_readProc->kill();
        });
        m_writeTimer->setSingleShot(true);
        connect(m_writeTimer, &QTimer::timeout, this, [this] {
            if (m_writeProc == nullptr) {
                return;
            }
            qWarning("SystemStatus: wpctl set-volume timeout");
            m_writeProc->kill();    // la suite (volume en attente ou relecture) part à la fin effective
        });
    }

    ~SystemCommands() override
    {
        for (QProcess* wpctl : { m_readProc, m_writeProc }) {
            if (wpctl != nullptr) {
                wpctl->disconnect(this);
                wpctl->kill();
                wpctl->waitForFinished(200);
            }
        }
    }

    QString m_program = QStringLiteral("wpctl");
    int m_timeoutMs = 2000;

    // Sans recopier la mémoire de la console (400 Mo) pour lancer un programme : l'écran s'arrêtait jusqu'à 48 ms, toutes les
    // 10 s (Qt 6.6 au moins).
    static void light(QProcess* process)
    {
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        process->setUnixProcessParameters(QProcess::UnixProcessFlag::UseVFork);
#else
        Q_UNUSED(process)
#endif
    }

    void readVolume(quint64 gen)
    {
        if (m_readProc != nullptr || m_writeProc != nullptr || pending()) {
            return;
        }
        QProcess* wpctl = new QProcess(this);
        m_readProc = wpctl;
        m_readDiscarded = false;
        connect(wpctl, &QProcess::finished, this, [this, wpctl, gen](int exitCode, QProcess::ExitStatus exitStatus) {
            if (m_readProc != wpctl) {
                return;
            }
            m_readTimer->stop();
            m_readProc = nullptr;
            const QByteArray output = (exitStatus == QProcess::NormalExit && exitCode == 0)
                                          ? wpctl->readAllStandardOutput() : QByteArray();
            const int volume = SystemStatus::parseWpctlVolume(output);
            const bool muted = volume >= 0 && output.contains("[MUTED]");
            wpctl->deleteLater();
            if (pending()) {
                drain();
                return;
            }
            if (!m_readDiscarded) {
                SystemStatus* status = m_status;
                QMetaObject::invokeMethod(status, [status, volume, muted, gen] { status->volumeRead(volume, muted, gen); },
                                          Qt::QueuedConnection);
            }
        });
        connect(wpctl, &QProcess::errorOccurred, this, [this, wpctl](QProcess::ProcessError error) {
            if (m_readProc != wpctl) {
                return;
            }
            if (error != QProcess::FailedToStart && wpctl->state() != QProcess::NotRunning) {
                return;
            }
            m_readTimer->stop();
            m_readProc = nullptr;
            wpctl->deleteLater();
            drain();
        });
        m_readTimer->start(m_timeoutMs);
        light(wpctl);
        wpctl->start(m_program, { QStringLiteral("get-volume"), QStringLiteral("@DEFAULT_AUDIO_SINK@") });
    }

    // `percent`, `mute` : -1, inchangé. L'écriture part dès que wpctl est libre ; une lecture en
    // cours est abandonnée.
    void write(int percent, int mute, quint64 gen)
    {
        m_lastGen = gen;
        m_pendingVolume = percent >= 0 ? percent : m_pendingVolume;
        m_pendingMute = mute >= 0 ? mute : m_pendingMute;
        if (m_readProc != nullptr && m_readProc->state() != QProcess::NotRunning) {
            m_readProc->kill();
        }
        drain();
    }

    void setBrightness(const QString& backlight, int raw, quint64 gen)
    {
        SystemStatus* status = m_status;
        auto done = [status, backlight, gen](const QString& error) {
            QMetaObject::invokeMethod(status, [status, backlight, gen, error] { status->brightnessDone(backlight, gen, error); },
                                      Qt::QueuedConnection);
        };
        QDBusConnection bus = QDBusConnection::systemBus();
        if (!bus.isConnected()) {
            done(QStringLiteral("bus système injoignable"));
            return;
        }
        QDBusMessage msg = QDBusMessage::createMethodCall(LOGIN_SERVICE, LOGIN_PATH + QStringLiteral("/session/auto"),
                                                          QStringLiteral("org.freedesktop.login1.Session"),
                                                          QStringLiteral("SetBrightness"));
        msg << QStringLiteral("backlight") << QDir(backlight).dirName() << uint(raw);
        auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg, DBUS_TIMEOUT_MS), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, done] {
            watcher->deleteLater();
            done(watcher->isError() ? watcher->error().message() : QString());
        });
    }

private:
    bool pending() const { return m_pendingVolume >= 0 || m_pendingMute >= 0; }

    // Le volume en attente, puis le muet.
    void drain()
    {
        if (m_readProc != nullptr || m_writeProc != nullptr) {
            return;
        }
        const QString sink = QStringLiteral("@DEFAULT_AUDIO_SINK@");
        if (m_pendingVolume >= 0) {
            const int next = std::exchange(m_pendingVolume, -1);
            startWrite({ QStringLiteral("set-volume"), sink, QString::number(next / 100.0) });
        }
        else if (m_pendingMute >= 0) {
            startWrite({ QStringLiteral("set-mute"), sink, QString::number(std::exchange(m_pendingMute, -1)) });
        }
    }

    void startWrite(const QStringList& arguments)
    {
        QProcess* wpctl = new QProcess(this);
        m_writeProc = wpctl;
        auto onDone = [this, wpctl](bool ok) {
            if (m_writeProc != wpctl) {
                return;
            }
            m_writeTimer->stop();
            m_writeProc = nullptr;
            wpctl->deleteLater();
            if (pending()) {
                drain();
                return;
            }
            if (!ok) {
                qWarning("SystemStatus: wpctl set-volume / set-mute failed");
            }
            readVolume(m_lastGen);      // la vraie valeur, réussite ou non
        };
        connect(wpctl, &QProcess::finished, this, [onDone](int exitCode, QProcess::ExitStatus exitStatus) {
            onDone(exitStatus == QProcess::NormalExit && exitCode == 0);
        });
        connect(wpctl, &QProcess::errorOccurred, this, [wpctl, onDone](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart && wpctl->state() != QProcess::NotRunning) {
                return;
            }
            onDone(false);
        });
        m_writeTimer->start(m_timeoutMs);
        light(wpctl);
        wpctl->start(m_program, arguments);
    }

    SystemStatus* m_status;
    QTimer* m_readTimer;
    QTimer* m_writeTimer;
    QProcess* m_readProc = nullptr;
    bool m_readDiscarded = false;
    QProcess* m_writeProc = nullptr;
    int m_pendingVolume = -1;
    int m_pendingMute = -1;
    quint64 m_lastGen = 0;
};

QObject* SystemStatus::createCommands()
{
    m_commands = new SystemCommands(this);
    return m_commands;
}

void SystemStatus::watchSystem()
{
    QDBusConnection::systemBus().connect(LOGIN_SERVICE, LOGIN_PATH, LOGIN_MANAGER, QStringLiteral("PrepareForSleep"),
                                         this, SLOT(onPrepareForSleep(bool)));
    holdPowerKey();
}

int SystemStatus::readSystemBattery(bool* charging, QVariantMap* details)
{
    return readBattery(QStringLiteral("/sys/class/power_supply"), charging, details);
}

int SystemStatus::readBrightness()
{
    return readBrightnessPercent(backlightDir());
}

QStringList SystemStatus::readPowerActions()
{
    QStringList actions;
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        return actions;
    }
    QDBusInterface manager(LOGIN_SERVICE, LOGIN_PATH, LOGIN_MANAGER, bus);
    manager.setTimeout(DBUS_TIMEOUT_MS);
    for (const auto& power : POWER_METHODS) {
        // « challenge » demanderait un mot de passe, impossible sur la console.
        QDBusReply<QString> can = manager.call(QStringLiteral("Can") + QLatin1String(power.method));
        if (can.isValid() && can.value() == QLatin1String("yes")) {
            actions << QLatin1String(power.action);
        }
    }
    return actions;
}

// La touche power (et veille) revient à la console : appui court, la veille ; long, le menu
// d'alimentation (PowerMenu). logind ne s'en occupe plus tant que l'application tourne
// (verrou « block » tenu par m_powerKeyLock, rendu à sa fermeture).
void SystemStatus::holdPowerKey()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        return;
    }
    QDBusMessage msg = QDBusMessage::createMethodCall(LOGIN_SERVICE, LOGIN_PATH, LOGIN_MANAGER,
                                                      QStringLiteral("Inhibit"));
    msg << QStringLiteral("handle-power-key:handle-suspend-key")
        << QStringLiteral("CocoOS")
        << QStringLiteral("La console gère la touche power")
        << QStringLiteral("block");
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg, DBUS_TIMEOUT_MS), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        QDBusPendingReply<QDBusUnixFileDescriptor> reply(*watcher);
        watcher->deleteLater();
        if (reply.isValid()) {
            m_powerKeyLock = reply.value();
        }
        else {
            qInfo("SystemStatus: touche power laissée à logind (%s)", qPrintable(reply.error().message()));
        }
    });
}

void SystemStatus::power(const QString& action)
{
    for (const auto& power : POWER_METHODS) {
        if (action == QLatin1String(power.action) && m_powerActions.contains(action)) {
            QDBusConnection bus = QDBusConnection::systemBus();
            if (!bus.isConnected()) {
                qWarning("SystemStatus: %s failed (system D-Bus disconnected)", power.method);
                emit powerFailed(action, QStringLiteral("system D-Bus disconnected"));
                return;
            }
            qInfo("SystemStatus: %s", power.method);
            QDBusMessage msg = QDBusMessage::createMethodCall(LOGIN_SERVICE, LOGIN_PATH, LOGIN_MANAGER,
                                                              QLatin1String(power.method));
            msg << false;   // false : jamais de demande interactive
            auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg, 3000), this);
            connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, action] {
                watcher->deleteLater();
                if (watcher->isError()) {
                    const QString err = watcher->error().message();
                    qWarning("SystemStatus: %s refused (%s)", qPrintable(action), qPrintable(err));
                    emit powerFailed(action, err);
                }
            });
            return;
        }
    }
    qWarning("SystemStatus: unavailable power action %s", qPrintable(action));
    emit powerFailed(action, QStringLiteral("unavailable"));
}

QString SystemStatus::backlightDir()
{
    const QString root = QStringLiteral("/sys/class/backlight");
    const QStringList devices = QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    return devices.isEmpty() ? QString() : root + QLatin1Char('/') + devices.first();
}

int SystemStatus::rawBrightnessForPercent(int percent, int max)
{
    if (max <= 0) {
        return -1;
    }
    percent = qBound(5, percent, 100);
    const double raw = double(max) * percent / 100.0;
    if (!std::isfinite(raw)) {
        return -1;
    }
    return qBound(1, qRound(raw), max);
}

int SystemStatus::readBrightnessPercent(const QString& backlight)
{
    if (backlight.isEmpty()) {
        return -1;
    }
    bool maxOk = false, curOk = false;
    const int max = readLine(backlight + QStringLiteral("/max_brightness")).toInt(&maxOk);
    const int cur = readLine(backlight + QStringLiteral("/brightness")).toInt(&curOk);
    if (!maxOk || max <= 0 || !curOk || cur < 0) {
        return -1;
    }
    return qBound(0, qRound(100.0 * qBound(0, cur, max) / max), 100);
}

// Depuis n'importe quel fil (menu en jeu : boucle SDL, minuteur de la répétition).
void SystemStatus::setBrightness(int percent)
{
    const QString backlight = backlightDir();
    if (backlight.isEmpty()) {
        return;
    }
    bool maxOk = false;
    const int max = readLine(backlight + QStringLiteral("/max_brightness")).toInt(&maxOk);
    const int raw = maxOk ? rawBrightnessForPercent(percent, max) : -1;
    if (raw < 0) {
        return;
    }
    // Jamais tout à fait noir : 5 % au moins, sinon on ne voit plus rien pour remonter.
    percent = qBound(5, percent, 100);
    if (m_brightness.exchange(percent) != percent) {
        notifyChanged();
    }
    const quint64 gen = ++m_brightnessGen;
    m_brightnessInFlight = true;
    SystemCommands* commands = m_commands;
    QMetaObject::invokeMethod(commands, [commands, backlight, raw, gen] { commands->setBrightness(backlight, raw, gen); },
                              Qt::QueuedConnection);
}

void SystemStatus::brightnessDone(const QString& backlight, quint64 gen, const QString& error)
{
    if (gen != m_brightnessGen) {
        return;
    }
    m_brightnessInFlight = false;
    if (!error.isNull()) {
        qWarning("SystemStatus: SetBrightness failed (%s)", qPrintable(error));
        const int actual = readBrightnessPercent(backlight);
        if (actual != m_brightness) {
            m_brightness = actual;
            emit changed();
        }
    }
}

int SystemStatus::parseWpctlVolume(const QByteArray& output)
{
    // « Volume: 0.55 » (suivi de « [MUTED] » si coupé)
    const QRegularExpressionMatch match = QRegularExpression(QStringLiteral("Volume: ([0-9.]+)"))
                                              .match(QString::fromLatin1(output));
    if (!match.hasMatch()) {
        return -1;
    }
    bool ok = false;
    const double value = match.captured(1).toDouble(&ok);
    if (!ok || !std::isfinite(value) || value < 0.0) {
        return -1;
    }
    return qBound(0, qRound(qMin(value, 10.0) * 100.0), 100);
}

void SystemStatus::setWpctlProgram(const QString& program, int timeoutMs)
{
    SystemCommands* commands = m_commands;
    QMetaObject::invokeMethod(commands, [commands, program, timeoutMs] {
        commands->m_program = program;
        commands->m_timeoutMs = timeoutMs;
    }, Qt::QueuedConnection);
}

void SystemStatus::readVolume()
{
    SystemCommands* commands = m_commands;
    const quint64 gen = m_volumeGen;
    QMetaObject::invokeMethod(commands, [commands, gen] { commands->readVolume(gen); }, Qt::QueuedConnection);
}

void SystemStatus::writeVolume(int percent, int mute)
{
    SystemCommands* commands = m_commands;
    const quint64 gen = ++m_volumeGen;      // une lecture déjà partie est périmée
    QMetaObject::invokeMethod(commands, [commands, percent, mute, gen] { commands->write(percent, mute, gen); },
                              Qt::QueuedConnection);
}

int SystemStatus::readBattery(const QString& powerSupplyDir, bool* charging, QVariantMap* details)
{
    *charging = false;
    *details = { { QStringLiteral("minutes"), -1 }, { QStringLiteral("watts"), -1.0 } };
    const QStringList supplies = QDir(powerSupplyDir).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString& name : supplies) {
        const QString dir = powerSupplyDir + QLatin1Char('/') + name;
        // Les manettes et souris sans fil exposent aussi une « Battery », de portée « Device ».
        if (readLine(dir + QStringLiteral("/type")) != QLatin1String("Battery") ||
                readLine(dir + QStringLiteral("/scope")) == QLatin1String("Device")) {
            continue;
        }

        // Batterie explicitement absente (slot vide) : ignorer, sans exiger la présence du fichier.
        bool presentOk = false;
        const int present = readLine(dir + QStringLiteral("/present")).toInt(&presentOk);
        if (presentOk && present == 0) {
            continue;
        }

        bool ok = false;
        int percent = readLine(dir + QStringLiteral("/capacity")).toInt(&ok);
        if (!ok || percent < 0 || percent > 100) {
            continue;
        }
        const QString status = readLine(dir + QStringLiteral("/status"));
        *charging = status == QLatin1String("Charging");
        (*details)[QStringLiteral("status")] = status;   // "Charging", "Discharging", "Full", "Not charging"

        // Deux familles de pilotes : en énergie (µWh, µW) ou en charge (µAh, µA).
        auto readValue = [&dir](const char* file, double* out) {
            bool found = false;
            const double v = readLine(dir + QLatin1Char('/') + QLatin1String(file)).toDouble(&found);
            if (!found || !std::isfinite(v)) {
                return false;
            }
            *out = v;
            return true;
        };
        double now = 0.0, full = 0.0, rate = 0.0, watts = -1.0;
        bool hasNow = readValue("energy_now", &now) && now >= 0.0;
        bool hasFull = false;
        bool hasRate = false;
        if (hasNow) {
            hasFull = readValue("energy_full", &full) && full >= 0.0;
            if (readValue("power_now", &rate)) {
                rate = qAbs(rate);
                hasRate = std::isfinite(rate) && rate > 0.0;
                if (hasRate) {
                    watts = rate / 1e6;
                }
            }
        }
        else if (readValue("charge_now", &now) && now >= 0.0) {
            hasNow = true;
            hasFull = readValue("charge_full", &full) && full >= 0.0;
            if (readValue("current_now", &rate)) {
                rate = qAbs(rate);
                hasRate = std::isfinite(rate) && rate > 0.0;
                double volts = 0.0;
                if (hasRate && readValue("voltage_now", &volts) && volts > 0.0) {
                    watts = rate * volts / 1e12;
                }
            }
        }
        if (watts >= 0.0 && std::isfinite(watts) && watts <= 10000.0) {
            (*details)[QStringLiteral("watts")] = qRound(watts * 10) / 10.0;
        }
        // Le pilote donne parfois le temps lui-même (secondes).
        double seconds = -1.0;
        bool hasSeconds = readValue(*charging ? "time_to_full_now" : "time_to_empty_now", &seconds) && seconds >= 0.0;
        if (!hasSeconds && hasRate && hasNow) {
            if (*charging && hasFull && full > now) {
                seconds = 3600.0 * (full - now) / rate;
                hasSeconds = std::isfinite(seconds) && seconds >= 0.0;
            }
            else if (status == QLatin1String("Discharging")) {
                seconds = 3600.0 * now / rate;
                hasSeconds = std::isfinite(seconds) && seconds >= 0.0;
            }
        }
        constexpr double MAX_MINUTES = 100.0 * 24.0 * 60.0;   // au-delà de 100 jours : calcul aberrant
        if (hasSeconds && (*charging || status == QLatin1String("Discharging"))) {
            const double minutes = seconds / 60.0;
            if (std::isfinite(minutes) && minutes >= 0.0 && minutes <= MAX_MINUTES) {
                (*details)[QStringLiteral("minutes")] = qRound(minutes);
            }
        }
        return percent;
    }
    return -1;
}

QVariantMap SystemStatus::readWifi()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected() || !bus.interface()->isServiceRegistered(NM_SERVICE)) {
        return {};
    }

    QDBusInterface manager(NM_SERVICE, NM_PATH, NM_SERVICE, bus);
    manager.setTimeout(DBUS_TIMEOUT_MS);
    QDBusReply<QList<QDBusObjectPath>> devices = manager.call(QStringLiteral("GetDevices"));
    if (!devices.isValid()) {
        return {};
    }

    for (const QDBusObjectPath& device : devices.value()) {
        QDBusInterface deviceIface(NM_SERVICE, device.path(), NM_SERVICE + QStringLiteral(".Device"), bus);
        deviceIface.setTimeout(DBUS_TIMEOUT_MS);
        if (deviceIface.property("DeviceType").toUInt() != NM_DEVICE_TYPE_WIFI) {
            continue;
        }

        QDBusInterface wireless(NM_SERVICE, device.path(), NM_SERVICE + QStringLiteral(".Device.Wireless"), bus);
        wireless.setTimeout(DBUS_TIMEOUT_MS);
        const QString accessPoint = wireless.property("ActiveAccessPoint").value<QDBusObjectPath>().path();
        if (accessPoint.isEmpty() || accessPoint == QLatin1String("/")) {
            continue;   // adaptateur présent mais pas associé
        }

        QDBusInterface apIface(NM_SERVICE, accessPoint, NM_SERVICE + QStringLiteral(".AccessPoint"), bus);
        apIface.setTimeout(DBUS_TIMEOUT_MS);
        QVariant strength = apIface.property("Strength");
        if (!strength.isValid()) {
            continue;
        }
        return {
            { QStringLiteral("ssid"), QString::fromUtf8(apIface.property("Ssid").toByteArray()) },
            { QStringLiteral("strength"), strength.toInt() },
            { QStringLiteral("frequency"), apIface.property("Frequency").toUInt() },
            { QStringLiteral("bitrate"), wireless.property("Bitrate").toUInt() / 1000 },
            { QStringLiteral("secured"), (apIface.property("Flags").toUInt() & NM_AP_FLAGS_PRIVACY) ||
                                         apIface.property("WpaFlags").toUInt() || apIface.property("RsnFlags").toUInt() },
        };
    }
    return {};
}
