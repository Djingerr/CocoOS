#include "micsystem.h"
#include "miccontroller.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTimer>

#include <memory>

namespace {

const int DEBOUNCE_MS = 100;
const int PACTL_TIMEOUT_MS = 1000;
// Relance de `pactl subscribe` mort (PipeWire absent ou redémarré) : doublée jusqu'au plafond.
const int RESTART_MIN_MS = 1000;
const int RESTART_MAX_MS = 30000;
const int RESTART_STABLE_MS = 10000;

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
            snapshot.headsetKnown = true;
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
        const bool known = source.value(QStringLiteral("mute")).isBool();
        if (name == snapshot.defaultSource) {
            snapshot.defaultSourceMuted = muted;
            snapshot.defaultSourceMuteKnown = known;
        }
        if (isPeripheral(source)) {
            if (snapshot.headsetSource.isEmpty()) {
                snapshot.headsetSource = name;
                snapshot.headsetMuted = muted;
                snapshot.headsetMuteKnown = known;
            }
        }
        else if (snapshot.builtinSource.isEmpty()) {
            snapshot.builtinSource = name;
            snapshot.builtinMuted = muted;
            snapshot.builtinMuteKnown = known;
        }
    }
    snapshot.valid = !snapshot.defaultSource.isEmpty();
    return snapshot;
}

MicSystem::MicSystem(QObject* parent)
    : QObject(parent),
      m_program(QStringLiteral("pactl")),
      m_restart(new QTimer(this)),
      m_restartDelay(RESTART_MIN_MS),
      m_debounce(new QTimer(this)),
      m_jobTimeout(new QTimer(this)),
      m_muteRetry(new QTimer(this)),
      m_muteRetryDelay(RESTART_MIN_MS)
{
    m_muteRetry->setSingleShot(true);
    connect(m_muteRetry, &QTimer::timeout, this, [this] {
        applyMute(true); // la commande relit toujours l'état et la source actuels
    });
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(DEBOUNCE_MS);
    connect(m_debounce, &QTimer::timeout, this, &MicSystem::refresh);
    m_restart->setSingleShot(true);
    connect(m_restart, &QTimer::timeout, this, [this] {
        startSubscribe();
        refresh();      // les événements perdus pendant l'absence de l'abonnement
    });
    m_jobTimeout->setSingleShot(true);
    m_jobTimeout->setInterval(PACTL_TIMEOUT_MS);
    connect(m_jobTimeout, &QTimer::timeout, this, [this] {
        if (m_job != nullptr) {
            m_job->kill();
        }
        finishJob(false);
    });
    connect(MicController::instance(), &MicController::systemMuteWanted, this, &MicSystem::applyMute);
    connect(MicController::instance(), &MicController::sourceChanged, this, &MicSystem::refresh);
}

MicSystem::~MicSystem()
{
    m_restart->stop();
    m_queue.clear();
    m_jobDone = nullptr;
    for (QProcess* process : { m_subscribe, m_job }) {
        if (process != nullptr) {
            process->disconnect(this);
            process->kill();
            process->waitForFinished(500);
        }
    }
}

void MicSystem::start()
{
    if (m_started) {
        return;
    }
    m_started = true;
    startSubscribe();
    refresh();
}

void MicSystem::startSubscribe()
{
    m_subscribe = new QProcess(this);
    m_subscribe->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(m_subscribe, &QProcess::readyReadStandardOutput, this, [this] {
        m_subscribeBuffer.append(m_subscribe->readAllStandardOutput());
        // Une ligne par événement, mais la lecture peut la couper en deux : n'examiner que les lignes entières.
        for (int end; (end = m_subscribeBuffer.indexOf('\n')) >= 0; ) {
            const QByteArray line = m_subscribeBuffer.left(end);
            m_subscribeBuffer.remove(0, end + 1);
            // Les clients et les flux changent sans cesse ; seuls comptent sources, sorties et serveur.
            if (line.contains("on source #") || line.contains("on sink #") || line.contains("on server #")) {
                m_debounce->start();
            }
        }
        if (m_subscribeBuffer.size() > 4096) {
            m_subscribeBuffer.clear();
        }
    });
    connect(m_subscribe, &QProcess::finished, this, [this] { subscribeEnded(false); });
    connect(m_subscribe, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            subscribeEnded(true);
        }
    });
    m_subscribeUp.start();
    m_subscribe->start(m_program, { QStringLiteral("subscribe") }, QIODevice::ReadOnly);
}

void MicSystem::subscribeEnded(bool programMissing)
{
    QProcess* process = m_subscribe;
    if (process == nullptr) {
        return;
    }
    m_subscribe = nullptr;
    m_subscribeBuffer.clear();
    process->disconnect(this);
    process->deleteLater();
    if (programMissing) {
        return;     // pactl absent : rien à relancer, la coupure reste interne à la console
    }
    if (m_subscribeUp.elapsed() >= RESTART_STABLE_MS) {
        m_restartDelay = RESTART_MIN_MS;
    }
    m_restart->start(m_restartDelay);
    m_restartDelay = qMin(m_restartDelay * 2, RESTART_MAX_MS);
}

void MicSystem::enqueue(const Job& job)
{
    if (job.mute) {
        m_queue.prepend(job);   // une commande locale passe avant les lectures en attente
    }
    else {
        m_queue.append(job);
    }
    runNext();
}

