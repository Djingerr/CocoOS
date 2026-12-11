#include "micstreamer.h"
#include "micsystem.h"

#include <QCryptographicHash>
#include <QDebug>
#include <QNetworkRequest>
#include <QProcess>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QTimer>
#include <QUrl>
#include <QWebSocket>

#include <QtMath>

#include <opus.h>

#include <cstring>

namespace {

const int SAMPLE_RATE = 48000;
const int BITRATE = 24000;
const int PCM_FRAME_BYTES = MicFrameBuilder::SAMPLES_PER_FRAME * int(sizeof(opus_int16));
const quint8 FRAME_VERSION = 1;

// Environ 100 ms de voix en attente d'envoi : au-delà, la trame est perdue (son seq aussi, le
// host saura dissimuler le trou). Une voix en retard est pire qu'un blanc.
const qint64 MAX_QUEUED_BYTES = 512;

// Codes de fermeture du host (docs/protocol.md).
const int CLOSE_NOT_STREAMING = 4403;
const int CLOSE_BUSY = 4409;
const int CLOSE_UNAVAILABLE = 4503;

// READY et STREAMING peuvent se croiser avec l'ouverture : on insiste un peu, pas indéfiniment.
const int MAX_REFUSALS = 5;
const qint64 STABLE_CONNECTION_MS = 10000;
// Reconnexions manquées avant de dire que le PC ne reçoit plus le micro (E4).
const int MAX_SILENT_FAILURES = 3;
// M'écouter : au-delà de 100 ms en attente, mieux vaut un trou qu'un retard qui s'accumule.
const qint64 MAX_MONITOR_QUEUED_BYTES = 9600;

// Poignée de main TLS + WebSocket : au-delà, le host est muet et l'on passe au repli habituel.
const int OPEN_TIMEOUT_MS = 10000;
// Le host n'envoie aucune donnée (protocol.md §3 bis) : seules des trames de contrôle (125 octets
// au plus) sont légitimes en entrée.
const qint64 MAX_INCOMING_BYTES = 1024;

// pw-record attend sans rien écrire quand aucune source n'existe.
const int SILENCE_TIMEOUT_MS = 2000;

} // namespace

MicFrameBuilder::MicFrameBuilder()
{
    int error = OPUS_OK;
    m_encoder = opus_encoder_create(SAMPLE_RATE, 1, OPUS_APPLICATION_VOIP, &error);
    if (error != OPUS_OK) {
        m_encoder = nullptr;
        return;
    }
    opus_encoder_ctl(m_encoder, OPUS_SET_BITRATE(BITRATE));
    opus_encoder_ctl(m_encoder, OPUS_SET_VBR(0));
}

MicFrameBuilder::~MicFrameBuilder()
{
    if (m_encoder != nullptr) {
        opus_encoder_destroy(m_encoder);
    }
}

void MicFrameBuilder::reset()
{
    m_pending.clear();
    m_sequence = 0;
    m_timestamp = 0;
    if (m_encoder != nullptr) {
        opus_encoder_ctl(m_encoder, OPUS_RESET_STATE);
    }
}

QVector<QByteArray> MicFrameBuilder::push(const QByteArray& pcm, const Options& options,
                                          QVector<Level>* levels, QByteArray* processed)
{
    QVector<QByteArray> frames;
    if (m_encoder == nullptr) {
        return frames;
    }

    m_pending.append(pcm);
    int offset = 0;
    opus_int16 samples[SAMPLES_PER_FRAME];
    while (m_pending.size() - offset >= PCM_FRAME_BYTES) {
        // Ici seulement : une lecture du tube peut couper un échantillon en deux.
        memcpy(samples, m_pending.constData() + offset, PCM_FRAME_BYTES);
        offset += PCM_FRAME_BYTES;

        double rawSquares = 0;
        int peak = 0;
        for (opus_int16& sample : samples) {
            rawSquares += double(sample) * sample;
            const int scaled = qBound(-32768, qRound(sample * options.gain), 32767);
            sample = options.muted ? 0 : opus_int16(scaled);
            peak = qMax(peak, qAbs(int(sample)));
        }
        if (levels != nullptr) {
            levels->append({ MicLevel::toDb(peak / 32768.0),
                             MicLevel::toDb(qSqrt(rawSquares / SAMPLES_PER_FRAME) / 32768.0) });
        }
        if (processed != nullptr) {
            processed->append(reinterpret_cast<const char*>(samples), PCM_FRAME_BYTES);
        }
        if (!options.encode) {
            continue;
        }

        QByteArray frame(MAX_FRAME_BYTES, Qt::Uninitialized);
        const int encoded = opus_encode(m_encoder, samples, SAMPLES_PER_FRAME,
                                        reinterpret_cast<unsigned char*>(frame.data()) + HEADER_BYTES,
                                        MAX_FRAME_BYTES - HEADER_BYTES);
        if (encoded <= 0) {
            continue;
        }

        uchar* header = reinterpret_cast<uchar*>(frame.data());
        header[0] = FRAME_VERSION;
        header[1] = 0;
        header[2] = uchar(m_sequence >> 8);
        header[3] = uchar(m_sequence);
        header[4] = uchar(m_timestamp >> 24);
        header[5] = uchar(m_timestamp >> 16);
        header[6] = uchar(m_timestamp >> 8);
        header[7] = uchar(m_timestamp);
        m_sequence++;
        m_timestamp += SAMPLES_PER_FRAME;

        frame.truncate(HEADER_BYTES + encoded);
        frames.append(frame);
    }
    m_pending.remove(0, offset);
    return frames;
}

