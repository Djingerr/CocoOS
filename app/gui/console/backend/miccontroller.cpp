#include "miccontroller.h"

#include <QMetaObject>
#include <QSettings>

#include <cmath>

namespace {

const char* SEND_SETTING = "ConsoleUi/micSend";
const char* MUTED_SETTING = "ConsoleUi/micMuted";
const char* GAIN_SETTING = "ConsoleUi/micGain";
const char* SOURCE_SETTING = "ConsoleUi/micSource";
const char* BADGE_SETTING = "ConsoleUi/micBadge";
const char* VOICE_SETTING = "ConsoleUi/micVoiceAlert";
const char* INTRO_SETTING = "ConsoleUi/micIntroShown";

const double DEFAULT_GAIN = 0.7;
const double GAIN_STEP = 0.05;

const double RELEASE_DB_PER_MS = 60.0 / 300;
const qint64 PEAK_HOLD_MS = 1500;
const double PEAK_FALL_DB_PER_MS = 20.0 / 1000;
const qint64 STATE_DOWNGRADE_MS = 400;

const double VOICE_RMS_DB = -40;
const qint64 VOICE_WINDOW_MS = 1000;
const qint64 VOICE_MIN_MS = 400;
const qint64 VOICE_COOLDOWN_MS = 45000;
const qint64 FRAME_MS = 20;

} // namespace

double MicLevel::toDb(double linear)
{
    return linear > 0 ? qMax(FLOOR_DB, 20 * std::log10(linear)) : FLOOR_DB;
}

MicLevel::State MicLevel::stateFor(double db)
{
    return db < SILENCE_DB ? Silence
         : db < GOOD_FROM_DB ? TooLow
         : db < LOUD_FROM_DB ? Good
         : db < TOO_LOUD_FROM_DB ? Loud
         : TooLoud;
}

void MicBallistics::reset()
{
    *this = MicBallistics();
}

void MicBallistics::feed(double peakDb, qint64 nowMs)
{
    const qint64 elapsed = m_lastMs < 0 ? 0 : nowMs - m_lastMs;
    m_lastMs = nowMs;

    m_level = qMax(peakDb, qMax(MicLevel::FLOOR_DB, m_level - elapsed * RELEASE_DB_PER_MS));

    if (peakDb >= m_peak) {
        m_peak = peakDb;
        m_peakAtMs = nowMs;
    }
    else if (nowMs - m_peakAtMs > PEAK_HOLD_MS) {
        const qint64 falling = qMin(elapsed, nowMs - m_peakAtMs - PEAK_HOLD_MS);
        m_peak = qMax(m_level, m_peak - falling * PEAK_FALL_DB_PER_MS);
    }
}

void MicLevelState::reset()
{
    *this = MicLevelState();
}

MicLevel::State MicLevelState::update(double db, qint64 nowMs)
{
    const MicLevel::State wanted = MicLevel::stateFor(db);
    if (wanted >= m_state) {
        m_state = wanted;
        m_belowSinceMs = -1;
    }
    else if (m_belowSinceMs < 0) {
        m_belowSinceMs = nowMs;
    }
    else if (nowMs - m_belowSinceMs >= STATE_DOWNGRADE_MS) {
        m_state = wanted;
        m_belowSinceMs = -1;
    }
    return m_state;
}

void MicVoiceDetector::reset()
{
    m_loud.clear();
}

bool MicVoiceDetector::feed(double rmsDb, qint64 nowMs)
{
    if (m_firedAtMs >= 0 && nowMs - m_firedAtMs < VOICE_COOLDOWN_MS) {
        return false;
    }
    if (rmsDb > VOICE_RMS_DB) {
        m_loud.append(nowMs);
    }
    while (!m_loud.isEmpty() && nowMs - m_loud.first() >= VOICE_WINDOW_MS) {
        m_loud.removeFirst();
    }
    if (m_loud.size() * FRAME_MS < VOICE_MIN_MS) {
        return false;
    }
    m_loud.clear();
    m_firedAtMs = nowMs;
    return true;
}

MicController* MicController::instance()
{
    static MicController controller;
    return &controller;
}

MicController::MicController()
{
    const QSettings settings;
    m_sending = settings.value(SEND_SETTING, true).toBool();
    m_muted = settings.value(MUTED_SETTING, false).toBool();
    m_gain = qBound(0.0, settings.value(GAIN_SETTING, DEFAULT_GAIN).toDouble(), 1.0);
    m_source = qBound(int(Auto), settings.value(SOURCE_SETTING, int(Auto)).toInt(), int(Headset));
    m_badge = settings.value(BADGE_SETTING, true).toBool();
    m_voiceAlert = settings.value(VOICE_SETTING, true).toBool();
    m_introShown = settings.value(INTRO_SETTING, false).toBool();
}

void MicController::notifyChanged()
{
    // N'importe quel fil : QML ne doit l'apprendre que sur le sien.
    // Pendant le flux, ce fil est suspendu : ne pas accumuler des notifications par image.
    if (!m_changedPending.exchange(true)) {
        QMetaObject::invokeMethod(this, [this] {
            m_changedPending = false;
            emit changed();
        }, Qt::QueuedConnection);
    }
}

void MicController::setSending(bool sending)
{
    if (m_sending.exchange(sending) == sending) {
        return;
    }
    QSettings().setValue(SEND_SETTING, sending);
    emit sendWantedChanged();
    notifyChanged();
}

