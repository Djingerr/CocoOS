#include "systemstatus.h"
#include "consolelog.h"
#include "settingsbackup.h"
#include "version.h"
#include "qrcodegen/qrcodegen.hpp"

#include "backend/computermanager.h"

#include <algorithm>
#include <climits>
#include <cmath>

#include <QQmlContext>
#include <QQmlEngine>
#include <QGuiApplication>
#include <QScreen>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTcpSocket>

namespace {

const int REFRESH_INTERVAL_MS = 10000;
const int PROBE_INTERVAL_MS = 3000;
const int PROBE_TIMEOUT_MS = 1500;
const int PROBE_SAMPLES = 8;            // fenêtre glissante des mesures
const int PROBE_FAIL_THRESHOLD = 3;     // échecs consécutifs avant expiration de l'affichage

}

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

    QObject* commands = m_commandsObject = createCommands();
    commands->moveToThread(&m_commandsThread);
    connect(&m_commandsThread, &QThread::finished, commands, &QObject::deleteLater);
    m_commandsThread.setObjectName(QStringLiteral("SystemCommands"));
    m_commandsThread.start();
}

SystemStatus::~SystemStatus()
{
    m_commandsThread.quit();
    m_commandsThread.wait();        // (les commandes en cours s'arrêtent avec ~SystemCommands)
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
    watchSystem();
    m_powerActions = readPowerActions();
    apply(read());
    emit changed();

    qInfo("SystemStatus: battery %d %%%s (%d min, %.1f W), Wi-Fi %d/4 (-1 = none), power: %s",
          m_batteryPercent, m_charging ? " (charging)" : "",
          m_batteryDetails.value(QStringLiteral("minutes")).toInt(), m_batteryDetails.value(QStringLiteral("watts")).toDouble(),
          m_signalStrength,
          qPrintable(m_powerActions.join(QLatin1Char(' '))));
}

