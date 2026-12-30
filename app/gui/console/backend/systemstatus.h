#pragma once

// SystemStatus — état de la console : niveau de la batterie et force du signal
// Wi-Fi (barre haute), actions d'alimentation (menu Home). Compilé dans le build
// `embedded` seulement, comme le reste de app/gui/console/ (singleton QML `SystemStatus`).
//
// Un fichier par système, le reste en commun (systemstatus.cpp) : systemstatus_linux.cpp et
// systemstatus_win.cpp. Sources sous Linux, toutes génériques (rien de propre à une carte) :
//   - batterie : /sys/class/power_supply (première batterie du système) ;
//   - Wi-Fi    : NetworkManager, par D-Bus (point d'accès actif du premier adaptateur) ;
//   - alimentation : systemd-logind, par D-Bus (veille, redémarrage, extinction, et
//     sortie de suspension : signal PrepareForSleep) ;
//   - réseau vers le PC : temps d'ouverture d'une connexion TCP vers son port HTTP
//     Moonlight (un aller-retour), mesuré toutes les 3 s tant qu'on le demande ;
//   - luminosité : /sys/class/backlight (lecture), logind SetBrightness (écriture,
//     sans droits root) ; volume : wpctl (PipeWire / WirePlumber).
// Volume et luminosité se règlent depuis n'importe quel fil (menu en jeu) : les commandes
// partent d'un fil à elles, qui tourne aussi pendant le flux (CPP-04).
// Une valeur de -1 signifie « pas de donnée » : la barre haute masque l'indicateur.

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>
#include <QThread>
#include <QVector>
#ifdef Q_OS_LINUX
#include <QDBusUnixFileDescriptor>
#endif

#include <atomic>

class ComputerManager;
class QProcess;
class QScreen;
class QTcpSocket;
class SystemCommands;

class SystemStatus : public QObject
{
    Q_OBJECT

    Q_PROPERTY(int batteryPercent READ batteryPercent NOTIFY changed)   // 0 à 100, -1 sans batterie
    Q_PROPERTY(bool charging READ charging NOTIFY changed)              // la batterie est en charge
    Q_PROPERTY(int signalStrength READ signalStrength NOTIFY changed)   // 0 à 4, -1 sans Wi-Fi
    // Détails de la batterie, -1 quand le pilote ne les donne pas : { minutes (avant d'être
    // vide, ou pleine en charge), watts (puissance qui sort ou entre), status (celui du
    // noyau : "Charging", "Discharging", "Full", "Not charging") }.
    Q_PROPERTY(QVariantMap batteryDetails READ batteryDetails NOTIFY changed)
    // Réseau Wi-Fi associé : { ssid, strength (0 à 100), secured, frequency (MHz),
    // bitrate (débit du lien, Mb/s ; 0 s'il est inconnu) } ; vide sans Wi-Fi.
    Q_PROPERTY(QVariantMap wifi READ wifi NOTIFY changed)
    // Nom de la console (celui de la machine), pour les Réglages.
    Q_PROPERTY(QString deviceName READ deviceName CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)       // de CocoOS (version.h)
    // Actions d'alimentation que logind autorise sans mot de passe, parmi
    // "suspend", "reboot", "poweroff" (lues une fois, par start()).
    Q_PROPERTY(QStringList powerActions READ powerActions NOTIFY changed)
    // CocoOS est une application qu'on ouvre et qu'on quitte (Windows), pas la machine entière.
    Q_PROPERTY(bool desktopApp READ desktopApp CONSTANT)
    // Réseau vers le PC sondé (probeHost) : latence (médiane) et gigue, en ms ; -1 sans mesure.
    Q_PROPERTY(int latencyMs READ latencyMs NOTIFY networkChanged)
    Q_PROPERTY(int jitterMs READ jitterMs NOTIFY networkChanged)
    // Luminosité de l'écran et volume de la sortie son, en % ; -1 si non réglable.
    Q_PROPERTY(int brightness READ brightness NOTIFY changed)
    Q_PROPERTY(int volume READ volume NOTIFY changed)
    // Sortie son coupée (wpctl « [MUTED] ») ; toute hausse du volume la rétablit.
    Q_PROPERTY(bool muted READ muted NOTIFY changed)
    // Fréquence de rafraîchissement de l'écran principal (Hz ; <= 0 si inconnue).
    Q_PROPERTY(qreal refreshRate READ refreshRate NOTIFY refreshRateChanged)

public:
    explicit SystemStatus(QObject* parent = nullptr);
    ~SystemStatus() override;

