#include "micsystem.h"
#include "miccontroller.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTimer>

namespace {

const int DEBOUNCE_MS = 100;
const int PACTL_TIMEOUT_MS = 1000;

// Jack, USB, Bluetooth : tout sauf ce qui est soudé à la machine.
bool isPeripheral(const QJsonObject& device)
{
    const QJsonObject properties = device.value(QStringLiteral("properties")).toObject();
    const QString bus = properties.value(QStringLiteral("device.bus")).toString();
    const QString api = properties.value(QStringLiteral("device.api")).toString();
    if (bus == QLatin1String("usb") || bus == QLatin1String("bluetooth") || api == QLatin1String("bluez5")) {
        return true;
    }
    const QString name = device.value(QStringLiteral("name")).toString();
    const QString port = device.value(QStringLiteral("active_port")).toString();
    for (const QString& text : { name, port }) {
        if (text.contains(QLatin1String("headphone"), Qt::CaseInsensitive)
                || text.contains(QLatin1String("headset"), Qt::CaseInsensitive)) {
            return true;
        }
    }
    return false;
}

QJsonArray arrayOf(const QByteArray& json)
{
    return QJsonDocument::fromJson(json).array();
}

} // namespace

MicSnapshot MicSnapshot::parse(const QByteArray& info, const QByteArray& sinks, const QByteArray& sources)
{
    MicSnapshot snapshot;
    const QJsonDocument infoDocument = QJsonDocument::fromJson(info);
    if (!infoDocument.isObject()) {
        return snapshot;
    }
    const QJsonObject server = infoDocument.object();
    const QString defaultSink = server.value(QStringLiteral("default_sink_name")).toString();
    snapshot.defaultSource = server.value(QStringLiteral("default_source_name")).toString();

    for (const QJsonValue& value : arrayOf(sinks)) {
        const QJsonObject sink = value.toObject();
        if (sink.value(QStringLiteral("name")).toString() == defaultSink) {
            snapshot.headset = isPeripheral(sink);
        }
    }
    for (const QJsonValue& value : arrayOf(sources)) {
        const QJsonObject source = value.toObject();
        const QString name = source.value(QStringLiteral("name")).toString();
        // Le retour d'une sortie n'est pas un micro.
        if (name.endsWith(QLatin1String(".monitor"))) {
            continue;
        }
        const bool muted = source.value(QStringLiteral("mute")).toBool();
        if (name == snapshot.defaultSource) {
            snapshot.defaultSourceMuted = muted;
        }
        if (isPeripheral(source)) {
            if (snapshot.headsetSource.isEmpty()) {
                snapshot.headsetSource = name;
                snapshot.headsetMuted = muted;
            }
        }
        else if (snapshot.builtinSource.isEmpty()) {
            snapshot.builtinSource = name;
            snapshot.builtinMuted = muted;
        }
    }
    snapshot.valid = !snapshot.defaultSource.isEmpty();
    return snapshot;
}

MicSystem::MicSystem(QObject* parent)
    : QObject(parent),
      m_program(QStringLiteral("pactl")),
      m_debounce(new QTimer(this))
{
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(DEBOUNCE_MS);
    connect(m_debounce, &QTimer::timeout, this, &MicSystem::refresh);
    connect(MicController::instance(), &MicController::systemMuteWanted, this, &MicSystem::applyMute);
    connect(MicController::instance(), &MicController::sourceChanged, this, &MicSystem::refresh);
}

MicSystem::~MicSystem()
{
    if (m_subscribe != nullptr) {
        m_subscribe->disconnect(this);
        m_subscribe->kill();
        m_subscribe->waitForFinished(500);
    }
}