MicStreamer::MicStreamer(QObject* parent)
    : QObject(parent),
      m_retryTimer(new QTimer(this)),
      m_silenceTimer(new QTimer(this)),
      m_openTimer(new QTimer(this)),
      m_openTimeoutMs(OPEN_TIMEOUT_MS),
      m_program(QStringLiteral("pw-record")),
      m_arguments({ QStringLiteral("--raw"),
                    QStringLiteral("--rate"), QString::number(SAMPLE_RATE),
                    QStringLiteral("--channels"), QStringLiteral("1"),
                    QStringLiteral("--format"), QStringLiteral("s16"),
                    QStringLiteral("--latency"), QStringLiteral("20ms"),
                    QStringLiteral("--media-role"), QStringLiteral("Communication"),
                    QStringLiteral("-") }),
      m_monitorProgram(QStringLiteral("pw-cat")),
      m_monitorArguments({ QStringLiteral("--playback"), QStringLiteral("--raw"),
                           QStringLiteral("--rate"), QString::number(SAMPLE_RATE),
                           QStringLiteral("--channels"), QStringLiteral("1"),
                           QStringLiteral("--format"), QStringLiteral("s16"),
                           QStringLiteral("--latency"), QStringLiteral("20ms"),
                           QStringLiteral("-") }),
      m_retryDelays({ 1000, 2000, 5000 })
{
    m_clock.start();
    // Le menu en jeu écrit depuis le fil principal : la commande nous arrive sur le nôtre.
    connect(MicController::instance(), &MicController::captureNeedChanged, this, &MicStreamer::updateCapture);
    connect(MicController::instance(), &MicController::monitoringChanged, this, &MicStreamer::updateMonitor);
    connect(MicController::instance(), &MicController::retryWanted, this, &MicStreamer::retry);

    m_retryTimer->setSingleShot(true);
    connect(m_retryTimer, &QTimer::timeout, this, &MicStreamer::connectToHost);

    m_silenceTimer->setSingleShot(true);
    m_silenceTimer->setInterval(SILENCE_TIMEOUT_MS);
    connect(m_silenceTimer, &QTimer::timeout, this, &MicStreamer::failCapture);

    m_openTimer->setSingleShot(true);
    connect(m_openTimer, &QTimer::timeout, this, [this] {
        qWarning() << "MicStreamer: le host ne répond pas à l'ouverture";
        closeSocket();
        onDisconnected();
    });
}

MicStreamer::~MicStreamer()
{
    stopMonitor();
    stop();
    stopCapture();
}

void MicStreamer::setCaptureCommand(const QString& program, const QStringList& arguments)
{
    m_program = program;
    m_arguments = arguments;
}

void MicStreamer::setRetryDelays(const QVector<int>& delaysMs)
{
    m_retryDelays = delaysMs;
}

void MicStreamer::setMonitorCommand(const QString& program, const QStringList& arguments)
{
    m_monitorProgram = program;
    m_monitorArguments = arguments;
}

void MicStreamer::startSystem()
{
    if (m_system == nullptr) {
        m_system = new MicSystem(this);
        connect(m_system, &MicSystem::captureTargetChanged, this, &MicStreamer::setCaptureTarget);
        m_system->start();
    }
}

