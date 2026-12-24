#pragma once

// PhoneUpload — « depuis mon téléphone » : une petite page web servie par la console sur le
// réseau local, ouverte par un code QR. Le téléphone y choisit une image (réduite par la page
// avant l'envoi) ou y colle un texte. Ouverte seulement pendant que le code est affiché, sur une
// adresse à jeton unique, refermée après un envoi ou au bout de 10 minutes. HTTP sans TLS : le
// réseau local de la maison, pas davantage.

#include <QHash>
#include <QObject>
#include <QTcpServer>
#include <QTimer>

class QTcpSocket;

class PhoneUpload : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString url READ url NOTIFY urlChanged)   // "" : fermée

public:
    static constexpr int MaxBytes = 12 * 1024 * 1024;    // comme le Companion (protocol.md)

    explicit PhoneUpload(QObject* parent = nullptr);

    QString url() const { return m_url; }

    // Ouvre la page : `title`, `hint`, `button`, `done` sont ses textes. maxWidth > 0 : une image
    // (recadrée au format maxWidth:maxHeight et réduite à cette taille au plus ; `smallWarning` sous le
    // tiers) ; 0 : un champ texte. false : aucun réseau local.
    Q_INVOKABLE bool start(const QString& title, const QString& hint, const QString& button,
                           const QString& done, int maxWidth, int maxHeight,
                           const QString& smallWarning = QString());
    // Dans l'autre sens : une page qui donne le fichier texte `path` à télécharger, sous le nom `fileName` (ASCII).
    // Ouverte jusqu'à stop() ou 10 minutes : un téléphone le demande parfois deux fois. false : pas de réseau, ou illisible.
    Q_INVOKABLE bool offer(const QString& title, const QString& hint, const QString& button,
                           const QString& path, const QString& fileName);
    Q_INVOKABLE void stop();

    // Range une image reçue (`path`, fichier temporaire) dans les données de la console, sous le nom
    // `id` (lettres et chiffres) ; l'ancienne image de cet id disparaît. Rend son URL ("" : échec).
    // Le nom change à chaque appel : l'affichage ne garde pas l'ancienne image en cache.
    Q_INVOKABLE static QString keepImage(const QString& path, const QString& id);
    Q_INVOKABLE static void removeImage(const QString& id);

signals:
    void urlChanged();
    void imageReceived(const QString& path);   // fichier temporaire (JPEG)
    void textReceived(const QString& text);

private:
    void readRequest(QTcpSocket* socket);
    void reply(QTcpSocket* socket, const QByteArray& status, const QByteArray& body = QByteArray(),
               const QByteArray& headers = "Content-Type: text/html; charset=utf-8\r\n");
    bool listen();

    QTcpServer m_server;
    QTimer m_expiry;
    QHash<QTcpSocket*, QByteArray> m_requests;
    QByteArray m_path;                          // "/<jeton>"
    QByteArray m_page;
    QByteArray m_file;                          // offer() : servi à "/<jeton>/<m_fileName>"
    QByteArray m_fileName;
    QString m_url;
    bool m_text = false;
};
