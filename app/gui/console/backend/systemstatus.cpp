#include "systemstatus.h"
#include "qrcodegen/qrcodegen.hpp"
#include <QDBusUnixFileDescriptor>

#include "backend/computermanager.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <utility>

#include <QDir>
#include <QQmlContext>
#include <QQmlEngine>
#include <QFile>
#include <QGuiApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QProcess>
#include <QRegularExpression>
#include <QScreen>
#include <QSysInfo>
#include <QTcpSocket>

namespace {

const int REFRESH_INTERVAL_MS = 10000;
const int PROBE_INTERVAL_MS = 3000;
const int PROBE_TIMEOUT_MS = 1500;
const int PROBE_SAMPLES = 8;            // fenêtre glissante des mesures
const int PROBE_FAIL_THRESHOLD = 3;     // échecs consécutifs avant expiration de l'affichage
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

SystemStatus::SystemStatus(QObject* parent)
    : QObject(parent)
{
    connect(&m_probeTimer, &QTimer::timeout, this, &SystemStatus::probe);
    connect(&m_timer, &QTimer::timeout, this, &SystemStatus::refresh);

    if (qGuiApp != nullptr) {
        connect(qGuiApp, &QGuiApplication::primaryScreenChanged,
                this, &SystemStatus::bindPrimaryScreen);
        bindPrimaryScreen(qGuiApp->primaryScreen());
    }

    m_commands = new SystemCommands(this);
    m_commands->moveToThread(&m_commandsThread);
    connect(&m_commandsThread, &QThread::finished, m_commands, &QObject::deleteLater);
    m_commandsThread.setObjectName(QStringLiteral("SystemCommands"));
    m_commandsThread.start();
}

SystemStatus::~SystemStatus()
{
    m_commandsThread.quit();
    m_commandsThread.wait();        // (ses wpctl en cours sont tués par ~SystemCommands)
    cancelProbeSocket();
}

void SystemStatus::notifyChanged()
{
    if (QThread::currentThread() == thread()) {
        emit changed();
    }
    else {
        QMetaObject::invokeMethod(this, [this] { emit changed(); }, Qt::QueuedConnection);
    }
}

void SystemStatus::start()
{
    if (m_started) {
        return;
    }
    m_started = true;
    m_timer.start(REFRESH_INTERVAL_MS);
    QDBusConnection::systemBus().connect(LOGIN_SERVICE, LOGIN_PATH, LOGIN_MANAGER, QStringLiteral("PrepareForSleep"),
                                         this, SLOT(onPrepareForSleep(bool)));
    m_powerActions = readPowerActions();
    holdPowerKey();
    refresh();
    emit changed();

    qInfo("SystemStatus: battery %d %%%s (%d min, %.1f W), Wi-Fi %d/4 (-1 = none), power: %s",
          m_batteryPercent, m_charging ? " (charging)" : "",
          m_batteryDetails.value(QStringLiteral("minutes")).toInt(), m_batteryDetails.value(QStringLiteral("watts")).toDouble(),
          m_signalStrength,
          qPrintable(m_powerActions.join(QLatin1Char(' '))));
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

void SystemStatus::refresh()
{
    bool charging = false;
    QVariantMap details;
    int battery = readBattery(QStringLiteral("/sys/class/power_supply"), &charging, &details);
    // Le temps restant suit la puissance instantanée, qui saute d'un relevé à l'autre :
    // lissé tant qu'on reste en charge (ou sur batterie).
    int minutes = details.value(QStringLiteral("minutes")).toInt();
    int previous = m_batteryDetails.value(QStringLiteral("minutes"), -1).toInt();
    if (minutes >= 0 && previous >= 0 && charging == m_charging) {
        details[QStringLiteral("minutes")] = qRound(0.7 * previous + 0.3 * minutes);
    }
    const QVariantMap wifiInfo = readWifi();
    int wifi = wifiInfo.isEmpty() ? -1 : barsForStrength(wifiInfo.value(QStringLiteral("strength")).toInt());
    const int brightness = m_brightnessInFlight ? m_brightness.load() : readBrightnessPercent(backlightDir());
    if (battery != m_batteryPercent || charging != m_charging || wifi != m_signalStrength ||
            brightness != m_brightness || details != m_batteryDetails || wifiInfo != m_wifi) {
        m_batteryPercent = battery;
        m_charging = charging;
        m_batteryDetails = details;
        m_signalStrength = wifi;
        m_wifi = wifiInfo;
        m_brightness = brightness;
        emit changed();
    }
    readVolume();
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

void SystemStatus::volumeRead(int volume, bool muted, quint64 gen)
{
    if (gen == m_volumeGen && (volume != m_volume || muted != m_muted)) {
        m_volume = volume;
        m_muted = muted;
        emit changed();
    }
}

// Depuis n'importe quel fil (menu en jeu : boucle SDL, minuteur de la répétition).
void SystemStatus::setVolume(int percent)
{
    if (m_volume < 0) {
        return;
    }
    percent = qBound(0, percent, 100);
    const bool unmute = m_muted && percent > m_volume;   // monter le son le rétablit
    if (unmute) {
        m_muted = false;
    }
    if (m_volume.exchange(percent) != percent || unmute) {
        notifyChanged();
    }
    writeVolume(percent, unmute ? 0 : -1);
}

void SystemStatus::setMuted(bool muted)
{
    if (m_volume < 0) {
        return;
    }
    if (m_muted.exchange(muted) != muted) {
        notifyChanged();
    }
    writeVolume(-1, muted ? 1 : 0);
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

int SystemStatus::barsForStrength(int percent)
{
    // Mêmes seuils que nmcli.
    if (percent > 80) return 4;
    if (percent > 55) return 3;
    if (percent > 30) return 2;
    if (percent > 5) return 1;
    return 0;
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

QString SystemStatus::deviceName() const
{
    return QSysInfo::machineHostName();
}

void SystemStatus::probeHost(QObject* computerManager, const QString& hostName)
{
    ++m_probeGeneration;
    cancelProbeSocket();
    m_probeManager = qobject_cast<ComputerManager*>(computerManager);
    m_probeHost = hostName;
    m_probeFailures = 0;
    m_samples.clear();
    if (m_latencyMs != -1 || m_jitterMs != -1) {
        m_latencyMs = m_jitterMs = -1;
        emit networkChanged();
    }
    m_probeTimer.start(PROBE_INTERVAL_MS);
    probe();
}

void SystemStatus::stopProbing()
{
    m_probeTimer.stop();
    ++m_probeGeneration;
    cancelProbeSocket();
    m_probeManager = nullptr;
    m_probeHost.clear();
    m_probeFailures = 0;
    m_samples.clear();
}

QString SystemStatus::hostAddress(QObject* computerManager, const QString& hostName) const
{
    ComputerManager* manager = qobject_cast<ComputerManager*>(computerManager);
    if (manager == nullptr) {
        return QString();
    }
    for (NvComputer* computer : liveComputers(manager)) {
        if (computer == nullptr) continue;
        QReadLocker lock(&computer->lock);
        if (computer->name == hostName) {
            return computer->activeAddress.address();
        }
    }
    return QString();
}

int SystemStatus::computerIndex(QObject* computerManager, const QString& name) const
{
    ComputerManager* manager = qobject_cast<ComputerManager*>(computerManager);
    if (manager == nullptr) {
        return -1;
    }
    const QVector<NvComputer*> computers = liveComputers(manager);
    for (int i = 0; i < computers.count(); i++) {
        if (computers[i] == nullptr) continue;
        QReadLocker lock(&computers[i]->lock);
        if (computers[i]->name == name) {
            return i;
        }
    }
    return -1;
}

// Les pointeurs marqués ne sont que comparés, jamais déréférencés : DeferredHostDeletionTask les
// retire de m_KnownHosts (sous le verrou de getComputers()) AVANT de les détruire.
// ponytail: un nouveau PC alloué à l'adresse d'un PC détruit, avant le prochain appel, resterait
// ignoré ; improbable (quelques ms, forgetPoll relit toutes les 50 ms).
QVector<NvComputer*> SystemStatus::liveComputers(ComputerManager* manager) const
{
    QVector<NvComputer*> computers = manager->getComputers();
    QSet<const NvComputer*> listed;
    for (NvComputer*& computer : computers) {
        if (m_removing.contains(computer)) {
            listed.insert(computer);
            computer = nullptr;
        }
    }
    m_removing = listed;
    return computers;
}

void SystemStatus::beginRemoval(QObject* computerManager, int row, const QString& name)
{
    ComputerManager* manager = qobject_cast<ComputerManager*>(computerManager);
    if (manager == nullptr) {
        return;
    }
    // ComputerModel recopie getComputers() à chaque changement : sa ligne `row` y est au même index.
    const QVector<NvComputer*> computers = liveComputers(manager);
    auto named = [&name](NvComputer* computer) {
        QReadLocker lock(&computer->lock);
        return computer->name == name;
    };
    if (row >= 0 && row < computers.count() && computers[row] != nullptr && named(computers[row])) {
        m_removing.insert(computers[row]);
        return;
    }
    // Listes désaccordées (instant d'un ajout) : tous les PC de ce nom, par prudence.
    for (NvComputer* computer : computers) {
        if (computer != nullptr && named(computer)) {
            m_removing.insert(computer);
        }
    }
}

bool SystemStatus::removalPending(QObject* computerManager) const
{
    ComputerManager* manager = qobject_cast<ComputerManager*>(computerManager);
    if (manager != nullptr) {
        liveComputers(manager);
    }
    return !m_removing.isEmpty();
}

QStringList SystemStatus::runningAnimations(QObject* root) const
{
    QStringList found;
    if (root == nullptr) return found;
    const auto name = [](QObject* object) {
        if (object == nullptr) return QStringLiteral("?");
        QQmlContext* context = qmlContext(object);
        const QString id = context ? context->nameForObject(object) : QString();
        QString type = QString::fromLatin1(object->metaObject()->className());
        type = type.section(QStringLiteral("_QMLTYPE"), 0, 0).remove(QStringLiteral("QQuick"));
        const QQmlContext* file = context;
        const QString where = file && file->baseUrl().isValid() ? file->baseUrl().fileName() : QString();
        return (id.isEmpty() ? type : id) + (where.isEmpty() ? QString() : QStringLiteral("@") + where);
    };
    const auto objects = root->findChildren<QObject*>();
    for (QObject* object : objects) {
        if (!object->metaObject()->inherits(&QObject::staticMetaObject)) continue;
        const char* cls = object->metaObject()->className();
        bool animation = false;
        for (const QMetaObject* m = object->metaObject(); m != nullptr; m = m->superClass()) {
            if (qstrcmp(m->className(), "QQuickAbstractAnimation") == 0) { animation = true; break; }
        }
        if (!animation || !object->property("running").toBool() || object->property("paused").toBool()) continue;
        // (les animations filles d'une séquence ne comptent pas : la séquence suffit)
        QObject* parent = object->parent();
        bool nested = false;
        for (const QMetaObject* m = parent ? parent->metaObject() : nullptr; m != nullptr; m = m->superClass()) {
            if (qstrcmp(m->className(), "QQuickAbstractAnimation") == 0) { nested = true; break; }
        }
        if (nested) continue;
        found << QString::fromLatin1(cls).section(QStringLiteral("_QML"), 0, 0).remove(QStringLiteral("QQuick"))
                 + QStringLiteral(" sur ") + name(parent);
    }
    return found;
}

QStringList SystemStatus::qrRows(const QString& text) const
{
    const qrcodegen::QrCode qr = qrcodegen::QrCode::encodeText(text.toUtf8().constData(),
                                                               qrcodegen::QrCode::Ecc::MEDIUM);
    QStringList rows;
    for (int y = 0; y < qr.getSize(); y++) {
        QString row;
        for (int x = 0; x < qr.getSize(); x++) {
            row += qr.getModule(x, y) ? QLatin1Char('1') : QLatin1Char('0');
        }
        rows.append(row);
    }
    return rows;
}

void SystemStatus::cancelProbeSocket()
{
    if (m_probeSocket == nullptr) {
        return;
    }
    // Mettre le pointeur à zéro avant abort() pour éviter toute réentrance synchrone sur errorOccurred.
    QTcpSocket* socket = m_probeSocket;
    m_probeSocket = nullptr;
    socket->disconnect(this);
    socket->abort();
    socket->deleteLater();
}

void SystemStatus::probe()
{
    if (m_probeManager == nullptr || m_probeSocket != nullptr) {
        return;
    }
    NvAddress address;
    for (NvComputer* computer : liveComputers(m_probeManager)) {
        if (computer == nullptr) continue;
        QReadLocker lock(&computer->lock);
        if (computer->name == m_probeHost) {
            address = computer->activeAddress;
            break;
        }
    }
    if (address.isNull()) {
        recordProbeFailure();
        return;
    }

    QTcpSocket* socket = new QTcpSocket(this);
    m_probeSocket = socket;
    const quint64 gen = m_probeGeneration;
    // (chaque issue ne vaut que pour CETTE sonde et CETTE cible)
    connect(socket, &QTcpSocket::connected, this, [this, socket, gen] {
        if (gen == m_probeGeneration && m_probeSocket == socket) {
            finishProbe(int(qBound(qint64(0), m_probeClock.elapsed(), qint64(INT_MAX))));
        }
    });
    connect(socket, &QAbstractSocket::errorOccurred, this, [this, socket, gen] {
        if (gen == m_probeGeneration && m_probeSocket == socket) {
            finishProbe(-1);
        }
    });
    QTimer::singleShot(PROBE_TIMEOUT_MS, socket, [this, socket, gen] {
        if (gen == m_probeGeneration && m_probeSocket == socket) {
            finishProbe(-1);
        }
    });
    m_probeClock.start();
    socket->connectToHost(address.address(), address.port());
}

void SystemStatus::recordProbeFailure()
{
    if (++m_probeFailures >= PROBE_FAIL_THRESHOLD) {
        m_samples.clear();
        if (m_latencyMs != -1 || m_jitterMs != -1) {
            m_latencyMs = m_jitterMs = -1;
            emit networkChanged();
        }
    }
}

void SystemStatus::finishProbe(int rttMs)
{
    if (m_probeSocket == nullptr) {
        return;
    }
    cancelProbeSocket();
    if (m_probeManager == nullptr) {
        return;
    }
    if (rttMs < 0) {
        recordProbeFailure();
        return;
    }

    m_probeFailures = 0;
    m_samples.append(rttMs);
    while (m_samples.size() > PROBE_SAMPLES) {
        m_samples.removeFirst();
    }
    int latency = median(m_samples);
    int jitterMs = m_samples.size() > 1 ? jitter(m_samples) : -1;
    if (latency != m_latencyMs || jitterMs != m_jitterMs) {
        m_latencyMs = latency;
        m_jitterMs = jitterMs;
        emit networkChanged();
    }
}

int SystemStatus::median(QList<int> samples)
{
    if (samples.isEmpty()) {
        return -1;
    }
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}

int SystemStatus::jitter(const QList<int>& samples)
{
    if (samples.size() < 2) {
        return -1;
    }
    qint64 total = 0;
    for (int i = 1; i < samples.size(); i++) {
        total += qAbs(qint64(samples[i]) - qint64(samples[i - 1]));
    }
    return int(qMin<qint64>(qRound64(double(total) / (samples.size() - 1)), INT_MAX));
}

void SystemStatus::bindPrimaryScreen(QScreen* screen)
{
    disconnect(m_refreshConn);
    if (screen != nullptr) {
        m_refreshConn = connect(screen, &QScreen::refreshRateChanged,
                                this, &SystemStatus::updateRefreshRate);
        updateRefreshRate(screen->refreshRate());
    }
    else {
        updateRefreshRate(0.0);
    }
}

void SystemStatus::updateRefreshRate(qreal rate)
{
    const qreal normalized = (std::isfinite(rate) && rate > 0.0) ? rate : 0.0;
    if (!qFuzzyCompare(1.0 + normalized, 1.0 + m_refreshRate)) {
        m_refreshRate = normalized;
        emit refreshRateChanged();
    }
}

void SystemStatus::onPrepareForSleep(bool start)
{
    if (!start) {
        emit resumed();
    }
}