void MicSystem::runNext()
{
    if (m_job != nullptr || m_queue.isEmpty()) {
        return;
    }
    Job job = m_queue.takeFirst();
    if (job.mute) {
        MicController* controller = MicController::instance();
        const quint64 revision = controller->muteRevision();
        const bool muted = controller->muted();  // ne pas exécuter une ancienne notification arrivée en retard
        const QString source = m_appliedSource.isEmpty() ? QStringLiteral("@DEFAULT_SOURCE@") : m_appliedSource;
        m_muteQueued = false;
        job.arguments = { QStringLiteral("set-source-mute"), source, muted ? QStringLiteral("1") : QStringLiteral("0") };
        // Échec fermé : la coupure interne reste prioritaire jusqu'à l'application système réussie.
        job.done = [this, controller, revision](bool ok, const QByteArray&) {
            if (ok) {
                controller->systemMuteApplied(revision);
                m_muteRetry->stop();
                m_muteRetryDelay = RESTART_MIN_MS;
            }
            if ((!ok || controller->systemMutePending()) && !m_muteRetry->isActive()) {
                m_muteRetry->start(m_muteRetryDelay);
                m_muteRetryDelay = qMin(m_muteRetryDelay * 2, RESTART_MAX_MS);
            }
        };
    }
    m_jobDone = job.done;
    m_job = new QProcess(this);
    m_job->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(m_job, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        finishJob(status == QProcess::NormalExit && code == 0);
    });
    connect(m_job, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            finishJob(false);
        }
    });
    m_jobTimeout->start();
    m_job->start(m_program, job.arguments, QIODevice::ReadOnly);
}

void MicSystem::finishJob(bool ok)
{
    QProcess* process = m_job;
    if (process == nullptr) {
        return;
    }
    m_job = nullptr;
    m_jobTimeout->stop();
    process->disconnect(this);
    const QByteArray output = ok ? process->readAllStandardOutput() : QByteArray();
    if (process->state() != QProcess::NotRunning) {
        process->kill();
    }
    process->deleteLater();
    const auto done = std::move(m_jobDone);
    m_jobDone = nullptr;
    if (done) {
        done(ok, output);
    }
    runNext();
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
    if (m_refreshing) {
        m_refreshAgain = true;
        return;
    }
    m_refreshing = true;
    MicController* controller = MicController::instance();
    // Une commande locale attend éventuellement derrière ce relevé : l'appliquer avant de lire.
    if (controller->systemMutePending()) applyMute(controller->muted());
    struct Reading {
        quint64 revision = 0;
        QByteArray info;
        QByteArray sinks;
    };
    const auto reading = std::make_shared<Reading>();
    reading->revision = controller->muteRevision();
    const QStringList json { QStringLiteral("--format=json") };
    enqueue({ json + QStringList { QStringLiteral("info") }, false, [this, reading, json](bool ok, const QByteArray& info) {
        if (!ok || info.isEmpty()) {
            endRefresh();
            return;
        }
        reading->info = info;
        enqueue({ json + QStringList { QStringLiteral("list"), QStringLiteral("sinks") }, false,
                  [this, reading, json](bool sinksOk, const QByteArray& sinks) {
            reading->sinks = sinksOk ? sinks : QByteArray();
            enqueue({ json + QStringList { QStringLiteral("list"), QStringLiteral("sources") }, false,
                      [this, reading](bool sourcesOk, const QByteArray& sources) {
                applySnapshot(MicSnapshot::parse(reading->info, reading->sinks, sourcesOk ? sources : QByteArray()),
                              reading->revision);
                endRefresh();
            } });
        } });
    } });
}

void MicSystem::endRefresh()
{
    m_refreshing = false;
    if (m_refreshAgain) {
        m_refreshAgain = false;
        refresh();
    }
}

void MicSystem::applySnapshot(const MicSnapshot& snapshot, quint64 revision)
{
    if (!snapshot.valid) {
        return;
    }
    MicController* controller = MicController::instance();
    // Une sortie illisible ne dit pas que le casque est débranché.
    if (snapshot.headsetKnown) {
        controller->syncHeadset(snapshot.headset);
    }

    const QString source = chosenSource(snapshot);
    const bool headsetChosen = source == snapshot.headsetSource;
    const bool builtinChosen = source == snapshot.builtinSource;
    const bool muted = headsetChosen ? snapshot.headsetMuted
                     : builtinChosen ? snapshot.builtinMuted
                     : snapshot.defaultSourceMuted;
    // Faux : la source choisie n'a pas été lue avec un champ `mute`. Ce n'est pas « ouvert ».
    const bool known = headsetChosen ? snapshot.headsetMuteKnown
                     : builtinChosen ? snapshot.builtinMuteKnown
                     : snapshot.defaultSourceMuteKnown;
    const bool sameSource = m_appliedSource.isEmpty() || m_appliedSource == source;
    m_appliedSource = source;
    if (!sameSource && controller->muted() && !(known && muted)) {
        // Un casque branché ne rouvre jamais un micro coupé.
        applyMute(true);
    }
    else if (known) {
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
    if (m_muteQueued) {
        return;     // la commande en attente lira l'état au départ
    }
    m_muteQueued = true;
    Job job;
    job.mute = true;
    enqueue(job);
}
