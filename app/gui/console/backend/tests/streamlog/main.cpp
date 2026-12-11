// g++ -std=c++17 -fPIC main.cpp $(pkg-config --cflags --libs Qt6Core) -o /tmp/streamlog && /tmp/streamlog
#undef NDEBUG
#include "../../streamlog.h"

#include <QTemporaryDir>
#include <cassert>
#include <cstdio>

int main()
{
    // Les mesures du 2026-12-11 : « TOTAL 38 » valait RTT + encodage + décodage ; l'estimation, 32.
    assert(qRound(StreamLog::videoLatencyMs(25, 10.2, 0.7, 2.4, 0.1, 6.1)) == 32);

    QTemporaryDir dir;
    for (int i = 0; i < StreamLog::Writer::KEPT + 3; i++) {
        QFile f(dir.filePath(QStringLiteral("flux-20000101-0000%1.csv").arg(i, 2, 10, QLatin1Char('0'))));
        assert(f.open(QIODevice::WriteOnly));
    }
    StreamLog::Writer log;
    assert(log.open(dir.path()));
    assert(QDir(dir.path()).entryList(QDir::Files).size() == StreamLog::Writer::KEPT);

    StreamLog::Row row;
    row.width = 2560;
    row.height = 1600;
    row.rtt = 25;
    row.encode = 10.2;
    log.write(row);
    log.close();

    QFile f(log.fileName());
    assert(f.open(QIODevice::ReadOnly));
    const auto header = f.readLine().trimmed().split(',');
    const auto cells = f.readLine().trimmed().split(',');
    assert(header.size() == cells.size());
    assert(cells[header.indexOf("largeur")] == "2560");
    assert(cells[header.indexOf("video_estimee_ms")] == "22.7");
    std::puts("streamlog OK");
}