void MicController::setMuted(bool muted)
{
    bool stopped;
    {
        QMutexLocker locker(&m_controlLock);
        if (m_muted == muted) {
            return;
        }
        m_muted = muted;
        ++m_muteRevision;
        m_systemMutePending = true;
        stopped = muted && m_monitoring.exchange(false);
        QSettings().setValue(MUTED_SETTING, muted);
    }
    if (stopped) notifyMonitoringChanged(false);
    notifyChanged();
    emit systemMuteWanted(muted);
}

void MicController::syncSystemMute(bool systemMuted)
{
    syncSystemMute(systemMuted, muteRevision());
}

void MicController::syncSystemMute(bool systemMuted, quint64 revision)
{
    QMutexLocker locker(&m_controlLock);
    if (revision != m_muteRevision || m_systemMutePending) {
        return;
    }
    // Premier relevé : un micro coupé avant de quitter le reste, même si le système l'a rouvert.
    if (!m_systemSeen.exchange(true) && m_muted && !systemMuted) {
        ++m_muteRevision;
        m_systemMutePending = true;
        locker.unlock();
        emit systemMuteWanted(true);
        return;
    }
    if (m_muted == systemMuted) {
        return;
    }
    m_muted = systemMuted;
    const bool stopped = systemMuted && m_monitoring.exchange(false);
    QSettings().setValue(MUTED_SETTING, systemMuted);
    locker.unlock();
    if (stopped) notifyMonitoringChanged(false);
    notifyChanged();
}

void MicController::systemMuteApplied(quint64 revision)
{
    QMutexLocker locker(&m_controlLock);
    if (revision == m_muteRevision) m_systemMutePending = false;
}

void MicController::setGain(double gain)
{
    const double stepped = qRound(qBound(0.0, gain, 1.0) / GAIN_STEP) * GAIN_STEP;
    if (m_gain.exchange(stepped) == stepped) {
        return;
    }
    QSettings().setValue(GAIN_SETTING, stepped);
    notifyChanged();
}

bool MicController::setMonitoring(bool on)
{
    QMutexLocker locker(&m_controlLock);
    if (on && (m_context == NoContext || m_muted)) {
        return false;
    }
    const bool changed = m_monitoring.exchange(on) != on;
    locker.unlock();
    if (changed) notifyMonitoringChanged(on);
    return on;
}

bool MicController::monitoringAllowed() const
{
    QMutexLocker locker(&m_controlLock);
    return m_monitoring && !m_muted && m_context != NoContext;
}

void MicController::notifyMonitoringChanged(bool on)
{
    emit monitoringChanged(on);  // les récepteurs relisent l'état courant, pas cette ancienne valeur
    emit captureNeedChanged();
    notifyChanged();
}

void MicController::setMonitorContext(int context)
{
    const int valid = context == PanelContext || context == SettingsContext ? context : NoContext;
    QMutexLocker locker(&m_controlLock);
    const bool stopped = (valid == NoContext || m_context != valid) && m_monitoring.exchange(false);
    m_context = valid;
    locker.unlock();
    if (stopped) notifyMonitoringChanged(false);
}

void MicController::setObserved(bool observed)
{
    if (m_observed.exchange(observed) != observed) {
        emit captureNeedChanged();
    }
}

void MicController::setSource(int source)
{
    const int bounded = qBound(int(Auto), source, int(Headset));
    if (m_source.exchange(bounded) == bounded) {
        return;
    }
    QSettings().setValue(SOURCE_SETTING, bounded);
    emit sourceChanged();
    notifyChanged();
}

void MicController::setBadge(bool badge)
{
    if (m_badge.exchange(badge) != badge) {
        QSettings().setValue(BADGE_SETTING, badge);
        notifyChanged();
    }
}

void MicController::setVoiceAlert(bool alert)
{
    if (m_voiceAlert.exchange(alert) != alert) {
        QSettings().setValue(VOICE_SETTING, alert);
        notifyChanged();
    }
}

void MicController::setIntroShown(bool shown)
{
    if (m_introShown.exchange(shown) != shown) {
        QSettings().setValue(INTRO_SETTING, shown);
        notifyChanged();
    }
}

void MicController::setSupported(bool supported)
{
    if (m_supported.exchange(supported) != supported) {
        emit sendWantedChanged();
        notifyChanged();
    }
}

void MicController::setStatus(Status status)
{
    if (m_status.exchange(status) != status) {
        notifyChanged();
    }
}

void MicController::setHostReceiving(HostReceiving receiving)
{
    if (m_hostReceiving.exchange(receiving) != receiving) {
        notifyChanged();
    }
}

void MicController::publishLevel(double levelDb, double peakDb, MicLevel::State state)
{
    m_levelDb = levelDb;
    m_peakDb = peakDb;
    m_levelState = state;
    if (!m_levelPending.exchange(true)) {
        QMetaObject::invokeMethod(this, [this] {
            m_levelPending = false;
            emit levelChanged();
        }, Qt::QueuedConnection);
    }
}

void MicController::syncHeadset(bool headset)
{
    if (m_headset.exchange(headset) != headset) {
        notifyChanged();
    }
}

void MicController::raiseVoiceWhileMuted()
{
    m_voicePending = true;
    QMetaObject::invokeMethod(this, [this] { emit voiceWhileMuted(); }, Qt::QueuedConnection);
}