void MicStreamer::retry()
{
    // « Réessayer » agit tout de suite, même quand une reprise est déjà programmée : après des
    // reconnexions manquées, m_wanted reste vrai et le délai suivant court encore.
    if (m_token.isEmpty() || m_socketUp) {
        return;
    }
    m_retryTimer->stop();
    m_wanted = true;
    m_retryIndex = 0;
    m_refusals = 0;
    m_failures = 0;
    connectToHost();
}

void MicStreamer::start(const QString& host, quint16 port, const QString& token, const QString& pinnedFingerprint)
{
    if (m_wanted) {
        return;
    }
    if (host.isEmpty() || token.isEmpty() || pinnedFingerprint.isEmpty() || !m_builder.isValid()) {
        qWarning() << "MicStreamer: démarrage refusé (host, token, empreinte ou encodeur manquant)";
        return;
    }

    m_host = host;
    m_port = port;
    m_token = token;
    m_pinned = pinnedFingerprint;
    m_wanted = true;
    m_retryIndex = 0;
    m_refusals = 0;
    m_failures = 0;
    connectToHost();
}

void MicStreamer::stop()
{
    m_wanted = false;
    m_retryTimer->stop();
    m_socketUp = false;
    closeSocket();
    updateCapture();
    m_token.clear();
    MicController::instance()->setStatus(MicController::Inactive);
    MicController::instance()->setHostReceiving(MicController::ReceivingUnknown);
}

void MicStreamer::connectToHost()
{
    if (!m_wanted) {
        return;
    }
    closeSocket();
    MicController::instance()->setStatus(MicController::Connecting);

    m_socket = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
    m_socket->setMaxAllowedIncomingFrameSize(MAX_INCOMING_BYTES);
    m_socket->setMaxAllowedIncomingMessageSize(MAX_INCOMING_BYTES);
    connect(m_socket, &QWebSocket::connected, this, &MicStreamer::onConnected);
    connect(m_socket, &QWebSocket::disconnected, this, &MicStreamer::onDisconnected);
    // Un échec avant la connexion n'émet pas toujours disconnected.
    connect(m_socket, &QWebSocket::errorOccurred, this, [this] {
        if (m_socket != nullptr && m_socket->state() == QAbstractSocket::UnconnectedState) {
            onDisconnected();
        }
    });
    connect(m_socket, &QWebSocket::sslErrors, this, [this](const QList<QSslError>&) {
        const QByteArray seen = m_socket->sslConfiguration().peerCertificate()
                                    .digest(QCryptographicHash::Sha256).toHex();
        if (QString::fromLatin1(seen).compare(m_pinned, Qt::CaseInsensitive) == 0) {
            m_socket->ignoreSslErrors();
        }
        else {
            // Le host a changé ou quelqu'un s'interpose : réessayer n'y changerait rien.
            qWarning() << "MicStreamer: certificat du host inattendu — refus";
            stop();
            MicController::instance()->setStatus(MicController::Unavailable);
        }
    });

    // Sans autorité de confiance, tout certificat passe par le contrôle d'empreinte ci-dessus,
    // avant que le token ne parte dans la poignée de main.
    QSslConfiguration ssl = QSslConfiguration::defaultConfiguration();
    ssl.setCaCertificates({});
    m_socket->setSslConfiguration(ssl);

    QUrl url;
    url.setScheme(QStringLiteral("wss"));
    url.setHost(m_host);
    url.setPort(m_port);
    url.setPath(QStringLiteral("/v1/mic"));
    QNetworkRequest request(url);
    request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    m_openTimer->start(m_openTimeoutMs);
    m_socket->open(request);
}

void MicStreamer::onConnected()
{
    m_openTimer->stop();
    m_retryIndex = 0;
    m_connectedFor.start();
    m_builder.reset();
    m_socketUp = true;
    m_failures = 0;
    updateCapture();
    // Une capture déjà ouverte (page Réglages) ne redit pas « active » d'elle-même.
    if (m_captured) {
        MicController::instance()->setStatus(MicController::Active);
        MicController::instance()->setHostReceiving(MicController::ReceivingOk);
    }
}

