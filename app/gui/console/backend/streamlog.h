// Journal des mesures du flux : un fichier CSV par session, une ligne par seconde, et
// l'estimation de la latence vidéo. Sans SDL ni Moonlight (tests/streamlog).
#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QFile>

namespace StreamLog {

// De l'image présente sur le PC à l'image rendue ici : la moitié du RTT (l'aller, chemin
// supposé symétrique) et chaque étape. Ni le jeu, ni l'affichage physique, ni les entrées.
inline double videoLatencyMs(double rtt, double encode, double reassembly, double decode, double queue, double render)
{
    return rtt / 2 + encode + reassembly + decode + queue + render;
}

struct Row {
    int width = 0, height = 0;
    double megabits = 0, rtt = 0, rttMax = 0, rttVariance = 0;
    double encode = 0, encodeMax = 0, reassembly = 0, decode = 0, queue = 0, render = 0;
    double receivedFps = 0, decodedFps = 0, renderedFps = 0;
    int droppedNet = 0, droppedDisplay = 0;
    double gapP95 = 0, gapMax = 0;      // intervalle entre images décodées (ms)
    double window = 1;                  // durée de la fenêtre (s)
};

class Writer {
public:
    static constexpr int KEPT = 20;     // sessions gardées

    bool isOpen() const { return m_file.isOpen(); }
    QString fileName() const { return m_file.fileName(); }
    void close() { m_file.close(); }

    bool open(const QString& dir)
    {
        QDir d(dir);
        if (!d.mkpath(QStringLiteral("."))) {
            return false;
        }
        const QStringList old = d.entryList({ QStringLiteral("flux-*.csv") }, QDir::Files, QDir::Name);
        for (int i = 0; i <= old.size() - KEPT; i++) {
            d.remove(old[i]);
        }
        m_file.setFileName(d.filePath(QStringLiteral("flux-%1.csv")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz")))));
        if (!m_file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            return false;
        }
        m_file.write("heure,largeur,hauteur,debit_mbps,rtt_ms,rtt_max_ms,var_rtt_ms,encodage_ms,encodage_max_ms,"
                     "reception_ms,decodage_ms,file_ms,rendu_ms,video_estimee_ms,ips_recues,ips_decodees,ips_affichees,"
                     "perdues_reseau,perdues_affichage,intervalle_p95_ms,intervalle_max_ms,fenetre_s\n");
        return true;
    }

    void write(const Row& r)
    {
        if (!isOpen()) {
            return;
        }
        QByteArray line = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")).toLatin1();
        for (double v : { double(r.width), double(r.height), r.megabits, r.rtt, r.rttMax, r.rttVariance,
                          r.encode, r.encodeMax, r.reassembly, r.decode, r.queue, r.render,
                          videoLatencyMs(r.rtt, r.encode, r.reassembly, r.decode, r.queue, r.render),
                          r.receivedFps, r.decodedFps, r.renderedFps, double(r.droppedNet), double(r.droppedDisplay),
                          r.gapP95, r.gapMax, r.window }) {
            line += ',';
            line += QByteArray::number(qRound64(v * 100) / 100.0, 'g', 10);   // point décimal, quelle que soit la langue
        }
        m_file.write(line + '\n');
        m_file.flush();                 // lisible pendant le flux, et après un arrêt brutal
    }

private:
    QFile m_file;
};

}
