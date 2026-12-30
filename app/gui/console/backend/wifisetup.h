#pragma once

// WifiSetup — choix du réseau Wi-Fi depuis la console, sans bureau : réseaux
// visibles, connexion (mot de passe saisi au clavier à l'écran), état du réseau.
// Passe par NetworkManager (D-Bus). Compilé dans le build `embedded` seulement,
// comme le reste de app/gui/console/ (singleton QML `WifiSetup`).

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

typedef QMap<QString, QVariantMap> NMSettings;

class WifiSetup : public QObject
{
    Q_OBJECT

    // Un adaptateur Wi-Fi géré par NetworkManager.
    Q_PROPERTY(bool available READ available NOTIFY stateChanged)
    // Le réseau local est joignable (Wi-Fi ou câble) : de quoi trouver le PC.
    Q_PROPERTY(bool online READ online NOTIFY stateChanged)
    // Réseau Wi-Fi en cours ; vide sans Wi-Fi.
    Q_PROPERTY(QString currentNetwork READ currentNetwork NOTIFY stateChanged)
    // Réseaux visibles, le plus fort d'abord : [{ id, ssid, bars (0 à 4), secured, known, active }].
    Q_PROPERTY(QVariantList networks READ networks NOTIFY networksChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY networksChanged)
    Q_PROPERTY(bool connecting READ connecting NOTIFY stateChanged)

public:
    struct NetworkEntry {
        QString id;
        QByteArray rawSsid;
        QString ssid;
        int strength = 0;
        uint frequency = 0;
        bool secured = false;
        QString keyMgmt;
    };

    struct KnownProfile {
        QString path;
        QByteArray ssid;
        QString keyMgmt;
        bool hasSecurity = false;
    };

    explicit WifiSetup(QObject* parent = nullptr);

    // Premier relevé (D-Bus, synchrone) et suivi de NetworkManager. Appelé à la fin de
    // l'animation de démarrage : rien ne doit bloquer le fil GUI pendant celle-ci.
    Q_INVOKABLE void start();

    bool available() const { return !m_device.isEmpty(); }
    bool online() const { return m_online; }
    QString currentNetwork() const { return m_currentNetwork; }
    QVariantList networks() const { return m_networks; }
    bool scanning() const { return m_scanning; }
    bool connecting() const { return m_connecting; }

    // Demande une recherche ; la liste suit quelques secondes plus tard.
    Q_INVOKABLE void scan();
    // Se connecte à `ssid` (ou son identifiant opaque `id`). Mot de passe vide : réseau ouvert, ou déjà connu.
    Q_INVOKABLE void connectTo(const QString& ssid, const QString& password);

    // Remise à zéro : oublier les seuls réseaux ajoutés depuis CocoOS (sur un PC ordinaire, les autres
    // sont à l'utilisateur de la machine). forgetAdded() les met de côté sans rien couper ;
    // purgeForgotten() les supprime de NetworkManager, sans attendre. Ce qui échoue est refait au
    // démarrage suivant.
    Q_INVOKABLE void forgetAdded();
    Q_INVOKABLE void purgeForgotten();

    // Message pour l'utilisateur d'après la raison d'échec NetworkManager.
    static QString failureMessage(uint reason);
    static bool isBadPassword(uint reason);

    // Helpers purs testés hors D-Bus : sélection de profil, mise à jour de secrets, SSID brut.
    static QString networkIdFor(const QByteArray& rawSsid, bool secured, const QString& keyMgmt);
    static QString selectKnownProfile(const QList<KnownProfile>& profiles, const QByteArray& rawSsid,
                                      bool secured, const QString& keyMgmt);
    static bool applyUpdatedPassword(NMSettings* settings, const QByteArray& rawSsid,
                                     const QString& keyMgmt, const QString& password);
    static bool resolveTarget(const QList<NetworkEntry>& entries, const QString& idOrSsid,
                              QByteArray* rawSsid, QString* displaySsid, QString* keyMgmt,
                              bool* secured, bool* listed);

    // Donne à la connexion un uuid neuf, noté dans les réglages, et le rend ; dropForgotten : supprimé.
    static QString noteAdded(NMSettings* settings);
    static void dropForgotten(const QString& uuid);

signals:
    void stateChanged();
    void networksChanged();
    // `badPassword` : le réseau a refusé le mot de passe (à redemander).
    void connectFinished(bool ok, const QString& error, bool badPassword);

private slots:
    void refreshState();
    void readNetworks();
    void onDeviceStateChanged(uint newState, uint oldState, uint reason);

private:
    friend class TstSystem;

    static QString resolveWifiDevice(const QString& current, bool* authoritative);
    struct Snapshot { QString device; bool known = false; bool online = false; QByteArray ssid; };
    static Snapshot readState(const QString& device, bool online);      // synchrone : 7 à 12 ms en économie d'énergie
    void pollState();
    QList<KnownProfile> listKnownConnections() const;
    void finishConnect(bool ok, const QString& error, bool badPassword = false);
    void applyStateSnapshot(const QString& newDevice, bool online,
                            const QByteArray& currentRawSsid, bool deviceKnown);
    void startActivateConnection(const QString& connPath, quint64 gen);
    void startAddAndActivate(NMSettings settings, quint64 gen);

    QString m_device;               // chemin D-Bus de l'adaptateur Wi-Fi
    bool m_online = false;
    QByteArray m_currentRawSsid;
    QString m_currentNetwork;
    QList<NetworkEntry> m_entries;
    QVariantList m_networks;
    bool m_scanning = false;
    bool m_connecting = false;
    quint64 m_connectGen = 0;
    QTimer m_stateTimer;
    quint64 m_stateGen = 0;         // un signal arrivé pendant le relevé périodique passe avant lui
    bool m_polling = false;
    QTimer m_connectTimeout;
    bool m_started = false;
};