void MicStreamer::onDisconnected()
{
    m_openTimer->stop();
    if (m_retryTimer->isActive()) {
        return;     // erreur puis disconnected : la même coupure, déjà prise en compte
    }
    const int code = m_socket != nullptr ? int(m_socket->closeCode()) : 0;
    const bool lasted = m_connectedFor.isValid() && m_connectedFor.elapsed() >= STABLE_CONNECTION_MS;
    m_connectedFor.invalidate();
    m_socketUp = false;
    updateCapture();

    if (!m_wanted) {
        return;
    }
    if (code == CLOSE_UNAVAILABLE) {
        m_wanted = false;
        MicController::instance()->setStatus(MicController::Unavailable);
        MicController::instance()->setHostReceiving(MicController::ReceivingFailed);
        return;
    }
    if (code == CLOSE_NOT_STREAMING || code == CLOSE_BUSY) {
        m_refusals = lasted ? 1 : m_refusals + 1;
        if (m_refusals >= MAX_REFUSALS) {
            m_wanted = false;
            MicController::instance()->setStatus(MicController::Inactive);
            MicController::instance()->setHostReceiving(MicController::ReceivingFailed);
            return;
        }
    }
    if (++m_failures >= MAX_SILENT_FAILURES) {
        MicController::instance()->setHostReceiving(MicController::ReceivingFailed);
    }
    scheduleRetry();
}

void MicStreamer::scheduleRetry()
{
    MicController::instance()->setStatus(MicController::Connecting);
    m_retryTimer->start(m_retryDelays.value(m_retryIndex, m_retryDelays.last()));
    m_retryIndex = qMin(m_retryIndex + 1, m_retryDelays.size() - 1);
}

void MicStreamer::updateCapture()
{
    const bool needed = m_socketUp || MicController::instance()->localCaptureWanted();
    if (needed && m_capture == nullptr) {
        startCapture();
    }
    else if (!needed) {
        stopCapture();
        m_ballistics.reset();
        m_levelState.reset();
        MicController::instance()->publishLevel(MicLevel::FLOOR_DB, MicLevel::FLOOR_DB, MicLevel::Silence);
    }
}

void MicStreamer::setCaptureTarget(const QString& target)
{
    m_target = target;
    if (m_capture != nullptr) {
        startCapture();
    }
}

void MicStreamer::updateMonitor(bool)
{
    // Un booléen émis depuis un autre fil peut être périmé : seule la permission actuelle compte.
    if (!MicController::instance()->monitoringAllowed()) {
        stopMonitor();
        return;
    }
    if (m_monitor != nullptr) {
        return;
    }
    m_monitor = new QProcess(this);
    m_monitor->setObjectName(QStringLiteral("microMonitor"));
    m_monitor->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(m_monitor, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        MicController::instance()->setMonitoring(false);
    });
    connect(m_monitor, &QProcess::finished, this, [this] {
        MicController::instance()->setMonitoring(false);
    });
    m_monitor->start(m_monitorProgram, m_monitorArguments, QIODevice::WriteOnly);
}

void MicStreamer::stopMonitor()
{
    if (m_monitor == nullptr) {
        return;
    }
    QProcess* monitor = m_monitor;
    m_monitor = nullptr;
    monitor->disconnect(this);
    monitor->closeWriteChannel();
    monitor->kill();
    monitor->waitForFinished(500);
    monitor->deleteLater();
}

void MicStreamer::publish(const QVector<MicFrameBuilder::Level>& levels)
{
    MicController* controller = MicController::instance();
    const qint64 now = m_clock.elapsed();
    MicLevel::State state = MicLevel::Silence;
    const bool observed = controller->observed() || controller->monitorContext() != MicController::NoContext;
    for (const MicFrameBuilder::Level& level : levels) {
        if (m_wanted && controller->muted() && controller->voiceAlert()) {
            if (m_voice.feed(level.rawRmsDb, now)) {
                controller->raiseVoiceWhileMuted();
            }
        }
        else {
            m_voice.reset();
        }
        if (observed) {
            m_ballistics.feed(level.peakDb, now);
            state = m_levelState.update(m_ballistics.levelDb(), now);
        }
    }
    if (observed && !levels.isEmpty() && now >= m_nextLevelAt) {
        m_nextLevelAt = now + 34;  // au plus 30 publications/s, même si le tube livre plusieurs trames
        controller->publishLevel(m_ballistics.levelDb(), m_ballistics.peakDb(), state);
    }
}

