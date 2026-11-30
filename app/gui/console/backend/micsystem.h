#pragma once

// MicSystem — le micro vu du système, par PipeWire (pactl) : la coupure et la source par défaut.
// Une touche du système (la touche micro du PC, ou toute autre) coupe la source par défaut :
// le système fait foi, et MicController le suit dans les deux sens. Vit sur le fil du micro : le
// fil principal est suspendu pendant un flux. Sans pactl, la coupure reste interne à la console.

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>

class QProcess;
class QTimer;

struct MicSnapshot {
    bool valid = false;
    QString defaultSource;
    bool defaultSourceMuted = false;
    bool headset = false;           // sortie par défaut : jack, USB ou Bluetooth, pas les haut-parleurs
    QString builtinSource;          // le micro intégré, vide s'il n'y en a pas
    QString headsetSource;          // celui du casque, vide s'il n'y en a pas
    bool builtinMuted = false;
    bool headsetMuted = false;

    // Pure : les sorties JSON de `pactl --format=json` (info, list sinks, list sources).
    static MicSnapshot parse(const QByteArray& info, const QByteArray& sinks, const QByteArray& sources);
};

class MicSystem : public QObject
{
    Q_OBJECT

public:
    explicit MicSystem(QObject* parent = nullptr);
    ~MicSystem() override;

    void setProgram(const QString& program) { m_program = program; }   // pour les tests
    void start();

signals:
    // Vide : la source par défaut.
    void captureTargetChanged(const QString& target);

private:
    void refresh();
    void applySnapshot(const MicSnapshot& snapshot, quint64 revision);
    void applyMute(bool muted);
    QString chosenSource(const MicSnapshot& snapshot) const;
    QByteArray runPactl(const QStringList& arguments);

    QString m_program;
    QProcess* m_subscribe = nullptr;
    QTimer* m_debounce;
    QString m_target;
    QString m_appliedSource;
};
