#include "systemstatus.h"

// SystemStatus sous Windows : volume (Core Audio), batterie, veille et extinction. La partie
// commune à tous les systèmes est dans systemstatus.cpp, celle de Linux dans systemstatus_linux.cpp.
// Laissés à Windows, donc masqués dans l'interface (-1 ou vide) :
//   - la luminosité (seul un écran intégré la règle, par WMI) ;
//   - le signal Wi-Fi : depuis Windows 11 24H2, le lire demande à l'utilisateur sa position ;
//   - la touche power.

#include <windows.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <powrprof.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace {

// Éteindre ou redémarrer demande ce privilège, que tout compte possède mais qui est inactif.
bool enableShutdownPrivilege()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token)) {
        return false;
    }
    TOKEN_PRIVILEGES privileges = {};
    privileges.PrivilegeCount = 1;
    privileges.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    const bool ok = LookupPrivilegeValueW(nullptr, L"SeShutdownPrivilege", &privileges.Privileges[0].Luid)
                    && AdjustTokenPrivileges(token, FALSE, &privileges, 0, nullptr, nullptr)
                    && GetLastError() == ERROR_SUCCESS;
    CloseHandle(token);
    return ok;
}

}

// Volume et alimentation, dans un fil à eux, comme sous Linux : pendant le flux, le fil principal ne
// traite plus les événements de Qt, et la mise en veille ne rend la main qu'au réveil.
class SystemCommands : public QObject
{
public:
    explicit SystemCommands(SystemStatus* status) : m_status(status)
    {
        DEVICE_NOTIFY_SUBSCRIBE_PARAMETERS parameters = { &SystemCommands::powerChanged, status };
        if (PowerRegisterSuspendResumeNotification(DEVICE_NOTIFY_CALLBACK, &parameters, &m_resumeWatch) != ERROR_SUCCESS) {
            m_resumeWatch = nullptr;
            qWarning("SystemStatus: réveil de Windows non suivi");
        }
    }

    ~SystemCommands() override      // (dans son fil : QThread::finished, deleteLater)
    {
        if (m_resumeWatch != nullptr) {
            PowerUnregisterSuspendResumeNotification(m_resumeWatch);
        }
        if (m_comReady) {
            CoUninitialize();
        }
    }

    void readVolume(quint64 gen)
    {
        int percent = -1;
        BOOL muted = FALSE;
        float level = 0.0f;
        if (ComPtr<IAudioEndpointVolume> output = defaultOutput();
                output && SUCCEEDED(output->GetMasterVolumeLevelScalar(&level)) && SUCCEEDED(output->GetMute(&muted))) {
            percent = qBound(0, qRound(level * 100.0f), 100);
        }
        SystemStatus* status = m_status;
        const bool isMuted = percent >= 0 && muted;
        QMetaObject::invokeMethod(status, [status, percent, isMuted, gen] { status->volumeRead(percent, isMuted, gen); },
                                  Qt::QueuedConnection);
    }

    // `percent`, `mute` : -1, inchangé.
    void write(int percent, int mute, quint64 gen)
    {
        if (ComPtr<IAudioEndpointVolume> output = defaultOutput()) {
            if (percent >= 0) {
                output->SetMasterVolumeLevelScalar(percent / 100.0f, nullptr);
            }
            if (mute >= 0) {
                output->SetMute(mute, nullptr);
            }
        }
        readVolume(gen);    // la vraie valeur, réussite ou non
    }

    void power(const QString& action)
    {
        bool ok = enableShutdownPrivilege();
        if (ok && action == QLatin1String("suspend")) {
            ok = SetSuspendState(FALSE, FALSE, FALSE);
        }
        else if (ok) {
            // Jamais EWX_FORCE : un programme au travail non enregistré peut encore retenir Windows.
            ok = ExitWindowsEx(action == QLatin1String("reboot") ? EWX_REBOOT : EWX_POWEROFF,
                               SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_FLAG_PLANNED);
        }
        if (!ok) {
            const QString error = qt_error_string(int(GetLastError()));
            qWarning("SystemStatus: %s refused (%s)", qPrintable(action), qPrintable(error));
            SystemStatus* status = m_status;
            QMetaObject::invokeMethod(status, [status, action, error] { emit status->powerFailed(action, error); },
                                      Qt::QueuedConnection);
        }
    }

private:
    // La sortie son du moment : redemandée à chaque fois, elle change avec un casque branché.
    ComPtr<IAudioEndpointVolume> defaultOutput()
    {
        if (!m_comReady) {
            m_comReady = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        }
        ComPtr<IMMDeviceEnumerator> devices;
        ComPtr<IMMDevice> device;
        ComPtr<IAudioEndpointVolume> volume;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices)))
                || FAILED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &device))
                || FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                                           reinterpret_cast<void**>(volume.GetAddressOf())))) {
            return nullptr;
        }
        return volume;
    }

    static ULONG CALLBACK powerChanged(PVOID context, ULONG type, PVOID)
    {
        if (type == PBT_APMRESUMEAUTOMATIC) {
            QMetaObject::invokeMethod(static_cast<SystemStatus*>(context), &SystemStatus::resumed, Qt::QueuedConnection);
        }
        return ERROR_SUCCESS;
    }

    SystemStatus* m_status;
    HPOWERNOTIFY m_resumeWatch = nullptr;
    bool m_comReady = false;
};

QObject* SystemStatus::createCommands()
{
    m_commands = new SystemCommands(this);
    return m_commands;
}

void SystemStatus::watchSystem()
{
    // Le réveil est suivi par SystemCommands.
}

QStringList SystemStatus::readPowerActions()
{
    QStringList actions;
    if (IsPwrSuspendAllowed()) {        // (faux sur un PC en « veille moderne »)
        actions << QStringLiteral("suspend");
    }
    return actions << QStringLiteral("reboot") << QStringLiteral("poweroff");
}

void SystemStatus::power(const QString& action)
{
    if (!m_powerActions.contains(action)) {
        qWarning("SystemStatus: unavailable power action %s", qPrintable(action));
        emit powerFailed(action, QStringLiteral("unavailable"));
        return;
    }
    SystemCommands* commands = m_commands;
    QMetaObject::invokeMethod(commands, [commands, action] { commands->power(action); }, Qt::QueuedConnection);
}

int SystemStatus::readSystemBattery(bool* charging, QVariantMap* details)
{
    *charging = false;
    *details = { { QStringLiteral("minutes"), -1 }, { QStringLiteral("watts"), -1.0 } };
    SYSTEM_POWER_STATUS power;
    // 128 : pas de batterie ; 255 : état inconnu.
    if (!GetSystemPowerStatus(&power) || (power.BatteryFlag & 128) || power.BatteryLifePercent > 100) {
        return -1;
    }
    *charging = power.BatteryFlag & 8;
    const bool plugged = power.ACLineStatus == 1;
    (*details)[QStringLiteral("status")] = *charging ? QStringLiteral("Charging")
                                           : !plugged ? QStringLiteral("Discharging")
                                           : power.BatteryLifePercent == 100 ? QStringLiteral("Full")
                                                                             : QStringLiteral("Not charging");
    if (!plugged && power.BatteryLifeTime != DWORD(-1)) {
        (*details)[QStringLiteral("minutes")] = int(power.BatteryLifeTime / 60);
    }
    return power.BatteryLifePercent;
}

QVariantMap SystemStatus::readWifi()
{
    return {};
}

int SystemStatus::readBrightness()
{
    return -1;
}

void SystemStatus::setBrightness(int)
{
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