void MicStreamer::startCapture()
{
    stopCapture();
    m_captured = false;
    m_capture = new QProcess(this);
    m_capture->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(m_capture, &QProcess::readyReadStandardOutput, this, &MicStreamer::sendCaptured);
    connect(m_capture, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            failCapture();
        }
    });
    connect(m_capture, &QProcess::finished, this, [this] {
        failCapture();
    });
    m_silenceTimer->start();
    QStringList arguments = m_arguments;
    if (!m_target.isEmpty()) {
        arguments.prepend(m_target);
        arguments.prepend(QStringLiteral("--target"));
    }
    m_capture->start(m_program, arguments, QIODevice::ReadOnly);
}

void MicStreamer::stopCapture()
{
    m_silenceTimer->stop();
    if (m_capture == nullptr) {
        return;
    }
    QProcess* capture = m_capture;
    m_capture = nullptr;
    capture->disconnect(this);
    capture->kill();
    capture->waitForFinished(500);
    capture->deleteLater();
}

void MicStreamer::sendCaptured()
{
    if (m_capture == nullptr) {
        return;
    }
    const QByteArray pcm = m_capture->readAllStandardOutput();
    if (pcm.isEmpty()) {
        return;
    }
    m_captured = true;
    m_silenceTimer->start();  // surveiller aussi une capture bloquée après son premier bloc
    MicController* controller = MicController::instance();
    if (m_socketUp && controller->status() != MicController::Active) {
        controller->setStatus(MicController::Active);
        controller->setHostReceiving(MicController::ReceivingOk);
    }

    MicFrameBuilder::Options options;
    options.gain = controller->gain();
    options.muted = controller->muted();
    options.encode = m_socketUp && m_socket != nullptr;
    QVector<MicFrameBuilder::Level> levels;
    QByteArray processed;
    const QVector<QByteArray> frames = m_builder.push(pcm, options, &levels,
                                                      m_monitor != nullptr ? &processed : nullptr);
    publish(levels);
    if (m_monitor != nullptr && controller->monitoringAllowed()) {
        // Le tube de capture peut livrer un gros bloc après un relevé pactl : ne garder que les
        // trames les plus récentes qui tiennent dans la limite, file existante comprise.
        const qint64 room = qMax<qint64>(0, MAX_MONITOR_QUEUED_BYTES - m_monitor->bytesToWrite());
        const qint64 bytes = qMin<qint64>(processed.size(), room / PCM_FRAME_BYTES * PCM_FRAME_BYTES);
        if (bytes > 0) m_monitor->write(processed.right(bytes));
    }
    if (m_socket == nullptr) {
        return;
    }
    for (const QByteArray& frame : frames) {
        if (!controller->sending() || !controller->supported()) {
            break;
        }
        if (m_socket->bytesToWrite() <= MAX_QUEUED_BYTES) {
            m_socket->sendBinaryMessage(frame);
        }
    }
}

void MicStreamer::failCapture()
{
    qWarning() << "MicStreamer: capture impossible avec" << m_program;
    stopCapture();
    MicController::instance()->setMonitoring(false);
    MicController::instance()->publishLevel(MicLevel::FLOOR_DB, MicLevel::FLOOR_DB, MicLevel::Silence);
    // Hors session (vu-mètre, M'écouter des Réglages), rien ne part vers le PC : l'état du micro
    // ne change pas, la prochaine demande de capture réessaie.
    if (!m_wanted) {
        return;
    }
    // Pas de micro ici : réessayer ne changerait rien avant le prochain lancement.
    m_wanted = false;
    m_socketUp = false;
    m_retryTimer->stop();
    closeSocket();
    MicController::instance()->setStatus(MicController::NoDevice);
    MicController::instance()->setHostReceiving(MicController::ReceivingFailed);
}

void MicStreamer::closeSocket()
{
    if (m_socket == nullptr) {
        return;
    }
    QWebSocket* socket = m_socket;
    m_socket = nullptr;
    m_openTimer->stop();
    socket->disconnect(this);
    // close() vide d'abord les trames déjà en file : après une coupure de confidentialité, elles
    // ne doivent pas partir. Sans rien en file (ou pas encore connecté), la fermeture reste polie.
    if (socket->state() == QAbstractSocket::ConnectedState && socket->bytesToWrite() == 0) {
        socket->close();
    }
    else {
        socket->abort();
    }
    socket->deleteLater();
}
