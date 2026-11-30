#pragma once

#include <QThread>
#include <QUrl>
#include <QVariantList>

#include <atomic>

// Micro de la console → PC pendant le flux : PCM s16le 48 kHz mono, trames de 20 ms,
// envoyées en messages binaires sur le WebSocket /v1/mic du HostCompanion
// (docs/protocol.md §3 bis), qui les joue dans le micro virtuel VB-Cable.
// Thread à part : pendant le flux, Session::exec() tient le thread principal (boucle SDL)
// et la boucle Qt n'y tourne plus. Micro choisi dans les réglages, sinon celui du système
// (PulseAudio / PipeWire).
class MicStreamer : public QThread
{
public:
    // pinnedFingerprint : SHA-256 hex du cert du host, figé à l'appairage (pas de TOFU ici).
    // source : nom PulseAudio du micro (sources()), vide = celui du système.
    MicStreamer(const QUrl& url, const QString& pinnedFingerprint, const QString& source,
                QObject* parent = nullptr)
        : QThread(parent), m_url(url), m_pin(pinnedFingerprint), m_source(source) {}

    // Micros branchés : [{ name, label }] (les « monitor » des sorties sont écartés).
    static QVariantList sources();
    ~MicStreamer() override { m_stop = true; wait(); }

protected:
    void run() override;

private:
    const QUrl m_url;
    const QString m_pin;
    const QString m_source;
    std::atomic_bool m_stop { false };
};