void MicSystem::start()
{
    if (m_subscribe != nullptr) {
        return;
    }
    m_subscribe = new QProcess(this);
    m_subscribe->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(m_subscribe, &QProcess::readyReadStandardOutput, this, [this] {
        const QByteArray events = m_subscribe->readAllStandardOutput();
        // Les clients et les flux changent sans cesse ; seuls comptent sources, sorties et serveur.
        if (events.contains("on source #") || events.contains("on sink #") || events.contains("on server #")) {
            m_debounce->start();
        }
    });
    m_subscribe->start(m_program, { QStringLiteral("subscribe") }, QIODevice::ReadOnly);
    refresh();
}

QByteArray MicSystem::runPactl(const QStringList& arguments)
{
    QProcess process;
    process.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    process.start(m_program, arguments, QIODevice::ReadOnly);
    if (!process.waitForFinished(PACTL_TIMEOUT_MS) || process.exitCode() != 0) {
        process.kill();
        process.waitForFinished(PACTL_TIMEOUT_MS);
        return QByteArray();
    }
    return process.readAllStandardOutput();
}

QString MicSystem::chosenSource(const MicSnapshot& snapshot) const
{
    switch (MicController::instance()->source()) {
    case MicController::Builtin:
        return snapshot.builtinSource.isEmpty() ? snapshot.defaultSource : snapshot.builtinSource;
    case MicController::Headset:
        return snapshot.headsetSource.isEmpty() ? snapshot.defaultSource : snapshot.headsetSource;
    default:
        return snapshot.defaultSource;
    }
}

void MicSystem::refresh()
{
    MicController* controller = MicController::instance();
    // Une commande locale attend éventuellement derrière ce relevé : l'appliquer avant de lire.
    if (controller->systemMutePending()) applyMute(controller->muted());
    const quint64 revision = controller->muteRevision();
    const QStringList json { QStringLiteral("--format=json") };
    const QByteArray info = runPactl(json + QStringList { QStringLiteral("info") });
    if (info.isEmpty()) {
        return;
    }
    applySnapshot(MicSnapshot::parse(info,
                                     runPactl(json + QStringList { QStringLiteral("list"), QStringLiteral("sinks") }),
                                     runPactl(json + QStringList { QStringLiteral("list"), QStringLiteral("sources") })), revision);
}

void MicSystem::applySnapshot(const MicSnapshot& snapshot, quint64 revision)
{
    if (!snapshot.valid) {
        return;
    }
    MicController* controller = MicController::instance();
    controller->syncHeadset(snapshot.headset);

    const QString source = chosenSource(snapshot);
    const bool muted = source == snapshot.headsetSource ? snapshot.headsetMuted
                     : source == snapshot.builtinSource ? snapshot.builtinMuted
                     : snapshot.defaultSourceMuted;
    const bool sameSource = m_appliedSource.isEmpty() || m_appliedSource == source;
    m_appliedSource = source;
    if (!sameSource && controller->muted() && !muted) {
        // Un casque branché ne rouvre jamais un micro coupé.
        applyMute(true);
    }
    else {
        controller->syncSystemMute(muted, revision);
    }

    const QString target = controller->source() == MicController::Auto ? QString() : source;
    if (target != m_target) {
        m_target = target;
        emit captureTargetChanged(target);
    }
}

void MicSystem::applyMute(bool)
{
    MicController* controller = MicController::instance();
    const quint64 revision = controller->muteRevision();
    const bool muted = controller->muted();  // ne pas exécuter une ancienne notification arrivée en retard
    const QString source = m_appliedSource.isEmpty() ? QStringLiteral("@DEFAULT_SOURCE@") : m_appliedSource;
    QProcess process;
    process.start(m_program, { QStringLiteral("set-source-mute"), source, muted ? QStringLiteral("1") : QStringLiteral("0") });
    if (process.waitForFinished(PACTL_TIMEOUT_MS) && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0) {
        controller->systemMuteApplied(revision);
    }
    else {
        process.kill();
        process.waitForFinished(PACTL_TIMEOUT_MS);
        // Échec fermé : la coupure interne reste prioritaire jusqu'à l'application système réussie.
    }
}