// Hors du fil principal : les dix questions à NetworkManager l'arrêtaient 16 à 32 ms, une ou deux images perdues à chaque relevé.
void SystemStatus::refresh()
{
    if (m_reading) {
        return;                     // (le relevé précédent n'a pas répondu)
    }
    m_reading = true;
    QObject* commands = m_commandsObject;
    QMetaObject::invokeMethod(commands, [this] {        // (le fil s'arrête avant cet objet : ~SystemStatus)
        const Reading reading = read();
        QMetaObject::invokeMethod(this, [this, reading] { m_reading = false; apply(reading); }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

SystemStatus::Reading SystemStatus::read()
{
    Reading reading;
    reading.battery = readSystemBattery(&reading.charging, &reading.details);
    reading.wifi = readWifi();
    return reading;
}

void SystemStatus::apply(const Reading& reading)
{
    const int battery = reading.battery;
    const bool charging = reading.charging;
    QVariantMap details = reading.details;
    // Le temps restant suit la puissance instantanée, qui saute d'un relevé à l'autre :
    // lissé tant qu'on reste en charge (ou sur batterie).
    int minutes = details.value(QStringLiteral("minutes")).toInt();
    int previous = m_batteryDetails.value(QStringLiteral("minutes"), -1).toInt();
    if (minutes >= 0 && previous >= 0 && charging == m_charging) {
        details[QStringLiteral("minutes")] = qRound(0.7 * previous + 0.3 * minutes);
    }
    const QVariantMap wifiInfo = reading.wifi;
    int wifi = wifiInfo.isEmpty() ? -1 : barsForStrength(wifiInfo.value(QStringLiteral("strength")).toInt());
    const int brightness = m_brightnessInFlight ? m_brightness.load() : readBrightness();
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

int SystemStatus::barsForStrength(int percent)
{
    // Mêmes seuils que nmcli.
    if (percent > 80) return 4;
    if (percent > 55) return 3;
    if (percent > 30) return 2;
    if (percent > 5) return 1;
    return 0;
}

QString SystemStatus::version() const
{
    return QStringLiteral(COCOOS_VERSION);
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
    const auto computers = manager->getComputers();
    for (const auto& computer : computers) {
        QReadLocker lock(&computer->lock);
        if (computer->name == hostName) {
            return computer->activeAddress.address();
        }
    }
    return QString();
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
    const auto computers = m_probeManager->getComputers();
    for (const auto& computer : computers) {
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

QString SystemStatus::erasableFolder(const QString& folder)
{
    if (QDir::isRelativePath(folder)) {     // vide compris : QDir("") est le dossier courant
        return QString();
    }
    const QString path = QFileInfo(folder).canonicalFilePath();
    const QString home = QFileInfo(QDir::homePath()).canonicalFilePath() + QLatin1Char('/');
    if (path.isEmpty() || QDir(path).isRoot() || home.startsWith(path + QLatin1Char('/'), Qt::CaseInsensitive)) {
        return QString();
    }
    return path;
}

// Vide `folder`, sauf ses entrées nommées dans `keep`. Un lien est retiré, jamais suivi.
static void eraseFolder(const QString& folder, const QStringList& keep)
{
    const QString path = SystemStatus::erasableFolder(folder);
    if (path.isEmpty()) {
        return;
    }
    const auto entries = QDir(path).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    for (const QFileInfo& entry : entries) {
        if (keep.contains(entry.fileName())) {
            continue;
        }
        const bool folderItself = entry.isDir() && !entry.isSymLink() && !entry.isJunction();
        if (!(folderItself ? QDir(entry.absoluteFilePath()).removeRecursively() : QFile::remove(entry.absoluteFilePath()))) {
            qWarning("SystemStatus: %s non effacé", qPrintable(entry.fileName()));
        }
    }
}

void SystemStatus::eraseFiles(const QString& data, const QString& cache)
{
    // Sous Windows, le cache est dans le dossier des données : laissé ici, il est vidé à part (sinon « .. »).
    QStringList keep { QDir(data).relativeFilePath(cache).section(QLatin1Char('/'), 0, 0) };
    if (ConsoleLog::erase()) {
        keep << QFileInfo(ConsoleLog::folder()).fileName();
    }
    eraseFolder(data, keep);
    eraseFolder(cache, { QStringLiteral("qmlcache") });
}

// (le dossier et les noms de streammenu.cpp)
static QString shotsFolder()
{
    const QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    return pictures.isEmpty() ? QString() : pictures + QStringLiteral("/CocoOS");
}

QStringList SystemStatus::shotsIn(const QString& folder)
{
    if (folder.isEmpty()) {                 // QDir("") est le dossier courant
        return QStringList();
    }
    static const QRegularExpression ours(QStringLiteral("^.+ \\d{4}-\\d\\d-\\d\\d \\d\\d\\.\\d\\d\\.\\d\\d(-\\d+)?\\.png$"),
                                         QRegularExpression::DotMatchesEverythingOption);
    // Cachés compris : le nom vient du jeu, et « .hack » commence par un point.
    return QDir(folder).entryList(QDir::Files | QDir::Hidden | QDir::System).filter(ours);
}

void SystemStatus::eraseShotsIn(const QString& folder)
{
    const QStringList shots = shotsIn(folder);
    for (const QString& name : shots) {
        if (!QFile::remove(folder + QLatin1Char('/') + name)) {
            qWarning("SystemStatus: capture non effacée");
        }
    }
    if (!shots.isEmpty()) {
        QDir().rmdir(folder);               // refusé s'il y reste autre chose
    }
}

bool SystemStatus::hasShots() const { return !shotsIn(shotsFolder()).isEmpty(); }
void SystemStatus::eraseShots() { eraseShotsIn(shotsFolder()); }

void SystemStatus::eraseUserFiles()
{
    eraseFiles(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation),
               QStandardPaths::writableLocation(QStandardPaths::CacheLocation));
    SettingsBackup::forget();
}
