#include "micstreamer.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDebug>
#include <QElapsedTimer>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QWebSocket>

#include <pulse/context.h>
#include <pulse/error.h>
#include <pulse/introspect.h>
#include <pulse/mainloop.h>
#include <pulse/simple.h>

void MicStreamer::run()
{
    // ponytail: PCM brut (~770 kbit/s), Opus si le débit compte un jour (5G).
    constexpr int kFrameBytes = 48000 / 50 * 2; // 20 ms, s16 mono
    const pa_sample_spec spec = { PA_SAMPLE_S16LE, 48000, 1 };
    // fragsize = une trame : sans ça le serveur peut livrer par blocs de plusieurs centaines de ms.
    const pa_buffer_attr attr = { uint32_t(-1), uint32_t(-1), uint32_t(-1), uint32_t(-1), kFrameBytes };
    int err = 0;
    const QByteArray source = m_source.toUtf8();
    pa_simple* mic = pa_simple_new(nullptr, "CocoOS", PA_STREAM_RECORD,
                                   source.isEmpty() ? nullptr : source.constData(),
                                   "Micro vers le PC", &spec, nullptr, &attr, &err);
    if (!mic && !source.isEmpty()) {
        // Micro choisi débranché : celui du système plutôt que rien.
        qWarning() << "[mic]" << m_source << "indisponible, micro du système à la place";
        mic = pa_simple_new(nullptr, "CocoOS", PA_STREAM_RECORD, nullptr,
                            "Micro vers le PC", &spec, nullptr, &attr, &err);
    }
    if (!mic) {
        qWarning() << "[mic] Micro indisponible :" << pa_strerror(err);
        return;
    }

    QWebSocket ws;
    // Cert auto-signé du host : accepté seulement s'il correspond à celui de l'appairage.
    QObject::connect(&ws, &QWebSocket::sslErrors, [&](const QList<QSslError>& errors) {
        QSslCertificate cert = ws.sslConfiguration().peerCertificate();
        if (cert.isNull() && !errors.isEmpty()) {
            cert = errors.first().certificate();
        }
        const QString fp = QString::fromLatin1(cert.digest(QCryptographicHash::Sha256).toHex());
        if (!cert.isNull() && !m_pin.isEmpty() && fp.compare(m_pin, Qt::CaseInsensitive) == 0) {
            ws.ignoreSslErrors();
        } else {
            qWarning() << "[mic] Certificat du host inattendu — refus";
        }
    });

    QByteArray frame(kFrameBytes, Qt::Uninitialized);
    QElapsedTimer sinceOpen;
    qInfo() << "[mic] Capture démarrée";
    while (!m_stop) {
        // Bloque ~20 ms : c'est aussi le rythme de la boucle.
        if (pa_simple_read(mic, frame.data(), size_t(frame.size()), &err) < 0) {
            qWarning() << "[mic] Lecture impossible :" << pa_strerror(err);
            break;
        }
        if (ws.state() == QAbstractSocket::ConnectedState) {
            ws.sendBinaryMessage(frame);
        } else if (ws.state() == QAbstractSocket::UnconnectedState
                   && (!sinceOpen.isValid() || sinceOpen.hasExpired(5000))) {
            // Host injoignable / pas de VB-Cable : nouvel essai toutes les 5 s, trames perdues entre-temps.
            sinceOpen.start();
            ws.open(m_url);
        }
        QCoreApplication::processEvents(); // boucle d'événements de CE thread (le WebSocket)
    }

    ws.close();
    QCoreApplication::processEvents();
    pa_simple_free(mic);
    qInfo() << "[mic] Capture arrêtée";
}

QVariantList MicStreamer::sources()
{
    QVariantList list;
    pa_mainloop* loop = pa_mainloop_new();
    pa_context* ctx = pa_context_new(pa_mainloop_get_api(loop), "CocoOS");
    if (pa_context_connect(ctx, nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr) >= 0) {
        pa_context_state_t state;
        while ((state = pa_context_get_state(ctx)) != PA_CONTEXT_READY && PA_CONTEXT_IS_GOOD(state)) {
            pa_mainloop_iterate(loop, 1, nullptr);
        }
        if (state == PA_CONTEXT_READY) {
            pa_operation* op = pa_context_get_source_info_list(ctx,
                [](pa_context*, const pa_source_info* info, int eol, void* out) {
                    if (eol || !info || info->monitor_of_sink != PA_INVALID_INDEX) {
                        return;
                    }
                    static_cast<QVariantList*>(out)->append(QVariantMap {
                        { QStringLiteral("name"), QString::fromUtf8(info->name) },
                        { QStringLiteral("label"), QString::fromUtf8(info->description) },
                    });
                }, &list);
            while (op && pa_operation_get_state(op) == PA_OPERATION_RUNNING) {
                pa_mainloop_iterate(loop, 1, nullptr);
            }
            if (op) {
                pa_operation_unref(op);
            }
        }
        pa_context_disconnect(ctx);
    }
    pa_context_unref(ctx);
    pa_mainloop_free(loop);
    return list;
}