    // Premiers relevés (D-Bus, synchrones) puis rafraîchissement régulier. Appelé à la
    // fin de l'animation de démarrage : rien ne doit bloquer le fil GUI pendant celle-ci.
    Q_INVOKABLE void start();

    int batteryPercent() const { return m_batteryPercent; }
    bool charging() const { return m_charging; }
    int signalStrength() const { return m_signalStrength; }
    QVariantMap batteryDetails() const { return m_batteryDetails; }
    QVariantMap wifi() const { return m_wifi; }
    QString deviceName() const;
    QString version() const;
    // Place libre sur le disque du système, en octets (-1 si inconnue) : lue à la demande.
    QStringList powerActions() const { return m_powerActions; }
#ifdef Q_OS_WIN
    bool desktopApp() const { return true; }
#else
    bool desktopApp() const { return false; }
#endif
    int latencyMs() const { return m_latencyMs; }
    int jitterMs() const { return m_jitterMs; }
    int brightness() const { return m_brightness; }
    int volume() const { return m_volume; }
    bool muted() const { return m_muted; }
    qreal refreshRate() const { return m_refreshRate; }

    Q_INVOKABLE void setBrightness(int percent);
    // Variable d'environnement (réglages de debug, ex. COCOOS_BOOT_SPEED) ; vide si absente.
    Q_INVOKABLE QString env(const QString& name) const { return qEnvironmentVariable(name.toUtf8().constData()); }
    Q_INVOKABLE void setVolume(int percent);
    Q_INVOKABLE void setMuted(bool muted);

    // Sonde le PC `hostName` connu de `computerManager` (le singleton QML), jusqu'à
    // stopProbing(). Les mesures repartent de zéro.
    Q_INVOKABLE void probeHost(QObject* computerManager, const QString& hostName);
    Q_INVOKABLE void stopProbing();
    // Adresse (sans port) du PC `hostName` connu de `computerManager` ; vide s'il n'en a pas.
    Q_INVOKABLE QString hostAddress(QObject* computerManager, const QString& hostName) const;
    // Code QR de `text` : une chaîne de « 0 » / « 1 » par ligne de modules (correction M).
    Q_INVOKABLE QStringList qrRows(const QString& text) const;
    // Développement (COCOOS_FRAMES) : les animations QML qui tournent sous `root`, « id.propriété »
    // de ce qu'elles animent ; une seule au repos suffit à faire redessiner tout l'écran.
    Q_INVOKABLE QStringList runningAnimations(QObject* root) const;

    // Latence (médiane) et gigue (écart moyen entre mesures successives) d'une série
    // de temps d'aller-retour, en ms.
    static int median(QList<int> samples);
    static int jitter(const QList<int>& samples);

    // Met la console en veille, la redémarre ou l'éteint ("suspend", "reboot", "poweroff").
    Q_INVOKABLE void power(const QString& action);

    // Remise à zéro : tout ce que la console a écrit dans ses dossiers de données et de cache (profils,
    // mesures, journaux, images), sauf qmlcache, qui ne dit rien de personne. Le journal repart de zéro.
    Q_INVOKABLE void eraseUserFiles();
    static void eraseFiles(const QString& data, const QString& cache);
    // Les captures d'écran prises en jeu (Images/CocoOS). Jamais dans eraseUserFiles() : elles ne
    // s'effacent que si l'utilisateur l'a demandé. Reconnues à leur nom, le reste du dossier n'est pas à nous.
    Q_INVOKABLE bool hasShots() const;
    Q_INVOKABLE void eraseShots();
    static QStringList shotsIn(const QString& folder);
    static void eraseShotsIn(const QString& folder);
    // Le vrai chemin d'un dossier qu'on peut vider ; vide s'il est absent, relatif, ou s'il contient le
    // dossier personnel (la racine aussi).
    static QString erasableFolder(const QString& folder);

    // Niveau de la première batterie système sous `powerSupplyDir`, -1 s'il n'y en a
    // pas ; `charging` dit si elle est en charge, `details` reçoit batteryDetails.
    static int readBattery(const QString& powerSupplyDir, bool* charging, QVariantMap* details);
    // Force du signal NetworkManager (0 à 100) convertie en 0 à 4 barres.
    static int barsForStrength(int percent);
    // Conversion luminosité [5, 100] % → niveau brut [1, max] (-1 si max <= 0) et lecture sysfs.
    static int rawBrightnessForPercent(int percent, int max);
    static int readBrightnessPercent(const QString& backlightDir);
    static int parseWpctlVolume(const QByteArray& output);

    void setWpctlProgram(const QString& program, int timeoutMs = 2000);
    void readVolume();

signals:
    void changed();
    void networkChanged();
    void refreshRateChanged();
    void resumed();             // le système sort de suspension (logind)
    void powerFailed(const QString& action, const QString& error);

private slots:
    void refresh();
    void probe();
    void onPrepareForSleep(bool start);

private:
    // Ce que chaque système fournit (systemstatus_linux.cpp, systemstatus_win.cpp).
    QObject* createCommands();                  // remplit m_commands
    void watchSystem();                         // sortie de veille, touche power
    static QVariantMap readWifi();
    static QStringList readPowerActions();
    static int readSystemBattery(bool* charging, QVariantMap* details);
    static int readBrightness();
    struct Reading { int battery = -1; bool charging = false; QVariantMap details, wifi; };
    static Reading read();
    void apply(const Reading& reading);
    static QString backlightDir();
    void bindPrimaryScreen(QScreen* screen);
    void updateRefreshRate(qreal rate);
    // `changed` sur le fil de l'objet : les liaisons QML ne supportent pas un autre fil.
    void notifyChanged();
    void writeVolume(int percent, int mute);    // -1 : inchangé
    // Retours du fil des commandes (sur ce fil-ci).
    void volumeRead(int volume, bool muted, quint64 gen);
    void brightnessDone(const QString& backlight, quint64 gen, const QString& error);
    friend class SystemCommands;
#ifdef Q_OS_LINUX
    void holdPowerKey();
    QDBusUnixFileDescriptor m_powerKeyLock;
#endif
    QMetaObject::Connection m_refreshConn;
    qreal m_refreshRate = 0.0;

    QTimer m_timer;
    int m_batteryPercent = -1;
    bool m_charging = false;
    int m_signalStrength = -1;
    QVariantMap m_batteryDetails;
    QVariantMap m_wifi;
    QStringList m_powerActions;
    bool m_started = false;
    bool m_reading = false;                     // relevé en cours, dans m_commandsThread
    std::atomic<int> m_brightness { -1 };
    std::atomic<quint64> m_brightnessGen { 0 };
    std::atomic<bool> m_brightnessInFlight { false };
    std::atomic<int> m_volume { -1 };
    std::atomic<bool> m_muted { false };
    std::atomic<quint64> m_volumeGen { 0 };     // une lecture plus ancienne qu'un réglage est ignorée
    QThread m_commandsThread;
    SystemCommands* m_commands = nullptr;       // volume et luminosité, dans m_commandsThread
    QObject* m_commandsObject = nullptr;        // le même, sans connaître sa classe (systemstatus.cpp)

    void finishProbe(int rttMs);
    void recordProbeFailure();
    void cancelProbeSocket();

    QTimer m_probeTimer;
    QPointer<ComputerManager> m_probeManager;
    QString m_probeHost;
    QTcpSocket* m_probeSocket = nullptr;
    QElapsedTimer m_probeClock;
    QList<int> m_samples;
    quint64 m_probeGeneration = 0;
    int m_probeFailures = 0;
    int m_latencyMs = -1;
    int m_jitterMs = -1;
};
